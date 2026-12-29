#ifndef __LAN9118_NETIF_H__
#define __LAN9118_NETIF_H__

#include "lwip/netif.h"

void lan9118_netif_init(void);
void lan9118_netif_poll(struct netif *netif);
void lan9118_netif_get_mac(uint8_t mac[6]);

#endif /* __LAN9118_NETIF_H__ */
