/*
 * uIP port glue for MPS2-AN385: SysTick setup.
 */

#include "CMSDK_CM3.h"
#include "uip_port.h"

void uip_port_systick_init(void)
{
    /* CLOCK_SECOND is defined in clock-arch.h (1000 Hz). */
    SysTick_Config(SystemCoreClock / CLOCK_SECOND);
    NVIC_SetPriority(SysTick_IRQn, (1UL << __NVIC_PRIO_BITS) - 1UL);
}
