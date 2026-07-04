/**
 * @file vt100_ticker.h
 * @brief Модуль для создания нескольких независимых бегущих строк в терминале VT100.
 */

#ifndef __VT100_TICKER_H_
#define __VT100_TICKER_H_

#include "stdbool.h"
#include "stdint.h"

/**
 * @brief Максимальный размер внутреннего буфера одного тикера.
 * Рассчитывается как: (ширина окна * 2) + длина текста.
 * Например, при ширине окна 20 и тексте 60 символов нужно 100 байт.
 * 512 — безопасное значение для большинства задач.
 */
#define MAX_TICKER_BUFFER_SIZE 512

/**
 * @brief Структура объекта бегущей строки.
 */
typedef struct {
    bool b_init;                // Флаг: инициализирован ли объект
    bool b_enable;              // Флаг: запущена ли строка в данный момент
    bool b_autorun;             // Флаг: перезапускать ли строку автоматически после завершения
    uint32_t tick;              // Текущий счетчик задержки для скорости
    uint32_t tick_autorun;      // Установленная скорость (чем выше, тем медленнее)
    uint32_t X;                 // Координата X (столбец) начала строки
    uint32_t Y;                 // Координата Y (строка) в терминале
    uint32_t size;              // Видимая ширина "окна" бегущей строки
    char* s;                    // Указатель на исходный текст (в кодировке Windows-1251)
    uint32_t len;               // Длина исходного текста
    
    // Внутренний буфер для формирования кадра (статический, без malloc)
    uint8_t temp_buffer[MAX_TICKER_BUFFER_SIZE]; 
    uint32_t temp_ptr;          // Указатель на текущий символ для вывода
    uint32_t cnt;               // Счетчик оставшихся шагов до конца прокрутки
} t_ticker;

/* ========================================================================== */
/* ФУНКЦИИ УПРАВЛЕНИЯ                                */
/* ========================================================================== */

/**
 * @brief Инициализация тикера текстом Windows-1251.
 */
bool vt100_ticker_init(t_ticker *ticker, char* s, bool autorun, uint32_t tick, 
                       uint32_t X, uint32_t Y, uint32_t size);

/**
 * @brief Инициализация тикера текстом UTF-8 (с автоконвертацией).
 */
bool vt100_ticker_init_utf8(t_ticker *ticker, const char* utf8_str, bool autorun, 
                            uint32_t tick, uint32_t X, uint32_t Y, uint32_t size);

/**
 * @brief Удаление тикера (сброс структуры).
 */
bool vt100_ticker_deinit(t_ticker *ticker);

/**
 * @brief Запуск движения строки.
 */
void vt100_ticker_start(t_ticker *ticker);

/**
 * @brief Остановка строки (с очисткой видимой области).
 */
void vt100_ticker_stop(t_ticker *ticker);

/**
 * @brief Инверсия состояния (старт/стоп).
 */
void vt100_ticker_inv(t_ticker *ticker);

/**
 * @brief Основная рабочая функция. Должна вызываться периодически в главном цикле.
 */
void vt100_ticker_task(t_ticker *ticker);

/* ========================================================================== */
/* ФУНКЦИИ НАСТРОЙКИ                                 */
/* ========================================================================== */

void vt100_ticker_set_text(t_ticker *ticker, char* text);
void vt100_ticker_set_text_utf8(t_ticker *ticker, const char* utf8_text);
void vt100_ticker_set_position(t_ticker *ticker, uint32_t X, uint32_t Y);

#endif /* __VT100_TICKER_H_ */
