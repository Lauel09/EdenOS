/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * r8169_regs.h -- Realtek RTL8168/8169/8111/8136 (C+ mode) hardware register
 * definitions and DMA descriptor layouts.
 *
 * Register offsets, bit masks, and C+ descriptor formats adapted from
 * BSD-licensed OpenBSD/FreeBSD if_re (rlreg.h).
 */

#ifndef _EDEN_R8169_REGS_H_
#define _EDEN_R8169_REGS_H_

#include <libkern/OSTypes.h>

#define RL_VENDOR_REALTEK       0x10EC
#define RL_DEV_8168             0x8168
#define RL_DEV_8169             0x8169
#define RL_DEV_8136             0x8136
#define RL_DEV_8167             0x8167
#define RL_DEV_8161             0x8161

/* Register offsets (MMIO BAR2 on PCIe RTL8168/8136, BAR1 on PCI RTL8169) */
#define RL_IDR0                 0x0000 /* MAC address bytes 0..3 */
#define RL_IDR4                 0x0004 /* MAC address bytes 4..5 */
#define RL_MAR0                 0x0008 /* Multicast filter low 32 */
#define RL_MAR4                 0x000C /* Multicast filter high 32 */
#define RL_TXLIST_ADDR_LO       0x0020 /* Normal-priority TX ring base low (64-bit) */
#define RL_TXLIST_ADDR_HI       0x0024 /* Normal-priority TX ring base high */
#define RL_TXLIST_HI_ADDR_LO    0x0028 /* High-priority TX ring base low */
#define RL_TXLIST_HI_ADDR_HI    0x002C /* High-priority TX ring base high */
#define RL_COMMAND              0x0037 /* Command register (8-bit) */
#define RL_TXSTART              0x0038 /* TX poll register (8-bit) */
#define RL_IMR                  0x003C /* Interrupt mask register (16-bit) */
#define RL_ISR                  0x003E /* Interrupt status register (16-bit) */
#define RL_TXCFG                0x0040 /* TX configuration (32-bit) */
#define RL_RXCFG                0x0044 /* RX configuration (32-bit) */
#define RL_TIMERCNT             0x0048 /* Timer count */
#define RL_MISSEDPKT            0x004C /* Missed packet counter */
#define RL_EECMD                0x0050 /* 9346CR / EEPROM & config lock (8-bit) */
#define RL_CFG0                 0x0051
#define RL_CFG1                 0x0052
#define RL_CFG2                 0x0053
#define RL_CFG3                 0x0054
#define RL_CFG4                 0x0055
#define RL_CFG5                 0x0056
#define RL_TIMERINT             0x0058 /* Timer interrupt */
#define RL_PHYAR                0x0060 /* PHY access register (32-bit) */
#define RL_PHYSTAT              0x006C /* PHY status register (8-bit) */
#define RL_MAXRXPKTLEN          0x00DA /* Max RX packet size (16-bit) */
#define RL_CPLUS_CMD            0x00E0 /* C+ command register (16-bit) */
#define RL_INTRMITIGATE         0x00E2 /* Interrupt mitigation (16-bit) */
#define RL_RXLIST_ADDR_LO       0x00E4 /* RX descriptor ring base low */
#define RL_RXLIST_ADDR_HI       0x00E8 /* RX descriptor ring base high */
#define RL_EARLY_TX_THRESH      0x00EC /* Max TX packet size / early thresh (8-bit) */

/* RL_COMMAND bits */
#define RL_CMD_TX_ENB           0x04
#define RL_CMD_RX_ENB           0x08
#define RL_CMD_RESET            0x10

/* RL_TXSTART bits */
#define RL_TXSTART_START        0x40 /* Normal priority queue poll */

/* RL_EECMD (9346CR) bits */
#define RL_EEMODE_NORMAL        0x00
#define RL_EEMODE_WRITECFG      0xC0

/* RL_IMR / RL_ISR bits */
#define RL_ISR_RX_OK            0x0001
#define RL_ISR_RX_ERR           0x0002
#define RL_ISR_TX_OK            0x0004
#define RL_ISR_TX_ERR           0x0008
#define RL_ISR_RX_OVERRUN       0x0010
#define RL_ISR_LINKCHG          0x0020
#define RL_ISR_FIFO_OFLOW       0x0040
#define RL_ISR_TX_DESC_UNAVAIL  0x0080
#define RL_ISR_SWI              0x0100
#define RL_ISR_PCS_TIMEOUT      0x4000
#define RL_ISR_SYSTEM_ERR       0x8000

#define RL_INTRS                (RL_ISR_RX_OK | RL_ISR_RX_ERR | \
                                 RL_ISR_TX_OK | RL_ISR_TX_ERR | \
                                 RL_ISR_RX_OVERRUN | RL_ISR_LINKCHG | \
                                 RL_ISR_SYSTEM_ERR)

/* RL_TXCFG bits */
#define RL_TXCFG_IFG_STD        0x03000000 /* Standard IEEE 802.3 IFG */
#define RL_TXCFG_MAXDMA_UNLIM   0x00000700 /* Unlimited TX DMA burst */
#define RL_TXCFG_HWREV_MASK     0x7CC00000
#define RL_TXCFG_CONFIG         (RL_TXCFG_IFG_STD | RL_TXCFG_MAXDMA_UNLIM)

/* RL_RXCFG bits */
#define RL_RXCFG_RX_ALLPHYS     0x00000001 /* Promiscuous */
#define RL_RXCFG_RX_INDIV       0x00000002 /* Unicast match */
#define RL_RXCFG_RX_MULTI       0x00000004 /* Multicast match */
#define RL_RXCFG_RX_BROAD       0x00000008 /* Broadcast match */
#define RL_RXCFG_MAXDMA_UNLIM   0x00000700 /* Unlimited RX DMA burst */
#define RL_RXCFG_FIFO_NONE      0x0000E000 /* No RX FIFO threshold */
#define RL_RXCFG_CONFIG         (RL_RXCFG_MAXDMA_UNLIM | RL_RXCFG_FIFO_NONE)

/* RL_CPLUS_CMD bits */
#define RL_CPLUSCMD_TXENB       0x0001
#define RL_CPLUSCMD_RXENB       0x0002
#define RL_CPLUSCMD_PCI_MRW     0x0008
#define RL_CPLUSCMD_VLANSTRIP   0x0040

/* RL_PHYSTAT bits */
#define RL_PHYSTAT_FDX          0x01
#define RL_PHYSTAT_LINK         0x02
#define RL_PHYSTAT_10MBPS       0x04
#define RL_PHYSTAT_100MBPS      0x08
#define RL_PHYSTAT_1000MBPS     0x10

/* RL_PHYAR bits */
#define RL_PHYAR_BUSY           0x80000000U
#define RL_PHYAR_REG_SHIFT      16
#define RL_PHYAR_DATA_MASK      0x0000FFFFU

/* C+ Mode 16-byte DMA Descriptor (little-endian) */
struct rl_desc {
    UInt32 rl_cmdstat;
    UInt32 rl_vlanctl;
    UInt32 rl_bufaddr_lo;
    UInt32 rl_bufaddr_hi;
} __attribute__((packed));

/* Shared TX/RX descriptor flags */
#define RL_DESC_OWN             0x80000000U /* Owned by NIC */
#define RL_DESC_EOR             0x40000000U /* End of Ring */
#define RL_DESC_FS              0x20000000U /* First Segment */
#define RL_DESC_LS              0x10000000U /* Last Segment */
#define RL_TDESC_LEN_MASK       0x0000FFFFU
#define RL_RDESC_LEN_MASK       0x00003FFFU
#define RL_RDESC_STAT_RXERRSUM  0x00200000U

#endif /* _EDEN_R8169_REGS_H_ */
