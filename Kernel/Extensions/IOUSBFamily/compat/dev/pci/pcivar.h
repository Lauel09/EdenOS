/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * The PCI calls xhci_pci.c makes; glue/EdenUSBController.cpp answers them
 * from the IOPCIDevice.
 */
#ifndef EDEN_USB_PCIVAR_H
#define EDEN_USB_PCIVAR_H

#include "eden_usb_global.h"

uint32_t pci_read_config(device_t dev, int reg, int width);
void	pci_write_config(device_t dev, int reg, uint32_t val, int width);
uint32_t pci_get_devid(device_t dev);
uint16_t pci_get_vendor(device_t dev);
uint16_t pci_get_device(device_t dev);
uint8_t	pci_get_class(device_t dev);
uint8_t	pci_get_subclass(device_t dev);
uint8_t	pci_get_progif(device_t dev);
int	pci_msi_count(device_t dev);
int	pci_msix_count(device_t dev);
int	pci_alloc_msi(device_t dev, int *count);
int	pci_alloc_msix(device_t dev, int *count);
int	pci_release_msi(device_t dev);
int	pci_enable_busmaster(device_t dev);
int	pci_disable_busmaster(device_t dev);
int	pci_msix_table_bar(device_t dev);
int	pci_msix_pba_bar(device_t dev);

#endif /* EDEN_USB_PCIVAR_H */
