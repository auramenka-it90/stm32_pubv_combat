/*
 * board_support_package.c
 *
 * Created on: Feb 1, 2026
 * Author: aao19
 */

#include "board_support_package.h"
#include "pin_mgmt.h"
#include "w25q128.h"
#include "terminal.h"
#include "terminal_signals.h"
#include "locker.h"
#include "vt100_uart.h"
#include "vt100_esc.h"
#include "vt100_ticker.h"

// Global hardware test result variable
uint32_t test_hardware_result = _B_TEST_HARDWARE_SUCCESS_;

// STM32 pins configuration
Pin_Mgmt_Config_t pin = {.debug_enabled = 1, .use_rtos = 1};

// FPGA external flash memory handle
W25Q128_Handle_t DD2;


t_vt100_fsm vt100_fsm=	__vt100_init_;




// Callback function when power-on threshold is reached
static void Locker_ThresholdCallback(void) {
    // Disable all interrupts
    __disable_irq();

    // Stop RTOS scheduler if running
    if (pin.use_rtos) {
        osKernelLock();
    }

    // Lock device - infinite loop
    while (1) {
        // Hardware is locked
        // Add NOP instructions to prevent optimization
        __NOP();
        __NOP();
        __NOP();
    }
    
    // Code never reaches here
}



// Initialize all hardware components
uint32_t init_hardware(void) {
    // PINS CONFIGURATION
    // Must be configured before memory
    if (PIN_MGMT_Init(&pin) != osOK) {
        test_hardware_result |= _B_FAULT_PINS_;
    } else {
    	DWT_Init();	/* us delay */
        FPGA_Reset_OS(10);
        SPI_Bus_Release_To_FPGA();
    }
    
   // VT100 FULL INITIALIZATION  + USART2
    if (!vt100_init_complete(true)){
    	 test_hardware_result |= _B_FAULT_VT100_UART_;
    }else{
    	STM32_2_FPGA_OFF();
    	fl_vt100_test=	false;
    }

    // W25Q128 FLASH CONFIGURATION
    // Configure after pins are initialized
    if (test_status_hardware(_B_FAULT_PINS_)) {
        if (W25Q128_Init_With_PinMgmt(&DD2, &hspi1) != osOK) {
            test_hardware_result |= _B_FAULT_W25Q128_;
        } else {
            // Reset FPGA and acquire SPI bus
            PIN_Reset(&pin_mr_prog);
            SPI_Bus_Acquire_For_STM32();

            // Read flash identification
            W25Q128_ReadJEDECID(&DD2);
            W25Q128_ReadUID(&DD2);

            // LOCKER INITIALIZATION
            // Initialize power-on counter with threshold
            // Uses second-to-last sector of flash memory
            uint32_t total_sectors = W25Q128_FLASH_SIZE / W25Q128_SECTOR_SIZE;
            uint32_t second_last_sector = total_sectors - 2;
            
            // Threshold value for this specific board
            const uint32_t BOARD_LOCKER_THRESHOLD = 1000;
            
            // Correct Locker_Init call
            osStatus_t locker_status = Locker_Init(&DD2,                    // flash handle
                                                   second_last_sector,      // sector number
                                                   0,                       // address_in_sector
                                                   BOARD_LOCKER_THRESHOLD,  // initial_threshold
                                                   Locker_ThresholdCallback); // callback
            
            if (locker_status != osOK) {
                test_hardware_result |= _B_FAULT_LOCKER_;
            }
            // Release SPI bus and FPGA reset
            SPI_Bus_Release_To_FPGA();
            PIN_Set(&pin_mr_prog);
            osDelay(100);
        }
    }
    
    // TERMINAL (eAssist) INITIALIZATION
    if (!terminal_init()) {
        test_hardware_result |= _B_FAULT_TERMINAL_;
    }

    return test_hardware_result;
}

// Test if specific hardware module is functional
inline bool test_status_hardware(uint32_t module) {
    return !(get_status_hardware() & module);
}

// Get current hardware status
inline uint32_t get_status_hardware(void) {
    return test_hardware_result;
}

// Check if software reset occurred (call before HAL_Init)
inline bool get_rcc_csr(void) {
    return __HAL_RCC_GET_FLAG(RCC_FLAG_SFTRST);
}

// Perform system reset
void bsp_system_reset(void) {
    HAL_NVIC_SystemReset();
}




/*
 * terminal driver control
 * in wrapper.c 	defined as __weak !!!
*/
void	ten(bool par){
	if	(par){
		USART1_KPA_TE_ON();
		/*delay_us(5);*/
	}else{
		USART1_KPA_TE_OFF();

	}
}

/*
 *	ADC measurement in any task(polling)
 */

float adc_voltage, cpu_temperature;



/*
 *  ADC temperature measurement - non-blocking polling version
 *  Returns immediately, doesn't block for more than timeout_ms
 */

/**
  * @brief  Enhanced internal CPU temperature reading with filtering
  * @param  filter_enable: 1 to enable moving average filter, 0 for raw reading
  * @param  filter_samples: Number of samples for moving average (1-32)
  * @retval Filtered temperature in degrees Celsius
  */
float Read_Temperature_Enhanced(uint8_t filter_enable, uint8_t filter_samples)
{
    HAL_StatusTypeDef status;
    uint32_t adc_value;
    static float filter_buffer[32] = {0};
    static uint8_t filter_idx = 0;
    static uint8_t filter_ready = 0;
    float sum = 0;
    uint8_t i, valid_samples;

    /* Clamp filter samples to valid range */
    if(filter_samples < 1) filter_samples = 1;
    if(filter_samples > 32) filter_samples = 32;

    /* Start ADC conversion */
    HAL_ADC_Start(&hadc1);
    status = HAL_ADC_PollForConversion(&hadc1, 4);

    if(status != HAL_OK) {
        HAL_ADC_Stop(&hadc1);
        cpu_temperature = -999.0f;
        return cpu_temperature;
    }

    /* Get ADC value and calculate voltage */
    adc_value = HAL_ADC_GetValue(&hadc1);
    HAL_ADC_Stop(&hadc1);

    adc_voltage = (float)adc_value * 3.3f / 4095.0f;

    /* Calculate temperature with correct formula */
    cpu_temperature = 25.0f + ((adc_voltage - 0.76f) / 0.0025f);

    /* Apply filtering if enabled */
    if(filter_enable && filter_samples > 1) {
        /* Add to filter buffer */
        filter_buffer[filter_idx] = cpu_temperature;
        filter_idx = (filter_idx + 1) % filter_samples;

        /* Mark filter as ready after collecting enough samples */
        if(!filter_ready && filter_idx == 0) {
            filter_ready = 1;
        }

        /* Calculate moving average */
        if(filter_ready) {
            valid_samples = filter_samples;
        } else {
            valid_samples = filter_idx;
        }

        if(valid_samples > 0) {
            for(i = 0; i < valid_samples; i++) {
                sum += filter_buffer[i];
            }
            cpu_temperature = sum / valid_samples;
        }
    }

    return cpu_temperature;
}

/* Simple wrapper for backward compatibility */
float Read_Temperature(void) {
    return Read_Temperature_Enhanced(1,24);  /* Default: 8-sample filter */
}



// Data Watchpoint and Trace unit initialization procedure
void DWT_Init(void) {
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CYCCNT = 0;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

// Data Watchpoint and Trace unit deinitialization procedure
void DWT_DeInit(void) {
	DWT->CTRL &= ~DWT_CTRL_CYCCNTENA_Msk;
	DWT->CYCCNT = 0;
	CoreDebug->DEMCR &= ~CoreDebug_DEMCR_TRCENA_Msk;
}

// Performs microsecond blocking delay.
void delay_us(const uint32_t us) {
	const uint32_t ticks_needed = us * (SystemCoreClock / 1000000);
	const uint32_t tick_start = DWT->CYCCNT;
	uint32_t ticks_elapsed = 0;
	while (ticks_elapsed < ticks_needed) {
		const uint32_t tick = DWT->CYCCNT;
		if (tick < tick_start) {
			ticks_elapsed = UINT32_MAX - tick_start + tick + 1;
		} else {
			ticks_elapsed = tick - tick_start;
		}
	}
}




/*
 * VT100 FSM Task
 *
 * Управление терминалом VT100 и отображение информации.
 *
 * Состояния:
 * - __vt100_init_:  Инициализация VT100
 * - __vt100_work_:  Бесконечный цикл вывода информации на экран
 *
 * Логика работы:
 * - Если флаг fl_vt100_test = 0: система находится в состоянии __vt100_init_,
 *   UART переключен на внешний канал (STM32_2_FPGA_OFF), вывода нет
 *
 * - Если флаг fl_vt100_test = 1: происходит однократная инициализация,
 *   UART переключается на наш канал (STM32_2_FPGA_ON), выполняется подключение к VT100,
 *   очищается экран, запускается ticker, после чего система ПЕРЕХОДИТ в состояние __vt100_work_
 *
 * - После перехода в __vt100_work_ система работает БЕСКОНЕЧНО:
 *   * ВЫХОД из этого состояния НЕ ПРЕДУСМОТРЕН
 *   * НЕТ проверки fl_vt100_test
 *   * НЕТ переключения UART обратно
 *   * Работает до аппаратного сброса STM32
 *
 * - При аппаратном сбросе STM32:
 *   * Все переменные инициализируются заново
 *   * vt100_fsm = __vt100_init_ (начальное состояние)
 *   * UART переключен на внешний канал (STM32_2_FPGA_OFF)
 *
 * - При аппаратном сбросе FPGA (FPGA_2_STM32_MR() = 0):
 *   * UART переключается на внешний канал (STM32_2_FPGA_OFF)
 *   * vt100_fsm = __vt100_init_
 *   * Система ожидает fl_vt100_test = 1
 *
 * STM32_2_FPGA_OFF() - переключает UART на внешний канал (связь с внешним устройством)
 * STM32_2_FPGA_ON()  - переключает UART на наш канал (связь с VT100 терминалом)
 *
 * Такт задачи: 10 мс
 */

uint32_t vt100_hex;
t_ticker hw_ticker;
uint8_t key_pressed = 0;
char tc[4] = {0};

void vt100_fsm_task(void) {

    /*
     * Аппаратный сброс fpga
     * При MR=0 переключаем UART на внешний канал и делаем аппаратный сброс
     * Выход из task - переключение на внешний UART
     */
    if (!FPGA_2_STM32_MR()) {
        vt100_fsm = __vt100_init_;
        STM32_2_FPGA_OFF();  // переключаем UART на внешний канал
        FPGA_RESET(10);
        osDelay(500);
    }

    switch (vt100_fsm) {

    case __vt100_init_: {
        /* Состояние инициализации
         * Ожидаем fl_vt100_test = 1 для запуска
         * При успехе переходим в work
         * При ошибке - остаёмся в init
         */
        if (!fl_vt100_test) {
            break;
        }
        STM32_2_FPGA_ON();   // переключаем UART на наш канал (связь с VT100)

        uint32_t timeout = 1000;
        while (!vt100_connect(1000) && timeout > 0) {
            osDelay(10);
            timeout -= 10;
        }

        if (timeout > 0 && vt100_present()) {
            _vt100_bold_off_;
            _vt100_wide_;
            vt100_clear_screen();
            osDelay(50);
            vt100_print_string_cursor("Local testing of the interface board", 4, 1);
            if (vt100_ticker_init_utf8(&hw_ticker,
                    "Please, press any key! / Нажмите пожалуйста любую клавишу...",
                    true, 20, 20, 17, 30)) {
                vt100_ticker_start(&hw_ticker);
            }
            vt100_fsm = __vt100_work_;
        }
        break;
    }

    case __vt100_work_: {
        /* БЕСКОНЕЧНОЕ СОСТОЯНИЕ РАБОТЫ
         *
         * ВАЖНО: Из этого состояния НЕТ ВЫХОДА!
         * - НЕТ проверки fl_vt100_test
         * - НЕТ переключения UART обратно на внешний канал
         * - Работает до аппаратного сброса STM32 или FPGA
         *
         * UART остаётся переключенным на наш канал (VT100) БЕСКОНЕЧНО
         */
        static uint8_t last_key = 0;

        // БЕСКОНЕЧНЫЙ вывод данных
        vt100_print_string_cursor("Cpu temperature(Dgr.C)-> ", 4, 3);
        float_2_vt100(cpu_temperature, 2);
        ++vt100_hex;
        vt100_print_string_cursor("Hex counter: ", 4, 4);
        hex_2_vt100(vt100_hex);
        vt100_print_string_cursor("bool test: ", 4, 5);
        bool_2_vt100(vt100_hex & 0x40);

        // Если есть нажатие - запоминаем код
        if (vt100_keys_available()) {
            last_key = vt100_get_key(0);
        }

        // Выводим последнюю нажатую клавишу
        vt100_print_string_cursor("Key pressed: ", 4, 6);
        if (last_key == 0) {
            vt100_print_string("0 (none)           ");
        } else {
            int_2_vt100(last_key);
            switch (last_key) {
                case 1: vt100_print_string(" 'ENTER'"); break;
                case 2: vt100_print_string(" ' MEM.'"); break;
                case 3: vt100_print_string(" ' UP  '"); break;
                case 4: vt100_print_string(" ' DOWN'"); break;
                case 5: vt100_print_string(" ' LEFT'"); break;
                case 6: vt100_print_string(" 'RIGHT'"); break;
                default: vt100_print_string(" 'UNK'"); break;
            }
        }

        // Обработка символа eAssist
        if (tc[0] != symbol) {
            vt100_clear_line(7);
            tc[0] = symbol;
            vt100_print_string_cursor("eAssist symbol: ", 4, 7);
            int_2_vt100(symbol);
            vt100_print_string("     ");
            vt100_print_string(tc);
        }

        vt100_ticker_task(&hw_ticker);
        break;
    }

    default:
        break;
    }

    osDelay(10);
}
