/**
  ******************************************************************************
  * @file    pin_mgmt.c
  * @brief   Pin Management Library Implementation
  * @version 1.0.0
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "pin_mgmt.h"

/* Private variables ---------------------------------------------------------*/

/* Library configuration */
static Pin_Mgmt_Config_t pin_mgmt_config = PIN_MGMT_CONFIG_DEFAULT;

/* Bus ownership flag */
static uint8_t spi_bus_acquired = 0;

/* GPIO общий мьютекс */
static osMutexId_t gpio_mutex = NULL;

/* Pin descriptors */
const Pin_Descriptor_t pin_led_green = PIN_DESC(LED_GREEN_GPIO_Port, LED_GREEN_Pin, 0, "LED_GREEN");
const Pin_Descriptor_t pin_tp1 = PIN_DESC(TP1_GPIO_Port, TP1_Pin, 0, "TP1");
const Pin_Descriptor_t pin_tp2 = PIN_DESC(TP2_GPIO_Port, TP2_Pin, 0, "TP2");
const Pin_Descriptor_t pin_tp3 = PIN_DESC(TP3_GPIO_Port, TP3_Pin, 0, "TP3");
const Pin_Descriptor_t pin_tp4 = PIN_DESC(TP4_GPIO_Port, TP4_Pin, 0, "TP4");
const Pin_Descriptor_t pin_fpga_done = PIN_DESC(DONE_GPIO_Port, DONE_Pin, 0, "FPGA_DONE");
const Pin_Descriptor_t pin_mr_fpga = PIN_DESC(MR_FPGA_GPIO_Port, MR_FPGA_Pin, 0, "MR_FPGA");
const Pin_Descriptor_t pin_mr_prog = PIN_DESC(MR_PROG_GPIO_Port, MR_PROG_Pin, 1, "MR_PROG");
const Pin_Descriptor_t pin_stlink_detect = PIN_DESC(STLINK_GND_TEST_GPIO_Port, STLINK_GND_TEST_Pin, 1, "STLINK_DETECT");
const Pin_Descriptor_t pin_spi_cso = PIN_DESC(SP1_FPGA_CSO_GPIO_Port, SP1_FPGA_CSO_Pin, 1, "SPI_CSO");
const Pin_Descriptor_t pin_spi_sck = PIN_DESC(SP1_FPGA_SCK_GPIO_Port, SP1_FPGA_SCK_Pin, 0, "SPI_SCK");
const Pin_Descriptor_t pin_spi_miso = PIN_DESC(SPI1_FPGA_MISO_GPIO_Port, SPI1_FPGA_MISO_Pin, 0, "SPI_MISO");
const Pin_Descriptor_t pin_spi_mosi = PIN_DESC(SPI1_FPGA_MOSI_GPIO_Port, SPI1_FPGA_MOSI_Pin, 0, "SPI_MOSI");

/* STM32-FPGA Communication pins */
const Pin_Descriptor_t pin_stm32_to_fpga = PIN_DESC(STM32_2_FPGA_GPIO_Port, STM32_2_FPGA_Pin, 0, "STM32_TO_FPGA");
const Pin_Descriptor_t pin_fpga_to_stm32 = PIN_DESC(FPGA_2_STM32_GPIO_Port, FPGA_2_STM32_Pin, 0, "FPGA_TO_STM32");


/* USART1_KPA_TE pin */
const Pin_Descriptor_t pin_usart1_kpa_te = PIN_DESC(USART1_KPA_TE_GPIO_Port, USART1_KPA_TE_Pin, 0, "USART1_KPA_TE");

/* Private function prototypes -----------------------------------------------*/
static osStatus_t _pin_delay(uint32_t ms);
static osStatus_t _spi_bus_af_mode(void);
static osStatus_t _spi_bus_hiz_mode(void);
static osStatus_t _create_gpio_mutex(void);
static osStatus_t _delete_gpio_mutex(void);

/* Private functions ---------------------------------------------------------*/

/**
  * @brief  Delay function with RTOS support
  */
static osStatus_t _pin_delay(uint32_t ms)
{
    if (pin_mgmt_config.use_rtos) {
        return osDelay(ms);
    } else {
        HAL_Delay(ms);
        return osOK;
    }
}

/**
  * @brief  Create GPIO mutex
  */
static osStatus_t _create_gpio_mutex(void)
{
    if (gpio_mutex == NULL) {
        const osMutexAttr_t mutex_attr = {
            .name = "PIN_MGMT_GPIO_Mutex",
            .attr_bits = osMutexRecursive | osMutexPrioInherit,
            .cb_mem = NULL,
            .cb_size = 0
        };
        gpio_mutex = osMutexNew(&mutex_attr);
        if (gpio_mutex == NULL) {
            return osErrorResource;
        }
    }
    return osOK;
}

/**
  * @brief  Delete GPIO mutex
  */
static osStatus_t _delete_gpio_mutex(void)
{
    if (gpio_mutex != NULL) {
        osMutexDelete(gpio_mutex);
        gpio_mutex = NULL;
    }
    return osOK;
}

/**
  * @brief  Configure SPI bus pins in Alternate Function mode
  */
static osStatus_t _spi_bus_af_mode(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    /* Configure SCK and MOSI as Alternate Function Push-Pull outputs */
    GPIO_InitStruct.Pin = pin_spi_sck.pin | pin_spi_mosi.pin;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF5_SPI1;
    HAL_GPIO_Init(pin_spi_sck.port, &GPIO_InitStruct);

    /* Configure MISO as Alternate Function input */
    GPIO_InitStruct.Pin = pin_spi_miso.pin;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF5_SPI1;
    HAL_GPIO_Init(pin_spi_sck.port, &GPIO_InitStruct);

    /* Configure CSO as GPIO output */
    GPIO_InitStruct.Pin = pin_spi_cso.pin;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(pin_spi_cso.port, &GPIO_InitStruct);

    /* Set CSO HIGH (inactive) initially */
    HAL_GPIO_WritePin(pin_spi_cso.port, pin_spi_cso.pin, GPIO_PIN_SET);

    return osOK;
}

/**
  * @brief  Configure SPI bus pins in High Impedance mode
  */
static osStatus_t _spi_bus_hiz_mode(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    /* Configure ALL SPI pins as analog input (High-Z) */
    GPIO_InitStruct.Pin = pin_spi_sck.pin | pin_spi_miso.pin | pin_spi_mosi.pin | pin_spi_cso.pin;
    GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(pin_spi_sck.port, &GPIO_InitStruct);

    return osOK;
}

/* Exported functions --------------------------------------------------------*/

/**
  * @brief  Initialize the pin management library
  */
osStatus_t PIN_MGMT_Init(Pin_Mgmt_Config_t* config)
{
    if (config) {
        pin_mgmt_config = *config;
    }
    
    /* Initialize SPI bus as released to FPGA by default */
    spi_bus_acquired = 0;

    /* Create GPIO mutex if RTOS is used */
    if (pin_mgmt_config.use_rtos) {
        return _create_gpio_mutex();
    }

    return osOK;
}

/**
  * @brief  Deinitialize the pin management library
  */
osStatus_t PIN_MGMT_DeInit(void)
{
    /* Delete GPIO mutex */
    _delete_gpio_mutex();

    return osOK;
}

/**
  * @brief  Set pin to HIGH state (with mutex protection)
  */
osStatus_t PIN_Set(const Pin_Descriptor_t* pin)
{
    if (!pin || !pin->port) return osErrorParameter;

    /* Захватываем мьютекс если используется RTOS */
    if (pin_mgmt_config.use_rtos) {
        osStatus_t mutex_status = _create_gpio_mutex();
        if (mutex_status != osOK) return mutex_status;
        osMutexAcquire(gpio_mutex, osWaitForever);
    }

    HAL_GPIO_WritePin(pin->port, pin->pin, GPIO_PIN_SET);

    if (pin_mgmt_config.use_rtos) {
        osMutexRelease(gpio_mutex);
    }

    return osOK;
}

/**
  * @brief  Set pin to LOW state (with mutex protection)
  */
osStatus_t PIN_Reset(const Pin_Descriptor_t* pin)
{
    if (!pin || !pin->port) return osErrorParameter;

    /* Захватываем мьютекс если используется RTOS */
    if (pin_mgmt_config.use_rtos) {
        osStatus_t mutex_status = _create_gpio_mutex();
        if (mutex_status != osOK) return mutex_status;
        osMutexAcquire(gpio_mutex, osWaitForever);
    }

    HAL_GPIO_WritePin(pin->port, pin->pin, GPIO_PIN_RESET);

    if (pin_mgmt_config.use_rtos) {
        osMutexRelease(gpio_mutex);
    }

    return osOK;
}

/**
  * @brief  Toggle pin state (with mutex protection)
  */
osStatus_t PIN_Toggle(const Pin_Descriptor_t* pin)
{
    if (!pin || !pin->port) return osErrorParameter;

    /* Захватываем мьютекс если используется RTOS */
    if (pin_mgmt_config.use_rtos) {
        osStatus_t mutex_status = _create_gpio_mutex();
        if (mutex_status != osOK) return mutex_status;
        osMutexAcquire(gpio_mutex, osWaitForever);
    }

    HAL_GPIO_TogglePin(pin->port, pin->pin);

    if (pin_mgmt_config.use_rtos) {
        osMutexRelease(gpio_mutex);
    }

    return osOK;
}

/**
  * @brief  Read pin state (with mutex protection)
  */
uint8_t PIN_Read(const Pin_Descriptor_t* pin)
{
    if (!pin || !pin->port) return 0;

    uint8_t state;

    /* Захватываем мьютекс если используется RTOS */
    if (pin_mgmt_config.use_rtos) {
        osStatus_t mutex_status = _create_gpio_mutex();
        if (mutex_status != osOK) return 0;
        osMutexAcquire(gpio_mutex, osWaitForever);
    }

    state = (HAL_GPIO_ReadPin(pin->port, pin->pin) == GPIO_PIN_SET) ? 1 : 0;

    if (pin_mgmt_config.use_rtos) {
        osMutexRelease(gpio_mutex);
    }

    return state;
}

/**
  * @brief  Acquire GPIO mutex manually
  */
osStatus_t PIN_GPIO_Mutex_Acquire(uint32_t timeout)
{
    if (!pin_mgmt_config.use_rtos) {
        return osOK;
    }

    if (gpio_mutex == NULL) {
        osStatus_t status = _create_gpio_mutex();
        if (status != osOK) {
            return status;
        }
    }

    return osMutexAcquire(gpio_mutex, timeout);
}

/**
  * @brief  Release GPIO mutex manually
  */
osStatus_t PIN_GPIO_Mutex_Release(void)
{
    if (!pin_mgmt_config.use_rtos) {
        return osOK;
    }

    if (gpio_mutex == NULL) {
        return osErrorResource;
    }

    return osMutexRelease(gpio_mutex);
}

/**
  * @brief  Check if GPIO mutex is locked
  */
uint8_t PIN_GPIO_Mutex_Is_Locked(void)
{
    if (!pin_mgmt_config.use_rtos || gpio_mutex == NULL) {
        return 0;
    }

    osStatus_t status = osMutexAcquire(gpio_mutex, 0);
    if (status == osOK) {
        osMutexRelease(gpio_mutex);
        return 0;
    }

    return 1;
}

/**
  * @brief  Reset FPGA (active low on MR_PROG)
  */
osStatus_t FPGA_Reset_OS(uint32_t reset_time_ms)
{
    /* Используем защищенные функции PIN_ */
    PIN_Reset(&pin_mr_prog);
    PIN_Delay(reset_time_ms);
    PIN_Set(&pin_mr_prog);
    return osOK;
}

/**
  * @brief  Wait for FPGA to become ready
  */
osStatus_t FPGA_Wait_Ready(uint32_t timeout_ms)
{
    uint32_t start_tick = osKernelGetTickCount();
    
    while (!FPGA_Is_Ready()) {
        if ((osKernelGetTickCount() - start_tick) > timeout_ms) {
            return osErrorTimeout;
        }
        PIN_Delay(100);
    }
    
    return osOK;
}

/**
  * @brief  Check if FPGA is ready
  */
uint8_t FPGA_Is_Ready(void)
{
    return PIN_Read(&pin_fpga_done);
}

/**
  * @brief  Check if FPGA is in reset state
  */
uint8_t FPGA_Is_In_Reset(void)
{
    return (PIN_Read(&pin_mr_prog) == 0) ? 1 : 0;
}

/**
  * @brief  Configure SPI bus mode
  */
osStatus_t SPI_Bus_Configure(SPI_Bus_Mode_t mode)
{
    switch (mode) {
        case SPI_BUS_AF_MODE:
            return _spi_bus_af_mode();
        case SPI_BUS_HIZ_MODE:
            return _spi_bus_hiz_mode();
        default:
            return osErrorParameter;
    }
}

/**
  * @brief  Acquire SPI bus for STM32 (THREAD-SAFE)
  */
osStatus_t SPI_Bus_Acquire_For_STM32(void)
{
    osStatus_t status;

    /* Захватываем мьютекс GPIO для защиты */
    status = PIN_GPIO_Mutex_Acquire(osWaitForever);
    if (status != osOK) {
        return status;
    }

    /* Проверяем, не захвачена ли уже шина STM32 */
    if (spi_bus_acquired) {
        PIN_GPIO_Mutex_Release();
        return osOK;  // Уже захвачено
    }

    /* Configure pins for STM32 SPI peripheral */
    status = SPI_Bus_Configure(SPI_BUS_AF_MODE);

    if (status == osOK) {
        spi_bus_acquired = 1;
    }

    PIN_GPIO_Mutex_Release();
    return status;
}

/**
  * @brief  Release SPI bus to FPGA (THREAD-SAFE)
  */
osStatus_t SPI_Bus_Release_To_FPGA(void)
{
    osStatus_t status;

    /* Захватываем мьютекс GPIO для защиты */
    status = PIN_GPIO_Mutex_Acquire(osWaitForever);
    if (status != osOK) {
        return status;
    }

    /* Проверяем, не отпущена ли уже шина FPGA */
    if (!spi_bus_acquired) {
        PIN_GPIO_Mutex_Release();
        return osOK;  // Уже отпущено
    }

    /* Configure all pins as High-Z for FPGA control */
    status = SPI_Bus_Configure(SPI_BUS_HIZ_MODE);

    if (status == osOK) {
        spi_bus_acquired = 0;
    }

    PIN_GPIO_Mutex_Release();
    return status;
}

/**
  * @brief  Hold SPI bus during FPGA reset for STM32 access
  */
osStatus_t SPI_Bus_Hold_For_Reset(void)
{
    /* When FPGA is in reset (MR_PROG = 0), STM32 can access memory */
    if (FPGA_Is_In_Reset()) {
        /* Acquire bus for STM32 */
        return SPI_Bus_Acquire_For_STM32();
    }

    /* FPGA not in reset - cannot hold bus */
    return osError;
}

/**
  * @brief  Check if SPI bus is acquired by STM32 (THREAD-SAFE)
  */
uint8_t SPI_Bus_Is_Acquired(void)
{
    uint8_t acquired;

    /* Захватываем мьютекс для безопасного чтения */
    if (PIN_GPIO_Mutex_Acquire(10) == osOK) {
        acquired = spi_bus_acquired;
        PIN_GPIO_Mutex_Release();
        return acquired;
    }

    return 0;  // В случае ошибки возвращаем 0
}

/**
  * @brief  Check if ST-Link is connected
  */
uint8_t STLINK_Is_Connected(void)
{
    return (PIN_Read(&pin_stlink_detect) == 0) ? 1 : 0;
}

/**
  * @brief  Delay function (RTOS aware)
  */
osStatus_t PIN_Delay(uint32_t ms)
{
    return _pin_delay(ms);
}

/**
  * @brief  Blink a pin
  */
osStatus_t PIN_Blink(const Pin_Descriptor_t* pin, uint8_t count, uint32_t delay_ms)
{
    if (!pin) return osErrorParameter;
    
    for (uint8_t i = 0; i < count; i++) {
        PIN_Set(pin);
        PIN_Delay(delay_ms);
        PIN_Reset(pin);
        PIN_Delay(delay_ms);
    }
    
    return osOK;
}
