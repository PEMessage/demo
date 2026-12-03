/*
 * hello_ramfunc - execute a function from RAM
 *
 * How it works (no startup file changes needed):
 *
 *   1. RAMFUNC puts the function in its own input section:
 *          .section .ramfunc,"ax"
 *
 *   2. lib/CMSDK_CM3/Source/gcc_arm.ld collects that input section into the
 *      .ramfunc output section, with its VMA (run address) in RAM and its
 *      LMA (load address) in FLASH:
 *          .ramfunc : { ... } > RAM AT > FLASH
 *      The script also adds a third .copy.table entry for this section.
 *
 *   3. The CMSIS entry code (__cmsis_start in cmsis_gcc.h) walks
 *      .copy.table and copies every entry from FLASH to RAM before it
 *      calls _start(), and therefore long before main() runs.
 *
 * So all you have to do is tag a function with RAMFUNC (and make sure it
 * is actually referenced, otherwise --gc-sections drops it).
 */
#include <stdio.h>
#include <stdint.h>
#include <inttypes.h>

#include "CMSDK_CM3.h"          /* __DSB / __ISB */

#define RAMFUNC __attribute__((noinline, section(".ramfunc")))

extern int stdout_init(void);

/* Symbols provided by the linker script. */
extern char __ramfunc_start__;
extern char __ramfunc_end__;

/* A normal function: stays in FLASH. */
__attribute__((noinline))
static int flash_add(int a, int b)
{
    return a + b;
}

/* A normal C function that will be copied to RAM before main(). */
RAMFUNC int ram_add(int a, int b)
{
    return a + b;
}

/* A FLASH function used to prove a RAM function can call it. */
__attribute__((noinline))
static int flash_mul(int a, int b)
{
    return a * b;
}

/*
 * A RAM function calling both FLASH functions and other RAM functions.
 * The linker inserts a veneer where a direct BL cannot reach, but that is
 * invisible to the C code.
 */
RAMFUNC int ram_calc(int a, int b)
{
    return flash_add(a, b) + flash_mul(a, b) + ram_add(a, b);
}

/*
 * Hand-written so the encoding is predictable: the first instruction is
 * exactly one 16-bit "movs r0, #7", which we patch in main() below.
 */
RAMFUNC __attribute__((naked)) int ram_return_7(void)
{
    __asm volatile ("movs r0, #7");
    __asm volatile ("bx lr");
}

/* A delay loop that executes from RAM. */
RAMFUNC void ram_delay(volatile uint32_t loops)
{
    while (loops--) {
        __asm volatile ("nop");
    }
}

/* movs r0, #imm8 is encoded as 0x2000 | imm8 (Thumb). */
static void patch_first_insn(uint16_t insn)
{
    volatile uint16_t *code =
        (volatile uint16_t *)((uint32_t)(uintptr_t)ram_return_7 & ~1u);

    *code = insn;

    /* Make sure the CPU sees the new instruction. */
    __DSB();
    __ISB();
}

static void print_location(const char *name, const void *fn)
{
    uint32_t addr = (uint32_t)(uintptr_t)fn & ~1u;  /* drop Thumb bit */
    const char *region = (addr >= 0x20000000u) ? "RAM" : "FLASH";

    printf("  %-14s 0x%08" PRIx32 "  %s\n", name, addr, region);
}

int main(void)
{
    stdout_init();

    printf("\n=== hello_ramfunc ===\n\n");

    printf("function locations:\n");
    print_location("flash_add", (const void *)flash_add);
    print_location("ram_add", (const void *)ram_add);
    print_location("ram_calc", (const void *)ram_calc);
    print_location("ram_return_7", (const void *)ram_return_7);
    print_location("ram_delay", (const void *)ram_delay);
    print_location("main", (const void *)main);

    printf("\n.ramfunc section at runtime: 0x%08" PRIx32 " .. 0x%08" PRIx32
           " (%u bytes)\n",
           (uint32_t)(uintptr_t)&__ramfunc_start__,
           (uint32_t)(uintptr_t)&__ramfunc_end__,
           (unsigned)(&__ramfunc_end__ - &__ramfunc_start__));

    printf("\nflash_add(20, 22) = %d\n", flash_add(20, 22));
    printf("ram_add(20, 22)   = %d\n", ram_add(20, 22));
    printf("ram_calc(20, 22)  = %d  (RAM fn calls FLASH and RAM fns)\n",
           ram_calc(20, 22));

    printf("\nram_return_7() = %d (original code)\n", ram_return_7());

    /* Overwrite "movs r0, #7" with "movs r0, #42" in RAM. */
    patch_first_insn(0x2000 | 42);
    printf("patched first instruction in RAM: ram_return_7() = %d\n",
           ram_return_7());

    /* Put it back. */
    patch_first_insn(0x2000 | 7);
    printf("restored: ram_return_7() = %d\n", ram_return_7());

    printf("\nrunning the delay loop from RAM once...\n");
    ram_delay(1000000);
    printf("done.\n");

    for (;;) {
        __asm volatile ("nop");
    }
}
