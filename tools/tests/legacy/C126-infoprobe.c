/*
 * C126: libsystem_info breadth 5 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Pins the full SDK export inventory (libsystem_info.tbd, 431 symbols, dlsym
 * presence), passwd/group by-uuid entry points, membership calls (both sides
 * answer EIO without opendirectoryd), compatibility-uuid translation
 * round-trips, getgrouplist structure, service/protocol enumeration over the
 * shipped data files, ethers misses and loopback ifaddrs facts.  No DNS, no
 * live-id database values, no interface totals.
 *
 * Each line is "ID key=value ..."; --check compares them byte for byte with
 * the host golden.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/param.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/ethernet.h>
#include <ifaddrs.h>
#include <dlfcn.h>
#include <errno.h>
#include <grp.h>
#include <membership.h>
#include <netdb.h>
#include <pwd.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <uuid/uuid.h>

/* membershipPriv.h entries (not in the public header). */
#define ID_TYPE_UID_OR_GID 30
extern int mbr_identifier_translate(int, const void *, size_t, int, void **, int *);
extern int mbr_check_membership_ext(int, const void *, size_t, int, const void *, int, int *);
extern int mbr_check_membership_by_id(uuid_t, gid_t, int *);
extern int mbr_check_membership_refresh(const uuid_t, uuid_t, int *);

static char **lines;
static size_t nlines, alines;

static void
emit(const char *fmt, ...)
{
	va_list ap;
	char *s = NULL;

	va_start(ap, fmt);
	if (vasprintf(&s, fmt, ap) < 0) s = NULL;
	va_end(ap);
	if (s == NULL) {
		fprintf(stderr, "C126: out of memory\n");
		exit(2);
	}
	if (nlines == alines) {
		alines = alines ? alines * 2 : 128;
		lines = realloc(lines, alines * sizeof(*lines));
		if (lines == NULL) exit(2);
	}
	lines[nlines++] = s;
}

/* Every symbol the host SDK's libsystem_info.tbd exports, sorted. */
static const char *const exports[] = {
	"LI_get_thread_item",
	"LI_get_thread_list",
	"LI_ils_create",
	"LI_set_thread_item",
	"LI_set_thread_list",
	"__dn_skipname",
	"_authenticate",
	"_ds_running",
	"_gai_nat64_can_v4_address_be_synthesized",
	"_gai_serv_to_port",
	"_gai_simple",
	"_getaddrinfo_interface_async_call",
	"_getlong",
	"_getnameinfo_interface_async_call",
	"_getshort",
	"_null_auth",
	"_res",
	"_seterr_reply",
	"_si_disable_opendirectory",
	"_yp_dobind",
	"alias_endent",
	"alias_getbyname",
	"alias_getent",
	"alias_setent",
	"authnone_create",
	"authunix_create",
	"authunix_create_default",
	"bindresvport",
	"bindresvport_sa",
	"bootparams_endent",
	"bootparams_getbyname",
	"bootparams_getent",
	"bootparams_setent",
	"clnt_broadcast",
	"clnt_create",
	"clnt_pcreateerror",
	"clnt_perrno",
	"clnt_perror",
	"clnt_spcreateerror",
	"clnt_sperrno",
	"clnt_sperror",
	"clntraw_create",
	"clnttcp_create",
	"clntudp_bufcreate",
	"clntudp_create",
	"configuration_profile_copy_property_list",
	"configuration_profile_create_notification_key",
	"dn_expand",
	"endfsent",
	"endgrent",
	"endhostent",
	"endnetent",
	"endnetgrent",
	"endprotoent",
	"endpwent",
	"endrpcent",
	"endservent",
	"ether_aton",
	"ether_hostton",
	"ether_line",
	"ether_ntoa",
	"ether_ntohost",
	"freeaddrinfo",
	"freehostent",
	"freeifaddrs",
	"freeifmaddrs",
	"gL1CacheEnabled",
	"gai_strerror",
	"getaddrinfo",
	"getaddrinfo_async_cancel",
	"getaddrinfo_async_handle_reply",
	"getaddrinfo_async_receive",
	"getaddrinfo_async_send",
	"getaddrinfo_async_start",
	"getdomainname",
	"getfsent",
	"getfsfile",
	"getfsspec",
	"getgrent",
	"getgrgid",
	"getgrgid_r",
	"getgrnam",
	"getgrnam_r",
	"getgroupcount",
	"getgrouplist",
	"getgrouplist_2",
	"getgruuid",
	"getgruuid_r",
	"gethostbyaddr",
	"gethostbyaddr_async_cancel",
	"gethostbyaddr_async_handleReply",
	"gethostbyaddr_async_start",
	"gethostbyname",
	"gethostbyname2",
	"gethostbyname_async_cancel",
	"gethostbyname_async_handleReply",
	"gethostbyname_async_start",
	"gethostent",
	"getifaddrs",
	"getifmaddrs",
	"getipnodebyaddr",
	"getipnodebyname",
	"getnameinfo",
	"getnameinfo_async_cancel",
	"getnameinfo_async_handle_reply",
	"getnameinfo_async_send",
	"getnameinfo_async_start",
	"getnetbyaddr",
	"getnetbyname",
	"getnetent",
	"getnetgrent",
	"getprotobyname",
	"getprotobynumber",
	"getprotoent",
	"getpwent",
	"getpwnam",
	"getpwnam_r",
	"getpwuid",
	"getpwuid_r",
	"getpwuuid",
	"getpwuuid_r",
	"getrpcbyname",
	"getrpcbynumber",
	"getrpcent",
	"getrpcport",
	"getservbyname",
	"getservbyport",
	"getservent",
	"group_from_gid",
	"h_errno",
	"herror",
	"hstrerror",
	"htonl",
	"htons",
	"if_freenameindex",
	"if_indextoname",
	"if_nameindex",
	"if_nametoindex",
	"in6addr_any",
	"in6addr_linklocal_allnodes",
	"in6addr_linklocal_allrouters",
	"in6addr_linklocal_allv2routers",
	"in6addr_loopback",
	"in6addr_nodelocal_allnodes",
	"inet6_opt_append",
	"inet6_opt_find",
	"inet6_opt_finish",
	"inet6_opt_get_val",
	"inet6_opt_init",
	"inet6_opt_next",
	"inet6_opt_set_val",
	"inet6_option_alloc",
	"inet6_option_append",
	"inet6_option_find",
	"inet6_option_init",
	"inet6_option_next",
	"inet6_option_space",
	"inet6_rth_add",
	"inet6_rth_getaddr",
	"inet6_rth_init",
	"inet6_rth_reverse",
	"inet6_rth_segments",
	"inet6_rth_space",
	"inet6_rthdr_add",
	"inet6_rthdr_getaddr",
	"inet6_rthdr_getflags",
	"inet6_rthdr_init",
	"inet6_rthdr_lasthop",
	"inet6_rthdr_segments",
	"inet6_rthdr_space",
	"initgroups",
	"innetgr",
	"iruserok",
	"iruserok_sa",
	"kvarray_free",
	"kvbuf_add_dict",
	"kvbuf_add_key",
	"kvbuf_add_val",
	"kvbuf_add_val_len",
	"kvbuf_append_kvbuf",
	"kvbuf_decode",
	"kvbuf_free",
	"kvbuf_get_len",
	"kvbuf_init",
	"kvbuf_init_zone",
	"kvbuf_make_nonpurgeable",
	"kvbuf_make_purgeable",
	"kvbuf_new",
	"kvbuf_new_zone",
	"kvbuf_next_dict",
	"kvbuf_next_key",
	"kvbuf_next_val",
	"kvbuf_next_val_len",
	"kvbuf_query",
	"kvbuf_query_key_int",
	"kvbuf_query_key_uint",
	"kvbuf_query_key_val",
	"kvbuf_reset",
	"lookup_close_connections",
	"mbr_check_membership",
	"mbr_check_membership_by_id",
	"mbr_check_membership_ext",
	"mbr_check_membership_refresh",
	"mbr_check_service_membership",
	"mbr_close_connections",
	"mbr_gid_to_uuid",
	"mbr_group_name_to_uuid",
	"mbr_identifier_to_uuid",
	"mbr_identifier_translate",
	"mbr_reset_cache",
	"mbr_set_identifier_ttl",
	"mbr_sid_to_string",
	"mbr_sid_to_uuid",
	"mbr_string_to_sid",
	"mbr_string_to_uuid",
	"mbr_uid_to_uuid",
	"mbr_user_name_to_uuid",
	"mbr_uuid_to_id",
	"mbr_uuid_to_sid",
	"mbr_uuid_to_sid_type",
	"mbr_uuid_to_string",
	"ntohl",
	"ntohs",
	"pmap_getmaps",
	"pmap_getport",
	"pmap_rmtcall",
	"pmap_set",
	"pmap_unset",
	"prdb_end",
	"prdb_get",
	"prdb_getbyname",
	"prdb_set",
	"rcmd",
	"rcmd_af",
	"res_init",
	"res_query",
	"res_search",
	"rpc_createerr",
	"rresvport",
	"rresvport_af",
	"ruserok",
	"setdomainname",
	"setfsent",
	"setgrent",
	"setgroupent",
	"sethostent",
	"setnetent",
	"setnetgrent",
	"setpassent",
	"setprotoent",
	"setpwent",
	"setrpcent",
	"setservent",
	"si_addrinfo",
	"si_addrinfo_list",
	"si_addrinfo_list_from_hostent",
	"si_addrinfo_v4",
	"si_addrinfo_v4_mapped",
	"si_addrinfo_v6",
	"si_alias_all",
	"si_alias_byname",
	"si_async_call",
	"si_async_cancel",
	"si_async_handle_reply",
	"si_destination_compare",
	"si_destination_compare_no_dependencies",
	"si_fs_all",
	"si_fs_byfile",
	"si_fs_byspec",
	"si_group_all",
	"si_group_bygid",
	"si_group_byname",
	"si_group_byuuid",
	"si_grouplist",
	"si_host_all",
	"si_host_byaddr",
	"si_host_byname",
	"si_in_netgroup",
	"si_ipnode_byname",
	"si_item_call",
	"si_item_is_valid",
	"si_item_match",
	"si_item_release",
	"si_item_retain",
	"si_list_add",
	"si_list_call",
	"si_list_concat",
	"si_list_next",
	"si_list_release",
	"si_list_reset",
	"si_list_retain",
	"si_mac_all",
	"si_mac_bymac",
	"si_mac_byname",
	"si_module_allows_caching",
	"si_module_name",
	"si_module_release",
	"si_module_retain",
	"si_module_vers",
	"si_module_with_name",
	"si_nameinfo",
	"si_netgroup_byname",
	"si_network_all",
	"si_network_byaddr",
	"si_network_byname",
	"si_protocol_all",
	"si_protocol_byname",
	"si_protocol_bynumber",
	"si_rpc_all",
	"si_rpc_byname",
	"si_rpc_bynumber",
	"si_search",
	"si_search_module_set_flags",
	"si_service_all",
	"si_service_byname",
	"si_service_byport",
	"si_set_nat64_v4_requires_synthesis",
	"si_set_nat64_v4_synthesize",
	"si_set_path_check",
	"si_srv_byname",
	"si_standardize_mac_address",
	"si_user_all",
	"si_user_byname",
	"si_user_byuid",
	"si_user_byuuid",
	"si_wants_addrinfo",
	"svc_fdset",
	"svc_getreq",
	"svc_getreqset",
	"svc_register",
	"svc_run",
	"svc_sendreply",
	"svc_unregister",
	"svcerr_auth",
	"svcerr_decode",
	"svcerr_noproc",
	"svcerr_noprog",
	"svcerr_progvers",
	"svcerr_systemerr",
	"svcerr_weakauth",
	"svcfd_create",
	"svcraw_create",
	"svctcp_create",
	"svcudp_bufcreate",
	"svcudp_create",
	"user_from_uid",
	"xdr_array",
	"xdr_authunix_parms",
	"xdr_bool",
	"xdr_bytes",
	"xdr_callhdr",
	"xdr_callmsg",
	"xdr_char",
	"xdr_des_block",
	"xdr_domainname",
	"xdr_double",
	"xdr_enum",
	"xdr_float",
	"xdr_free",
	"xdr_hyper",
	"xdr_int",
	"xdr_int16_t",
	"xdr_int32_t",
	"xdr_int64_t",
	"xdr_keydat",
	"xdr_long",
	"xdr_longlong_t",
	"xdr_mapname",
	"xdr_netobj",
	"xdr_opaque",
	"xdr_peername",
	"xdr_pmap",
	"xdr_pmaplist",
	"xdr_pointer",
	"xdr_reference",
	"xdr_replymsg",
	"xdr_rmtcall_args",
	"xdr_rmtcallres",
	"xdr_short",
	"xdr_string",
	"xdr_u_char",
	"xdr_u_hyper",
	"xdr_u_int",
	"xdr_u_int16_t",
	"xdr_u_int32_t",
	"xdr_u_int64_t",
	"xdr_u_long",
	"xdr_u_longlong_t",
	"xdr_u_short",
	"xdr_union",
	"xdr_valdat",
	"xdr_vector",
	"xdr_void",
	"xdr_wrapstring",
	"xdr_x_passwd",
	"xdr_ypbind_binding",
	"xdr_ypbind_resp",
	"xdr_ypbind_resptype",
	"xdr_ypbind_setdom",
	"xdr_ypmaplist",
	"xdr_yppasswd",
	"xdr_ypreq_key",
	"xdr_ypreq_nokey",
	"xdr_ypresp_all",
	"xdr_ypresp_all_seq",
	"xdr_ypresp_key_val",
	"xdr_ypresp_maplist",
	"xdr_ypresp_master",
	"xdr_ypresp_order",
	"xdr_ypresp_val",
	"xdr_ypstat",
	"xdrmem_create",
	"xdrrec_create",
	"xdrrec_endofrecord",
	"xdrrec_eof",
	"xdrrec_skiprecord",
	"xdrstdio_create",
	"xprt_register",
	"xprt_unregister",
	"yp_all",
	"yp_bind",
	"yp_first",
	"yp_get_default_domain",
	"yp_maplist",
	"yp_master",
	"yp_match",
	"yp_next",
	"yp_order",
	"yp_unbind",
	"yperr_string",
	"ypprot_err",
};

int
main(int argc, char **argv)
{
	uuid_t u0, g0, z, cu;
	char buf[1024];
	int rc, m, rt;
	id_t rid;
	uint32_t xid;
	void *res;

	for (size_t i = 0; i < sizeof(exports) / sizeof(exports[0]); i++)
		emit("X %s present=%d", exports[i], dlsym(RTLD_DEFAULT, exports[i]) != NULL);

	/* P: passwd/group by uuid.  Neither side has a byuuid provider. */
	mbr_uid_to_uuid(0, u0);
	mbr_gid_to_uuid(0, g0);
	memset(z, 0, sizeof(z));
	emit("P getpwuuid_uid0 nonnull=%d", getpwuuid(u0) != NULL);
	emit("P getpwuuid_zero nonnull=%d", getpwuuid(z) != NULL);
	emit("P getgruuid_gid0 nonnull=%d", getgruuid(g0) != NULL);
	emit("P getgruuid_zero nonnull=%d", getgruuid(z) != NULL);
	struct passwd pwb;
	struct passwd *pr = (void *)1;
	rc = getpwuuid_r(u0, &pwb, buf, sizeof(buf), &pr);
	emit("P getpwuuid_r_uid0 rc=%d nonnull=%d", rc, pr != NULL);
	pr = (void *)1;
	rc = getpwuuid_r(u0, NULL, buf, sizeof(buf), &pr);
	emit("P getpwuuid_r_pwNULL rc=%d", rc);
	pr = (void *)1;
	rc = getpwuuid_r(u0, &pwb, NULL, sizeof(buf), &pr);
	emit("P getpwuuid_r_bufNULL rc=%d", rc);
	pr = (void *)1;
	rc = getpwuuid_r(u0, &pwb, buf, 0, &pr);
	emit("P getpwuuid_r_size0 rc=%d", rc);
	struct group grb;
	struct group *grr = (void *)1;
	rc = getgruuid_r(g0, &grb, buf, sizeof(buf), &grr);
	emit("P getgruuid_r_gid0 rc=%d nonnull=%d", rc, grr != NULL);

	/* B: membership.  Without opendirectoryd both sides answer EIO and
	 * leave ismember untouched (the service call zeroes it on the host). */
	m = -1;
	rc = mbr_check_membership(u0, g0, &m);
	emit("B check_membership rc=%d m=%d", rc, m);
	m = -1;
	rc = mbr_check_membership_refresh(u0, g0, &m);
	emit("B check_membership_refresh rc=%d m=%d", rc, m);
	m = -1;
	rc = mbr_check_membership_by_id(u0, 0, &m);
	emit("B check_membership_by_id rc=%d m=%d", rc, m);
	uid_t zu = 0;
	gid_t zg = 0;
	m = -1;
	rc = mbr_check_membership_ext(ID_TYPE_UID, &zu, sizeof(zu), ID_TYPE_GID, &zg, 0, &m);
	emit("B check_membership_ext_uid_gid rc=%d m=%d", rc, m);
	m = -1;
	rc = mbr_check_membership_ext(ID_TYPE_UID, &zu, sizeof(zu), ID_TYPE_GROUPNAME, "wheel", 0, &m);
	emit("B check_membership_ext_uid_gname rc=%d m=%d", rc, m);
	m = -1;
	rc = mbr_check_membership_ext(99, &zu, sizeof(zu), ID_TYPE_GID, &zg, 0, &m);
	emit("B check_membership_ext_badtype rc=%d m=%d", rc, m);
	m = -1;
	rc = mbr_check_service_membership(u0, "com.apple.filesystems.afpfs", &m);
	emit("B check_service_membership rc=%d", rc);

	/* T: compatibility-uuid translation round-trips (prefix from id 0). */
	memcpy(cu, u0, sizeof(cu));
	xid = htonl(12345);
	memcpy(cu + sizeof(cu) - sizeof(xid), &xid, sizeof(xid));
	rid = -1;
	rt = -1;
	rc = mbr_uuid_to_id(cu, &rid, &rt);
	emit("T uuid_user_12345 rc=%d id=%d type=%d", rc, (int)rid, rt);
	memcpy(cu, g0, sizeof(cu));
	xid = htonl(54321);
	memcpy(cu + sizeof(cu) - sizeof(xid), &xid, sizeof(xid));
	rid = -1;
	rt = -1;
	rc = mbr_uuid_to_id(cu, &rid, &rt);
	emit("T uuid_group_54321 rc=%d id=%d type=%d", rc, (int)rid, rt);
	memcpy(cu, u0, sizeof(cu));
	xid = htonl(12345);
	memcpy(cu + sizeof(cu) - sizeof(xid), &xid, sizeof(xid));
	res = NULL;
	rt = -1;
	rc = mbr_identifier_translate(ID_TYPE_UUID, cu, sizeof(cu), ID_TYPE_UID_OR_GID, &res, &rt);
	emit("T translate_uuid_12345 rc=%d id=%d type=%d", rc, res ? *(int *)res : -1, rt);
	free(res);

	/* G: getgrouplist structure only; the group database is image data. */
	int gl[64];
	int ng = 64;
	memset(gl, 0, sizeof(gl));
	rc = getgrouplist("root", 0, gl, &ng);
	emit("G getgrouplist_root rc=%d has0=%d positive=%d", rc, ng > 0 && gl[0] == 0, ng > 0);
	ng = 64;
	memset(gl, 0, sizeof(gl));
	rc = getgrouplist("no-such-user-c126", 0, gl, &ng);
	emit("G getgrouplist_missing rc=%d ngroups1=%d first0=%d", rc, ng == 1, ng > 0 && gl[0] == 0);
	int n1 = 1;
	int one[1] = {0};
	rc = getgrouplist("root", 0, one, &n1);
	emit("G getgrouplist_1buf rc=%d ngroups=%d", rc, n1);

	/* S: service/protocol enumeration over the shipped data files. */
	int n = 0, bad = 0;
	struct servent *se;
	setservent(0);
	while ((se = getservent()) != NULL) {
		n++;
		if (se->s_name == NULL || se->s_name[0] == 0 || se->s_port <= 0 ||
		    se->s_proto == NULL || se->s_proto[0] == 0)
			bad++;
	}
	emit("S services_enum count=%d bad=%d", n, bad);
	endservent();
	setservent(0);
	se = getservent();
	emit("S services_first name=%s port=%d proto=%s", se ? se->s_name : "-",
	    se ? ntohs(se->s_port) : -1, se ? se->s_proto : "-");
	endservent();
	se = getservbyname("http", "tcp");
	emit("S service_http_tcp nonnull=%d port=%d", se != NULL, se ? ntohs(se->s_port) : -1);
	se = getservbyport(htons(80), "tcp");
	emit("S service_80_tcp name=%s", se ? se->s_name : "-");
	n = 0;
	bad = 0;
	struct protoent *pe;
	setprotoent(0);
	while ((pe = getprotoent()) != NULL) {
		n++;
		if (pe->p_name == NULL || pe->p_name[0] == 0 || pe->p_proto < 0) bad++;
	}
	emit("S protocols_enum count=%d bad=%d", n, bad);
	endprotoent();
	pe = getprotobyname("tcp");
	emit("S proto_tcp num=%d", pe ? pe->p_proto : -1);
	pe = getprotobynumber(6);
	emit("S proto_6 name=%s", pe ? pe->p_name : "-");
	pe = getprotobynumber(1);
	emit("S proto_1 name=%s", pe ? pe->p_name : "-");

	/* E: ethers misses (no /etc/ethers on either side); errno differs, so
	 * only the return value is pinned. */
	struct ether_addr ea;
	char hn[128];
	emit("E ether_hostton_miss rc=%d", ether_hostton("localhost", &ea));
	memset(&ea, 0xff, sizeof(ea));
	emit("E ether_ntohost_bcast rc=%d", ether_ntohost(hn, &ea));
	emit("E ether_hostton_nullname rc=%d", ether_hostton(NULL, &ea));
	emit("E ether_hostton_nulladdr rc=%d", ether_hostton("localhost", NULL));
	emit("E ether_ntohost_nullname rc=%d", ether_ntohost(NULL, &ea));
	emit("E ether_ntohost_nulladdr rc=%d", ether_ntohost(hn, NULL));

	/* F: loopback ifaddrs facts and family bookkeeping (no totals). */
	struct ifaddrs *ifa = NULL;
	rc = getifaddrs(&ifa);
	int lo4 = 0, lol = 0, nlink = 0, nuniq = 0;
	const char *seen[64];
	int lo4addr = 0;
	for (struct ifaddrs *i = ifa; i != NULL; i = i->ifa_next) {
		if (i->ifa_addr == NULL) continue;
		if (i->ifa_addr->sa_family == AF_LINK) {
			int found = 0;
			nlink++;
			for (int j = 0; j < nuniq; j++)
				if (!strcmp(seen[j], i->ifa_name)) found = 1;
			if (!found && nuniq < 64) seen[nuniq++] = i->ifa_name;
		}
		if (strcmp(i->ifa_name, "lo0")) continue;
		if (i->ifa_addr->sa_family == AF_INET) {
			lo4++;
			if (((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr == htonl(INADDR_LOOPBACK))
				lo4addr = 1;
		} else if (i->ifa_addr->sa_family == AF_LINK) {
			lol++;
		}
	}
	emit("F getifaddrs rc=%d nonnull=%d", rc, ifa != NULL);
	emit("F ifaddrs_lo0 v4=%d link=%d index=%u v4_loopback=%d", lo4, lol,
	    if_nametoindex("lo0"), lo4addr);
	emit("F ifaddrs_link equal=%d", nlink == nuniq);
	freeifaddrs(ifa);
	struct ifmaddrs *ifm = NULL;
	rc = getifmaddrs(&ifm);
	int nbad = 0;
	for (struct ifmaddrs *i = ifm; i != NULL; i = i->ifma_next) {
		if (i->ifma_addr == NULL) {
			nbad++;
			continue;
		}
		int fam = i->ifma_addr->sa_family;
		if (fam != AF_LINK && fam != AF_INET && fam != AF_INET6) nbad++;
	}
	emit("F ifmaddrs rc=%d bad=%d", rc, nbad);
	freeifmaddrs(ifm);

	if (argc > 2 && !strcmp(argv[1], "--check")) {
		FILE *f = fopen(argv[2], "r");
		if (f == NULL) {
			fprintf(stderr, "C126: cannot open golden %s\n", argv[2]);
			return 2;
		}
		char *want = NULL;
		size_t wcap = 0;
		ssize_t wlen;
		size_t i = 0;
		int failed = 0;
		while ((wlen = getline(&want, &wcap, f)) >= 0) {
			if (wlen > 0 && want[wlen - 1] == '\n') want[--wlen] = 0;
			if (i >= nlines) {
				printf("C126-CHECK FAIL line %zu missing: want=[%s]\n", i + 1, want);
				failed = 1;
				break;
			}
			if (strcmp(lines[i], want) != 0) {
				printf("C126-CHECK FAIL line %zu\n  want=[%s]\n  got =[%s]\n",
				    i + 1, want, lines[i]);
				failed = 1;
			}
			i++;
		}
		free(want);
		fclose(f);
		while (i < nlines) {
			printf("C126-CHECK FAIL extra line %zu: got=[%s]\n", i + 1, lines[i]);
			failed = 1;
			i++;
		}
		if (failed) return 1;
		printf("C126-CHECK PASS %zu\n", nlines);
		return 0;
	}

	for (size_t i = 0; i < nlines; i++) printf("%s\n", lines[i]);
	printf("[end] lines=%zu\n", nlines);
	return 0;
}
