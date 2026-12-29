/*
 * lwIP demo: tiny HTTP server on MPS2-AN385 (QEMU LAN9118 Ethernet).
 *
 * Upstream lwIP core + upstream httpd app are pulled in by lib/lwIP via
 * FetchContent; this file only implements the platform glue (SysTick tick
 * source) and the main poll loop.
 *
 * Test (QEMU user networking):
 *   make src/lwip_webserver run
 *   curl http://127.0.0.1:8080/
 */

#include <stdio.h>
#include "CMSDK_CM3.h"

#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "lwip/netif.h"
#include "lwip/apps/httpd.h"

#include "lan9118_netif.h"
#include "lwip_port.h"

extern int stdout_init(void);

/* SysTick at 1 kHz drives lwIP's sys_now() and timeout engine. */
void SysTick_Handler(void)
{
    lwip_port_tick();
}

int main(void)
{
    stdout_init();

    lwip_port_systick_init();
    lwip_init();

    lan9118_netif_init();
    httpd_init();

    printf("lwIP webserver started: http://10.0.2.15/ "
           "(host forward: http://127.0.0.1:8080/)\n");

    while (1) {
        lan9118_netif_poll(netif_default);
        sys_check_timeouts();
    }

    return 0;
}
