/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#ifndef _NVME_IF_EDEN_H
#define _NVME_IF_EDEN_H
/* FreeBSD newbus interface notifications: EdenOS publishes disks from the
 * IOKit layer after attach, so the child notifications are no-ops. */
#define NVME_NS_ADDED(dev, ns) do { (void)(dev); (void)(ns); } while (0)
#define NVME_NS_REMOVED(dev, ns) do { (void)(dev); (void)(ns); } while (0)
#define NVME_NS_CHANGED(dev, nsid) do { (void)(dev); (void)(nsid); } while (0)
#define NVME_CONTROLLER_FAILED(dev) do { (void)(dev); } while (0)
#define NVME_HANDLE_AEN(dev, cpl, id, buf, len) do { \
    (void)(dev); (void)(cpl); (void)(id); (void)(buf); (void)(len); } while (0)
#endif
