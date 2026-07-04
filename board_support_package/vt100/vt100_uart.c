#include "vt100_uart.h"

/* Static buffers to avoid dynamic memory allocation (fragmentation) */
static uint8_t vt100_rx_buf[VT100_RX_BUF_SIZE];
static uint8_t vt100_tx_buf[VT100_TX_BUF_SIZE];
static uint8_t vt100_proc_buf[VT100_RX_BUF_SIZE];

/* Driver context structure */
typedef struct {
    UART_HandleTypeDef *huart;
    osMutexId_t tx_mutex;       /* Protects tx_buf from concurrent access */
    osSemaphoreId_t tx_sem;     /* Synchronizes task with DMA completion */
    vt100_rx_cb_t rx_callback;  /* External parser callback */
} vt100_uart_t;

static vt100_uart_t vt_uart = {0};

/**
 * @brief Initialize driver resources.
 */
bool vt100_uart_init(UART_HandleTypeDef *huart) {
    vt_uart.huart = huart;
    
    /* Create Mutex for thread-safe access to TX buffer */
    vt_uart.tx_mutex = osMutexNew(NULL);
    
    /* Create Binary Semaphore to signal DMA TX completion. Initial count = 1 (free) */
    vt_uart.tx_sem = osSemaphoreNew(1, 1, NULL);
    
    return (vt_uart.tx_mutex != NULL && vt_uart.tx_sem != NULL);
}

/**
 * @brief Start DMA reception in "Normal" mode until IDLE line detected.
 */
void vt100_uart_start_receive(void) {
    /* Uses HAL extension for Idle Line detection */
    HAL_UARTEx_ReceiveToIdle_DMA(vt_uart.huart, vt100_rx_buf, VT100_RX_BUF_SIZE);
    
    /* Disable Half-Transfer interrupt to avoid unnecessary wakeups */
    __HAL_DMA_DISABLE_IT(vt_uart.huart->hdmarx, DMA_IT_HT);
}

/**
 * @brief Send raw data. Blocks current task until DMA is ready.
 */
bool vt100_uart_send_raw(const uint8_t *data, uint16_t len) {
    if (len == 0 || len > VT100_TX_BUF_SIZE) return false;

    /* 1. Acquire mutex to lock the TX buffer */
    if (osMutexAcquire(vt_uart.tx_mutex, osWaitForever) != osOK) return false;

    /* 2. Wait for hardware to become available using semaphore. 
          Task enters BLOCKED state, consuming 0% CPU while waiting. */
    if (osSemaphoreAcquire(vt_uart.tx_sem, 100) != osOK) {
        osMutexRelease(vt_uart.tx_mutex);
        return false; /* Timeout: hardware is stuck or baudrate is too low */
    }

    /* 3. Copy data to protected static buffer */
    memcpy(vt100_tx_buf, data, len);

    /* 4. Start hardware transmission */
    if (HAL_UART_Transmit_DMA(vt_uart.huart, vt100_tx_buf, len) != HAL_OK) {
        osSemaphoreRelease(vt_uart.tx_sem); /* Release on failure */
        osMutexRelease(vt_uart.tx_mutex);
        return false;
    }

    /* 5. Release mutex. Note: Semaphore is released only in TxCpltCallback! */
    osMutexRelease(vt_uart.tx_mutex);
    return true;
}

bool vt100_uart_send_string(const char *str) {
    return vt100_uart_send_raw((const uint8_t*)str, (uint16_t)strlen(str));
}

/**
 * @brief MUST be called from HAL_UART_TxCpltCallback.
 */
void vt100_uart_tx_complete_handler(UART_HandleTypeDef *huart) {
    if (huart == vt_uart.huart) {
        /* Transmission finished: signal the waiting task to proceed */
        osSemaphoreRelease(vt_uart.tx_sem);
    }
}

/**
 * @brief Handle RX events (Idle line or buffer full).
 */
void vt100_uart_rx_event_handler(UART_HandleTypeDef *huart, uint16_t Size) {
    if (huart == vt_uart.huart) {
        if (Size > 0) {
            /* Copy data to processing buffer to avoid DMA overwriting it */
            memcpy(vt100_proc_buf, vt100_rx_buf, Size);
            if (vt_uart.rx_callback) {
                vt_uart.rx_callback(vt100_proc_buf, Size);
            }
        }
        /* Immediately restart reception */
        vt100_uart_start_receive();
    }
}

/**
 * @brief Handle UART errors (Overrun, Noise, etc.)
 */
void vt100_uart_error_handler(UART_HandleTypeDef *huart) {
    if (huart == vt_uart.huart) {
        /* Stop DMA and clear error flags */
        HAL_UART_DMAStop(huart);
        __HAL_UART_CLEAR_OREFLAG(huart);
        
        /* Force release semaphore to prevent task deadlocks on hardware error */
        osSemaphoreRelease(vt_uart.tx_sem);
        
        /* Restart reception */
        vt100_uart_start_receive();
    }
}

void vt100_uart_set_rx_callback(vt100_rx_cb_t cb) {
    vt_uart.rx_callback = cb;
}



/*
 *
 */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size) {
    if (huart->Instance == USART2) { // Если это терминал
        vt100_uart_rx_event_handler(huart, Size);
    }

}

