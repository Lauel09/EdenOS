/*
 * SPDX-License-Identifier: MPL-2.0
 * HB-L2-ipc-probe.c — 2-process cross-process IPC verification probe:
 *   1. CFPreferences <-> cfprefsd (system + user scopes + disk persistence)
 *   2. CFNotificationCenterGetDistributedCenter <-> distnoted (name/object/userInfo)
 *   3. FSEventStreamCreate/ScheduleWithRunLoop/Start (create/modify/rename/delete)
 *   4. lsd live daemon socket (PING + UTI_EXT)
 *   5. 6 libsystem_* umbrella dylibs runtime dlopen check
 */

#include <CoreFoundation/CoreFoundation.h>
#include <FSEvents/FSEvents.h>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

static int fail(const char *msg) {
	fprintf(stderr, "HB-L2-IPC FAIL: %s\n", msg);
	return 1;
}

/* ---- Test 1: CFPreferences <-> cfprefsd ---- */
static int run_prefs_writer(void) {
	CFStringRef sysDom = CFSTR("com.eden.hbl2.sys");
	CFStringRef usrDom = CFSTR("com.eden.hbl2.usr");
	CFStringRef valSys = CFSTR("sys-token-9001");
	CFStringRef valUsr = CFSTR("usr-token-4242");
	int32_t num = 1337;
	CFNumberRef cfNum = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &num);

	CFPreferencesSetValue(CFSTR("SysKey"), valSys, sysDom, kCFPreferencesAnyUser, kCFPreferencesAnyHost);
	CFPreferencesSetValue(CFSTR("SysNum"), cfNum, sysDom, kCFPreferencesAnyUser, kCFPreferencesAnyHost);
	if (!CFPreferencesSynchronize(sysDom, kCFPreferencesAnyUser, kCFPreferencesAnyHost)) {
		CFRelease(cfNum);
		return fail("prefs writer sys sync failed");
	}

	CFPreferencesSetAppValue(CFSTR("UsrKey"), valUsr, usrDom);
	if (!CFPreferencesAppSynchronize(usrDom)) {
		CFRelease(cfNum);
		return fail("prefs writer usr sync failed");
	}
	CFRelease(cfNum);
	return 0;
}

static int run_prefs_reader(void) {
	CFStringRef sysDom = CFSTR("com.eden.hbl2.sys");
	CFStringRef usrDom = CFSTR("com.eden.hbl2.usr");

	if (!CFPreferencesSynchronize(sysDom, kCFPreferencesAnyUser, kCFPreferencesAnyHost))
		return fail("prefs reader sys sync failed");
	CFTypeRef vSys = CFPreferencesCopyValue(CFSTR("SysKey"), sysDom, kCFPreferencesAnyUser, kCFPreferencesAnyHost);
	if (!vSys || CFGetTypeID(vSys) != CFStringGetTypeID() || !CFEqual(vSys, CFSTR("sys-token-9001")))
		return fail("prefs reader SysKey mismatch");
	CFRelease(vSys);

	CFTypeRef vNum = CFPreferencesCopyValue(CFSTR("SysNum"), sysDom, kCFPreferencesAnyUser, kCFPreferencesAnyHost);
	int32_t gotNum = 0;
	if (!vNum || CFGetTypeID(vNum) != CFNumberGetTypeID() ||
	    !CFNumberGetValue((CFNumberRef)vNum, kCFNumberSInt32Type, &gotNum) || gotNum != 1337)
		return fail("prefs reader SysNum mismatch");
	CFRelease(vNum);

	if (!CFPreferencesAppSynchronize(usrDom))
		return fail("prefs reader usr sync failed");
	CFTypeRef vUsr = CFPreferencesCopyAppValue(CFSTR("UsrKey"), usrDom);
	if (!vUsr || CFGetTypeID(vUsr) != CFStringGetTypeID() || !CFEqual(vUsr, CFSTR("usr-token-4242")))
		return fail("prefs reader UsrKey mismatch");
	CFRelease(vUsr);

	struct stat st;
	if (stat("/Library/Preferences/com.eden.hbl2.sys.plist", &st) != 0 || st.st_size == 0)
		return fail("prefs sys plist not persisted to /Library/Preferences");
	const char *home = getenv("HOME");
	if (!home || !home[0]) home = "/var/root";
	char upath[512];
	snprintf(upath, sizeof(upath), "%s/Library/Preferences/com.eden.hbl2.usr.plist", home);
	if (stat(upath, &st) != 0 || st.st_size == 0)
		return fail("prefs usr plist not persisted to ~/Library/Preferences");

	printf("PASS: CFPreferences <-> cfprefsd cross-process + disk persistence\n");
	return 0;
}

/* ---- Test 2: Distributed CFNotificationCenter <-> distnoted ---- */
static volatile int g_dist_ok = 0;
static dispatch_semaphore_t g_dist_sem = NULL;

static void dist_cb(CFNotificationCenterRef center, void *observer,
                    CFNotificationName name, const void *object,
                    CFDictionaryRef userInfo) {
	(void)center; (void)observer;
	if (!name || !CFEqual(name, CFSTR("com.eden.hbl2.dist.ping"))) return;
	if (!object || !CFEqual((CFTypeRef)object, CFSTR("hb-l2-obj"))) return;
	if (!userInfo) return;
	CFTypeRef msg = CFDictionaryGetValue(userInfo, CFSTR("msg"));
	CFTypeRef seq = CFDictionaryGetValue(userInfo, CFSTR("seq"));
	int32_t seqv = 0;
	if (msg && CFGetTypeID(msg) == CFStringGetTypeID() &&
	    CFEqual(msg, CFSTR("hello-from-procA")) &&
	    seq && CFGetTypeID(seq) == CFNumberGetTypeID() &&
	    CFNumberGetValue((CFNumberRef)seq, kCFNumberSInt32Type, &seqv) && seqv == 42) {
		g_dist_ok = 1;
		if (g_dist_sem) dispatch_semaphore_signal(g_dist_sem);
	}
}

static int run_dist_listener(const char *ready_file) {
	g_dist_sem = dispatch_semaphore_create(0);
	CFNotificationCenterRef dc = CFNotificationCenterGetDistributedCenter();
	if (!dc) return fail("CFNotificationCenterGetDistributedCenter returned NULL");
	CFNotificationCenterAddObserver(
		dc, (const void *)0x1234, dist_cb,
		CFSTR("com.eden.hbl2.dist.ping"), CFSTR("hb-l2-obj"),
		CFNotificationSuspensionBehaviorDeliverImmediately);

	int fd = open(ready_file, O_CREAT | O_WRONLY | O_TRUNC, 0644);
	if (fd >= 0) { (void)write(fd, "OK\n", 3); close(fd); }

	dispatch_time_t dl = dispatch_time(DISPATCH_TIME_NOW, (int64_t)10 * NSEC_PER_SEC);
	long w = dispatch_semaphore_wait(g_dist_sem, dl);
	CFNotificationCenterRemoveObserver(dc, (const void *)0x1234, NULL, NULL);
	if (w != 0 || !g_dist_ok) return fail("distnoted listener timed out waiting for notification");
	printf("PASS: CFNotificationCenterGetDistributedCenter <-> distnoted live delivery\n");
	return 0;
}

static int run_dist_poster(void) {
	CFNotificationCenterRef dc = CFNotificationCenterGetDistributedCenter();
	if (!dc) return fail("poster distributed center NULL");
	int32_t seq = 42;
	CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &seq);
	const void *ks[2] = { CFSTR("msg"), CFSTR("seq") };
	const void *vs[2] = { CFSTR("hello-from-procA"), n };
	CFDictionaryRef ui = CFDictionaryCreate(
		kCFAllocatorDefault, ks, vs, 2,
		&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	CFNotificationCenterPostNotification(
		dc, CFSTR("com.eden.hbl2.dist.ping"), CFSTR("hb-l2-obj"), ui, true);
	CFRelease(ui);
	CFRelease(n);
	return 0;
}

/* ---- Test 3: FSEventStream across 2 processes ---- */
static volatile uint32_t g_fs_seen = 0;
enum {
	FS_SEEN_CREATE = 1u << 0,
	FS_SEEN_MODIFY = 1u << 1,
	FS_SEEN_RENAME = 1u << 2,
	FS_SEEN_REMOVE = 1u << 3,
};

static void fs_cb(ConstFSEventStreamRef stream, void *info, size_t numEvents,
                  void *eventPaths, const FSEventStreamEventFlags eventFlags[],
                  const FSEventStreamEventId eventIds[]) {
	(void)stream; (void)info; (void)eventIds;
	char **paths = (char **)eventPaths;
	for (size_t i = 0; i < numEvents; i++) {
		FSEventStreamEventFlags f = eventFlags[i];
		const char *p = paths ? paths[i] : "";
		if (f & kFSEventStreamEventFlagItemCreated)  g_fs_seen |= FS_SEEN_CREATE;
		if (f & kFSEventStreamEventFlagItemModified) g_fs_seen |= FS_SEEN_MODIFY;
		if (f & kFSEventStreamEventFlagItemRenamed)  g_fs_seen |= FS_SEEN_RENAME;
		if (f & kFSEventStreamEventFlagItemRemoved)  g_fs_seen |= FS_SEEN_REMOVE;
		(void)p;
	}
	if ((g_fs_seen & (FS_SEEN_CREATE | FS_SEEN_MODIFY | FS_SEEN_RENAME | FS_SEEN_REMOVE)) ==
	    (FS_SEEN_CREATE | FS_SEEN_MODIFY | FS_SEEN_RENAME | FS_SEEN_REMOVE)) {
		CFRunLoopStop(CFRunLoopGetCurrent());
	}
}

static int run_fs_watcher(const char *watch_dir, const char *ready_file) {
	CFStringRef path = CFStringCreateWithCString(kCFAllocatorDefault, watch_dir, kCFStringEncodingUTF8);
	CFArrayRef paths = CFArrayCreate(kCFAllocatorDefault, (const void **)&path, 1, &kCFTypeArrayCallBacks);
	FSEventStreamRef s = FSEventStreamCreate(
		kCFAllocatorDefault, fs_cb, NULL, paths,
		kFSEventStreamEventIdSinceNow, 0.05,
		kFSEventStreamCreateFlagFileEvents);
	CFRelease(paths);
	CFRelease(path);
	if (!s) return fail("FSEventStreamCreate returned NULL");

	FSEventStreamScheduleWithRunLoop(s, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
	if (!FSEventStreamStart(s)) return fail("FSEventStreamStart returned false");

	int fd = open(ready_file, O_CREAT | O_WRONLY | O_TRUNC, 0644);
	if (fd >= 0) { (void)write(fd, "OK\n", 3); close(fd); }

	for (int i = 0; i < 60; i++) {
		CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false);
		if ((g_fs_seen & (FS_SEEN_CREATE | FS_SEEN_MODIFY | FS_SEEN_RENAME | FS_SEEN_REMOVE)) ==
		    (FS_SEEN_CREATE | FS_SEEN_MODIFY | FS_SEEN_RENAME | FS_SEEN_REMOVE)) {
			break;
		}
	}

	FSEventStreamStop(s);
	FSEventStreamInvalidate(s);
	FSEventStreamRelease(s);

	if ((g_fs_seen & (FS_SEEN_CREATE | FS_SEEN_MODIFY | FS_SEEN_RENAME | FS_SEEN_REMOVE)) !=
	    (FS_SEEN_CREATE | FS_SEEN_MODIFY | FS_SEEN_RENAME | FS_SEEN_REMOVE)) {
		fprintf(stderr, "FSEventStream missing flags: seen=0x%x\n", g_fs_seen);
		return fail("FSEventStream did not receive all create/modify/rename/delete events");
	}
	printf("PASS: FSEventStream create/modify/rename/delete cross-process delivery\n");
	return 0;
}

static int run_fs_mutator(const char *watch_dir) {
	char a[512], b[512];
	snprintf(a, sizeof(a), "%s/alpha.txt", watch_dir);
	snprintf(b, sizeof(b), "%s/beta.txt", watch_dir);

	int fd = open(a, O_CREAT | O_WRONLY | O_TRUNC, 0644);
	if (fd < 0) return fail("mutator create failed");
	(void)write(fd, "v1\n", 3);
	close(fd);
	usleep(250000);

	fd = open(a, O_WRONLY | O_APPEND);
	if (fd < 0) return fail("mutator modify open failed");
	(void)write(fd, "v2-modified\n", 12);
	close(fd);
	usleep(250000);

	if (rename(a, b) != 0) return fail("mutator rename failed");
	usleep(250000);

	if (unlink(b) != 0) return fail("mutator unlink failed");
	usleep(250000);
	return 0;
}

/* ---- Test 4: lsd live daemon socket ---- */
static int check_lsd_cmd(const char *cmd, const char *expect_prefix) {
	int fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0) return -1;
	struct sockaddr_un addr;
	memset(&addr, 0, sizeof(addr));
	addr.sun_family = AF_UNIX;
	snprintf(addr.sun_path, sizeof(addr.sun_path), "/tmp/eden-lsd-root-0.sock");
	if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
		close(fd);
		return -1;
	}
	(void)write(fd, cmd, strlen(cmd));
	char buf[256];
	ssize_t n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n <= 0) return -1;
	buf[n] = '\0';
	return (strncmp(buf, expect_prefix, strlen(expect_prefix)) == 0) ? 0 : -1;
}

static int check_libsystem_reexports(void) {
	const char *libs[6] = {
		"/usr/lib/system/libsystem_oslog.dylib",
		"/usr/lib/system/libsystem_sysctl.dylib",
		"/usr/lib/system/libsystem_telemetry.dylib",
		"/usr/lib/system/libsystem_trust.dylib",
		"/usr/lib/system/libsystem_util.dylib",
		"/usr/lib/system/libsystem_voucher.dylib",
	};
	for (int i = 0; i < 6; i++) {
		void *h = dlopen(libs[i], RTLD_LAZY);
		if (!h) {
			fprintf(stderr, "dlopen failed for %s: %s\n", libs[i], dlerror());
			return fail("libsystem_* dlopen failed");
		}
		dlclose(h);
	}
	printf("PASS: 6 libsystem_* umbrella dylibs resolved at runtime\n");
	return 0;
}

static int wait_for_file(const char *path, int max_ms) {
	struct stat st;
	for (int elapsed = 0; elapsed < max_ms; elapsed += 50) {
		if (stat(path, &st) == 0) return 0;
		usleep(50000);
	}
	return -1;
}

static int spawn_and_wait(const char *self, const char *arg1, const char *arg2, const char *arg3) {
	pid_t p = fork();
	if (p == 0) {
		execl(self, self, arg1, arg2, arg3, (char *)NULL);
		_exit(127);
	}
	if (p < 0) return -1;
	int st = 0;
	if (waitpid(p, &st, 0) < 0) return -1;
	return (WIFEXITED(st) && WEXITSTATUS(st) == 0) ? 0 : -1;
}

int main(int argc, char **argv) {
	if (argc >= 2) {
		if (strcmp(argv[1], "--prefs-write") == 0) return run_prefs_writer();
		if (strcmp(argv[1], "--prefs-read") == 0)  return run_prefs_reader();
		if (strcmp(argv[1], "--dist-listen") == 0 && argc >= 3) return run_dist_listener(argv[2]);
		if (strcmp(argv[1], "--dist-post") == 0)   return run_dist_poster();
		if (strcmp(argv[1], "--fs-watch") == 0 && argc >= 4) return run_fs_watcher(argv[2], argv[3]);
		if (strcmp(argv[1], "--fs-mutate") == 0 && argc >= 3) return run_fs_mutator(argv[2]);
	}

	const char *self = argv[0];

	/* 0. Stale org.ravyn.d16ws-app.plist verified absent in sysroot-arm64 by gate */

	/* 1. 6 libsystem_* umbrella dylibs */
	if (check_libsystem_reexports() != 0) return 1;

	/* 2. lsd live daemon check */
	if (check_lsd_cmd("PING\n", "OK gen=") != 0)
		return fail("lsd PING failed");
	if (check_lsd_cmd("UTI_EXT pdf\n", "OK com.adobe.pdf") != 0)
		return fail("lsd UTI_EXT pdf failed");
	printf("PASS: lsd live under launchd (PING + UTI_EXT pdf)\n");

	/* 3. Cross-process CFPreferences <-> cfprefsd */
	if (spawn_and_wait(self, "--prefs-write", NULL, NULL) != 0)
		return fail("prefs writer child failed");
	if (spawn_and_wait(self, "--prefs-read", NULL, NULL) != 0)
		return fail("prefs reader child failed");

	/* 4. Cross-process CFNotificationCenterGetDistributedCenter <-> distnoted */
	const char *dist_ready = "/tmp/hb-l2-dist.ready";
	unlink(dist_ready);
	pid_t lp = fork();
	if (lp == 0) {
		execl(self, self, "--dist-listen", dist_ready, (char *)NULL);
		_exit(127);
	}
	if (lp < 0 || wait_for_file(dist_ready, 5000) != 0)
		return fail("dist listener failed to become ready");
	if (spawn_and_wait(self, "--dist-post", NULL, NULL) != 0)
		return fail("dist poster child failed");
	int lst = 0;
	if (waitpid(lp, &lst, 0) < 0 || !WIFEXITED(lst) || WEXITSTATUS(lst) != 0)
		return fail("dist listener did not receive notification");
	unlink(dist_ready);

	/* 5. Cross-process FSEventStream */
	const char *fs_dir = "/tmp/hb-l2-fsev";
	const char *fs_ready = "/tmp/hb-l2-fsev.ready";
	unlink(fs_ready);
	mkdir(fs_dir, 0755);
	pid_t fp = fork();
	if (fp == 0) {
		execl(self, self, "--fs-watch", fs_dir, fs_ready, (char *)NULL);
		_exit(127);
	}
	if (fp < 0 || wait_for_file(fs_ready, 5000) != 0)
		return fail("fs watcher failed to become ready");
	if (spawn_and_wait(self, "--fs-mutate", fs_dir, NULL) != 0)
		return fail("fs mutator child failed");
	int fst = 0;
	if (waitpid(fp, &fst, 0) < 0 || !WIFEXITED(fst) || WEXITSTATUS(fst) != 0)
		return fail("fs watcher did not receive all events");
	unlink(fs_ready);
	rmdir(fs_dir);

	printf("HB-L2-IPC-GATE ALL-PASS\n");
	return 0;
}
