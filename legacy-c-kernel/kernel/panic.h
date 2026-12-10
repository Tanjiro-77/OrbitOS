/*
 * OrbitOS Kernel Panic Handler
 */

#ifndef PANIC_H
#define PANIC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

__attribute__((noreturn)) void kernel_panic(const char* fmt, ...);

#ifdef __cplusplus
}
#endif

#endif // PANIC_H