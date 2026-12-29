/*
 * uIP demo: tiny HTTP server on MPS2-AN385 (QEMU LAN9118 Ethernet).
 *
 * Upstream uIP + upstream webserver app are pulled in by lib/uIP via
 * FetchContent; this file only implements the platform glue (uip_log,
 * SysTick tick source) and the main poll loop, modelled after
 * upstream unix/main.c.
 *
 * Test (QEMU user networking):
 *   make src/uip_webserver run
 *   curl http://127.0.0.1:8080/
 */

#include <stdio.h>
#include "CMSDK_CM3.h"

#include "uip.h"
#include "uip_arp.h"
#include "timer.h"
#include "httpd.h"
#include "httpd-fs.h"

#include "lan9118.h"
#include "uip_port.h"

#define BUF ((struct uip_eth_hdr *)&uip_buf[0])

extern int stdout_init(void);

/* SysTick at CLOCK_SECOND (1 kHz) drives the uIP timer library. */
void SysTick_Handler(void)
{
    clock_arch_tick();
}

/* Called by uIP when UIP_LOGGING is enabled. */
void uip_log(char *m)
{
    printf("[uIP] %s\n", m);
}

static void uip_app_init(void)
{
    uip_ipaddr_t ipaddr;

    /* QEMU user-mode networking defaults: guest 10.0.2.15, gw 10.0.2.2 */
    uip_ipaddr(ipaddr, 10, 0, 2, 15);
    uip_sethostaddr(ipaddr);
    uip_ipaddr(ipaddr, 10, 0, 2, 2);
    uip_setdraddr(ipaddr);
    uip_ipaddr(ipaddr, 255, 255, 255, 0);
    uip_setnetmask(ipaddr);

    httpd_init();
    httpd_fs_init();
}

int main(void)
{
    int i;
    struct timer periodic_timer, arp_timer;

    stdout_init();

    clock_init();
    uip_port_systick_init();

    lan9118_init();
    uip_init();
    uip_arp_init();
    uip_app_init();

    printf("uIP webserver started: http://10.0.2.15/ "
           "(host forward: http://127.0.0.1:8080/)\n");

    timer_set(&periodic_timer, CLOCK_SECOND / 2);
    timer_set(&arp_timer, CLOCK_SECOND * 10);

    while (1) {
        uip_len = lan9118_read();
        if (uip_len > 0) {
            if (BUF->type == htons(UIP_ETHTYPE_IP)) {
                uip_arp_ipin();
                uip_input();
                /* If the above function invocation resulted in data that
                   should be sent out on the network, the global variable
                   uip_len is set to a value > 0. */
                if (uip_len > 0) {
                    uip_arp_out();
                    lan9118_send();
                }
            } else if (BUF->type == htons(UIP_ETHTYPE_ARP)) {
                uip_arp_arpin();
                if (uip_len > 0) {
                    lan9118_send();
                }
            }
        } else if (timer_expired(&periodic_timer)) {
            timer_reset(&periodic_timer);
            for (i = 0; i < UIP_CONNS; i++) {
                uip_periodic(i);
                if (uip_len > 0) {
                    uip_arp_out();
                    lan9118_send();
                }
            }

            if (timer_expired(&arp_timer)) {
                timer_reset(&arp_timer);
                uip_arp_timer();
            }
        }
    }

    return 0;
}
