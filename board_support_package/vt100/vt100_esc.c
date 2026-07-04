/**
 * @file    vt100_esc.c
 * @brief   Обработчик последовательностей VT100 для связи STM32 и Spartan-6 Terminal.
 */

#include "vt100_esc.h"
#include "vt100_uart.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include "cmsis_os2.h"

/* ========================================================================= */
/* LOCAL VARIABLES                               */
/* ========================================================================= */

// Локальный буфер для формирования строк перед отправкой по DMA
static char vt100_send_buffer[VT100_BUFFER_SIZE_TX];

// Очередь для хранения кодов нажатых клавиш (глубина 16)
static osMessageQueueId_t vt100_key_queue = NULL;

// Состояние конечного автомата парсера клавиш
static uint8_t vt100_parser_state = 0;

// Переменные состояния связи с терминалом Spartan
static bool fl_vt100_is_present = false;
static uint32_t vt100_last_status_ts = 0;

/* ========================================================================= */
/* INTERNAL KEY PARSER (FROM SPARTAN)                     */
/* ========================================================================= */

/**
 * @brief Разбор побайтового потока от MicroBlaze.
 * Идентифицирует ESC-последовательности стрелок и одиночные коды Enter/Tab.
 */
static void vt100_process_byte(uint8_t ch) {
    // Проверка ответа на запрос состояния (ESC [ 0 n)
    if (vt100_last_status_ts > 0 && (osKernelGetTickCount() - vt100_last_status_ts) < 200) {
        if (ch == 'n') fl_vt100_is_present = true;
    }

    if (vt100_key_queue == NULL) return;

    vt100_key_t key = KEY_NULL;
    switch (vt100_parser_state) {
        case 0: // Ожидание символа или начала последовательности
            if (ch == 0x1B)      vt100_parser_state = 1; // ESC начался
            else if (ch == 0x0D) key = KEY_ENTER;
            else if (ch == 0x09) key = KEY_TAB;
            break;
            
        case 1: // Получен ESC, ожидаем '['
            if (ch == '[') vt100_parser_state = 2;
            else           vt100_parser_state = 0;
            break;
            
        case 2: // Получено ESC[, ожидаем код направления (A, B, C, D)
            if (ch == 'A')      key = KEY_UP;
            else if (ch == 'B') key = KEY_DOWN;
            else if (ch == 'C') key = KEY_RIGHT;
            else if (ch == 'D') key = KEY_LEFT;
            vt100_parser_state = 0;
            break;
            
        default:
            vt100_parser_state = 0;
            break;
    }

    if (key != KEY_NULL) {
        osMessageQueuePut(vt100_key_queue, &key, 0, 0);
    }
}

/**
 * @brief Мост между прерыванием драйвера UART и парсером.
 */
static void vt100_rx_callback_bridge(uint8_t *data, uint16_t len) {
    for (uint16_t i = 0; i < len; i++) {
        vt100_process_byte(data[i]);
    }
}

/* ========================================================================= */
/* TERMINAL CONTROL                                 */
/* ========================================================================= */

bool vt100_init_complete(bool uart) {
    extern UART_HandleTypeDef huart2; 
    
    if (uart) {
        if (!vt100_uart_init(&huart2)) return false;
    }

    // Создаем очередь CMSIS-RTOS v2
    vt100_key_queue = osMessageQueueNew(16, sizeof(uint8_t), NULL);
    
    // Привязываем коллбэк приема
    vt100_uart_set_rx_callback(vt100_rx_callback_bridge);
    
    // Запускаем DMA на прием
    vt100_uart_start_receive();

    return (vt100_key_queue != NULL);
}

bool vt100_present(void) { return fl_vt100_is_present; }

void vt100_status_request(void) {
    fl_vt100_is_present = false;
    vt100_last_status_ts = osKernelGetTickCount();
    vt100_uart_send_string("\x1B[5n");
}

void vt100_reset(void) { 
    vt100_uart_send_string("\x1B\x63"); 
}

bool vt100_connect(uint32_t delay_ms) {
    uint32_t start = osKernelGetTickCount();
    while ((osKernelGetTickCount() - start) < delay_ms) {
        vt100_status_request();
        osDelay(150);
        if (fl_vt100_is_present) return true;
    }
    return false;
}

/* ========================================================================= */
/* CURSOR & SCREEN CONTROL                           */
/* ========================================================================= */

void vt100_set_cursor_mode(bool visible) {
    vt100_uart_send_string(visible ? "\x1B[?25h" : "\x1B[?25l");
}

void vt100_clear_screen(void) {
    vt100_uart_send_string("\x1B[2J");
}

void vt100_set_attr(t_attr_vt100 attr) {
    snprintf(vt100_send_buffer, sizeof(vt100_send_buffer), "\x1B[%dm", (int)attr);
    vt100_uart_send_string(vt100_send_buffer);
}

void vt100_set_cursor_pos(int16_t line, int16_t col) {
    snprintf(vt100_send_buffer, sizeof(vt100_send_buffer), "\x1B[%d;%dH", line, col);
    vt100_uart_send_string(vt100_send_buffer);
}

void vt100_clear_line(int16_t line) {
    vt100_set_cursor_pos(line, 1);
    vt100_uart_send_string("\x1B[2K");
}

void vt100_clear_line_end(int16_t X, int16_t Y) {
    vt100_set_cursor_pos(Y, X);
    vt100_uart_send_string("\x1B[K");
}

void _vt100_clear_line_end_(void) {
    vt100_uart_send_string("\x1B[K");
}

void vt100_clear_line_begin(int16_t X, int16_t Y) {
    vt100_set_cursor_pos(Y, X);
    vt100_uart_send_string("\x1B[1K");
}

/* ========================================================================= */
/* TEXT OUTPUT                                 */
/* ========================================================================= */

void vt100_print_string(char* str) {
    vt100_uart_send_string(str);
}

void vt100_print_string_cursor(char *str, int16_t X, int16_t Y) {
    vt100_set_cursor_pos(Y, X);
    vt100_uart_send_string(str);
}

void vt100_copy_string(char *str, uint16_t len) {
    vt100_uart_send_raw((uint8_t*)str, len);
}

/* ========================================================================= */
/* DATA OUTPUT FUNCTIONS                            */
/* ========================================================================= */

void int_2_vt100(int32_t par) {
    snprintf(vt100_send_buffer, sizeof(vt100_send_buffer), "%ld", par);
    vt100_uart_send_string(vt100_send_buffer);
}

void int_2_vt100_cursor(int32_t par, int16_t X, int16_t Y) {
    vt100_set_cursor_pos(Y, X);
    int_2_vt100(par);
}

void bool_2_vt100(bool par) {
	static const char _t_[3]={22,23,0};
	static const char _f_[3]={18,21,0};
    vt100_uart_send_string(par ? _t_ : _f_);
}

void bool_2_vt100_cursor(bool par, int16_t X, int16_t Y) {
    vt100_set_cursor_pos(Y, X);
    bool_2_vt100(par);
}

void hex_2_vt100(uint16_t par) {
    snprintf(vt100_send_buffer, sizeof(vt100_send_buffer), "0x%04X", par);
    vt100_uart_send_string(vt100_send_buffer);
}

void hex_2_vt100_cursor(uint16_t par, int16_t X, int16_t Y) {
    vt100_set_cursor_pos(Y, X);
    hex_2_vt100(par);
}

void hex_u32_2_vt100(uint32_t par) {
    snprintf(vt100_send_buffer, sizeof(vt100_send_buffer), "0x%08lX", par);
    vt100_uart_send_string(vt100_send_buffer);
}

void hex_u32_2_vt100_cursor(uint32_t par, int16_t X, int16_t Y) {
    vt100_set_cursor_pos(Y, X);
    hex_u32_2_vt100(par);
}

void float_2_vt100(float par, uint32_t point) {
    char format[16];
    snprintf(format, sizeof(format), "%%.%df", (int)point);
    snprintf(vt100_send_buffer, sizeof(vt100_send_buffer), format, par);
    vt100_uart_send_string(vt100_send_buffer);
}

void float_2_vt100_cursor(float par, int16_t X, int16_t Y, uint32_t point) {
    vt100_set_cursor_pos(Y, X);
    float_2_vt100(par, point);
}

void float_angle_2_vt100(float par) {
    float deg, min, sec;
    par = fabs(par);
    deg = floor(par);
    min = floor((par - deg) * 60.0f);
    sec = ((par - deg) * 60.0f - min) * 60.0f;
    snprintf(vt100_send_buffer, sizeof(vt100_send_buffer), "%03d%c%02d'%02.1f\"", 
             (int)deg, VT100_SYMBOL_DEGREE, (int)min, sec);
    vt100_uart_send_string(vt100_send_buffer);
}

void float_angle_2_vt100_cursor(float par, int16_t X, int16_t Y) {
    vt100_set_cursor_pos(Y, X);
    float_angle_2_vt100(par);
}

void time_2_vt100(uint32_t par, int X, int Y) {
    uint32_t h = par / 3600;
    uint32_t m = (par % 3600) / 60;
    uint32_t s = par % 60;
    vt100_set_cursor_pos(Y, X);
    snprintf(vt100_send_buffer, sizeof(vt100_send_buffer), "%02ld:%02ld:%02ld", h, m, s);
    vt100_uart_send_string(vt100_send_buffer);
}

void version_2_vt100_cursor(uint8_t par, int16_t X, int16_t Y) {
    vt100_set_cursor_pos(Y, X);
    snprintf(vt100_send_buffer, sizeof(vt100_send_buffer), "v%d.%d", (par >> 4) & 0x0F, par & 0x0F);
    vt100_uart_send_string(vt100_send_buffer);
}

void bin_2_vt100(uint32_t par) {
    for (int i = 0; i < 32; i++) {
        vt100_send_buffer[31 - i] = (par & (1UL << i)) ? '1' : '0';
    }
    vt100_send_buffer[32] = 0;
    vt100_uart_send_string(vt100_send_buffer);
}

void bin_2_vt100_cursor(uint32_t par, int16_t X, int16_t Y) {
    vt100_set_cursor_pos(Y, X);
    bin_2_vt100(par);
}

void array8_byte_2_vt100(uint8_t *s) {
    if (!s) return;
    vt100_send_buffer[0] = 0;
    for (int i = 0; i < 8; i++) {
        char tmp[8];
        snprintf(tmp, sizeof(tmp), "%02X ", s[i]);
        strcat(vt100_send_buffer, tmp);
    }
    vt100_uart_send_string(vt100_send_buffer);
}

void array8_byte_2_vt100_cursor(uint8_t *s, int16_t X, int16_t Y) {
    vt100_set_cursor_pos(Y, X);
    array8_byte_2_vt100(s);
}

/* ========================================================================= */
/* CUSTOM SYMBOLS & KEYS                            */
/* ========================================================================= */

char vt100_get_degree_symbol(void) { return (char)VT100_SYMBOL_DEGREE; }
char vt100_get_minute_symbol(void) { return (char)VT100_SYMBOL_MINUTE; }
char vt100_get_second_symbol(void) { return (char)VT100_SYMBOL_SECOND; }

void vt100_print_custom_symbol(uint8_t symbol_code) {
    vt100_uart_send_raw(&symbol_code, 1);
}

uint8_t vt100_get_key(uint32_t timeout_ms) {
    uint8_t key = KEY_NULL;
    if (vt100_key_queue) {
        osMessageQueueGet(vt100_key_queue, &key, NULL, timeout_ms);
    }
    return key;
}

uint32_t vt100_keys_available(void) {
    return (vt100_key_queue) ? osMessageQueueGetCount(vt100_key_queue) : 0;
}

void vt100_clear_keys(void) {
    if (!vt100_key_queue) return;
    uint8_t dummy;
    while (osMessageQueueGet(vt100_key_queue, &dummy, NULL, 0) == osOK);
}
