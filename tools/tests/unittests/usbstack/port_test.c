/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Descriptor parsing on short, oversized and malformed input, and the glue
 * the FreeBSD sources depend on. Every descriptor sits in an exact-size heap
 * block so that AddressSanitizer catches any read past it.
 */
#include "eden_usb_global.h"

static int failures;

#define CHECK(cond, what)                                                                          \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            failures++;                                                                            \
            printf("CHECK %s: FAIL (line %d)\n", what, __LINE__);                                  \
        }                                                                                          \
    } while (0)

/* A configuration whose wTotalLength matches the block, as upstream ensures. */
static struct usb_config_descriptor *config(const uint8_t *body, size_t len) {
    uint8_t *p = eden_os_alloc(9 + len);
    struct usb_config_descriptor *cd = (void *)p;

    cd->bLength = 9;
    cd->bDescriptorType = UDESC_CONFIG;
    USETW(cd->wTotalLength, 9 + len);
    if (len)
        memcpy(p + 9, body, len);
    return (cd);
}

static int walk(const uint8_t *body, size_t len) {
    struct usb_config_descriptor *cd = config(body, len);
    struct usb_descriptor *d = NULL;
    int n = 0;

    while ((d = usb_desc_foreach(cd, d)) != NULL && n < 1000)
        n++;
    eden_os_free(cd);
    return (n);
}

static void test_descriptors(void) {
    static const uint8_t good[] = {9, UDESC_INTERFACE, 0,    0, 1, 3, 1, 1, 0,
                                   7, UDESC_ENDPOINT,  0x81, 3, 8, 0, 10};
    static const uint8_t zero_len[] = {0, UDESC_INTERFACE, 0};
    static const uint8_t short_len[] = {2, UDESC_INTERFACE};
    static const uint8_t oversized[] = {255, UDESC_INTERFACE, 0, 0};
    static const uint8_t lone_byte[] = {9};
    uint8_t body[64] = {0};
    uint32_t seed = 1;
    int i, j;

    CHECK(walk(good, sizeof(good)) == 3, "walk_good");
    CHECK(walk(NULL, 0) == 1, "walk_header_only");
    CHECK(walk(zero_len, sizeof(zero_len)) == 1, "walk_zero_length");
    CHECK(walk(short_len, sizeof(short_len)) == 1, "walk_short_length");
    CHECK(walk(oversized, sizeof(oversized)) == 1, "walk_oversized");
    CHECK(walk(lone_byte, sizeof(lone_byte)) == 1, "walk_lone_byte");

    /* Random and truncated bytes must neither loop nor read outside. */
    for (i = 0; i < 20000; i++) {
        int len = i % (int)sizeof(body);
        struct usb_config_descriptor *cd;
        struct usb_idesc_parse_state ps;
        struct usb_interface_descriptor *id;
        int n = 0;

        for (j = 0; j < len; j++) {
            seed = seed * 1103515245 + 12345;
            body[j] = (seed >> 16) & ((j & 1) ? 7 : 31);
        }
        CHECK(walk(body, len) <= len + 1, "walk_random_bounded");
        cd = config(body, len);
        memset(&ps, 0, sizeof(ps));
        while ((id = usb_idesc_foreach(cd, &ps)) != NULL && n < 1000) {
            struct usb_endpoint_descriptor *ed = NULL;
            int k = 0;

            while ((ed = usb_edesc_foreach(cd, ed)) != NULL && k < 1000)
                k++;
            n++;
        }
        CHECK(n < 1000, "idesc_random_bounded");
        (void)usbd_get_no_alts(cd, (void *)(cd + 0));
        (void)usbd_get_no_descriptors(cd, UDESC_ENDPOINT);
        eden_os_free(cd);
    }
}

struct dma_result {
    int nseg;
    int error;
    bus_size_t total;
    bus_size_t largest;
};

static void dma_cb(void *arg, bus_dma_segment_t *segs, int nseg, int error) {
    struct dma_result *r = arg;
    int i;

    r->nseg = nseg;
    r->error = error;
    for (i = 0; i < nseg; i++) {
        r->total += segs[i].ds_len;
        if (segs[i].ds_len > r->largest)
            r->largest = segs[i].ds_len;
    }
}

static void test_dma(void) {
    bus_dma_tag_t tag;
    bus_dmamap_t map;
    struct dma_result r;
    void *va;

    CHECK(bus_dma_tag_create(NULL, 4096, 4096, ~0ULL, ~0ULL, NULL, NULL, 3 * 4096, 3, 4096, 0, NULL,
                             NULL, &tag) == 0,
          "dma_tag");
    CHECK(bus_dmamem_alloc(tag, &va, 0, &map) == 0, "dma_alloc");
    memset(&r, 0, sizeof(r));
    CHECK(bus_dmamap_load(tag, map, va, 3 * 4096, dma_cb, &r, 0) == 0, "dma_load");
    CHECK(r.nseg == 3 && r.total == 3 * 4096 && r.largest == 4096, "dma_segments");
    /* More segments than the tag allows fails instead of overrunning. */
    memset(&r, 0, sizeof(r));
    CHECK(bus_dmamap_load(tag, map, (uint8_t *)va + 1, 3 * 4096, dma_cb, &r, 0) == EFBIG &&
              r.error == EFBIG && r.nseg == 0,
          "dma_efbig");
    bus_dmamem_free(tag, va, map);
    bus_dma_tag_destroy(tag);
}

static struct mtx test_mtx;
static struct cv test_cv;
static int fired;

static void tick(void *arg) {
    (void)arg;
    CHECK(mtx_owned(&test_mtx), "callout_holds_mutex");
    fired++;
    cv_broadcast(&test_cv);
}

static int rearmed;

static void rearm(void *arg) {
    __atomic_add_fetch(&rearmed, 1, __ATOMIC_SEQ_CST);
    callout_reset(arg, 2, rearm, arg);
}

static void test_sync(void) {
    struct callout co;
    int i;

    mtx_init(&test_mtx, "t", NULL, MTX_DEF | MTX_RECURSE);
    cv_init(&test_cv, "t");
    callout_init_mtx(&co, &test_mtx, 0);

    mtx_lock(&test_mtx);
    mtx_lock(&test_mtx);
    callout_reset(&co, 10, tick, NULL);
    CHECK(callout_pending(&co), "callout_pending");
    /* cv_wait releases a recursively held mutex completely. */
    while (fired == 0 && cv_timedwait(&test_cv, &test_mtx, 2000) != EWOULDBLOCK)
        ;
    CHECK(fired == 1 && !callout_pending(&co), "callout_fires_once");
    CHECK(test_mtx.recurse == 1, "recursion_restored");

    callout_reset(&co, 5, tick, NULL);
    callout_stop(&co);
    CHECK(cv_timedwait(&test_cv, &test_mtx, 40) == EWOULDBLOCK && fired == 1,
          "callout_stop_under_mutex");

    /* A handler blocked on the mutex must not run after a stop. */
    callout_reset(&co, 1, tick, NULL);
    pause("t", 30);
    callout_stop(&co);
    mtx_unlock(&test_mtx);
    mtx_unlock(&test_mtx);
    pause("t", 30);
    CHECK(fired == 1, "callout_stop_while_firing");

    callout_drain(&co);
    callout_drain(&co); /* draining twice is harmless */
    CHECK(!callout_pending(&co), "callout_drained_not_pending");
    callout_stop(&co);

    /* FreeBSD allows arming a drained callout again; it keeps its mutex. */
    mtx_lock(&test_mtx);
    callout_reset(&co, 5, tick, NULL);
    while (fired == 1 && cv_timedwait(&test_cv, &test_mtx, 2000) != EWOULDBLOCK)
        ;
    CHECK(fired == 2, "callout_rearm_after_drain");
    mtx_unlock(&test_mtx);
    callout_drain(&co);

    /* A handler that re-arms itself must not survive a drain. */
    callout_reset(&co, 1, rearm, &co);
    pause("t", 30);
    callout_drain(&co);
    i = __atomic_load_n(&rearmed, __ATOMIC_SEQ_CST);
    pause("t", 30);
    CHECK(i > 1 && i == __atomic_load_n(&rearmed, __ATOMIC_SEQ_CST), "callout_drain_stops_rearm");
    mtx_destroy(&test_mtx);
}

/* The thread itself clears the pointer on exit, as usb_process.c does. */
static struct thread *test_td;
static struct cv thread_cv;
static struct mtx thread_mtx;

static void exiting_thread(void *arg) {
    (void)arg;
    mtx_lock(&thread_mtx);
    CHECK(test_td != NULL, "kthread_pointer_set_in_thread");
    test_td = NULL;
    cv_broadcast(&thread_cv);
    mtx_unlock(&thread_mtx);
    kthread_exit();
}

static void test_kthread(void) {
    mtx_init(&thread_mtx, "k", NULL, MTX_DEF);
    cv_init(&thread_cv, "k");
    mtx_lock(&thread_mtx);
    CHECK(kthread_add(exiting_thread, &thread_cv, NULL, &test_td, 0, 0, "t") == 0 &&
              test_td != NULL,
          "kthread_pointer_set");
    while (test_td != NULL && cv_timedwait(&thread_cv, &thread_mtx, 2000) != EWOULDBLOCK)
        ;
    CHECK(test_td == NULL, "kthread_exit_clears_pointer");
    mtx_unlock(&thread_mtx);
    mtx_destroy(&thread_mtx);
}

int main(void) {
    test_kthread();
    test_descriptors();
    test_dma();
    test_sync();
    printf("CHECK usb_port_host: %s\n", failures ? "FAIL" : "PASS");
    return (failures != 0);
}
