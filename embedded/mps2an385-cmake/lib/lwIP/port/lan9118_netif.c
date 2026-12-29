/*
 * Minimal polled LAN9118 Ethernet netif driver for the MPS2-AN385 board.
 *
 * Mirrors lib/uIP/port/lan9118_uip.c: the same QEMU LAN9118 MMIO block at
 * 0x40200000 is used, but packets are exchanged as lwIP pbufs instead of the
 * single uip_buf.  No interrupts: main() polls lan9118_netif_poll(), which
 * reads a frame and hands it to netif->input (ethernet_input).
 */

#include <stdint.h>
#include <string.h>

#include "lwip/opt.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/etharp.h"
#include "netif/ethernet.h"

#include "lan9118_netif.h"

/* ------------------------------------------------------------------ */
/* Base address and MMIO access                                       */
/* ------------------------------------------------------------------ */

#define LAN9118_BASE        0x40200000UL  /* MPS2-AN385 Ethernet MMIO base */
#define REG(offset)         (*(volatile uint32_t *)(LAN9118_BASE + (offset)))

/* ------------------------------------------------------------------ */
/* FIFO port offsets (aliased 32-bit FIFO registers, not CSRs)        */
/* ------------------------------------------------------------------ */

#define RX_FIFO_PORT        0x00  /* RX data FIFO: read 32-bit words  */
#define TX_FIFO_PORT        0x20  /* TX data FIFO: write 32-bit words */
#define RX_STATUS_FIFO_PORT 0x40  /* RX status FIFO: read + pop       */
#define TX_STATUS_FIFO_PORT 0x48  /* TX status FIFO: read + pop       */

/* ------------------------------------------------------------------ */
/* CSR register offsets                                               */
/* ------------------------------------------------------------------ */

#define CSR_INT_STS      0x58  /* Interrupt status (write 1 to clear)      */
#define CSR_INT_EN       0x5C  /* Interrupt enable mask                    */
#define CSR_BYTE_TEST    0x64  /* Byte test register (0x87654321 when up)  */
#define CSR_RX_CFG       0x6C  /* RX configuration                         */
#define CSR_TX_CFG       0x70  /* TX configuration                         */
#define CSR_HW_CFG       0x74  /* Hardware configuration                   */
#define CSR_RX_DP_CTRL   0x78  /* RX data path control                     */
#define CSR_RX_FIFO_INF  0x7C  /* RX FIFO information                      */
#define CSR_TX_FIFO_INF  0x80  /* TX FIFO information                      */
#define CSR_MAC_CSR_CMD  0xA4  /* MAC CSR access command                   */
#define CSR_MAC_CSR_DATA 0xA8  /* MAC CSR access data                      */

/* ------------------------------------------------------------------ */
/* MAC CSR register numbers (via CSR_MAC_CSR_CMD/DATA)                */
/* ------------------------------------------------------------------ */

#define MAC_CR      1  /* MAC control register          */
#define MAC_ADDRH   2  /* MAC address bytes 4-5         */
#define MAC_ADDRL   3  /* MAC address bytes 0-3         */

/* MAC_CR fields */
#define MAC_CR_PRMS 0x00040000U  /* bit 18: promiscuous receive */
#define MAC_CR_TXEN 0x00000008U  /* bit 3: transmitter enable   */
#define MAC_CR_RXEN 0x00000004U  /* bit 2: receiver enable      */

/* MAC_CSR_CMD fields */
#define MAC_CSR_CMD_BUSY      0x80000000U  /* bit 31: command in progress */
#define MAC_CSR_CMD_READ      0x40000000U  /* bit 30: 1=read, 0=write     */
#define MAC_CSR_CMD_ADDR_MASK 0x0000000FU  /* bits 3..0: MAC CSR index    */

/* HW_CFG fields */
#define HW_CFG_SRST 0x00000001U  /* bit 0: soft reset (self-clearing) */

/* INT_STS fields */
#define INT_STS_ALL 0xFFFFFFFFU  /* all interrupt status bits (write to clear) */

/* TX_CFG fields */
#define TX_CFG_TX_ON 0x00000002U  /* bit 1: transmitter on */

/* TX command A/B fields (written to TX_FIFO_PORT) */
#define TX_CMD_A_FIRST_SEG   0x00002000U  /* bit 13: first segment of frame */
#define TX_CMD_A_LAST_SEG    0x00001000U  /* bit 12: last segment of frame  */
#define TX_CMD_A_BUF_SIZE    0x000007FFU  /* bits 10..0: buffer size        */
#define TX_CMD_B_BYTE_LEN    0x000007FFU  /* bits 10..0: packet byte length */
#define LAN9118_TX_MAX_FRAME 0x000007FFU  /* max frame size in TX command   */

/* RX_CFG fields */
#define RX_CFG_RX_END_ALGN4 0x00000000U  /* bits 31..30 = 0: 4-byte end alignment */

/* RX status word fields (read from RX_STATUS_FIFO_PORT) */
#define RX_STS_PKT_LEN_SHIFT 16          /* bits 29..16: packet length   */
#define RX_STS_PKT_LEN_MASK  0x3FFF0000U /* mask for packet length       */
#define RX_STS_ES            0x00008000U /* bit 15: error summary        */

/* RX data path control */
#define RX_DP_CTRL_RX_FFWD 0x80000000U  /* bit 31: skip to next packet */

/* RX/TX FIFO information */
#define RX_FIFO_INF_RXSUSED_MASK 0x00FF0000U /* bits 23..16: RX status FIFO used */

/* ------------------------------------------------------------------ */
/* Frame/FIFO geometry constants                                      */
/* ------------------------------------------------------------------ */

#define LAN9118_FCS_LEN        4    /* bytes of FCS appended per frame       */
#define LAN9118_RX_FCS_WORDS   1    /* extra RX FIFO words holding FCS       */
#define LAN9118_FIFO_WORD_SIZE 4    /* FIFO word size in bytes               */
#define LAN9118_MAC_LEN        6    /* MAC address length in bytes           */
#define LAN9118_BYTE_BITS      8    /* bits per address byte                 */
#define LAN9118_BYTE_MASK      0xFFU /* mask for one address byte            */
#define LAN9118_RESET_POLLS    1000 /* HW_CFG.SRST poll iterations           */
#define LAN9118_MTU            1500 /* Ethernet MTU                          */

static struct netif lan9118_netif;
static uint8_t mac_addr[LAN9118_MAC_LEN] = {0x52, 0x54, 0x00, 0x12, 0x34, 0x56};
static uint8_t tx_buf[LAN9118_TX_MAX_FRAME];

static void mac_write(uint32_t reg, uint32_t val)
{
    REG(CSR_MAC_CSR_DATA) = val;
    REG(CSR_MAC_CSR_CMD) = MAC_CSR_CMD_BUSY | (reg & MAC_CSR_CMD_ADDR_MASK);
    while (REG(CSR_MAC_CSR_CMD) & MAC_CSR_CMD_BUSY) {
    }
}

static uint32_t mac_read(uint32_t reg)
{
    REG(CSR_MAC_CSR_CMD) = MAC_CSR_CMD_READ | MAC_CSR_CMD_BUSY |
                           (reg & MAC_CSR_CMD_ADDR_MASK);
    while (REG(CSR_MAC_CSR_CMD) & MAC_CSR_CMD_BUSY) {
    }
    return REG(CSR_MAC_CSR_DATA);
}

static void lan9118_hw_init(void)
{
    uint32_t mac_lo, mac_hi;

    /* Software reset (HW_CFG.SRST, self-clearing). */
    REG(CSR_HW_CFG) = HW_CFG_SRST;
    for (volatile uint32_t i = 0; i < LAN9118_RESET_POLLS; i++) {
        if ((REG(CSR_HW_CFG) & HW_CFG_SRST) == 0) {
            break;
        }
    }

    /* Read byte-test to let the PHY/link settle (QEMU completes instantly). */
    (void)REG(CSR_BYTE_TEST);

    /* Disable interrupts and clear pending status (polled driver). */
    REG(CSR_INT_EN) = 0;
    REG(CSR_INT_STS) = INT_STS_ALL;

    /* Read the MAC address programmed by QEMU; fall back to default. */
    mac_lo = mac_read(MAC_ADDRL);
    mac_hi = mac_read(MAC_ADDRH);
    if ((mac_lo | mac_hi) != 0) {
        mac_addr[0] = (uint8_t)(mac_lo & LAN9118_BYTE_MASK);
        mac_addr[1] = (uint8_t)((mac_lo >> (1 * LAN9118_BYTE_BITS)) & LAN9118_BYTE_MASK);
        mac_addr[2] = (uint8_t)((mac_lo >> (2 * LAN9118_BYTE_BITS)) & LAN9118_BYTE_MASK);
        mac_addr[3] = (uint8_t)((mac_lo >> (3 * LAN9118_BYTE_BITS)) & LAN9118_BYTE_MASK);
        mac_addr[4] = (uint8_t)(mac_hi & LAN9118_BYTE_MASK);
        mac_addr[5] = (uint8_t)((mac_hi >> (1 * LAN9118_BYTE_BITS)) & LAN9118_BYTE_MASK);
    } else {
        mac_write(MAC_ADDRL, (uint32_t)mac_addr[0] |
                  ((uint32_t)mac_addr[1] << (1 * LAN9118_BYTE_BITS)) |
                  ((uint32_t)mac_addr[2] << (2 * LAN9118_BYTE_BITS)) |
                  ((uint32_t)mac_addr[3] << (3 * LAN9118_BYTE_BITS)));
        mac_write(MAC_ADDRH, (uint32_t)mac_addr[4] |
                  ((uint32_t)mac_addr[5] << (1 * LAN9118_BYTE_BITS)));
    }

    /* Promiscuous receive + enable TX/RX. */
    mac_write(MAC_CR, MAC_CR_PRMS | MAC_CR_TXEN | MAC_CR_RXEN);

    /* RX config: 4-byte end alignment, no data offset. */
    REG(CSR_RX_CFG) = RX_CFG_RX_END_ALGN4;

    /* TX config: transmitter on. */
    REG(CSR_TX_CFG) = TX_CFG_TX_ON;
}

/* lwIP netif linkoutput: send one complete Ethernet frame. */
static err_t lan9118_linkoutput(struct netif *netif, struct pbuf *p)
{
    uint16_t len = p->tot_len;
    uint16_t off = 0;
    struct pbuf *q;

    LWIP_UNUSED_ARG(netif);

    if (len == 0) {
        return ERR_OK;
    }
    if (len > LAN9118_TX_MAX_FRAME) {
        len = LAN9118_TX_MAX_FRAME;
    }

    /* Flatten the pbuf chain into tx_buf for FIFO word writes. */
    for (q = p; q != NULL && off < len; q = q->next) {
        uint16_t n = q->len;
        if (n > (uint16_t)(len - off)) {
            n = (uint16_t)(len - off);
        }
        memcpy(tx_buf + off, q->payload, n);
        off = (uint16_t)(off + n);
    }

    /* Command A/B followed by payload words. */
    REG(TX_FIFO_PORT) = TX_CMD_A_FIRST_SEG | TX_CMD_A_LAST_SEG |
                        (len & TX_CMD_A_BUF_SIZE);
    REG(TX_FIFO_PORT) = len & TX_CMD_B_BYTE_LEN;

    {
        uint32_t words = (len + (LAN9118_FIFO_WORD_SIZE - 1)) /
                         LAN9118_FIFO_WORD_SIZE;
        for (uint32_t i = 0; i < words; i++) {
            uint32_t w = 0;
            uint32_t n = len - i * LAN9118_FIFO_WORD_SIZE;
            if (n > LAN9118_FIFO_WORD_SIZE) {
                n = LAN9118_FIFO_WORD_SIZE;
            }
            memcpy(&w, tx_buf + i * LAN9118_FIFO_WORD_SIZE, n);
            REG(TX_FIFO_PORT) = w;
        }
    }

    /* Pop TX status entry (QEMU transmits synchronously). */
    (void)REG(TX_STATUS_FIFO_PORT);

    return ERR_OK;
}

/* lwIP netif init callback. */
static err_t lan9118_netif_setup(struct netif *netif)
{
    netif->name[0] = 'e';
    netif->name[1] = 'n';
    netif->output = etharp_output;
    netif->linkoutput = lan9118_linkoutput;
    netif->mtu = LAN9118_MTU;
    netif->hwaddr_len = ETHARP_HWADDR_LEN;
    memcpy(netif->hwaddr, mac_addr, LAN9118_MAC_LEN);
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP |
                   NETIF_FLAG_ETHERNET | NETIF_FLAG_LINK_UP;
    return ERR_OK;
}

void lan9118_netif_get_mac(uint8_t mac[LAN9118_MAC_LEN])
{
    memcpy(mac, mac_addr, LAN9118_MAC_LEN);
}

/* Read one frame from the LAN9118 RX FIFO into a pbuf and feed lwIP. */
void lan9118_netif_poll(struct netif *netif)
{
    uint32_t status;
    uint32_t pkt_len;
    uint32_t words;
    uint32_t i;
    struct pbuf *p;
    uint8_t *dst;

    if ((REG(CSR_RX_FIFO_INF) & RX_FIFO_INF_RXSUSED_MASK) == 0) {
        return; /* RX status FIFO empty */
    }

    status = REG(RX_STATUS_FIFO_PORT);
    if (status & RX_STS_ES) {
        /* Error frame: discard payload. */
        REG(CSR_RX_DP_CTRL) = RX_DP_CTRL_RX_FFWD;
        return;
    }

    pkt_len = (status & RX_STS_PKT_LEN_MASK) >> RX_STS_PKT_LEN_SHIFT;
    if (pkt_len < LAN9118_FCS_LEN) {
        return;
    }
    pkt_len -= LAN9118_FCS_LEN;

    if (pkt_len > LAN9118_MTU + 14) {
        /* Frame too big: drain and discard it. */
        uint32_t drain = ((pkt_len + (LAN9118_FIFO_WORD_SIZE - 1)) /
                          LAN9118_FIFO_WORD_SIZE) + LAN9118_RX_FCS_WORDS;
        for (i = 0; i < drain; i++) {
            (void)REG(RX_FIFO_PORT);
        }
        return;
    }

    p = pbuf_alloc(PBUF_RAW, (u16_t)pkt_len, PBUF_POOL);
    if (p == NULL) {
        /* No pbuf: drain the frame so the FIFO stays aligned. */
        uint32_t drain = ((pkt_len + (LAN9118_FIFO_WORD_SIZE - 1)) /
                          LAN9118_FIFO_WORD_SIZE) + LAN9118_RX_FCS_WORDS;
        for (i = 0; i < drain; i++) {
            (void)REG(RX_FIFO_PORT);
        }
        return;
    }

    words = (pkt_len + (LAN9118_FIFO_WORD_SIZE - 1)) / LAN9118_FIFO_WORD_SIZE;
    dst = (uint8_t *)p->payload;
    for (i = 0; i < words; i++) {
        uint32_t w = REG(RX_FIFO_PORT);
        uint32_t n = pkt_len - i * LAN9118_FIFO_WORD_SIZE;
        if (n > LAN9118_FIFO_WORD_SIZE) {
            n = LAN9118_FIFO_WORD_SIZE;
        }
        memcpy(dst, &w, n);
        dst += n;
    }

    /* Drain the extra FCS word. */
    (void)REG(RX_FIFO_PORT);

    if (netif->input(p, netif) != ERR_OK) {
        pbuf_free(p);
    }
}

void lan9118_netif_init(void)
{
    ip4_addr_t ipaddr, netmask, gw;

    lan9118_hw_init();

    /* QEMU user-mode networking defaults: guest 10.0.2.15, gw 10.0.2.2 */
    IP4_ADDR(&ipaddr, 10, 0, 2, 15);
    IP4_ADDR(&netmask, 255, 255, 255, 0);
    IP4_ADDR(&gw, 10, 0, 2, 2);

    netif_add(&lan9118_netif, &ipaddr, &netmask, &gw, NULL,
              lan9118_netif_setup, ethernet_input);
    netif_set_default(&lan9118_netif);
    netif_set_up(&lan9118_netif);
    netif_set_link_up(&lan9118_netif);
}
