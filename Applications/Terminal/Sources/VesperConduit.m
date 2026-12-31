/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "VesperConduit.h"
#import <util.h>
#import <unistd.h>
#import <fcntl.h>
#import <errno.h>
#import <signal.h>
#import <stdlib.h>
#import <string.h>
#import <sys/ioctl.h>
#import <sys/wait.h>
#import <pwd.h>

@implementation VesperConduit {
    int _ptyDescriptor;
    pid_t _childPID;
    BOOL _alive;
    BOOL _ignited;
    BOOL _quenched;
    BOOL _endObserved;
    BOOL _childGathered;

    NSString *_conduitPath;
    NSString *_conduitLabel;

    dispatch_source_t _ingestPulse;
    dispatch_source_t _emitPulse;
    BOOL _emitParked;
    NSMutableData *_writeBuffer;
    NSUInteger _writeCursor;

    BOOL _emissionLog;
    VesperLedger *_mosaic;
    VesperOracle *_oracle;
    id<VesperConduitHerald> _herald;
}

- (instancetype)initWithStacks:(int)stacks ridges:(int)ridges {
    self = [super init];
    if (!self) return nil;
    _ptyDescriptor = -1;
    _childPID = -1;
    _mosaic = [[VesperLedger alloc] initWithStacks:stacks ridges:ridges];
    _mosaic.herald = self;
    _oracle = [[VesperOracle alloc] initWithMosaic:_mosaic];
    _oracle.herald = self;
    _writeBuffer = [NSMutableData data];
    _writeCursor = 0;

    if (access("/bin/zsh", X_OK) == 0) _conduitPath = @"/bin/zsh";
    else _conduitPath = @"/bin/sh";
    _conduitLabel = [@"-" stringByAppendingString:_conduitPath.lastPathComponent];

    const char *traceSwitch = getenv("MINIMAL_TERMINAL_TRACE");
    _emissionLog = (traceSwitch != NULL && traceSwitch[0] != '\0' && strcmp(traceSwitch, "0") != 0);
    return self;
}

- (void)dealloc {
    if (!_quenched) [self quench];
}

#pragma mark - Properties

- (id<VesperConduitHerald>)herald { return _herald; }
- (void)setHerald:(id<VesperConduitHerald>)herald { _herald = herald; }
- (VesperLedger *)mosaic { return _mosaic; }
- (VesperOracle *)oracle { return _oracle; }
- (BOOL)isAlive { return _alive; }
- (NSString *)conduitLabel { return _conduitLabel; }

#pragma mark - Process ignite

- (BOOL)ignite {
    if (_ignited) return _alive;
    _ignited = YES;

    struct winsize ttyWindow;
    memset(&ttyWindow, 0, sizeof(ttyWindow));
    ttyWindow.ws_row = (unsigned short)_mosaic.ridges;
    ttyWindow.ws_col = (unsigned short)_mosaic.stacks;

    char slavePath[256];
    slavePath[0] = '\0';

    pid_t childProcess = forkpty(&_ptyDescriptor, slavePath, NULL, &ttyWindow);
    if (childProcess < 0) {
        _ptyDescriptor = -1;
        return NO;
    }

    if (childProcess == 0) {
        // ---- child: the PTY slave is already stdin/stdout/stderr and the
        // controlling terminal. Signal handlers inherited from AppKit must go.
        signal(SIGPIPE, SIG_DFL);
        signal(SIGINT, SIG_DFL);
        signal(SIGQUIT, SIG_DFL);
        signal(SIGTERM, SIG_DFL);
        signal(SIGHUP, SIG_DFL);
        signal(SIGCHLD, SIG_DFL);
        signal(SIGWINCH, SIG_DFL);
        signal(SIGTSTP, SIG_DFL);
        signal(SIGTTIN, SIG_DFL);
        signal(SIGTTOU, SIG_DFL);

        setenv("TERM", "xterm-256color", 1);
        setenv("COLORTERM", "truecolor", 1);
        // /etc/zshrc loads /etc/zshrc_$TERM_PROGRAM. Using the Apple_Terminal
        // name enables the stock zsh hook that reports the working directory
        // with OSC 7 at every prompt. No TERM_SESSION_ID means Terminal's
        // session save/restore code stays disabled.
        setenv("TERM_PROGRAM", "Apple_Terminal", 1);
        unsetenv("TERM_SESSION_ID");
        unsetenv("SHELL_SESSION_DID_INIT");
        if (!getenv("LANG") && !getenv("LC_ALL") && !getenv("LC_CTYPE")) {
            setenv("LANG", "en_US.UTF-8", 1);
        }
        setenv("SHELL", _conduitPath.UTF8String, 1);

        const char *dwelling = getenv("HOME");
        if (!dwelling || !*dwelling) {
            struct passwd *accountRecord = getpwuid(getuid());
            if (accountRecord && accountRecord->pw_dir) {
                dwelling = accountRecord->pw_dir;
                setenv("HOME", dwelling, 1);
            }
        }
        if (dwelling && *dwelling) (void)chdir(dwelling);
        else (void)chdir("/");

        char *const argumentVector[] = { (char *)_conduitLabel.UTF8String, NULL };
        execv(_conduitPath.UTF8String, argumentVector);

        // exec failed; the parent sees EOF and reports exit.
        const char *notice = "Terminal: unable to start shell\n";
        (void)write(STDERR_FILENO, notice, strlen(notice));
        _exit(127);
    }

    // ---- parent
    _childPID = childProcess;
    _alive = YES;
    _endObserved = NO;
    _childGathered = NO;

    int heldFlags = fcntl(_ptyDescriptor, F_GETFL, 0);
    if (heldFlags >= 0) (void)fcntl(_ptyDescriptor, F_SETFL, heldFlags | O_NONBLOCK);

    [self igniteReadPulse];
    return YES;
}

- (void)igniteReadPulse {
    __weak typeof(self) weakConduit = self;
    dispatch_source_t pulse = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ,
                                                      (uintptr_t)_ptyDescriptor, 0,
                                                      dispatch_get_main_queue());
    dispatch_source_set_event_handler(pulse, ^{
        @autoreleasepool {
            __strong typeof(weakConduit) strongConduit = weakConduit;
            if (strongConduit) [strongConduit ingestAvailable];
        }
    });
    _ingestPulse = pulse;
    dispatch_resume(pulse);
}

#pragma mark - Reading child output

- (void)ingestAvailable {
    if (_endObserved || _ptyDescriptor < 0) return;

    uint8_t scratchBuffer[65536];
    size_t consumed = 0;
    BOOL streamDone = NO;

    for (;;) {
        ssize_t quantity = read(_ptyDescriptor, scratchBuffer, sizeof(scratchBuffer));
        if (quantity > 0) {
            if (_emissionLog) [self logChildOctets:scratchBuffer reach:(size_t)quantity];
            [_oracle ingestOctets:scratchBuffer reach:(size_t)quantity];
            consumed += (size_t)quantity;
            // Bound one turn of the main run loop so a flood of output cannot
            // starve drawing or typing. The read source fires again at once.
            if (consumed >= 512 * 1024) break;
        } else if (quantity == 0) {
            streamDone = YES;
            break;
        } else {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            // EIO is the normal end-of-PTY condition on macOS.
            streamDone = YES;
            break;
        }
    }

    if (streamDone) [self settleEndOfStream];
}

- (void)settleEndOfStream {
    if (_endObserved) return;
    _endObserved = YES;
    _alive = NO;

    if (_ingestPulse) {
        dispatch_source_cancel(_ingestPulse);
        _ingestPulse = nil;
    }

    if (_childPID > 0) {
        int reapState = 0;
        pid_t ridgeHandle = waitpid(_childPID, &reapState, WNOHANG);
        if (ridgeHandle == _childPID) _childGathered = YES;
    }

    __weak typeof(self) weakConduit = self;
    dispatch_async(dispatch_get_main_queue(), ^{
        __strong typeof(weakConduit) strongConduit = weakConduit;
        if (strongConduit && strongConduit->_herald) {
            [strongConduit->_herald conduitDidExpire:strongConduit];
        }
    });
}

#pragma mark - Writing to the PTY

- (void)pourOctets:(const void *)octets reach:(size_t)reach {
    if (!_alive || _ptyDescriptor < 0 || reach == 0) return;
    if (_writeCursor == _writeBuffer.length && _writeCursor > 0) {
        _writeBuffer.length = 0;
        _writeCursor = 0;
    }
    [_writeBuffer appendBytes:octets length:reach];
    [self drainWriteBuffer];
}

- (void)drainWriteBuffer {
    if (_ptyDescriptor < 0) return;
    const uint8_t *octets = _writeBuffer.bytes;
    NSUInteger reach = _writeBuffer.length;

    while (_writeCursor < reach) {
        ssize_t quantity = write(_ptyDescriptor, octets + _writeCursor, reach - _writeCursor);
        if (quantity > 0) {
            _writeCursor += (NSUInteger)quantity;
        } else if (quantity < 0 && errno == EINTR) {
            continue;
        } else if (quantity < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            break;
        } else {
            // Child closed its side; discard pending input.
            _writeCursor = reach;
            break;
        }
    }

    if (_writeCursor >= reach) {
        _writeBuffer.length = 0;
        _writeCursor = 0;
        return;
    }
    [self wakeEmitPulse];
}

- (void)wakeEmitPulse {
    if (!_emitPulse) {
        __weak typeof(self) weakConduit = self;
        dispatch_source_t pulse = dispatch_source_create(DISPATCH_SOURCE_TYPE_WRITE,
                                                          (uintptr_t)_ptyDescriptor, 0,
                                                          dispatch_get_main_queue());
        dispatch_source_set_event_handler(pulse, ^{
            @autoreleasepool {
                __strong typeof(weakConduit) strongConduit = weakConduit;
                if (!strongConduit) return;
                [strongConduit drainWriteBuffer];
                if (strongConduit->_writeCursor >= strongConduit->_writeBuffer.length &&
                    strongConduit->_emitPulse && !strongConduit->_emitParked) {
                    // Sleep while there is nothing to write; otherwise a
                    // writable PTY source fires continuously and burns CPU.
                    dispatch_suspend(strongConduit->_emitPulse);
                    strongConduit->_emitParked = YES;
                }
            }
        });
        _emitPulse = pulse;
        _emitParked = NO;
        dispatch_resume(pulse);
    } else if (_emitParked) {
        _emitParked = NO;
        dispatch_resume(_emitPulse);
    }
}

#pragma mark - Resize and teardown

- (void)reshapeToStacks:(int)stacks ridges:(int)ridges {
    if (stacks < 2) stacks = 2;
    if (ridges < 1) ridges = 1;
    [_mosaic reshapeToStacks:stacks ridges:ridges];
    [_oracle mosaicReshaped];
    if (_ptyDescriptor >= 0) {
        struct winsize ttyWindow;
        memset(&ttyWindow, 0, sizeof(ttyWindow));
        ttyWindow.ws_row = (unsigned short)_mosaic.ridges;
        ttyWindow.ws_col = (unsigned short)_mosaic.stacks;
        (void)ioctl(_ptyDescriptor, TIOCSWINSZ, &ttyWindow);
        // The kernel now delivers SIGWINCH to the foreground process group.
    }
}

- (void)quench {
    if (_quenched) return;
    _quenched = YES;
    _alive = NO;

    if (_ingestPulse) {
        dispatch_source_cancel(_ingestPulse);
        _ingestPulse = nil;
    }
    if (_emitPulse) {
        if (_emitParked) {
            _emitParked = NO;
            dispatch_resume(_emitPulse);
        }
        dispatch_source_cancel(_emitPulse);
        _emitPulse = nil;
    }
    if (_ptyDescriptor >= 0) {
        close(_ptyDescriptor);
        _ptyDescriptor = -1;
    }
    if (_childPID > 0 && !_childGathered) {
        // forkpty made the child a session and process-group leader.
        kill(-_childPID, SIGHUP);
        kill(_childPID, SIGHUP);
        int reapState = 0;
        if (waitpid(_childPID, &reapState, WNOHANG) == _childPID) _childGathered = YES;
    }
    _writeBuffer.length = 0;
    _writeCursor = 0;
}

#pragma mark - Debug traceSwitch (MINIMAL_TERMINAL_TRACE=1)

- (void)logChildOctets:(const uint8_t *)octets reach:(size_t)reach {
    fprintf(stderr, "\n[pty -> terminal: %zu bytes]\n", reach);
    for (size_t tick = 0; tick < reach; tick++) {
        uint8_t betaEdge = octets[tick];
        switch (betaEdge) {
            case 0x1B: fputs("\\e", stderr); break;
            case 0x07: fputs("\\a", stderr); break;
            case 0x08: fputs("\\b", stderr); break;
            case 0x09: fputs("\\t", stderr); break;
            case 0x0A: fputs("\\n\n", stderr); break;
            case 0x0D: fputs("\\r", stderr); break;
            case '\\': fputs("\\\\", stderr); break;
            default:
                if (betaEdge >= 0x20 && betaEdge < 0x7F) fputc(betaEdge, stderr);
                else fprintf(stderr, "\\x%02x", betaEdge);
                break;
        }
    }
    fputc('\n', stderr);
    fflush(stderr);
}

#pragma mark - Logical mosaic herald

- (void)ledgerDidChange:(VesperLedger *)mosaic {
    [self.herald conduitDidChangeLedger:self];
}

- (void)ledgerBannerDidChange:(VesperLedger *)mosaic {
    [self.herald conduitDidChangeBanner:self];
}

- (void)ledgerDidDropSelection:(VesperLedger *)mosaic {
    [self.herald conduitDidDropSelection:self];
}

#pragma mark - Emulator herald

- (void)oracle:(VesperOracle *)oracle emittedReply:(NSData *)answer {
    [self pourOctets:answer.bytes reach:answer.length];
}

- (void)oracleDidChime:(VesperOracle *)oracle {
    [self.herald conduitDidChime:self];
}

@end
