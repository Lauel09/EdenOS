/*-
 * logger(1) for ravynOS -- clean-room implementation of Apple's logger(1).
 *
 * Uses the Apple syslog(3) API in libSystem (which routes through ASL to
 * syslogd), with logger's -p facility.level, -t tag and -i pid options.  The
 * resulting /var/log/system.log line uses the host's BSD syslog format.
 *
 * Apple: logger(1), syslog(3), xnu bsd/kern/subr_log.c,
 *        xnu bsd/sys/syslog.h.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

/* The staged SDK syslog.h omits Apple's security/local facilities; use
 * Apple's numeric values (Apple: xnu bsd/sys/syslog.h). */
#ifndef LOG_SECURITY
#define LOG_SECURITY (12<<3)
#endif
#ifndef LOG_LOCAL0
#define LOG_LOCAL0 (16<<3)
#define LOG_LOCAL1 (17<<3)
#define LOG_LOCAL2 (18<<3)
#define LOG_LOCAL3 (19<<3)
#define LOG_LOCAL4 (20<<3)
#define LOG_LOCAL5 (21<<3)
#define LOG_LOCAL6 (22<<3)
#define LOG_LOCAL7 (23<<3)
#endif

struct fac { const char *name; int val; };
static const struct fac facs[] = {
    {"auth", LOG_AUTH}, {"authpriv", LOG_AUTHPRIV}, {"cron", LOG_CRON},
    {"daemon", LOG_DAEMON}, {"ftp", LOG_FTP}, {"kern", LOG_KERN},
    {"lpr", LOG_LPR}, {"mail", LOG_MAIL}, {"news", LOG_NEWS},
    {"security", LOG_SECURITY}, {"syslog", LOG_SYSLOG}, {"user", LOG_USER},
    {"uucp", LOG_UUCP}, {"local0", LOG_LOCAL0}, {"local1", LOG_LOCAL1},
    {"local2", LOG_LOCAL2}, {"local3", LOG_LOCAL3}, {"local4", LOG_LOCAL4},
    {"local5", LOG_LOCAL5}, {"local6", LOG_LOCAL6}, {"local7", LOG_LOCAL7},
};
struct lvl { const char *name; int val; };
static const struct lvl lvls[] = {
    {"emerg", LOG_EMERG}, {"alert", LOG_ALERT}, {"crit", LOG_CRIT},
    {"err", LOG_ERR}, {"warning", LOG_WARNING}, {"notice", LOG_NOTICE},
    {"info", LOG_INFO}, {"debug", LOG_DEBUG},
};

int
main(int argc, char **argv)
{
    int facility = LOG_USER, level = LOG_NOTICE;
    const char *tag = "logger";
    int i = 1;

    while (i < argc && argv[i][0] == '-' && argv[i][1]) {
        if (!strcmp(argv[i], "-p") && i + 1 < argc) {
            const char *p = argv[++i];
            const char *dot = strchr(p, '.');
            size_t fl = dot ? (size_t)(dot - p) : strlen(p);
            for (size_t k = 0; k < sizeof(facs)/sizeof(facs[0]); k++)
                if (strlen(facs[k].name) == fl && !strncmp(p, facs[k].name, fl))
                    facility = facs[k].val;
            if (dot) for (size_t k = 0; k < sizeof(lvls)/sizeof(lvls[0]); k++)
                if (!strcmp(dot + 1, lvls[k].name)) level = lvls[k].val;
        } else if (!strcmp(argv[i], "-t") && i + 1 < argc) {
            tag = argv[++i];
        } else if (!strcmp(argv[i], "-i")) {
            /* no-op: we always log the pid like Apple's default */
        } else if (!strcmp(argv[i], "-s") || !strcmp(argv[i], "-f")) {
            if (i + 1 < argc) i++;
        } else {
            fprintf(stderr, "usage: logger [-is] [-f file] [-p pri] [-t tag] [message ...]\n");
            return 1;
        }
        i++;
    }

    char buf[2048];
    buf[0] = '\0';
    for (; i < argc; i++) {
        if (buf[0]) strlcat(buf, " ", sizeof(buf));
        strlcat(buf, argv[i], sizeof(buf));
    }
    if (!buf[0]) {
        fprintf(stderr, "logger: no message\n");
        return 1;
    }
    openlog(tag, LOG_PID, facility);
    syslog(level, "%s", buf);
    closelog();
    return 0;
}
