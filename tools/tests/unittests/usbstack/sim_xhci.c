/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * The least of an xHCI controller (xHCI 1.2) with one device: capability and
 * operational registers, the command, event and transfer rings, and a HID boot
 * keyboard (HID 1.11) or a bulk-only disk on the first port. Physical addresses are pointers.
 * A thread polls the registers and rings.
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

/* The disk, under "lock". */
static uint8_t medium[SIM_DISK_BLOCKS * 512];
static int disk, fault, hung, stalls, clears;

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
static struct ring command, ring[32];
static unsigned event_index, event_cycle;
static uint8_t setup[8], reply[256];
static unsigned reply_length, reply_offset;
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

static uint32_t *device_context(unsigned slot) {
    const uint64_t *array = (const uint64_t *)(uintptr_t)(reg64(DCBAAP) & ~63ull);

    return (uint32_t *)(uintptr_t)array[slot];
}

static void endpoint_state(unsigned dci, unsigned state) {
    uint32_t *context = device_context(1);

    if (context != NULL)
        context[8 * dci] = (context[8 * dci] & ~7u) | state;
}

static void run_command(struct trb *t) {
    unsigned type = TYPE(t->control), dci = (t->control >> 16) & 31, i;
    const uint8_t *input = (const uint8_t *)(uintptr_t)t->param;
    uint32_t add;
    uint64_t pointer;

    switch (type) {
    case 11: /* Address Device */
        memcpy(&pointer, input + 64 + 8, 8);
        set_ring(&ring[1], pointer);
        ring[1].enabled = 1;
        ring[1].halted = ring[1].stopped = 0;
        device_context(1)[3] = 2u << 27 | 1; /* addressed, address 1 */
        endpoint_state(1, 1);
        break;
    case 12: /* Configure Endpoint */
        add = (t->control & 0x200) ? 0 : ((const uint32_t *)(const void *)input)[1];
        for (i = 2; i < 32; i++) {
            if (!(add & (1u << i)))
                continue;
            memcpy(&pointer, input + 32 * (i + 1) + 8, 8);
            set_ring(&ring[i], pointer);
            ring[i].enabled = 1;
            ring[i].halted = ring[i].stopped = 0;
            endpoint_state(i, 1);
        }
        device_context(1)[3] = 3u << 27 | 1;
        break;
    case 14: /* Reset Endpoint */
        ring[dci].halted = 0;
        ring[dci].stopped = 1;
        endpoint_state(dci, 3);
        break;
    case 15: /* Stop Endpoint */
        ring[dci].stopped = 1;
        endpoint_state(dci, 3);
        break;
    case 16: /* Set TR Dequeue Pointer */
        set_ring(&ring[dci], t->param);
        break;
    case 10: /* Disable Slot */
        memset(ring, 0, sizeof(ring));
        break;
    default:
        break;
    }
    post((uint64_t)(uintptr_t)t, CC_SUCCESS << 24, 33u << 10 | 1u << 24);
}

/* Prepares the data of a control request; returns 0 to stall it. */
static int request(void) {
    const void *data = NULL;
    unsigned length = 0, wlength = setup[6] | setup[7] << 8;
    static const uint8_t status[2];

    reply_offset = 0;
    reply_length = 0;
    if (disk && setup[0] == 0xa1 && setup[1] == 0xfe) { /* GET MAX LUN */
        data = status;
        length = 1;
    } else if (disk && setup[0] == 0x21 && setup[1] == 0xff) { /* reset */
        bot.phase = BOT_CBW;
        return 1;
    } else if (setup[1] == 6) { /* GET_DESCRIPTOR */
        switch (setup[3]) {
        case 1:
            data = disk ? disk_device_desc : device_desc;
            length = sizeof(device_desc);
            break;
        case 2:
            data = disk ? disk_config_desc : config_desc;
            length = disk ? sizeof(disk_config_desc) : sizeof(config_desc);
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
        reply_length = wlength > sizeof(reply) ? sizeof(reply) : wlength;
        return 1; /* SET_IDLE, SET_PROTOCOL, SET_REPORT */
    } else
        return 0;
    reply_length = length < wlength ? length : wlength;
    memcpy(reply, data, reply_length);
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
    if (!(port & PS_CCS))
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
static int transfer(unsigned dci) {
    struct ring *r = &ring[dci];
    struct trb *t;
    uint8_t *data;
    unsigned type, length, n = 0, code = CC_SUCCESS;

    if (!r->enabled || r->halted || r->stopped || (t = peek(r)) == NULL)
        return 0;
    type = TYPE(t->control);
    data = (uint8_t *)(uintptr_t)t->param;
    length = t->status & 0x1ffff;
    if (type == 2) { /* Setup: the eight bytes are in the TRB */
        memcpy(setup, &t->param, 8);
        if (!request()) {
            r->halted = 1;
            endpoint_state(dci, 2);
            post((uint64_t)(uintptr_t)t, CC_STALL << 24, 32u << 10 | dci << 16 | 1u << 24);
            return 0;
        }
        length = 0;
    } else if (type == 1 || type == 3) { /* Normal, Data */
        if (dci == 1) {
            n = reply_length - reply_offset;
            if (n > length)
                n = length;
            if (setup[0] & 0x80)
                memcpy(data, reply + reply_offset, n);
            else {
                memcpy(reply + reply_offset, data, n);
                if (setup[1] == 9 && n > 0) {
                    pthread_mutex_lock(&lock);
                    leds = data[0];
                    pthread_mutex_unlock(&lock);
                }
            }
            reply_offset += n;
        } else if (disk) {
            int moved = bot_transfer(dci, data, length);

            if (moved == -2) {
                r->halted = 1;
                endpoint_state(dci, 2);
                post((uint64_t)(uintptr_t)t, CC_STALL << 24 | length,
                     32u << 10 | dci << 16 | 1u << 24);
                return 0;
            }
            if (moved < 0)
                return 0;
            n = moved;
        } else {
            pthread_mutex_lock(&lock);
            if (!report_pending || !(port & PS_CCS)) {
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
        post((uint64_t)(uintptr_t)t, code << 24 | (length - n), 32u << 10 | dci << 16 | 1u << 24);
    r->next++;
    /* A short packet ends the data of its TD. */
    while (code == CC_SHORT && (t->control & TRB_CHAIN) && (t = peek(r)) != NULL)
        r->next++;
    return 1;
}

static void reset(void) {
    memset(ring, 0, sizeof(ring));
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
    if (handle + offset != (uintptr_t)&regs[PORTSC]) {
        eden_usb_real_bus_space_write_4(tag, handle, offset, value);
        return;
    }
    pthread_mutex_lock(&lock);
    port &= ~(value & PS_CHANGES);
    if (value & PS_PR)
        port |= (port & PS_CCS) ? PS_PED | PS_PRC : PS_PRC;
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
            for (i = 0; i < 9; i++)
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
        __atomic_store_n(&regs[USBSTS], status, __ATOMIC_RELEASE);
        if (cmd & 1) {
            /* A doorbell restarts stopped endpoints. */
            if (__atomic_exchange_n(&regs[DOORBELL + 1], IDLE_DOORBELL, __ATOMIC_ACQ_REL) !=
                IDLE_DOORBELL)
                for (i = 1; i < 32; i++)
                    if (ring[i].stopped) {
                        ring[i].stopped = 0;
                        endpoint_state(i, 1);
                    }
            while ((t = peek(&command)) != NULL) {
                run_command(t);
                command.next++;
            }
            for (i = 1; i < 32; i++)
                while (transfer(i))
                    ;
        }
        usleep(50);
    }
    return NULL;
}

static void plug(int is_disk) {
    pthread_mutex_lock(&lock);
    disk = is_disk;
    memset(&bot, 0, sizeof(bot));
    fault = SIM_DISK_GOOD;
    hung = 0;
    port |= PS_CCS | PS_HIGH | PS_CSC;
    __atomic_store_n(&regs[PORTSC], port, __ATOMIC_RELEASE);
    port_event = 1;
    report_pending = 0;
    leds = -1;
    pthread_mutex_unlock(&lock);
}

void sim_xhci_plug(void) {
    plug(0);
}

void sim_xhci_plug_disk(void) {
    plug(1);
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
    port = PS_PP | PS_CSC;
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
    regs[4] = 1;                          /* HCCPARAMS1: 64-bit addresses */
    regs[5] = 0x2000;                     /* DBOFF */
    regs[6] = 0x1000;                     /* RTSOFF */
    regs[USBSTS] = 1;
    regs[(OPER + 8) / 4] = 1; /* PAGESIZE: 4 KiB */
    regs[PORTSC] = port;
    running = 1;
    pthread_create(&thread, NULL, sim_run, NULL);
    return regs;
}

void sim_xhci_stop(void) {
    __atomic_store_n(&running, 0, __ATOMIC_RELEASE);
    pthread_join(thread, NULL);
}
