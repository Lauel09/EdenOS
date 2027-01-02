/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * The least of an xHCI controller (xHCI 1.2): capability, operational and
 * legacy support registers, the command, event and transfer rings, and on the
 * first port a HID boot keyboard (HID 1.11), a bulk-only disk, a vendor device
 * with a silent interrupt pipe, or a two port high speed hub (USB 2.0, ch. 11)
 * with one of those on its first port. Physical addresses are pointers. A
 * thread polls the registers and rings.
 */
#include <pthread.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#include "sim_xhci.h"

#define OPER 0x20
#define USBCMD (OPER / 4)
#define USBSTS (OPER / 4 + 1)
#define CRCR ((OPER + 0x18) / 4)
#define DCBAAP ((OPER + 0x30) / 4)
#define PORTSC ((OPER + 0x400) / 4)
#define ERSTBA ((0x1000 + 0x30) / 4)
#define DOORBELL (0x2000 / 4)

#define PS_CCS 0x1u
#define PS_PED 0x2u
#define PS_PR 0x10u
#define PS_PP 0x200u
#define PS_HIGH (3u << 10)
#define PS_CSC (1u << 17)
#define PS_PRC (1u << 21)
#define PS_CHANGES 0x00fe0000u
#define PS_PLS(s) ((uint32_t)(s) << 5)
#define PS_SUPER (4u << 10)
#define PS_WRC (1u << 19)
#define PS_PLC (1u << 22)
#define PS_WPR (1u << 31)

#define LEGACY (0x2800 / 4) /* USB Legacy Support capability */
#define SLOTS 8

/* Hub port status and change bits (USB 2.0, 11.24.2.7). */
#define HP_CONNECTION 0x001u
#define HP_ENABLE 0x002u
#define HP_POWER 0x100u
#define HP_HIGH 0x400u

#define TRB_CYCLE 1u
#define TRB_TC 2u
#define TRB_CHAIN 0x10u
#define TRB_IOC 0x20u
#define TYPE(c) (((c) >> 10) & 0x3f)

#define CC_SUCCESS 1
#define CC_STALL 6
#define CC_SHORT 13

#define IDLE_DOORBELL 0xffffffffu

struct trb {
    uint64_t param;
    uint32_t status;
    uint32_t control;
};

struct ring {
    struct trb *next;
    int cycle, enabled, halted, stopped;
};

static const uint8_t device_desc[18] = {18,   1,    0x00, 0x02, 0, 0, 0, 64, 0x27,
                                        0x06, 0x01, 0x00, 0x00, 1, 0, 1, 0,  1};
/* As QEMU's usb-kbd: the array's logical maximum is the one byte 0xff. */
static const uint8_t report_desc[63] = {
    0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x75, 0x01, 0x95, 0x08, 0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7,
    0x15, 0x00, 0x25, 0x01, 0x81, 0x02, 0x95, 0x01, 0x75, 0x08, 0x81, 0x01, 0x95, 0x05, 0x75, 0x01,
    0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x91, 0x02, 0x95, 0x01, 0x75, 0x03, 0x91, 0x01, 0x95, 0x06,
    0x75, 0x08, 0x15, 0x00, 0x25, 0xff, 0x05, 0x07, 0x19, 0x00, 0x29, 0xff, 0x81, 0x00, 0xc0};
static const uint8_t config_desc[34] = {
    9, 2,    34,   0, 1, 1, 0,    0xa0, 50, /* configuration */
    9, 4,    0,    0, 1, 3, 1,    1,    0,  /* interface: HID boot keyboard */
    9, 0x21, 0x11, 1, 0, 1, 0x22, 63,   0,  /* HID */
    7, 5,    0x81, 3, 8, 0, 7};             /* interrupt IN */
static const uint8_t product[] = {18, 3,   'S', 0,   'i', 0,   'm', 0,   ' ',
                                  0,  'k', 0,   'e', 0,   'y', 0,   's', 0};
static const uint8_t langids[] = {4, 3, 9, 4};

static const uint8_t disk_device_desc[18] = {18,   1,    0x00, 0x02, 0, 0, 0, 64, 0xf4,
                                             0x46, 0x01, 0x00, 0x00, 1, 0, 1, 0,  1};
static const uint8_t disk_config_desc[32] = {
    9, 2, 32,   0, 1, 1, 0, 0x80, 50, /* configuration */
    9, 4, 0,    0, 2, 8, 6, 0x50, 0,  /* interface: SCSI, bulk only */
    7, 5, 0x81, 2, 0, 2, 0,           /* bulk IN */
    7, 5, 0x02, 2, 0, 2, 0};          /* bulk OUT */

static const uint8_t hub_device_desc[18] = {18,   1,    0x00, 0x02, 9, 0, 1, 64, 0x09,
                                            0x04, 0xaa, 0x55, 0x00, 1, 0, 0, 0,  1};
static const uint8_t hub_config_desc[25] = {9, 2, 25,   0, 1, 1, 0, 0xe0, 0, /* configuration */
                                            9, 4, 0,    0, 1, 9, 0, 0,    0, /* interface: hub */
                                            7, 5, 0x81, 3, 1, 0, 12};        /* status change */
/* Two ports, individual power switching, good 100 ms after power. */
static const uint8_t hub_desc[9] = {9, 0x29, 2, 0x09, 0x00, 50, 0, 0, 0xff};
static const uint8_t vendor_device_desc[18] = {18,   1,    0x00, 0x02, 0xff, 0, 0, 64, 0x34,
                                               0x12, 0x78, 0x56, 0x00, 1,    0, 0, 0,  1};
static const uint8_t vendor_config_desc[25] = {
    9, 2, 25,   0, 1, 1,    0, 0x80, 50, /* configuration */
    9, 4, 0,    0, 1, 0xff, 0, 0,    0,  /* interface: vendor */
    7, 5, 0x81, 3, 8, 0,    7};          /* interrupt IN */

/* The device behind the root port or behind the hub, and the hub, under "lock". */
static int leaf = SIM_KEYBOARD, hub;
static uint16_t hub_status[2], hub_change[2];
static int bios_released, warm_resets, unpowered_plug;
static unsigned ctx_size = 32;

/* The disk, under "lock". */
static uint8_t medium[SIM_DISK_BLOCKS * 512];
static int fault, hung, stalls, clears;

/* The disk's command in progress; the thread's. */
enum { BOT_CBW, BOT_IN, BOT_OUT, BOT_CSW };
static struct {
    int phase, failed;
    uint8_t tag[4], key, asc;
    uint8_t *data, reply[36];
    uint32_t expected, length, done;
} bot;

static uint32_t regs[SIM_XHCI_SIZE / 4];
static volatile int running;
static pthread_t thread;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

/* Under "lock". */
static uint32_t port = PS_PP;
static int port_event, pcd_ticks;
static uint8_t report[8];
static int report_pending, leds = -1;

/* The thread's. */
static struct slot {
    int used, is_hub;
    struct ring ring[32];
    uint8_t setup[8], reply[256];
    unsigned reply_length, reply_offset;
} slots[SLOTS + 1];
static struct ring command;
static unsigned event_index, event_cycle;
static int started;

static uint64_t reg64(int reg) {
    return __atomic_load_n(&regs[reg], __ATOMIC_ACQUIRE) |
           (uint64_t)__atomic_load_n(&regs[reg + 1], __ATOMIC_ACQUIRE) << 32;
}

static void post(uint64_t param, uint32_t status, uint32_t control) {
    const uint64_t *table = (const uint64_t *)(uintptr_t)(reg64(ERSTBA) & ~63ull);
    struct trb *event;
    unsigned size;

    if (table == NULL)
        return;
    size = (uint32_t)table[1];
    event = (struct trb *)(uintptr_t)table[0] + event_index;
    event->param = param;
    event->status = status;
    __atomic_store_n(&event->control, control | event_cycle, __ATOMIC_RELEASE);
    if (++event_index == size) {
        event_index = 0;
        event_cycle ^= 1;
    }
    __atomic_fetch_or(&regs[USBSTS], 8, __ATOMIC_RELEASE);
}

/* The next TRB the driver has handed over, links followed; NULL when none. */
static struct trb *peek(struct ring *r) {
    for (;;) {
        uint32_t control;

        if (r->next == NULL)
            return NULL;
        control = __atomic_load_n(&r->next->control, __ATOMIC_ACQUIRE);
        if ((control & TRB_CYCLE) != (uint32_t)r->cycle)
            return NULL;
        if (TYPE(control) != 6)
            return r->next;
        if (control & TRB_TC)
            r->cycle ^= 1;
        r->next = (struct trb *)(uintptr_t)(r->next->param & ~15ull);
    }
}

static void set_ring(struct ring *r, uint64_t pointer) {
    r->next = (struct trb *)(uintptr_t)(pointer & ~15ull);
    r->cycle = pointer & 1;
}

/* Whether the keyboard, disk or vendor device is still plugged in. */
static int leaf_present(void) {
    return hub ? (hub_status[0] & HP_CONNECTION) != 0 : (port & PS_CCS) != 0;
}

static uint32_t *device_context(unsigned slot) {
    const uint64_t *array = (const uint64_t *)(uintptr_t)(reg64(DCBAAP) & ~63ull);

    return (uint32_t *)(uintptr_t)array[slot];
}

static void endpoint_state(unsigned slot, unsigned dci, unsigned state) {
    uint32_t *context = device_context(slot);
    unsigned at = ctx_size / 4 * dci;

    if (context != NULL)
        context[at] = (context[at] & ~7u) | state;
}

static void open_ring(struct ring *r, const uint8_t *context) {
    uint64_t pointer;

    memcpy(&pointer, context + 8, 8);
    set_ring(r, pointer);
    r->enabled = 1;
    r->halted = r->stopped = 0;
}

static void run_command(struct trb *t) {
    unsigned type = TYPE(t->control), dci = (t->control >> 16) & 31, i;
    unsigned id = t->control >> 24;
    const uint8_t *input = (const uint8_t *)(uintptr_t)t->param;
    struct slot *s = &slots[id <= SLOTS ? id : 0];
    uint32_t add;

    switch (type) {
    case 9: /* Enable Slot */
        for (id = 1; id < SLOTS && slots[id].used; id++)
            ;
        slots[id].used = 1;
        break;
    case 10: /* Disable Slot */
        memset(s, 0, sizeof(*s));
        break;
    case 11: { /* Address Device */
        uint32_t route = ((const uint32_t *)(const void *)(input + ctx_size))[0] & 0xfffff;

        pthread_mutex_lock(&lock);
        s->is_hub = hub && route == 0;
        pthread_mutex_unlock(&lock);
        open_ring(&s->ring[1], input + 2 * ctx_size);
        device_context(id)[3] = 2u << 27 | id; /* addressed */
        endpoint_state(id, 1, 1);
        break;
    }
    case 12: /* Configure Endpoint */
        add = (t->control & 0x200) ? 0 : ((const uint32_t *)(const void *)input)[1];
        for (i = 2; i < 32; i++) {
            if (!(add & (1u << i)))
                continue;
            open_ring(&s->ring[i], input + ctx_size * (i + 1));
            endpoint_state(id, i, 1);
        }
        device_context(id)[3] = 3u << 27 | id;
        break;
    case 14: /* Reset Endpoint */
        s->ring[dci].halted = 0;
        s->ring[dci].stopped = 1;
        endpoint_state(id, dci, 3);
        break;
    case 15: /* Stop Endpoint */
        s->ring[dci].stopped = 1;
        endpoint_state(id, dci, 3);
        break;
    case 16: /* Set TR Dequeue Pointer */
        set_ring(&s->ring[dci], t->param);
        break;
    default:
        break;
    }
    post((uint64_t)(uintptr_t)t, CC_SUCCESS << 24, 33u << 10 | id << 24);
}

/* Hub class requests (USB 2.0, 11.24); returns 0 to stall. */
static int hub_request(struct slot *s, unsigned wlength) {
    const uint8_t *setup = s->setup;
    unsigned value = setup[2] | setup[3] << 8, index = setup[4] - 1u, length = 0;
    uint8_t status[4] = {0};

    if (setup[0] == 0xa0 && setup[1] == 6) {
        length = sizeof(hub_desc) < wlength ? sizeof(hub_desc) : wlength;
        memcpy(s->reply, hub_desc, length);
    } else if (setup[0] == 0xa0 && setup[1] == 0) {
        length = 4;
        memset(s->reply, 0, length);
    } else if (setup[0] == 0xa3 && setup[1] == 0 && index < 2) {
        pthread_mutex_lock(&lock);
        status[0] = hub_status[index];
        status[1] = hub_status[index] >> 8;
        status[2] = hub_change[index];
        pthread_mutex_unlock(&lock);
        length = 4;
        memcpy(s->reply, status, length);
    } else if (setup[0] == 0x23 && (setup[1] == 3 || setup[1] == 1) && index < 2) {
        pthread_mutex_lock(&lock);
        if (setup[1] == 3 && value == 8) /* PORT_POWER */
            hub_status[index] |= HP_POWER;
        else if (setup[1] == 3 && value == 4) { /* PORT_RESET */
            if (hub_status[index] & HP_CONNECTION)
                hub_status[index] |= HP_ENABLE;
            hub_change[index] |= 0x10;
        } else if (setup[1] == 1 && value >= 16 && value <= 20)
            hub_change[index] &= ~(1u << (value - 16));
        else if (setup[1] == 1 && value == 1) /* PORT_ENABLE */
            hub_status[index] &= ~HP_ENABLE;
        pthread_mutex_unlock(&lock);
    } else
        return 0;
    s->reply_length = length;
    return 1;
}

/* Prepares the data of a control request; returns 0 to stall it. */
static int request(struct slot *s) {
    const uint8_t *setup = s->setup;
    const void *data = NULL;
    unsigned length = 0, wlength = setup[6] | setup[7] << 8;
    static const uint8_t status[2];
    int disk, vendor;

    pthread_mutex_lock(&lock);
    disk = !s->is_hub && leaf == SIM_DISK;
    vendor = !s->is_hub && leaf == SIM_VENDOR;
    pthread_mutex_unlock(&lock);
    s->reply_offset = 0;
    s->reply_length = 0;
    if (s->is_hub && (setup[0] == 0xa0 || setup[0] == 0xa3 || setup[0] == 0x23))
        return hub_request(s, wlength);
    if (disk && setup[0] == 0xa1 && setup[1] == 0xfe) { /* GET MAX LUN */
        data = status;
        length = 1;
    } else if (disk && setup[0] == 0x21 && setup[1] == 0xff) { /* reset */
        bot.phase = BOT_CBW;
        return 1;
    } else if (setup[1] == 6) { /* GET_DESCRIPTOR */
        switch (setup[3]) {
        case 1:
            data = s->is_hub ? hub_device_desc
                   : disk    ? disk_device_desc
                   : vendor  ? vendor_device_desc
                             : device_desc;
            length = sizeof(device_desc);
            break;
        case 2:
            if (s->is_hub || vendor) {
                data = vendor ? vendor_config_desc : hub_config_desc;
                length = sizeof(hub_config_desc);
            } else {
                data = disk ? disk_config_desc : config_desc;
                length = disk ? sizeof(disk_config_desc) : sizeof(config_desc);
            }
            break;
        case 3:
            data = setup[2] == 0 ? langids : product;
            length = setup[2] == 0 ? sizeof(langids) : sizeof(product);
            break;
        case 0x22:
            data = report_desc;
            length = sizeof(report_desc);
            break;
        default:
            return 0;
        }
    } else if (setup[0] == 0x80 && setup[1] == 0) {
        data = status;
        length = 2;
    } else if (setup[0] == 0x02 && setup[1] == 1) { /* CLEAR_FEATURE(halt) */
        clears++;
        return 1;
    } else if ((setup[0] & 0x60) == 0 && (setup[1] == 9 || setup[1] == 1 || setup[1] == 11)) {
        return 1; /* SET_CONFIGURATION, CLEAR_FEATURE, SET_INTERFACE */
    } else if (setup[0] == 0x21 && (setup[1] == 10 || setup[1] == 11 || setup[1] == 9)) {
        s->reply_length = wlength > sizeof(s->reply) ? sizeof(s->reply) : wlength;
        return 1; /* SET_IDLE, SET_PROTOCOL, SET_REPORT */
    } else
        return 0;
    s->reply_length = length < wlength ? length : wlength;
    memcpy(s->reply, data, s->reply_length);
    return 1;
}

static uint32_t be32(const uint8_t *b) {
    return (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
}

static void put_be32(uint8_t *b, uint32_t v) {
    b[0] = v >> 24;
    b[1] = v >> 16;
    b[2] = v >> 8;
    b[3] = v;
}

/* Decodes a command block wrapper and prepares its data. */
static void bot_command(const uint8_t *cbw) {
    const uint8_t *cdb = cbw + 15;
    uint32_t lba = be32(cdb + 2), count = cdb[7] << 8 | cdb[8];

    memcpy(bot.tag, cbw + 4, 4);
    memcpy(&bot.expected, cbw + 8, 4);
    memset(bot.reply, 0, sizeof(bot.reply));
    bot.data = bot.reply;
    bot.length = bot.done = 0;
    bot.failed = 0;
    switch (cdb[0]) {
    case 0x00: /* TEST UNIT READY */
    case 0x35: /* SYNCHRONIZE CACHE */
        break;
    case 0x03: /* REQUEST SENSE */
        bot.reply[0] = 0x70;
        bot.reply[2] = bot.key;
        bot.reply[7] = 10;
        bot.reply[12] = bot.asc;
        bot.length = 18;
        bot.key = bot.asc = 0;
        break;
    case 0x12: /* INQUIRY */
        bot.reply[1] = 0x80;
        bot.reply[2] = 6;
        bot.reply[4] = 31;
        memcpy(bot.reply + 8, "Eden    Sim disk        1.0 ", 28);
        bot.length = 36;
        break;
    case 0x25: /* READ CAPACITY(10) */
        put_be32(bot.reply, SIM_DISK_BLOCKS - 1);
        put_be32(bot.reply + 4, 512);
        bot.length = 8;
        break;
    case 0x1a: /* MODE SENSE(6) */
        bot.reply[0] = 3;
        bot.length = 4;
        break;
    case 0x5a: /* MODE SENSE(10) */
        bot.reply[1] = 6;
        bot.length = 8;
        break;
    case 0x28: /* READ(10) */
    case 0x2a: /* WRITE(10) */
        if (lba + count <= SIM_DISK_BLOCKS) {
            bot.data = medium + lba * 512;
            bot.length = count * 512;
            break;
        }
        /* fall through */
    default:
        bot.failed = 1;
        bot.key = 5; /* ILLEGAL REQUEST */
        bot.asc = 0x20;
        break;
    }
    if (bot.length > bot.expected)
        bot.length = bot.expected;
    bot.phase = bot.expected == 0 ? BOT_CSW : (cbw[12] & 0x80) ? BOT_IN : BOT_OUT;
}

/*
 * A bulk TRB of the disk: the bytes moved, -1 to leave it pending, -2 to stall
 * the endpoint.
 */
static int bot_transfer(unsigned dci, uint8_t *data, unsigned length) {
    int n = -1, what = SIM_DISK_GOOD;

    pthread_mutex_lock(&lock);
    if (!leaf_present())
        goto out;
    if (dci == 4 && bot.phase == BOT_CBW) {
        if (length == 31 && memcmp(data, "USBC", 4) == 0) {
            bot_command(data);
            n = length;
        }
        goto out;
    }
    if ((dci == 3 && bot.phase == BOT_IN) || (dci == 4 && bot.phase == BOT_OUT)) {
        /* Faults apply to the medium's data only. */
        if (bot.data != bot.reply && bot.done == 0) {
            what = fault;
            if (what == SIM_DISK_HANG) {
                hung = 1;
                goto out;
            }
            fault = SIM_DISK_GOOD;
        }
        if (what == SIM_DISK_STALL) {
            stalls++;
            bot.failed = 1;
            bot.key = 3; /* MEDIUM ERROR */
            bot.asc = 0x11;
            bot.phase = BOT_CSW;
            n = -2;
            goto out;
        }
        if (what == SIM_DISK_SHORT)
            bot.length /= 2;
    }
    if (dci == 3 && bot.phase == BOT_IN) {
        n = bot.length - bot.done < length ? bot.length - bot.done : length;
        memcpy(data, bot.data + bot.done, n);
        bot.done += n;
        if ((unsigned)n < length || bot.done == bot.expected)
            bot.phase = BOT_CSW;
    } else if (dci == 4 && bot.phase == BOT_OUT) {
        n = length;
        if (!bot.failed && bot.done + length <= bot.length)
            memcpy(bot.data + bot.done, data, length);
        bot.done += n;
        if (bot.done >= bot.expected)
            bot.phase = BOT_CSW;
    } else if (dci == 3 && bot.phase == BOT_CSW && length >= 13) {
        uint32_t residue = bot.expected - (bot.done < bot.length ? bot.done : bot.length);

        memcpy(data, "USBS", 4);
        memcpy(data + 4, bot.tag, 4);
        memcpy(data + 8, &residue, 4);
        data[12] = bot.failed;
        bot.phase = BOT_CBW;
        n = 13;
    }
out:
    pthread_mutex_unlock(&lock);
    return n;
}

/* Moves one TRB of endpoint "dci"; returns 0 when there is nothing to do. */
static int transfer(unsigned id, unsigned dci) {
    struct slot *s = &slots[id];
    struct ring *r = &s->ring[dci];
    struct trb *t;
    uint8_t *data;
    unsigned type, length, n = 0, code = CC_SUCCESS;

    if (!r->enabled || r->halted || r->stopped || (t = peek(r)) == NULL)
        return 0;
    type = TYPE(t->control);
    data = (uint8_t *)(uintptr_t)t->param;
    length = t->status & 0x1ffff;
    if (type == 2) { /* Setup: the eight bytes are in the TRB */
        memcpy(s->setup, &t->param, 8);
        if (!request(s)) {
            r->halted = 1;
            endpoint_state(id, dci, 2);
            post((uint64_t)(uintptr_t)t, CC_STALL << 24, 32u << 10 | dci << 16 | id << 24);
            return 0;
        }
        length = 0;
    } else if (type == 1 || type == 3) { /* Normal, Data */
        if (dci == 1) {
            n = s->reply_length - s->reply_offset;
            if (n > length)
                n = length;
            if (s->setup[0] & 0x80)
                memcpy(data, s->reply + s->reply_offset, n);
            else {
                memcpy(s->reply + s->reply_offset, data, n);
                if (s->setup[1] == 9 && n > 0) {
                    pthread_mutex_lock(&lock);
                    leds = data[0];
                    pthread_mutex_unlock(&lock);
                }
            }
            s->reply_offset += n;
        } else if (s->is_hub) {
            uint8_t bits;

            pthread_mutex_lock(&lock);
            bits = (hub_change[0] ? 2 : 0) | (hub_change[1] ? 4 : 0);
            pthread_mutex_unlock(&lock);
            if (bits == 0 || length == 0)
                return 0; /* NAK */
            data[0] = bits;
            n = 1;
        } else if (leaf == SIM_DISK) {
            int moved = bot_transfer(dci, data, length);

            if (moved == -2) {
                r->halted = 1;
                endpoint_state(id, dci, 2);
                post((uint64_t)(uintptr_t)t, CC_STALL << 24 | length,
                     32u << 10 | dci << 16 | id << 24);
                return 0;
            }
            if (moved < 0)
                return 0;
            n = moved;
        } else {
            pthread_mutex_lock(&lock);
            if (leaf != SIM_KEYBOARD || !report_pending || !leaf_present()) {
                pthread_mutex_unlock(&lock);
                return 0; /* NAK */
            }
            n = length < sizeof(report) ? length : sizeof(report);
            memcpy(data, report, n);
            report_pending = 0;
            pthread_mutex_unlock(&lock);
        }
        if (n < length)
            code = CC_SHORT;
    } else
        length = 0; /* Status, No Op */
    if ((t->control & TRB_IOC) || (code == CC_SHORT && (t->control & 4)))
        post((uint64_t)(uintptr_t)t, code << 24 | (length - n), 32u << 10 | dci << 16 | id << 24);
    r->next++;
    /* A short packet ends the data of its TD. */
    while (code == CC_SHORT && (t->control & TRB_CHAIN) && (t = peek(r)) != NULL)
        r->next++;
    return 1;
}

static void reset(void) {
    memset(slots, 0, sizeof(slots));
    memset(&command, 0, sizeof(command));
    event_index = 0;
    event_cycle = 1;
    started = 0;
}

/*
 * The driver's register writes come through here (run.sh renames the real
 * function), so that a port register reads back right from the next access.
 */
void eden_usb_real_bus_space_write_4(uintptr_t tag, uintptr_t handle, uintptr_t offset,
                                     uint32_t value);
void eden_usb_bsd_bus_space_write_4(uintptr_t tag, uintptr_t handle, uintptr_t offset,
                                    uint32_t value) {
    /* EINT is write one to clear; a driver that never gets it sees it stay. */
    if (handle + offset == (uintptr_t)&regs[USBSTS]) {
        __atomic_fetch_and(&regs[USBSTS], ~(value & 8), __ATOMIC_ACQ_REL);
        return;
    }
    if (handle + offset != (uintptr_t)&regs[PORTSC]) {
        eden_usb_real_bus_space_write_4(tag, handle, offset, value);
        return;
    }
    pthread_mutex_lock(&lock);
    port &= ~(value & PS_CHANGES);
    port = (port & ~PS_PP) | (value & PS_PP);
    if (value & PS_PR)
        port |= (port & PS_CCS) ? PS_PED | PS_PRC : PS_PRC;
    if (value & PS_WPR) { /* the link trains again */
        port = (port & ~PS_PLS(15)) | PS_PLS(5) | PS_WRC;
        warm_resets++;
    }
    if ((port & PS_PP) && unpowered_plug) {
        unpowered_plug = 0;
        port |= PS_CCS | PS_HIGH | PS_CSC;
        port_event = 1;
    }
    __atomic_store_n(&regs[PORTSC], port, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&lock);
}

static void *sim_run(void *arg) {
    (void)arg;
    while (__atomic_load_n(&running, __ATOMIC_ACQUIRE)) {
        uint32_t cmd = __atomic_load_n(&regs[USBCMD], __ATOMIC_ACQUIRE), status;
        unsigned i;
        struct trb *t;

        if (cmd & 2) { /* HCRST clears itself and leaves the controller halted */
            __atomic_store_n(&regs[USBCMD], 0, __ATOMIC_RELEASE);
            cmd = 0;
            reset();
        }
        status = (cmd & 1) ? 0 : 1; /* HCH mirrors Run/Stop */
        if ((cmd & 1) && !started) {
            set_ring(&command, reg64(CRCR) & ~62ull);
            for (i = 0; i <= SLOTS; i++)
                __atomic_store_n(&regs[DOORBELL + i], IDLE_DOORBELL, __ATOMIC_RELEASE);
            started = 1;
        }
        pthread_mutex_lock(&lock);
        if (port_event && started) {
            port_event = 0;
            pcd_ticks = 100;
            post(1u << 24, CC_SUCCESS << 24, 34u << 10);
        }
        if (pcd_ticks > 0) {
            pcd_ticks--;
            status |= 0x10;
        }
        pthread_mutex_unlock(&lock);
        /* The BIOS lets go when the OS asks for the controller. */
        if ((__atomic_load_n(&regs[LEGACY], __ATOMIC_ACQUIRE) & 0x01010000) == 0x01010000) {
            __atomic_fetch_and(&regs[LEGACY], ~0x00010000u, __ATOMIC_ACQ_REL);
            __atomic_store_n(&bios_released, 1, __ATOMIC_RELEASE);
        }
        for (uint32_t old = __atomic_load_n(&regs[USBSTS], __ATOMIC_ACQUIRE);
             !__atomic_compare_exchange_n(&regs[USBSTS], &old, (old & 8) | status, 0,
                                          __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);)
            ;
        if (cmd & 1) {
            unsigned id;

            while ((t = peek(&command)) != NULL) {
                run_command(t);
                command.next++;
            }
            for (id = 1; id <= SLOTS; id++) {
                if (!slots[id].used)
                    continue;
                /* A doorbell restarts stopped endpoints. */
                if (__atomic_exchange_n(&regs[DOORBELL + id], IDLE_DOORBELL, __ATOMIC_ACQ_REL) !=
                    IDLE_DOORBELL)
                    for (i = 1; i < 32; i++)
                        if (slots[id].ring[i].stopped) {
                            slots[id].ring[i].stopped = 0;
                            endpoint_state(id, i, 1);
                        }
                for (i = 1; i < 32; i++)
                    while (transfer(id, i))
                        ;
            }
        }
        usleep(50);
    }
    return NULL;
}

/* A new keyboard, disk or vendor device; "lock" held. */
static void fresh(int kind) {
    leaf = kind;
    memset(&bot, 0, sizeof(bot));
    fault = SIM_DISK_GOOD;
    hung = 0;
    report_pending = 0;
    leds = -1;
}

/* Something arrives on the root port; "lock" held. */
static void connect(void) {
    if (port & PS_PP) {
        port |= PS_CCS | PS_HIGH | PS_CSC;
        port_event = 1;
    } else
        unpowered_plug = 1;
    __atomic_store_n(&regs[PORTSC], port, __ATOMIC_RELEASE);
}

void sim_xhci_plug(int kind) {
    pthread_mutex_lock(&lock);
    hub = 0;
    fresh(kind);
    connect();
    pthread_mutex_unlock(&lock);
}

void sim_xhci_plug_hub(void) {
    pthread_mutex_lock(&lock);
    hub = 1;
    memset(hub_status, 0, sizeof(hub_status));
    memset(hub_change, 0, sizeof(hub_change));
    connect();
    pthread_mutex_unlock(&lock);
}

void sim_xhci_hub_plug(int kind) {
    pthread_mutex_lock(&lock);
    fresh(kind);
    hub_status[0] = (hub_status[0] & HP_POWER) | HP_CONNECTION | HP_HIGH;
    hub_change[0] |= 1;
    pthread_mutex_unlock(&lock);
}

void sim_xhci_hub_unplug(void) {
    pthread_mutex_lock(&lock);
    hub_status[0] &= HP_POWER;
    hub_change[0] |= 1;
    pthread_mutex_unlock(&lock);
}

void sim_xhci_platform(int ctx64, int bios, int powered) {
    pthread_mutex_lock(&lock);
    ctx_size = ctx64 ? 64 : 32;
    __atomic_store_n(&regs[4], 1u | (ctx64 ? 4u : 0) | (uint32_t)LEGACY << 16, __ATOMIC_RELEASE);
    __atomic_store_n(&regs[LEGACY], 1u | (bios ? 0x00010000u : 0), __ATOMIC_RELEASE);
    bios_released = 0;
    warm_resets = 0;
    unpowered_plug = 0;
    port = powered ? PS_PP : 0;
    __atomic_store_n(&regs[PORTSC], port, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&lock);
}

int sim_xhci_bios_released(void) {
    return __atomic_load_n(&bios_released, __ATOMIC_ACQUIRE);
}

void sim_xhci_wedge(void) {
    pthread_mutex_lock(&lock);
    port = (port & PS_PP) | PS_SUPER | PS_PLS(6) | PS_PLC;
    __atomic_store_n(&regs[PORTSC], port, __ATOMIC_RELEASE);
    port_event = 1;
    pthread_mutex_unlock(&lock);
}

int sim_xhci_warm_resets(void) {
    int value;

    pthread_mutex_lock(&lock);
    value = warm_resets;
    pthread_mutex_unlock(&lock);
    return value;
}

uint8_t *sim_xhci_medium(void) {
    return medium;
}

void sim_xhci_disk_fault(int what) {
    pthread_mutex_lock(&lock);
    fault = what;
    hung = 0;
    pthread_mutex_unlock(&lock);
}

int sim_xhci_disk_hung(void) {
    int value;

    pthread_mutex_lock(&lock);
    value = hung;
    pthread_mutex_unlock(&lock);
    return value;
}

void sim_xhci_disk_counts(int *stalled, int *cleared) {
    pthread_mutex_lock(&lock);
    *stalled = stalls;
    *cleared = clears;
    pthread_mutex_unlock(&lock);
}

void sim_xhci_unplug(void) {
    pthread_mutex_lock(&lock);
    port = (port & PS_PP) | PS_CSC;
    hub = 0;
    __atomic_store_n(&regs[PORTSC], port, __ATOMIC_RELEASE);
    port_event = 1;
    pthread_mutex_unlock(&lock);
}

void sim_xhci_report(const uint8_t data[8]) {
    pthread_mutex_lock(&lock);
    memcpy(report, data, 8);
    report_pending = 1;
    pthread_mutex_unlock(&lock);
}

int sim_xhci_leds(void) {
    int value;

    pthread_mutex_lock(&lock);
    value = leds;
    pthread_mutex_unlock(&lock);
    return value;
}

void *sim_xhci_start(void) {
    regs[0] = OPER | (0x0100u << 16);     /* CAPLENGTH, HCIVERSION */
    regs[1] = 8 | (1u << 8) | (4u << 24); /* slots, interrupters, ports */
    sim_xhci_platform(0, 0, 1);           /* HCCPARAMS1: 64-bit addresses */
    regs[5] = 0x2000;                     /* DBOFF */
    regs[6] = 0x1000;                     /* RTSOFF */
    regs[USBSTS] = 1;
    regs[(OPER + 8) / 4] = 1; /* PAGESIZE: 4 KiB */
    running = 1;
    pthread_create(&thread, NULL, sim_run, NULL);
    return regs;
}

void sim_xhci_stop(void) {
    __atomic_store_n(&running, 0, __ATOMIC_RELEASE);
    pthread_join(thread, NULL);
}
