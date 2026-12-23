// SPDX-License-Identifier: MPL-2.0
// Dual-arch Darwin Swift overlay for EdenOS (arm64 + x86_64).

public var MAP_FAILED: UnsafeMutableRawPointer? {
    UnsafeMutableRawPointer(bitPattern: -1)
}

@objc public enum POSIXErrorCode: Int32, Equatable, Hashable, Sendable {
    case EPERM = 1, ENOENT = 2, ESRCH = 3, EINTR = 4, EIO = 5, ENXIO = 6, E2BIG = 7
    case ENOEXEC = 8, EBADF = 9, ECHILD = 10, EDEADLK = 11, ENOMEM = 12, EACCES = 13
    case EFAULT = 14, ENOTBLK = 15, EBUSY = 16, EEXIST = 17, EXDEV = 18, ENODEV = 19
    case ENOTDIR = 20, EISDIR = 21, EINVAL = 22, ENFILE = 23, EMFILE = 24, ENOTTY = 25
    case ETXTBSY = 26, EFBIG = 27, ENOSPC = 28, ESPIPE = 29, EROFS = 30, EMLINK = 31
    case EPIPE = 32, EDOM = 33, ERANGE = 34, EAGAIN = 35, EINPROGRESS = 36, EALREADY = 37
    case ENOTSOCK = 38, EDESTADDRREQ = 39, EMSGSIZE = 40, EPROTOTYPE = 41, ENOPROTOOPT = 42
    case EPROTONOSUPPORT = 43, ESOCKTNOSUPPORT = 44, ENOTSUP = 45, EPFNOSUPPORT = 46
    case EAFNOSUPPORT = 47, EADDRINUSE = 48, EADDRNOTAVAIL = 49, ENETDOWN = 50
    case ENETUNREACH = 51, ENETRESET = 52, ECONNABORTED = 53, ECONNRESET = 54, ENOBUFS = 55
    case EISCONN = 56, ENOTCONN = 57, ESHUTDOWN = 58, ETOOMANYREFS = 59, ETIMEDOUT = 60
    case ECONNREFUSED = 61, ELOOP = 62, ENAMETOOLONG = 63, EHOSTDOWN = 64, EHOSTUNREACH = 65
    case ENOTEMPTY = 66, EPROCLIM = 67, EUSERS = 68, EDQUOT = 69, ESTALE = 70, EREMOTE = 71
    case EBADRPC = 72, ERPCMISMATCH = 73, EPROGUNAVAIL = 74, EPROGMISMATCH = 75
    case EPROCUNAVAIL = 76, ENOLCK = 77, ENOSYS = 78, EFTYPE = 79, EAUTH = 80, ENEEDAUTH = 81
    case EPWROFF = 82, EDEVERR = 83, EOVERFLOW = 84, EBADEXEC = 85, EBADARCH = 86
    case ESHLIBVERS = 87, EBADMACHO = 88, ECANCELED = 89, EIDRM = 90, ENOMSG = 91
    case EILSEQ = 92, ENOATTR = 93, EBADMSG = 94, EMULTIHOP = 95, ENODATA = 96, ENOLINK = 97
    case ENOSR = 98, ENOSTR = 99, EPROTO = 100, ETIME = 101, EOPNOTSUPP = 102, ENOPOLICY = 103
    case ENOTRECOVERABLE = 104, EOWNERDEAD = 105, EQFULL = 106
    public static var EWOULDBLOCK: POSIXErrorCode { .EAGAIN }
}

@_silgen_name("__error")
private func _eden_darwin_errno_ptr() -> UnsafeMutablePointer<Int32>

@_silgen_name("_eden_darwin_tiocgwinsz")
private func _eden_darwin_tiocgwinsz() -> UInt

@_silgen_name("_eden_darwin_stdin")
private func _eden_darwin_stdin() -> UnsafeMutablePointer<FILE>

@_silgen_name("_eden_darwin_stdout")
private func _eden_darwin_stdout() -> UnsafeMutablePointer<FILE>

@_silgen_name("_eden_darwin_stderr")
private func _eden_darwin_stderr() -> UnsafeMutablePointer<FILE>

@_silgen_name("_eden_darwin_environ")
private func _eden_darwin_environ() -> UnsafeMutablePointer<UnsafeMutablePointer<Int8>?>

@_silgen_name("_eden_darwin_sig_ign")
private func _eden_darwin_sig_ign() -> @convention(c) (Int32) -> Void

@_silgen_name("_eden_darwin_open2")
private func _eden_darwin_open2(_ path: UnsafePointer<CChar>, _ oflag: Int32) -> Int32

@_silgen_name("_eden_darwin_open3")
private func _eden_darwin_open3(_ path: UnsafePointer<CChar>, _ oflag: Int32, _ mode: UInt16) -> Int32

@_silgen_name("_eden_darwin_openat3")
private func _eden_darwin_openat3(_ fd: Int32, _ path: UnsafePointer<CChar>, _ oflag: Int32) -> Int32

@_silgen_name("_eden_darwin_openat4")
private func _eden_darwin_openat4(
    _ fd: Int32,
    _ path: UnsafePointer<CChar>,
    _ oflag: Int32,
    _ mode: UInt16
) -> Int32

@_silgen_name("_eden_darwin_fcntl2")
private func _eden_darwin_fcntl2(_ fd: Int32, _ cmd: Int32) -> Int32

@_silgen_name("_eden_darwin_fcntl3_int")
private func _eden_darwin_fcntl3_int(_ fd: Int32, _ cmd: Int32, _ value: Int32) -> Int32

@_silgen_name("_eden_darwin_fcntl3_ptr")
private func _eden_darwin_fcntl3_ptr(_ fd: Int32, _ cmd: Int32, _ ptr: UnsafeMutableRawPointer) -> Int32

@_silgen_name("_eden_darwin_ioctl2")
private func _eden_darwin_ioctl2(_ fd: Int32, _ request: UInt) -> Int32

@_silgen_name("_eden_darwin_ioctl3_int")
private func _eden_darwin_ioctl3_int(_ fd: Int32, _ request: UInt, _ value: Int32) -> Int32

@_silgen_name("_eden_darwin_ioctl3_ptr")
private func _eden_darwin_ioctl3_ptr(_ fd: Int32, _ request: UInt, _ ptr: UnsafeMutableRawPointer) -> Int32

public var errno: Int32 {
    get { _eden_darwin_errno_ptr().pointee }
    set { _eden_darwin_errno_ptr().pointee = newValue }
}

public var TIOCGWINSZ: UInt { _eden_darwin_tiocgwinsz() }

public var stdin: UnsafeMutablePointer<FILE> { _eden_darwin_stdin() }
public var stdout: UnsafeMutablePointer<FILE> { _eden_darwin_stdout() }
public var stderr: UnsafeMutablePointer<FILE> { _eden_darwin_stderr() }

public var environ: UnsafeMutablePointer<UnsafeMutablePointer<Int8>?> {
    _eden_darwin_environ()
}

public var SIG_IGN: @convention(c) (Int32) -> Void {
    _eden_darwin_sig_ign()
}

public func open(_ path: UnsafePointer<Int8>, _ oflag: Int32) -> Int32 {
    return _eden_darwin_open2(path, oflag)
}

public func open(_ path: UnsafePointer<Int8>, _ oflag: Int32, _ mode: UInt16) -> Int32 {
    return _eden_darwin_open3(path, oflag, mode)
}

public func openat(_ fd: Int32, _ path: UnsafePointer<Int8>, _ oflag: Int32) -> Int32 {
    return _eden_darwin_openat3(fd, path, oflag)
}

public func openat(_ fd: Int32, _ path: UnsafePointer<Int8>, _ oflag: Int32, _ mode: UInt16) -> Int32 {
    return _eden_darwin_openat4(fd, path, oflag, mode)
}

public func fcntl(_ fd: Int32, _ cmd: Int32) -> Int32 {
    return _eden_darwin_fcntl2(fd, cmd)
}

public func fcntl(_ fd: Int32, _ cmd: Int32, _ value: Int32) -> Int32 {
    return _eden_darwin_fcntl3_int(fd, cmd, value)
}

public func fcntl(_ fd: Int32, _ cmd: Int32, _ ptr: UnsafeMutableRawPointer) -> Int32 {
    return _eden_darwin_fcntl3_ptr(fd, cmd, ptr)
}

public func ioctl(_ fd: Int32, _ request: UInt) -> Int32 {
    return _eden_darwin_ioctl2(fd, request)
}

public func ioctl(_ fd: Int32, _ request: UInt, _ value: Int32) -> Int32 {
    return _eden_darwin_ioctl3_int(fd, request, value)
}

public func ioctl(_ fd: Int32, _ request: UInt, _ ptr: UnsafeMutableRawPointer) -> Int32 {
    return _eden_darwin_ioctl3_ptr(fd, request, ptr)
}

public var S_IFMT: UInt16 { 0o170000 }
public var S_IFIFO: UInt16 { 0o010000 }
public var S_IFCHR: UInt16 { 0o020000 }
public var S_IFDIR: UInt16 { 0o040000 }
public var S_IFBLK: UInt16 { 0o060000 }
public var S_IFREG: UInt16 { 0o100000 }
public var S_IFLNK: UInt16 { 0o120000 }
public var S_IFSOCK: UInt16 { 0o140000 }
public var S_IFWHT: UInt16 { 0o160000 }

public var S_IRWXU: UInt16 { 0o000700 }
public var S_IRUSR: UInt16 { 0o000400 }
public var S_IWUSR: UInt16 { 0o000200 }
public var S_IXUSR: UInt16 { 0o000100 }

public var S_IRWXG: UInt16 { 0o000070 }
public var S_IRGRP: UInt16 { 0o000040 }
public var S_IWGRP: UInt16 { 0o000020 }
public var S_IXGRP: UInt16 { 0o000010 }

public var S_IRWXO: UInt16 { 0o000007 }
public var S_IROTH: UInt16 { 0o000004 }
public var S_IWOTH: UInt16 { 0o000002 }
public var S_IXOTH: UInt16 { 0o000001 }

public var S_ISUID: UInt16 { 0o004000 }
public var S_ISGID: UInt16 { 0o002000 }
public var S_ISVTX: UInt16 { 0o001000 }
public var S_ISTXT: UInt16 { 0o001000 }
public var S_IREAD: UInt16 { 0o000400 }
public var S_IWRITE: UInt16 { 0o000200 }
public var S_IEXEC: UInt16 { 0o000100 }
