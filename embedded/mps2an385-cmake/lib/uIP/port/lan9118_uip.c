/*
 * Minimal polled LAN9118 Ethernet driver for the MPS2-AN385 board.
 *
 * The MPS2-AN385 machine in QEMU includes an SMSC LAN9118 (software
 * compatible with the LAN9220 fitted to the real board) at
 * 0x40200000, IRQ 13.  This driver talks to it through the register
 * block and does not use interrupts, which matches the main-loop
 * model used by the upstream uIP unix example (tapdev.c).
 *
 * QEMU's emulation notes:
 *  - CSR registers are 32-bit little-endian MMIO at offsets 0x00..0xFF.
 *  - TX/RX data FIFOs are 32-bit registers: write words to offset 0x20
 *    to push a TX command, command B and payload; read words from
 *    offset 0x00 to pop the RX FIFO.
 *  - TX command A fields: buffer size (TX_CMD_A_BUF_SIZE), first
 *    segment (TX_CMD_A_FIRST_SEG), last segment (TX_CMD_A_LAST_SEG).
 *  - RX status word (from RX_STATUS_FIFO_PORT) has packet length in
 *    RX_STS_PKT_LEN_MASK (including the 4-byte FCS), and payload is then
 *    read from RX_FIFO_PORT, starting at the configured RX data offset.
 *
 * Macro pseudo-types (C macros have no types; annotation convention):
 *   Addr          uintptr_t  absolute MMIO base address
 *   RegOffset     uint32_t   byte offset passed to REG()
 *   RegField      uint32_t   REG.FIELD_MASK: bit mask of a field inside a register
 *   RegFieldValue uint32_t   value for one specific REG.FIELD (not a general mask)
 *   Const         uint32_t   plain numeric constant (bytes/words/counts/bits)
 *
 * A RegFieldValue is only meaningful for the register/field named in its
 * comment (e.g. RX_CFG_RX_END_ALGN4 is a value for CSR_RX_CFG[31:30], and
 * MAC_CR/MAC_ADDRH/MAC_ADDRL are values for CSR_MAC_CSR_CMD[3:0]).
 *
 * Named registers/words referenced by RegField/RegFieldValue:
 *   CSR_*        32-bit CSR, accessed via REG(CSR_*)
 *   MAC_CR       MAC CSR register, accessed via mac_read()/mac_write()
 *   TX_CMD_A/B   32-bit TX command words, written to TX_FIFO_PORT
 *   RX_STS       32-bit RX status word, read from RX_STATUS_FIFO_PORT
 */

#include <stdint.h>
#include <string.h>

#include "uip.h"
#include "uip_arp.h"
#include "lan9118.h"

/* ------------------------------------------------------------------ */
/* Base address and MMIO access                                       */
/* ------------------------------------------------------------------ */

#define LAN9118_BASE 0x40200000UL /* Addr: MPS2-AN385 Ethernet MMIO base */
#define REG(offset) (*(volatile uint32_t *)(LAN9118_BASE + (offset))) /* uint32_t lvalue at LAN9118_BASE + offset */

/* ------------------------------------------------------------------ */
/* RegOffset: FIFO ports (aliased 32-bit FIFO registers, not CSRs)    */
/* ------------------------------------------------------------------ */

#define RX_FIFO_PORT        0x00 /* RegOffset: RX data FIFO (read 32-bit words) */
#define TX_FIFO_PORT        0x20 /* RegOffset: TX data FIFO (write 32-bit words) */
#define RX_STATUS_FIFO_PORT 0x40 /* RegOffset: RX status FIFO (read + pop) */
#define TX_STATUS_FIFO_PORT 0x48 /* RegOffset: TX status FIFO (read + pop) */

/* ------------------------------------------------------------------ */
/* RegOffset: CSR registers                                           */
/* ------------------------------------------------------------------ */

#define CSR_INT_STS      0x58 /* RegOffset: interrupt status, write-1-to-clear */
#define CSR_INT_EN       0x5C /* RegOffset: interrupt enable mask */
#define CSR_BYTE_TEST    0x64 /* RegOffset: byte test (0x87654321 when up) */
#define CSR_RX_CFG       0x6C /* RegOffset: RX configuration */
#define CSR_TX_CFG       0x70 /* RegOffset: TX configuration */
#define CSR_HW_CFG       0x74 /* RegOffset: hardware configuration */
#define CSR_RX_DP_CTRL   0x78 /* RegOffset: RX data path control */
#define CSR_RX_FIFO_INF  0x7C /* RegOffset: RX FIFO information */
#define CSR_TX_FIFO_INF  0x80 /* RegOffset: TX FIFO information */
#define CSR_MAC_CSR_CMD  0xA4 /* RegOffset: MAC CSR access command */
#define CSR_MAC_CSR_DATA 0xA8 /* RegOffset: MAC CSR access data */

/* ------------------------------------------------------------------ */
/* RegFieldValue: CSR_MAC_CSR_CMD[3:0] (MAC_CSR_CMD_ADDR_MASK) values */
/* ------------------------------------------------------------------ */

#define MAC_CR    1 /* RegFieldValue CSR_MAC_CSR_CMD[3:0]: MAC control register */
#define MAC_ADDRH 2 /* RegFieldValue CSR_MAC_CSR_CMD[3:0]: MAC address bytes 4-5 */
#define MAC_ADDRL 3 /* RegFieldValue CSR_MAC_CSR_CMD[3:0]: MAC address bytes 0-3 */

/* ------------------------------------------------------------------ */
/* RegField: MAC_CR fields                                            */
/* ------------------------------------------------------------------ */

#define MAC_CR_PRMS 0x00040000U /* RegField MAC_CR[18]: promiscuous receive */
#define MAC_CR_TXEN 0x00000008U /* RegField MAC_CR[3]: transmitter enable */
#define MAC_CR_RXEN 0x00000004U /* RegField MAC_CR[2]: receiver enable */

/* ------------------------------------------------------------------ */
/* RegField: CSR_MAC_CSR_CMD fields                                   */
/* ------------------------------------------------------------------ */

#define MAC_CSR_CMD_BUSY      0x80000000U /* RegField CSR_MAC_CSR_CMD[31]: command busy */
#define MAC_CSR_CMD_READ      0x40000000U /* RegField CSR_MAC_CSR_CMD[30]: 1=read, 0=write */
#define MAC_CSR_CMD_ADDR_MASK 0x0000000FU /* RegField CSR_MAC_CSR_CMD[3:0]: MAC CSR index */

/* ------------------------------------------------------------------ */
/* RegField: CSR_HW_CFG fields                                        */
/* ------------------------------------------------------------------ */

#define HW_CFG_SRST 0x00000001U /* RegField CSR_HW_CFG[0]: soft reset (self-clearing) */

/* ------------------------------------------------------------------ */
/* RegFieldValue: CSR_INT_STS values                                  */
/* ------------------------------------------------------------------ */

#define INT_STS_ALL 0xFFFFFFFFU /* RegFieldValue CSR_INT_STS[31:0]: clear all bits */

/* ------------------------------------------------------------------ */
/* RegField: CSR_TX_CFG fields                                        */
/* ------------------------------------------------------------------ */

#define TX_CFG_TX_ON 0x00000002U /* RegField CSR_TX_CFG[1]: transmitter on */

/* ------------------------------------------------------------------ */
/* RegField: TX_CMD_A / TX_CMD_B words (written to TX_FIFO_PORT)      */
/* ------------------------------------------------------------------ */

#define TX_CMD_A_FIRST_SEG 0x00002000U /* RegField TX_CMD_A[13]: first segment */
#define TX_CMD_A_LAST_SEG  0x00001000U /* RegField TX_CMD_A[12]: last segment */
#define TX_CMD_A_BUF_SIZE  0x000007FFU /* RegField TX_CMD_A[10:0]: buffer size */
#define TX_CMD_B_BYTE_LEN  0x000007FFU /* RegField TX_CMD_B[10:0]: packet byte length */
#define LAN9118_TX_MAX_FRAME 0x000007FFU /* Const: max TX frame (== TX_CMD_A_BUF_SIZE) */

/* ------------------------------------------------------------------ */
/* RegFieldValue: CSR_RX_CFG field values                             */
/* ------------------------------------------------------------------ */

#define RX_CFG_RX_END_ALGN4 0x00000000U /* RegFieldValue CSR_RX_CFG[31:30]: 4-byte end alignment */

/* ------------------------------------------------------------------ */
/* RegField: RX_STS word (read from RX_STATUS_FIFO_PORT)              */
/* ------------------------------------------------------------------ */

#define RX_STS_PKT_LEN_SHIFT 16          /* Const: shift for RX_STS[29:16] */
#define RX_STS_PKT_LEN_MASK  0x3FFF0000U /* RegField RX_STS[29:16]: packet length incl FCS */
#define RX_STS_ES            0x00008000U /* RegField RX_STS[15]: error summary */

/* ------------------------------------------------------------------ */
/* RegField: CSR_RX_DP_CTRL fields                                    */
/* ------------------------------------------------------------------ */

#define RX_DP_CTRL_RX_FFWD 0x80000000U /* RegField CSR_RX_DP_CTRL[31]: skip to next packet */

/* ------------------------------------------------------------------ */
/* RegField: CSR_RX_FIFO_INF fields                                   */
/* ------------------------------------------------------------------ */

#define RX_FIFO_INF_RXSUSED_MASK 0x00FF0000U /* RegField CSR_RX_FIFO_INF[23:16]: RX status FIFO used */

/* ------------------------------------------------------------------ */
/* Const: frame/FIFO geometry                                         */
/* ------------------------------------------------------------------ */

#define LAN9118_FCS_LEN        4    /* Const: bytes of FCS appended per frame */
#define LAN9118_RX_FCS_WORDS   1    /* Const: extra RX FIFO words holding FCS */
#define LAN9118_FIFO_WORD_SIZE 4    /* Const: FIFO word size in bytes */
#define LAN9118_MAC_LEN        6    /* Const: MAC address length in bytes */
#define LAN9118_BYTE_BITS      8    /* Const: bits per address byte */
#define LAN9118_BYTE_MASK      0xFFU /* Const: mask for one address byte */
#define LAN9118_RESET_POLLS    1000 /* Const: HW_CFG.SRST poll iterations */

/* Default MAC address, matching QEMU's lan9118 default (52:54:00:12:34:56). */
static uint8_t mac_addr[LAN9118_MAC_LEN] = {0x52, 0x54, 0x00, 0x12, 0x34, 0x56};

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

void lan9118_get_mac(uint8_t mac[LAN9118_MAC_LEN])
{
    memcpy(mac, mac_addr, LAN9118_MAC_LEN);
}

void lan9118_init(void)
{
    uint32_t mac_lo, mac_hi;

    /* Software reset (HW_CFG.SRST, self-clearing). */
    REG(CSR_HW_CFG) = HW_CFG_SRST;
    for (volatile uint32_t i = 0; i < LAN9118_RESET_POLLS; i++) {
        if ((REG(CSR_HW_CFG) & HW_CFG_SRST) == 0) {
            break;
        }
    }

    /* Read the byte-test register to let the PHY/link settle (QEMU
       completes instantly). */
    (void)REG(CSR_BYTE_TEST);

    /* Disable all interrupts and clear any pending status (polled driver). */
    REG(CSR_INT_EN) = 0;
    REG(CSR_INT_STS) = INT_STS_ALL;

    /*
     * Read the MAC address programmed by QEMU (default 52:54:00:12:34:56,
     * or whatever `-nic ...,mac=...` selected) and use it for uIP ARP.
     */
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

    /* Promiscuous receive (QEMU filter) + enable TX/RX. */
    mac_write(MAC_CR, MAC_CR_PRMS | MAC_CR_TXEN | MAC_CR_RXEN);

    /* RX config: 4-byte end alignment, no data offset. */
    REG(CSR_RX_CFG) = RX_CFG_RX_END_ALGN4;

    /* TX config: transmitter on. */
    REG(CSR_TX_CFG) = TX_CFG_TX_ON;

    /* Tell uIP our MAC address for ARP. */
    {
        struct uip_eth_addr eaddr;
        memcpy(eaddr.addr, mac_addr, LAN9118_MAC_LEN);
        uip_setethaddr(eaddr);
    }
}

/*
 * Read one Ethernet frame from the LAN9118 RX FIFO into uip_buf.
 * Returns the frame length, or 0 if no frame is available.
 *
 * QEMU's RX FIFO contains the raw frame bytes (no CRC) plus a 4-byte
 * FCS word appended by the model, with status word containing the
 * length (frame + FCS).  We read the payload and drop the FCS.
 */
unsigned int lan9118_read(void)
{
    uint32_t status;
    uint32_t pkt_len;
    uint32_t words;
    uint32_t i;
    uint8_t *p;

    if ((REG(CSR_RX_FIFO_INF) & RX_FIFO_INF_RXSUSED_MASK) == 0) {
        return 0; /* RX status FIFO empty */
    }

    status = REG(RX_STATUS_FIFO_PORT);
    if (status & RX_STS_ES) {
        /* Error frame: discard payload. */
        REG(CSR_RX_DP_CTRL) = RX_DP_CTRL_RX_FFWD;
        return 0;
    }

    pkt_len = (status & RX_STS_PKT_LEN_MASK) >> RX_STS_PKT_LEN_SHIFT;
    if (pkt_len < LAN9118_FCS_LEN) {
        return 0;
    }
    /* Drop the 4-byte FCS appended by the model. */
    pkt_len -= LAN9118_FCS_LEN;
    if (pkt_len > UIP_BUFSIZE) {
        /* Frame too big for uip_buf: drain and discard it (payload words + FCS word). */
        uint32_t drain = ((pkt_len + (LAN9118_FIFO_WORD_SIZE - 1)) /
                          LAN9118_FIFO_WORD_SIZE) + LAN9118_RX_FCS_WORDS;
        for (i = 0; i < drain; i++) {
            (void)REG(RX_FIFO_PORT);
        }
        return 0;
    }

    words = (pkt_len + (LAN9118_FIFO_WORD_SIZE - 1)) / LAN9118_FIFO_WORD_SIZE;
    p = uip_buf;
    for (i = 0; i < words; i++) {
        uint32_t w = REG(RX_FIFO_PORT);
        uint32_t n = pkt_len - i * LAN9118_FIFO_WORD_SIZE;
        if (n > LAN9118_FIFO_WORD_SIZE) {
            n = LAN9118_FIFO_WORD_SIZE;
        }
        memcpy(p, &w, n);
        p += n;
    }

    /*
     * The LAN9118 RX FIFO stores one extra word for the CRC/FCS beyond
     * the frame payload words.  Drain it so the next read starts at the
     * next packet.
     */
    (void)REG(RX_FIFO_PORT);

    return pkt_len;
}

/*
 * Send uip_len bytes from uip_buf through the LAN9118 TX FIFO.
 * The frame is written as a single first+last segment.  The LAN9118
 * automatically pads short frames and appends the FCS.
 */
void lan9118_send(void)
{
    uint32_t len = uip_len;
    uint32_t words;
    uint32_t i;
    uint32_t cmd_a;
    uint32_t cmd_b;

    if (len == 0) {
        return;
    }
    if (len > LAN9118_TX_MAX_FRAME) {
        len = LAN9118_TX_MAX_FRAME;
    }

    cmd_a = TX_CMD_A_FIRST_SEG | TX_CMD_A_LAST_SEG | (len & TX_CMD_A_BUF_SIZE);
    cmd_b = len & TX_CMD_B_BYTE_LEN;

    REG(TX_FIFO_PORT) = cmd_a;
    REG(TX_FIFO_PORT) = cmd_b;

    words = (len + (LAN9118_FIFO_WORD_SIZE - 1)) / LAN9118_FIFO_WORD_SIZE;
    for (i = 0; i < words; i++) {
        uint32_t w = 0;
        uint32_t n = len - i * LAN9118_FIFO_WORD_SIZE;
        if (n > LAN9118_FIFO_WORD_SIZE) {
            n = LAN9118_FIFO_WORD_SIZE;
        }
        memcpy(&w, uip_buf + i * LAN9118_FIFO_WORD_SIZE, n);
        REG(TX_FIFO_PORT) = w;
    }

    /*
     * QEMU transmits synchronously when the last FIFO word is written;
     * pop the TX status entry to keep the status FIFO from filling up.
     */
    (void)REG(TX_STATUS_FIFO_PORT);
}
