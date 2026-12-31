/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * The whole stack on a simulated xHCI controller: xhci_pci attaches, the root
 * hub is enumerated by uhub, and everything detaches again.
 */
#include "eden_usb_global.h"
#include "eden_usb_stack.h"
#include "sim_xhci.h"

static void *registers;
static uint8_t config[256] = {[0x00] = 0x36, [0x01] = 0x1b, [0x02] = 0x0d,
                              [0x09] = 0x30, [0x0a] = 0x03, [0x0b] = 0x0c};
static int interrupts;

static uint32_t config_read(void *ctx, int reg, int width) {
    uint32_t v = 0;

    (void)ctx;
    memcpy(&v, config + reg, width);
    return (v);
}

static void config_write(void *ctx, int reg, uint32_t val, int width) {
    (void)ctx;
    memcpy(config + reg, &val, width);
}

static int bar_map(void *ctx, int reg, volatile uint8_t **base, size_t *size) {
    (void)ctx;
    if (reg != 0x10)
        return (1);
    *base = registers;
    *size = SIM_XHCI_SIZE;
    return (0);
}

static int irq_set(void *ctx, void (*handler)(void *), void *arg) {
    (void)ctx;
    (void)arg;
    interrupts = handler != NULL;
    return (0);
}

static struct eden_usb_hw hw = {NULL, config_read, config_write, bar_map, irq_set};

static int root_hub_attached(void) {
    device_t dev = devclass_get_device(devclass_find("uhub"), 0);

    return (dev != NULL && device_is_attached(dev));
}

int main(void) {
    void *controller;
    int i, failures = 0;

    registers = sim_xhci_start();
    eden_usb_stack_init();
    controller = eden_usb_controller_attach(&hw);
    if (controller == NULL) {
        printf("CHECK xhci_attach: FAIL\n");
        return (1);
    }
    for (i = 0; i < 500 && !root_hub_attached(); i++)
        pause("t", 10);
    if (!interrupts || !root_hub_attached()) {
        printf("CHECK root_hub: FAIL\n");
        failures++;
    }
    if (eden_usb_controller_detach(controller) != 0 || interrupts || root_hub_attached()) {
        printf("CHECK xhci_detach: FAIL\n");
        failures++;
    }
    sim_xhci_stop();
    printf("CHECK usb_stack_host: %s\n", failures ? "FAIL" : "PASS");
    return (failures != 0);
}
