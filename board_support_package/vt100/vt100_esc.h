#ifndef _VT100_ESCAPE_SEQ_H
#define _VT100_ESCAPE_SEQ_H

#include <stdbool.h>
#include <stdint.h>

/* ========================================================================= */
/* CONFIGURATION                                 */
/* ========================================================================= */

#ifndef VT100_BUFFER_SIZE_TX
#define VT100_BUFFER_SIZE_TX 256
#endif

#define VT100_TX_TIMEOUT    100
#define VT100_ABORT_DELAY   10

/* ========================================================================= */
/* KEY DEFINITIONS                                  */
/* ========================================================================= */

// Коды клавиш, разбираемые из последовательностей VT100 от MicroBlaze
typedef enum {
    KEY_NULL = 0,
    
    // 6 клавиш клавиатуры MicroBlaze (последовательности VT100)
    KEY_ENTER,      // \x0D
    KEY_TAB,        // \x09
    KEY_UP,         // \x1B\x5B\x41
    KEY_DOWN,       // \x1B\x5B\x42
    KEY_LEFT,       // \x1B\x5B\x44
    KEY_RIGHT,      // \x1B\x5B\x43
    
} vt100_key_t;

/* ========================================================================= */
/* VT100 ATTRIBUTES DEFINITION                      */
/* ========================================================================= */

// Перечисление атрибутов текста (цвета и стили)
typedef enum
{
    _vt100_reset_attr = 0,
    _vt100_bright_attr = 1,
    _vt100_dim_attr = 2,
    _vt100_underscore_attr = 4,
    _vt100_blink_attr = 5,
    _vt100_reverse_attr = 7,
    _vt100_hidden_attr = 8,
    
    // Цвета текста (Foreground)
    _vt100_color_fg_black = 30,
    _vt100_color_fg_red = 31,
    _vt100_color_fg_green = 32,
    _vt100_color_fg_yellow = 33,
    _vt100_color_fg_blue = 34,
    _vt100_color_fg_magenta = 35,
    _vt100_color_fg_cyan = 36,
    _vt100_color_fg_white = 37,
    
    // Цвета фона (Background)
    _vt100_color_bg_black = 40,
    _vt100_color_bg_red = 41,
    _vt100_color_bg_green = 42,
    _vt100_color_bg_yellow = 43,
    _vt100_color_bg_blue = 44,
    _vt100_color_bg_magenta = 45,
    _vt100_color_bg_cyan = 46,
    _vt100_color_bg_white = 47
    
} t_attr_vt100;

/* ========================================================================= */
/* CUSTOM SYMBOL DEFINITIONS                         */
/* ========================================================================= */

#ifndef VT100_SYMBOL_DEGREE
#define VT100_SYMBOL_DEGREE     15
#endif

#ifndef VT100_SYMBOL_MINUTE
#define VT100_SYMBOL_MINUTE     16
#endif

#ifndef VT100_SYMBOL_SECOND
#define VT100_SYMBOL_SECOND     17
#endif

#ifndef VT100_SYMBOL_BLOCK_FULL
#define VT100_SYMBOL_BLOCK_FULL 26
#endif


/* ========================================================================= */
/* USEFULL MACROS                                 */
/* ========================================================================= */
#define	_vt100_bold_on_		vt100_print_string("\x1b)");
#define	_vt100_bold_off_	vt100_print_string("\x1b(");
#define	_vt100_wide_		vt100_print_string("\x13");		//	64*19
#define	_vt100_narrow_		vt100_print_string("\x14");		//	46*19
#define _vt100_blink_		vt100_print_string("\x1B[5m");	//	Мигание
#define	_vt100_ivnersion_	vt100_print_string("\x1B[7m");	//	Инверсия
#define	_vt100_underscore_	vt100_print_string("\x1B[4m");	//	Подчеркивание

/* ========================================================================= */
/* PUBLIC FUNCTIONS                                 */
/* ========================================================================= */

// Функции управления терминалом
bool vt100_present(void);
void vt100_status_request(void);
void vt100_reset(void);
bool vt100_connect(uint32_t delay);

// Управление курсором и экраном
void vt100_set_cursor_mode(bool visible);
void vt100_clear_screen(void);
void vt100_set_attr(t_attr_vt100 attr);
void vt100_set_cursor_pos(int16_t line, int16_t col);
void vt100_clear_line(int16_t line);
void vt100_clear_line_end(int16_t X, int16_t Y);
void _vt100_clear_line_end_(void);
void vt100_clear_line_begin(int16_t X, int16_t Y);

// Вывод текста
void vt100_print_string(char* str);
void vt100_print_string_cursor(char *str, int16_t X, int16_t Y);
void vt100_copy_string(char *str, uint16_t len);

// Функции вывода данных
void int_2_vt100(int32_t par);
void int_2_vt100_cursor(int32_t par, int16_t X, int16_t Y);
void bool_2_vt100(bool par);
void bool_2_vt100_cursor(bool par, int16_t X, int16_t Y);
void hex_2_vt100(uint16_t par);
void hex_2_vt100_cursor(uint16_t par, int16_t X, int16_t Y);
void hex_u32_2_vt100(uint32_t par);
void hex_u32_2_vt100_cursor(uint32_t par, int16_t X, int16_t Y);
void float_2_vt100(float par, uint32_t point);
void float_2_vt100_cursor(float par, int16_t X, int16_t Y, uint32_t point);
void float_angle_2_vt100(float par);
void float_angle_2_vt100_cursor(float par, int16_t X, int16_t Y);
void time_2_vt100(uint32_t par, int X, int Y);
void version_2_vt100_cursor(uint8_t par, int16_t X, int16_t Y);
void bin_2_vt100(uint32_t par);
void bin_2_vt100_cursor(uint32_t par, int16_t X, int16_t Y);
void array8_byte_2_vt100(uint8_t *s);
void array8_byte_2_vt100_cursor(uint8_t *s, int16_t X, int16_t Y);

// Вспомогательные функции символов
char vt100_get_degree_symbol(void);
char vt100_get_minute_symbol(void);
char vt100_get_second_symbol(void);
void vt100_print_custom_symbol(uint8_t symbol_code);

/* ========================================================================= */
/* KEY PROCESSING FUNCTIONS                                */
/* ========================================================================= */

/**
 * @brief Инициализация VT100, UART и системы обработки клавиш
 * @param uart Если true, инициализирует периферию UART DMA
 */
bool vt100_init_complete(bool uart);

/**
 * @brief Получить код нажатой клавиши из очереди
 * @param timeout_ms Время ожидания в мс
 */
uint8_t vt100_get_key(uint32_t timeout_ms);

/**
 * @brief Проверить количество доступных клавиш в очереди
 */
uint32_t vt100_keys_available(void);

/**
 * @brief Очистить все накопленные нажатия
 */
void vt100_clear_keys(void);

#endif /* _VT100_ESCAPE_SEQ_H */
