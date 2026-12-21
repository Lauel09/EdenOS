// SPDX-License-Identifier: MPL-2.0
// Libraries/libedentelemetry/src/edentelemetry.c
// System & per-process telemetry collector (Mach, libproc, getifaddrs, IOKit).

#include <edentelemetry/edentelemetry.h>

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <errno.h>
#include <ifaddrs.h>
#include <libproc.h>
#include <mach/host_info.h>
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <mach/mach_time.h>
#include <mach/processor_info.h>
#include <mach/vm_map.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/proc_info.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <unistd.h>

static uint64_t mach_to_ns(uint64_t ticks, const mach_timebase_info_data_t *tb) {
    if (tb->denom == 0) return ticks;
    return (uint64_t)(((__uint128_t)ticks * tb->numer) / tb->denom);
}

static bool cf_dict_get_u64(CFDictionaryRef dict, CFStringRef key, uint64_t *out) {
    if (!dict || !key || !out) return false;
    CFTypeRef val = CFDictionaryGetValue(dict, key);
    if (!val || CFGetTypeID(val) != CFNumberGetTypeID()) return false;
    int64_t v = 0;
    if (!CFNumberGetValue((CFNumberRef)val, kCFNumberSInt64Type, &v)) return false;
    *out = (v < 0) ? 0 : (uint64_t)v;
    return true;
}

static void sample_cpu(eden_telemetry_snapshot_t *out) {
    natural_t num_cpus = 0;
    processor_info_array_t info = NULL;
    mach_msg_type_number_t info_cnt = 0;
    kern_return_t kr = host_processor_info(mach_host_self(), PROCESSOR_CPU_LOAD_INFO,
                                           &num_cpus, &info, &info_cnt);
    if (kr != KERN_SUCCESS || num_cpus == 0 || !info) return;

    out->cpu_cores = calloc(num_cpus, sizeof(eden_telemetry_cpu_core_t));
    if (out->cpu_cores) {
        out->cpu_count = num_cpus;
        for (natural_t i = 0; i < num_cpus; i++) {
            const integer_t *cpu = &info[i * CPU_STATE_MAX];
            out->cpu_cores[i].user_ticks   = (uint64_t)(uint32_t)cpu[CPU_STATE_USER];
            out->cpu_cores[i].system_ticks = (uint64_t)(uint32_t)cpu[CPU_STATE_SYSTEM];
            out->cpu_cores[i].idle_ticks   = (uint64_t)(uint32_t)cpu[CPU_STATE_IDLE];
            out->cpu_cores[i].nice_ticks   = (uint64_t)(uint32_t)cpu[CPU_STATE_NICE];
        }
    }
    vm_deallocate(mach_task_self(), (vm_address_t)info,
                  (vm_size_t)info_cnt * sizeof(integer_t));
}

static void sample_vm(eden_telemetry_snapshot_t *out) {
    vm_size_t ps = 4096;
    host_page_size(mach_host_self(), &ps);
    out->vm.page_size = (uint64_t)ps;

    uint64_t memsize = 0;
    size_t msz = sizeof(memsize);
    if (sysctlbyname("hw.memsize", &memsize, &msz, NULL, 0) == 0) {
        out->vm.memsize_bytes = memsize;
    }

    vm_statistics64_data_t vmstat;
    memset(&vmstat, 0, sizeof(vmstat));
    mach_msg_type_number_t cnt = HOST_VM_INFO64_COUNT;
    if (host_statistics64(mach_host_self(), HOST_VM_INFO64,
                          (host_info64_t)&vmstat, &cnt) == KERN_SUCCESS) {
        out->vm.free_pages       = vmstat.free_count;
        out->vm.active_pages     = vmstat.active_count;
        out->vm.inactive_pages   = vmstat.inactive_count;
        out->vm.wire_pages       = vmstat.wire_count;
        out->vm.compressor_pages = vmstat.compressor_page_count;
        out->vm.pageins          = vmstat.pageins;
        out->vm.pageouts         = vmstat.pageouts;
        out->vm.faults           = vmstat.faults;
    }
}

static void sample_procs(eden_telemetry_snapshot_t *out,
                         const mach_timebase_info_data_t *tb) {
    int n_est = proc_listallpids(NULL, 0);
    if (n_est <= 0) return;

    int cap = n_est + 64;
    pid_t *pids = calloc((size_t)cap, sizeof(pid_t));
    if (!pids) return;

    int n = proc_listallpids(pids, (int)((size_t)cap * sizeof(pid_t)));
    if (n <= 0) {
        free(pids);
        return;
    }

    out->procs = calloc((size_t)n, sizeof(eden_telemetry_proc_t));
    if (!out->procs) {
        free(pids);
        return;
    }

    size_t count = 0;
    for (int i = 0; i < n; i++) {
        pid_t pid = pids[i];
        if (pid < 0) continue;

        struct proc_taskallinfo tai;
        memset(&tai, 0, sizeof(tai));
        int got_tai = proc_pidinfo(pid, PROC_PIDTASKALLINFO, 0, &tai, sizeof(tai));

        struct rusage_info_v4 ri;
        memset(&ri, 0, sizeof(ri));
        int got_ri = proc_pid_rusage(pid, RUSAGE_INFO_V4, (rusage_info_t *)&ri);
        if (got_ri != 0) {
            got_ri = proc_pid_rusage(pid, RUSAGE_INFO_V2, (rusage_info_t *)&ri);
        }

        if (got_tai <= 0 && got_ri != 0) continue;

        eden_telemetry_proc_t *p = &out->procs[count++];
        p->pid = pid;
        if (got_tai > 0) {
            p->ppid = (pid_t)tai.pbsd.pbi_ppid;
            p->uid  = tai.pbsd.pbi_uid;
            if (tai.pbsd.pbi_name[0]) {
                strlcpy(p->name, tai.pbsd.pbi_name, sizeof(p->name));
            } else if (tai.pbsd.pbi_comm[0]) {
                strlcpy(p->name, tai.pbsd.pbi_comm, sizeof(p->name));
            }
            p->cpu_user_ns    = mach_to_ns(tai.ptinfo.pti_total_user, tb);
            p->cpu_system_ns  = mach_to_ns(tai.ptinfo.pti_total_system, tb);
            p->resident_bytes = tai.ptinfo.pti_resident_size;
            p->virtual_bytes  = tai.ptinfo.pti_virtual_size;
            p->thread_count   = (uint32_t)tai.ptinfo.pti_threadnum;
        }
        if (p->name[0] == '\0') {
            proc_name(pid, p->name, sizeof(p->name));
        }
        if (got_ri == 0) {
            uint64_t u_ns = mach_to_ns(ri.ri_user_time, tb);
            uint64_t s_ns = mach_to_ns(ri.ri_system_time, tb);
            if (u_ns > p->cpu_user_ns) p->cpu_user_ns = u_ns;
            if (s_ns > p->cpu_system_ns) p->cpu_system_ns = s_ns;
            p->idle_wakeups         = ri.ri_pkg_idle_wkups;
            p->interrupt_wakeups    = ri.ri_interrupt_wkups;
            p->phys_footprint_bytes = ri.ri_phys_footprint;
            p->disk_read_bytes      = ri.ri_diskio_bytesread;
            p->disk_write_bytes     = ri.ri_diskio_byteswritten;
            p->billed_system_ns     = mach_to_ns(ri.ri_billed_system_time, tb);
            p->energy_nj            = 0;
        }
        if (p->phys_footprint_bytes == 0) {
            p->phys_footprint_bytes = p->resident_bytes;
        }
    }
    out->proc_count = count;
    free(pids);
}

static void sample_disks(eden_telemetry_snapshot_t *out) {
    CFMutableDictionaryRef match = IOServiceMatching("IOBlockStorageDriver");
    if (!match) return;

    io_iterator_t iter = 0;
    if (IOServiceGetMatchingServices(kIOMasterPortDefault, match, &iter) != KERN_SUCCESS) {
        return;
    }

    size_t cap = 8;
    out->disks = calloc(cap, sizeof(eden_telemetry_disk_t));
    if (!out->disks) {
        IOObjectRelease(iter);
        return;
    }

    io_object_t obj;
    while ((obj = IOIteratorNext(iter)) != 0) {
        CFTypeRef stats_ref = IORegistryEntryCreateCFProperty(
            obj, CFSTR("Statistics"), kCFAllocatorDefault, 0);
        if (stats_ref && CFGetTypeID(stats_ref) == CFDictionaryGetTypeID()) {
            CFDictionaryRef stats = (CFDictionaryRef)stats_ref;
            if (out->disk_count == cap) {
                cap *= 2;
                eden_telemetry_disk_t *nd = realloc(out->disks, cap * sizeof(eden_telemetry_disk_t));
                if (!nd) {
                    CFRelease(stats_ref);
                    IOObjectRelease(obj);
                    break;
                }
                out->disks = nd;
            }
            eden_telemetry_disk_t *d = &out->disks[out->disk_count++];
            memset(d, 0, sizeof(*d));
            io_name_t iname = {0};
            if (IORegistryEntryGetName(obj, iname) == KERN_SUCCESS) {
                strlcpy(d->name, iname, sizeof(d->name));
            } else {
                strlcpy(d->name, "disk", sizeof(d->name));
            }
            cf_dict_get_u64(stats, CFSTR("Bytes (Read)"), &d->bytes_read);
            cf_dict_get_u64(stats, CFSTR("Bytes (Write)"), &d->bytes_written);
            cf_dict_get_u64(stats, CFSTR("Operations (Read)"), &d->ops_read);
            cf_dict_get_u64(stats, CFSTR("Operations (Write)"), &d->ops_written);
        }
        if (stats_ref) CFRelease(stats_ref);
        IOObjectRelease(obj);
    }
    IOObjectRelease(iter);
}

static void sample_net(eden_telemetry_snapshot_t *out) {
    struct ifaddrs *ifap = NULL;
    if (getifaddrs(&ifap) != 0 || !ifap) return;

    size_t count = 0;
    for (struct ifaddrs *ifa = ifap; ifa; ifa = ifa->ifa_next) {
        if (ifa->ifa_addr && ifa->ifa_addr->sa_family == AF_LINK && ifa->ifa_data) {
            count++;
        }
    }
    if (count == 0) {
        freeifaddrs(ifap);
        return;
    }

    out->nets = calloc(count, sizeof(eden_telemetry_net_t));
    if (out->nets) {
        size_t idx = 0;
        for (struct ifaddrs *ifa = ifap; ifa && idx < count; ifa = ifa->ifa_next) {
            if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_LINK || !ifa->ifa_data) {
                continue;
            }
            const struct if_data *ifd = (const struct if_data *)ifa->ifa_data;
            eden_telemetry_net_t *n = &out->nets[idx++];
            strlcpy(n->name, ifa->ifa_name ? ifa->ifa_name : "", sizeof(n->name));
            n->ibytes   = ifd->ifi_ibytes;
            n->obytes   = ifd->ifi_obytes;
            n->ipackets = ifd->ifi_ipackets;
            n->opackets = ifd->ifi_opackets;
            n->ierrors  = ifd->ifi_ierrors;
            n->oerrors  = ifd->ifi_oerrors;
        }
        out->net_count = idx;
    }
    freeifaddrs(ifap);
}

static void sample_thermal(eden_telemetry_snapshot_t *out) {
    out->thermal.available = false;
    out->thermal.cpu_temp_c = 0.0;
    out->thermal.pressure_level = 0;
    strlcpy(out->thermal.source, "N/A", sizeof(out->thermal.source));

    io_service_t pm = IOServiceGetMatchingService(kIOMasterPortDefault,
                                                  IOServiceMatching("IOPMrootDomain"));
    if (!pm) return;

    CFTypeRef prop = IORegistryEntryCreateCFProperty(
        pm, CFSTR("ThermalPressureLevel"), kCFAllocatorDefault, 0);
    if (prop && CFGetTypeID(prop) == CFNumberGetTypeID()) {
        int32_t lvl = 0;
        if (CFNumberGetValue((CFNumberRef)prop, kCFNumberSInt32Type, &lvl)) {
            out->thermal.pressure_level = lvl;
            out->thermal.available = true;
            strlcpy(out->thermal.source, "IOPMrootDomain", sizeof(out->thermal.source));
        }
    }
    if (prop) CFRelease(prop);
    IOObjectRelease(pm);
}

static void sample_gpu(eden_telemetry_snapshot_t *out) {
    out->gpu.available = false;
    out->gpu.utilization_pct = 0.0;
    out->gpu.memory_used_bytes = 0;
    strlcpy(out->gpu.name, "N/A", sizeof(out->gpu.name));

    io_service_t acc = IOServiceGetMatchingService(kIOMasterPortDefault,
                                                   IOServiceMatching("IOAccelerator"));
    if (!acc) return;

    io_name_t gname = {0};
    if (IORegistryEntryGetName(acc, gname) == KERN_SUCCESS) {
        strlcpy(out->gpu.name, gname, sizeof(out->gpu.name));
    }
    CFTypeRef pstat = IORegistryEntryCreateCFProperty(
        acc, CFSTR("PerformanceStatistics"), kCFAllocatorDefault, 0);
    if (pstat && CFGetTypeID(pstat) == CFDictionaryGetTypeID()) {
        CFDictionaryRef d = (CFDictionaryRef)pstat;
        uint64_t util = 0, mem = 0;
        if (cf_dict_get_u64(d, CFSTR("Device Utilization %"), &util)) {
            out->gpu.utilization_pct = (double)util;
            out->gpu.available = true;
        }
        if (cf_dict_get_u64(d, CFSTR("inUseSystemMemory"), &mem) ||
            cf_dict_get_u64(d, CFSTR("vramUsedBytes"), &mem)) {
            out->gpu.memory_used_bytes = mem;
            out->gpu.available = true;
        }
    }
    if (pstat) CFRelease(pstat);
    IOObjectRelease(acc);
}

int eden_telemetry_sample(eden_telemetry_snapshot_t *out, uint32_t flags) {
    if (!out) return EINVAL;
    memset(out, 0, sizeof(*out));
    if (flags == 0) flags = EDEN_TELEMETRY_ALL;

    mach_timebase_info_data_t tb = {1, 1};
    mach_timebase_info(&tb);
    out->timestamp_ns = mach_to_ns(mach_absolute_time(), &tb);

    struct timeval tv;
    if (gettimeofday(&tv, NULL) == 0) {
        out->walltime_sec = tv.tv_sec;
        out->walltime_usec = tv.tv_usec;
    }

    if (flags & EDEN_TELEMETRY_CPU)     sample_cpu(out);
    if (flags & EDEN_TELEMETRY_VM)      sample_vm(out);
    if (flags & EDEN_TELEMETRY_PROCS)   sample_procs(out, &tb);
    if (flags & EDEN_TELEMETRY_DISK)    sample_disks(out);
    if (flags & EDEN_TELEMETRY_NET)     sample_net(out);
    if (flags & EDEN_TELEMETRY_THERMAL) sample_thermal(out);
    if (flags & EDEN_TELEMETRY_GPU)     sample_gpu(out);

    return 0;
}

void eden_telemetry_free(eden_telemetry_snapshot_t *snap) {
    if (!snap) return;
    free(snap->cpu_cores);
    free(snap->procs);
    free(snap->disks);
    free(snap->nets);
    memset(snap, 0, sizeof(*snap));
}
