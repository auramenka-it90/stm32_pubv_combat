#ifndef VT100_UART_H
#define VT100_UART_H

#include "stm32f4xx_hal.h"
#include "cmsis_os2.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* --- Configuration --- */
#define VT100_RX_BUF_SIZE    128 
#define VT100_TX_BUF_SIZE    512

/**
 * @brief Callback function type for data reception.
 * @param data - pointer to received data buffer
 * @param len  - number of bytes received
 */
typedef void (*vt100_rx_cb_t)(uint8_t *data, uint16_t len);

/* --- Public API --- */

/**
 * @brief Initialize UART driver, mutexes and semaphores.
 * @param huart - pointer to HAL UART handle
 * @return true if success
 */
bool vt100_uart_init(UART_HandleTypeDef *huart);

/**
 * @brief Start DMA reception in ReceiveToIdle mode.
 */
void vt100_uart_start_receive(void);

/**
 * @brief Send raw byte array via DMA with RTOS synchronization.
 * @param data - pointer to data array
 * @param len  - data length
 * @return true if transmission started successfully
 */
bool vt100_uart_send_raw(const uint8_t *data, uint16_t len);

/**
 * @brief Send null-terminated string via DMA.
 * @param str - pointer to string
 * @return true if success
 */
bool vt100_uart_send_string(const char *str);

/**
 * @brief Register callback for incoming data parsing.
 */
void vt100_uart_set_rx_callback(vt100_rx_cb_t cb);

/* --- Interrupt Handlers (Call from main.c / stm32f4xx_it.c) --- */

/** Handle RX Event (Idle line or buffer full) */
void vt100_uart_rx_event_handler(UART_HandleTypeDef *huart, uint16_t Size);

/** Handle TX complete event */
void vt100_uart_tx_complete_handler(UART_HandleTypeDef *huart);

/** Handle UART hardware errors */
void vt100_uart_error_handler(UART_HandleTypeDef *huart);

#endif /* VT100_UART_H */
