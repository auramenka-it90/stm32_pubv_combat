/**
 * @file vt100_ticker.c
 * @brief Реализация бегущей строки для VT100 без динамической памяти.
 */

#include "vt100_ticker.h"
#include "vt100_esc.h"          // Ожидаются функции vt100_set_cursor_pos, vt100_copy_string
#include "encoding_converter.h" // Ожидается utf8_to_windows1251
#include "string.h"

/**
 * @brief Временный статический буфер для конвертации UTF-8.
 * Используется только в момент инициализации или смены текста.
 */
static char ticker_conv_tmp[256];

/**
 * @brief Внутренняя функция формирования буфера кадра.
 * Создает последовательность: [пробелы (size)] + [текст] + [пробелы (size)].
 */
static void prepare_display_buffer(t_ticker *ticker)
{
    if (!ticker->s || ticker->len == 0) return;
    
    // Рассчитываем суммарный размер: отступы + текст
    uint32_t total_size = ticker->size + ticker->len + ticker->size;
    
    // Защита от переполнения статического буфера
    if (total_size > MAX_TICKER_BUFFER_SIZE) {
        // Если текст слишком длинный, обрезаем его под размер буфера
        ticker->len = MAX_TICKER_BUFFER_SIZE - (ticker->size * 2);
        total_size = MAX_TICKER_BUFFER_SIZE;
    }
    
    // 1. Заполняем весь буфер пробелами
    memset(ticker->temp_buffer, 0x20, total_size);
    
    // 2. Копируем исходный текст в середину, после первых 'size' пробелов
    memcpy(ticker->temp_buffer + ticker->size, ticker->s, ticker->len);
    
    // 3. Сбрасываем указатели: начинаем с самого первого пробела
    ticker->temp_ptr = 0;
    
    // 4. Количество шагов анимации = длина текста + ширина окна
    ticker->cnt = ticker->size + ticker->len;
}

bool vt100_ticker_init(t_ticker *ticker, char* s, bool autorun, uint32_t tick, 
                       uint32_t X, uint32_t Y, uint32_t size)
{
    if (!ticker || !s || size == 0 || tick == 0 || X == 0 || Y == 0) return false;

    // Обнуляем структуру перед использованием
    memset(ticker, 0x00, sizeof(t_ticker));
    
    ticker->b_init = true;
    ticker->b_autorun = autorun;
    ticker->tick_autorun = tick;
    ticker->tick = tick;
    ticker->X = X;
    ticker->Y = Y;
    ticker->size = size;
    ticker->s = s;
    ticker->len = strlen(s);
    
    // Подготавливаем данные для прокрутки
    prepare_display_buffer(ticker);
    
    return true;
}

bool vt100_ticker_init_utf8(t_ticker *ticker, const char* utf8_str, bool autorun, 
                            uint32_t tick, uint32_t X, uint32_t Y, uint32_t size)
{
    // Переводим UTF-8 в Windows-1251 во временный буфер
    utf8_to_windows1251(ticker_conv_tmp, utf8_str, sizeof(ticker_conv_tmp));
    
    // Инициализируем тикер уже сконвертированной строкой
    return vt100_ticker_init(ticker, ticker_conv_tmp, autorun, tick, X, Y, size);
}

void vt100_ticker_task(t_ticker *ticker)
{
    // Если тикер не готов или выключен — ничего не делаем
    if (!ticker || !ticker->b_init || !ticker->b_enable) return;
    
    // Реализация задержки (скорости)
    if (ticker->tick > 0) {
        ticker->tick--;
        return;
    }
    
    // Сброс счетчика задержки
    ticker->tick = ticker->tick_autorun;
    
    if (ticker->cnt > 0) {
        // 1. Устанавливаем курсор в заданную позицию на экране
        vt100_set_cursor_pos(ticker->Y, ticker->X);
        
        // 2. Печатаем "окно" символов из подготовленного буфера
        // Мы берем кусок длиной 'size' начиная с 'temp_ptr'
        vt100_copy_string((char*)(ticker->temp_buffer + ticker->temp_ptr), ticker->size);
        
        // 3. Сдвигаем окно на один символ вправо
        ticker->temp_ptr++;
        ticker->cnt--;
    } else {
        // Если прокрутка закончена
        if (ticker->b_autorun) {
            // Перезапуск: возвращаем указатель в начало
            ticker->temp_ptr = 0;
            ticker->cnt = ticker->size + ticker->len;
        } else {
            // Либо полная остановка
            vt100_ticker_stop(ticker);
        }
    }
}

void vt100_ticker_stop(t_ticker *ticker)
{
    if (ticker && ticker->b_init) {
        ticker->b_enable = false;
        
        // Очистка области: выводим 'size' пробелов в позицию тикера
        // Это не задевает остальной текст на этой же строке терминала
        vt100_set_cursor_pos(ticker->Y, ticker->X);
        for (uint32_t i = 0; i < ticker->size; i++) {
            vt100_copy_string(" ", 1);
        }
    }
}

void vt100_ticker_start(t_ticker *ticker)
{
    if (ticker && ticker->b_init) {
        ticker->b_enable = true;
    }
}

void vt100_ticker_inv(t_ticker *ticker)
{
    if (ticker && ticker->b_init) {
        if (ticker->b_enable) vt100_ticker_stop(ticker);
        else vt100_ticker_start(ticker);
    }
}

bool vt100_ticker_deinit(t_ticker *ticker)
{
    if (!ticker || !ticker->b_init) return false;
    
    vt100_ticker_stop(ticker);
    memset(ticker, 0x00, sizeof(t_ticker));
    return true;
}

void vt100_ticker_set_text(t_ticker *ticker, char* text)
{
    if (!ticker || !ticker->b_init || !text) return;
    
    ticker->s = text;
    ticker->len = strlen(text);
    prepare_display_buffer(ticker);
}

void vt100_ticker_set_position(t_ticker *ticker, uint32_t X, uint32_t Y)
{
    if (!ticker || !ticker->b_init || X == 0 || Y == 0) return;
    
    // Если тикер работал, сотрем его в старом месте
    bool was_active = ticker->b_enable;
    if (was_active) vt100_ticker_stop(ticker);
    
    ticker->X = X;
    ticker->Y = Y;
    
    if (was_active) vt100_ticker_start(ticker);
}
