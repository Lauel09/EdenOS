/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * eden_iwx_compat.h -- OpenBSD PCI, bus_space, bus_dma and kernel interfaces
 * used by the ported if_iwx(4) driver. Shapes and compatibility approach follow
 * the MIT-licensed PureDarwin PDQwx glue (checked 2026-12-24); no IOKit C++
 * headers are exposed here.
 */

#ifndef EDEN_IWX_COMPAT_H
#define EDEN_IWX_COMPAT_H

#ifdef __cplusplus
extern "C" {
#endif

/* autoconf */
struct device {
    char dv_xname[16];
};
struct cfattach {
    size_t ca_devsize;
    int (*ca_match)(struct device *, void *, void *);
    void (*ca_attach)(struct device *, struct device *, void *);
    int (*ca_detach)(struct device *, int);
    int (*ca_activate)(struct device *, int);
};
struct cfdriver {
    void **cd_devs;
    const char *cd_name;
    int cd_class;
};
#define DV_IFNET 1
#define DVACT_QUIESCE 2
#define DVACT_SUSPEND 3
#define DVACT_RESUME 4
#define DVACT_WAKEUP 5
#define DVACT_POWERDOWN 6

void eden_iwx_mountroot(struct device *, void (*)(struct device *));
#define config_mountroot(dev, fn) eden_iwx_mountroot((dev), (fn))


/* bus_space */
typedef int bus_space_tag_t;
typedef uintptr_t bus_space_handle_t;
typedef uint64_t bus_size_t;
typedef uint64_t bus_addr_t;

static inline uint8_t
bus_space_read_1(bus_space_tag_t t, bus_space_handle_t h, bus_size_t o)
{
    (void)t;
    return *(volatile uint8_t *)(h + o);
}

static inline uint16_t
bus_space_read_2(bus_space_tag_t t, bus_space_handle_t h, bus_size_t o)
{
    (void)t;
    return *(volatile uint16_t *)(h + o);
}

static inline uint32_t
bus_space_read_4(bus_space_tag_t t, bus_space_handle_t h, bus_size_t o)
{
    (void)t;
    return *(volatile uint32_t *)(h + o);
}

static inline uint64_t
bus_space_read_8(bus_space_tag_t t, bus_space_handle_t h, bus_size_t o)
{
    (void)t;
    return *(volatile uint64_t *)(h + o);
}

static inline void
bus_space_write_1(bus_space_tag_t t, bus_space_handle_t h, bus_size_t o, uint8_t v)
{
    (void)t;
    *(volatile uint8_t *)(h + o) = v;
}

static inline void
bus_space_write_2(bus_space_tag_t t, bus_space_handle_t h, bus_size_t o, uint16_t v)
{
    (void)t;
    *(volatile uint16_t *)(h + o) = v;
}

static inline void
bus_space_write_4(bus_space_tag_t t, bus_space_handle_t h, bus_size_t o, uint32_t v)
{
    (void)t;
    *(volatile uint32_t *)(h + o) = v;
}

static inline void
bus_space_write_8(bus_space_tag_t t, bus_space_handle_t h, bus_size_t o, uint64_t v)
{
    (void)t;
    *(volatile uint64_t *)(h + o) = v;
}

static inline void
bus_space_unmap(bus_space_tag_t t, bus_space_handle_t h, bus_size_t size)
{
    (void)t;
    (void)h;
    (void)size;
}

#define BUS_SPACE_BARRIER_READ 1
#define BUS_SPACE_BARRIER_WRITE 2
#define bus_space_barrier(t, h, o, l, f) __sync_synchronize()

/* bus_dma */
typedef struct eden_iwx_dma *bus_dma_tag_t;

typedef struct {
    bus_addr_t ds_addr;
    bus_size_t ds_len;
    void *_ds_mem; /* IOBufferMemoryDescriptor for contiguous memory */
    void *_ds_va;
} bus_dma_segment_t;

struct bus_dmamap {
    bus_size_t dm_mapsize;
    int dm_nsegs;
    int _dm_maxsegs;
    bus_size_t _dm_size;
    void *_dm_cmd;
    void *_dm_md;
    void *_dm_buf;
    void *_dm_mbuf;
    int _dm_flags;
    bus_dma_segment_t dm_segs[1];
};
typedef struct bus_dmamap *bus_dmamap_t;

#define BUS_DMA_WAITOK 0x0000
#define BUS_DMA_NOWAIT 0x0001
#define BUS_DMA_ALLOCNOW 0x0002
#define BUS_DMA_COHERENT 0x0004
#define BUS_DMA_ZERO 0x0008
#define BUS_DMA_64BIT 0x0010
#define BUS_DMA_READ 0x0200
#define BUS_DMA_WRITE 0x0400
#define BUS_DMASYNC_PREREAD 0x01
#define BUS_DMASYNC_POSTREAD 0x02
#define BUS_DMASYNC_PREWRITE 0x04
#define BUS_DMASYNC_POSTWRITE 0x08

int bus_dmamap_create(bus_dma_tag_t, bus_size_t, int, bus_size_t, bus_size_t,
    int, bus_dmamap_t *);
void bus_dmamap_destroy(bus_dma_tag_t, bus_dmamap_t);
int bus_dmamap_load(bus_dma_tag_t, bus_dmamap_t, void *, bus_size_t, void *,
    int);
int bus_dmamap_load_mbuf(bus_dma_tag_t, bus_dmamap_t, struct mbuf *, int);
void bus_dmamap_unload(bus_dma_tag_t, bus_dmamap_t);
void bus_dmamap_sync(bus_dma_tag_t, bus_dmamap_t, bus_addr_t, bus_size_t,
    int);
int bus_dmamem_alloc(bus_dma_tag_t, bus_size_t, bus_size_t, bus_size_t,
    bus_dma_segment_t *, int, int *, int);
void bus_dmamem_free(bus_dma_tag_t, bus_dma_segment_t *, int);
int bus_dmamem_map(bus_dma_tag_t, bus_dma_segment_t *, int, size_t, caddr_t *,
    int);
void bus_dmamem_unmap(bus_dma_tag_t, caddr_t, size_t);

/* pci */
typedef uint32_t pcireg_t;
typedef uint16_t pci_product_id_t;
typedef void *pci_chipset_tag_t;
typedef void *pcitag_t;
typedef struct {
    int ih_index;
} pci_intr_handle_t;

struct pci_attach_args {
    pci_chipset_tag_t pa_pc;
    pcitag_t pa_tag;
    bus_dma_tag_t pa_dmat;
    pcireg_t pa_id;
};
struct pci_matchid {
    uint16_t pm_vid;
    uint16_t pm_pid;
};

#define PCI_VENDOR(id) ((id) & 0xffff)
#define PCI_PRODUCT(id) (((id) >> 16) & 0xffff)
#define PCI_VENDOR_INTEL 0x8086
#define PCI_PRODUCT_INTEL_WL_22500_1 0x2723
#define PCI_PRODUCT_INTEL_WL_22500_2 0x02f0
#define PCI_PRODUCT_INTEL_WL_22500_3 0xa0f0
#define PCI_PRODUCT_INTEL_WL_22500_4 0x34f0
#define PCI_PRODUCT_INTEL_WL_22500_5 0x06f0
#define PCI_PRODUCT_INTEL_WL_22500_6 0x43f0
#define PCI_PRODUCT_INTEL_WL_22500_7 0x3df0
#define PCI_PRODUCT_INTEL_WL_22500_8 0x4df0
#define PCI_PRODUCT_INTEL_WL_22500_9 0x2725
#define PCI_PRODUCT_INTEL_WL_22500_10 0x2726
#define PCI_PRODUCT_INTEL_WL_22500_11 0x51f0
#define PCI_PRODUCT_INTEL_WL_22500_12 0x7a70
#define PCI_PRODUCT_INTEL_WL_22500_13 0x7af0
#define PCI_PRODUCT_INTEL_WL_22500_14 0x7e40
#define PCI_PRODUCT_INTEL_WL_22500_15 0x7f70
#define PCI_PRODUCT_INTEL_WL_22500_16 0x54f0
#define PCI_PRODUCT_INTEL_WL_22500_17 0x51f1
#define PCI_PRODUCT_INTEL_WL_22500_18 0x7740

#define PCI_ID_REG 0x00
#define PCI_COMMAND_STATUS_REG 0x04
#define PCI_COMMAND_MASTER_ENABLE 0x00000004
#define PCI_COMMAND_INTERRUPT_DISABLE 0x00000400
#define PCI_OWN_SEM 0x00000040
#define PCI_MAPREG_START 0x10
#define PCI_SUBSYS_ID_REG 0x2c
#define PCI_MAPREG_TYPE_MEM 0x00000000
#define PCI_MAPREG_MEM_TYPE_64BIT 0x00000004
#define PCI_CAP_MSI 0x05
#define PCI_CAP_PCIEXPRESS 0x10
#define PCI_MSI_MC 0x00
#define PCI_MSI_MC_C64 0x00800000
#define PCI_MSI_MC_MSIE 0x00010000
#define PCI_MSI_MA 0x04
#define PCI_MSI_MAU32 0x08
#define PCI_MSI_MD32 0x08
#define PCI_MSI_MD64 0x0c
#define PCI_PCIE_LCSR 0x10
#define PCI_PCIE_LCSR_ASPM_L0S 0x00000001
#define PCI_PCIE_LCSR_ASPM_L1 0x00000002
#define PCI_PCIE_DCSR2 0x28
#define PCI_PCIE_DCSR2_LTREN 0x00000400
#define PCI_PMCSR_STATE_D0 0x0000

pcireg_t pci_conf_read(pci_chipset_tag_t, pcitag_t, int);
void pci_conf_write(pci_chipset_tag_t, pcitag_t, int, pcireg_t);
int pci_get_capability(pci_chipset_tag_t, pcitag_t, int, int *, pcireg_t *);
pcireg_t pci_mapreg_type(pci_chipset_tag_t, pcitag_t, int);
int pci_mapreg_map(struct pci_attach_args *, int, pcireg_t, int,
    bus_space_tag_t *, bus_space_handle_t *, bus_addr_t *, bus_size_t *,
    bus_size_t);
int pci_matchbyid(struct pci_attach_args *, const struct pci_matchid *, int);
int pci_set_powerstate(pci_chipset_tag_t, pcitag_t, int);
int pci_intr_map_msix(struct pci_attach_args *, int, pci_intr_handle_t *);
int pci_intr_map_msi(struct pci_attach_args *, pci_intr_handle_t *);
int pci_intr_map(struct pci_attach_args *, pci_intr_handle_t *);
const char *pci_intr_string(pci_chipset_tag_t, pci_intr_handle_t);
void *pci_intr_establish(pci_chipset_tag_t, pci_intr_handle_t, int,
    int (*)(void *), void *, const char *);
void pci_intr_disestablish(pci_chipset_tag_t, void *);

/* OpenBSD kernel helpers used by if_iwx.c */
#define le16toh(x) OSSwapLittleToHostInt16(x)
#define le32toh(x) OSSwapLittleToHostInt32(x)
#define le64toh(x) OSSwapLittleToHostInt64(x)
#ifndef le16_to_cpup
#define le16_to_cpup(a) le16toh(*(const uint16_t *)(a))
#endif
#ifndef le32_to_cpup
#define le32_to_cpup(a) le32toh(*(const uint32_t *)(a))
#endif

#ifndef NBPFILTER
#define NBPFILTER 0
#endif
#define IPL_MPSAFE 0
#define PZERO 22
#define RW_WRITE 0x01
#define RW_NOSLEEP 0x02
#define RW_INTR 0x04
#define rw_enter(l, f) (pd80211_lock(), 0)
#define rw_exit(l) pd80211_unlock()
#define rw_assert_wrlock(l) ((void)0)
#define taskq_create(n, t, ipl, f) ((struct taskq *)systq)
#define taskq_destroy(tq) ((void)0)

struct refcnt {
    volatile int r_refs;
};
void refcnt_init(struct refcnt *);
void refcnt_take(struct refcnt *);
int refcnt_rele(struct refcnt *);
void refcnt_rele_wake(struct refcnt *);
void refcnt_finalize(struct refcnt *, const char *);

int loadfirmware(const char *, u_char **, size_t *);
#define EDEN_IWX_FIRMWARE_DIR "/System/Library/Firmware/non-oss/intel-wifi"
int eden_iwx_m_defrag(struct mbuf **, int);
#define m_defrag(m, how) eden_iwx_m_defrag(&(m), (how))
struct ifnet;
int if_setlladdr(struct ifnet *, const uint8_t *);

/* net80211 helpers normally provided by ieee80211_ioctl.c */

/* glibc-like helper used by the driver */
#ifndef PAGE_SIZE
#define PAGE_SIZE 4096
#endif

static inline int
eden_iwx_flsl(long mask)
{
    return mask == 0 ? 0 : 64 - __builtin_clzll((unsigned long)mask);
}
#define flsl(x) eden_iwx_flsl((long)(x))
static inline void eden_iwx_usec_to_timeval(uint32_t usec, struct timeval *tv)
{
    tv->tv_sec = usec / 1000000;
    tv->tv_usec = usec % 1000000;
}
#define USEC_TO_TIMEVAL(_usec, _tv) eden_iwx_usec_to_timeval((_usec), (_tv))

struct device *eden_iwx_alloc(const char *);
void eden_iwx_free(struct device *);
int eden_iwx_match(struct pci_attach_args *);
int eden_iwx_attach(struct device *, struct pci_attach_args *);
int eden_iwx_attach_hook(struct device *);
void eden_iwx_detach(struct device *);

/* --- IO80211Controller bridge (plain C view) --- */

struct eden_iwx_bss_info {
    uint8_t  bssid[6];
    uint16_t beacon_interval;
    uint8_t  ssid[32];
    uint32_t ssid_len;
    uint32_t channel;
    uint32_t band;
    uint32_t chan_width;
    int32_t  rssi;
    int32_t  noise;
    uint32_t capinfo;
    uint32_t security;
    uint32_t tx_rate_mbps;
    uint32_t rsn_ie_len;
    uint8_t  rsn_ie[64];
    uint64_t last_seen_ms;
};

struct eden_iwx_state_info {
    uint32_t state;
    uint32_t associated;
    uint32_t port_authorized;
    uint32_t power_on;
    uint8_t  bssid[6];
    uint8_t  ssid[32];
    uint32_t ssid_len;
    uint32_t channel;
    uint32_t band;
    uint32_t chan_width;
    int32_t  rssi;
    int32_t  noise;
    uint32_t security;
    uint32_t tx_rate_mbps;
    uint32_t rsn_ie_len;
    uint8_t  rsn_ie[64];
    uint64_t tx_frames;
    uint64_t rx_frames;
};

typedef void (*eden_iwx_input_cb)(void *owner, void *mbuf, size_t len);
typedef void (*eden_iwx_link_cb)(void *owner, int up);

void eden_iwx_init_runtime(void);
void eden_iwx_set_callbacks(struct device *, void *owner,
    eden_iwx_input_cb input, eden_iwx_link_cb link);
void eden_iwx_clear_callbacks(struct device *);
int eden_iwx_bringup(struct device *);
int eden_iwx_powerdown(struct device *);
void eden_iwx_note_scan_done(void *);
int eden_iwx_scan_and_wait(struct device *, uint32_t timeout_ms);
int eden_iwx_scan_dump(struct device *, struct eden_iwx_bss_info *, int max);
int eden_iwx_assoc(struct device *, const uint8_t *ssid, uint32_t ssid_len,
    const uint8_t *bssid, int has_bssid, uint32_t security,
    const uint8_t *pmk, int pmk_set);
int eden_iwx_disassoc(struct device *);
int eden_iwx_output(struct device *, void *mbuf);
int eden_iwx_get_state(struct device *, struct eden_iwx_state_info *);
int eden_iwx_get_mac(struct device *, uint8_t mac[6]);


#ifdef __cplusplus
}
#endif

#endif /* EDEN_IWX_COMPAT_H */
