/**
 * Compiler/platform abstraction for lwIP on MPS2-AN385 (bare-metal GCC).
 *
 * This header is included by lwip/arch.h; platform macros that are not
 * lwIP options belong here (see the comment in arch.h).
 */

#ifndef LWIP_ARCH_CC_H
#define LWIP_ARCH_CC_H

#include <stdint.h>
#include <stdlib.h>

/* Cortex-M3 is little-endian. */
#define BYTE_ORDER LITTLE_ENDIAN

/* No POSIX unistd.h / errno.h on bare-metal newlib. */
#define LWIP_NO_UNISTD_H 1
#define LWIP_NO_LIMITS_H 0
#define LWIP_NO_INTTYPES_H 0
#define LWIP_NO_STDINT_H 0
#define LWIP_NO_STDDEF_H 0
#define LWIP_NO_CTYPE_H 0
#define LWIP_PROVIDE_ERRNO 1

/* Minimal diagnostic/assert hooks: no stdio dependency. */
#define LWIP_PLATFORM_DIAG(x) do { } while (0)
#define LWIP_PLATFORM_ASSERT(x) do { while (1) { } } while (0)

/* Simple LCG for lwIP ISN/port randomisation. */
static inline uint32_t lwip_port_rand(void)
{
    static uint32_t state = 0x12345678U;
    state = state * 1103515245U + 12345U;
    return state;
}
#define LWIP_RAND() lwip_port_rand()

#endif /* LWIP_ARCH_CC_H */
