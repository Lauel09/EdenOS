/* W4-skyprobe -- raw mach_msg differential probe for the guest SkyLight
 * server (CANON Phase 4C). Sends the spec-defined MIG messages from
 * Docs/specs/skylight-mig.md (host trace tools/tests/skylight-probe2/
 * host-trace.txt) and checks reply id/size/descriptor shape.
 * Run on macOS host (against the real WindowServer) and in the guest
 * (against SkyLightServer); per-check lines must match. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>
#include <mach/mach.h>
#include <mach/message.h>
#include <mach/mig_errors.h>
#include <servers/bootstrap.h>

static int g_fail;
static int g_host_mode;

static void check(const char *name, int ok)
{
    printf("W4PROBE-CHECK %s %s\n", name, ok ? "PASS" : "FAIL");
    fflush(stdout);
    if (!ok && !g_host_mode)
        g_fail = 1;
    if (!ok && g_host_mode && strcmp(name, "unknownid-error") != 0)
        g_fail = 1;
}

static mach_port_t reply_port_g;
static mach_port_t svc_port_g;

static mach_port_t make_reply_port(void)
{
    mach_port_t p = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p)
        != KERN_SUCCESS)
        return MACH_PORT_NULL;
    mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND);
    return p;
}

static mach_port_t make_client_port(void)
{
    return make_reply_port();
}

/* copy reply words out, then deallocate any port rights kernel deposited */
static void cleanup_reply(uint32_t *buf, uint32_t size)
{
    mach_msg_header_t *h = (mach_msg_header_t *)buf;
    if (!(h->msgh_bits & MACH_MSGH_BITS_COMPLEX) || size < 28)
        return;
    uint32_t count = buf[6];
    uint32_t *up = buf + 7;
    for (uint32_t i = 0; i < count && i < 16; i++) {
        uint32_t tw = up[2];
        unsigned int type = tw >> 24;
        unsigned int disp = (tw >> 8) & 0xff;
        (void)disp;
        if (type == MACH_MSG_PORT_DESCRIPTOR) {
            if (up[0] != MACH_PORT_NULL)
                mach_port_deallocate(mach_task_self(), up[0]);
            up += 3;
        } else if (type == MACH_MSG_OOL_DESCRIPTOR) {
            if (up[1] > 0 && up[0] != 0)
                vm_deallocate(mach_task_self(), up[0],
                              (vm_size_t)round_page(up[1]));
            up += 3;
        } else {
            break;
        }
    }
}

static uint32_t rep_word(uint32_t *rep, int i) { return rep[i]; }

static int exchange(uint32_t *req, uint32_t req_size, uint32_t *rep,
                    uint32_t rep_cap, int timeout_ms)
{
    mach_msg_header_t *h = (mach_msg_header_t *)req;
    h->msgh_size = req_size;
    h->msgh_remote_port = svc_port_g;
    h->msgh_local_port = reply_port_g;
    h->msgh_reserved = 0;
    memset(rep, 0, rep_cap);
    kern_return_t kr = mach_msg(h, MACH_SEND_MSG | MACH_RCV_MSG |
                                    MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                                req_size, rep_cap, reply_port_g, timeout_ms,
                                MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        printf("W4PROBE mach_msg kr=%d id=%d\n", (int)kr, h->msgh_id);
        return (int)kr;
    }
    /* kernel delivered reply into req buffer (mach_msg semantics) */
    memcpy(rep, req, rep_cap < 4096 ? rep_cap : 4096);
    return 0;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    g_host_mode = getenv("W4PROBE_HOST") != NULL;
    kern_return_t kr = bootstrap_look_up(bootstrap_port,
                                         "com.apple.CARenderServer",
                                         &svc_port_g);
    printf("W4PROBE lookup CARenderServer kr=%d port=%u\n", (int)kr,
           svc_port_g);
    check("lookup-carender", kr == KERN_SUCCESS);
    if (kr != KERN_SUCCESS) {
        printf("W4PROBE-DONE fail=1\n");
        return 1;
    }
    reply_port_g = make_reply_port();
    mach_port_t cp0 = make_client_port();
    mach_port_t cp1 = make_client_port();

    static uint32_t req[64];
    static uint32_t rep[64];

    /* --- 40202 connect, 108 B template from host trace --- */
    memset(req, 0, sizeof(req));
    mach_msg_header_t *h = (mach_msg_header_t *)req;
    h->msgh_bits = 0x80001513u; /* trace bits 0x80131513 minus voucher byte:
                                   raw client holds no voucher port */
    h->msgh_id = 40202;
    req[6] = 5; /* descriptor count: 4 port + 1 OOL */
    req[7] = cp0; req[8] = 0; req[9] = 0x00130000u;
    req[10] = cp1; req[11] = 0; req[12] = 0x00130000u;
    req[13] = 0; req[14] = 0; req[15] = 0x00130000u;
    req[16] = 0; req[17] = 0; req[18] = 0x00130000u;
    req[19] = 0; req[20] = 0; req[21] = 0x01000100u; /* OOL desc addr0 size0 */
    req[22] = 0; req[23] = 0; req[24] = 1; req[25] = 0; req[26] = 0;
    int erc = exchange(req, 108, rep, 152, 3000);
    check("connect-machmsg", erc == 0);
    mach_msg_header_t *rh = (mach_msg_header_t *)rep;
    printf("W4PROBE 40302 id=%d size=%u bits=0x%08x w6=%u\n", rh->msgh_id,
           rh->msgh_size, rh->msgh_bits, rep_word(rep, 6));
    check("connect-id", rh->msgh_id == 40302);
    check("connect-size", rh->msgh_size == 120);
    check("connect-complex", (rh->msgh_bits & 0x80000000u) != 0);
    check("connect-desccount", rep_word(rep, 6) == 2);
    check("connect-desc0-type", rep_word(rep, 9) == 0x00110000u);
    check("connect-desc1-type", rep_word(rep, 12) == 0x00110000u);
    check("connect-desc-names", rep_word(rep, 7) != 0 && rep_word(rep, 10) != 0);
    check("connect-inline0", rep_word(rep, 13) == 0);
    check("connect-inline1", rep_word(rep, 14) == 1);
    check("connect-ticket", rep_word(rep, 15) != 0);
    check("connect-a9", rep_word(rep, 16) == 0xa9);
    check("connect-inline4", rep_word(rep, 17) == 0);
    check("connect-uuidlen", rep_word(rep, 18) == 0x25);
    {
        char *u = (char *)(rep + 19);
        int ok = 1;
        for (int i = 0; i < 36; i++) {
            char c = u[i];
            if (i == 8 || i == 13 || i == 18 || i == 23) {
                if (c != '-') ok = 0;
            } else if (!isxdigit((unsigned char)c) || (c >= 'a' && c <= 'f'))
                ok = 0;
        }
        if (u[36] != 0) ok = 0;
        printf("W4PROBE uuid=%.36s\n", u);
        check("connect-uuid", ok);
    }
    char uuid1[37] = {0};
    memcpy(uuid1, rep + 19, 36);
    uint32_t ticket1 = rep_word(rep, 15);
    uint32_t conn_port01 = rep_word(rep, 7);
    /* hold connection 1's ports until connection 2's reply is in, so the
     * kernel cannot recycle their names (host trace kept them alive) */
    uint32_t conn1rep[40];
    memcpy(conn1rep, rep, 120);

    /* --- second 40202: host trace facts (probe2 host-trace.txt lines 9/24/32:
     * same process UUID every connection, ticket and port names vary) --- */
    memset(req, 0, sizeof(req));
    h = (mach_msg_header_t *)req;
    h->msgh_bits = 0x80001513u;
    h->msgh_id = 40202;
    req[6] = 5;
    req[7] = cp0; req[8] = 0; req[9] = 0x00130000u;
    req[10] = cp1; req[11] = 0; req[12] = 0x00130000u;
    req[13] = 0; req[14] = 0; req[15] = 0x00130000u;
    req[16] = 0; req[17] = 0; req[18] = 0x00130000u;
    req[19] = 0; req[20] = 0; req[21] = 0x01000100u;
    req[22] = 0; req[23] = 0; req[24] = 1; req[25] = 0; req[26] = 0;
    erc = exchange(req, 108, rep, 152, 3000);
    rh = (mach_msg_header_t *)rep;
    check("connect2-machmsg", erc == 0 && rh->msgh_id == 40302 &&
          rh->msgh_size == 120);
    {
        char uuid2[37] = {0};
        memcpy(uuid2, rep + 19, 36);
        printf("W4PROBE uuid2=%.36s ticket1=%08x ticket2=%08x\n", uuid2,
               ticket1, rep_word(rep, 15));
        check("connect2-uuid-stable", memcmp(uuid1, uuid2, 36) == 0);
        check("connect2-ticket-varies", rep_word(rep, 15) != ticket1);
        check("connect2-port-varies", rep_word(rep, 7) != conn_port01);
    }
    cleanup_reply(conn1rep, 120);
    cleanup_reply(rep, rh->msgh_size);

    /* --- 40254 -> 40354 --- */
    memset(req, 0, sizeof(req));
    h = (mach_msg_header_t *)req;
    h->msgh_bits = 0x00001513u;
    h->msgh_id = 40254;
    erc = exchange(req, 24, rep, 48, 3000);
    rh = (mach_msg_header_t *)rep;
    printf("W4PROBE 40354 id=%d size=%u kr=%d\n", rh->msgh_id, rh->msgh_size, erc);
    check("m40254-id", erc == 0 && rh->msgh_id == 40354);
    check("m40254-size", rh->msgh_size == 40);
    check("m40254-words", rep_word(rep,6)==0 && rep_word(rep,7)==1 &&
          rep_word(rep,8)==0 && rep_word(rep,9)==0x10);

    /* --- 40273 -> 40373 --- */
    memset(req, 0, sizeof(req));
    h = (mach_msg_header_t *)req;
    h->msgh_bits = 0x00001513u;
    h->msgh_id = 40273;
    erc = exchange(req, 24, rep, 56, 3000);
    rh = (mach_msg_header_t *)rep;
    printf("W4PROBE 40373 id=%d size=%u kr=%d\n", rh->msgh_id, rh->msgh_size, erc);
    check("m40273-id", erc == 0 && rh->msgh_id == 40373);
    check("m40273-size", rh->msgh_size == 48);
    check("m40273-words", rep_word(rep,6)==0 && rep_word(rep,7)==1 &&
          rep_word(rep,8)==0 && rep_word(rep,9)==0x4000 &&
          rep_word(rep,10)==0x4000 && rep_word(rep,11)==0x8000);

    /* --- 40208 x2 -> 40308 --- */
    uint32_t ctr[2] = {0, 0};
    uint32_t evt_port[2] = {0, 0};
    uint32_t evrep0[16];
    for (int k = 0; k < 2; k++) {
        memset(req, 0, sizeof(req));
        h = (mach_msg_header_t *)req;
        h->msgh_bits = 0x00001513u;
        h->msgh_id = 40208;
        erc = exchange(req, 24, rep, 64, 3000);
        rh = (mach_msg_header_t *)rep;
        printf("W4PROBE 40308[%d] id=%d size=%u kr=%d\n", k, rh->msgh_id,
               rh->msgh_size, erc);
        char nm[64];
        snprintf(nm, sizeof(nm), "m40208-%d-id", k);
        check(nm, erc == 0 && rh->msgh_id == 40308);
        snprintf(nm, sizeof(nm), "m40208-%d-size", k);
        check(nm, rh->msgh_size == 56);
        snprintf(nm, sizeof(nm), "m40208-%d-shape", k);
        check(nm, (rh->msgh_bits & 0x80000000u) != 0 &&
              rep_word(rep,6)==1 && rep_word(rep,9)==0x00110000u &&
              rep_word(rep,7)!=0 && rep_word(rep,10)==0 &&
              rep_word(rep,11)==1 && rep_word(rep,13)==0xa9);
        ctr[k] = rep_word(rep,12);
        evt_port[k] = rep_word(rep,7);
        /* keep the first port right alive so the kernel cannot recycle its
         * name before the second call (host trace kept all of them alive) */
        if (k == 1)
            cleanup_reply(evrep0, 56);
        else
            memcpy(evrep0, rep, 56);
    }
    check("m40208-counter-mono", (int32_t)(ctr[1]-ctr[0]) > 0);
    check("m40208-port-fresh", evt_port[1] != evt_port[0]);
    cleanup_reply(rep, 56);

    /* --- unknown id -> MIG error reply (guest contract) --- */
    memset(req, 0, sizeof(req));
    h = (mach_msg_header_t *)req;
    h->msgh_bits = 0x00001513u;
    h->msgh_id = 49999;
    erc = exchange(req, 24, rep, 64, 3000);
    rh = (mach_msg_header_t *)rep;
    printf("W4PROBE unknown-reply id=%d size=%u kr=%d w6=0x%08x w7=%d\n",
           rh->msgh_id, rh->msgh_size, erc, rep_word(rep,6),
           (int32_t)rep_word(rep,7));
    check("unknownid-error", erc == 0 && rh->msgh_id == 50099 &&
          rh->msgh_size == 32 && (int32_t)rep_word(rep,7) == MIG_BAD_ID);

    printf("W4PROBE-DONE fail=%d\n", g_fail);
    return g_fail ? 1 : 0;
}
