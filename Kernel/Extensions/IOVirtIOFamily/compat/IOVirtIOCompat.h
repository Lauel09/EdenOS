/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * FreeBSD kernel compatibility declarations for the ported VirtIO sources.
 * Every ported .c file includes this header before any system header so the
 * XNU headers with the same names are skipped (see the include guards below).
 */
#ifndef _IOVIRTIO_COMPAT_H
#define _IOVIRTIO_COMPAT_H

/*
 * Prefix the exported compatibility symbols: other kexts carry their own
 * FreeBSD layers, and the kernel collection allows each name only once.
 */
#define biodone eden_vio_compat_biodone
#define bootverbose eden_vio_compat_bootverbose
#define maxphys eden_vio_compat_maxphys
#define hz eden_vio_compat_hz
#define g_reset_bio eden_vio_compat_g_reset_bio
#define bus_alloc_resource eden_vio_compat_bus_alloc_resource
#define bus_release_resource eden_vio_compat_bus_release_resource
#define bus_setup_intr eden_vio_compat_bus_setup_intr
#define bus_teardown_intr eden_vio_compat_bus_teardown_intr
#define bus_map_resource eden_vio_compat_bus_map_resource
#define bus_unmap_resource eden_vio_compat_bus_unmap_resource
#define bus_dma_tag_create eden_vio_compat_bus_dma_tag_create
#define bus_dma_tag_destroy eden_vio_compat_bus_dma_tag_destroy
#define bus_get_dma_tag eden_vio_compat_bus_get_dma_tag
#define bus_dmamap_create eden_vio_compat_bus_dmamap_create
#define bus_dmamap_destroy eden_vio_compat_bus_dmamap_destroy
#define bus_dmamap_load eden_vio_compat_bus_dmamap_load
#define bus_dmamap_load_bio eden_vio_compat_bus_dmamap_load_bio
#define bus_dmamap_sync eden_vio_compat_bus_dmamap_sync
#define bus_dmamap_unload eden_vio_compat_bus_dmamap_unload
#define bus_dmamem_alloc eden_vio_compat_bus_dmamem_alloc
#define bus_dmamem_free eden_vio_compat_bus_dmamem_free
#define bus_child_detached eden_vio_compat_bus_child_detached
#define bus_generic_detach eden_vio_compat_bus_generic_detach
#define bus_generic_resume eden_vio_compat_bus_generic_resume
#define bus_generic_shutdown eden_vio_compat_bus_generic_shutdown
#define bus_generic_suspend eden_vio_compat_bus_generic_suspend
#define device_add_child eden_vio_compat_device_add_child
#define device_attach eden_vio_compat_device_attach
#define device_delete_child eden_vio_compat_device_delete_child
#define device_detach eden_vio_compat_device_detach
#define device_get_name eden_vio_compat_device_get_name
#define device_get_nameunit eden_vio_compat_device_get_nameunit
#define device_get_parent eden_vio_compat_device_get_parent
#define device_get_softc eden_vio_compat_device_get_softc
#define device_get_state eden_vio_compat_device_get_state
#define device_get_sysctl_ctx eden_vio_compat_device_get_sysctl_ctx
#define device_get_sysctl_tree eden_vio_compat_device_get_sysctl_tree
#define device_get_unit eden_vio_compat_device_get_unit
#define device_printf eden_vio_compat_device_printf
#define device_probe eden_vio_compat_device_probe
#define device_resume eden_vio_compat_device_resume
#define device_set_desc eden_vio_compat_device_set_desc
#define device_set_descf eden_vio_compat_device_set_descf
#define device_shutdown eden_vio_compat_device_shutdown
#define device_suspend eden_vio_compat_device_suspend
#define disk_alloc eden_vio_compat_disk_alloc
#define disk_create eden_vio_compat_disk_create
#define disk_destroy eden_vio_compat_disk_destroy
#define disk_err eden_vio_compat_disk_err
#define disk_resize eden_vio_compat_disk_resize
#define mtx_assert eden_vio_compat_mtx_assert
#define mtx_destroy eden_vio_compat_mtx_destroy
#define mtx_init eden_vio_compat_mtx_init
#define mtx_lock eden_vio_compat_mtx_lock
#define mtx_sleep eden_vio_compat_mtx_sleep
#define mtx_unlock eden_vio_compat_mtx_unlock
#define pci_alloc_msi eden_vio_compat_pci_alloc_msi
#define pci_alloc_msix eden_vio_compat_pci_alloc_msix
#define pci_enable_busmaster eden_vio_compat_pci_enable_busmaster
#define pci_find_cap eden_vio_compat_pci_find_cap
#define pci_find_next_cap eden_vio_compat_pci_find_next_cap
#define pci_get_device eden_vio_compat_pci_get_device
#define pci_get_subdevice eden_vio_compat_pci_get_subdevice
#define pci_get_subvendor eden_vio_compat_pci_get_subvendor
#define pci_get_vendor eden_vio_compat_pci_get_vendor
#define pci_msi_count eden_vio_compat_pci_msi_count
#define pci_msix_count eden_vio_compat_pci_msix_count
#define pci_msix_table_bar eden_vio_compat_pci_msix_table_bar
#define pci_read_config eden_vio_compat_pci_read_config
#define pci_release_msi eden_vio_compat_pci_release_msi
#define sbuf_cat eden_vio_compat_sbuf_cat
#define sbuf_data eden_vio_compat_sbuf_data
#define sbuf_delete eden_vio_compat_sbuf_delete
#define sbuf_finish eden_vio_compat_sbuf_finish
#define sbuf_new eden_vio_compat_sbuf_new
#define sbuf_new_for_sysctl eden_vio_compat_sbuf_new_for_sysctl
#define sbuf_printf eden_vio_compat_sbuf_printf
#define sglist_alloc eden_vio_compat_sglist_alloc
#define sglist_append eden_vio_compat_sglist_append
#define sglist_append_bio eden_vio_compat_sglist_append_bio
#define sglist_append_phys eden_vio_compat_sglist_append_phys
#define sglist_count eden_vio_compat_sglist_count
#define sglist_free eden_vio_compat_sglist_free
#define sglist_reset eden_vio_compat_sglist_reset
#define sysctl_handle_int eden_vio_compat_sysctl_handle_int

#ifndef _KERNEL
#define _KERNEL 1
#endif

/* Skip the XNU headers that define the same interfaces. */
#define _SYS_PARAM_H_
#define _SYS_SYSTM_H_
#define _SYS_KERNEL_H_
#define _SYS_MALLOC_H_
#define _SYS_MUTEX_H_
#define _SYS_SYSCTL_H_
#define _SYS_SBUF_H_
#define _SYS_SDT_H
#define _SYS_LOCK_H_
#define _SYS_QUEUE_H_
#define _SYS_ENDIAN_H_
#define _MACHINE_ATOMIC_H
#define _VM_PMAP_H_

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>

#ifndef __CONCAT1
#define __CONCAT1(x, y) x ## y
#define __CONCAT(x, y) __CONCAT1(x, y)
#endif
#ifndef __unused
#define __unused __attribute__((unused))
#endif
#ifndef __diagused
#define __diagused __attribute__((unused))
#endif
#ifndef __packed
#define __packed __attribute__((packed))
#endif
#ifndef __dead2
#define __dead2 __attribute__((noreturn))
#endif
#ifndef __aligned
#define __aligned(x) __attribute__((aligned(x)))
#endif

typedef unsigned int   u_int;
typedef unsigned char  u_char;
typedef unsigned short u_short;
typedef unsigned long  u_long;
typedef uint64_t vm_paddr_t;
typedef uintptr_t vm_offset_t;
typedef uint64_t bus_addr_t;
typedef uint64_t bus_size_t;
typedef int64_t  intmax_t;
typedef uint64_t uintmax_t;
typedef int64_t  off_t;
typedef int      boolean_t;

#ifndef PAGE_SHIFT
#define PAGE_SHIFT 12
#endif
#ifndef PAGE_SIZE
#define PAGE_SIZE (1UL << PAGE_SHIFT)
#endif
#ifndef PAGE_MASK
#define PAGE_MASK (PAGE_SIZE - 1)
#endif
#ifndef NBPG
#define NBPG PAGE_SIZE
#endif

#ifndef MIN
#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef MAX
#define MAX(a, b) (((a) > (b)) ? (a) : (b))
#endif
#define howmany(x, y) (((x) + ((y) - 1)) / (y))
#define roundup(x, y) (howmany((x), (y)) * (y))
#define rounddown(x, y) (((x) / (y)) * (y))
#define roundup2(x, y) (((x) + ((y) - 1)) & ~((y) - 1))
#define rounddown2(x, y) ((x) & ~((y) - 1))
#define round_page(x) roundup((x), PAGE_SIZE)
#define trunc_page(x) rounddown((x), PAGE_SIZE)

static inline int
eden_powerof2(unsigned long x)
{
	return (x != 0 && (x & (x - 1)) == 0);
}
#define powerof2(x) eden_powerof2((unsigned long)(x))

static inline unsigned long
eden_roundup_pow_of_two(unsigned long x)
{
	unsigned long v = 1;
	while (v < x)
		v <<= 1;
	return (v);
}
#define roundup_pow_of_two(x) eden_roundup_pow_of_two((unsigned long)(x))

#define EPERM 1
#define ENOENT 2
#define ESRCH 3
#define EINTR 4
#define EIO 5
#define ENXIO 6
#define E2BIG 7
#define ENOEXEC 8
#define EBADF 9
#define ECHILD 10
#define EDEADLK 11
#define ENOMEM 12
#define EACCES 13
#define EFAULT 14
#define EBUSY 16
#define EEXIST 17
#define EXDEV 18
#define ENODEV 19
#define ENOTDIR 20
#define EISDIR 21
#define EINVAL 22
#define ENFILE 23
#define EMFILE 24
#define ENOTTY 25
#define EFBIG 27
#define ENOSPC 28
#define ESPIPE 29
#define EROFS 30
#define EAGAIN 35
#define EWOULDBLOCK EAGAIN
#define EINPROGRESS 36
#define EALREADY 37
#define ENAMETOOLONG 63
#define ENOSYS 78
#define EMSGSIZE 40
#define ENOPROTOOPT 42
#define EOPNOTSUPP 45
#define ENOTSUP EOPNOTSUPP
#define EAFNOSUPPORT 47
#define ETIMEDOUT 60
#define EOVERFLOW 84

/* Byte order helpers (both target architectures are little-endian). */
#define EDEN_BSWAP16(x) __builtin_bswap16((uint16_t)(x))
#define EDEN_BSWAP32(x) __builtin_bswap32((uint32_t)(x))
#define EDEN_BSWAP64(x) __builtin_bswap64((uint64_t)(x))
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define le16toh(x) ((uint16_t)(x))
#define htole16(x) ((uint16_t)(x))
#define le32toh(x) ((uint32_t)(x))
#define htole32(x) ((uint32_t)(x))
#define le64toh(x) ((uint64_t)(x))
#define htole64(x) ((uint64_t)(x))
#define be16toh(x) EDEN_BSWAP16(x)
#define htobe16(x) EDEN_BSWAP16(x)
#define be32toh(x) EDEN_BSWAP32(x)
#define htobe32(x) EDEN_BSWAP32(x)
#define be64toh(x) EDEN_BSWAP64(x)
#define htobe64(x) EDEN_BSWAP64(x)
#else
#define le16toh(x) EDEN_BSWAP16(x)
#define htole16(x) EDEN_BSWAP16(x)
#define le32toh(x) EDEN_BSWAP32(x)
#define htole32(x) EDEN_BSWAP32(x)
#define le64toh(x) EDEN_BSWAP64(x)
#define htole64(x) EDEN_BSWAP64(x)
#define be16toh(x) ((uint16_t)(x))
#define htobe16(x) ((uint16_t)(x))
#define be32toh(x) ((uint32_t)(x))
#define htobe32(x) ((uint32_t)(x))
#define be64toh(x) ((uint64_t)(x))
#define htobe64(x) ((uint64_t)(x))
#endif

/* Barriers and spin hints. */
static inline void eden_mb(void) { __sync_synchronize(); }
#define mb() eden_mb()
#define wmb() eden_mb()
#define rmb() eden_mb()
static inline void
eden_cpu_spinwait(void)
{
#if defined(__aarch64__)
	__asm__ volatile("yield" ::: "memory");
#elif defined(__x86_64__)
	__asm__ volatile("pause" ::: "memory");
#else
	__sync_synchronize();
#endif
}
#define cpu_spinwait() eden_cpu_spinwait()

static inline uint16_t
atomic_load_16(volatile uint16_t *p)
{
	return (__atomic_load_n(p, __ATOMIC_ACQUIRE));
}

/* Tail queues used by virtio_blk.c. */
#define TAILQ_HEAD(name, type)						\
struct name {								\
	struct type *tqh_first;						\
	struct type **tqh_last;						\
}
#define TAILQ_ENTRY(type)						\
struct {								\
	struct type *tqe_next;						\
	struct type **tqe_prev;						\
}
#define TAILQ_INIT(head) do {						\
	(head)->tqh_first = NULL;					\
	(head)->tqh_last = &(head)->tqh_first;				\
} while (0)
#define TAILQ_FIRST(head)		((head)->tqh_first)
#define TAILQ_EMPTY(head)		((head)->tqh_first == NULL)
#define TAILQ_NEXT(elm, field)		((elm)->field.tqe_next)
#define TAILQ_INSERT_HEAD(head, elm, field) do {			\
	(elm)->field.tqe_next = (head)->tqh_first;			\
	if ((head)->tqh_first != NULL)					\
		(head)->tqh_first->field.tqe_prev = &(elm)->field.tqe_next; \
	else								\
		(head)->tqh_last = &(elm)->field.tqe_next;		\
	(head)->tqh_first = (elm);					\
	(elm)->field.tqe_prev = &(head)->tqh_first;			\
} while (0)
#define TAILQ_INSERT_TAIL(head, elm, field) do {			\
	(elm)->field.tqe_next = NULL;					\
	(elm)->field.tqe_prev = (head)->tqh_last;			\
	*(head)->tqh_last = (elm);					\
	(head)->tqh_last = &(elm)->field.tqe_next;			\
} while (0)
#define TAILQ_REMOVE(head, elm, field) do {				\
	if ((elm)->field.tqe_next != NULL)				\
		(elm)->field.tqe_next->field.tqe_prev = (elm)->field.tqe_prev; \
	else								\
		(head)->tqh_last = (elm)->field.tqe_prev;		\
	*(elm)->field.tqe_prev = (elm)->field.tqe_next;			\
} while (0)
#define TAILQ_FOREACH_SAFE(var, head, field, tvar)			\
	for ((var) = TAILQ_FIRST(head);					\
	    (var) != NULL && ((tvar) = TAILQ_NEXT((var), field), 1);	\
	    (var) = (tvar))

/* Global kernel variables and basic string/memory functions. */
extern int bootverbose;
extern int maxphys;
extern int hz;
int snprintf(char *buf, size_t size, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));
int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strcpy(char *dst, const char *src);
char *strncpy(char *dst, const char *src, size_t n);
size_t strlcpy(char *dst, const char *src, size_t size);
char *strchr(const char *s, int c);
int bcmp(const void *a, const void *b, size_t n);
void bcopy(const void *src, void *dst, size_t n);
void bzero(void *dst, size_t n);
int eden_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void eden_panic(const char *fmt, ...) __attribute__((format(printf, 1, 2)))
    __attribute__((noreturn));
void eden_kassert_fail(const char *file, int line, const char *expr);
void eden_vio_puts(const char *s);

#define printf eden_printf
#define panic eden_panic

#define KASSERT(exp, msg) do {						\
	if (!(exp))							\
		eden_kassert_fail(__FILE__, __LINE__, #exp);		\
} while (0)
#define MPASS(exp) KASSERT(exp, (#exp))

/* Memory allocation. */
#define M_DEVBUF 1
#define M_TEMP 2
#define M_NOWAIT 0x0001
#define M_WAITOK 0x0002
#define M_ZERO 0x0100
void *eden_malloc(size_t size, int flags);
#define malloc(size, type, flags) eden_malloc((size), (flags))
void eden_free(void *ptr);
#define free(ptr, type) do { (void)(type); eden_free(ptr); (ptr) = NULL; } while (0)

/* Mutex and sleep. */
struct mtx {
	void *lock;
	int initialized;
};
void mtx_init(struct mtx *, const char *, const char *, int);
void mtx_destroy(struct mtx *);
void mtx_lock(struct mtx *);
void mtx_unlock(struct mtx *);
void mtx_assert(struct mtx *, int);
int mtx_sleep(void *, struct mtx *, int, const char *, int);
void eden_wakeup(void *);
#define wakeup(chan) eden_wakeup((chan))
#define wakeup_one(chan) eden_wakeup((chan))
#define MTX_DEF 0
#define MTX_SPIN 1
#define MA_OWNED 1
#define MA_NOTOWNED 2
#define PRIBIO 0
#define PDROP 0x1000

/* Kernel module and sysctl declarations. */
typedef struct module *module_t;
struct module;
typedef struct moduledata {
	const char *name;
	int (*ev_handler)(module_t, int, void *);
	void *arg;
} moduledata_t;
#define MOD_LOAD 0
#define MOD_QUIESCE 1
#define MOD_UNLOAD 2
#define MOD_SHUTDOWN 3
#define SI_SUB_DRIVERS 1
#define SI_ORDER_FIRST 1
#define DECLARE_MODULE(...) extern int __eden_declare_module(void)
#define MODULE_VERSION(...) extern int __eden_module_version(void)
#define MODULE_DEPEND(...) extern int __eden_module_depend(void)
#define MODULE_PNP_INFO(...) extern int __eden_module_pnp_info(void)
#define TUNABLE_INT(name, var) extern int __eden_tunable_int(void)
#define TUNABLE_INT_FETCH(path, val) do { (void)(path); } while (0)
#define SYSCTL_DECL(...) extern int __eden_sysctl_decl(void)
#define SYSCTL_NODE(...) extern int __eden_sysctl_node(void)
#define SYSCTL_INT(...) extern int __eden_sysctl_int(void)
#define SYSCTL_ADD_INT(...) ((struct sysctl_oid *)0)
#define SYSCTL_ADD_PROC(ctx, parent, id, name, flags, arg1, arg2, handler, fmt, desc) \
	((void)(ctx), (void)(parent), (void)(handler), (struct sysctl_oid *)0)
#define SYSCTL_CHILDREN(tree) ((struct sysctl_oid_list *)0)
#define OID_AUTO (-1)
#define CTLTYPE_INT 2
#define CTLFLAG_RD 0x80000000
#define CTLFLAG_WR 0x40000000
#define CTLFLAG_RW (CTLFLAG_RD | CTLFLAG_WR)
#define CTLFLAG_RDTUN (CTLFLAG_RD | 0x100)
#define CTLFLAG_MPSAFE 0x200
struct sysctl_ctx_list { int dummy; };
struct sysctl_oid_list { int dummy; };
struct sysctl_oid {
	void *oid_arg1;
	void *oid_arg2;
};
struct sysctl_req {
	void *newptr;
	size_t newlen;
};
#define SYSCTL_HANDLER_ARGS \
	struct sysctl_oid *oidp, void *arg1, int arg2, struct sysctl_req *req
int sysctl_handle_int(struct sysctl_oid *, void *, int, struct sysctl_req *);
struct sbuf;
struct sbuf *sbuf_new_for_sysctl(struct sbuf *, char *, int, struct sysctl_req *);
int eden_sysctl_dummy(int a, int b, int c, int d, int e, int f, int g,
    int h, int i, int j);
#define SYSCTL_ADD_INT_HACK(...) eden_sysctl_dummy(0,0,0,0,0,0,0,0,0,0)

/* sbuf. */
struct sbuf {
	char *s_buf;
	size_t s_size;
	size_t s_len;
	int s_flags;
};
#define SBUF_FIXEDLEN 0
#define SBUF_AUTOEXTEND 1
struct sbuf *sbuf_new(struct sbuf *, char *, int, int);
void sbuf_delete(struct sbuf *);
int sbuf_printf(struct sbuf *, const char *, ...)
    __attribute__((format(printf, 2, 3)));
int sbuf_cat(struct sbuf *, const char *);
int sbuf_finish(struct sbuf *);
char *sbuf_data(struct sbuf *);

/* SDT and MSAN no-ops. */
#define SDT_PROVIDER_DEFINE(...)
#define SDT_PROBE_DEFINE1(...)
#define SDT_PROBE_DEFINE2(...)
#define SDT_PROBE_DEFINE3(...)
#define SDT_PROBE_DEFINE4(...)
#define SDT_PROBE_DEFINE5(...)
#define SDT_PROBE_DEFINE6(...)
#define SDT_PROBE_DEFINE(...)
#define SDT_PROBE1(...) do { } while (0)
#define SDT_PROBE2(...) do { } while (0)
#define SDT_PROBE3(...) do { } while (0)
#define SDT_PROBE4(...) do { } while (0)
#define SDT_PROBE5(...) do { } while (0)
#define SDT_PROBE6(...) do { } while (0)
#define SDT_PROBE(...) do { } while (0)
#define KMSAN_STATE_INITED 1
#define kmsan_mark_bio(bp, state) do { (void)(bp); (void)(state); } while (0)

/* Newbus-style device model. */
struct device;
typedef struct device *device_t;
struct driver;
typedef struct driver driver_t;
typedef struct device_method {
	const char *name;
	void *func;
} device_method_t;
#define DEVMETHOD(name, func) { #name, (void *)(func) }
#define DEVMETHOD_END { NULL, NULL }
struct driver {
	const char *name;
	device_method_t *methods;
	int size;
};
void *eden_dev_method(device_t dev, const char *name);

#define DEVICE_UNIT_ANY (-1)
#define DS_NOTPRESENT 0
#define DS_ATTACHED 1
#define BUS_PROBE_DEFAULT 0
#define BUS_IVARS_PRIVATE 1
#define BUS_READ_IVAR(dev, child, ivar, result) do {			\
	int (*_fn)(device_t, device_t, int, uintptr_t *) =		\
	    (int (*)(device_t, device_t, int, uintptr_t *))		\
	    eden_dev_method((dev), "bus_read_ivar");			\
	if (_fn != NULL)						\
		(void)_fn((dev), (child), (ivar), (result));		\
} while (0)
#define BUS_WRITE_IVAR(dev, child, ivar, value) do {			\
	int (*_fn)(device_t, device_t, int, uintptr_t) =		\
	    (int (*)(device_t, device_t, int, uintptr_t))		\
	    eden_dev_method((dev), "bus_write_ivar");			\
	if (_fn != NULL)						\
		(void)_fn((dev), (child), (ivar), (value));		\
} while (0)

struct sbuf;
void *device_get_softc(device_t);
device_t device_get_parent(device_t);
int device_get_unit(device_t);
const char *device_get_nameunit(device_t);
const char *device_get_name(device_t);
void device_set_desc(device_t, const char *);
void device_set_descf(device_t, const char *, ...)
    __attribute__((format(printf, 2, 3)));
int device_probe(device_t);
int device_attach(device_t);
int device_detach(device_t);
int device_suspend(device_t);
int device_resume(device_t);
int device_shutdown(device_t);
int device_get_state(device_t);
#define device_is_attached(dev) (device_get_state((dev)) == DS_ATTACHED)
device_t device_add_child(device_t, const char *, int);
int device_delete_child(device_t, device_t);
void device_printf(device_t, const char *, ...)
    __attribute__((format(printf, 2, 3)));
struct sysctl_ctx_list *device_get_sysctl_ctx(device_t);
struct sysctl_oid *device_get_sysctl_tree(device_t);
int bus_generic_detach(device_t);
int bus_generic_suspend(device_t);
int bus_generic_resume(device_t);
int bus_generic_shutdown(device_t);
int bus_child_detached(device_t, device_t);

#define DRIVER_MODULE(name, bus, driver, evh, arg)			\
	driver_t *__eden_driver_ ## name ## _ ## bus = &(driver)

/* PCI interface. */
struct device;
int pci_get_vendor(device_t);
int pci_get_device(device_t);
int pci_get_subvendor(device_t);
int pci_get_subdevice(device_t);
uint32_t pci_read_config(device_t, int, int);
int pci_find_cap(device_t, int, int *);
int pci_find_next_cap(device_t, int, int, int *);
int pci_msix_table_bar(device_t);
int pci_msi_count(device_t);
int pci_msix_count(device_t);
int pci_alloc_msi(device_t, int *);
int pci_alloc_msix(device_t, int *);
void pci_release_msi(device_t);
void pci_enable_busmaster(device_t);
#define PCIY_VENDOR 0x09
#define PCIY_MSI 0x05
#define PCIY_MSIX 0x11
#define PCIR_BAR(n) (0x10 + (n) * 4)
#define PCI_BAR_IO(val) ((val) & 0x1)

/* Resource / bus-space interface. */
#define SYS_RES_IRQ 1
#define SYS_RES_DRQ 2
#define SYS_RES_MEMORY 3
#define SYS_RES_IOPORT 4
#define RF_ACTIVE 0x0001
#define RF_UNMAPPED 0x0002
#define RF_SHAREABLE 0x0004
#define RF_OPTIONAL 0x0008
struct resource;
struct resource_map_request {
	bus_size_t offset;
	bus_size_t length;
};
struct resource_map {
	bus_addr_t r_bushandle;
	bus_addr_t r_busaddr;
	bus_size_t r_size;
};
static inline void
resource_init_map_request(struct resource_map_request *req)
{
	req->offset = 0;
	req->length = 0;
}
struct resource *bus_alloc_resource(device_t, int, int *, bus_addr_t,
    bus_addr_t, bus_size_t, int);
#define bus_alloc_resource_any(dev, type, rid, flags) \
	bus_alloc_resource((dev), (type), (rid), 0, ~0ULL, ~0ULL, (flags))
int bus_release_resource(device_t, int, int, struct resource *);
int bus_map_resource(device_t, int, struct resource *,
    struct resource_map_request *, struct resource_map *);
int bus_unmap_resource(device_t, int, struct resource *, struct resource_map *);
uint8_t eden_bus_read_1(struct resource_map *, bus_size_t);
uint16_t eden_bus_read_2(struct resource_map *, bus_size_t);
uint32_t eden_bus_read_4(struct resource_map *, bus_size_t);
void eden_bus_write_1(struct resource_map *, bus_size_t, uint8_t);
void eden_bus_write_2(struct resource_map *, bus_size_t, uint16_t);
void eden_bus_write_4(struct resource_map *, bus_size_t, uint32_t);
#define bus_read_1(r, o) eden_bus_read_1((r), (o))
#define bus_read_2(r, o) eden_bus_read_2((r), (o))
#define bus_read_4(r, o) eden_bus_read_4((r), (o))
#define bus_write_1(r, o, v) eden_bus_write_1((r), (o), (v))
#define bus_write_2(r, o, v) eden_bus_write_2((r), (o), (v))
#define bus_write_4(r, o, v) eden_bus_write_4((r), (o), (v))

/* Interrupts. */
enum intr_type {
	INTR_TYPE_FAST = 0x0001,
	INTR_TYPE_BIO = 0x0002,
	INTR_TYPE_NET = 0x0004,
	INTR_TYPE_TTY = 0x0008,
	INTR_TYPE_MISC = 0x0010,
	INTR_TYPE_ENTROPY = 0x0020,
	INTR_MPSAFE = 0x0100,
	INTR_ENTROPY = INTR_TYPE_ENTROPY
};
#define FILTER_STRAY 0
#define FILTER_HANDLED 1
#define FILTER_SCHEDULE_THREAD 2
typedef int (*driver_filter_t)(void *);
typedef void (*driver_intr_t)(void *);
int bus_setup_intr(device_t, struct resource *, int, driver_filter_t,
    driver_intr_t, void *, void **);
int bus_teardown_intr(device_t, struct resource *, void *);

/* Bus DMA interface. */
typedef struct bus_dma_segment {
	bus_addr_t ds_addr;
	bus_size_t ds_len;
} bus_dma_segment_t;
struct bus_dma_tag {
	bus_size_t alignment;
	bus_size_t maxsize;
	int nsegments;
	bus_size_t maxsegsize;
	int flags;
};
typedef struct bus_dma_tag *bus_dma_tag_t;
typedef enum bus_dma_lock_op {
	BUS_DMA_LOCK = 0,
	BUS_DMA_UNLOCK = 1
} bus_dma_lock_op_t;
struct eden_io_seg;
struct bus_dmamap {
	struct bus_dma_tag *tag;
	bus_dma_segment_t *segs;
	/* Scratch for the segment walk of a load, so that I/O does not allocate. */
	struct eden_io_seg *walk;
	int nsegs;
	int maxsegs;
	void *dma_handle;
	void *mem_va;
	uint64_t mem_paddr;
	bus_size_t mem_size;
};
typedef struct bus_dmamap *bus_dmamap_t;
typedef void (*bus_dma_segment_cb)(void *, bus_dma_segment_t *, int, int);
typedef int (*bus_dma_lock_cb)(void *, bus_dma_lock_op_t);
#define BUS_DMA_WAITOK 0
#define BUS_DMA_NOWAIT 1
#define BUS_DMA_ZERO 0x02
#define BUS_DMA_COHERENT 0x04
#define BUS_SPACE_MAXADDR 0xFFFFFFFFFFFFFFFFULL
#define BUS_DMASYNC_PREREAD 1
#define BUS_DMASYNC_POSTREAD 2
#define BUS_DMASYNC_PREWRITE 3
#define BUS_DMASYNC_POSTWRITE 4
bus_dma_tag_t bus_get_dma_tag(device_t);
int bus_dma_tag_create(bus_dma_tag_t parent, bus_size_t alignment,
    bus_size_t boundary, bus_addr_t lowaddr, bus_addr_t highaddr,
    void *filter, void *filterarg, bus_size_t maxsize, int nsegments,
    bus_size_t maxsegsize, int flags, bus_dma_lock_cb lockfunc,
    void *lockarg, bus_dma_tag_t *dmat);
int bus_dma_tag_destroy(bus_dma_tag_t dmat);
int bus_dmamap_create(bus_dma_tag_t dmat, int flags, bus_dmamap_t *mapp);
int bus_dmamap_destroy(bus_dma_tag_t dmat, bus_dmamap_t map);
int bus_dmamem_alloc(bus_dma_tag_t dmat, void **vaddr, int flags,
    bus_dmamap_t *mapp);
void bus_dmamem_free(bus_dma_tag_t dmat, void *vaddr, bus_dmamap_t map);
int bus_dmamap_load(bus_dma_tag_t dmat, bus_dmamap_t map, void *buf,
    bus_size_t buflen, bus_dma_segment_cb callback, void *callback_arg,
    int flags);
struct bio;
int bus_dmamap_load_bio(bus_dma_tag_t dmat, bus_dmamap_t map,
    struct bio *bp, bus_dma_segment_cb callback, void *callback_arg,
    int flags);
void bus_dmamap_unload(bus_dma_tag_t dmat, bus_dmamap_t map);
void bus_dmamap_sync(bus_dma_tag_t dmat, bus_dmamap_t map, int op);
#define busdma_lock_mutex ((bus_dma_lock_cb)0)

/* sglist. */
struct sglist_seg {
	vm_paddr_t ss_paddr;
	size_t ss_len;
};
struct sglist {
	struct sglist_seg *sg_segs;
	int sg_nseg;
	int sg_maxseg;
};
struct bio;
struct sglist *sglist_alloc(int nseg, int mflags);
void sglist_free(struct sglist *sg);
void sglist_reset(struct sglist *sg);
int sglist_count(void *buf, size_t size);
int sglist_append_phys(struct sglist *sg, vm_paddr_t addr, size_t len);
int sglist_append(struct sglist *sg, void *buf, size_t len);
int sglist_append_bio(struct sglist *sg, struct bio *bp);

/* bio and disk compatibility (GEOM). */
#define BIO_READ 1
#define BIO_WRITE 2
#define BIO_DELETE 3
#define BIO_GETATTR 4
#define BIO_FLUSH 5
#define BIO_ERROR 0x0001
#define BIO_ORDERED 0x0002

struct disk;
struct thread;
struct bio {
	int bio_cmd;
	uint32_t bio_flags;
	int bio_error;
	uint64_t bio_resid;
	uint64_t bio_bcount;
	off_t bio_offset;
	void *bio_data;
	struct disk *bio_disk;
	void *bio_driver1;
	void *bio_driver2;
	void *bio_mem;		/* IOMemoryDescriptor * for mapped I/O */
	void *bio_ctx;		/* block-layer request cookie */
	void (*bio_done)(void *, int); /* optional completion */
	uint64_t bio_submit_ns;
	TAILQ_ENTRY(bio) bio_queue;
};
struct bio_queue {
	struct bio *tqh_first;
	struct bio **tqh_last;
};
struct bio_queue_head {
	struct bio_queue queue;
};
static inline void bioq_init(struct bio_queue_head *h) {
	h->queue.tqh_first = NULL;
	h->queue.tqh_last = &h->queue.tqh_first;
}
static inline void bioq_insert_tail(struct bio_queue_head *h, struct bio *bp) {
	bp->bio_queue.tqe_next = NULL;
	bp->bio_queue.tqe_prev = h->queue.tqh_last;
	*h->queue.tqh_last = bp;
	h->queue.tqh_last = &bp->bio_queue.tqe_next;
}
static inline struct bio *bioq_first(struct bio_queue_head *h) {
	return (h->queue.tqh_first);
}
static inline struct bio *bioq_takefirst(struct bio_queue_head *h) {
	struct bio *bp = h->queue.tqh_first;
	if (bp != NULL) {
		h->queue.tqh_first = bp->bio_queue.tqe_next;
		if (h->queue.tqh_first != NULL)
			h->queue.tqh_first->bio_queue.tqe_prev = &h->queue.tqh_first;
		else
			h->queue.tqh_last = &h->queue.tqh_first;
		bp->bio_queue.tqe_next = NULL;
		bp->bio_queue.tqe_prev = NULL;
	}
	return (bp);
}

#define DISK_IDENT_SIZE 256
#define DISK_VERSION 1
#define DISKFLAG_UNMAPPED_BIO 0x0001
#define DISKFLAG_DIRECT_COMPLETION 0x0002
#define DISKFLAG_WRITE_PROTECT 0x0004
#define DISKFLAG_CANFLUSHCACHE 0x0008
#define DISKFLAG_CANDELETE 0x0010
struct disk {
	int (*d_open)(struct disk *);
	int (*d_close)(struct disk *);
	int (*d_ioctl)(struct disk *, u_long, void *, int, struct thread *);
	void (*d_strategy)(struct bio *);
	int (*d_dump)(void *, void *, off_t, size_t);
	const char *d_name;
	int d_unit;
	void *d_drv1;
	uint32_t d_flags;
	u_int d_hba_vendor;
	u_int d_hba_device;
	u_int d_hba_subvendor;
	u_int d_hba_subdevice;
	char d_attachment[64];
	uint64_t d_mediasize;
	uint32_t d_sectorsize;
	uint64_t d_maxsize;
	uint32_t d_fwsectors;
	uint32_t d_fwheads;
	uint32_t d_stripesize;
	uint32_t d_stripeoffset;
	uint64_t d_delmaxsize;
	char d_ident[DISK_IDENT_SIZE];
	void *d_priv;		/* IOKit disk nub */
};
struct disk *disk_alloc(void);
void disk_create(struct disk *, int);
void disk_destroy(struct disk *);
int disk_resize(struct disk *, int);
void disk_err(struct bio *, const char *, off_t, int);
void g_reset_bio(struct bio *);
void biodone(struct bio *);

/* Bridge to FreeBSD virtio functions for the C++ wrapper. */
void eden_vio_set_bootverbose(int);
void eden_vio_freebsd_init(void);

#endif /* _IOVIRTIO_COMPAT_H */
