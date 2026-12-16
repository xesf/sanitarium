/*
 * sanitarium.h - types and helpers shared by every module.
 *
 * The engine is plain C99 with no dependencies beyond the C library. Each
 * host has a backend in src/platforms/ behind platform.h.
 *
 * Original routines are named in a comment above their reimplementation as
 *   sntrm.exe 0x<address> <IDA name>
 * so every function can be checked against the disassembly.
 */

#ifndef SAN_SANITARIUM_H
#define SAN_SANITARIUM_H

#include <stddef.h>
#include <stdint.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef uint64_t u64;

#ifndef SAN_VERSION
#define SAN_VERSION "dev"
#endif

#define SAN_ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define SAN_MIN(a, b) ((a) < (b) ? (a) : (b))
#define SAN_MAX(a, b) ((a) > (b) ? (a) : (b))
#define SAN_CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))

/* A compile time check in C99 (no _Static_assert): a negative array size
 * fails the build. Used to pin record offsets to the original layout. */
#define SAN_STATIC_ASSERT(cond, name) typedef char san_static_assert_##name[(cond) ? 1 : -1]

/* The data files are little endian. Read them through these, never by
 * casting a pointer to a struct, so big endian hosts and strict alignment
 * work too. */
static inline u16 rd_u16(const u8 *p)
{
    return (u16)(p[0] | (p[1] << 8));
}

static inline s16 rd_s16(const u8 *p)
{
    return (s16)rd_u16(p);
}

static inline u32 rd_u32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static inline s32 rd_s32(const u8 *p)
{
    return (s32)rd_u32(p);
}

static inline void wr_u16(u8 *p, u16 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
}

static inline void wr_u32(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

static inline void wr_s32(u8 *p, s32 v)
{
    wr_u32(p, (u32)v);
}

/* x86 `sar`: arithmetic shift right, rounding toward minus infinity, for
 * values that can be negative (C leaves >> on them to the compiler). */
static inline int san_sar(int v, int n)
{
    return v >= 0 ? v >> n : -((-v - 1) >> n) - 1;
}

/* Fatal error: shows a message box on hosts that have one, then exits.
 * Replaces Utils_fatalError (sntrm.exe 0x430280). */
void san_fatal(const char *format, ...);

/* Diagnostic output on stderr, enabled with SAN_DEBUG=1. */
void san_log(const char *format, ...);

#endif /* SAN_SANITARIUM_H */
