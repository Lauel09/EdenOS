/*
 * C8: locale(1) ported from Apple open-source adv_cmds/locale/locale.cc
 * (blob d635e24c13328ea8c569f718f2446527ab3fada5) to C.  The original uses
 * C++ iostreams/containers; libc++ crashes in the guest, so the semantics,
 * keyword order and output format are kept verbatim while the containers
 * are replaced with C arrays.  Apple adv_cmds is APSL 2.0; see
 * tools/tests/C8-APPLE-LICENSE.
 */
#include <dirent.h>
#include <langinfo.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xlocale.h>

#define LAST(a) ((a) + (sizeof(a) / sizeof(*(a))))

struct kv {
	const char *cat;
	const char *name;
	char *value;
	int numeric;
};

static struct kv kws[128];
static int nkws;

static void
add(const char *cat, const char *name, const char *value, int numeric)
{
	if (nkws >= (int)(sizeof(kws) / sizeof(kws[0])))
		return;
	kws[nkws].cat = cat;
	kws[nkws].name = name;
	kws[nkws].value = strdup(value ? value : "");
	kws[nkws].numeric = numeric;
	nkws++;
}

static char *
numstr(int v)
{
	static char buf[32];
	snprintf(buf, sizeof(buf), "%d", v);
	return buf;
}

static char *
grouping_str(const char *g)
{
	static char buf[256];
	size_t n = 0;
	int i;

	if (g == NULL || *g == '\0') {
		strlcpy(buf, "0", sizeof(buf));
		return buf;
	}
	for (i = 0; g[i] != '\0'; i++) {
		n += (size_t)snprintf(buf + n, sizeof(buf) - n, "%s%d",
		    i ? ";" : "", (int)(unsigned char)g[i]);
		if (n >= sizeof(buf))
			break;
	}
	return buf;
}

static char *
list_str(const int *items, size_t count)
{
	static char buf[4096];
	size_t n = 0;
	size_t i;

	for (i = 0; i < count; i++) {
		const char *s = nl_langinfo(items[i]);
		n += (size_t)snprintf(buf + n, sizeof(buf) - n, "%s\"%s\"",
		    i ? ";" : "", s ? s : "");
		if (n >= sizeof(buf))
			break;
	}
	return buf;
}

static void
init_keywords(void)
{
	static const int abdays[] = { ABDAY_1,ABDAY_2,ABDAY_3,ABDAY_4,ABDAY_5,ABDAY_6,ABDAY_7 };
	static const int days[] = { DAY_1,DAY_2,DAY_3,DAY_4,DAY_5,DAY_6,DAY_7 };
	static const int abmons[] = { ABMON_1,ABMON_2,ABMON_3,ABMON_4,ABMON_5,ABMON_6,
	    ABMON_7,ABMON_8,ABMON_9,ABMON_10,ABMON_11,ABMON_12 };
	static const int mons[] = { MON_1,MON_2,MON_3,MON_4,MON_5,MON_6,
	    MON_7,MON_8,MON_9,MON_10,MON_11,MON_12 };
	static const int am_pm[] = { AM_STR, PM_STR };
	struct lconv *lc = localeconv();

#define ADDLC(cat, key, field, numeric) add(cat, key, lc->field, numeric)
	if (lc != NULL) {
		ADDLC("LC_NUMERIC", "decimal_point", decimal_point, 0);
		ADDLC("LC_NUMERIC", "thousands_sep", thousands_sep, 0);
		add("LC_NUMERIC", "grouping", grouping_str(lc->grouping), 0);
		ADDLC("LC_MONETARY", "int_curr_symbol", int_curr_symbol, 0);
		ADDLC("LC_MONETARY", "currency_symbol", currency_symbol, 0);
		ADDLC("LC_MONETARY", "mon_decimal_point", mon_decimal_point, 0);
		ADDLC("LC_MONETARY", "mon_thousands_sep", mon_thousands_sep, 0);
		add("LC_MONETARY", "mon_grouping", grouping_str(lc->mon_grouping), 0);
		ADDLC("LC_MONETARY", "positive_sign", positive_sign, 0);
		ADDLC("LC_MONETARY", "negative_sign", negative_sign, 0);
#define ADDNUM(key, field) add("LC_MONETARY", key, numstr(lc->field), 1)
		ADDNUM("int_frac_digits", int_frac_digits);
		ADDNUM("frac_digits", frac_digits);
		ADDNUM("p_cs_precedes", p_cs_precedes);
		ADDNUM("p_sep_by_space", p_sep_by_space);
		ADDNUM("n_cs_precedes", n_cs_precedes);
		ADDNUM("n_sep_by_space", n_sep_by_space);
		ADDNUM("p_sign_posn", p_sign_posn);
		ADDNUM("n_sign_posn", n_sign_posn);
		ADDNUM("int_p_cs_precedes", int_p_cs_precedes);
		ADDNUM("int_n_cs_precedes", int_n_cs_precedes);
		ADDNUM("int_p_sep_by_space", int_p_sep_by_space);
		ADDNUM("int_n_sep_by_space", int_n_sep_by_space);
		ADDNUM("int_p_sign_posn", int_p_sign_posn);
		ADDNUM("int_n_sign_posn", int_n_sign_posn);
#undef ADDNUM
	}
#undef ADDLC
#define ADDLIST(key, arr) add("LC_TIME", key, list_str(arr, sizeof(arr)/sizeof(*(arr))), 0)
	ADDLIST("ab_day", abdays);
	ADDLIST("abday", abdays);
	ADDLIST("day", days);
	ADDLIST("abmon", abmons);
	ADDLIST("mon", mons);
	ADDLIST("am_pm", am_pm);
#undef ADDLIST
#define ADDLI(key, item) add("LC_TIME", key, nl_langinfo(item), 0)
	ADDLI("t_fmt_ampm", T_FMT_AMPM);
	ADDLI("era", ERA);
	ADDLI("era_d_fmt", ERA_D_FMT);
	ADDLI("era_t_fmt", ERA_T_FMT);
	ADDLI("era_d_t_fmt", ERA_D_T_FMT);
	ADDLI("alt_digits", ALT_DIGITS);
	ADDLI("d_t_fmt", D_T_FMT);
	ADDLI("d_fmt", D_FMT);
	ADDLI("t_fmt", T_FMT);
#undef ADDLI
#define ADDMSG(key, item) add("LC_MESSAGES", key, nl_langinfo(item), 0)
	ADDMSG("yesexpr", YESEXPR);
	ADDMSG("noexpr", NOEXPR);
	ADDMSG("yesstr", YESSTR);
	ADDMSG("nostr", NOSTR);
#undef ADDMSG
	add("LC_CTYPE", "charmap", nl_langinfo(CODESET), 0);
	add("LC_SPECIAL", "categories",
	    "LC_COLLATE LC_CTYPE LC_MESSAGES LC_MONETARY LC_NUMERIC LC_TIME", 0);
}

static void
show(struct kv *k, int sw_categories, int sw_keywords, const char **last_cat)
{
	if (sw_categories && strcmp(*last_cat, k->cat) != 0) {
		*last_cat = k->cat;
		printf("%s\n", k->cat);
	}
	if (sw_keywords)
		printf("%s=", k->name);
	printf("%s\n", k->value);
}

static int
complete(const char *dir, const char *name)
{
	static const char *expected[] = {
		"LC_COLLATE", "LC_CTYPE", "LC_MESSAGES", "LC_NUMERIC", "LC_TIME"
	};
	char path[1024];
	DIR *d;
	struct dirent *de;
	int cnt = 0, i, found = 0;

	snprintf(path, sizeof(path), "%s/%s", dir, name);
	d = opendir(path);
	if (d == NULL)
		return 0;
	while ((de = readdir(d)) != NULL) {
		for (i = 0; i < 5; i++)
			if (strcmp(de->d_name, expected[i]) == 0) {
				cnt++;
				break;
			}
	}
	closedir(d);
	for (i = 0; i < 5; i++)
		found |= strcmp(name, expected[i]) == 0;
	return cnt == 5 || strcmp(name, "C.UTF-8") == 0;
}

static void
list_locales(void)
{
	const char *dir = "/usr/share/locale";
	DIR *d = opendir(dir);
	struct dirent *de;
	int found_c = 0, found_posix = 0;

	if (d == NULL)
		goto builtins;
	while ((de = readdir(d)) != NULL) {
		if (!complete(dir, de->d_name))
			continue;
		printf("%s\n", de->d_name);
		found_c |= strcmp(de->d_name, "C") == 0;
		found_posix |= strcmp(de->d_name, "POSIX") == 0;
	}
	closedir(d);
builtins:
	if (!found_c)
		printf("C\n");
	if (!found_posix)
		printf("POSIX\n");
}

static void
list_codesets(void)
{
	const char *dir = "/usr/share/locale";
	DIR *d = opendir(dir);
	struct dirent *de;
	char seen[64][64];
	int nseen = 0, i;

	if (d == NULL)
		return;
	while ((de = readdir(d)) != NULL) {
		locale_t loc;
		char *cs;

		if (!complete(dir, de->d_name))
			continue;
		loc = newlocale(LC_ALL_MASK, de->d_name, NULL);
		if (loc == NULL)
			continue;
		cs = nl_langinfo_l(CODESET, loc);
		if (cs != NULL && *cs != '\0') {
			for (i = 0; i < nseen; i++)
				if (strcmp(seen[i], cs) == 0)
					break;
			if (i == nseen && nseen < 64) {
				strlcpy(seen[nseen], cs, sizeof(seen[0]));
				printf("%s\n", cs);
				nseen++;
			}
		}
		freelocale(loc);
	}
	closedir(d);
}

static void
usage(const char *argv0)
{
	fprintf(stderr, "usage: %s[-a|-m]\n   or: %s [-cCk] name...\n", argv0, argv0);
}

int
main(int argc, char *argv[])
{
	int sw, all = 0, cats = 0, keys = 0, maps = 0;
	const char *lang;
	const char *last_cat = "";
	int i, j, rc = 0;

	while ((sw = getopt(argc, argv, "ackm")) != -1) {
		switch (sw) {
		case 'a': all = 1; break;
		case 'c': cats = 1; break;
		case 'k': keys = 1; break;
		case 'm': maps = 1; break;
		default: usage(argv[0]); return 1;
		}
	}
	if ((all && maps) || ((all || maps) && (keys || cats))) {
		usage(argv[0]);
		return 1;
	}
	setlocale(LC_ALL, "");

	if (!(all || cats || keys || maps) && argc == optind) {
		lang = getenv("LANG");
		printf("LANG=\"%s\"\n", lang ? lang : "");
#define PRCAT(macro, label) do { \
		const char *_v = setlocale(macro, NULL); \
		printf("%s=\"%s\"\n", label, _v ? _v : ""); \
	} while (0)
		PRCAT(LC_COLLATE, "LC_COLLATE");
		PRCAT(LC_CTYPE, "LC_CTYPE");
		PRCAT(LC_MESSAGES, "LC_MESSAGES");
		PRCAT(LC_MONETARY, "LC_MONETARY");
		PRCAT(LC_NUMERIC, "LC_NUMERIC");
		PRCAT(LC_TIME, "LC_TIME");
#undef PRCAT
		if (getenv("LC_ALL"))
			printf("LC_ALL=\"%s\"\n", setlocale(LC_ALL, NULL));
		else
			printf("LC_ALL=\n");
		return fflush(stdout) == 0 ? 0 : 1;
	}
	if (all) {
		list_locales();
		return fflush(stdout) == 0 ? 0 : 1;
	}
	if (maps) {
		list_codesets();
		return fflush(stdout) == 0 ? 0 : 1;
	}

	init_keywords();
	for (i = optind; i < argc; i++) {
		int matched = 0;
		if (strcmp(argv[i], "LC_ALL") == 0) {
			/* Apple's std::map order: keyword name, ascending. */
			for (j = 0; j < nkws; j++) {
				int best = j, k;
				if (j > 0 && strcmp(kws[j].name, kws[j-1].name) >= 0)
					continue;
				for (k = j + 1; k < nkws; k++)
					if (strcmp(kws[k].name, kws[best].name) < 0)
						best = k;
				if (best != j) {
					struct kv t = kws[j];
					kws[j] = kws[best];
					kws[best] = t;
				}
			}
			for (j = 0; j < nkws; j++)
				show(&kws[j], cats, keys, &last_cat);
			matched = 1;
		}
		if (!matched) {
			for (j = 0; j < nkws; j++) {
				if (strcmp(kws[j].name, argv[i]) == 0) {
					show(&kws[j], cats, keys, &last_cat);
					matched = 1;
					break;
				}
			}
		}
		if (!matched) {
			for (j = 0; j < nkws; j++) {
				if (strcmp(kws[j].cat, argv[i]) == 0) {
					show(&kws[j], cats, keys, &last_cat);
					matched = 1;
				}
			}
		}
		if (!matched) {
			if (strcmp(argv[i], "LC_CTYPE") == 0 ||
			    strcmp(argv[i], "LC_COLLATE") == 0) {
				if (cats)
					printf("%s\n", argv[i]);
			} else {
				fprintf(stderr, "unknown keyword %s\n", argv[i]);
				rc = 1;
			}
		}
	}
	return fflush(stdout) == 0 ? rc : 1;
}
