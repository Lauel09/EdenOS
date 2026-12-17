/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * e1000_regs.h -- Intel PRO/1000 PCIe (82571..82583, ICH8..ICH10, PCH/I217/I218/I219)
 * hardware register definitions and descriptor layouts.
 *
 * Register offsets, bit masks, and PCI device IDs adapted from BSD-3-Clause
 * OpenBSD/FreeBSD if_em (if_em_hw.h) and Acidanthera IntelMausi.
 */

#ifndef _EDEN_E1000_REGS_H_
#define _EDEN_E1000_REGS_H_

#include <libkern/OSTypes.h>

#define E1000_VENDOR_ID         0x8086

/* Core PCIe e1000e / I217 / I218 / I219 device IDs */
#define E1000_DEV_ID_82574L     0x10D3  /* QEMU -device e1000e & bare-metal 82574L */
#define E1000_DEV_ID_82571EB    0x105E
#define E1000_DEV_ID_82572EI    0x107D
#define E1000_DEV_ID_82573E     0x108B
#define E1000_DEV_ID_82573L     0x109A
#define E1000_DEV_ID_82583V     0x150C
#define E1000_DEV_ID_PCH_LPT_I217_LM   0x153A
#define E1000_DEV_ID_PCH_LPT_I217_V    0x153B
#define E1000_DEV_ID_PCH_LPTLP_I218_LM 0x155A
#define E1000_DEV_ID_PCH_LPTLP_I218_V  0x1559
#define E1000_DEV_ID_PCH_SPT_I219_LM   0x156F
#define E1000_DEV_ID_PCH_SPT_I219_V    0x1570
#define E1000_DEV_ID_PCH_SPT_I219_LM2  0x15B7
#define E1000_DEV_ID_PCH_SPT_I219_V2   0x15B8
#define E1000_DEV_ID_PCH_CNP_I219_LM6  0x15BD
#define E1000_DEV_ID_PCH_CNP_I219_V6   0x15BE
#define E1000_DEV_ID_PCH_CNP_I219_LM7  0x15BB
#define E1000_DEV_ID_PCH_CNP_I219_V7   0x15BC
#define E1000_DEV_ID_PCH_TGP_I219_LM13 0x0D4E
#define E1000_DEV_ID_PCH_TGP_I219_V13  0x0D4F
#define E1000_DEV_ID_PCH_ADP_I219_LM17 0x1A1C
#define E1000_DEV_ID_PCH_ADP_I219_V17  0x1A1D
#define E1000_DEV_ID_PCH_MTL_I219_LM20 0x550A
#define E1000_DEV_ID_PCH_MTL_I219_V20  0x550B

/* MMIO Register Offsets (BAR0) */
#define E1000_CTRL              0x00000 /* Device Control - RW */
#define E1000_STATUS            0x00008 /* Device Status - RO */
#define E1000_EECD              0x00010 /* EEPROM/Flash Control - RW */
#define E1000_EERD              0x00014 /* EEPROM Read - RW */
#define E1000_CTRL_EXT          0x00018 /* Extended Device Control - RW */
#define E1000_MDIC              0x00020 /* MDI Control - RW */
#define E1000_FCAL              0x00028 /* Flow Control Address Low - RW */
#define E1000_FCAH              0x0002C /* Flow Control Address High - RW */
#define E1000_FCT               0x00030 /* Flow Control Type - RW */
#define E1000_VET               0x00038 /* VLAN Ether Type - RW */
#define E1000_ICR               0x000C0 /* Interrupt Cause Read - R/clr */
#define E1000_ITR               0x000C4 /* Interrupt Throttling Rate - RW */
#define E1000_ICS               0x000C8 /* Interrupt Cause Set - WO */
#define E1000_IMS               0x000D0 /* Interrupt Mask Set - RW */
#define E1000_IMC               0x000D8 /* Interrupt Mask Clear - WO */
#define E1000_IAM               0x000E0 /* Interrupt Acknowledge Auto Mask - RW */
#define E1000_RCTL              0x00100 /* RX Control - RW */
#define E1000_FCTTV             0x00170 /* Flow Control Transmit Timer Value - RW */
#define E1000_TCTL              0x00400 /* TX Control - RW */
#define E1000_TIPG              0x00410 /* TX Inter-packet gap - RW */
#define E1000_RDBAL             0x02800 /* RX Descriptor Base Address Low - RW */
#define E1000_RDBAH             0x02804 /* RX Descriptor Base Address High - RW */
#define E1000_RDLEN             0x02808 /* RX Descriptor Length - RW */
#define E1000_RDH               0x02810 /* RX Descriptor Head - RW */
#define E1000_RDT               0x02818 /* RX Descriptor Tail - RW */
#define E1000_RDTR              0x02820 /* RX Delay Timer - RW */
#define E1000_RXDCTL            0x02828 /* RX Descriptor Control - RW */
#define E1000_RADV              0x0282C /* RX Interrupt Absolute Delay Timer - RW */
#define E1000_TDBAL             0x03800 /* TX Descriptor Base Address Low - RW */
#define E1000_TDBAH             0x03804 /* TX Descriptor Base Address High - RW */
#define E1000_TDLEN             0x03808 /* TX Descriptor Length - RW */
#define E1000_TDH               0x03810 /* TX Descriptor Head - RW */
#define E1000_TDT               0x03818 /* TX Descriptor Tail - RW */
#define E1000_TIDV              0x03820 /* TX Interrupt Delay Value - RW */
#define E1000_TXDCTL            0x03828 /* TX Descriptor Control - RW */
#define E1000_TADV              0x0382C /* TX Interrupt Absolute Delay Val - RW */
#define E1000_RXCSUM            0x05000 /* RX Checksum Control - RW */
#define E1000_RFCTL             0x05008 /* Receive Filter Control - RW */
#define E1000_MTA               0x05200 /* Multicast Table Array - RW (128 x 32-bit) */
#define E1000_RAL(_n)           (0x05400 + ((_n) * 8)) /* Receive Address Low */
#define E1000_RAH(_n)           (0x05404 + ((_n) * 8)) /* Receive Address High */
#define E1000_SWSM              0x05B50 /* SW Semaphore */

/* CTRL bits */
#define E1000_CTRL_FD           0x00000001 /* Full duplex */
#define E1000_CTRL_ASDE         0x00000020 /* Auto-speed detection enable */
#define E1000_CTRL_SLU          0x00000040 /* Set link up */
#define E1000_CTRL_ILOS         0x00000080 /* Invert Loss-of-Signal */
#define E1000_CTRL_FRCSPD       0x00000800 /* Force Speed */
#define E1000_CTRL_FRCDPLX      0x00001000 /* Force Duplex */
#define E1000_CTRL_RST          0x04000000 /* Global reset */
#define E1000_CTRL_RFCE         0x08000000 /* Receive Flow Control enable */
#define E1000_CTRL_TFCE         0x10000000 /* Transmit Flow Control enable */
#define E1000_CTRL_VME          0x40000000 /* IEEE VLAN mode enable */
#define E1000_CTRL_PHY_RST      0x80000000 /* PHY Reset */

/* CTRL_EXT bits */
#define E1000_CTRL_EXT_DRV_LOAD 0x10000000 /* Driver loaded bit for FW */

/* STATUS bits */
#define E1000_STATUS_FD         0x00000001 /* Full duplex */
#define E1000_STATUS_LU         0x00000002 /* Link up */
#define E1000_STATUS_SPEED_MASK 0x000000C0 /* Speed mask */
#define E1000_STATUS_SPEED_10   0x00000000 /* 10Mb/s */
#define E1000_STATUS_SPEED_100  0x00000040 /* 100Mb/s */
#define E1000_STATUS_SPEED_1000 0x00000080 /* 1000Mb/s */

/* EERD (EEPROM Read) bits for PCIe e1000e (82571/82574/etc.) */
#define E1000_EERD_START        0x00000001 /* Start Read */
#define E1000_EERD_DONE         0x00000002 /* Read Done (PCIe e1000e) */
#define E1000_EERD_ADDR_SHIFT   2
#define E1000_EERD_DATA_SHIFT   16

/* MDIC (MDI Control) bits */
#define E1000_MDIC_DATA_MASK    0x0000FFFF
#define E1000_MDIC_REG_SHIFT    16
#define E1000_MDIC_PHY_SHIFT    21
#define E1000_MDIC_OP_WRITE     0x04000000
#define E1000_MDIC_OP_READ      0x08000000
#define E1000_MDIC_READY        0x10000000
#define E1000_MDIC_ERROR        0x40000000

/* ICR / IMS / IMC bits */
#define E1000_ICR_TXDW          0x00000001 /* Transmit desc written back */
#define E1000_ICR_TXQE          0x00000002 /* Transmit queue empty */
#define E1000_ICR_LSC           0x00000004 /* Link Status Change */
#define E1000_ICR_RXDMT0        0x00000010 /* RX desc min. threshold */
#define E1000_ICR_RXO           0x00000040 /* RX overrun */
#define E1000_ICR_RXT0          0x00000080 /* RX timer intr */
#define E1000_ICR_INT_ASSERTED  0x80000000 /* Interrupt asserted */

#define E1000_IMS_ENABLE_MASK   (E1000_ICR_RXT0 | E1000_ICR_RXDMT0 | \
                                 E1000_ICR_TXDW | E1000_ICR_LSC | \
                                 E1000_ICR_RXO)

/* RCTL bits */
#define E1000_RCTL_EN           0x00000002 /* Receiver enable */
#define E1000_RCTL_SBP          0x00000004 /* Store bad packet */
#define E1000_RCTL_UPE          0x00000008 /* Unicast promiscuous enable */
#define E1000_RCTL_MPE          0x00000010 /* Multicast promiscuous enable */
#define E1000_RCTL_LPE          0x00000020 /* Long packet enable */
#define E1000_RCTL_RDMTS_HALF   0x00000000 /* RX desc min thresh size 1/2 */
#define E1000_RCTL_MO_SHIFT     12         /* Multicast offset shift (bits 47:36) */
#define E1000_RCTL_BAM          0x00008000 /* Broadcast accept mode */
#define E1000_RCTL_SZ_2048      0x00000000 /* RX buffer size 2048 */
#define E1000_RCTL_SECRC        0x04000000 /* Strip Ethernet CRC */

/* TCTL bits */
#define E1000_TCTL_EN           0x00000002 /* Enable TX */
#define E1000_TCTL_PSP          0x00000008 /* Pad short packets */
#define E1000_CT_SHIFT          4          /* Collision threshold shift */
#define E1000_COLD_SHIFT        12         /* Collision distance shift */
#define E1000_COLLISION_THRESH  15
#define E1000_COLLISION_DIST    64

/* RXDCTL / TXDCTL */
#define E1000_RXDCTL_GRAN       0x01000000 /* Granularity = descriptors */
#define E1000_TXDCTL_GRAN       0x01000000

/* RAH bits */
#define E1000_RAH_AV            0x80000000 /* Receive descriptor valid */

/* Legacy RX Descriptor (16 bytes, little-endian) */
struct e1000_rx_desc {
    UInt64 buffer_addr; /* Address of the descriptor's data buffer */
    UInt16 length;      /* Length of data DMAed into data buffer */
    UInt16 csum;        /* Packet checksum */
    UInt8  status;      /* Descriptor status */
    UInt8  errors;      /* Descriptor errors */
    UInt16 special;
} __attribute__((packed));

#define E1000_RXD_STAT_DD       0x01 /* Descriptor Done */
#define E1000_RXD_STAT_EOP      0x02 /* End of Packet */
#define E1000_RXD_ERR_CE        0x01 /* CRC Error */
#define E1000_RXD_ERR_SE        0x02 /* Symbol Error */
#define E1000_RXD_ERR_SEQ       0x04 /* Sequence Error */
#define E1000_RXD_ERR_RXE       0x80 /* RX Data Error */
#define E1000_RXD_ERR_MASK      (E1000_RXD_ERR_CE | E1000_RXD_ERR_SE | \
                                 E1000_RXD_ERR_SEQ | E1000_RXD_ERR_RXE)

/* Legacy TX Descriptor (16 bytes, little-endian) */
struct e1000_tx_desc {
    UInt64 buffer_addr; /* Address of the descriptor's data buffer */
    UInt16 length;      /* Data buffer length */
    UInt8  cso;         /* Checksum offset */
    UInt8  cmd;         /* Descriptor control */
    UInt8  status;      /* Descriptor status */
    UInt8  css;         /* Checksum start */
    UInt16 special;
} __attribute__((packed));

#define E1000_TXD_CMD_EOP       0x01 /* End of Packet */
#define E1000_TXD_CMD_IFCS      0x02 /* Insert FCS (Ethernet CRC) */
#define E1000_TXD_CMD_RS        0x08 /* Report Status */
#define E1000_TXD_STAT_DD       0x01 /* Descriptor Done */

#define E1000_MTA_ENTRIES       128
#define E1000_RAR_ENTRIES       15

#endif /* _EDEN_E1000_REGS_H_ */
