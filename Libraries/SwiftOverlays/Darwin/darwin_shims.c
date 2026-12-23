// SPDX-License-Identifier: MPL-2.0
// C shims for dual-arch Darwin Swift overlay (arm64 + x86_64).

#include <crt_externs.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/ioctl.h>

char _swift_FORCE_LOAD_$_swiftCompatibility56 = 0;
char _swift_FORCE_LOAD_$_swiftCompatibilityConcurrency = 0;
char _swift_FORCE_LOAD_$_swiftCompatibilityPacks = 0;
char _swift_FORCE_LOAD_$_swiftCoreFoundation = 0;
char _swift_FORCE_LOAD_$_swiftDarwin = 0;
char _swift_FORCE_LOAD_$_swiftDispatch = 0;
char _swift_FORCE_LOAD_$_swiftFoundation = 0;
char _swift_FORCE_LOAD_$_swiftIOKit = 0;
char _swift_FORCE_LOAD_$_swiftObjectiveC = 0;
char _swift_FORCE_LOAD_$_swiftXPC = 0;
char _swift_FORCE_LOAD_$_swift_Builtin_float = 0;
char _swift_FORCE_LOAD_$_swiftos = 0;

unsigned long _eden_darwin_tiocgwinsz(void) {
    return (unsigned long)TIOCGWINSZ;
}

FILE *_eden_darwin_stdin(void) {
    return stdin;
}

FILE *_eden_darwin_stdout(void) {
    return stdout;
}

FILE *_eden_darwin_stderr(void) {
    return stderr;
}

char **_eden_darwin_environ(void) {
    char ***envp = _NSGetEnviron();
    return envp ? *envp : NULL;
}

void (*_eden_darwin_sig_ign(void))(int) {
    return SIG_IGN;
}

void (*_eden_darwin_sig_dfl(void))(int) {
    return SIG_DFL;
}

int _eden_darwin_open2(const char *path, int oflag) {
    return open(path, oflag);
}

int _eden_darwin_open3(const char *path, int oflag, uint16_t mode) {
    return open(path, oflag, (mode_t)mode);
}

int _eden_darwin_openat3(int fd, const char *path, int oflag) {
    return openat(fd, path, oflag);
}

int _eden_darwin_openat4(int fd, const char *path, int oflag, uint16_t mode) {
    return openat(fd, path, oflag, (mode_t)mode);
}

int _eden_darwin_fcntl2(int fd, int cmd) {
    return fcntl(fd, cmd);
}

int _eden_darwin_fcntl3_int(int fd, int cmd, int value) {
    return fcntl(fd, cmd, value);
}

int _eden_darwin_fcntl3_ptr(int fd, int cmd, void *ptr) {
    return fcntl(fd, cmd, ptr);
}

int _eden_darwin_ioctl2(int fd, unsigned long request) {
    return ioctl(fd, request);
}

int _eden_darwin_ioctl3_int(int fd, unsigned long request, int value) {
    return ioctl(fd, request, value);
}

int _eden_darwin_ioctl3_ptr(int fd, unsigned long request, void *ptr) {
    return ioctl(fd, request, ptr);
}
