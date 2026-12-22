/* SPDX-License-Identifier: MPL-2.0 */
/*
 * coremidi_parity_test.c - Host macOS vs EdenOS differential parity probe for CoreMIDI.
 *
 * Emits deterministic "CHECK <key>: <val>" lines plus CHECKS=/FAILS= summary and
 * HB-APP-FF-COREMIDI-PROBE-DONE marker for diff-oracle.sh.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/CoreMIDI.h>
#include <dispatch/dispatch.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_eq_int(const char *key, long long actual, long long expected) {
    g_checks++;
    printf("CHECK %s: %lld\n", key, actual);
    if (actual != expected) {
        fprintf(stderr, "FAIL %s: actual=%lld expected=%lld\n", key, actual, expected);
        g_fails++;
    }
}

static void check_true(const char *key, int cond) {
    g_checks++;
    int norm = cond ? 1 : 0;
    printf("CHECK %s: %d\n", key, norm);
    if (!norm) {
        fprintf(stderr, "FAIL %s: expected true\n", key);
        g_fails++;
    }
}

static void check_str(const char *key, const char *actual, const char *expected) {
    g_checks++;
    const char *safe = actual != NULL ? actual : "(null)";
    printf("CHECK %s: %s\n", key, safe);
    if (strcmp(safe, expected) != 0) {
        fprintf(stderr, "FAIL %s: actual=\"%s\" expected=\"%s\"\n", key, safe, expected);
        g_fails++;
    }
}

static void cfstr_to_cstr(CFStringRef s, char *buf, size_t buf_sz) {
    buf[0] = '\0';
    if (s == NULL) {
        snprintf(buf, buf_sz, "(null)");
        return;
    }
    if (!CFStringGetCString(s, buf, (CFIndex)buf_sz, kCFStringEncodingUTF8)) {
        snprintf(buf, buf_sz, "(conv-err)");
    }
}

typedef struct {
    dispatch_semaphore_t sem;
    int calls;
    UInt32 num_packets;
    MIDITimeStamp first_ts;
    UInt16 first_len;
    Byte first_bytes[3];
    uintptr_t last_proc_refcon;
    uintptr_t last_conn_refcon;
} rx_state_t;

static void test_read_proc(const MIDIPacketList *pktlist, void *readProcRefCon,
                           void *srcConnRefCon) {
    rx_state_t *st = (rx_state_t *)readProcRefCon;
    if (st == NULL || pktlist == NULL) {
        return;
    }
    st->calls++;
    st->num_packets = pktlist->numPackets;
    st->last_proc_refcon = (uintptr_t)readProcRefCon;
    st->last_conn_refcon = (uintptr_t)srcConnRefCon;
    if (pktlist->numPackets > 0) {
        const MIDIPacket *p = &pktlist->packet[0];
        st->first_ts = p->timeStamp;
        st->first_len = p->length;
        for (int i = 0; i < 3 && i < p->length; i++) {
            st->first_bytes[i] = p->data[i];
        }
    }
    if (st->sem != NULL) {
        dispatch_semaphore_signal(st->sem);
    }
}

static void test_abi_and_packet_list(void) {
    check_eq_int("abi.sizeof_MIDIObjectRef", (long long)sizeof(MIDIObjectRef), 4);
    check_eq_int("abi.sizeof_MIDIClientRef", (long long)sizeof(MIDIClientRef), 4);
    check_eq_int("abi.sizeof_MIDIPortRef", (long long)sizeof(MIDIPortRef), 4);
    check_eq_int("abi.sizeof_MIDIEndpointRef", (long long)sizeof(MIDIEndpointRef), 4);
    check_eq_int("abi.sizeof_MIDITimeStamp", (long long)sizeof(MIDITimeStamp), 8);
    check_eq_int("abi.sizeof_MIDIUniqueID", (long long)sizeof(MIDIUniqueID), 4);

    check_eq_int("abi.sizeof_MIDIPacket", (long long)sizeof(MIDIPacket), 268);
    check_eq_int("abi.offsetof_MIDIPacket_timeStamp", (long long)offsetof(MIDIPacket, timeStamp),
                 0);
    check_eq_int("abi.offsetof_MIDIPacket_length", (long long)offsetof(MIDIPacket, length), 8);
    check_eq_int("abi.offsetof_MIDIPacket_data", (long long)offsetof(MIDIPacket, data), 10);
    check_eq_int("abi.sizeof_MIDIPacketList", (long long)sizeof(MIDIPacketList), 272);
    check_eq_int("abi.offsetof_MIDIPacketList_numPackets",
                 (long long)offsetof(MIDIPacketList, numPackets), 0);
    check_eq_int("abi.offsetof_MIDIPacketList_packet", (long long)offsetof(MIDIPacketList, packet),
                 4);
    check_eq_int("abi.sizeof_MIDINotification", (long long)sizeof(MIDINotification), 8);

    check_eq_int("err.kMIDIInvalidClient", (long long)kMIDIInvalidClient, -10830);
    check_eq_int("err.kMIDIInvalidPort", (long long)kMIDIInvalidPort, -10831);
    check_eq_int("err.kMIDIWrongEndpointType", (long long)kMIDIWrongEndpointType, -10832);
    check_eq_int("err.kMIDINoConnection", (long long)kMIDINoConnection, -10833);
    check_eq_int("err.kMIDIUnknownEndpoint", (long long)kMIDIUnknownEndpoint, -10834);
    check_eq_int("err.kMIDIUnknownProperty", (long long)kMIDIUnknownProperty, -10835);
    check_eq_int("err.kMIDIWrongPropertyType", (long long)kMIDIWrongPropertyType, -10836);
    check_eq_int("err.kMIDIObjectNotFound", (long long)kMIDIObjectNotFound, -10842);
    check_eq_int("err.kMIDIIDNotUnique", (long long)kMIDIIDNotUnique, -10843);

    /* MIDIPacketListInit + Add: coalescing, alignment, multi-packet, and overflow */
    Byte buf[512];
    memset(buf, 0, sizeof(buf));
    MIDIPacketList *pl = (MIDIPacketList *)buf;
    MIDIPacket *p0 = MIDIPacketListInit(pl);
    check_eq_int("pkt.init_numPackets", (long long)pl->numPackets, 0);
    check_eq_int("pkt.init_offset", (long long)((char *)p0 - (char *)pl), 4);

    Byte note_on[3] = {0x90, 0x3C, 0x7F};
    Byte note_off[3] = {0x80, 0x3C, 0x00};
    Byte cc_msg[3] = {0xB0, 0x07, 0x64};

    MIDIPacket *p1 = MIDIPacketListAdd(pl, sizeof(buf), p0, 1000, 3, note_on);
    check_true("pkt.add1_nonnull", p1 != NULL);
    check_eq_int("pkt.add1_numPackets", (long long)pl->numPackets, 1);
    check_eq_int("pkt.add1_len", (long long)p1->length, 3);
    check_eq_int("pkt.add1_ts", (long long)p1->timeStamp, 1000);

    /* Same timestamp coalesces into current packet */
    MIDIPacket *p2 = MIDIPacketListAdd(pl, sizeof(buf), p1, 1000, 3, note_off);
    check_true("pkt.add2_coalesced", p2 == p1);
    check_eq_int("pkt.add2_numPackets", (long long)pl->numPackets, 1);
    check_eq_int("pkt.add2_len", (long long)p2->length, 6);
    check_eq_int("pkt.add2_byte3", (long long)p2->data[3], 0x80);

    /* New timestamp starts a new packet at MIDIPacketNext(p2) */
    MIDIPacket *p3 = MIDIPacketListAdd(pl, sizeof(buf), p2, 2000, 3, cc_msg);
    check_true("pkt.add3_nonnull", p3 != NULL);
    check_true("pkt.add3_matches_next", p3 == MIDIPacketNext(p2));
    check_eq_int("pkt.add3_numPackets", (long long)pl->numPackets, 2);
    check_eq_int("pkt.add3_len", (long long)p3->length, 3);
    check_eq_int("pkt.add3_ts", (long long)p3->timeStamp, 2000);

    /* Odd-length packet followed by new timestamp tests arch alignment */
    Byte tiny_buf[64];
    MIDIPacketList *tpl = (MIDIPacketList *)tiny_buf;
    MIDIPacket *tp0 = MIDIPacketListInit(tpl);
    MIDIPacket *tp1 = MIDIPacketListAdd(tpl, sizeof(tiny_buf), tp0, 10, 3, note_on);
    MIDIPacket *tp2 = MIDIPacketListAdd(tpl, sizeof(tiny_buf), tp1, 20, 3, note_off);
    check_true("pkt.align_matches_next", tp2 == MIDIPacketNext(tp1));
#if defined(__arm64__) || defined(__aarch64__)
    check_eq_int("pkt.align_tp2_mod4", (long long)((uintptr_t)tp2 % 4u), 0);
#endif

    /* Overflow check: 16-byte buffer cannot hold 4 (header) + 10 (pkt hdr) + 3 (data) = 17 */
    Byte small_buf[16];
    MIDIPacketList *spl = (MIDIPacketList *)small_buf;
    MIDIPacket *sp0 = MIDIPacketListInit(spl);
    MIDIPacket *sp1 = MIDIPacketListAdd(spl, sizeof(small_buf), sp0, 10, 3, note_on);
    check_true("pkt.overflow_null", sp1 == NULL);
    check_eq_int("pkt.overflow_numPackets", (long long)spl->numPackets, 0);
}

static void test_client_ports_endpoints_and_props(void) {
    /* Invalid handle error checks */
    check_eq_int("inv.client_dispose_0", (long long)MIDIClientDispose(0), kMIDIInvalidClient);
    check_eq_int("inv.port_dispose_0", (long long)MIDIPortDispose(0), kMIDIInvalidPort);
    check_eq_int("inv.endpoint_dispose_0", (long long)MIDIEndpointDispose(0), kMIDIUnknownEndpoint);

    MIDIPortRef bad_port = 0;
    check_eq_int("inv.inport_bad_client",
                 (long long)MIDIInputPortCreate(0, CFSTR("bad"), test_read_proc, NULL, &bad_port),
                 kMIDIInvalidClient);
    check_eq_int("inv.outport_bad_client",
                 (long long)MIDIOutputPortCreate(0, CFSTR("bad"), &bad_port), kMIDIInvalidClient);
    check_eq_int("inv.connect_bad_port", (long long)MIDIPortConnectSource(0, 0, NULL),
                 kMIDIInvalidPort);

    Byte pkt_buf[64];
    MIDIPacketList *pl = (MIDIPacketList *)pkt_buf;
    MIDIPacket *p = MIDIPacketListInit(pl);
    Byte note[3] = {0x90, 0x40, 0x64};
    p = MIDIPacketListAdd(pl, sizeof(pkt_buf), p, 4242, 3, note);
    check_true("loop.pkt_built", p != NULL);

    check_eq_int("inv.send_bad_port", (long long)MIDISend(0, 0, pl), kMIDIInvalidPort);
    check_eq_int("inv.received_bad_src", (long long)MIDIReceived(0, pl), kMIDIUnknownEndpoint);

    /* Create client */
    MIDIClientRef client = 0;
    OSStatus st = MIDIClientCreate(CFSTR("EdenParityClient"), NULL, NULL, &client);
    check_eq_int("client.create_st", (long long)st, noErr);
    check_true("client.create_nonzero", client != 0);

    /* Verify kMIDIProperty* string constants (initialized after client creation on macOS) */
    char sbuf[128];
    cfstr_to_cstr(kMIDIPropertyDisplayName, sbuf, sizeof(sbuf));
    check_str("const.kMIDIPropertyDisplayName", sbuf, "displayName");
    cfstr_to_cstr(kMIDIPropertyDriverVersion, sbuf, sizeof(sbuf));
    check_str("const.kMIDIPropertyDriverVersion", sbuf, "driverVersion");
    cfstr_to_cstr(kMIDIPropertyManufacturer, sbuf, sizeof(sbuf));
    check_str("const.kMIDIPropertyManufacturer", sbuf, "manufacturer");
    cfstr_to_cstr(kMIDIPropertyUniqueID, sbuf, sizeof(sbuf));
    check_str("const.kMIDIPropertyUniqueID", sbuf, "uniqueID");

    /* Sources / destinations count delta */
    ItemCount base_srcs = MIDIGetNumberOfSources();
    ItemCount base_dsts = MIDIGetNumberOfDestinations();
    check_true("enum.out_of_range_src_0", MIDIGetSource(base_srcs + 100) == 0);
    check_true("enum.out_of_range_dst_0", MIDIGetDestination(base_dsts + 100) == 0);

    MIDIEndpointRef vsrc = 0;
    st = MIDISourceCreate(client, CFSTR("EdenVirtualSrc"), &vsrc);
    check_eq_int("src.create_st", (long long)st, noErr);
    check_true("src.create_nonzero", vsrc != 0);

    rx_state_t dst_rx;
    memset(&dst_rx, 0, sizeof(dst_rx));
    dst_rx.sem = dispatch_semaphore_create(0);
    MIDIEndpointRef vdst = 0;
    st = MIDIDestinationCreate(client, CFSTR("EdenVirtualDst"), test_read_proc, &dst_rx, &vdst);
    check_eq_int("dst.create_st", (long long)st, noErr);
    check_true("dst.create_nonzero", vdst != 0);

    /* Properties on virtual source */
    CFStringRef prop_str = NULL;
    st = MIDIObjectGetStringProperty(vsrc, kMIDIPropertyDisplayName, &prop_str);
    check_eq_int("prop.display_name_st", (long long)st, noErr);
    cfstr_to_cstr(prop_str, sbuf, sizeof(sbuf));
    check_str("prop.display_name_val", sbuf, "EdenVirtualSrc");
    if (prop_str != NULL) {
        CFRelease(prop_str);
        prop_str = NULL;
    }

    SInt32 uid = 0;
    st = MIDIObjectGetIntegerProperty(vsrc, kMIDIPropertyUniqueID, &uid);
    check_eq_int("prop.unique_id_st", (long long)st, noErr);
    check_true("prop.unique_id_nonzero", uid != 0);

    st = MIDIObjectSetStringProperty(vsrc, kMIDIPropertyManufacturer, CFSTR("EdenAudio"));
    check_eq_int("prop.set_mfr_st", (long long)st, noErr);
    st = MIDIObjectGetStringProperty(vsrc, kMIDIPropertyManufacturer, &prop_str);
    check_eq_int("prop.get_mfr_st", (long long)st, noErr);
    cfstr_to_cstr(prop_str, sbuf, sizeof(sbuf));
    check_str("prop.get_mfr_val", sbuf, "EdenAudio");
    if (prop_str != NULL) {
        CFRelease(prop_str);
        prop_str = NULL;
    }

    st = MIDIObjectSetIntegerProperty(vsrc, kMIDIPropertyDriverVersion, 7);
    check_eq_int("prop.set_drvver_st", (long long)st, noErr);
    SInt32 drvver = 0;
    st = MIDIObjectGetIntegerProperty(vsrc, kMIDIPropertyDriverVersion, &drvver);
    check_eq_int("prop.get_drvver_st", (long long)st, noErr);
    check_eq_int("prop.get_drvver_val", (long long)drvver, 7);

    /* Property error paths */
    SInt32 wrong_int = 0;
    check_eq_int(
        "prop.wrong_type_int",
        (long long)MIDIObjectGetIntegerProperty(vsrc, kMIDIPropertyManufacturer, &wrong_int),
        kMIDIWrongPropertyType);
    check_eq_int("prop.wrong_type_str",
                 (long long)MIDIObjectGetStringProperty(vsrc, kMIDIPropertyUniqueID, &prop_str),
                 kMIDIWrongPropertyType);
    check_eq_int("prop.unknown_str",
                 (long long)MIDIObjectGetStringProperty(vsrc, CFSTR("edenNoSuchProp"), &prop_str),
                 kMIDIUnknownProperty);
    check_eq_int("prop.unknown_int",
                 (long long)MIDIObjectGetIntegerProperty(vsrc, CFSTR("edenNoSuchProp"), &wrong_int),
                 kMIDIUnknownProperty);
    check_eq_int("prop.bad_obj_str",
                 (long long)MIDIObjectGetStringProperty(0, kMIDIPropertyDisplayName, &prop_str),
                 kMIDIObjectNotFound);
    check_eq_int("prop.bad_obj_int",
                 (long long)MIDIObjectGetIntegerProperty(0, kMIDIPropertyUniqueID, &wrong_int),
                 kMIDIObjectNotFound);

    /* Input port (proc) + Input port (block) + Output port */
    rx_state_t proc_rx;
    memset(&proc_rx, 0, sizeof(proc_rx));
    proc_rx.sem = dispatch_semaphore_create(0);
    MIDIPortRef in_proc = 0;
    st = MIDIInputPortCreate(client, CFSTR("InProc"), test_read_proc, &proc_rx, &in_proc);
    check_eq_int("port.in_proc_create_st", (long long)st, noErr);
    check_true("port.in_proc_nonzero", in_proc != 0);

    __block int blk_calls = 0;
    __block UInt32 blk_num_pkts = 0;
    __block Byte blk_b0 = 0;
    __block uintptr_t blk_conn_rc = 0;
    dispatch_semaphore_t blk_sem = dispatch_semaphore_create(0);
    MIDIPortRef in_blk = 0;
    st = MIDIInputPortCreateWithBlock(
        client, CFSTR("InBlock"), &in_blk, ^(const MIDIPacketList *pktlist, void *srcConnRefCon) {
            blk_calls++;
            blk_num_pkts = pktlist->numPackets;
            blk_conn_rc = (uintptr_t)srcConnRefCon;
            if (pktlist->numPackets > 0 && pktlist->packet[0].length > 0) {
                blk_b0 = pktlist->packet[0].data[0];
            }
            dispatch_semaphore_signal(blk_sem);
        });
    check_eq_int("port.in_blk_create_st", (long long)st, noErr);
    check_true("port.in_blk_nonzero", in_blk != 0);

    MIDIPortRef out_port = 0;
    st = MIDIOutputPortCreate(client, CFSTR("OutPort"), &out_port);
    check_eq_int("port.out_create_st", (long long)st, noErr);
    check_true("port.out_nonzero", out_port != 0);

    /* Connect both input ports to virtual source and deliver via MIDIReceived */
    void *conn_tag_1 = (void *)(uintptr_t)0x1111;
    void *conn_tag_2 = (void *)(uintptr_t)0x2222;
    check_eq_int("port.connect_proc_st",
                 (long long)MIDIPortConnectSource(in_proc, vsrc, conn_tag_1), noErr);
    check_eq_int("port.connect_blk_st", (long long)MIDIPortConnectSource(in_blk, vsrc, conn_tag_2),
                 noErr);

    st = MIDIReceived(vsrc, pl);
    check_eq_int("io.received_st", (long long)st, noErr);

    dispatch_time_t wait_t = dispatch_time(DISPATCH_TIME_NOW, (int64_t)(2LL * NSEC_PER_SEC));
    check_eq_int("io.proc_rx_wait", (long long)dispatch_semaphore_wait(proc_rx.sem, wait_t), 0);
    check_eq_int("io.proc_rx_calls", (long long)proc_rx.calls, 1);
    check_eq_int("io.proc_rx_pkts", (long long)proc_rx.num_packets, 1);
    check_eq_int("io.proc_rx_b0", (long long)proc_rx.first_bytes[0], 0x90);
    check_eq_int("io.proc_rx_conn_tag", (long long)proc_rx.last_conn_refcon, 0x1111);

    check_eq_int("io.blk_rx_wait", (long long)dispatch_semaphore_wait(blk_sem, wait_t), 0);
    check_eq_int("io.blk_rx_calls", (long long)blk_calls, 1);
    check_eq_int("io.blk_rx_pkts", (long long)blk_num_pkts, 1);
    check_eq_int("io.blk_rx_b0", (long long)blk_b0, 0x90);
    check_eq_int("io.blk_rx_conn_tag", (long long)blk_conn_rc, 0x2222);

    /* MIDISend to virtual destination */
    st = MIDISend(out_port, vdst, pl);
    check_eq_int("io.send_st", (long long)st, noErr);
    check_eq_int("io.dst_rx_wait", (long long)dispatch_semaphore_wait(dst_rx.sem, wait_t), 0);
    check_eq_int("io.dst_rx_calls", (long long)dst_rx.calls, 1);
    check_eq_int("io.dst_rx_b0", (long long)dst_rx.first_bytes[0], 0x90);

    /* Disconnect & double-disconnect check */
    check_eq_int("port.disconnect_proc_st", (long long)MIDIPortDisconnectSource(in_proc, vsrc),
                 noErr);
    check_eq_int("port.disconnect_again_st", (long long)MIDIPortDisconnectSource(in_proc, vsrc),
                 kMIDINoConnection);

    /* Explicit port/endpoint disposal */
    check_eq_int("port.dispose_proc_st", (long long)MIDIPortDispose(in_proc), noErr);
    check_eq_int("port.dispose_proc_again", (long long)MIDIPortDispose(in_proc), kMIDIInvalidPort);
    check_eq_int("endpt.dispose_dst_st", (long long)MIDIEndpointDispose(vdst), noErr);
    check_eq_int("endpt.dispose_dst_again", (long long)MIDIEndpointDispose(vdst),
                 kMIDIUnknownEndpoint);

    /* Client dispose cleans up remaining child ports (in_blk, out_port) and vsrc */
    check_eq_int("client.dispose_st", (long long)MIDIClientDispose(client), noErr);
    check_eq_int("client.dispose_again", (long long)MIDIClientDispose(client), kMIDIInvalidClient);
    check_eq_int("client.child_port_gone", (long long)MIDIPortDispose(out_port), kMIDIInvalidPort);
    check_eq_int("client.child_src_gone", (long long)MIDIEndpointDispose(vsrc),
                 kMIDIUnknownEndpoint);

    dispatch_release(proc_rx.sem);
    dispatch_release(dst_rx.sem);
    dispatch_release(blk_sem);
}

static int midi_server_reachable(void) {
    pid_t pid = fork();
    if (pid < 0) {
        return 1;
    }
    if (pid == 0) {
        alarm(2);
        MIDIClientRef c = 0;
        OSStatus st = MIDIClientCreate(CFSTR("EdenProbeCheck"), NULL, NULL, &c);
        if (st == noErr && c != 0) {
            (void)MIDIClientDispose(c);
            _exit(0);
        }
        _exit(1);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) {
        return 0;
    }
    return (WIFEXITED(status) && WEXITSTATUS(status) == 0) ? 1 : 0;
}

int main(void) {
    test_abi_and_packet_list();
    if (midi_server_reachable()) {
        test_client_ports_endpoints_and_props();
    } else {
        fprintf(stderr, "NOTE: MIDIServer IPC unreachable (sandboxed host); ran in-process ABI & "
                        "packet-list checks\n");
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-FF-COREMIDI-PROBE-DONE\n");
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
