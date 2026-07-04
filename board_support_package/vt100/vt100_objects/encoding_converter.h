#ifndef ENCODING_CONVERTER_H
#define ENCODING_CONVERTER_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ========================================================================== */
/*                         FUNCTION PROTOTYPES                                */
/* ========================================================================== */

/**
 * @brief Convert UTF-8 string to Windows-1251 encoding
 * @param dest Destination buffer for Windows-1251 string
 * @param src Source UTF-8 string
 * @param max_len Maximum length of destination buffer
 * @return Number of bytes written to dest, or 0 on error
 */
size_t utf8_to_windows1251(char* dest, const char* src, size_t max_len);

/**
 * @brief Get Windows-1251 character from UTF-8 sequence
 * @param utf8 Pointer to UTF-8 sequence (1-4 bytes)
 * @param consumed Pointer to store number of bytes consumed
 * @return Windows-1251 character code, or '?' (0x3F) if not convertible
 */
uint8_t utf8_char_to_windows1251(const char* utf8, size_t* consumed);

/**
 * @brief Convert UTF-8 string to Windows-1251 and allocate memory
 * @param utf8_str UTF-8 string to convert
 * @return Pointer to allocated Windows-1251 string, or NULL on failure
 * @note Caller must free the returned pointer when done
 */
char* utf8_to_w1251_alloc(const char* utf8_str);

/**
 * @brief Convert UTF-8 string to Windows-1251 using static buffer
 * @param utf8_str UTF-8 string to convert
 * @return Pointer to Windows-1251 string in static buffer
 * @note Buffer is shared, not thread-safe
 */
const char* utf8_to_w1251_static(const char* utf8_str);

/**
 * @brief Check if string contains only ASCII characters
 * @param str String to check
 * @return true if all characters are ASCII (0-127)
 */
bool is_ascii_string(const char* str);

/**
 * @brief Get length of UTF-8 string in characters (not bytes)
 * @param str UTF-8 string
 * @return Number of characters in string
 */
size_t utf8_strlen(const char* str);

/**
 * @brief Convert single UTF-8 character to Windows-1251 (simplified)
 * @param utf8_char UTF-8 character (1-4 bytes)
 * @return Windows-1251 character or '?' if not convertible
 */
char utf8_to_w1251_char(const char* utf8_char);

#ifdef __cplusplus
}
#endif

#endif /* ENCODING_CONVERTER_H */