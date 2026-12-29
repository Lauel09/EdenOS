/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Minimal FreeBSD kernel compatibility declarations for the FreeBSD NVMe
 * files.  All implementations live in the IOKit layer (nvme_os.cpp).
 */
#ifndef _NVME_BSD_COMPAT_H
#define _NVME_BSD_COMPAT_H

#ifndef _KERNEL
#define _KERNEL 1
#endif
#ifndef __KERNEL__
#define __KERNEL__ 1
#endif

typedef __INT8_TYPE__ int8_t;
typedef __UINT8_TYPE__ uint8_t;
typedef __INT16_TYPE__ int16_t;
typedef __UINT16_TYPE__ uint16_t;
typedef __INT32_TYPE__ int32_t;
typedef __UINT32_TYPE__ uint32_t;
typedef __INT64_TYPE__ int64_t;
typedef __UINT64_TYPE__ uint64_t;
typedef __INT8_TYPE__ __int8_t;
typedef __UINT8_TYPE__ __uint8_t;
typedef __INT16_TYPE__ __int16_t;
typedef __UINT16_TYPE__ __uint16_t;
typedef __INT32_TYPE__ __int32_t;
typedef __UINT32_TYPE__ __uint32_t;
typedef __INT64_TYPE__ __int64_t;
typedef __UINT64_TYPE__ __uint64_t;
typedef __SIZE_TYPE__ size_t;
typedef __PTRDIFF_TYPE__ ptrdiff_t;
typedef long ssize_t;
typedef long long off_t;
typedef long time_t;
typedef __INTPTR_TYPE__ intptr_t;
typedef __UINTPTR_TYPE__ uintptr_t;
typedef __INTMAX_TYPE__ intmax_t;
typedef __UINTMAX_TYPE__ uintmax_t;
typedef unsigned int u_int;
typedef unsigned long u_long;
typedef unsigned short u_short;
typedef unsigned char u_char;
typedef char *caddr_t;
#include "nvme_os_api.h"
typedef unsigned long vm_offset_t;
typedef unsigned long vm_size_t;
typedef unsigned long long vm_paddr_t;
typedef void *vm_page_t;
typedef int vm_prot_t;
typedef void *vm_map_t;
typedef __builtin_va_list va_list;
typedef _Bool bool;
#define true 1
#define false 0
#define TRUE 1
#define FALSE 0
#define NULL ((void *)0)

#define __packed __attribute__((packed))
#define __aligned(x) __attribute__((aligned(x)))
#define __unused __attribute__((unused))
#define __diagused
#define __dead2 __attribute__((noreturn))
#define __predict_true(x) __builtin_expect(!!(x), 1)
#define __predict_false(x) __builtin_expect(!!(x), 0)
#define __inline inline
#define __restrict restrict
#define __printflike(f, a) __attribute__((format(printf, f, a)))
#define __offsetof(t, m) __builtin_offsetof(t, m)
#define UINT8_MAX 255U
#define UINT16_MAX 65535U
#define UINT32_MAX 4294967295U
#define UINT64_MAX 18446744073709551615ULL
#define __STRING(x) #x
#define __XSTRING(x) __STRING(x)

#define va_start(ap, last) __builtin_va_start(ap, last)
#define va_end(ap) __builtin_va_end(ap)
#define va_arg(ap, type) __builtin_va_arg(ap, type)
#define va_copy(d, s) __builtin_va_copy(d, s)

#define offsetof(t, m) __builtin_offsetof(t, m)
#define typeof(x) __typeof__(x)

#define PAGE_SHIFT 12
#define PAGE_SIZE 4096
#define PAGE_MASK (PAGE_SIZE - 1)
#define CACHE_LINE_SIZE 64
#define _LITTLE_ENDIAN 1234
#define _BIG_ENDIAN 4321
#if defined(__BYTE_ORDER__)
#define _BYTE_ORDER __BYTE_ORDER__
#else
#define _BYTE_ORDER _LITTLE_ENDIAN
#endif

#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) min((a), (b))
#define MAX(a, b) max((a), (b))
#define howmany(x, y) (((x) + ((y) - 1)) / (y))
#define roundup2(x, y) (((x) + ((y) - 1)) & ~((y) - 1))
#define rounddown2(x, y) ((x) & ~((y) - 1))
#define round_page(x) roundup2((x), PAGE_SIZE)
#define trunc_page(x) rounddown2((x), PAGE_SIZE)
#define atop(x) ((x) >> PAGE_SHIFT)
#define nitems(x) (sizeof(x) / sizeof((x)[0]))

#define maxphys (1024u * 1024u)
#define physmem 524288u
#define hz 1000
#define vm_ndomains 1
#define smp_threads_per_core 1
#define C_PREL(x) (x)

typedef int64_t sbintime_t;
#define SBT_1S ((sbintime_t)1000000000LL)
#define SBT_1MS ((sbintime_t)1000000LL)
#define SBT_1US ((sbintime_t)1000LL)
#define SBT_MAX ((sbintime_t)0x7fffffffffffffffLL)
#define ustosbt(us) ((sbintime_t)(us) * SBT_1US)
#define getsbinuptime() nvme_os_uptime_ns()
#define MSEC_2_TICKS(ms) ((int)(ms))
int nvme_os_ticks(void);
#define ticks nvme_os_ticks()

#define roundup(x, y) roundup2((x), (y))

/* little-endian helpers */
static __inline uint16_t bswap16(uint16_t v) { return __builtin_bswap16(v); }
static __inline uint32_t bswap32(uint32_t v) { return __builtin_bswap32(v); }
static __inline uint64_t bswap64(uint64_t v) { return __builtin_bswap64(v); }
#if _BYTE_ORDER == _LITTLE_ENDIAN
#define htole16(v) ((uint16_t)(v))
#define htole32(v) ((uint32_t)(v))
#define htole64(v) ((uint64_t)(v))
#define le16toh(v) ((uint16_t)(v))
#define le32toh(v) ((uint32_t)(v))
#define le64toh(v) ((uint64_t)(v))
#define htobe16(v) bswap16((uint16_t)(v))
#define htobe32(v) bswap32((uint32_t)(v))
#define htobe64(v) bswap64((uint64_t)(v))
#define be16toh(v) bswap16((uint16_t)(v))
#define be32toh(v) bswap32((uint32_t)(v))
#define be64toh(v) bswap64((uint64_t)(v))
#else
#define htole16(v) bswap16((uint16_t)(v))
#define htole32(v) bswap32((uint32_t)(v))
#define htole64(v) bswap64((uint64_t)(v))
#define le16toh(v) bswap16((uint16_t)(v))
#define le32toh(v) bswap32((uint32_t)(v))
#define le64toh(v) bswap64((uint64_t)(v))
#define htobe16(v) ((uint16_t)(v))
#define htobe32(v) ((uint32_t)(v))
#define htobe64(v) ((uint64_t)(v))
#define be16toh(v) ((uint16_t)(v))
#define be32toh(v) ((uint32_t)(v))
#define be64toh(v) ((uint64_t)(v))
#endif

/* errno */
#define EPERM 1
#define ENOENT 2
#define EIO 5
#define ENXIO 6
#define EBADF 9
#define EAGAIN 11
#define ENOMEM 12
#define EFAULT 14
#define EBUSY 16
#define EINVAL 22
#define ENOTTY 25
#define EFBIG 27
#define ENOSPC 28
#define EROFS 30
#define EPIPE 32
#define EOPNOTSUPP 45
#define ETIMEDOUT 60
#define EWOULDBLOCK EAGAIN
#define ENOTSUP EOPNOTSUPP

/* malloc */
#define M_WAITOK 0x0000
#define M_NOWAIT 0x0001
#define M_ZERO 0x0004
#define M_TEMP 80
#define M_NVME 81
#define malloc(size, type, flags) nvme_os_malloc((size), (flags))
#define malloc_domainset(size, type, set, flags) nvme_os_malloc((size), (flags))
#define free(ptr, type) nvme_os_free((ptr))
#define MALLOC_DECLARE(name) extern int name##_declared
#define MALLOC_DEFINE(name, short, long) int name##_declared
#define DOMAINSET_PREF(domain) 0
#define DOMAINSET_RR() 0

/* libc bits */
void *memcpy(void *, const void *, size_t);
void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t);
int memcmp(const void *, const void *, size_t);
void bcopy(const void *, void *, size_t);
void bzero(void *, size_t);
size_t strlen(const char *);
int strcmp(const char *, const char *);
size_t strlcpy(char *, const char *, size_t);
int snprintf(char *, size_t, const char *, ...);
int vsnprintf(char *, size_t, const char *, va_list);

/* logging/panics */
void nvme_os_printf(const char *fmt, ...);
void nvme_os_device_printf(void *dev, const char *fmt, ...);
void nvme_os_panic(const char *fmt, ...);
void nvme_os_kassert(const char *fmt, ...);
#define printf nvme_os_printf
#define panic(...) nvme_os_panic(__VA_ARGS__)
#define KASSERT(cond, args) do { if (!(cond)) nvme_os_kassert args; } while (0)
extern int bootverbose;
#define dumping 0
#define SCHEDULER_STOPPED() 0

/* time and delay */
unsigned long long nvme_os_uptime_ns(void);
void nvme_os_delay(unsigned int us);
void nvme_os_sleep_ms(unsigned int ms);
void pause(const char *wmesg, int timo);
void pause_sbt(const char *wmesg, sbintime_t sbt, sbintime_t pr, int flags);
#define DELAY(us) nvme_os_delay(us)

struct timespec { time_t tv_sec; long tv_nsec; };
void getnanotime(struct timespec *ts);
long root_mounted(void);

/* atomics and bits */
#define atomic_cmpset_32(p, old, new) \
    __sync_bool_compare_and_swap((volatile uint32_t *)(p), (uint32_t)(old), (uint32_t)(new))
#define atomic_fetchadd_int(p, v) \
    __sync_fetch_and_add((volatile int *)(p), (int)(v))
#define atomic_subtract_int(p, v) \
    __sync_sub_and_fetch((volatile int *)(p), (int)(v))
#define atomic_add_int(p, v) \
    __sync_add_and_fetch((volatile int *)(p), (int)(v))
#define atomic_load_acq_int(p) \
    __atomic_load_n((volatile int *)(p), __ATOMIC_ACQUIRE)
#define atomic_store_rel_int(p, v) \
    __atomic_store_n((volatile int *)(p), (int)(v), __ATOMIC_RELEASE)
#define atomic_load_acq_32(p) \
    __atomic_load_n((volatile uint32_t *)(p), __ATOMIC_ACQUIRE)
#define atomic_store_rel_32(p, v) \
    __atomic_store_n((volatile uint32_t *)(p), (uint32_t)(v), __ATOMIC_RELEASE)

/* queues */
#define TAILQ_HEAD(name, type) \
    struct name { struct type *tqh_first; struct type **tqh_last; }
#define TAILQ_ENTRY(type) \
    struct { struct type *tqe_next; struct type **tqe_prev; }
#define TAILQ_INIT(head) do { \
    (head)->tqh_first = NULL; (head)->tqh_last = &(head)->tqh_first; } while (0)
#define TAILQ_FIRST(head) ((head)->tqh_first)
#define TAILQ_NEXT(elm, field) ((elm)->field.tqe_next)
#define TAILQ_LAST(head, headname) \
    ((struct headname *)((head)->tqh_last))->tqh_first
#define TAILQ_EMPTY(head) ((head)->tqh_first == NULL)
#define TAILQ_INSERT_HEAD(head, elm, field) do { \
    (elm)->field.tqe_next = (head)->tqh_first; \
    if ((head)->tqh_first != NULL) \
        (head)->tqh_first->field.tqe_prev = &(elm)->field.tqe_next; \
    else \
        (head)->tqh_last = &(elm)->field.tqe_next; \
    (head)->tqh_first = (elm); \
    (elm)->field.tqe_prev = &(head)->tqh_first; } while (0)
#define TAILQ_INSERT_TAIL(head, elm, field) do { \
    (elm)->field.tqe_next = NULL; \
    (elm)->field.tqe_prev = (head)->tqh_last; \
    *(head)->tqh_last = (elm); \
    (head)->tqh_last = &(elm)->field.tqe_next; } while (0)
#define TAILQ_REMOVE(head, elm, field) do { \
    if ((elm)->field.tqe_next != NULL) \
        (elm)->field.tqe_next->field.tqe_prev = (elm)->field.tqe_prev; \
    else \
        (head)->tqh_last = (elm)->field.tqe_prev; \
    *(elm)->field.tqe_prev = (elm)->field.tqe_next; } while (0)
#define TAILQ_FOREACH(var, head, field) \
    for ((var) = TAILQ_FIRST(head); (var) != NULL; (var) = TAILQ_NEXT(var, field))
#define TAILQ_FOREACH_SAFE(var, head, field, tvar) \
    for ((var) = TAILQ_FIRST(head); \
        (var) != NULL && ((tvar) = TAILQ_NEXT(var, field), 1); \
        (var) = (tvar))

#define STAILQ_HEAD(name, type) \
    struct name { struct type *stqh_first; struct type **stqh_last; }
#define STAILQ_ENTRY(type) struct { struct type *stqe_next; }
#define STAILQ_INIT(head) do { \
    (head)->stqh_first = NULL; (head)->stqh_last = &(head)->stqh_first; } while (0)
#define STAILQ_FIRST(head) ((head)->stqh_first)
#define STAILQ_NEXT(elm, field) ((elm)->field.stqe_next)
#define STAILQ_EMPTY(head) ((head)->stqh_first == NULL)
#define STAILQ_INSERT_TAIL(head, elm, field) do { \
    (elm)->field.stqe_next = NULL; \
    *(head)->stqh_last = (elm); \
    (head)->stqh_last = &(elm)->field.stqe_next; } while (0)
#define STAILQ_INSERT_HEAD(head, elm, field) do { \
    if (((elm)->field.stqe_next = (head)->stqh_first) == NULL) \
        (head)->stqh_last = &(elm)->field.stqe_next; \
    (head)->stqh_first = (elm); } while (0)
#define STAILQ_REMOVE_HEAD(head, field) do { \
    (head)->stqh_first = (head)->stqh_first->field.stqe_next; \
    if ((head)->stqh_first == NULL) (head)->stqh_last = &(head)->stqh_first; } while (0)
#define STAILQ_SWAP(head1, head2, type) do { \
    struct type *swap_first = (head1)->stqh_first; \
    struct type **swap_last = (head1)->stqh_last; \
    (head1)->stqh_first = (head2)->stqh_first; \
    (head1)->stqh_last = (head2)->stqh_last; \
    (head2)->stqh_first = swap_first; \
    (head2)->stqh_last = swap_last; \
    if ((head1)->stqh_first == NULL) \
        (head1)->stqh_last = &(head1)->stqh_first; \
    if ((head2)->stqh_first == NULL) \
        (head2)->stqh_last = &(head2)->stqh_first; } while (0)

/* locks */
#define MA_OWNED 0x0001
#define MA_NOTOWNED 0x0002
#define MTX_DEF 0
#define MTX_SPIN 1
#define MTX_RECURSE 2
#define mtx_padalign mtx
struct mtx { struct nvme_os_mtx m; };
void mtx_init(struct mtx *m, const char *name, void *type, int opts);
void mtx_destroy(struct mtx *m);
int mtx_initialized(struct mtx *m);
void mtx_lock(struct mtx *m);
void mtx_unlock(struct mtx *m);
void mtx_assert(struct mtx *m, int what);
int mtx_sleep(void *chan, struct mtx *m, int pri, const char *wmesg, int timo);
#define wakeup nvme_os_wakeup
void nvme_os_wakeup(void *chan);
struct mtx_pool;
extern struct mtx_pool *mtxpool_sleep;
struct mtx *mtx_pool_find(struct mtx_pool *pool, void *ptr);
#define mtx_pool_lock(pool) do { (void)(pool); } while (0)

/* callouts */
#define callout nvme_os_callout
#define task nvme_os_task
void callout_init_mtx(struct nvme_os_callout *c, struct mtx *m, int flags);
void callout_reset_sbt_on(struct nvme_os_callout *c, sbintime_t sbt,
    sbintime_t prec, void (*fn)(void *), void *arg, int cpu, int flags);
void callout_schedule_sbt(struct nvme_os_callout *c, sbintime_t sbt,
    sbintime_t prec, int flags);
void callout_drain(struct nvme_os_callout *c);

/* taskqueue */
typedef int (*taskqueue_enqueue_fn)(void *, struct nvme_os_task *);
struct taskqueue;
struct taskqueue *taskqueue_create(const char *name, int mflags,
    taskqueue_enqueue_fn enqueue, void *context);
int taskqueue_thread_enqueue(void *context, struct nvme_os_task *task);
void taskqueue_start_threads(struct taskqueue **tqp, int count, int pri,
    const char *fmt, ...);
int taskqueue_enqueue(struct taskqueue *tq, struct nvme_os_task *task);
void taskqueue_drain_all(struct taskqueue *tq);
void taskqueue_free(struct taskqueue *tq);
#define TASK_INIT(_t, _prio, _f, _a) do { \
    (_t)->fn = (_f); (_t)->arg = (_a); \
    (_t)->pending = 0; (_t)->queued = 0; (_t)->running = 0; \
    (_t)->next = NULL; (_t)->owner = NULL; } while (0)
#define PI_DISK 1
#define TSENTER() do { } while (0)
#define TSEXIT() do { } while (0)

/* config hooks and event handlers */
struct intr_config_hook {
    void (*ich_func)(void *);
    void *ich_arg;
    int ich_done;
};
int config_intrhook_establish(struct intr_config_hook *hook);
void config_intrhook_disestablish(struct intr_config_hook *hook);
void config_intrhook_drain(struct intr_config_hook *hook);
typedef void *eventhandler_tag;
#define EVENTHANDLER_PRI_ANY 0
extern int nvme_os_mountroot_event;
#define mountroot 0
#define EVENTHANDLER_REGISTER(name, func, arg, pri) ((eventhandler_tag)0)
#define EVENTHANDLER_DEREGISTER(name, tag) do { } while (0)

/* tunables and environment */
int nvme_os_tunable_int(const char *name, int *val);
int nvme_os_tunable_bool(const char *name, bool *val);
int nvme_os_tunable_u64(const char *name, uint64_t *val);
int nvme_os_getenv_array(const char *name, void *data, int size,
    int *read_size, int elem_size, int unsig);
#define TUNABLE_INT_FETCH(name, val) nvme_os_tunable_int((name), (val))
#define TUNABLE_BOOL_FETCH(name, val) nvme_os_tunable_bool((name), (val))
#define TUNABLE_UINT64_FETCH(name, val) nvme_os_tunable_u64((name), (val))
#define getenv_array(name, data, size, rsize, esz, unsig) \
    nvme_os_getenv_array((name), (data), (size), (rsize), (esz), (unsig))
#define GETENV_UNSIGNED 1

/* counter */
typedef void *counter_u64_t;
counter_u64_t counter_u64_alloc(int flags);
void counter_u64_free(counter_u64_t c);
void counter_u64_add(counter_u64_t c, uint64_t v);
uint64_t counter_u64_fetch(counter_u64_t c);

/* smp/cpu */
struct cpuset { unsigned long __bits; };
extern struct cpuset nvme_os_cpuset_domain[1];
#define cpuset_domain nvme_os_cpuset_domain
#define CPU_FFS(p) __builtin_ffs((p)->__bits)
struct pcpu { int pc_domain; };
extern struct pcpu nvme_os_pcpu;
#define pcpu_find(cpu) (&nvme_os_pcpu)
extern int nvme_os_mp_ncpus;
#define mp_ncpus nvme_os_mp_ncpus
#define curcpu 0

/* device / bus / dma */
extern volatile int nvme_os_dummy;

enum { SYS_RES_IRQ = 1, SYS_RES_MEMORY = 2 };
enum { RF_SHAREABLE = 0x1, RF_ACTIVE = 0x2, RF_ALLOCATED = 0x4 };
enum { INTR_TYPE_MISC = 0x1, INTR_MPSAFE = 0x2 };
enum {
    BUS_SPACE_BARRIER_READ = 1,
    BUS_SPACE_BARRIER_WRITE = 2
};
enum {
    BUS_DMASYNC_PREREAD = 0x1,
    BUS_DMASYNC_PREWRITE = 0x2,
    BUS_DMASYNC_POSTREAD = 0x4,
    BUS_DMASYNC_POSTWRITE = 0x8
};
enum {
    BUS_DMA_WAITOK = 0,
    BUS_DMA_NOWAIT = 0x1,
    BUS_DMA_COHERENT = 0x2
};
#define BUS_SPACE_MAXADDR 0xffffffffffffffffULL
#define BUS_PROBE_DEFAULT 0
#define BUS_PROBE_GENERIC 0
#define DEVICE_UNIT_ANY -1

typedef struct resource *bus_space_tag_t;
typedef struct resource *bus_space_handle_t;
typedef int (*bus_dma_filter_t)(void *, bus_addr_t, bus_size_t);
typedef struct bus_dmamap *bus_dmamap_impl_t;

int bus_dma_tag_create(bus_dma_tag_t parent, bus_size_t alignment,
    bus_size_t boundary, bus_addr_t lowaddr, bus_addr_t highaddr,
    bus_dma_filter_t filter, void *filterarg, bus_size_t maxsize,
    int nsegments, bus_size_t maxsegsz, int flags, void *lockfunc,
    void *lockarg, bus_dma_tag_t *dmat);
int bus_dma_tag_destroy(bus_dma_tag_t tag);
void bus_dma_tag_set_domain(bus_dma_tag_t tag, int domain);
int bus_dmamem_alloc(bus_dma_tag_t tag, void **vaddr, int flags,
    bus_dmamap_t *mapp);
void bus_dmamem_free(bus_dma_tag_t tag, void *vaddr, bus_dmamap_t map);
int bus_dmamap_create(bus_dma_tag_t tag, int flags, bus_dmamap_t *mapp);
void bus_dmamap_destroy(bus_dma_tag_t tag, bus_dmamap_t map);
int bus_dmamap_load(bus_dma_tag_t tag, bus_dmamap_t map, void *buf,
    bus_size_t buflen, void (*callback)(void *, bus_dma_segment_t *, int, int),
    void *callback_arg, int flags);
int bus_dmamap_load_mem(bus_dma_tag_t tag, bus_dmamap_t map,
    struct memdesc *mem, void (*callback)(void *, bus_dma_segment_t *, int, int),
    void *callback_arg, int flags);
void bus_dmamap_unload(bus_dma_tag_t tag, bus_dmamap_t map);
void bus_dmamap_sync(bus_dma_tag_t tag, bus_dmamap_t map, int op);
bus_dma_tag_t bus_get_dma_tag(device_t dev);
int bus_get_domain(device_t dev, int *domain);

struct resource *bus_alloc_resource_any(device_t dev, int type, int *rid, int flags);
int bus_activate_resource(device_t dev, struct resource *res);
int bus_release_resource(device_t dev, int type, int rid, struct resource *res);
int bus_setup_intr(device_t dev, struct resource *res, int flags,
    void *filter, void (*handler)(void *), void *arg, void **cookiep);
void bus_teardown_intr(device_t dev, struct resource *res, void *cookie);
void bus_describe_intr(device_t dev, struct resource *res, void *cookie,
    const char *fmt, ...);
void bus_bind_intr(device_t dev, struct resource *res, int cpu);
int rman_get_rid(struct resource *res);
unsigned long long rman_get_size(struct resource *res);
void bus_barrier(struct resource *res, bus_size_t offset, bus_size_t len, int flags);
uint32_t bus_read_4(struct resource *res, bus_size_t off);
void bus_write_4(struct resource *res, bus_size_t off, uint32_t val);
uint8_t bus_read_1(struct resource *res, bus_size_t off);
void bus_write_1(struct resource *res, bus_size_t off, uint8_t val);
int bus_child_present(device_t dev);
int bus_generic_detach(device_t dev);
int bus_attach_children(device_t dev);
device_t device_add_child(device_t dev, const char *name, int unit);
void device_set_ivars(device_t dev, void *ivars);
void *device_get_softc(device_t dev);
const char *device_get_nameunit(device_t dev);
const char *device_get_name(device_t dev);
int device_get_unit(device_t dev);
void device_set_desc(device_t dev, const char *desc);
void device_printf(device_t dev, const char *fmt, ...);
int device_get_children(device_t dev, device_t **childrenp, int *nchildrenp);
int device_is_suspended(device_t dev);
int devctl_notify(const char *system, const char *subsystem, const char *type,
    const char *data);

void pci_save_state(device_t dev);
void pci_restore_state(device_t dev);
bool pcie_flr(device_t dev, int timeout, bool force);

/* memdesc */
static __inline struct memdesc memdesc_vaddr(void *vaddr, size_t len)
{
    struct memdesc m;
    m.type = 1; m.ptr = vaddr; m.len = len; m.offset = 0;
    m.bio = NULL; m.iomd = NULL; m.iomd_off = 0;
    return m;
}
static __inline struct memdesc memdesc_bio(void *bio)
{
    struct memdesc m;
    m.type = 2; m.ptr = NULL; m.len = 0; m.offset = 0;
    m.bio = bio; m.iomd = NULL; m.iomd_off = 0;
    return m;
}
static __inline struct memdesc memdesc_ccb(void *ccb)
{
    struct memdesc m;
    m.type = 3; m.ptr = ccb; m.len = 0; m.offset = 0;
    m.bio = NULL; m.iomd = NULL; m.iomd_off = 0;
    return m;
}
static __inline struct memdesc memdesc_vmpages(vm_page_t *pages, size_t len,
    vm_offset_t offset)
{
    struct memdesc m;
    m.type = 0; m.ptr = pages; m.len = len; m.offset = offset;
    m.bio = NULL; m.iomd = NULL; m.iomd_off = 0;
    return m;
}
static __inline struct memdesc memdesc_eden(void *iomd, uint64_t off,
    uint64_t len)
{
    struct memdesc m;
    m.type = 4; m.ptr = NULL; m.len = len; m.offset = 0;
    m.bio = NULL; m.iomd = iomd; m.iomd_off = off;
    return m;
}

/* sbuf */
#define sbuf_new nvme_os_sbuf_new
#define sbuf_printf nvme_os_sbuf_printf
#define sbuf_vprintf nvme_os_sbuf_vprintf
#define sbuf_cat nvme_os_sbuf_cat
#define sbuf_finish nvme_os_sbuf_finish
#define sbuf_data nvme_os_sbuf_data
#define sbuf_delete nvme_os_sbuf_delete
struct sbuf *nvme_os_sbuf_new(struct sbuf *sb, char *buf, int length, int flags);
int nvme_os_sbuf_printf(struct sbuf *sb, const char *fmt, ...);
int nvme_os_sbuf_vprintf(struct sbuf *sb, const char *fmt, va_list ap);
int nvme_os_sbuf_cat(struct sbuf *sb, const char *str);
int nvme_os_sbuf_finish(struct sbuf *sb);
char *nvme_os_sbuf_data(struct sbuf *sb);
void nvme_os_sbuf_delete(struct sbuf *sb);

/* bio/cdev compatibility for the unused FreeBSD disk front end */
struct thread;
struct uio;
#define BIO_READ 1
#define BIO_WRITE 2
#define BIO_DELETE 3
#define BIO_FLUSH 4
#define BIO_ERROR 0x01
#define BIO_UNMAPPED 0x02
#define BIO_ORDERED 0x04
typedef struct bio *bio_driver_t;
#define SI_UNMAPPED 1
struct bio *g_new_bio(void);
void g_destroy_bio(struct bio *bp);
void biodone(struct bio *bp);
int physread(struct cdev *dev, struct uio *uio, int ioflag);
int physwrite(struct cdev *dev, struct uio *uio, int ioflag);
struct cdevsw {
    int d_version;
    int d_flags;
    void *d_name;
    int (*d_open)(struct cdev *, int, int, struct thread *);
    int (*d_fdopen)(struct cdev *, int, struct thread *);
    int (*d_close)(struct cdev *, int, int, struct thread *);
    int (*d_read)(struct cdev *, struct uio *, int);
    int (*d_write)(struct cdev *, struct uio *, int);
    int (*d_ioctl)(struct cdev *, u_long, caddr_t, int, struct thread *);
    void (*d_strategy)(struct bio *);
    void *d_dump;
    void *d_kqfilter;
    void *d_purge;
    void *d_mmap;
    void *d_mmap_single;
};
#define D_VERSION 1
#define D_DISK 1
struct proc {
    struct { vm_map_t vm_map; } *p_vmspace;
    int td_retval[2];
};
struct thread {
    int td_retval[2];
};
extern struct proc *nvme_os_curproc;
#define curproc nvme_os_curproc
#define PRIBIO 0
#define FWRITE 0x1
#define UID_ROOT 0
#define GID_WHEEL 0
#define SPECNAMELEN 63
#define DISK_IDENT_SIZE 65
#define DIOCGIDENT _IO('d', 1)
#define DIOCGMEDIASIZE _IO('d', 2)
#define DIOCGSECTORSIZE _IO('d', 3)
#define securelevel_gt(a, b) (0)
#define atop_page(x) atop(x)

void make_dev_args_init(struct make_dev_args *args);
int make_dev_s(struct make_dev_args *args, struct cdev **devp, const char *fmt, ...);
struct cdev *make_dev_alias(struct cdev *dev, const char *fmt, ...);
void destroy_dev(struct cdev *dev);

/* vm stubs for the unused ioctl passthrough path */
#define VM_PROT_READ 1
#define VM_PROT_WRITE 2
int vm_fault_hold_pages(vm_map_t map, vm_offset_t addr, vm_size_t len,
    vm_prot_t prot, vm_page_t *ma, int ma_count, int *npages);
void vm_page_unhold_pages(vm_page_t *pages, int npages);

/* modules/ioctls */
#define DECLARE_MODULE(name, data, sub, order)
#define MODULE_VERSION(name, ver)
#define MODULE_DEPEND(name, dep, a, b, c)
typedef int module_t;
typedef struct { const char *name; int (*evhand)(module_t, int, void *); } moduledata_t;
#define SI_SUB_DRIVERS 0
#define SI_ORDER_FIRST 0
#define _IO(g, n) (((g) << 8) | (n))
#define _IOR(g, n, t) (((g) << 8) | (n))
#define _IOW(g, n, t) (((g) << 8) | (n))
#define _IOWR(g, n, t) (((g) << 8) | (n))

#endif /* _NVME_BSD_COMPAT_H */
