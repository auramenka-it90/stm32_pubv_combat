/*
 * w25q128.c
 *
 *  Created on: Sep 4, 2025
 *      Author: avramenko_ao
 */

#include "w25q128.h"
#include "pin_mgmt.h"  // Added for pin management


static osMutexId_t static_spi_mutex = NULL;  // CMSIS-RTOS v2 mutex


// Private functions
static void W25Q128_CS_Select(W25Q128_Handle_t *flash);
static void W25Q128_CS_Deselect(W25Q128_Handle_t *flash);
static osStatus_t W25Q128_TransmitReceive(W25Q128_Handle_t *flash, uint8_t *tx_data, uint8_t *rx_data, uint16_t size);
static osStatus_t W25Q128_Transmit(W25Q128_Handle_t *flash, uint8_t *data, uint16_t size);
static osStatus_t W25Q128_LockMutex(W25Q128_Handle_t *flash, uint32_t timeout);
static osStatus_t W25Q128_UnlockMutex(W25Q128_Handle_t *flash);

// Select chip (active LOW)
static void W25Q128_CS_Select(W25Q128_Handle_t *flash) {
    if (flash->use_pin_mgmt) {
        PIN_Reset(&pin_spi_cso);  // Use pin_mgmt for CS control
    } else {
        HAL_GPIO_WritePin(flash->cs_port, flash->cs_pin, GPIO_PIN_RESET);
    }
}

// Deselect chip (inactive HIGH)
static void W25Q128_CS_Deselect(W25Q128_Handle_t *flash) {
    if (flash->use_pin_mgmt) {
        PIN_Set(&pin_spi_cso);  // Use pin_mgmt for CS control
    } else {
        HAL_GPIO_WritePin(flash->cs_port, flash->cs_pin, GPIO_PIN_SET);
    }
}

// Lock SPI access mutex
static osStatus_t W25Q128_LockMutex(W25Q128_Handle_t *flash, uint32_t timeout) {
    if (flash == NULL || flash->spi_mutex == NULL) {
        return osErrorParameter;
    }
    return osMutexAcquire(flash->spi_mutex, timeout);
}

// Unlock SPI access mutex
static osStatus_t W25Q128_UnlockMutex(W25Q128_Handle_t *flash) {
    if (flash == NULL || flash->spi_mutex == NULL) {
        return osErrorParameter;
    }
    return osMutexRelease(flash->spi_mutex);
}

// SPI transmit/receive with mutex protection
static osStatus_t W25Q128_TransmitReceive(W25Q128_Handle_t *flash, uint8_t *tx_data, uint8_t *rx_data, uint16_t size) {
    osStatus_t status = W25Q128_LockMutex(flash, osWaitForever);
    if (status != osOK) {
        return status;
    }

    W25Q128_CS_Select(flash);
    HAL_StatusTypeDef hal_status = HAL_SPI_TransmitReceive(flash->hspi, tx_data, rx_data, size, HAL_MAX_DELAY);
    W25Q128_CS_Deselect(flash);

    W25Q128_UnlockMutex(flash);

    return (hal_status == HAL_OK) ? osOK : osError;
}

// SPI transmit with mutex protection
static osStatus_t W25Q128_Transmit(W25Q128_Handle_t *flash, uint8_t *data, uint16_t size) {
    osStatus_t status = W25Q128_LockMutex(flash, osWaitForever);
    if (status != osOK) {
        return status;
    }

    W25Q128_CS_Select(flash);
    HAL_StatusTypeDef hal_status = HAL_SPI_Transmit(flash->hspi, data, size, HAL_MAX_DELAY);
    W25Q128_CS_Deselect(flash);

    W25Q128_UnlockMutex(flash);

    return (hal_status == HAL_OK) ? osOK : osError;
}

// Read JEDEC ID from flash and store in handle
osStatus_t W25Q128_ReadJEDECID(W25Q128_Handle_t *flash) {
    if (flash == NULL) {
        return osErrorParameter;
    }

    uint8_t tx_data[4] = {W25Q128_CMD_READ_JEDEC_ID, 0x00, 0x00, 0x00};
    uint8_t rx_data[4];

    osStatus_t status = W25Q128_TransmitReceive(flash, tx_data, rx_data, 4);
    if (status != osOK) {
        flash->jedec_valid = 0;
        return status;
    }

    flash->manufacturer_id = rx_data[1];
    flash->memory_type = rx_data[2];
    flash->capacity_id = rx_data[3];
    flash->jedec_valid = 1;

    return osOK;
}

// Get JEDEC ID from handle
osStatus_t W25Q128_GetJEDECID(W25Q128_Handle_t *flash, uint8_t *manufacturer, uint8_t *memory_type, uint8_t *capacity) {
    if (flash == NULL) {
        return osErrorParameter;
    }

    if (!flash->jedec_valid) {
        return osErrorResource;  // JEDEC ID not read yet
    }

    if (manufacturer) *manufacturer = flash->manufacturer_id;
    if (memory_type) *memory_type = flash->memory_type;
    if (capacity) *capacity = flash->capacity_id;

    return osOK;
}

// Check if JEDEC ID is valid
uint8_t W25Q128_IsJEDECValid(W25Q128_Handle_t *flash) {
    if (flash == NULL) {
        return 0;
    }
    return flash->jedec_valid;
}

// Read UID from flash and store in handle
osStatus_t W25Q128_ReadUID(W25Q128_Handle_t *flash) {
    if (flash == NULL) {
        return osErrorParameter;
    }

    uint8_t tx_data[5] = {W25Q128_CMD_READ_UID, 0x00, 0x00, 0x00, 0x00};
    uint8_t rx_data[13];

    osStatus_t status = W25Q128_TransmitReceive(flash, tx_data, rx_data, 13);
    if (status != osOK) {
        flash->uid_valid = 0;
        return status;
    }

    memcpy(flash->unique_id, &rx_data[5], W25Q128_UID_SIZE);
    flash->uid_valid = 1;

    return osOK;
}

// Get UID from handle
osStatus_t W25Q128_GetUID(W25Q128_Handle_t *flash, uint8_t *uid) {
    if (flash == NULL || uid == NULL) {
        return osErrorParameter;
    }

    if (!flash->uid_valid) {
        return osErrorResource;  // UID not read yet
    }

    memcpy(uid, flash->unique_id, W25Q128_UID_SIZE);
    return osOK;
}

// Get pointer to UID (for read-only access)
const uint8_t* W25Q128_GetUIDPtr(W25Q128_Handle_t *flash) {
    if (flash == NULL) {
        return NULL;
    }
    return flash->unique_id;
}

// Check if UID is valid
uint8_t W25Q128_IsUIDValid(W25Q128_Handle_t *flash) {
    if (flash == NULL) {
        return 0;
    }
    return flash->uid_valid;
}

// Initialize flash memory (extended version with pin_mgmt support)
osStatus_t W25Q128_Init_Ex(W25Q128_Handle_t *flash, SPI_HandleTypeDef *hspi, 
                         GPIO_TypeDef *cs_port, uint16_t cs_pin,
                         uint8_t use_pin_mgmt) {
    if (flash == NULL || hspi == NULL) {
        return osErrorParameter;
    }

    memset(flash, 0, sizeof(W25Q128_Handle_t));

    flash->hspi = hspi;
    flash->cs_port = cs_port;
    flash->cs_pin = cs_pin;
    flash->use_pin_mgmt = use_pin_mgmt;
    flash->capacity = W25Q128_FLASH_SIZE;

    // Initialize ID flags
    flash->jedec_valid = 0;
    flash->uid_valid = 0;

    // Configure SPI pins via pin_mgmt if enabled
    if (use_pin_mgmt) {
        osStatus_t pin_status = SPI_Bus_Acquire_For_STM32();
        if (pin_status != osOK) {
            return pin_status;
        }
    }

    // Create mutex for SPI access
    if (static_spi_mutex == NULL) {
        const osMutexAttr_t mutex_attr = W25Q128_MUTEX_ATTR;
        static_spi_mutex = osMutexNew(&mutex_attr);
    }

    if (static_spi_mutex == NULL) {
        if (use_pin_mgmt) {
            SPI_Bus_Release_To_FPGA();  // Release bus on error
        }
        return osErrorResource;
    }
    flash->spi_mutex = static_spi_mutex;

    // Read and verify JEDEC ID
    osStatus_t status = W25Q128_ReadJEDECID(flash);
    if (status != osOK) {
        if (use_pin_mgmt) {
            SPI_Bus_Release_To_FPGA();  // Release bus on error
        }
        return status;
    }

    // Verify JEDEC ID values
    if (flash->manufacturer_id != W25Q128_MANUFACTURER_ID ||
        flash->memory_type != W25Q128_MEMORY_TYPE ||
        flash->capacity_id != W25Q128_CAPACITY) {
        if (use_pin_mgmt) {
            SPI_Bus_Release_To_FPGA();  // Release bus on error
        }
        flash->jedec_valid = 0;
        return osError;
    }

    flash->initialized = 1;

    // Optionally read UID during initialization
    // W25Q128_ReadUID(flash);  // Uncomment if UID is needed at init time

    return osOK;
}

// Initialize flash memory (backward compatible version)
osStatus_t W25Q128_Init(W25Q128_Handle_t *flash, SPI_HandleTypeDef *hspi, 
                       GPIO_TypeDef *cs_port, uint16_t cs_pin) {
    return W25Q128_Init_Ex(flash, hspi, cs_port, cs_pin, 0);  // Default: no pin_mgmt
}

// Initialize with pin_mgmt using predefined pins
osStatus_t W25Q128_Init_With_PinMgmt(W25Q128_Handle_t *flash, SPI_HandleTypeDef *hspi) {
    // Use standard pins from pin_mgmt
    return W25Q128_Init_Ex(flash, hspi, 
                          SP1_FPGA_CSO_GPIO_Port, SP1_FPGA_CSO_Pin,
                          1);  // Use pin_mgmt
}

// Deinitialize flash memory
osStatus_t W25Q128_DeInit(W25Q128_Handle_t *flash) {
    if (flash == NULL || !flash->initialized) {
        return osErrorParameter;
    }

    // Release SPI bus if using pin_mgmt
    if (flash->use_pin_mgmt) {
        SPI_Bus_Release_To_FPGA();
    }

    if (flash->spi_mutex != NULL) {
        osMutexDelete(flash->spi_mutex);
    }

    memset(flash, 0, sizeof(W25Q128_Handle_t));
    return osOK;
}

// Wait for flash to be ready
osStatus_t W25Q128_WaitForReady(W25Q128_Handle_t *flash, uint32_t timeout) {
    if (flash == NULL || !flash->initialized) {
        return osErrorParameter;
    }

    uint32_t start_tick = osKernelGetTickCount();
    uint8_t status;

    do {
        osStatus_t result = W25Q128_ReadStatusRegister(flash, 1, &status);
        if (result != osOK) {
            return result;
        }

        if (!(status & W25Q128_STATUS_BUSY)) {
            return osOK;
        }

        osDelay(1);

    } while ((osKernelGetTickCount() - start_tick) < timeout);

    return osErrorTimeout;
}

// Write enable
osStatus_t W25Q128_WriteEnable(W25Q128_Handle_t *flash) {
    if (flash == NULL || !flash->initialized) {
        return osErrorParameter;
    }

    uint8_t cmd = W25Q128_CMD_WRITE_ENABLE;
    return W25Q128_Transmit(flash, &cmd, 1);
}

// Write disable
osStatus_t W25Q128_WriteDisable(W25Q128_Handle_t *flash) {
    if (flash == NULL || !flash->initialized) {
        return osErrorParameter;
    }

    uint8_t cmd = W25Q128_CMD_WRITE_DISABLE;
    return W25Q128_Transmit(flash, &cmd, 1);
}

// Read status register
osStatus_t W25Q128_ReadStatusRegister(W25Q128_Handle_t *flash, uint8_t reg_num, uint8_t *status) {
    if (flash == NULL || !flash->initialized || status == NULL) {
        return osErrorParameter;
    }

    uint8_t cmd;
    switch (reg_num) {
        case 1: cmd = W25Q128_CMD_READ_STATUS1; break;
        case 2: cmd = W25Q128_CMD_READ_STATUS2; break;
        case 3: cmd = W25Q128_CMD_READ_STATUS3; break;
        default: return osErrorParameter;
    }

    uint8_t tx_data[2] = {cmd, 0x00};
    uint8_t rx_data[2];

    osStatus_t result = W25Q128_TransmitReceive(flash, tx_data, rx_data, 2);
    if (result == osOK) {
        *status = rx_data[1];
    }

    return result;
}

// Write status register (placeholder - needs implementation)
osStatus_t W25Q128_WriteStatusRegister(W25Q128_Handle_t *flash, uint8_t reg_num, uint8_t status) {
    // Implementation required
    return osError;
}

// Read data
osStatus_t W25Q128_ReadData(W25Q128_Handle_t *flash, uint32_t address, uint8_t *data, uint32_t size) {
    if (flash == NULL || !flash->initialized || data == NULL || size == 0) {
        return osErrorParameter;
    }

    if (address + size > flash->capacity) {
        return osErrorParameter;
    }

    uint8_t tx_buffer[4] = {
        W25Q128_CMD_READ_DATA,
        (uint8_t)((address >> 16) & 0xFF),
        (uint8_t)((address >> 8) & 0xFF),
        (uint8_t)(address & 0xFF)
    };

    osStatus_t status = W25Q128_LockMutex(flash, osWaitForever);
    if (status != osOK) {
        return status;
    }

    W25Q128_CS_Select(flash);

    // Send read command and address
    HAL_SPI_Transmit(flash->hspi, tx_buffer, 4, HAL_MAX_DELAY);

    // Receive data
    HAL_StatusTypeDef hal_status = HAL_SPI_Receive(flash->hspi, data, size, HAL_MAX_DELAY);

    W25Q128_CS_Deselect(flash);
    W25Q128_UnlockMutex(flash);

    return (hal_status == HAL_OK) ? osOK : osError;
}

// Fast read
osStatus_t W25Q128_FastRead(W25Q128_Handle_t *flash, uint32_t address, uint8_t *data, uint32_t size) {
    if (flash == NULL || !flash->initialized || data == NULL || size == 0) {
        return osErrorParameter;
    }

    if (address + size > flash->capacity) {
        return osErrorParameter;
    }

    uint8_t tx_buffer[5] = {
        W25Q128_CMD_FAST_READ,
        (uint8_t)((address >> 16) & 0xFF),
        (uint8_t)((address >> 8) & 0xFF),
        (uint8_t)(address & 0xFF),
        0x00 // dummy byte
    };

    osStatus_t status = W25Q128_LockMutex(flash, osWaitForever);
    if (status != osOK) {
        return status;
    }

    W25Q128_CS_Select(flash);

    // Send fast read command, address and dummy byte
    HAL_SPI_Transmit(flash->hspi, tx_buffer, 5, HAL_MAX_DELAY);

    // Receive data
    HAL_StatusTypeDef hal_status = HAL_SPI_Receive(flash->hspi, data, size, HAL_MAX_DELAY);

    W25Q128_CS_Deselect(flash);
    W25Q128_UnlockMutex(flash);

    return (hal_status == HAL_OK) ? osOK : osError;
}

// Page program
osStatus_t W25Q128_PageProgram(W25Q128_Handle_t *flash, uint32_t address, const uint8_t *data, uint32_t size) {
    if (flash == NULL || !flash->initialized || data == NULL || size == 0) {
        return osErrorParameter;
    }

    if (address + size > flash->capacity) {
        return osErrorParameter;
    }

    if (size > W25Q128_PAGE_SIZE) {
        return osErrorParameter;
    }

    // Wait for previous operations to complete
    osStatus_t status = W25Q128_WaitForReady(flash, W25Q128_BUSY_TIMEOUT_MS);
    if (status != osOK) {
        return status;
    }

    // Write enable
    status = W25Q128_WriteEnable(flash);
    if (status != osOK) {
        return status;
    }

    uint8_t tx_buffer[4] = {
        W25Q128_CMD_PAGE_PROGRAM,
        (uint8_t)((address >> 16) & 0xFF),
        (uint8_t)((address >> 8) & 0xFF),
        (uint8_t)(address & 0xFF)
    };

    status = W25Q128_LockMutex(flash, osWaitForever);
    if (status != osOK) {
        return status;
    }

    W25Q128_CS_Select(flash);

    // Send program command and address
    HAL_SPI_Transmit(flash->hspi, tx_buffer, 4, HAL_MAX_DELAY);

    // Send data
    HAL_StatusTypeDef hal_status = HAL_SPI_Transmit(flash->hspi, (uint8_t*)data, size, HAL_MAX_DELAY);

    W25Q128_CS_Deselect(flash);
    W25Q128_UnlockMutex(flash);

    if (hal_status != HAL_OK) {
        return osError;
    }

    // Wait for programming to complete
    return W25Q128_WaitForReady(flash, W25Q128_BUSY_TIMEOUT_MS);
}

// Sector erase
osStatus_t W25Q128_SectorErase(W25Q128_Handle_t *flash, uint32_t address) {
    if (flash == NULL || !flash->initialized) {
        return osErrorParameter;
    }

    if (address >= flash->capacity) {
        return osErrorParameter;
    }

    // Align address to sector boundary
    address = address & ~(W25Q128_SECTOR_SIZE - 1);

    // Wait for previous operations to complete
    osStatus_t status = W25Q128_WaitForReady(flash, W25Q128_BUSY_TIMEOUT_MS);
    if (status != osOK) {
        return status;
    }

    // Write enable
    status = W25Q128_WriteEnable(flash);
    if (status != osOK) {
        return status;
    }

    uint8_t tx_buffer[4] = {
        W25Q128_CMD_SECTOR_ERASE,
        (uint8_t)((address >> 16) & 0xFF),
        (uint8_t)((address >> 8) & 0xFF),
        (uint8_t)(address & 0xFF)
    };

    status = W25Q128_Transmit(flash, tx_buffer, 4);
    if (status != osOK) {
        return status;
    }

    // Wait for erase to complete
    return W25Q128_WaitForReady(flash, W25Q128_TIMEOUT_MS);
}

// Block erase
osStatus_t W25Q128_BlockErase(W25Q128_Handle_t *flash, uint32_t address) {
    if (flash == NULL || !flash->initialized) {
        return osErrorParameter;
    }

    if (address >= flash->capacity) {
        return osErrorParameter;
    }

    // Align address to block boundary
    address = address & ~(W25Q128_BLOCK_SIZE - 1);

    // Wait for previous operations to complete
    osStatus_t status = W25Q128_WaitForReady(flash, W25Q128_BUSY_TIMEOUT_MS);
    if (status != osOK) {
        return status;
    }

    // Write enable
    status = W25Q128_WriteEnable(flash);
    if (status != osOK) {
        return status;
    }

    uint8_t tx_buffer[4] = {
        W25Q128_CMD_BLOCK_ERASE,
        (uint8_t)((address >> 16) & 0xFF),
        (uint8_t)((address >> 8) & 0xFF),
        (uint8_t)(address & 0xFF)
    };

    status = W25Q128_Transmit(flash, tx_buffer, 4);
    if (status != osOK) {
        return status;
    }

    // Wait for erase to complete
    return W25Q128_WaitForReady(flash, W25Q128_TIMEOUT_MS);
}

// Chip erase
osStatus_t W25Q128_ChipErase(W25Q128_Handle_t *flash) {
    if (flash == NULL || !flash->initialized) {
        return osErrorParameter;
    }

    // Wait for previous operations to complete
    osStatus_t status = W25Q128_WaitForReady(flash, W25Q128_BUSY_TIMEOUT_MS);
    if (status != osOK) {
        return status;
    }

    // Write enable
    status = W25Q128_WriteEnable(flash);
    if (status != osOK) {
        return status;
    }

    uint8_t cmd = W25Q128_CMD_CHIP_ERASE;
    status = W25Q128_Transmit(flash, &cmd, 1);
    if (status != osOK) {
        return status;
    }

    // Wait for erase to complete
    return W25Q128_WaitForReady(flash, W25Q128_TIMEOUT_CHIP_ERASE_S * 1000); // 200s timeout for chip erase
}

// Read sector
osStatus_t W25Q128_ReadSector(W25Q128_Handle_t *flash, uint32_t sector, uint8_t *data) {
    if (flash == NULL || !flash->initialized || data == NULL) {
        return osErrorParameter;
    }

    uint32_t address = sector * W25Q128_SECTOR_SIZE;
    if (address >= flash->capacity) {
        return osErrorParameter;
    }

    return W25Q128_ReadData(flash, address, data, W25Q128_SECTOR_SIZE);
}

// Write sector
osStatus_t W25Q128_WriteSector(W25Q128_Handle_t *flash, uint32_t sector, const uint8_t *data) {
    if (flash == NULL || !flash->initialized || data == NULL) {
        return osErrorParameter;
    }

    uint32_t address = sector * W25Q128_SECTOR_SIZE;
    if (address >= flash->capacity) {
        return osErrorParameter;
    }

    // Erase sector first
    osStatus_t status = W25Q128_SectorErase(flash, address);
    if (status != osOK) {
        return status;
    }

    // Write data in pages
    for (uint32_t i = 0; i < W25Q128_SECTOR_SIZE; i += W25Q128_PAGE_SIZE) {
        status = W25Q128_PageProgram(flash, address + i, data + i,
                                   (W25Q128_SECTOR_SIZE - i) < W25Q128_PAGE_SIZE ?
                                   (W25Q128_SECTOR_SIZE - i) : W25Q128_PAGE_SIZE);
        if (status != osOK) {
            return status;
        }
    }

    return osOK;
}

// Erase sector by sector number
osStatus_t W25Q128_EraseSector(W25Q128_Handle_t *flash, uint32_t sector) {
    if (flash == NULL || !flash->initialized) {
        return osErrorParameter;
    }

    uint32_t address = sector * W25Q128_SECTOR_SIZE;
    if (address >= flash->capacity) {
        return osErrorParameter;
    }

    return W25Q128_SectorErase(flash, address);
}

// Erase block by block number
osStatus_t W25Q128_EraseBlock(W25Q128_Handle_t *flash, uint32_t block) {
    if (flash == NULL || !flash->initialized) {
        return osErrorParameter;
    }

    uint32_t address = block * W25Q128_BLOCK_SIZE;
    if (address >= flash->capacity) {
        return osErrorParameter;
    }

    return W25Q128_BlockErase(flash, address);
}

// FreeRTOS task (placeholder)
void W25Q128_Task(void *argument) {
    // Task implementation if needed
}
