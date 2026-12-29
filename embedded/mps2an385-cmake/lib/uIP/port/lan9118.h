#ifndef __LAN9118_UIP_H__
#define __LAN9118_UIP_H__

#include <stdint.h>

void lan9118_init(void);
unsigned int lan9118_read(void);
void lan9118_send(void);
void lan9118_get_mac(uint8_t mac[6]);

#endif /* __LAN9118_UIP_H__ */
