/* SPDX-License-Identifier: MPL-2.0 */
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/acl.h>
#include <sys/fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <uuid/uuid.h>
#include "C120-probe.h"

static void
text_of(const char *name, acl_t a)
{
	ssize_t lenp = -9;
	char *t = a ? acl_to_text(a, &lenp) : NULL;

	if (!t) {
		line(name, "null");
		return;
	}
	line(name, "[%s] lenp=%ld", esc(t), (long)lenp);
	acl_free(t);
}

static acl_t
make_acl(void)
{
	acl_t a = acl_init(4);
	acl_entry_t e = NULL;
	acl_permset_t ps = NULL;

	if (!a)
		return NULL;
	acl_create_entry(&a, &e);
	acl_set_tag_type(e, ACL_EXTENDED_ALLOW);
	acl_get_permset(e, &ps);
	acl_add_perm(ps, ACL_READ_DATA);
	acl_add_perm(ps, ACL_EXECUTE);
	return a;
}

int
main(int argc, char **argv)
{
	acl_t a, b, c;
	acl_entry_t e, e2, tmp;
	acl_permset_t ps;
	acl_tag_t tag;
	uid_t uid;
	void *q;
	int r, i;

	line("acl.init0_nonnull", "%d", acl_init(0) != NULL);
	line("acl.initneg_nonnull", "%d", acl_init(-1) != NULL);
	line("acl.init1000_nonnull", "%d", acl_init(1000) != NULL);

	a = acl_init(3);
	line("acl.init3_nonnull", "%d", a != NULL);
	e = NULL;
	line("acl.create", "%d entry=%d", acl_create_entry(&a, &e), e != NULL);
	tag = 99;
	line("acl.gettag0", "%d tag=%d", acl_get_tag_type(e, &tag), (int)tag);
	line("acl.settag_allow", "%d", acl_set_tag_type(e, ACL_EXTENDED_ALLOW));
	tag = 99;
	acl_get_tag_type(e, &tag);
	line("acl.tag_allow", "%d", (int)tag);
	line("acl.settag_bogus", "%d", acl_set_tag_type(e, (acl_tag_t)77));
	tag = 99;
	acl_get_tag_type(e, &tag);
	line("acl.tag_after_bogus", "%d", (int)tag);
	line("acl.settag_deny", "%d", acl_set_tag_type(e, ACL_EXTENDED_DENY));
	tag = 99;
	acl_get_tag_type(e, &tag);
	line("acl.tag_deny", "%d", (int)tag);
	acl_set_tag_type(e, ACL_EXTENDED_ALLOW);

	ps = NULL;
	line("acl.getpermset", "%d nonnull=%d", acl_get_permset(e, &ps), ps != NULL);
	line("acl.addperm_read", "%d", acl_add_perm(ps, ACL_READ_DATA));
	line("acl.addperm_write", "%d", acl_add_perm(ps, ACL_WRITE_DATA));
	errno = 0;
	r = acl_add_perm(ps, (acl_perm_t)0x80000000);
	line("acl.addperm_bogus", "%d errno=%d", r, errno);
	line("acl.perms_rwx", "%d%d%d", acl_get_perm_np(ps, ACL_READ_DATA),
	    acl_get_perm_np(ps, ACL_WRITE_DATA), acl_get_perm_np(ps, ACL_EXECUTE));
	{
		acl_permset_mask_t m = 0;
		line("acl.getmask", "%d mask=%llx",
		    acl_get_permset_mask_np(e, &m), (unsigned long long)m);
	}
	line("acl.delperm_write", "%d", acl_delete_perm(ps, ACL_WRITE_DATA));
	line("acl.perm_write_after", "%d", acl_get_perm_np(ps, ACL_WRITE_DATA));
	line("acl.setmask6", "%d", acl_set_permset_mask_np(e, 6));
	{
		acl_permset_mask_t m = 0;
		acl_get_permset_mask_np(e, &m);
		line("acl.mask6", "%llx", (unsigned long long)m);
		line("acl.mask6_perms", "%d%d%d%d", acl_get_perm_np(ps, ACL_READ_DATA),
		    acl_get_perm_np(ps, ACL_WRITE_DATA), acl_get_perm_np(ps, ACL_EXECUTE),
		    acl_get_perm_np(ps, ACL_DELETE));
	}
	{
		acl_permset_mask_t mx = 0;
		line("acl.maxmask", "%d mask=%llx", acl_maximal_permset_mask_np(&mx),
		    (unsigned long long)mx);
	}
	line("acl.clearperms", "%d", acl_clear_perms(ps));
	line("acl.perms_after_clear", "%d%d", acl_get_perm_np(ps, ACL_READ_DATA),
	    acl_get_perm_np(ps, ACL_WRITE_DATA));
	line("acl.setpermset", "%d", acl_set_permset(e, ps));
	text_of("acl.text_allow_noperm", a);
	line("acl.size_1entry", "%ld", (long)acl_size(a));
	line("acl.valid", "%d", acl_valid(a));

	/* qualifier (never acl_to_text with a qualifier: host uuid varies) */
	uid = 501;
	line("acl.setqual", "%d", acl_set_qualifier(e, &uid));
	q = acl_get_qualifier(e);
	line("acl.getqual", "%d", q ? (int)*(uid_t *)q : -1);

	/* flags on the entry */
	{
		acl_flagset_t fs = NULL;
		line("acl.getflagset", "%d nonnull=%d",
		    acl_get_flagset_np(e, &fs), fs != NULL);
		line("acl.flag_noinherit0", "%d", acl_get_flag_np(fs, ACL_FLAG_NO_INHERIT));
		line("acl.addflag_noinherit", "%d",
		    acl_add_flag_np(fs, ACL_FLAG_NO_INHERIT));
		line("acl.flag_noinherit1", "%d", acl_get_flag_np(fs, ACL_FLAG_NO_INHERIT));
		line("acl.flag_fileinherit0", "%d",
		    acl_get_flag_np(fs, ACL_ENTRY_FILE_INHERIT));
		line("acl.addflag_bogus", "%d",
		    acl_add_flag_np(fs, (acl_flag_t)0x40000000));
		line("acl.getflag_bogus", "%d",
		    acl_get_flag_np(fs, (acl_flag_t)0x40000000));
		line("acl.delflag", "%d", acl_delete_flag_np(fs, ACL_FLAG_NO_INHERIT));
		line("acl.flag_after_del", "%d",
		    acl_get_flag_np(fs, ACL_FLAG_NO_INHERIT));
		line("acl.clearflags", "%d", acl_clear_flags_np(fs));
		line("acl.setflagset", "%d", acl_set_flagset_np(e, fs));
	}

	/* iteration, copy entry, delete entry */
	e2 = NULL;
	line("acl.create2", "%d", acl_create_entry(&a, &e2));
	line("acl.copy_entry", "%d", acl_copy_entry(e2, e));
	tag = 99;
	acl_get_tag_type(e2, &tag);
	line("acl.copy_entry_tag", "%d", (int)tag);
	line("acl.copy_entry_nullsrc", "%d", acl_copy_entry(e2, NULL));
	line("acl.size_2entry", "%ld", (long)acl_size(a));
	tmp = NULL;
	line("acl.get_first", "%d is_e=%d", acl_get_entry(a, ACL_FIRST_ENTRY, &tmp),
	    tmp == e);
	tmp = NULL;
	line("acl.get_last", "%d is_e2=%d", acl_get_entry(a, ACL_LAST_ENTRY, &tmp),
	    tmp == e2);
	line("acl.delete_entry", "%d", acl_delete_entry(a, e));
	line("acl.size_after_delete", "%ld", (long)acl_size(a));
	line("acl.valid_after_delete", "%d", acl_valid(a));
	acl_free(a);

	/* create_entry_np index must equal current count */
	for (i = -1; i <= 3; i++) {
		acl_t x = acl_init(3);
		acl_entry_t ee = NULL;
		char nm[64];
		errno = 0;
		r = acl_create_entry_np(&x, &ee, i);
		snprintf(nm, sizeof(nm), "acl.create_np.idx%d", i);
		line(nm, "%d entry=%d errno=%d size=%ld", r, ee != NULL, errno,
		    (long)acl_size(x));
		acl_free(x);
	}
	{
		acl_t x = acl_init(1);
		acl_entry_t e1 = NULL, e3 = NULL, e4 = NULL;
		line("acl.seq0", "%d", acl_create_entry_np(&x, &e1, 0));
		line("acl.seq1", "%d entry=%d size=%ld",
		    acl_create_entry_np(&x, &e3, 1), e3 != NULL, (long)acl_size(x));
		line("acl.seq2", "%d size=%ld valid=%d",
		    acl_create_entry_np(&x, &e4, 2), (long)acl_size(x), acl_valid(x));
		text_of("acl.seq_text", x);
		acl_free(x);
	}

	/* null / bogus operands */
	line("acl.size_null", "%ld", (long)acl_size(NULL));
	line("acl.valid_null", "%d", acl_valid(NULL));
	text_of("acl.text_null", NULL);
	line("acl.fromtext_null", "%d", acl_from_text(NULL) == NULL);
	line("acl.fromtext_empty", "%d", acl_from_text("") == NULL);
	line("acl.fromtext_bogus", "%d", acl_from_text("bogus: acl") == NULL);
	line("acl.fromtext_groupword", "%d",
	    acl_from_text("group allow read") == NULL);
	{ acl_t na = NULL; line("acl.calc_mask_null", "%d", acl_calc_mask(&na)); }
	errno = 0;
	r = acl_delete_def_file("/tmp");
	line("acl.delete_def_tmp", "%d errno=%d", r, errno);
	errno = 0;
	r = acl_delete_def_file("/tmp/c120nope999");
	line("acl.delete_def_missing", "%d errno=%d", r, errno);

	/* dup + text roundtrip (no qualifier -> deterministic zeros) */
	b = make_acl();
	text_of("acl.make_text", b);
	c = acl_dup(b);
	line("acl.dup_nonnull", "%d", c != NULL);
	text_of("acl.dup_text", c);
	{
		char *t1 = acl_to_text(b, NULL);
		acl_t d = t1 ? acl_from_text(t1) : NULL;
		line("acl.roundtrip_nonnull", "%d", d != NULL);
		text_of("acl.roundtrip_text", d);
		if (d)
			acl_free(d);
		acl_free(t1);
	}
	acl_free(b);
	acl_free(c);

	/* copy_ext / copy_int (external + native) */
	{
		acl_t x = make_acl();
		unsigned char buf[256];
		acl_t y;
		ssize_t sz;

		memset(buf, 0, sizeof(buf));
		sz = acl_copy_ext(buf, x, sizeof(buf));
		line("acl.copy_ext_ret", "%ld", (long)sz);
		line_hex("acl.copy_ext_bytes", buf, sz > 0 ? (size_t)sz : 0);
		line("acl.copy_ext_tiny4", "%ld", (long)acl_copy_ext(buf, x, 4));
		line("acl.copy_ext_zero", "%ld", (long)acl_copy_ext(buf, x, 0));
		line("acl.copy_ext_nullbuf", "%ld", (long)acl_copy_ext(NULL, x, 16));
		y = acl_copy_int(buf);
		line("acl.copy_int_nonnull", "%d", y != NULL);
		text_of("acl.copy_int_text", y);
		if (y)
			acl_free(y);
		memset(buf, 0, sizeof(buf));
		sz = acl_copy_ext_native(buf, x, sizeof(buf));
		line("acl.copy_ext_native_ret", "%ld", (long)sz);
		y = acl_copy_int_native(buf);
		line("acl.copy_int_native_nonnull", "%d", y != NULL);
		text_of("acl.copy_int_native_text", y);
		if (y)
			acl_free(y);
		/* acl_copy_int(NULL) segfaults on host: not probed */
		acl_free(x);
	}

	/* file/link/fd ACL ops on missing paths + bogus type (deterministic) */
	{
		acl_t x = make_acl();
		errno = 0;
		line("acl.get_file_missing", "%d errno=%d",
		    acl_get_file("/tmp/c120nope999", ACL_TYPE_EXTENDED) == NULL, errno);
		errno = 0;
		line("acl.get_file_bogustype", "%d errno=%d",
		    acl_get_file("/tmp", (acl_type_t)99) == NULL, errno);
		errno = 0;
		line("acl.set_file_missing", "%d errno=%d",
		    acl_set_file("/tmp/c120nope999", ACL_TYPE_EXTENDED, x), errno);
		errno = 0;
		line("acl.get_link_missing", "%d errno=%d",
		    acl_get_link_np("/tmp/c120nope999", ACL_TYPE_EXTENDED) == NULL, errno);
		errno = 0;
		line("acl.set_link_missing", "%d errno=%d",
		    acl_set_link_np("/tmp/c120nope999", ACL_TYPE_EXTENDED, x), errno);
		errno = 0;
		line("acl.valid_file_missing", "%d errno=%d",
		    acl_valid_file_np("/tmp/c120nope999", ACL_TYPE_EXTENDED, x), errno);
		errno = 0;
		line("acl.valid_fd_bad", "%d errno=%d",
		    acl_valid_fd_np(-1, ACL_TYPE_EXTENDED, x), errno);
		errno = 0;
		line("acl.get_fd_bad", "%d errno=%d",
		    acl_get_fd_np(-1, ACL_TYPE_EXTENDED) == NULL, errno);
		errno = 0;
		line("acl.set_fd_bad", "%d errno=%d",
		    acl_set_fd_np(-1, x, ACL_TYPE_EXTENDED), errno);
		acl_free(x);
	}
	/* filesec properties */
	{
		filesec_t fs = filesec_init();
		mode_t mm = 0644, gm = 0;
		uid_t uu = getuid(), gu = 0;
		gid_t gg = getgid(), ggd = 0;
		uuid_t u1, u2;
		int valid = -1;

		line("filesec.init_nonnull", "%d", fs != NULL);
		line("filesec.get_mode_unset", "%d errno=%d",
		    filesec_get_property(fs, FILESEC_MODE, &gm), errno);
		line("filesec.query_mode_unset", "%d valid=%d",
		    filesec_query_property(fs, FILESEC_MODE, &valid), valid);
		line("filesec.set_mode", "%d",
		    filesec_set_property(fs, FILESEC_MODE, &mm));
		line("filesec.query_mode_set", "%d valid=%d",
		    filesec_query_property(fs, FILESEC_MODE, &valid), valid);
		line("filesec.get_mode", "%d mode=%o",
		    filesec_get_property(fs, FILESEC_MODE, &gm), gm);
		line("filesec.set_owner", "%d",
		    filesec_set_property(fs, FILESEC_OWNER, &uu));
		line("filesec.get_owner", "%d eq=%d",
		    filesec_get_property(fs, FILESEC_OWNER, &gu), gu == uu);
		line("filesec.set_group", "%d",
		    filesec_set_property(fs, FILESEC_GROUP, &gg));
		line("filesec.get_group", "%d eq=%d",
		    filesec_get_property(fs, FILESEC_GROUP, &ggd), ggd == gg);
		memset(u1, 0x3c, sizeof(u1));
		line("filesec.set_uuid", "%d",
		    filesec_set_property(fs, FILESEC_UUID, u1));
		memset(u2, 0, sizeof(u2));
		line("filesec.get_uuid", "%d eq=%d",
		    filesec_get_property(fs, FILESEC_UUID, u2),
		    memcmp(u1, u2, sizeof(u1)) == 0);
		line("filesec.set_grpuuid", "%d",
		    filesec_set_property(fs, FILESEC_GRPUUID, u1));
		memset(u2, 0, sizeof(u2));
		line("filesec.get_grpuuid", "%d eq=%d",
		    filesec_get_property(fs, FILESEC_GRPUUID, u2),
		    memcmp(u1, u2, sizeof(u1)) == 0);
		errno = 0;
		line("filesec.get_bogusprop", "%d errno=%d",
		    filesec_get_property(fs, (filesec_property_t)77, &gm), errno);
		errno = 0;
		line("filesec.set_bogusprop", "%d errno=%d",
		    filesec_set_property(fs, (filesec_property_t)77, &mm), errno);
		errno = 0;
		line("filesec.query_bogusprop", "%d errno=%d",
		    filesec_query_property(fs, (filesec_property_t)77, &valid), errno);
		line("filesec.unset_mode", "%d",
		    filesec_unset_property(fs, FILESEC_MODE));
		errno = 0;
		line("filesec.get_mode_after_unset", "%d errno=%d",
		    filesec_get_property(fs, FILESEC_MODE, &gm), errno);
		{
			filesec_t dup = filesec_dup(fs);
			uid_t du = 0;
			line("filesec.dup_nonnull", "%d", dup != NULL);
			line("filesec.dup_owner", "%d eq=%d",
			    dup ? filesec_get_property(dup, FILESEC_OWNER, &du) : -9,
			    du == uu);
			if (dup)
				filesec_free(dup);
		}
		/* ACL property roundtrip + REMOVE_ACL sentinel */
		{
			acl_t x = make_acl();
			acl_t got = NULL;
			size_t asz = 0;
			line("filesec.set_acl", "%d",
			    filesec_set_property(fs, FILESEC_ACL, &x));
			line("filesec.get_acl", "%d nonnull=%d",
			    filesec_get_property(fs, FILESEC_ACL, &got), got != NULL);
			text_of("filesec.acl_text", got);
			if (got)
				acl_free(got);
			line("filesec.get_acl_allocsize", "%d size_eq=%d",
			    filesec_get_property(fs, FILESEC_ACL_ALLOCSIZE, &asz),
			    asz == (size_t)acl_size(x));
			acl_free(x);
			line("filesec.set_acl_remove", "%d",
			    filesec_set_property(fs, FILESEC_ACL, _FILESEC_REMOVE_ACL));
			got = NULL;
			line("filesec.get_acl_removed", "%d is_sentinel=%d",
			    filesec_get_property(fs, FILESEC_ACL, &got), got == (acl_t)1);
			line("filesec.unset_acl", "%d",
			    filesec_unset_property(fs, FILESEC_ACL));
		}
		filesec_free(fs);
	}

	/* statx_np family + x_np creators driven by filesec MODE */
	{
		char tmpl[] = "/tmp/c120sxXXXXXX";
		int fd = mkstemp(tmpl);
		struct stat st;
		filesec_t out = filesec_init();

		line("statx.mkstemp_ok", "%d", fd >= 0);
		line("statx.statx", "%d", statx_np(tmpl, &st, out));
		line("statx.mode", "%o", st.st_mode & 07777);
		{
			mode_t om = 0;
			line("statx.out_mode", "%d full=%o",
			    filesec_get_property(out, FILESEC_MODE, &om), om);
		}
		line("statx.fstatx", "%d", fstatx_np(fd, &st, out));
		line("statx.fstatx_mode", "%o", st.st_mode & 07777);
		line("statx.lstatx", "%d", lstatx_np(tmpl, &st, out));
		line("statx.nullfs", "%d", statx_np(tmpl, &st, NULL));
		errno = 0;
		line("statx.missing", "%d errno=%d",
		    statx_np("/tmp/c120nope999", &st, out), errno);
		filesec_free(out);
		close(fd);
		unlink(tmpl);
	}
	{
		char dirp[256], fifop[256];
		struct stat st;
		filesec_t fs = filesec_init();
		mode_t mm = 0755;
		snprintf(dirp, sizeof(dirp), "/tmp/c120xdir-%ld", (long)getpid());
		snprintf(fifop, sizeof(fifop), "/tmp/c120xfifo-%ld", (long)getpid());
		filesec_set_property(fs, FILESEC_MODE, &mm);
		line("xnp.mkdirx", "%d", mkdirx_np(dirp, fs));
		line("xnp.mkdirx_mode", "%d", stat(dirp, &st) == 0 &&
		    (st.st_mode & 07777) == 0755 && S_ISDIR(st.st_mode));
		mm = 0640;
		filesec_set_property(fs, FILESEC_MODE, &mm);
		line("xnp.mkfifox", "%d", mkfifox_np(fifop, fs));
		line("xnp.mkfifox_mode", "%d", stat(fifop, &st) == 0 &&
		    (st.st_mode & 07777) == 0640 && S_ISFIFO(st.st_mode));
		mm = 04755;
		filesec_set_property(fs, FILESEC_MODE, &mm);
		line("xnp.chmodx", "%d", chmodx_np(dirp, fs));
		line("xnp.chmodx_mode", "%o", stat(dirp, &st) == 0 ? st.st_mode & 07777 : 0);
		line("xnp.fchmodx", "%d", fchmodx_np(open(dirp, O_RDONLY), fs));
		line("xnp.fchmodx_mode", "%o", stat(dirp, &st) == 0 ? st.st_mode & 07777 : 0);
		filesec_free(fs);
		unlink(fifop);
		rmdir(dirp);
	}
	{
		filesec_t fs = filesec_init();
		mode_t mm = 0027, cur;
		umask(0022);
		filesec_set_property(fs, FILESEC_MODE, &mm);
		line("umaskx.old", "%o", umaskx_np(fs));
		cur = umask(0);
		line("umaskx.now", "%o", cur);
		umask(0022);
		line("umaskx.null_old", "%o", umaskx_np(NULL));
		cur = umask(0);
		line("umaskx.null_now", "%o", cur);
		umask(0022);
		filesec_free(fs);
	}

	(void)b;
	return c120_finish(argc, argv, "C120AP");
}
