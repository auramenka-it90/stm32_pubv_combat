#ifndef INC_LOCKER_H_
#define INC_LOCKER_H_

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include "cmsis_os2.h"
#include "w25q128.h"
#include "pin_mgmt.h"

// Flash endurance: 100,000 cycles, use 90% for safety
#define LOCKER_SECTOR_ENDURANCE    100000
#define LOCKER_SAFETY_MARGIN       0.9f
#define LOCKER_COUNTER_MAX         ((uint32_t)(LOCKER_SECTOR_ENDURANCE * LOCKER_SAFETY_MARGIN))

// Structure size in bytes
#define LOCKER_STRUCT_SIZE         20

// CRC polynomial (CRC-32)
#define LOCKER_CRC_POLYNOMIAL      0x04C11DB7

// Minimum and maximum password values
#define LOCKER_MIN_PASSWORD        0x00001000UL
#define LOCKER_MAX_PASSWORD        0xFFFFFFF0UL

// Magic number to identify initialization
#define LOCKER_MAGIC_NUMBER        0x4C4F434BUL

// Callback type for threshold notification
typedef void (*Locker_Callback_t)(void);

// Counter data structure (stored in flash)
#pragma pack(push, 1)
typedef struct {
    uint32_t counter;      // Power-on counter
    uint32_t threshold;    // Threshold value
    uint32_t password;     // Reserved for compatibility (always 0 in flash)
    uint32_t magic;        // Magic number for validation
    uint32_t crc;          // CRC32 checksum
} Locker_Data_t;
#pragma pack(pop)

// Locker context structure
typedef struct {
    W25Q128_Handle_t *flash;      // Flash memory handle
    uint32_t sector;               // Flash sector number
    uint32_t address;              // Address in flash
    Locker_Data_t data;            // Data stored in flash
    Locker_Callback_t callback;    // Threshold callback function
    uint8_t initialized;           // Initialization flag
    uint32_t runtime_password;     // Password stored only in RAM
} Locker_Handle_t;

// Global locker instance
extern Locker_Handle_t locker_instance;

// Direct access macros
#define LOCKER_COUNTER         (locker_instance.data.counter)
#define LOCKER_THRESHOLD       (locker_instance.data.threshold)
#define LOCKER_PASSWORD        (locker_instance.runtime_password)
#define LOCKER_INITIALIZED     (locker_instance.initialized)

// Public API functions

/**
 * @brief Initialize locker module with automatic counter increment
 * @param flash Flash memory handle
 * @param sector Flash sector number
 * @param address_in_sector Address within sector
 * @param initial_threshold Initial threshold value
 * @param callback Callback function for threshold notification
 * @return osStatus_t Operation status
 */
osStatus_t Locker_Init(W25Q128_Handle_t *flash, 
                       uint32_t sector,
                       uint32_t address_in_sector,
                       uint32_t initial_threshold,
                       Locker_Callback_t callback);

/**
 * @brief Deinitialize locker module
 * @return osStatus_t Operation status
 */
osStatus_t Locker_DeInit(void);

/**
 * @brief Increment power-on counter (manual)
 * @return osStatus_t Operation status
 */
osStatus_t Locker_Increment(void);

/**
 * @brief Save current data to flash
 * @return osStatus_t Operation status
 */
osStatus_t Locker_SaveData(void);

/**
 * @brief Save data with password verification
 * @param password Password for verification
 * @return osStatus_t Operation status
 */
osStatus_t Locker_SaveDataWithPassword(uint32_t password);

/**
 * @brief Set new runtime password
 * @param new_password New password
 * @param current_password Current password for verification
 * @return osStatus_t Operation status
 */
osStatus_t Locker_SetPassword(uint32_t new_password, uint32_t current_password);

// Helper functions

/**
 * @brief Check if threshold is reached
 * @return uint8_t 1 if threshold reached, 0 otherwise
 */
uint8_t Locker_IsThresholdReached(void);

/**
 * @brief Get maximum allowed counter value
 * @return uint32_t Maximum counter value
 */
uint32_t Locker_GetMaxCounter(void);

/**
 * @brief Generate random password based on counter
 * @return uint32_t Generated password
 */
uint32_t Locker_GenerateRandomPassword(void);

/**
 * @brief Get current runtime password
 * @return uint32_t Current runtime password
 */
uint32_t Locker_GetPassword(void);

#ifdef __cplusplus
}
#endif

#endif /* INC_LOCKER_H_ */