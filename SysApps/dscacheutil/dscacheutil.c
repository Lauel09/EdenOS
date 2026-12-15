// SPDX-License-Identifier: MPL-2.0
//
// dscacheutil - query the directory service cache.
// Slice implemented: -q host -a name <name> and -h, matching macOS output.

#include <sys/types.h>
#include <sys/socket.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct entry {
	int family;
	unsigned char addr[16];
};

static void
usage(FILE *out)
{
	fputs("Usage: dscacheutil -h\n"
	    "       dscacheutil -q category [-a key value]\n"
	    "       dscacheutil -cachedump [-buckets] [-entries [category]]\n"
	    "       dscacheutil -configuration\n"
	    "       dscacheutil -flushcache\n"
	    "       dscacheutil -statistics\n", out);
}

static int
family_rank(int family)
{
	return (family == AF_INET6) ? 0 : 1;
}

static int
entry_cmp(const void *a, const void *b)
{
	const struct entry *ea = a, *eb = b;
	int ra = family_rank(ea->family), rb = family_rank(eb->family);
	int r;

	if (ra != rb)
		return (ra < rb) ? -1 : 1;
	r = memcmp(ea->addr, eb->addr, sizeof(ea->addr));
	return (r < 0) ? -1 : (r > 0);
}

static bool
entry_seen(const struct entry *list, size_t n, const struct entry *e)
{
	size_t i;

	for (i = 0; i < n; i++) {
		if (list[i].family == e->family &&
		    memcmp(list[i].addr, e->addr, sizeof(e->addr)) == 0)
			return (true);
	}
	return (false);
}

static int
query_host(const char *name)
{
	struct addrinfo hints, *res = NULL, *ai;
	struct entry *list = NULL;
	size_t n = 0, cap = 0, i;
	int error;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	error = getaddrinfo(name, NULL, &hints, &res);
	if (error != 0) {
		if (error == EAI_SYSTEM || error == EAI_MEMORY) {
			fprintf(stderr, "dscacheutil: %s: %s\n", name,
			    gai_strerror(error));
			return (1);
		}
		return (0);
	}
	for (ai = res; ai != NULL; ai = ai->ai_next) {
		struct entry e;

		if (ai->ai_family == AF_INET) {
			const struct sockaddr_in *sin = (const void *)ai->ai_addr;

			e.family = AF_INET;
			memset(e.addr, 0, sizeof(e.addr));
			memcpy(e.addr, &sin->sin_addr, 4);
		} else if (ai->ai_family == AF_INET6) {
			const struct sockaddr_in6 *sin6 = (const void *)ai->ai_addr;

			e.family = AF_INET6;
			memcpy(e.addr, &sin6->sin6_addr, 16);
		} else {
			continue;
		}
		if (entry_seen(list, n, &e))
			continue;
		if (n == cap) {
			struct entry *grown;

			cap = (cap == 0) ? 4 : cap * 2;
			grown = realloc(list, cap * sizeof(*list));
			if (grown == NULL) {
				free(list);
				freeaddrinfo(res);
				fprintf(stderr,
				    "dscacheutil: out of memory\n");
				return (1);
			}
			list = grown;
		}
		list[n++] = e;
	}
	freeaddrinfo(res);

	qsort(list, n, sizeof(*list), entry_cmp);
	for (i = 0; i < n; i++) {
		char buf[INET6_ADDRSTRLEN];

		if (inet_ntop(list[i].family, list[i].addr, buf, sizeof(buf))
		    == NULL)
			continue;
		printf("name: %s\n", name);
		printf("%s: %s\n\n",
		    list[i].family == AF_INET6 ? "ipv6_address" : "ip_address",
		    buf);
	}
	free(list);
	return (0);
}

int
main(int argc, char **argv)
{
	const char *category = NULL, *key = NULL, *value = NULL;
	int ch;

	while ((ch = getopt(argc, argv, "hq:a:bc:e:fs")) != -1) {
		switch (ch) {
		case 'h':
			usage(stdout);
			return (0);
		case 'q':
			category = optarg;
			break;
		case 'a':
			key = optarg;
			if (optind < argc)
				value = argv[optind++];
			break;
		default:
			usage(stderr);
			return (64);
		}
	}
	if (argc != optind) {
		usage(stderr);
		return (64);
	}
	if (category == NULL) {
		usage(stderr);
		return (64);
	}
	if (strcmp(category, "host") != 0) {
		fprintf(stderr, "dscacheutil: category '%s' is not implemented\n",
		    category);
		return (1);
	}
	if (key == NULL || value == NULL) {
		fprintf(stderr,
		    "dscacheutil: -q host needs -a name <name>\n");
		return (1);
	}
	if (strcmp(key, "name") != 0) {
		fprintf(stderr,
		    "dscacheutil: host attribute '%s' is not implemented\n",
		    key);
		return (1);
	}
	return (query_host(value));
}
