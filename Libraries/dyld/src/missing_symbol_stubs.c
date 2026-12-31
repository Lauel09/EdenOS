#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <mach/kern_return.h>
#include <mach-o/loader.h>
#include <uuid/uuid.h>
#include <pthread/pthread.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/fcntl.h>
#include <_simple.h>

char **environ;

/*
 * Bounded non-recursive formatter for dyld's snprintf / __snprintf_chk.
 *
 * /usr/lib/dyld is linked statically (-Wl,-static -Wl,-dylinker -nodefaultlibs)
 * against usr/local/lib/dyld/libc.a, which omits snprintf/__snprintf_chk.
 * Previously, __snprintf_chk() and snprintf() called __builtin___snprintf_chk(),
 * which Clang lowers to a call to Mach-O symbol ___snprintf_chk -- the very
 * symbol defined by __snprintf_chk() here -- causing infinite self-recursion
 * and stack exhaustion (SIGSEGV) whenever dyld::halt() formatted a message.
 */
static void dyld_fmt_putc(char *str, size_t maxlen, size_t *pos, char ch)
{
    if (str != NULL && maxlen > 0 && *pos + 1 < maxlen) {
        str[*pos] = ch;
    }
    (*pos)++;
}

static void dyld_fmt_pad(char *str, size_t maxlen, size_t *pos, char pad, int count)
{
    while (count-- > 0) {
        dyld_fmt_putc(str, maxlen, pos, pad);
    }
}

static int dyld_vsnprintf(char *str, size_t maxlen, const char *format, va_list ap)
{
    size_t pos = 0;
    const char *p = format;

    if (p == NULL) {
        if (str != NULL && maxlen > 0) {
            str[0] = '\0';
        }
        return 0;
    }

    while (*p != '\0') {
        if (*p != '%') {
            dyld_fmt_putc(str, maxlen, &pos, *p++);
            continue;
        }
        p++;
        if (*p == '\0') {
            break;
        }
        if (*p == '%') {
            dyld_fmt_putc(str, maxlen, &pos, *p++);
            continue;
        }

        int flag_left = 0;
        int flag_plus = 0;
        int flag_space = 0;
        int flag_alt = 0;
        int flag_zero = 0;
        for (;;) {
            if (*p == '-') {
                flag_left = 1;
            } else if (*p == '+') {
                flag_plus = 1;
            } else if (*p == ' ') {
                flag_space = 1;
            } else if (*p == '#') {
                flag_alt = 1;
            } else if (*p == '0') {
                flag_zero = 1;
            } else {
                break;
            }
            p++;
        }

        int width = 0;
        if (*p == '*') {
            width = va_arg(ap, int);
            if (width < 0) {
                flag_left = 1;
                width = -width;
            }
            p++;
        } else {
            while (*p >= '0' && *p <= '9') {
                width = width * 10 + (*p - '0');
                p++;
            }
        }

        int prec = -1;
        if (*p == '.') {
            p++;
            prec = 0;
            if (*p == '*') {
                prec = va_arg(ap, int);
                if (prec < 0) {
                    prec = -1;
                }
                p++;
            } else {
                while (*p >= '0' && *p <= '9') {
                    prec = prec * 10 + (*p - '0');
                    p++;
                }
            }
        }

        int len_mod = 0; /* 1=h, 2=hh, 3=l, 4=ll, 5=z, 6=t, 7=j */
        if (*p == 'h') {
            p++;
            if (*p == 'h') {
                len_mod = 2;
                p++;
            } else {
                len_mod = 1;
            }
        } else if (*p == 'l') {
            p++;
            if (*p == 'l') {
                len_mod = 4;
                p++;
            } else {
                len_mod = 3;
            }
        } else if (*p == 'z') {
            len_mod = 5;
            p++;
        } else if (*p == 't') {
            len_mod = 6;
            p++;
        } else if (*p == 'j') {
            len_mod = 7;
            p++;
        }

        char spec = *p;
        if (spec == '\0') {
            break;
        }
        p++;

        if (spec == 's') {
            const char *s = va_arg(ap, const char *);
            if (s == NULL) {
                s = "(null)";
            }
            size_t slen = 0;
            while (s[slen] != '\0' && (prec < 0 || slen < (size_t)prec)) {
                slen++;
            }
            int pad = (width > (int)slen) ? (width - (int)slen) : 0;
            if (!flag_left) {
                dyld_fmt_pad(str, maxlen, &pos, ' ', pad);
            }
            for (size_t i = 0; i < slen; i++) {
                dyld_fmt_putc(str, maxlen, &pos, s[i]);
            }
            if (flag_left) {
                dyld_fmt_pad(str, maxlen, &pos, ' ', pad);
            }
        } else if (spec == 'c') {
            char ch = (char)va_arg(ap, int);
            int pad = (width > 1) ? (width - 1) : 0;
            if (!flag_left) {
                dyld_fmt_pad(str, maxlen, &pos, ' ', pad);
            }
            dyld_fmt_putc(str, maxlen, &pos, ch);
            if (flag_left) {
                dyld_fmt_pad(str, maxlen, &pos, ' ', pad);
            }
        } else if (spec == 'd' || spec == 'i' || spec == 'u' ||
                   spec == 'x' || spec == 'X' || spec == 'o' || spec == 'p') {
            unsigned long long uval = 0;
            int neg = 0;
            unsigned base = 10;
            const char *digits = "0123456789abcdef";
            const char *prefix = "";

            if (spec == 'p') {
                uval = (unsigned long long)(uintptr_t)va_arg(ap, void *);
                base = 16;
                prefix = "0x";
            } else if (spec == 'd' || spec == 'i') {
                long long sval;
                if (len_mod == 4 || len_mod == 7) {
                    sval = va_arg(ap, long long);
                } else if (len_mod == 3 || len_mod == 5 || len_mod == 6) {
                    sval = (long long)va_arg(ap, long);
                } else if (len_mod == 2) {
                    sval = (signed char)va_arg(ap, int);
                } else if (len_mod == 1) {
                    sval = (short)va_arg(ap, int);
                } else {
                    sval = va_arg(ap, int);
                }
                if (sval < 0) {
                    neg = 1;
                    uval = (unsigned long long)(-(sval + 1)) + 1ULL;
                } else {
                    uval = (unsigned long long)sval;
                }
            } else {
                if (len_mod == 4 || len_mod == 7) {
                    uval = va_arg(ap, unsigned long long);
                } else if (len_mod == 3 || len_mod == 5 || len_mod == 6) {
                    uval = (unsigned long long)va_arg(ap, unsigned long);
                } else if (len_mod == 2) {
                    uval = (unsigned char)va_arg(ap, unsigned int);
                } else if (len_mod == 1) {
                    uval = (unsigned short)va_arg(ap, unsigned int);
                } else {
                    uval = va_arg(ap, unsigned int);
                }
                if (spec == 'x') {
                    base = 16;
                    if (flag_alt && uval != 0) {
                        prefix = "0x";
                    }
                } else if (spec == 'X') {
                    base = 16;
                    digits = "0123456789ABCDEF";
                    if (flag_alt && uval != 0) {
                        prefix = "0X";
                    }
                } else if (spec == 'o') {
                    base = 8;
                    if (flag_alt && uval != 0) {
                        prefix = "0";
                    }
                }
            }

            char tmp[32];
            int nlen = 0;
            if (uval == 0) {
                if (prec != 0) {
                    tmp[nlen++] = '0';
                }
            } else {
                while (uval != 0) {
                    tmp[nlen++] = digits[uval % base];
                    uval /= base;
                }
            }

            char sign = '\0';
            if (neg) {
                sign = '-';
            } else if ((spec == 'd' || spec == 'i') && flag_plus) {
                sign = '+';
            } else if ((spec == 'd' || spec == 'i') && flag_space) {
                sign = ' ';
            }

            int pfx_len = 0;
            while (prefix[pfx_len] != '\0') {
                pfx_len++;
            }
            int zpad = (prec > nlen) ? (prec - nlen) : 0;
            int body_len = (sign ? 1 : 0) + pfx_len + zpad + nlen;
            int pad = (width > body_len) ? (width - body_len) : 0;

            if (!flag_left && (!flag_zero || prec >= 0)) {
                dyld_fmt_pad(str, maxlen, &pos, ' ', pad);
            }
            if (sign != '\0') {
                dyld_fmt_putc(str, maxlen, &pos, sign);
            }
            for (int i = 0; i < pfx_len; i++) {
                dyld_fmt_putc(str, maxlen, &pos, prefix[i]);
            }
            if (!flag_left && flag_zero && prec < 0) {
                dyld_fmt_pad(str, maxlen, &pos, '0', pad);
            }
            dyld_fmt_pad(str, maxlen, &pos, '0', zpad);
            while (nlen-- > 0) {
                dyld_fmt_putc(str, maxlen, &pos, tmp[nlen]);
            }
            if (flag_left) {
                dyld_fmt_pad(str, maxlen, &pos, ' ', pad);
            }
        } else {
            dyld_fmt_putc(str, maxlen, &pos, '%');
            dyld_fmt_putc(str, maxlen, &pos, spec);
        }
    }

    if (str != NULL && maxlen > 0) {
        str[(pos < maxlen) ? pos : (maxlen - 1)] = '\0';
    }
    return (int)pos;
}

int __snprintf_chk(char *str, size_t maxlen, int flag, size_t slen, const char *format, ...)
{
    va_list args;
    (void)flag;
    if (slen != (size_t)-1 && maxlen > slen) {
        maxlen = slen;
    }
    va_start(args, format);
    int result = dyld_vsnprintf(str, maxlen, format, args);
    va_end(args);
    return result;
}

void* malloc(size_t size);  /* dyldNew.cpp */

int inDenyList(const char * path)
{
    (void)path;
    return 0;
}

int fflush(FILE *stream)
{
        return 0;
}

#undef snprintf
int snprintf(char *str, size_t size, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int result = dyld_vsnprintf(str, size, format, args);
    va_end(args);
    return result;
}

void* dlopen(const char* path, int mode)
{
_simple_dprintf(1, "dlopen dyld stub! %s %x\n", path, mode);
    return NULL;
}

char* getenv(const char* name)
{
	return _simple_getenv(environ, name);
}

/* c++ glue */
void __cxa_finalize(void *d)
{
    (void)d;
}

int __cxa_guard_acquire(uint64_t *guard)
{
        return 0;
}

void __cxa_guard_release(uint64_t *guard)
{
}

void __cxa_guard_abort(uint64_t *guard)
{
}



/* Stuff needed for stdio */
struct glue {
    struct glue * next;
    int           niobs;
    FILE        * iobs;
};

pthread_once_t  __sdidinit;
FILE *          __sF[3] = {NULL, NULL, NULL};
struct glue     __sglue = { NULL, 3, __sF };

void
_cleanup(void)
{
}

void
__sinit(void)
{
}

/* For objc-class.mm.o - mangled name for C++ linkage */
/**********************************************************************
* secure_open
* Securely open a file from a world-writable directory (like /tmp)
* If the file does not exist, it will be atomically created with mode 0600
* If the file exists, it must be, and remain after opening: 
*   1. a regular file (in particular, not a symlink)
*   2. owned by euid
*   3. permissions 0600
*   4. link count == 1
* Returns a file descriptor or -1. Errno may or may not be set on error.
**********************************************************************/
enum { NO = 0, YES = 1 };
int _Z11secure_openPKcij(const char *filename, int flags, uid_t euid)
{
    struct stat fs, ls;
    int fd = -1;
    boolean_t truncate = NO;
    boolean_t create = NO;

    if (flags & O_TRUNC) {
        // Don't truncate the file until after it is open and verified.
        truncate = YES;
        flags &= ~O_TRUNC;
    }
    if (flags & O_CREAT) {
        // Don't create except when we're ready for it
        create = YES;
        flags &= ~O_CREAT;
        flags &= ~O_EXCL;
    }

    if (lstat(filename, &ls) < 0) {
        if (errno == ENOENT  &&  create) {
            // No such file - create it
            fd = open(filename, flags | O_CREAT | O_EXCL, 0600);
            if (fd >= 0) {
                // File was created successfully.
                // New file does not need to be truncated.
                return fd;
            } else {
                // File creation failed.
                return -1;
            }
        } else {
            // lstat failed, or user doesn't want to create the file
            return -1;
        }
    } else {
        // lstat succeeded - verify attributes and open
        if (S_ISREG(ls.st_mode)  &&  // regular file?
            ls.st_nlink == 1  &&     // link count == 1?
            ls.st_uid == euid  &&    // owned by euid?
            (ls.st_mode & ALLPERMS) == (S_IRUSR | S_IWUSR))  // mode 0600?
        {
            // Attributes look ok - open it and check attributes again
            fd = open(filename, flags, 0000);
            if (fd >= 0) {
                // File is open - double-check attributes
                if (0 == fstat(fd, &fs)  &&  
                    fs.st_nlink == ls.st_nlink  &&  // link count == 1?
                    fs.st_uid == ls.st_uid  &&      // owned by euid?
                    fs.st_mode == ls.st_mode  &&    // regular file, 0600?
                    fs.st_ino == ls.st_ino  &&      // same inode as before?
                    fs.st_dev == ls.st_dev)         // same device as before?
                {
                    // File is open and OK
                    if (truncate) ftruncate(fd, 0);
                    return fd;
                } else {
                    // Opened file looks funny - close it
                    close(fd);
                    return -1;
                }
            } else {
                // File didn't open
                return -1;
            }
        } else {
            // Unopened file looks funny - don't open it
            return -1;
        }
    }
}

/* FIXME: get this from plist or makelist */
double       dyldVersionNumber = 732.2;
const char * dyldVersionString = "ravynOS dyld 732.2";

/* Stub to provide NSRange ABI from Foundation */
typedef struct {
    unsigned long location;
    unsigned long length;
} NSRange;

NSRange NSMakeRange(unsigned long location, unsigned long length)
{
    NSRange result = { location, length };
    return result;
}

void uuid_unparse(const uuid_t uu, uuid_string_t out)
{
    uuid_unparse_upper(uu, out);
}

/* FIXME: remove once we have amfi */
int amfi_check_dyld_policy_self(uint64_t inFlags, uint64_t* outFlags)
{
    *outFlags = 0x3F;  // on old kernel, simulator process get all flags
    return 0;
}

int dyld_shared_cache_extract_dylibs_progress(const char* shared_cache_file_path,
    const char* extraction_root_path,
    void (^progress)(unsigned current, unsigned total))
{
    (void)shared_cache_file_path;
    (void)extraction_root_path;
    (void)progress;
    return KERN_NOT_SUPPORTED;
}

/* DNSService stubs to be removed when mDNSResponder is built */
typedef struct _DNSServiceRef_t *DNSServiceRef;
typedef unsigned int DNSServiceFlags;
typedef int DNSServiceErrorType;
typedef void (*DNSServiceQueryRecordReply)(DNSServiceRef sdRef,
    DNSServiceFlags flags, unsigned int interfaceIndex,
    DNSServiceErrorType errorCode, const char *fullname,
    unsigned short rrtype, unsigned short rrclass,
    unsigned short rdlen, const void *rdata,
    unsigned int ttl, void *context);
#define kDNSServiceErr_Unsupported -65563
DNSServiceErrorType DNSServiceCreateConnection(DNSServiceRef *sdRef)
{
    (void)sdRef;
    return kDNSServiceErr_Unsupported;
}
DNSServiceErrorType DNSServiceProcessResult(DNSServiceRef sdRef)
{
    (void)sdRef;
    return kDNSServiceErr_Unsupported;
}
DNSServiceErrorType DNSServiceQueryRecord(
    DNSServiceRef              *sdRef,
    DNSServiceFlags             flags,
    unsigned int                interfaceIndex,
    const char                 *name,
    unsigned short              rrtype,
    unsigned short              rrclass,
    DNSServiceQueryRecordReply  callBack,
    void                       *context)
{
    (void)sdRef;
    (void)flags;
    (void)interfaceIndex;
    (void)name;
    (void)rrtype;
    (void)rrclass;
    (void)callBack;
    (void)context;
    return kDNSServiceErr_Unsupported;
}
void DNSServiceRefDeallocate(DNSServiceRef sdRef)
{
    (void)sdRef;
}
int DNSServiceRefSockFD(DNSServiceRef sdRef)
{
    (void)sdRef;
    return -1;
}
