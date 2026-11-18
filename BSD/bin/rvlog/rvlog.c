/*
 * rvlog -- emit one tagged log line ("[layer] LEVEL: message", see
 * Docs/Logging.md) to /dev/console and syslog(3).
 */
#include <sys/types.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

static const struct { const char *name; int pri; } levels[] = {
	{ "DEBUG", LOG_DEBUG },   { "INFO", LOG_INFO },   { "NOTE", LOG_INFO },
	{ "WARN", LOG_WARNING },  { "ERROR", LOG_ERR },   { "FATAL", LOG_CRIT },
};
static const char *layers[] = {
	"host", "firmware", "loader", "kernel", "launchd",
	"daemon", "getty", "shell", "app",
};

static void
usage(void)
{
	fprintf(stderr, "usage: rvlog [-l DEBUG|INFO|NOTE|WARN|ERROR|FATAL] "
	    "[-t host|firmware|loader|kernel|launchd|daemon|getty|shell|app] "
	    "message ...\n");
	exit(64);
}

int
main(int argc, char *argv[])
{
	const char *level = "INFO", *layer = "app";
	char msg[256], line[320];
	size_t i, len = 0;
	int ch, pri = -1, ok = 0, fd;

	while ((ch = getopt(argc, argv, "l:t:")) != -1) {
		switch (ch) {
		case 'l': level = optarg; break;
		case 't': layer = optarg; break;
		default: usage();
		}
	}
	argc -= optind;
	argv += optind;
	if (argc < 1)
		usage();

	for (i = 0; i < sizeof(levels) / sizeof(levels[0]); i++)
		if (strcmp(level, levels[i].name) == 0)
			pri = levels[i].pri;
	if (pri < 0)
		usage();
	for (i = 0; i < sizeof(layers) / sizeof(layers[0]); i++)
		if (strcmp(layer, layers[i]) == 0)
			ok = 1;
	if (!ok)
		usage();

	/* Join the words; keep it one ASCII line, <= 200 chars. */
	for (ch = 0; ch < argc; ch++) {
		const char *p = argv[ch];
		if (ch > 0 && len < 200)
			msg[len++] = ' ';
		for (; *p && len < 200; p++)
			msg[len++] = (*p >= 32 && *p < 127) ? *p : ' ';
	}
	msg[len] = '\0';
	snprintf(line, sizeof(line), "[%s] %s: %s\n", layer, level, msg);

	openlog("rvlog", LOG_PID, LOG_USER);
	syslog(pri, "[%s] %s: %s", layer, level, msg);
	closelog();

	/* Console only: stderr is never written, so a tty stderr that is the
	 * console is not duplicated. */
	fd = open("/dev/console", O_WRONLY | O_NOCTTY);
	if (fd >= 0) {
		(void)write(fd, line, strlen(line));
		close(fd);
	}
	return 0;
}
