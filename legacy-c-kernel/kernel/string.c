/*
 * OrbitOS Freestanding String & Memory Utilities Implementation
 * No standard library dependencies - clean room implementation
 */

#include "string.h"
#include <stdarg.h>

// ============================================================================
// Memory Operations
// ============================================================================

void* memcpy(void* dest, const void* src, size_t n) {
    u8* d = (u8*)dest;
    const u8* s = (const u8*)src;

    // Copy 8 bytes at a time for alignment
    while (n >= 8 && ((uptr)d & 7) == 0 && ((uptr)s & 7) == 0) {
        *(u64*)d = *(const u64*)s;
        d += 8;
        s += 8;
        n -= 8;
    }

    // Copy remaining bytes
    while (n--) {
        *d++ = *s++;
    }
    return dest;
}

void* memmove(void* dest, const void* src, size_t n) {
    u8* d = (u8*)dest;
    const u8* s = (const u8*)src;

    if (d < s) {
        // Forward copy (no overlap or dest before src)
        while (n >= 8 && ((uptr)d & 7) == 0 && ((uptr)s & 7) == 0) {
            *(u64*)d = *(const u64*)s;
            d += 8;
            s += 8;
            n -= 8;
        }
        while (n--) {
            *d++ = *s++;
        }
    } else if (d > s) {
        // Backward copy (dest after src, overlap)
        d += n;
        s += n;
        while (n >= 8 && ((uptr)d & 7) == 0 && ((uptr)s & 7) == 0) {
            d -= 8;
            s -= 8;
            *(u64*)d = *(const u64*)s;
            n -= 8;
        }
        while (n--) {
            *--d = *--s;
        }
    }
    return dest;
}

void* memset(void* s, int c, size_t n) {
    u8* p = (u8*)s;
    u8 val = (u8)c;

    // Align to 8 bytes
    while (n && ((uptr)p & 7)) {
        *p++ = val;
        n--;
    }

    // Fill 8 bytes at a time
    u64 fill = val;
    fill |= fill << 8;
    fill |= fill << 16;
    fill |= fill << 32;

    while (n >= 8) {
        *(u64*)p = fill;
        p += 8;
        n -= 8;
    }

    // Remaining bytes
    while (n--) {
        *p++ = val;
    }
    return s;
}

int memcmp(const void* s1, const void* s2, size_t n) {
    const u8* a = (const u8*)s1;
    const u8* b = (const u8*)s2;

    while (n--) {
        u8 diff = *a++ - *b++;
        if (diff) return diff;
    }
    return 0;
}

// ============================================================================
// String Operations
// ============================================================================

size_t strlen(const char* s) {
    size_t len = 0;
    while (s[len]) len++;
    return len;
}

int strcmp(const char* s1, const char* s2) {
    while (*s1 && *s1 == *s2) {
        s1++;
        s2++;
    }
    return (int)(*(const u8*)s1 - *(const u8*)s2);
}

int strncmp(const char* s1, const char* s2, size_t n) {
    while (n && *s1 && *s1 == *s2) {
        s1++;
        s2++;
        n--;
    }
    if (n == 0) return 0;
    return (int)(*(const u8*)s1 - *(const u8*)s2);
}

char* strcpy(char* dest, const char* src) {
    char* d = dest;
    while ((*d++ = *src++));
    return dest;
}

char* strncpy(char* dest, const char* src, size_t n) {
    char* d = dest;
    while (n && (*d++ = *src++)) n--;
    while (n--) *d++ = '\0';
    return dest;
}

char* strcat(char* dest, const char* src) {
    char* d = dest + strlen(dest);
    while ((*d++ = *src++));
    return dest;
}

char* strncat(char* dest, const char* src, size_t n) {
    char* d = dest + strlen(dest);
    while (n && (*d++ = *src++)) n--;
    *d = '\0';
    return dest;
}

char* strchr(const char* s, int c) {
    while (*s) {
        if (*s == (char)c) return (char*)s;
        s++;
    }
    if (c == '\0') return (char*)s;
    return NULL;
}

char* strrchr(const char* s, int c) {
    const char* last = NULL;
    while (*s) {
        if (*s == (char)c) last = s;
        s++;
    }
    if (c == '\0') return (char*)s;
    return (char*)last;
}

size_t strspn(const char* s, const char* accept) {
    size_t count = 0;
    while (*s) {
        const char* a = accept;
        int found = 0;
        while (*a) {
            if (*s == *a++) { found = 1; break; }
        }
        if (!found) break;
        count++;
        s++;
    }
    return count;
}

size_t strcspn(const char* s, const char* reject) {
    size_t count = 0;
    while (*s) {
        const char* r = reject;
        while (*r) {
            if (*s == *r++) return count;
        }
        count++;
        s++;
    }
    return count;
}

// ============================================================================
// Formatted Output
// ============================================================================

static void append_char(char** buf, size_t* size, size_t* pos, char c) {
    if (*pos + 1 < *size) {
        (*buf)[(*pos)++] = c;
    }
}

static void append_string(char** buf, size_t* size, size_t* pos, const char* s) {
    while (*s && *pos + 1 < *size) {
        (*buf)[(*pos)++] = *s++;
    }
}

static void append_number_padded(char** buf, size_t* size, size_t* pos,
                                 u64 value, int base, int uppercase,
                                 int width, int zero_pad, int is_negative) {
    char digits[32];
    int i = 0;

    if (value == 0) {
        digits[i++] = '0';
    } else {
        while (value > 0) {
            int digit = (int)(value % (u64)base);
            digits[i++] = (digit < 10) ? (char)('0' + digit)
                                       : (char)((uppercase ? 'A' : 'a') + digit - 10);
            value /= (u64)base;
        }
    }

    int pad_count = width - i - (is_negative ? 1 : 0);
    if (is_negative && zero_pad) {
        append_char(buf, size, pos, '-');
    }
    while (pad_count-- > 0) {
        append_char(buf, size, pos, zero_pad ? '0' : ' ');
    }
    if (is_negative && !zero_pad) {
        append_char(buf, size, pos, '-');
    }

    while (i-- > 0 && *pos + 1 < *size) {
        (*buf)[(*pos)++] = digits[i];
    }
}

int vsnprintf(char* buf, size_t size, const char* fmt, va_list args) {
    if (size == 0) return 0;

    size_t pos = 0;
    const char* p = fmt;

    while (*p && pos + 1 < size) {
        if (*p == '%') {
            p++;
            if (!*p) break;

            // Parse flags (simplified)
            int zero_pad = 0;
            int width = 0;
            int length = 0;  // 0 = default, 1 = l, 2 = ll

            if (*p == '0') {
                zero_pad = 1;
                p++;
            }

            while (*p >= '0' && *p <= '9') {
                width = width * 10 + (*p - '0');
                p++;
            }

            while (*p == 'l') {
                if (length < 2) length++;
                p++;
            }
            if (!*p) break;

            switch (*p) {
                case 'd':
                case 'i': {
                    i64 val;
                    if (length >= 2) val = va_arg(args, long long);
                    else if (length == 1) val = va_arg(args, long);
                    else val = va_arg(args, int);

                    if (val < 0) {
                        append_number_padded(&buf, &size, &pos, (u64)(-(val + 1)) + 1ULL, 10, 0, width, zero_pad, 1);
                    } else {
                        append_number_padded(&buf, &size, &pos, (u64)val, 10, 0, width, zero_pad, 0);
                    }
                    break;
                }
                case 'u': {
                    u64 val;
                    if (length >= 2) val = va_arg(args, unsigned long long);
                    else if (length == 1) val = va_arg(args, unsigned long);
                    else val = va_arg(args, unsigned int);
                    append_number_padded(&buf, &size, &pos, val, 10, 0, width, zero_pad, 0);
                    break;
                }
                case 'x': {
                    u64 val;
                    if (length >= 2) val = va_arg(args, unsigned long long);
                    else if (length == 1) val = va_arg(args, unsigned long);
                    else val = va_arg(args, unsigned int);
                    append_number_padded(&buf, &size, &pos, val, 16, 0, width, zero_pad, 0);
                    break;
                }
                case 'X': {
                    u64 val;
                    if (length >= 2) val = va_arg(args, unsigned long long);
                    else if (length == 1) val = va_arg(args, unsigned long);
                    else val = va_arg(args, unsigned int);
                    append_number_padded(&buf, &size, &pos, val, 16, 1, width, zero_pad, 0);
                    break;
                }
                case 'p': {
                    uptr val = va_arg(args, uptr);
                    append_string(&buf, &size, &pos, "0x");
                    append_number_padded(&buf, &size, &pos, (u64)val, 16, 0, 0, 0, 0);
                    break;
                }
                case 's': {
                    const char* str = va_arg(args, const char*);
                    if (!str) str = "(null)";
                    append_string(&buf, &size, &pos, str);
                    break;
                }
                case 'c': {
                    char c = (char)va_arg(args, int);
                    append_char(&buf, &size, &pos, c);
                    break;
                }
                case '%': {
                    append_char(&buf, &size, &pos, '%');
                    break;
                }
                default: {
                    append_char(&buf, &size, &pos, '%');
                    append_char(&buf, &size, &pos, *p);
                    break;
                }
            }
        } else {
            append_char(&buf, &size, &pos, *p);
        }
        p++;
    }

    buf[pos] = '\0';
    return (int)pos;
}

int snprintf(char* buf, size_t size, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int result = vsnprintf(buf, size, fmt, args);
    va_end(args);
    return result;
}

// ============================================================================
// Number to String
// ============================================================================

static char* format_int(char* str, u64 value, int base, int uppercase, int is_negative) {
    char* p = str;

    if (is_negative) {
        *p++ = '-';
    }

    char digits[32];
    int i = 0;

    if (value == 0) {
        digits[i++] = '0';
    } else {
        while (value > 0) {
            int digit = (int)(value % (u64)base);
            digits[i++] = (digit < 10) ? (char)('0' + digit)
                                       : (char)((uppercase ? 'A' : 'a') + digit - 10);
            value /= (u64)base;
        }
    }

    while (i-- > 0) {
        *p++ = digits[i];
    }
    *p = '\0';
    return str;
}

char* itoa(int value, char* str, int base) {
    if (value < 0 && base == 10) {
        return format_int(str, (u64)(-(value + 1)) + 1ULL, base, 0, 1);
    }
    return format_int(str, (u64)(unsigned int)value, base, 0, 0);
}

char* utoa(unsigned int value, char* str, int base) {
    return format_int(str, value, base, 0, 0);
}

char* ltoa(long value, char* str, int base) {
    if (value < 0 && base == 10) {
        return format_int(str, (u64)(-(value + 1)) + 1ULL, base, 0, 1);
    }
    return format_int(str, (u64)(unsigned long)value, base, 0, 0);
}

char* ultoa(unsigned long value, char* str, int base) {
    return format_int(str, value, base, 0, 0);
}

char* lltoa(long long value, char* str, int base) {
    if (value < 0 && base == 10) {
        return format_int(str, (u64)(-(value + 1)) + 1ULL, base, 0, 1);
    }
    return format_int(str, (u64)(unsigned long long)value, base, 0, 0);
}

char* ulltoa(unsigned long long value, char* str, int base) {
    return format_int(str, value, base, 0, 0);
}

// ============================================================================
// String to Number
// ============================================================================

int atoi(const char* s) {
    if (!s) return 0;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    int sign = 1;
    if (*s == '-') {
        sign = -1;
        s++;
    } else if (*s == '+') {
        s++;
    }
    int val = 0;
    while (*s >= '0' && *s <= '9') {
        val = val * 10 + (*s - '0');
        s++;
    }
    return sign * val;
}

unsigned long strtoul(const char* s, char** endptr, int base) {
    if (!s) {
        if (endptr) *endptr = NULL;
        return 0;
    }
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    if (*s == '+') s++;

    if (base == 0) {
        if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
            base = 16;
            s += 2;
        } else if (s[0] == '0') {
            base = 8;
            s++;
        } else {
            base = 10;
        }
    } else if (base == 16 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
    }

    unsigned long val = 0;
    while (*s) {
        int digit = -1;
        if (*s >= '0' && *s <= '9') digit = *s - '0';
        else if (*s >= 'a' && *s <= 'z') digit = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'Z') digit = *s - 'A' + 10;
        if (digit < 0 || digit >= base) break;
        val = val * (unsigned long)base + (unsigned long)digit;
        s++;
    }

    if (endptr) *endptr = (char*)s;
    return val;
}