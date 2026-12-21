/*
 * SPDX-License-Identifier: MPL-2.0
 * HB-P8-KERN-1-ioreg-probe.c — Guest userspace IOKit probe for P8-KERN-1.
 *
 * Verifies real IORegistry entries and ACPI/uACPI properties published by
 * IOACPIFamily on both amd64 (ACPIPlatformExpert + IOACPIPlatformDevice)
 * and arm64 (EdenDTPlatformExpert + EdenARM64ACPICoexistence).
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_fails = 0;

static void check_cond(int cond, const char *desc)
{
    if (cond) {
        printf("PROBE_PASS: %s\n", desc);
    } else {
        printf("PROBE_FAIL: %s\n", desc);
        g_fails++;
    }
}

static int has_prop(io_registry_entry_t entry, const char *key)
{
    CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
    if (!k) return 0;
    CFTypeRef v = IORegistryEntryCreateCFProperty(entry, k, kCFAllocatorDefault, 0);
    CFRelease(k);
    if (!v) return 0;
    CFRelease(v);
    return 1;
}

static int get_u64_prop(io_registry_entry_t entry, const char *key, uint64_t *out)
{
    CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
    if (!k) return 0;
    CFTypeRef v = IORegistryEntryCreateCFProperty(entry, k, kCFAllocatorDefault, 0);
    CFRelease(k);
    if (!v) return 0;
    int ok = 0;
    if (CFGetTypeID(v) == CFNumberGetTypeID()) {
        int64_t s = 0;
        if (CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &s)) {
            *out = (uint64_t)s;
            ok = 1;
        }
    } else if (CFGetTypeID(v) == CFBooleanGetTypeID()) {
        *out = CFBooleanGetValue((CFBooleanRef)v) ? 1ULL : 0ULL;
        ok = 1;
    }
    CFRelease(v);
    return ok;
}

static int get_str_prop(io_registry_entry_t entry, const char *key, char *buf, size_t bufsz)
{
    CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
    if (!k) return 0;
    CFTypeRef v = IORegistryEntryCreateCFProperty(entry, k, kCFAllocatorDefault, 0);
    CFRelease(k);
    if (!v) return 0;
    int ok = 0;
    if (CFGetTypeID(v) == CFStringGetTypeID()) {
        ok = CFStringGetCString((CFStringRef)v, buf, (CFIndex)bufsz, kCFStringEncodingUTF8) ? 1 : 0;
    }
    CFRelease(v);
    return ok;
}

static int get_array_count_prop(io_registry_entry_t entry, const char *key)
{
    CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
    if (!k) return -1;
    CFTypeRef v = IORegistryEntryCreateCFProperty(entry, k, kCFAllocatorDefault, 0);
    CFRelease(k);
    if (!v) return -1;
    int cnt = -1;
    if (CFGetTypeID(v) == CFArrayGetTypeID()) {
        cnt = (int)CFArrayGetCount((CFArrayRef)v);
    }
    CFRelease(v);
    return cnt;
}

#if !defined(__aarch64__) && !defined(__arm64__)
static void probe_amd64(void)
{
    io_service_t pe = IOServiceGetMatchingService(
        kIOMasterPortDefault, IOServiceMatching("ACPIPlatformExpert"));
    check_cond(pe != IO_OBJECT_NULL, "ACPIPlatformExpert present in IORegistry");
    if (pe != IO_OBJECT_NULL) {
        uint64_t mcfg_base = 0, pm1a = 0, lapic = 0, uacpi_init = 0, uacpi_eval = 0, dev_cnt = 0;
        int seg_cnt = get_array_count_prop(pe, "acpi-mcfg-segments");
        int got_mcfg = get_u64_prop(pe, "acpi-mcfg-base", &mcfg_base);
        int got_pm1a = get_u64_prop(pe, "acpi-pm1a-cnt-blk", &pm1a);
        int got_lapic = get_u64_prop(pe, "acpi-lapic-address", &lapic);
        int got_uacpi = get_u64_prop(pe, "uacpi-initialized", &uacpi_init);
        int got_eval = get_u64_prop(pe, "uacpi-eval-verified", &uacpi_eval);
        int got_devs = get_u64_prop(pe, "uacpi-device-count", &dev_cnt);

        printf("INFO_AMD64: mcfg_base=0x%llx segs=%d pm1a=0x%llx lapic=0x%llx uacpi_init=%llu uacpi_eval=%llu uacpi_devs=%llu\n",
               (unsigned long long)mcfg_base, seg_cnt,
               (unsigned long long)pm1a, (unsigned long long)lapic,
               (unsigned long long)uacpi_init, (unsigned long long)uacpi_eval,
               (unsigned long long)dev_cnt);

        check_cond(got_mcfg && mcfg_base != 0 && seg_cnt >= 1 &&
                   has_prop(pe, "start-bus") && has_prop(pe, "end-bus"),
                   "MCFG multi-segment properties published on ACPIPlatformExpert");
        check_cond(got_pm1a && pm1a != 0,
                   "FADT PM1a_CNT_BLK published on ACPIPlatformExpert");
        check_cond(got_lapic && lapic != 0,
                   "MADT LAPIC address published on ACPIPlatformExpert");
        check_cond(got_uacpi && uacpi_init == 1 && got_eval && uacpi_eval == 1 &&
                   got_devs && dev_cnt > 0,
                   "uACPI initialized, AML eval verified, and enumerated ACPI devices");

        io_iterator_t plane_iter = IO_OBJECT_NULL;
        int plane_devs = 0;
        int plane_with_path = 0;
        int plane_with_hid = 0;
        if (IORegistryEntryGetChildIterator(pe, "IOACPIPlane", &plane_iter) == KERN_SUCCESS &&
            plane_iter != IO_OBJECT_NULL) {
            io_registry_entry_t child;
            while ((child = IOIteratorNext(plane_iter)) != IO_OBJECT_NULL) {
                plane_devs++;
                if (has_prop(child, "acpi-path")) plane_with_path++;
                if (has_prop(child, "_HID") || has_prop(child, "IOName")) plane_with_hid++;
                IOObjectRelease(child);
            }
            IOObjectRelease(plane_iter);
        }
        printf("INFO_AMD64: IOACPIPlane children=%d with_path=%d with_hid=%d\n",
               plane_devs, plane_with_path, plane_with_hid);
        check_cond(plane_devs > 0 && plane_with_path > 0,
                   "real IOACPIPlatformDevice nodes present in IOACPIPlane with acpi-path");
        IOObjectRelease(pe);
    }

    io_iterator_t iter = IO_OBJECT_NULL;
    kern_return_t kr = IOServiceGetMatchingServices(
        kIOMasterPortDefault, IOServiceMatching("IOACPIPlatformDevice"), &iter);
    int acpi_devs = 0;
    int with_hid = 0;
    int with_path = 0;
    if (kr == KERN_SUCCESS && iter != IO_OBJECT_NULL) {
        io_service_t dev;
        while ((dev = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
            acpi_devs++;
            if (has_prop(dev, "acpi-path")) with_path++;
            if (has_prop(dev, "_HID") || has_prop(dev, "IOName")) with_hid++;
            IOObjectRelease(dev);
        }
        IOObjectRelease(iter);
    }
    printf("INFO_AMD64: IOACPIPlatformDevice matched=%d with_path=%d with_hid=%d\n",
           acpi_devs, with_path, with_hid);
    check_cond(acpi_devs > 0 && with_path > 0,
               "real IOACPIPlatformDevice services registered and matchable via IOKit");
}

#else
static void probe_arm64(void)
{
    io_service_t dt_pe = IOServiceGetMatchingService(
        kIOMasterPortDefault, IOServiceMatching("EdenDTPlatformExpert"));
    check_cond(dt_pe != IO_OBJECT_NULL, "EdenDTPlatformExpert present in IORegistry");
    if (dt_pe != IO_OBJECT_NULL) {
        IOObjectRelease(dt_pe);
    }

    io_service_t coex = IOServiceGetMatchingService(
        kIOMasterPortDefault, IOServiceMatching("EdenARM64ACPICoexistence"));
    check_cond(coex != IO_OBJECT_NULL, "EdenARM64ACPICoexistence present in IORegistry");
    if (coex != IO_OBJECT_NULL) {
        char arch_str[32] = {0};
        char mode_str[64] = {0};
        uint64_t uacpi_avail = 0, rsdp = 0, uacpi_init = 0, gicd = 0, gicc = 0, gtdt_el1 = 0, mcfg = 0, psci = 0;
        int got_arch = get_str_prop(coex, "ioacpi-arch", arch_str, sizeof(arch_str));
        int got_mode = get_str_prop(coex, "acpi-mode", mode_str, sizeof(mode_str));
        int got_avail = get_u64_prop(coex, "uacpi-available", &uacpi_avail);
        get_u64_prop(coex, "acpi-rsdp-phys", &rsdp);
        get_u64_prop(coex, "uacpi-initialized", &uacpi_init);
        get_u64_prop(coex, "acpi-gicd-base", &gicd);
        get_u64_prop(coex, "acpi-gicc-count", &gicc);
        get_u64_prop(coex, "acpi-gtdt-nonsecure-el1-gsiv", &gtdt_el1);
        get_u64_prop(coex, "acpi-mcfg-base", &mcfg);
        get_u64_prop(coex, "acpi-psci-compliant", &psci);

        printf("INFO_ARM64: arch=%s mode=%s uacpi_avail=%llu rsdp=0x%llx uacpi_init=%llu gicd=0x%llx gicc=%llu gtdt_el1=%llu mcfg=0x%llx psci=%llu\n",
               arch_str, mode_str,
               (unsigned long long)uacpi_avail, (unsigned long long)rsdp,
               (unsigned long long)uacpi_init, (unsigned long long)gicd,
               (unsigned long long)gicc, (unsigned long long)gtdt_el1,
               (unsigned long long)mcfg, (unsigned long long)psci);

        check_cond(got_arch && strcmp(arch_str, "arm64") == 0, "ioacpi-arch == arm64");
        check_cond(got_avail && uacpi_avail == 1, "uacpi-available == true");
        check_cond(got_mode && (strcmp(mode_str, "acpi+dt-coexistence") == 0 ||
                                strcmp(mode_str, "dt-only-coexistence") == 0),
                   "acpi-mode coexistence property published");

        if (strcmp(mode_str, "acpi+dt-coexistence") == 0) {
            check_cond(rsdp != 0 && uacpi_init == 1, "arm64 UEFI RSDP discovered & uACPI initialized");
            check_cond(gicd != 0 && gicc > 0, "arm64 MADT GICD/GICC parsed & published");
            check_cond(gtdt_el1 != 0, "arm64 GTDT generic timer GSIV parsed & published");
            check_cond(mcfg != 0, "arm64 MCFG ECAM base parsed & published");
        }
        IOObjectRelease(coex);
    }
}

#endif

int main(void)
{
#if defined(__aarch64__) || defined(__arm64__)
    probe_arm64();
#else
    probe_amd64();
#endif
    printf("PROBE_SUMMARY: FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
