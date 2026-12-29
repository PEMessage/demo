/**
 * Project-specific uIP configuration for MPS2-AN385 demos.
 *
 * This file is picked up by uipopt.h via `#include "uip-conf.h"`.
 * Keep all demo-specific tweaks here; upstream code under code/ is
 * never modified.
 */

#ifndef __UIP_CONF_H__
#define __UIP_CONF_H__

#include <inttypes.h>

typedef uint8_t u8_t;
typedef uint16_t u16_t;
typedef unsigned short uip_stats_t;

#define UIP_CONF_MAX_CONNECTIONS 4
#define UIP_CONF_MAX_LISTENPORTS 4
#define UIP_CONF_BUFFER_SIZE     420
#define UIP_CONF_BYTE_ORDER      UIP_LITTLE_ENDIAN
#define UIP_CONF_LOGGING         1
#define UIP_CONF_UDP             0
#define UIP_CONF_UDP_CHECKSUMS   0
#define UIP_CONF_STATISTICS      1
#define UIP_CONF_IPV6            0

/* Application callback / per-connection state (uip_tcp_appstate_t). */
#include "webserver.h"

#endif /* __UIP_CONF_H__ */
