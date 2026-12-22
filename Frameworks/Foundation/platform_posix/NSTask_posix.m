/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#ifdef PLATFORM_IS_POSIX
#include <Block.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <os/lock.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#import <Foundation/NSRunLoop-InputSource.h>
#import <Foundation/NSPlatform_posix.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/Foundation.h>
#import <Foundation/NSRaiseException.h>

#import "NSTask_posix.h"
#import "NSFileHandle_posix.h"

extern int posix_spawn_file_actions_addchdir_np(
    posix_spawn_file_actions_t *, const char *) __attribute__((weak_import));
extern int posix_spawn_file_actions_addinherit_np(
    posix_spawn_file_actions_t *, int) __attribute__((weak_import));

@interface NSTask (EdenTaskInternal)
- (void (^)(NSTask *))terminationHandler;
- (void)setTerminationReason:(NSTaskTerminationReason)reason;
@end

void waitForTaskChildProcess(void) {
    /* Reaping is now handled per-process via DISPATCH_SOURCE_TYPE_PROC. */
}

static int edenFdForStdioObject(id obj, BOOL forReading, int *otherEndFd) {
    if (otherEndFd != NULL) {
        *otherEndFd = -1;
    }
    if ([obj isKindOfClass:[NSFileHandle class]]) {
        return [(NSFileHandle_posix *)obj fileDescriptor];
    }
    if ([obj isKindOfClass:[NSPipe class]]) {
        NSFileHandle *used = forReading ? [obj fileHandleForReading] : [obj fileHandleForWriting];
        NSFileHandle *unused = forReading ? [obj fileHandleForWriting] : [obj fileHandleForReading];
        if (otherEndFd != NULL && unused != nil) {
            *otherEndFd = [(NSFileHandle_posix *)unused fileDescriptor];
        }
        return used ? [(NSFileHandle_posix *)used fileDescriptor] : -1;
    }
    return -1;
}

@implementation NSTask_posix {
    os_unfair_lock _stateLock;
    BOOL _didLaunch;
    BOOL _isRunning;
    BOOL _didExit;
    BOOL _suspended;
    dispatch_source_t _procSource;
    dispatch_semaphore_t _exitSem;
}

- (id)init {
    self = [super init];
    if (self != nil) {
        _stateLock = OS_UNFAIR_LOCK_INIT;
        _processID = 0;
        _terminationStatus = 0;
        _didLaunch = NO;
        _isRunning = NO;
        _didExit = NO;
        _suspended = NO;
        _procSource = NULL;
        _exitSem = dispatch_semaphore_create(0);
    }
    return self;
}

- (void)dealloc {
    dispatch_source_t src = NULL;
    os_unfair_lock_lock(&_stateLock);
    src = _procSource;
    _procSource = NULL;
    os_unfair_lock_unlock(&_stateLock);
    if (src != NULL) {
        dispatch_source_cancel(src);
        dispatch_release(src);
    }
    if (_exitSem != NULL) {
        dispatch_release(_exitSem);
        _exitSem = NULL;
    }
    [super dealloc];
}

- (int)processIdentifier {
    os_unfair_lock_lock(&_stateLock);
    int pid = _processID;
    os_unfair_lock_unlock(&_stateLock);
    return pid;
}

- (BOOL)_reapChildProcessBlocking:(BOOL)blocking {
    os_unfair_lock_lock(&_stateLock);
    if (!_didLaunch || _didExit) {
        os_unfair_lock_unlock(&_stateLock);
        return YES;
    }
    pid_t pid = _processID;
    os_unfair_lock_unlock(&_stateLock);

    int status = 0;
    pid_t res = 0;
    int opts = blocking ? 0 : WNOHANG;
    do {
        res = waitpid(pid, &status, opts);
    } while (res < 0 && errno == EINTR);

    if (res == 0) {
        return NO;
    }

    BOOL shouldNotify = NO;
    dispatch_source_t srcToCancel = NULL;
    os_unfair_lock_lock(&_stateLock);
    if (!_didExit) {
        if (res == pid) {
            if (WIFEXITED(status)) {
                _terminationStatus = WEXITSTATUS(status);
                [self setTerminationReason:NSTaskTerminationReasonExit];
            } else if (WIFSIGNALED(status)) {
                _terminationStatus = WTERMSIG(status);
                [self setTerminationReason:NSTaskTerminationReasonUncaughtSignal];
            } else {
                _terminationStatus = -1;
                [self setTerminationReason:NSTaskTerminationReasonExit];
            }
        } else {
            /* ECHILD: already reaped elsewhere; mark exited so waiters wake. */
            _terminationStatus = -1;
            [self setTerminationReason:NSTaskTerminationReasonExit];
        }
        _isRunning = NO;
        _didExit = YES;
        shouldNotify = YES;
        srcToCancel = _procSource;
        _procSource = NULL;
    }
    os_unfair_lock_unlock(&_stateLock);

    if (shouldNotify) {
        if (_exitSem != NULL) {
            dispatch_semaphore_signal(_exitSem);
        }
        if (srcToCancel != NULL) {
            dispatch_source_cancel(srcToCancel);
            dispatch_release(srcToCancel);
        }

        [self retain];
        void (^handler)(NSTask *) = [self terminationHandler];
        if (handler != NULL) {
            handler(self);
        }
        [[NSNotificationCenter defaultCenter]
            postNotificationName:NSTaskDidTerminateNotification
                          object:self];
        [self release];
    }
    return YES;
}

- (BOOL)launchAndReturnError:(NSError **)error {
    os_unfair_lock_lock(&_stateLock);
    BOOL alreadyLaunched = _didLaunch;
    os_unfair_lock_unlock(&_stateLock);

    if (alreadyLaunched) {
        [NSException raise:NSInvalidArgumentException
                    format:@"NSTask already launched"];
    }

    NSString *pathObj = [self launchPath];
    if (pathObj == nil || [pathObj length] == 0) {
        if (error != NULL) {
            *error = [NSError errorWithDomain:NSCocoaErrorDomain
                                         code:NSFileNoSuchFileError
                                     userInfo:nil];
        }
        return NO;
    }

    const char *path = [pathObj fileSystemRepresentation];
    if (access(path, X_OK) != 0) {
        int err = errno;
        if (error != NULL) {
            NSInteger code = (err == ENOENT) ? NSFileNoSuchFileError : NSFileReadNoPermissionError;
            *error = [NSError errorWithDomain:NSCocoaErrorDomain
                                         code:code
                                     userInfo:[NSDictionary dictionaryWithObject:pathObj
                                                                          forKey:NSFilePathErrorKey]];
        }
        return NO;
    }

    NSArray *argsObj = [self arguments];
    if (argsObj == nil) {
        argsObj = [NSArray array];
    }
    NSUInteger argc = [argsObj count];
    char **argv = (char **)calloc(argc + 2, sizeof(char *));
    if (argv == NULL) {
        if (error != NULL) {
            *error = [NSError errorWithDomain:NSPOSIXErrorDomain code:ENOMEM userInfo:nil];
        }
        return NO;
    }
    argv[0] = (char *)path;
    for (NSUInteger i = 0; i < argc; i++) {
        argv[i + 1] = (char *)[[[argsObj objectAtIndex:i] description] UTF8String];
    }
    argv[argc + 1] = NULL;

    NSDictionary *envObj = [self environment];
    if (envObj == nil) {
        envObj = [[NSProcessInfo processInfo] environment];
    }
    NSUInteger envCount = [envObj count];
    NSMutableArray *envStrings = [NSMutableArray arrayWithCapacity:envCount];
    char **envp = (char **)calloc(envCount + 1, sizeof(char *));
    if (envp == NULL) {
        free(argv);
        if (error != NULL) {
            *error = [NSError errorWithDomain:NSPOSIXErrorDomain code:ENOMEM userInfo:nil];
        }
        return NO;
    }
    NSUInteger envIdx = 0;
    for (NSString *key in envObj) {
        id val = [envObj objectForKey:key];
        NSString *entry = val ? [NSString stringWithFormat:@"%@=%@", key, val]
                              : [NSString stringWithFormat:@"%@=", key];
        [envStrings addObject:entry];
        envp[envIdx++] = (char *)[entry UTF8String];
    }
    envp[envIdx] = NULL;

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);

    posix_spawnattr_t attr;
    posix_spawnattr_init(&attr);

    sigset_t sigdef;
    sigfillset(&sigdef);
    posix_spawnattr_setsigdefault(&attr, &sigdef);

    sigset_t sigmask;
    sigemptyset(&sigmask);
    posix_spawnattr_setsigmask(&attr, &sigmask);

    short flags = POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK;
    BOOL useCloexecDefault = NO;
#ifdef POSIX_SPAWN_CLOEXEC_DEFAULT
    if (posix_spawn_file_actions_addinherit_np != NULL) {
        flags |= POSIX_SPAWN_CLOEXEC_DEFAULT;
        useCloexecDefault = YES;
    }
#endif
    posix_spawnattr_setflags(&attr, flags);

    id stdIn = [self standardInput];
    id stdOut = [self standardOutput];
    id stdErr = [self standardError];

    int otherIn = -1, otherOut = -1, otherErr = -1;
    int inFd = edenFdForStdioObject(stdIn, YES, &otherIn);
    int outFd = edenFdForStdioObject(stdOut, NO, &otherOut);
    int errFd = edenFdForStdioObject(stdErr, NO, &otherErr);

    if (inFd >= 0) {
        posix_spawn_file_actions_adddup2(&actions, inFd, STDIN_FILENO);
        if (otherIn >= 0 && otherIn != STDIN_FILENO) {
            posix_spawn_file_actions_addclose(&actions, otherIn);
        }
    } else if (useCloexecDefault) {
        posix_spawn_file_actions_addinherit_np(&actions, STDIN_FILENO);
    }

    if (outFd >= 0) {
        posix_spawn_file_actions_adddup2(&actions, outFd, STDOUT_FILENO);
        if (otherOut >= 0 && otherOut != STDOUT_FILENO) {
            posix_spawn_file_actions_addclose(&actions, otherOut);
        }
    } else if (useCloexecDefault) {
        posix_spawn_file_actions_addinherit_np(&actions, STDOUT_FILENO);
    }

    if (errFd >= 0) {
        posix_spawn_file_actions_adddup2(&actions, errFd, STDERR_FILENO);
        if (otherErr >= 0 && otherErr != STDERR_FILENO) {
            posix_spawn_file_actions_addclose(&actions, otherErr);
        }
    } else if (useCloexecDefault) {
        posix_spawn_file_actions_addinherit_np(&actions, STDERR_FILENO);
    }

    NSString *cwdObj = [self currentDirectoryPath];
    if ([cwdObj length] > 0 && posix_spawn_file_actions_addchdir_np != NULL) {
        posix_spawn_file_actions_addchdir_np(&actions, [cwdObj fileSystemRepresentation]);
    }

    pid_t pid = 0;
    int rc = posix_spawn(&pid, path, &actions, &attr, argv, envp);

    posix_spawn_file_actions_destroy(&actions);
    posix_spawnattr_destroy(&attr);
    free(argv);
    free(envp);

    if (rc != 0) {
        if (error != NULL) {
            *error = [NSError errorWithDomain:NSPOSIXErrorDomain code:rc userInfo:nil];
        }
        return NO;
    }

    /* Close child-side ends of any NSPipes in the parent so readers observe EOF. */
    if ([stdIn isKindOfClass:[NSPipe class]]) {
        [[stdIn fileHandleForReading] closeFile];
    }
    if ([stdOut isKindOfClass:[NSPipe class]]) {
        [[stdOut fileHandleForWriting] closeFile];
    }
    if ([stdErr isKindOfClass:[NSPipe class]]) {
        [[stdErr fileHandleForWriting] closeFile];
    }

    dispatch_queue_t q = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
    dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_PROC,
                                                   (uintptr_t)pid,
                                                   DISPATCH_PROC_EXIT,
                                                   q);

    os_unfair_lock_lock(&_stateLock);
    _processID = pid;
    _didLaunch = YES;
    _isRunning = YES;
    _didExit = NO;
    _procSource = src;
    os_unfair_lock_unlock(&_stateLock);

    if (src != NULL) {
        [self retain];
        dispatch_source_set_event_handler(src, ^{
            [self _reapChildProcessBlocking:YES];
        });
        dispatch_source_set_cancel_handler(src, ^{
            [self release];
        });
        dispatch_resume(src);
    } else {
        /* Fallback if dispatch_source_create fails: reap on background queue. */
        [self retain];
        dispatch_async(q, ^{
            [self _reapChildProcessBlocking:YES];
            [self release];
        });
    }

    return YES;
}

- (void)launch {
    NSError *err = nil;
    if (![self launchAndReturnError:&err]) {
        [NSException raise:NSInvalidArgumentException
                    format:@"NSTask launch failed for %@: %@", [self launchPath], err];
    }
}

- (BOOL)isRunning {
    os_unfair_lock_lock(&_stateLock);
    BOOL running = _isRunning;
    os_unfair_lock_unlock(&_stateLock);
    return running;
}

- (void)interrupt {
    os_unfair_lock_lock(&_stateLock);
    pid_t pid = _isRunning ? _processID : 0;
    os_unfair_lock_unlock(&_stateLock);
    if (pid > 0) {
        kill(pid, SIGINT);
    }
}

- (void)terminate {
    os_unfair_lock_lock(&_stateLock);
    pid_t pid = _isRunning ? _processID : 0;
    os_unfair_lock_unlock(&_stateLock);
    if (pid > 0) {
        kill(pid, SIGTERM);
    }
}

- (BOOL)suspend {
    os_unfair_lock_lock(&_stateLock);
    pid_t pid = _isRunning ? _processID : 0;
    os_unfair_lock_unlock(&_stateLock);
    if (pid <= 0) {
        return NO;
    }
    if (kill(pid, SIGSTOP) == 0) {
        os_unfair_lock_lock(&_stateLock);
        _suspended = YES;
        os_unfair_lock_unlock(&_stateLock);
        return YES;
    }
    return NO;
}

- (BOOL)resume {
    os_unfair_lock_lock(&_stateLock);
    pid_t pid = _isRunning ? _processID : 0;
    os_unfair_lock_unlock(&_stateLock);
    if (pid <= 0) {
        return NO;
    }
    if (kill(pid, SIGCONT) == 0) {
        os_unfair_lock_lock(&_stateLock);
        _suspended = NO;
        os_unfair_lock_unlock(&_stateLock);
        return YES;
    }
    return NO;
}

- (int)terminationStatus {
    os_unfair_lock_lock(&_stateLock);
    int st = _terminationStatus;
    os_unfair_lock_unlock(&_stateLock);
    return st;
}

- (void)setTerminationStatus:(int)terminationStatus {
    os_unfair_lock_lock(&_stateLock);
    _terminationStatus = terminationStatus;
    os_unfair_lock_unlock(&_stateLock);
}

- (void)taskFinished {
    /* Handled by _reapChildProcessBlocking:. */
}

- (void)waitUntilExit {
    os_unfair_lock_lock(&_stateLock);
    BOOL launched = _didLaunch;
    BOOL exited = _didExit;
    os_unfair_lock_unlock(&_stateLock);

    if (!launched || exited) {
        return;
    }

    if (_exitSem != NULL) {
        dispatch_semaphore_wait(_exitSem, DISPATCH_TIME_FOREVER);
        /* Re-signal so any subsequent or concurrent waitUntilExit calls also wake. */
        dispatch_semaphore_signal(_exitSem);
    } else {
        [self _reapChildProcessBlocking:YES];
    }
}

- (void)blockAndWaitUntilExit {
    [self waitUntilExit];
}

@end
#endif
