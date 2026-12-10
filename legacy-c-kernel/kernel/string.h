/*
 * OrbitOS Freestanding String & Memory Utilities
 * No standard library dependencies
 */

#ifndef STRING_H
#define STRING_H

#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include "kernel.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Memory Operations
// ============================================================================

void* memcpy(void* dest, const void* src, size_t n);
void* memmove(void* dest, const void* src, size_t n);
void* memset(void* s, int c, size_t n);
int   memcmp(const void* s1, const void* s2, size_t n);

// ============================================================================
// String Operations
// ============================================================================

size_t strlen(const char* s);
int    strcmp(const char* s1, const char* s2);
int    strncmp(const char* s1, const char* s2, size_t n);
char*  strcpy(char* dest, const char* src);
char*  strncpy(char* dest, const char* src, size_t n);
char*  strcat(char* dest, const char* src);
char*  strncat(char* dest, const char* src, size_t n);
char*  strchr(const char* s, int c);
char*  strrchr(const char* s, int c);
size_t strspn(const char* s, const char* accept);
size_t strcspn(const char* s, const char* reject);

// ============================================================================
// Formatted Output (minimal)
// ============================================================================

int snprintf(char* buf, size_t size, const char* fmt, ...);
int vsnprintf(char* buf, size_t size, const char* fmt, va_list args);

// ============================================================================
// Number to String
// ============================================================================

char* itoa(int value, char* str, int base);
char* utoa(unsigned int value, char* str, int base);
char* ltoa(long value, char* str, int base);
char* ultoa(unsigned long value, char* str, int base);
char* lltoa(long long value, char* str, int base);
char* ulltoa(unsigned long long value, char* str, int base);

// ============================================================================
// String to Number
// ============================================================================

int atoi(const char* s);
unsigned long strtoul(const char* s, char** endptr, int base);

#ifdef __cplusplus
}
#endif

#endif // STRING_H