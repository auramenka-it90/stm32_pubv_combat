#include "encoding_converter.h"
#include <string.h>
#include <stdlib.h>

/* ========================================================================== */
/*                         CONVERSION TABLE                                   */
/* ========================================================================== */

// UTF-8 to Windows-1251 conversion table for Cyrillic characters
// Format: {UTF8_byte1, UTF8_byte2, W1251_code}
static const uint8_t utf8_to_w1251_table[][3] = {
    // Russian uppercase letters (А-Я)
    {0xD0, 0x90, 0xC0}, // А
    {0xD0, 0x91, 0xC1}, // Б
    {0xD0, 0x92, 0xC2}, // В
    {0xD0, 0x93, 0xC3}, // Г
    {0xD0, 0x94, 0xC4}, // Д
    {0xD0, 0x95, 0xC5}, // Е
    {0xD0, 0x96, 0xC6}, // Ж
    {0xD0, 0x97, 0xC7}, // З
    {0xD0, 0x98, 0xC8}, // И
    {0xD0, 0x99, 0xC9}, // Й
    {0xD0, 0x9A, 0xCA}, // К
    {0xD0, 0x9B, 0xCB}, // Л
    {0xD0, 0x9C, 0xCC}, // М
    {0xD0, 0x9D, 0xCD}, // Н
    {0xD0, 0x9E, 0xCE}, // О
    {0xD0, 0x9F, 0xCF}, // П
    {0xD0, 0xA0, 0xD0}, // Р
    {0xD0, 0xA1, 0xD1}, // С
    {0xD0, 0xA2, 0xD2}, // Т
    {0xD0, 0xA3, 0xD3}, // У
    {0xD0, 0xA4, 0xD4}, // Ф
    {0xD0, 0xA5, 0xD5}, // Х
    {0xD0, 0xA6, 0xD6}, // Ц
    {0xD0, 0xA7, 0xD7}, // Ч
    {0xD0, 0xA8, 0xD8}, // Ш
    {0xD0, 0xA9, 0xD9}, // Щ
    {0xD0, 0xAA, 0xDA}, // Ъ
    {0xD0, 0xAB, 0xDB}, // Ы
    {0xD0, 0xAC, 0xDC}, // Ь
    {0xD0, 0xAD, 0xDD}, // Э
    {0xD0, 0xAE, 0xDE}, // Ю
    {0xD0, 0xAF, 0xDF}, // Я
    
    // Russian lowercase letters (а-я)
    {0xD0, 0xB0, 0xE0}, // а
    {0xD0, 0xB1, 0xE1}, // б
    {0xD0, 0xB2, 0xE2}, // в
    {0xD0, 0xB3, 0xE3}, // г
    {0xD0, 0xB4, 0xE4}, // д
    {0xD0, 0xB5, 0xE5}, // е
    {0xD0, 0xB6, 0xE6}, // ж
    {0xD0, 0xB7, 0xE7}, // з
    {0xD0, 0xB8, 0xE8}, // и
    {0xD0, 0xB9, 0xE9}, // й
    {0xD0, 0xBA, 0xEA}, // к
    {0xD0, 0xBB, 0xEB}, // л
    {0xD0, 0xBC, 0xEC}, // м
    {0xD0, 0xBD, 0xED}, // н
    {0xD0, 0xBE, 0xEE}, // о
    {0xD0, 0xBF, 0xEF}, // п
    {0xD1, 0x80, 0xF0}, // р
    {0xD1, 0x81, 0xF1}, // с
    {0xD1, 0x82, 0xF2}, // т
    {0xD1, 0x83, 0xF3}, // у
    {0xD1, 0x84, 0xF4}, // ф
    {0xD1, 0x85, 0xF5}, // х
    {0xD1, 0x86, 0xF6}, // ц
    {0xD1, 0x87, 0xF7}, // ч
    {0xD1, 0x88, 0xF8}, // ш
    {0xD1, 0x89, 0xF9}, // щ
    {0xD1, 0x8A, 0xFA}, // ъ
    {0xD1, 0x8B, 0xFB}, // ы
    {0xD1, 0x8C, 0xFC}, // ь
    {0xD1, 0x8D, 0xFD}, // э
    {0xD1, 0x8E, 0xFE}, // ю
    {0xD1, 0x8F, 0xFF}, // я
    
    // Special Cyrillic characters
    {0xD0, 0x81, 0xA8}, // Ё
    {0xD1, 0x91, 0xB8}, // ё
    {0xD0, 0x84, 0xAA}, // Є
    {0xD2, 0x90, 0xBA}, // є
    {0xD0, 0x86, 0xB2}, // І
    {0xD1, 0x96, 0xB3}, // і
    {0xD0, 0x87, 0xAF}, // Ї
    {0xD1, 0x97, 0xBF}, // ї
    
    // Common symbols (partial support)
    {0xC2, 0xA7, 0xA7}, // §
    {0xC2, 0xB0, 0xB0}, // °
    {0xC2, 0xB1, 0xB1}, // ±
    {0xC2, 0xB5, 0xB5}, // µ
    {0xC2, 0xB6, 0xB6}, // ¶
    {0xC2, 0xA9, 0xA9}, // ©
    {0xC2, 0xAE, 0xAE}, // ®
    {0xC2, 0xB7, 0xB7}, // ·
    {0xC2, 0xAB, 0xAB}, // «
    {0xC2, 0xBB, 0xBB}, // »
    
    // Terminator
    {0x00, 0x00, 0x00}
};

// Static buffer for conversion functions (not thread-safe)
static char conversion_buffer[256];

/* ========================================================================== */
/*                         HELPER FUNCTIONS                                   */
/* ========================================================================== */

/**
 * @brief Get UTF-8 character length in bytes
 * @param first_byte First byte of UTF-8 character
 * @return Character length in bytes (1-4)
 */
static size_t utf8_char_length(uint8_t first_byte)
{
    if ((first_byte & 0xF8) == 0xF0) return 4;
    if ((first_byte & 0xF0) == 0xE0) return 3;
    if ((first_byte & 0xE0) == 0xC0) return 2;
    return 1;
}

/**
 * @brief Find Windows-1251 code for UTF-8 character
 * @param utf8 Pointer to UTF-8 bytes
 * @param len Length of UTF-8 character in bytes
 * @param consumed Pointer to store bytes consumed (optional)
 * @return Windows-1251 character code, or 0x3F ('?') if not found
 */
static uint8_t find_w1251_code(const char* utf8, size_t len, size_t* consumed)
{
    if (len == 1) {
        // ASCII character
        if (consumed) *consumed = 1;
        return (uint8_t)utf8[0];
    }
    
    if (len == 2) {
        // 2-byte UTF-8 character (Cyrillic in UTF-8)
        uint8_t b1 = (uint8_t)utf8[0];
        uint8_t b2 = (uint8_t)utf8[1];
        
        // Search in conversion table
        for (int i = 0; utf8_to_w1251_table[i][0] != 0; i++) {
            if (utf8_to_w1251_table[i][0] == b1 && 
                utf8_to_w1251_table[i][1] == b2) {
                if (consumed) *consumed = 2;
                return utf8_to_w1251_table[i][2];
            }
        }
    }
    
    // Character not found or unsupported
    if (consumed) *consumed = len;
    return 0x3F; // '?' as replacement character
}

/* ========================================================================== */
/*                         PUBLIC FUNCTIONS                                   */
/* ========================================================================== */

size_t utf8_to_windows1251(char* dest, const char* src, size_t max_len)
{
    if (!dest || !src || max_len == 0) {
        return 0;
    }
    
    size_t dest_idx = 0;
    size_t src_idx = 0;
    
    while (src[src_idx] != '\0' && dest_idx < max_len - 1) {
        uint8_t ch = (uint8_t)src[src_idx];
        
        // ASCII characters (0-127) are the same in both encodings
        if (ch < 0x80) {
            dest[dest_idx++] = src[src_idx++];
            continue;
        }
        
        // Get UTF-8 character length
        size_t utf8_len = utf8_char_length(ch);
        
        // Convert UTF-8 character to Windows-1251
        size_t consumed = 0;
        uint8_t w1251_char = find_w1251_code(&src[src_idx], utf8_len, &consumed);
        
        if (consumed > 0) {
            dest[dest_idx++] = w1251_char;
            src_idx += consumed;
        } else {
            // Skip invalid UTF-8 character
            src_idx += utf8_len;
            if (dest_idx < max_len - 1) {
                dest[dest_idx++] = '?';
            }
        }
    }
    
    // Null-terminate destination string
    dest[dest_idx] = '\0';
    
    return dest_idx;
}

uint8_t utf8_char_to_windows1251(const char* utf8, size_t* consumed)
{
    if (!utf8 || !consumed) {
        return 0x3F; // '?'
    }
    
    uint8_t first_byte = (uint8_t)utf8[0];
    
    // ASCII character
    if (first_byte < 0x80) {
        *consumed = 1;
        return first_byte;
    }
    
    // Get UTF-8 character length
    size_t utf8_len = utf8_char_length(first_byte);
    
    // Find in conversion table
    uint8_t result = find_w1251_code(utf8, utf8_len, consumed);
    
    return result;
}

char* utf8_to_w1251_alloc(const char* utf8_str)
{
    if (!utf8_str) return NULL;
    
    // Calculate maximum possible length
    size_t max_len = strlen(utf8_str) + 1;
    char* result = malloc(max_len);
    
    if (result) {
        // Convert UTF-8 to Windows-1251
        size_t len = utf8_to_windows1251(result, utf8_str, max_len);
        if (len == 0) {
            free(result);
            return NULL;
        }
    }
    
    return result;
}

const char* utf8_to_w1251_static(const char* utf8_str)
{
    if (!utf8_str) return NULL;
    
    // Convert UTF-8 to Windows-1251 using static buffer
    utf8_to_windows1251(conversion_buffer, utf8_str, sizeof(conversion_buffer));
    
    return conversion_buffer;
}

bool is_ascii_string(const char* str)
{
    if (!str) return true;
    
    while (*str) {
        if ((uint8_t)*str > 127) {
            return false;
        }
        str++;
    }
    
    return true;
}

size_t utf8_strlen(const char* str)
{
    if (!str) return 0;
    
    size_t char_count = 0;
    size_t byte_index = 0;
    
    while (str[byte_index] != '\0') {
        byte_index += utf8_char_length((uint8_t)str[byte_index]);
        char_count++;
    }
    
    return char_count;
}

char utf8_to_w1251_char(const char* utf8_char)
{
    size_t consumed;
    uint8_t result = utf8_char_to_windows1251(utf8_char, &consumed);
    return (char)result;
}

/* ========================================================================== */
/*                         TEST/DEBUG FUNCTIONS                               */
/* ========================================================================== */

#ifdef ENCODING_CONVERTER_TEST

#include <stdio.h>

void test_encoding_converter(void)
{
    const char* test_cases[] = {
        "Hello World!",           // ASCII only
        "Привет мир!",           // Russian text
        "Тест 123",              // Mixed text
        "Символы: © ® ± µ",     // Special symbols
        "",                      // Empty string
    };
    
    printf("=== Encoding Converter Test ===\n");
    
    for (int i = 0; i < sizeof(test_cases)/sizeof(test_cases[0]); i++) {
        const char* utf8_str = test_cases[i];
        
        printf("\nTest %d: '%s'\n", i, utf8_str);
        
        // Test static conversion
        const char* w1251_static = utf8_to_w1251_static(utf8_str);
        printf("  Static: ");
        for (size_t j = 0; w1251_static[j] != '\0'; j++) {
            printf("%02X ", (uint8_t)w1251_static[j]);
        }
        printf("\n");
        
        // Test allocated conversion
        char* w1251_alloc = utf8_to_w1251_alloc(utf8_str);
        if (w1251_alloc) {
            printf("  Allocated: %s\n", w1251_alloc);
            free(w1251_alloc);
        }
        
        // Test string length
        printf("  UTF-8 chars: %zu\n", utf8_strlen(utf8_str));
        printf("  Is ASCII: %s\n", is_ascii_string(utf8_str) ? "Yes" : "No");
    }
    
    printf("\n=== Test Complete ===\n");
}

#endif /* ENCODING_CONVERTER_TEST */