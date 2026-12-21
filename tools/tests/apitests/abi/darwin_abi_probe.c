/* SPDX-License-Identifier: MPL-2.0 */
/*
 * darwin_abi_probe.c -- Strictly macOS-clean compile-time ABI layout & constant probe.
 *
 * Verified by tools/tests/abi-check.sh against BOTH Apple's host MacOSX.sdk and
 * EdenOS's arm64 + amd64 SDKs. Every constant emitted via ABI_VAL() must match
 * Apple's ABI identically on both architectures.
 */

#include <errno.h>
#include <fcntl.h>
#include <mach-o/loader.h>
#include <mach/kern_return.h>
#include <mach/message.h>
#include <mach/vm_prot.h>
#include <signal.h>
#include <stdalign.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/event.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <time.h>

#define ABI_VAL(name, expr) const uint64_t ABI_##name __attribute__((used)) = (uint64_t)(expr)

#define ABI_TYPE(tag, type)                                                                        \
    ABI_VAL(sizeof_##tag, sizeof(type));                                                           \
    ABI_VAL(alignof_##tag, _Alignof(type))

#define ABI_OFF(tag, type, field) ABI_VAL(offsetof_##tag##_##field, offsetof(type, field))

/* --- Fundamental LP64 / Darwin scalar types --- */
ABI_TYPE(void_ptr, void *);
ABI_TYPE(size_t, size_t);
ABI_TYPE(off_t, off_t);
ABI_TYPE(time_t, time_t);
ABI_TYPE(uid_t, uid_t);
ABI_TYPE(gid_t, gid_t);
ABI_TYPE(pid_t, pid_t);
ABI_TYPE(mode_t, mode_t);
ABI_TYPE(dev_t, dev_t);
ABI_TYPE(ino_t, ino_t);
ABI_TYPE(timespec, struct timespec);
ABI_OFF(timespec, struct timespec, tv_sec);
ABI_OFF(timespec, struct timespec, tv_nsec);

/* --- POSIX / BSD struct stat ABI --- */
ABI_TYPE(stat, struct stat);
ABI_OFF(stat, struct stat, st_dev);
ABI_OFF(stat, struct stat, st_mode);
ABI_OFF(stat, struct stat, st_nlink);
ABI_OFF(stat, struct stat, st_ino);
ABI_OFF(stat, struct stat, st_uid);
ABI_OFF(stat, struct stat, st_gid);
ABI_OFF(stat, struct stat, st_rdev);
ABI_OFF(stat, struct stat, st_size);
ABI_OFF(stat, struct stat, st_blocks);
ABI_OFF(stat, struct stat, st_blksize);
ABI_OFF(stat, struct stat, st_flags);

/* --- kqueue / struct kevent + kevent64_s ABI --- */
ABI_TYPE(kevent, struct kevent);
ABI_OFF(kevent, struct kevent, ident);
ABI_OFF(kevent, struct kevent, filter);
ABI_OFF(kevent, struct kevent, flags);
ABI_OFF(kevent, struct kevent, fflags);
ABI_OFF(kevent, struct kevent, data);
ABI_OFF(kevent, struct kevent, udata);

ABI_TYPE(kevent64_s, struct kevent64_s);
ABI_OFF(kevent64_s, struct kevent64_s, ident);
ABI_OFF(kevent64_s, struct kevent64_s, filter);
ABI_OFF(kevent64_s, struct kevent64_s, flags);
ABI_OFF(kevent64_s, struct kevent64_s, fflags);
ABI_OFF(kevent64_s, struct kevent64_s, data);
ABI_OFF(kevent64_s, struct kevent64_s, udata);
ABI_OFF(kevent64_s, struct kevent64_s, ext);

/* --- Mach IPC message header & descriptors ABI --- */
ABI_TYPE(mach_msg_header_t, mach_msg_header_t);
ABI_OFF(mach_msg_header_t, mach_msg_header_t, msgh_bits);
ABI_OFF(mach_msg_header_t, mach_msg_header_t, msgh_size);
ABI_OFF(mach_msg_header_t, mach_msg_header_t, msgh_remote_port);
ABI_OFF(mach_msg_header_t, mach_msg_header_t, msgh_local_port);
ABI_OFF(mach_msg_header_t, mach_msg_header_t, msgh_id);

ABI_TYPE(mach_msg_body_t, mach_msg_body_t);
ABI_TYPE(mach_msg_port_descriptor_t, mach_msg_port_descriptor_t);
ABI_TYPE(mach_msg_ool_descriptor_t, mach_msg_ool_descriptor_t);
ABI_TYPE(mach_msg_trailer_t, mach_msg_trailer_t);

/* --- Mach-O 64-bit header & load commands ABI --- */
ABI_TYPE(mach_header_64, struct mach_header_64);
ABI_OFF(mach_header_64, struct mach_header_64, magic);
ABI_OFF(mach_header_64, struct mach_header_64, cputype);
ABI_OFF(mach_header_64, struct mach_header_64, cpusubtype);
ABI_OFF(mach_header_64, struct mach_header_64, filetype);
ABI_OFF(mach_header_64, struct mach_header_64, ncmds);
ABI_OFF(mach_header_64, struct mach_header_64, sizeofcmds);
ABI_OFF(mach_header_64, struct mach_header_64, flags);
ABI_OFF(mach_header_64, struct mach_header_64, reserved);

ABI_TYPE(segment_command_64, struct segment_command_64);
ABI_OFF(segment_command_64, struct segment_command_64, cmd);
ABI_OFF(segment_command_64, struct segment_command_64, cmdsize);
ABI_OFF(segment_command_64, struct segment_command_64, segname);
ABI_OFF(segment_command_64, struct segment_command_64, vmaddr);
ABI_OFF(segment_command_64, struct segment_command_64, vmsize);
ABI_OFF(segment_command_64, struct segment_command_64, fileoff);
ABI_OFF(segment_command_64, struct segment_command_64, filesize);
ABI_OFF(segment_command_64, struct segment_command_64, maxprot);
ABI_OFF(segment_command_64, struct segment_command_64, initprot);
ABI_OFF(segment_command_64, struct segment_command_64, nsects);
ABI_OFF(segment_command_64, struct segment_command_64, flags);

/* --- Sockets & signals --- */
ABI_TYPE(sockaddr_un, struct sockaddr_un);
ABI_OFF(sockaddr_un, struct sockaddr_un, sun_len);
ABI_OFF(sockaddr_un, struct sockaddr_un, sun_family);
ABI_OFF(sockaddr_un, struct sockaddr_un, sun_path);
ABI_TYPE(sigaction, struct sigaction);

/* --- Core Darwin constants (never invent!) --- */
ABI_VAL(const_KERN_SUCCESS, KERN_SUCCESS);
ABI_VAL(const_KERN_INVALID_ADDRESS, KERN_INVALID_ADDRESS);
ABI_VAL(const_KERN_PROTECTION_FAILURE, KERN_PROTECTION_FAILURE);
ABI_VAL(const_KERN_NO_SPACE, KERN_NO_SPACE);
ABI_VAL(const_KERN_INVALID_ARGUMENT, KERN_INVALID_ARGUMENT);
ABI_VAL(const_VM_PROT_READ, VM_PROT_READ);
ABI_VAL(const_VM_PROT_WRITE, VM_PROT_WRITE);
ABI_VAL(const_VM_PROT_EXECUTE, VM_PROT_EXECUTE);
ABI_VAL(const_MACH_MSG_SUCCESS, MACH_MSG_SUCCESS);
ABI_VAL(const_MACH_SEND_MSG, MACH_SEND_MSG);
ABI_VAL(const_MACH_RCV_MSG, MACH_RCV_MSG);
ABI_VAL(const_MH_MAGIC_64, MH_MAGIC_64);
ABI_VAL(const_LC_SEGMENT_64, LC_SEGMENT_64);
ABI_VAL(const_LC_LOAD_DYLIB, LC_LOAD_DYLIB);
ABI_VAL(const_LC_MAIN, LC_MAIN);
ABI_VAL(const_O_RDONLY, O_RDONLY);
ABI_VAL(const_O_WRONLY, O_WRONLY);
ABI_VAL(const_O_RDWR, O_RDWR);
ABI_VAL(const_O_CREAT, O_CREAT);
ABI_VAL(const_O_NONBLOCK, O_NONBLOCK);
ABI_VAL(const_O_CLOEXEC, O_CLOEXEC);
ABI_VAL(const_MAP_SHARED, MAP_SHARED);
ABI_VAL(const_MAP_PRIVATE, MAP_PRIVATE);
ABI_VAL(const_MAP_ANON, MAP_ANON);
ABI_VAL(const_PROT_READ, PROT_READ);
ABI_VAL(const_PROT_WRITE, PROT_WRITE);
ABI_VAL(const_PROT_EXEC, PROT_EXEC);
ABI_VAL(const_EVFILT_READ, (uint32_t)(int32_t)EVFILT_READ);
ABI_VAL(const_EVFILT_WRITE, (uint32_t)(int32_t)EVFILT_WRITE);
ABI_VAL(const_EVFILT_MACHPORT, (uint32_t)(int32_t)EVFILT_MACHPORT);
ABI_VAL(const_EV_ADD, EV_ADD);
ABI_VAL(const_EV_ENABLE, EV_ENABLE);
ABI_VAL(const_EV_ONESHOT, EV_ONESHOT);
ABI_VAL(const_EAGAIN, EAGAIN);
ABI_VAL(const_ENOENT, ENOENT);
ABI_VAL(const_ENOMEM, ENOMEM);
ABI_VAL(const_EINVAL, EINVAL);
ABI_VAL(const_AF_UNIX, AF_UNIX);
ABI_VAL(const_AF_INET, AF_INET);
ABI_VAL(const_AF_INET6, AF_INET6);
ABI_VAL(const_SOL_SOCKET, SOL_SOCKET);
ABI_VAL(const_SIGSEGV, SIGSEGV);
ABI_VAL(const_SIGABRT, SIGABRT);
ABI_VAL(const_SIGTERM, SIGTERM);
