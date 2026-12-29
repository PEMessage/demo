/*
 * lwIP system glue for MPS2-AN385 bare-metal (NO_SYS=1).
 *
 * lwIP only needs sys_now() in NO_SYS mode; SysTick at 1 kHz is used as the
 * millisecond time base (see lwip_port_systick_init()).
 */

#include <stdint.h>
#include "CMSDK_CM3.h"
#include "lwip/sys.h"
#include "lwip_port.h"

static volatile uint32_t lwip_ticks_ms;

void lwip_port_tick(void)
{
    lwip_ticks_ms++;
}

uint32_t sys_now(void)
{
    return lwip_ticks_ms;
}

void lwip_port_systick_init(void)
{
    lwip_ticks_ms = 0;
    /* SystemCoreClock / 1000 -> 1 ms SysTick interrupt. */
    SysTick_Config(SystemCoreClock / 1000U);
    NVIC_SetPriority(SysTick_IRQn, (1UL << __NVIC_PRIO_BITS) - 1UL);
}
