/**
 * Project-specific lwIP configuration for MPS2-AN385 demos.
 *
 * lwip/opt.h includes "lwipopts.h" by default; keep all project tweaks here
 * and never modify upstream code under code/.
 */

#ifndef LWIP_LWIPOPTS_H
#define LWIP_LWIPOPTS_H

/* Bare-metal, no OS, raw callback API only. */
#define NO_SYS                      1
#define LWIP_SOCKET                 0
#define LWIP_NETCONN                0
#define LWIP_NETIF_API              0
#define SYS_LIGHTWEIGHT_PROT        0
#define LWIP_TCPIP_CORE_LOCKING     0

/* IPv4 + Ethernet + ARP only (IPv6 and apps like DNS/DHCP off). */
#define LWIP_IPV4                   1
#define LWIP_IPV6                   0
#define LWIP_ARP                    1
#define LWIP_ETHERNET               1
#define LWIP_ICMP                   1
#define LWIP_RAW                    0
#define LWIP_UDP                    1
#define LWIP_TCP                    1
#define LWIP_IGMP                   0
#define LWIP_DNS                    0
#define LWIP_DHCP                   0
#define LWIP_AUTOIP                 0
#define LWIP_SNMP                   0
#define LWIP_STATS                  0
#define LWIP_PPP_SUPPORT            0
#define LWIP_SINGLE_NETIF           1

/* No fragmentation for this small demo. */
#define IP_REASSEMBLY               0
#define IP_FRAG                     0

/* Memory: small static heap + pbuf pool for LAN9118 frames. */
#define MEM_ALIGNMENT               4
#define MEM_SIZE                    4096
#define MEMP_NUM_PBUF               8
#define MEMP_NUM_TCP_PCB            4
#define MEMP_NUM_TCP_PCB_LISTEN     2
#define MEMP_NUM_TCP_SEG            8
#define MEMP_NUM_UDP_PCB            2
#define MEMP_NUM_ARP_QUEUE          8
#define PBUF_POOL_SIZE              8
#define PBUF_POOL_BUFSIZE           1536

/* TCP: modest window/send buffers for a small RAM budget. */
#define TCP_MSS                     536
#define TCP_WND                     (4 * TCP_MSS)
#define TCP_SND_BUF                 (2 * TCP_MSS)
#define TCP_SND_QUEUELEN            ((4 * (TCP_SND_BUF) + (TCP_MSS - 1)) / (TCP_MSS))

/* HTTP server (upstream contrib app) */
#define LWIP_HTTPD_CGI              0
#define LWIP_HTTPD_SSI              0
#define LWIP_HTTPD_DYNAMIC_HEADERS  0
#define LWIP_HTTPD_DYNAMIC_FILE_READ 0
#define LWIP_HTTPD_SUPPORT_POST     0
#define LWIP_HTTPD_SUPPORT_V09      0
#define LWIP_HTTPD_SUPPORT_REQUESTLIST 0
#define LWIP_HTTPD_MAX_REQ_LENGTH   0
#define HTTPD_USE_MEM_POOL          0

/* Avoid pulling in stdio/abort via lwIP assertions on bare metal. */
#define LWIP_NOASSERT               1

#endif /* LWIP_LWIPOPTS_H */
