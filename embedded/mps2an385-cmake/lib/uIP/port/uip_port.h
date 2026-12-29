#ifndef __UIP_PORT_H__
#define __UIP_PORT_H__

#include <stdint.h>
#include "uip.h"
#include "uip_arp.h"
#include "timer.h"

/* SysTick tick counter used as uIP clock (called from SysTick_Handler). */
void clock_arch_tick(void);

/* Set up SysTick to call clock_arch_tick() at CLOCK_SECOND Hz. */
void uip_port_systick_init(void);

#endif /* __UIP_PORT_H__ */
