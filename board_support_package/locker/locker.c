#include "locker.h"
#include "pin_mgmt.h"
#include "board_support_package.h"
#include <string.h>

// Global locker instance
Locker_Handle_t locker_instance;

// Private function declarations
static uint32_t CalculateCRC(const Locker_Data_t *data);
static uint8_t ValidateCRC(const Locker_Data_t *data);
static osStatus_t AcquireSPIBus(void);
static osStatus_t ReleaseSPIBus(void);
static osStatus_t ReadData(void);
static osStatus_t WriteData(void);

// Calculate CRC32 for data structure
static uint32_t CalculateCRC(const Locker_Data_t *data) {
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFF;
    
    for (size_t i = 0; i < (sizeof(Locker_Data_t) - sizeof(uint32_t)); i++) {
        crc ^= (bytes[i] << 24);
        
        for (int j = 0; j < 8; j++) {
            if (crc & 0x80000000) {
                crc = (crc << 1) ^ LOCKER_CRC_POLYNOMIAL;
            } else {
                crc <<= 1;
            }
        }
    }
    
    return crc;
}

// Validate CRC of data structure
static uint8_t ValidateCRC(const Locker_Data_t *data) {
    uint32_t calculated_crc = CalculateCRC(data);
    return (calculated_crc == data->crc);
}

// Acquire SPI bus for STM32
static osStatus_t AcquireSPIBus(void) {
    osStatus_t status;
    
    PIN_Reset(&pin_mr_prog);
    status = SPI_Bus_Acquire_For_STM32();
    if (status != osOK) {
        return status;
    }
    
    PIN_Delay(10);
    return osOK;
}

// Release SPI bus back to FPGA
static osStatus_t ReleaseSPIBus(void) {
    osStatus_t status;
    
    status = SPI_Bus_Release_To_FPGA();
    if (status != osOK) {
        return status;
    }
    
    FPGA_Reset_OS(10);
    return osOK;
}

// Read data from flash memory
static osStatus_t ReadData(void) {
    if (locker_instance.flash == NULL) {
        return osErrorParameter;
    }
    
    uint8_t buffer[LOCKER_STRUCT_SIZE];
    osStatus_t status;
    
    status = AcquireSPIBus();
    if (status != osOK) {
        return status;
    }
    
    status = W25Q128_ReadData(locker_instance.flash, 
                              locker_instance.address,
                              buffer, 
                              LOCKER_STRUCT_SIZE);
    
    ReleaseSPIBus();
    
    if (status != osOK) {
        return status;
    }
    
    memcpy(&locker_instance.data, buffer, sizeof(Locker_Data_t));
    
    if (ValidateCRC(&locker_instance.data)) {
        locker_instance.initialized = 1;
        return osOK;
    } else {
        memset(&locker_instance.data, 0, sizeof(Locker_Data_t));
        locker_instance.initialized = 0;
        return osError;
    }
}

// Write data to flash memory
static osStatus_t WriteData(void) {
    if (locker_instance.flash == NULL) {
        return osErrorParameter;
    }
    
    osStatus_t status;
    
    status = AcquireSPIBus();
    if (status != osOK) {
        return status;
    }
    
    // Erase sector before writing
    status = W25Q128_EraseSector(locker_instance.flash, locker_instance.sector);
    if (status != osOK) {
        ReleaseSPIBus();
        return status;
    }
    
    // Update CRC before writing
    locker_instance.data.crc = CalculateCRC(&locker_instance.data);
    
    uint8_t buffer[LOCKER_STRUCT_SIZE];
    memcpy(buffer, &locker_instance.data, sizeof(Locker_Data_t));
    
    status = W25Q128_PageProgram(locker_instance.flash, 
                                locker_instance.address,
                                buffer, 
                                LOCKER_STRUCT_SIZE);
    
    ReleaseSPIBus();
    
    return status;
}

/*
// Generate random password based on counter and system tick
uint32_t Locker_GenerateRandomPassword(void) {
    // Get current counter value (different each power cycle)
    uint32_t counter = locker_instance.data.counter;
    
    // Get system tick (changes with time)
    extern uint32_t HAL_GetTick(void);
    uint32_t tick = HAL_GetTick();
    
    // Get instance address (unique per instance)
    uint32_t instance_addr = (uint32_t)&locker_instance;
    
    // Get flash address
    uint32_t flash_addr = locker_instance.address;
    
    // Combine all sources
    uint32_t seed = counter * 1664525UL;
    seed ^= tick;
    seed ^= instance_addr;
    seed ^= flash_addr;
    
    // Mixing algorithm
    seed ^= seed >> 15;
    seed = seed * 0x85EBCA6BUL;
    seed ^= seed >> 13;
    seed ^= HAL_GetTick(); // Get fresh tick
    
    // Generate password in range
    uint32_t range = LOCKER_MAX_PASSWORD - LOCKER_MIN_PASSWORD;
    if (range == 0) {
        return LOCKER_MIN_PASSWORD;
    }
    
    uint32_t password = LOCKER_MIN_PASSWORD + (seed % (range + 1));
    
    // Ensure within bounds
    if (password < LOCKER_MIN_PASSWORD) {
        password = LOCKER_MIN_PASSWORD;
    }
    if (password > LOCKER_MAX_PASSWORD) {
        password = LOCKER_MAX_PASSWORD;
    }
    
    return password;
}
*/

uint32_t Locker_GenerateRandomPassword(void) {
    // Check if ADC is available and initialized
    extern ADC_HandleTypeDef hadc1;
    uint8_t adc_available = (hadc1.Instance != NULL && hadc1.State == HAL_ADC_STATE_READY);
    float temp_f = 0.0f;
    uint32_t temp_int = 0;
    uint32_t adc_raw = 0;

    // 1. Primary entropy sources (always available)
    uint32_t counter = locker_instance.data.counter;      // Changes on power cycle
    uint32_t tick = HAL_GetTick();                        // System time
    uint32_t instance_addr = (uint32_t)&locker_instance;  // Memory address
    uint32_t flash_addr = locker_instance.address;        // Flash address

    // 2. Try to get temperature if ADC is available
    if (adc_available) {
        // Read temperature from internal sensor
        temp_f = Read_Temperature();
        temp_int = (uint32_t)(temp_f * 1000);        // Convert to integer

        // Try to get raw ADC value
        if (HAL_ADC_GetState(&hadc1) == HAL_ADC_STATE_REG_EOC) {
            adc_raw = HAL_ADC_GetValue(&hadc1);      // Raw ADC value
        }
    }

    // 3. Mix entropy sources based on availability
    uint32_t seed = counter * 1664525UL;      // LCG multiplier

    // Always mix these sources
    seed ^= tick;
    seed ^= instance_addr;
    seed ^= flash_addr;

    // Mix temperature and ADC only if available
    if (adc_available) {
        seed ^= temp_int;
        seed ^= adc_raw;
    } else {
        // Fallback: use additional time-based entropy
        seed ^= (tick >> 16) * 1103515245UL;
    }

    // 4. First mixing stage
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;

    // 5. Add time after first mixing
    seed ^= HAL_GetTick() * 1103515245UL;

    // 6. If ADC available, add more temperature readings
    if (adc_available) {
        // Small delay for ADC variation
        for (volatile int i = 0; i < 100; i++);

        // Read temperature again
        temp_f = Read_Temperature();
        seed ^= (uint32_t)(temp_f * 10000);

        // Additional mixing with ADC noise
        seed ^= HAL_ADC_GetValue(&hadc1) << 8;
    } else {
        // Fallback: use stack pointer as entropy
        register uint32_t stack_ptr asm ("sp");
        seed ^= stack_ptr;
    }

    // 7. Second mixing stage
    seed = seed * 0x85EBCA6BUL;
    seed ^= seed >> 16;
    seed ^= HAL_GetTick();

    // 8. Generate password in valid range
    uint32_t range = LOCKER_MAX_PASSWORD - LOCKER_MIN_PASSWORD;
    if (range == 0) {
        return LOCKER_MIN_PASSWORD;
    }

    uint32_t password;

    if (adc_available) {
        // Advanced version with temperature-based offset
        uint32_t temp_offset = (uint32_t)((temp_f - 20.0f) * 1000) % (range / 4);
        password = LOCKER_MIN_PASSWORD +
                   (seed % (range - temp_offset)) +
                   temp_offset;
    } else {
        // Simple version without temperature
        password = LOCKER_MIN_PASSWORD + (seed % (range + 1));
    }

    // 9. Ensure password is within bounds
    if (password < LOCKER_MIN_PASSWORD) {
        password = LOCKER_MIN_PASSWORD;
    }
    if (password > LOCKER_MAX_PASSWORD) {
        password = LOCKER_MAX_PASSWORD;
    }

    return password;
}

// Initialize locker module with AUTOMATIC counter increment
osStatus_t Locker_Init(W25Q128_Handle_t *flash, 
                       uint32_t sector,
                       uint32_t address_in_sector,
                       uint32_t initial_threshold,
                       Locker_Callback_t callback) {
    
    if (flash == NULL || !flash->initialized) {
        return osErrorParameter;
    }
    
    // Check address boundaries
    if (address_in_sector + LOCKER_STRUCT_SIZE > W25Q128_SECTOR_SIZE) {
        return osErrorParameter;
    }
    
    // Initialize global instance
    memset(&locker_instance, 0, sizeof(Locker_Handle_t));
    
    locker_instance.flash = flash;
    locker_instance.sector = sector;
    locker_instance.address = sector * W25Q128_SECTOR_SIZE + address_in_sector;
    locker_instance.callback = callback;
    
    // 1) Read existing data from flash
    osStatus_t status = ReadData();
    
    if (status == osOK && ValidateCRC(&locker_instance.data)) {
        // Valid data found
        locker_instance.initialized = 1;
        
        // Check magic number
        if (locker_instance.data.magic != LOCKER_MAGIC_NUMBER) {
            // Invalid magic - treat as uninitialized
            locker_instance.initialized = 0;
            status = osError;
        }
    }
    
    // 2) If data invalid or not found, initialize new
    if (status != osOK || !locker_instance.initialized) {
        // Initialize new data structure
        locker_instance.data.counter = 0;
        locker_instance.data.threshold = initial_threshold;
        locker_instance.data.magic = LOCKER_MAGIC_NUMBER;
        locker_instance.data.password = 0; // Not stored in flash
        locker_instance.data.crc = CalculateCRC(&locker_instance.data);
        locker_instance.initialized = 1;
        
        // Write to flash
        status = WriteData();
        
        if (status != osOK) {
            locker_instance.initialized = 0;
            return status;
        }
    }
    
    // 3) AUTOMATIC INCREMENT on every power-on
    // Check if threshold not reached yet
    if (!Locker_IsThresholdReached()) {
        // Check flash endurance limit
        if (locker_instance.data.counter < LOCKER_COUNTER_MAX) {
            // Increment counter
            locker_instance.data.counter++;
            
            // Save to flash
            status = WriteData();
            
            // Check threshold after increment
            if (status == osOK && Locker_IsThresholdReached() && locker_instance.callback != NULL) {
#ifdef 	_LOCK_CONTROL__ERMISSION_
                locker_instance.callback();
#endif
            }
        }
    }
    
    // 4) Generate runtime password (uses updated counter value)
    locker_instance.runtime_password = Locker_GenerateRandomPassword();
    
    return status;
}

// Deinitialize locker module
osStatus_t Locker_DeInit(void) {
    if (!locker_instance.initialized) {
        return osErrorParameter;
    }
    
    osStatus_t status = Locker_SaveData();
    memset(&locker_instance, 0, sizeof(Locker_Handle_t));
    return status;
}

// Manual increment power-on counter
osStatus_t Locker_Increment(void) {
    if (!locker_instance.initialized) {
        return osErrorParameter;
    }
    
    // Check if threshold already reached
    if (Locker_IsThresholdReached()) {
        return osOK;
    }
    
    // Check flash endurance limit
    if (locker_instance.data.counter >= LOCKER_COUNTER_MAX) {
        return osErrorResource;
    }
    
    // Increment counter
    locker_instance.data.counter++;
    
    // Save to flash
    osStatus_t status = WriteData();
    
    // Check threshold and call callback
    if (status == osOK && Locker_IsThresholdReached() && locker_instance.callback != NULL) {
        locker_instance.callback();
    }
    
    return status;
}

// Save current data to flash
osStatus_t Locker_SaveData(void) {
    if (!locker_instance.initialized) {
        return osErrorParameter;
    }
    
    return WriteData();
}

// Save data with password verification
osStatus_t Locker_SaveDataWithPassword(uint32_t password) {
    if (!locker_instance.initialized) {
        return osErrorParameter;
    }
    
    // Verify against runtime password (stored in RAM)
    if (locker_instance.runtime_password != password) {
        return osErrorParameter;
    }
    
    return WriteData();
}

// Set new password
osStatus_t Locker_SetPassword(uint32_t new_password, uint32_t current_password) {
    if (!locker_instance.initialized) {
        return osErrorParameter;
    }
    
    // Verify current runtime password
    if (locker_instance.runtime_password != current_password) {
        return osErrorParameter;
    }
    
    if (new_password < LOCKER_MIN_PASSWORD || new_password > LOCKER_MAX_PASSWORD) {
        return osErrorParameter;
    }
    
    // Update runtime password (not stored in flash)
    locker_instance.runtime_password = new_password;
    
    return osOK;
}

// Check if threshold is reached
uint8_t Locker_IsThresholdReached(void) {
    if (!locker_instance.initialized) {
        return 0;
    }
    
    return (locker_instance.data.counter >= locker_instance.data.threshold);
}

// Get maximum allowed counter value
uint32_t Locker_GetMaxCounter(void) {
    return LOCKER_COUNTER_MAX;
}

// Get current runtime password
uint32_t Locker_GetPassword(void) {
    return locker_instance.runtime_password;
}
