/*
 * Minimal reproducer:
 *   -mslow-flash-data + -fstack-protector on ARM Thumb-2 -> ICE in GCC 10.x
 *   during RTL pass "split2": change_address_1, at emit-rtl.c:2273
 *
 * Trigger conditions (all three required):
 *   1. -mslow-flash-data (needs Thumb-2 CPU with MOVT, e.g. -mcpu=cortex-m3 -mthumb)
 *   2. -fstack-protector (also -strong / -all)
 *   3. local char array >= 8 bytes whose address is taken
 */
extern void sink(void *p);

void f(void)
{
    char buf[8];
    sink(buf);
}
