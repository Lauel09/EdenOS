/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * The whole stack on a simulated xHCI controller: xhci_pci attaches, the root
 * hub is enumerated by uhub, devices come and go on it and behind a hub, and
 * everything detaches again.
 */
#include "eden_usb_global.h"
#include "eden_usb_stack.h"
#include "eden_usb_desc.h"
#include "eden_usb_dev.h"
#include "eden_usb_hid.h"
#include "sim_xhci.h"

/* The simulated registers sit behind a 64-bit BAR of this size. */
#define BAR_SIZE 0x4000
#define BAR_ADDR 0x10040000ULL
#define WINDOW_BASE 0x10000000ULL
#define WINDOW_SIZE 0x2eff0000ULL
#define WINDOW_TOP ((WINDOW_BASE + WINDOW_SIZE - BAR_SIZE) & ~(uint64_t)(BAR_SIZE - 1))

static void *registers;
static uint8_t config[256] = {[0x00] = 0x36, [0x01] = 0x1b, [0x02] = 0x0d,
                              [0x09] = 0x30, [0x0a] = 0x03, [0x0b] = 0x0c};
static int interrupts, platform_resources, has_window, polled_mode;
static uint64_t mapped;
static void (*poll_handler)(void *);
static void *poll_arg;
static volatile int poll_run;

static uint32_t config_read(void *ctx, int reg, int width) {
    uint32_t v = 0;

    (void)ctx;
    memcpy(&v, config + reg, width);
    return (v);
}

/* The power management capability's control and status register. */
#define PMCSR 0x54

/*
 * BAR0 and BAR1 keep only their address bits, as a 64-bit memory BAR does.
 * Leaving D3 resets the function's configuration (no No_Soft_Reset).
 */
static void config_write(void *ctx, int reg, uint32_t val, int width) {
    (void)ctx;
    if (reg == PMCSR && (config[PMCSR] & 3) == 3 && (val & 3) == 0) {
        memset(config + 0x04, 0, 2);
        memset(config + 0x10, 0, 0x18);
        config[0x10] = 4;
    }
    if (reg == 0x10)
        val = (val & ~(uint32_t)(BAR_SIZE - 1)) | 4;
    memcpy(config + reg, &val, width);
}

static void set_bar(uint64_t addr) {
    config_write(NULL, 0x10, (uint32_t)addr, 4);
    config_write(NULL, 0x14, (uint32_t)(addr >> 32), 4);
    config_write(NULL, 0x04, 0, 2);
}

static int bar_map(void *ctx, int reg, volatile uint8_t **base, size_t *size) {
    (void)ctx;
    if (!platform_resources || reg != 0x10)
        return (1);
    *base = registers;
    *size = SIM_XHCI_SIZE;
    return (0);
}

static int phys_map(void *ctx, uint64_t pa, size_t size, volatile uint8_t **base) {
    (void)ctx;
    /* Memory decoding must be on and the BAR must hold the address. */
    if (size != BAR_SIZE || (config[0x04] & 2) == 0 ||
        pa != (((uint64_t)config_read(NULL, 0x14, 4) << 32) | (config_read(NULL, 0x10, 4) & ~0xfU)))
        return (1);
    mapped = pa;
    *base = registers;
    return (0);
}

static int bridge_window(void *ctx, uint64_t *base, uint64_t *size) {
    (void)ctx;
    *base = WINDOW_BASE;
    *size = WINDOW_SIZE;
    return (!has_window);
}

static struct eden_usb_hw hw;
static struct thread *poll_thread;

static void poll_main(void *arg) {
    (void)arg;
    while (__atomic_load_n(&poll_run, __ATOMIC_ACQUIRE)) {
        poll_handler(poll_arg);
        pause("poll", 1);
    }
    __atomic_store_n(&poll_run, -1, __ATOMIC_RELEASE);
    kthread_exit();
}

static int silent_interrupts, interrupt_lost;

/* An interrupt that is set up but never arrives: watch for that, then poll. */
static void watch_main(void *arg) {
    while (__atomic_load_n(&poll_run, __ATOMIC_ACQUIRE) && !eden_usb_irq_lost(&hw))
        pause("watch", 10);
    if (__atomic_load_n(&poll_run, __ATOMIC_ACQUIRE)) {
        __atomic_store_n(&interrupt_lost, 1, __ATOMIC_RELEASE);
        hw.polled = 1;
    }
    poll_main(arg);
}

static int irq_set(void *ctx, void (*handler)(void *), void *arg) {
    (void)ctx;
    interrupts = handler != NULL;
    if (!polled_mode && !silent_interrupts)
        return (0);
    if (handler != NULL) {
        hw.polled = !silent_interrupts;
        poll_handler = handler;
        poll_arg = arg;
        poll_run = 1;
        return (kthread_add(silent_interrupts ? watch_main : poll_main, NULL, NULL, &poll_thread, 0,
                            0, "poll"));
    }
    __atomic_store_n(&poll_run, 0, __ATOMIC_RELEASE);
    while (__atomic_load_n(&poll_run, __ATOMIC_ACQUIRE) != -1)
        pause("stop", 1);
    return (0);
}

static int root_hub_attached(void) {
    device_t dev = devclass_get_device(devclass_find("uhub"), 0);

    return (dev != NULL && device_is_attached(dev));
}

/* One attach, root hub enumeration and detach. */
static int cycle(const char *name, uint64_t bar, uint64_t want_mapped) {
    void *controller;
    int i, failures = 0;

    memset(&hw, 0, sizeof(hw));
    hw.config_read = config_read;
    hw.config_write = config_write;
    hw.bar_map = bar_map;
    hw.phys_map = phys_map;
    hw.bridge_window = bridge_window;
    hw.irq_set = irq_set;
    set_bar(bar);
    mapped = 0;
    controller = eden_usb_controller_attach(&hw);
    if (controller == NULL) {
        printf("CHECK %s_attach: FAIL\n", name);
        return (1);
    }
    for (i = 0; i < 500 && !root_hub_attached(); i++)
        pause("t", 10);
    if (!interrupts || !root_hub_attached() || mapped != want_mapped) {
        printf("CHECK %s_root_hub: FAIL\n", name);
        failures++;
    }
    if (hw.door_off != 0x2000) { /* DBOFF of the simulator */
        printf("CHECK %s_doorbell_offset: FAIL\n", name);
        failures++;
    }
    if (eden_usb_controller_detach(controller) != 0 || interrupts || root_hub_attached()) {
        printf("CHECK %s_detach: FAIL\n", name);
        failures++;
    }
    return (failures);
}

/* What the IOKit side would hold: the root hub's device handle. */
static struct eden_usb_dev *nub_dev;
static int nub_removals;

void *eden_usb_nub_added(struct eden_usb_dev *dev, void *controller) {
    (void)controller;
    eden_usb_dev_retain(dev);
    if (nub_dev != NULL)
        eden_usb_dev_release(nub_dev);
    nub_dev = dev;
    return (dev);
}

void eden_usb_nub_removed(void *nub) {
    (void)nub;
    __atomic_add_fetch(&nub_removals, 1, __ATOMIC_RELAXED);
}

#define EXPECT(name, ok)                                                                           \
    do {                                                                                           \
        int pass = (ok);                                                                           \
        printf("CHECK %s: %s\n", name, pass ? "PASS" : "FAIL");                                    \
        failures += !pass;                                                                         \
    } while (0)

/* The nubs' view of a device, on the root hub, up to its removal. */
static int nubs(void) {
    static const uint8_t get_device[8] = {0x80, 6, 0, 1, 0, 0, 18, 0};
    static const uint8_t set_address[8] = {0x00, 5, 9, 0, 0, 0, 0, 0};
    struct eden_usb_dev_info info;
    uint8_t desc[18];
    uint32_t actual = 0;
    void *controller;
    int failures = 0, i;

    set_bar(BAR_ADDR);
    nub_removals = 0;
    controller = eden_usb_controller_attach(&hw);
    for (i = 0; i < 500 && !(root_hub_attached() && nub_dev != NULL); i++)
        pause("t", 10);
    if (controller == NULL || nub_dev == NULL || eden_usb_dev_info(nub_dev, &info) != EDEN_USB_OK) {
        printf("CHECK nub_published: FAIL\n");
        return (1);
    }
    EXPECT("nub_info", info.controller == NULL && info.address == 1 && info.parent_address == 0 &&
                           info.config_value == 1 && info.device_desc[0] == 18 &&
                           info.device_desc[4] == 9);
    EXPECT("nub_control",
           eden_usb_dev_control(nub_dev, get_device, desc, &actual, 1000) == EDEN_USB_OK &&
               actual == 18 && memcmp(desc, info.device_desc, 18) == 0);
    EXPECT("nub_control_no_buffer",
           eden_usb_dev_control(nub_dev, get_device, NULL, &actual, 1000) == EDEN_USB_INVAL);
    EXPECT("nub_set_address_refused",
           eden_usb_dev_control(nub_dev, set_address, NULL, &actual, 1000) == EDEN_USB_UNSUPPORTED);
    EXPECT("nub_hub_claimed", eden_usb_dev_iface_claimed(nub_dev, 0) == 1);
    EXPECT("nub_same_config", eden_usb_dev_set_config(nub_dev, 1) == EDEN_USB_OK);
    EXPECT("nub_bad_alt", eden_usb_dev_set_alt(nub_dev, 7, 1) == EDEN_USB_INVAL);
    EXPECT("pipe_no_endpoint", eden_usb_pipe_open(nub_dev, 0x02, 0) == EDEN_USB_INVAL);
    /* The stack runs no transfers on a root hub's endpoint. */
    EXPECT("pipe_root_hub_refused", eden_usb_pipe_open(nub_dev, 0x81, 255) != EDEN_USB_OK);
    EXPECT("detach", eden_usb_controller_detach(controller) == 0);
    EXPECT("nub_removed",
           nub_removals == 1 && eden_usb_dev_info(nub_dev, &info) == EDEN_USB_NODEV &&
               eden_usb_dev_control(nub_dev, get_device, desc, &actual, 1000) == EDEN_USB_NODEV &&
               eden_usb_pipe_open(nub_dev, 0x81, 255) == EDEN_USB_NODEV &&
               eden_usb_dev_set_config(nub_dev, 1) == EDEN_USB_NODEV);
    eden_usb_dev_release(nub_dev);
    nub_dev = NULL;
    return (failures);
}

/* The configuration walk of the nubs, on well-formed and malformed input. */
static int descriptors(void) {
    static const uint8_t good[] = {9, 2, 25, 0, 1, 1, 0, 0,    0, 9, 4, 0, 0,
                                   1, 3, 1,  1, 0, 7, 5, 0x81, 3, 8, 0, 10};
    static const uint8_t zero[] = {9, 2, 13, 0, 1, 1, 0, 0, 0, 0, 4, 0, 0};
    static const uint8_t over[] = {9, 2, 13, 0, 1, 1, 0, 0, 0, 9, 4, 0, 0};
    static const uint8_t head[] = {200, 2, 9, 0, 1, 1, 0, 0, 0};
    const uint8_t *i = eden_usb_next_desc(good, sizeof(good), NULL, 4);
    const uint8_t *e = eden_usb_next_desc(good, sizeof(good), i, 5);
    int failures = 0;

    EXPECT("desc_walk",
           i == good + 9 && e == good + 18 && eden_usb_next_desc(good, sizeof(good), e, 0) == NULL);
    EXPECT("desc_truncated", eden_usb_next_desc(good, 20, i, 5) == NULL);
    EXPECT("desc_zero_length", eden_usb_next_desc(zero, sizeof(zero), NULL, 0) == NULL);
    EXPECT("desc_overlong", eden_usb_next_desc(over, sizeof(over), NULL, 0) == NULL);
    EXPECT("desc_bad_header", eden_usb_next_desc(head, sizeof(head), NULL, 0) == NULL);
    return (failures);
}

int hid_tests(void);                   /* hid_test.c */
int scsi_tests(void);                  /* scsi_test.c */
int disk_on_stack(void (*pull)(void)); /* scsi_test.c */

/* What the IOKit side would hold for the simulated keyboard. */
static struct eden_usb_hid *hid_handle;
static struct eden_usb_hid_info hid_info;
static volatile int hid_added, hid_removed, hid_pressed, hid_released;
static int hid_nub;

static volatile int hid_events;

static void hid_key(void *ctx, uint32_t page, uint32_t usage, int down) {
    (void)ctx;
    (void)down;
    __atomic_add_fetch(&hid_events, 1, __ATOMIC_RELEASE);
    if (page == 7 && usage == 4)
        __atomic_add_fetch(down ? &hid_pressed : &hid_released, 1, __ATOMIC_RELEASE);
}

void *eden_usb_hid_added(struct eden_usb_hid *hid, const struct eden_usb_hid_info *info) {
    hid_handle = hid;
    hid_info = *info;
    eden_usb_hid_retain(hid);
    __atomic_add_fetch(&hid_added, 1, __ATOMIC_RELEASE);
    return (&hid_nub);
}
void eden_usb_hid_sink(void *nub, struct eden_hid_sink *sink) {
    (void)nub;
    memset(sink, 0, sizeof(*sink));
    sink->key = hid_key;
}
void eden_usb_hid_input(void *nub, const uint8_t *report, size_t length) {
    (void)nub;
    (void)report;
    (void)length;
}
void eden_usb_hid_removed(void *nub) {
    (void)nub;
    __atomic_add_fetch(&hid_removed, 1, __ATOMIC_RELEASE);
}

static int wait_for(volatile int *value) {
    int i;

    for (i = 0; i < 500 && __atomic_load_n(value, __ATOMIC_ACQUIRE) == 0; i++)
        pause("t", 10);
    return (__atomic_load_n(value, __ATOMIC_ACQUIRE) == 1);
}

/* A keyboard plugged in, used and unplugged. */
static int keyboard(void) {
    static const uint8_t get_device[8] = {0x80, 6, 0, 1, 0, 0, 18, 0};
    static const uint8_t a_down[8] = {0, 0, 4}, a_up[8] = {0};
    struct eden_usb_dev_info info;
    uint8_t desc[18];
    uint32_t actual = 0;
    void *controller;
    int failures = 0, i;

    set_bar(BAR_ADDR);
    nub_removals = 0;
    sim_xhci_plug(SIM_KEYBOARD);
    controller = eden_usb_controller_attach(&hw);
    EXPECT("kbd_attach", controller != NULL && wait_for(&hid_added));
    if (failures != 0)
        return (failures);
    EXPECT("kbd_info", hid_info.vendor == 0x627 && hid_info.product == 1 &&
                           hid_info.kinds == EDEN_HID_KEYBOARD &&
                           hid_info.descriptor_length == 63 &&
                           strcmp(hid_info.name, "vendor 0x0627 Sim keys") == 0);
    /* The device nub is the keyboard's; the root hub's came first. */
    for (i = 0; i < 500; i++) {
        if (nub_dev != NULL && eden_usb_dev_info(nub_dev, &info) == EDEN_USB_OK &&
            info.device_desc[4] == 0)
            break;
        pause("t", 10);
    }
    EXPECT("kbd_nub", i < 500);
    if (i == 500)
        return (failures);
    EXPECT("kbd_control",
           eden_usb_dev_control(nub_dev, get_device, desc, &actual, 1000) == EDEN_USB_OK &&
               actual == 18 && memcmp(desc, info.device_desc, 18) == 0);
    sim_xhci_report(a_down);
    EXPECT("kbd_key_down", wait_for(&hid_pressed));
    sim_xhci_report(a_up);
    EXPECT("kbd_key_up", wait_for(&hid_released));
    eden_usb_hid_set_leds(hid_handle, EDEN_HID_LED_CAPS);
    for (i = 0; i < 500 && sim_xhci_leds() != 2; i++)
        pause("t", 10);
    EXPECT("kbd_leds", sim_xhci_leds() == 2);
    /* Keys typed one after another, Return and a shifted letter among them. */
    static const uint8_t typed[] = {4, 5, 0x28, 0x2c, 0x65};
    uint8_t press[8] = {0};
    int events = hid_events, want;

    for (i = 0; i < (int)sizeof(typed) * 2; i++) {
        press[2] = (i & 1) ? 0 : typed[i / 2];
        press[0] = (i & 1) ? 0 : (i == 0 ? 0x02 : 0);
        want = events + (i == 0 ? 2 : 3 + i);
        sim_xhci_report(press);
        for (int t = 0; t < 100 && __atomic_load_n(&hid_events, __ATOMIC_ACQUIRE) < want; t++)
            pause("t", 1);
    }
    /* Ten key changes and Shift down and up. */
    EXPECT("kbd_typing", __atomic_load_n(&hid_events, __ATOMIC_ACQUIRE) == events + 12);
    hid_pressed = hid_released = 0;
    sim_xhci_report(a_down);
    EXPECT("kbd_key_held", wait_for(&hid_pressed));
    sim_xhci_unplug();
    EXPECT("kbd_unplug", wait_for(&hid_removed) && wait_for(&hid_released));
    EXPECT("kbd_nub_removed",
           wait_for(&nub_removals) && eden_usb_dev_info(nub_dev, &info) == EDEN_USB_NODEV);
    eden_usb_hid_release(hid_handle);
    EXPECT("kbd_detach", eden_usb_controller_detach(controller) == 0);
    eden_usb_dev_release(nub_dev);
    nub_dev = NULL;
    return (failures);
}

/* A disk plugged in, used, broken and pulled. */
static int storage(void) {
    void *controller;
    int failures = 0;

    set_bar(BAR_ADDR);
    sim_xhci_plug(SIM_DISK);
    controller = eden_usb_controller_attach(&hw);
    EXPECT("usb_disk_controller", controller != NULL);
    if (failures != 0)
        return (failures);
    failures += disk_on_stack(sim_xhci_unplug);
    EXPECT("usb_disk_detach", eden_usb_controller_detach(controller) == 0);
    if (nub_dev != NULL)
        eden_usb_dev_release(nub_dev);
    nub_dev = NULL;
    return (failures);
}

static int wait_count(volatile int *value, int count) {
    int i;

    for (i = 0; i < 500 && __atomic_load_n(value, __ATOMIC_ACQUIRE) < count; i++)
        pause("t", 10);
    return (__atomic_load_n(value, __ATOMIC_ACQUIRE) == count);
}

/* Waits for the nub of the device with this idVendor. */
static int wait_nub(uint16_t vendor, struct eden_usb_dev_info *info) {
    int i;

    for (i = 0; i < 500; i++) {
        struct eden_usb_dev *dev = __atomic_load_n(&nub_dev, __ATOMIC_ACQUIRE);

        if (dev != NULL && eden_usb_dev_info(dev, info) == EDEN_USB_OK &&
            (info->device_desc[8] | info->device_desc[9] << 8) == vendor)
            return (1);
        pause("t", 10);
    }
    return (0);
}

static void drop_nub(void) {
    if (nub_dev != NULL)
        eden_usb_dev_release(nub_dev);
    nub_dev = NULL;
}

static int key_press(void) {
    static const uint8_t a_down[8] = {0, 0, 4}, a_up[8] = {0};
    int ok;

    hid_pressed = hid_released = 0;
    sim_xhci_report(a_down);
    ok = wait_for(&hid_pressed);
    sim_xhci_report(a_up);
    return (wait_for(&hid_released) && ok);
}

/* A keyboard behind a hub: plugged, pulled, plugged again, then the hub goes. */
static int hub_keyboard(void) {
    struct eden_usb_dev_info info;
    void *controller;
    int failures = 0, round;

    set_bar(BAR_ADDR);
    nub_removals = 0;
    hid_added = hid_removed = 0;
    sim_xhci_plug_hub();
    controller = eden_usb_controller_attach(&hw);
    EXPECT("hub_attach", controller != NULL && wait_nub(0x0409, &info) &&
                             info.parent_address == 1 && info.device_desc[4] == 9);
    for (round = 1; round <= 2 && failures == 0; round++) {
        sim_xhci_hub_plug(SIM_KEYBOARD);
        EXPECT("hub_kbd_plug", wait_count(&hid_added, round) && wait_nub(0x0627, &info) &&
                                   info.parent_address > 1 && info.port == 1);
        if (failures != 0)
            break;
        EXPECT("hub_kbd_key", key_press());
        sim_xhci_hub_unplug();
        EXPECT("hub_kbd_unplug", wait_count(&hid_removed, round) &&
                                     wait_count(&nub_removals, round) &&
                                     eden_usb_dev_info(nub_dev, &info) == EDEN_USB_NODEV);
        eden_usb_hid_release(hid_handle);
    }
    sim_xhci_hub_plug(SIM_KEYBOARD);
    EXPECT("hub_kbd_third", wait_count(&hid_added, 3));
    sim_xhci_unplug(); /* the hub, with the keyboard behind it */
    EXPECT("hub_pulled", wait_count(&hid_removed, 3) && wait_count(&nub_removals, 4));
    eden_usb_hid_release(hid_handle);
    EXPECT("hub_detach", eden_usb_controller_detach(controller) == 0);
    drop_nub();
    return (failures);
}

static volatile int pipe_done;
static int pipe_result;

static void pipe_reader(void *arg) {
    struct eden_usb_dev *dev = arg;
    uint8_t data[8];
    uint32_t actual = 0;

    pipe_result = eden_usb_pipe_transfer(dev, 0x81, eden_usb_pipe_generation(dev, 0x81), data,
                                         sizeof(data), 0, &actual);
    __atomic_store_n(&pipe_done, 1, __ATOMIC_RELEASE);
    kthread_exit();
}

/* A transfer of a nub's pipe is pending when the device, its hub or the
 * controller goes. */
static int unplug_pending(void) {
    static const char *const names[] = {"pending_unplug", "pending_hub_pulled",
                                        "pending_controller_detach"};
    struct eden_usb_dev_info info;
    struct eden_usb_dev *dev;
    void *controller;
    uint8_t data[8];
    uint32_t actual;
    int failures = 0, round;

    set_bar(BAR_ADDR);
    sim_xhci_plug_hub();
    controller = eden_usb_controller_attach(&hw);
    for (round = 0; round < 3 && controller != NULL; round++) {
        struct thread *reader;

        if (round == 2) { /* the pulled hub is back */
            pause("t", 200);
            sim_xhci_plug_hub();
        }
        if (round != 1 && !wait_nub(0x0409, &info))
            break;
        sim_xhci_hub_plug(SIM_VENDOR);
        if (!wait_nub(0x1234, &info))
            break;
        dev = nub_dev;
        eden_usb_dev_retain(dev);
        pipe_done = 0;
        if (eden_usb_pipe_open(dev, 0x81, 0) != EDEN_USB_OK ||
            kthread_add(pipe_reader, dev, NULL, &reader, 0, 0, "read") != 0)
            break;
        pause("t", 50);
        if (__atomic_load_n(&pipe_done, __ATOMIC_ACQUIRE))
            break;
        if (round == 0)
            sim_xhci_hub_unplug();
        else if (round == 1)
            sim_xhci_unplug();
        else {
            if (eden_usb_controller_detach(controller) != 0)
                break;
            controller = NULL;
        }
        EXPECT(names[round],
               wait_for(&pipe_done) &&
                   (pipe_result == EDEN_USB_ABORTED || pipe_result == EDEN_USB_NODEV ||
                    pipe_result == EDEN_USB_IOERR) &&
                   eden_usb_pipe_transfer(dev, 0x81, 0, data, 8, 100, &actual) == EDEN_USB_NODEV);
        eden_usb_dev_release(dev);
    }
    if (round != 3)
        printf("round %d done %d result %d\n", round, pipe_done, pipe_result);
    EXPECT("pending_rounds", round == 3);
    if (controller != NULL)
        eden_usb_controller_detach(controller);
    drop_nub();
    return (failures);
}

static void pull_from_hub(void) {
    sim_xhci_hub_unplug();
}

/* A disk behind a hub, pulled from it with requests pending, then behind a new hub. */
static int hub_storage(void) {
    void *controller;
    int failures = 0, round;

    set_bar(BAR_ADDR);
    sim_xhci_plug_hub();
    controller = eden_usb_controller_attach(&hw);
    EXPECT("hub_disk_controller", controller != NULL);
    for (round = 0; round < 3 && failures == 0; round++) {
        if (round == 2)
            sim_xhci_plug_hub();
        sim_xhci_hub_plug(SIM_DISK);
        /* The second round is a re-attach to the same hub port. */
        failures += disk_on_stack(round == 1 ? sim_xhci_unplug : pull_from_hub);
    }
    if (controller != NULL)
        EXPECT("hub_disk_detach", eden_usb_controller_detach(controller) == 0);
    drop_nub();
    return (failures);
}

/* What a PC may hand over: a BIOS that owns the controller, 64 byte contexts,
 * a port without power and a dead SuperSpeed link. */
static int pc_controller(void) {
    void *controller;
    int failures = 0, i;

    set_bar(BAR_ADDR);
    hid_added = hid_removed = 0;
    sim_xhci_platform(1, 1, 0);
    sim_xhci_plug(SIM_KEYBOARD);
    controller = eden_usb_controller_attach(&hw);
    EXPECT("pc_power_ctx64", controller != NULL && wait_count(&hid_added, 1) && key_press());
    EXPECT("pc_bios_handoff", sim_xhci_bios_released());
    if (hid_added == 1)
        eden_usb_hid_release(hid_handle);
    sim_xhci_unplug();
    EXPECT("pc_unplug", wait_count(&hid_removed, 1));
    sim_xhci_wedge();
    for (i = 0; i < 500 && sim_xhci_warm_resets() == 0; i++)
        pause("t", 10);
    EXPECT("pc_warm_reset", sim_xhci_warm_resets() >= 1);
    drop_nub();
    sim_xhci_plug(SIM_DISK);
    failures += disk_on_stack(sim_xhci_unplug);
    EXPECT("pc_detach", eden_usb_controller_detach(controller) == 0);
    drop_nub();
    sim_xhci_platform(0, 0, 1);
    return (failures);
}

/* A function left in D3, and Intel ports that start on the EHCI controller. */
static int pci_state(void) {
    void *controller;
    int failures = 0;

    set_bar(BAR_ADDR);
    config[0x06] |= 0x10; /* capability list */
    config[0x34] = 0x50;
    config[0x50] = 1; /* power management, no next */
    config[0x51] = 0;
    config[PMCSR] = 3;
    platform_resources = 0;
    hw.polled = 0;
    mapped = 0;
    controller = eden_usb_controller_attach(&hw);
    for (int i = 0; i < 500 && !root_hub_attached(); i++)
        pause("t", 10);
    EXPECT("pci_d3_to_d0", controller != NULL && (config[PMCSR] & 3) == 0 && mapped == BAR_ADDR);
    if (controller != NULL)
        eden_usb_controller_detach(controller);
    config[0x06] &= ~0x10;

    set_bar(BAR_ADDR);
    memcpy(config + 0x02, "\x31\x8c", 2); /* 8086:8c31, Lynx Point */
    memcpy(config, "\x86\x80", 2);
    config_write(NULL, 0xd4, 0xf, 4); /* XUSB2PRM */
    config_write(NULL, 0xdc, 0x3, 4); /* USB3PRM */
    controller = eden_usb_controller_attach(&hw);
    EXPECT("pci_port_route", controller != NULL && config_read(NULL, 0xd0, 4) == 0xf &&
                                 config_read(NULL, 0xd8, 4) == 0x3);
    for (int i = 0; i < 500 && !root_hub_attached(); i++)
        pause("t", 10);
    if (controller != NULL)
        eden_usb_controller_detach(controller);
    memcpy(config, "\x36\x1b\x0d\x00", 4);
    platform_resources = 1;
    drop_nub();
    return (failures);
}

/* MSI or INTx that the platform accepts and never delivers. */
static int lost_interrupt(void) {
    void *controller;
    int failures = 0;

    set_bar(BAR_ADDR);
    silent_interrupts = 1;
    interrupt_lost = 0;
    hid_added = 0;
    sim_xhci_plug(SIM_KEYBOARD);
    controller = eden_usb_controller_attach(&hw);
    EXPECT("lost_interrupt_keyboard",
           controller != NULL && wait_count(&hid_added, 1) && key_press() && interrupt_lost == 1);
    if (hid_added == 1)
        eden_usb_hid_release(hid_handle);
    sim_xhci_unplug();
    if (controller != NULL)
        EXPECT("lost_interrupt_detach", eden_usb_controller_detach(controller) == 0);
    silent_interrupts = 0;
    drop_nub();
    return (failures);
}

int main(void) {
    int failures = 0;

    failures += descriptors();
    failures += hid_tests();
    failures += scsi_tests();
    registers = sim_xhci_start();
    eden_usb_stack_init();

    platform_resources = 1;
    failures += cycle("platform_bar", BAR_ADDR, 0);
    /* A bridge without device resources, and no interrupt controller. */
    platform_resources = 0;
    polled_mode = 1;
    failures += cycle("config_bar", BAR_ADDR, BAR_ADDR);
    failures += cycle("high_bar", 0x8000004000ULL, 0x8000004000ULL);
    has_window = 1;
    failures += cycle("unassigned_bar", 0, WINDOW_TOP);
    has_window = 0;
    failures += nubs();
    failures += keyboard();
    failures += storage();
    polled_mode = 0;
    platform_resources = 0;
    failures += lost_interrupt();
    polled_mode = 1;
    failures += cycle("q35_bar", 0x800000000ULL, 0x800000000ULL);
    platform_resources = 1;
    failures += hub_keyboard();
    failures += unplug_pending();
    failures += hub_storage();
    failures += pc_controller();
    failures += pci_state();
    platform_resources = 0;
    set_bar(0);
    if (eden_usb_controller_attach(&hw) != NULL) {
        printf("CHECK unassigned_without_window: FAIL\n");
        failures++;
    }

    sim_xhci_stop();
    printf("CHECK usb_stack_host: %s\n", failures ? "FAIL" : "PASS");
    return (failures != 0);
}
