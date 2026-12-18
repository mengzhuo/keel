/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#ifndef _KEEL_ERR_H
#define _KEEL_ERR_H
#include <features.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

void warn(const char *, ...);
void vwarn(const char *, va_list);
void warnx(const char *, ...);
void vwarnx(const char *, va_list);

_Noreturn void err(int, const char *, ...);
_Noreturn void verr(int, const char *, va_list);
_Noreturn void errx(int, const char *, ...);
_Noreturn void verrx(int, const char *, va_list);

#ifdef __cplusplus
}
#endif

/* musl 1.2.6 per-header compatibility macros */
#define __BYTE_ORDER 1234
#define va_start(v, l) __builtin_va_start(v,l)
#define va_arg(v, l) __builtin_va_arg(v,l)
#define va_end(v) __builtin_va_end(v)
#define __LITTLE_ENDIAN 1234
#define va_copy(d, s) __builtin_va_copy(d,s)
#define __LONG_MAX 0x7fffffffffffffffL
#define __BIG_ENDIAN 4321
#endif
