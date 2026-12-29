/*
 * uIP clock port for MPS2-AN385.
 *
 * SysTick is configured by the application (see uip_port.c) to fire at
 * CLOCK_SECOND Hz; this file just exposes the tick counter as uIP's
 * clock_time_t.
 */

#include <stdint.h>
#include "clock.h"

static volatile clock_time_t clock_ticks;

void clock_init(void)
{
    clock_ticks = 0;
}

clock_time_t clock_time(void)
{
    return clock_ticks;
}

/* Called from the application's SysTick handler. */
void clock_arch_tick(void)
{
    clock_ticks++;
}
