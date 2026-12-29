#ifndef __LWIP_PORT_H__
#define __LWIP_PORT_H__

#include <stdint.h>

/* Millisecond tick counter used by lwIP sys_now() (called from SysTick_Handler). */
void lwip_port_tick(void);

/* Configure SysTick to call lwip_port_tick() every 1 ms. */
void lwip_port_systick_init(void);

#endif /* __LWIP_PORT_H__ */
