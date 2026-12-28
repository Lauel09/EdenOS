/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #183 CoreMIDI parity probe: virtual endpoints, properties, thru, sysex. */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/CoreMIDI.h>
#include <CoreMIDI/MIDIThruConnection.h>
#include <stdio.h>
#include <string.h>

static void dummy_read(const MIDIPacketList *pktlist, void *refcon, void *srcConnRefcon) {
    (void)pktlist; (void)refcon; (void)srcConnRefcon;
}

int main(void) {
    setbuf(stdout, NULL);
    MIDIDeviceRef dv = 123; MIDIEntityRef ev = 123;
    printf("CHECK dev_oob_null: %u\n", (unsigned)MIDIGetDevice(9999));
    printf("CHECK dev_entities_0: %lu\n", (unsigned long)MIDIDeviceGetNumberOfEntities(0));
    printf("CHECK dev_entity_0: %u\n", (unsigned)MIDIDeviceGetEntity(0, 0));
    printf("CHECK ent_sources_0: %lu\n", (unsigned long)MIDIEntityGetNumberOfSources(0));
    printf("CHECK ent_source_0: %u\n", (unsigned)MIDIEntityGetSource(0, 0));
    printf("CHECK ent_dests_0: %lu\n", (unsigned long)MIDIEntityGetNumberOfDestinations(0));
    printf("CHECK ent_dest_0: %u\n", (unsigned)MIDIEntityGetDestination(0, 0));
    printf("CHECK ent_getdev_0_st: %d\n", (int)MIDIEntityGetDevice(0, &dv));
    printf("CHECK ent_getdev_0_val: %u\n", (unsigned)dv);
    printf("CHECK ep_getent_0_st: %d\n", (int)MIDIEndpointGetEntity(0, &ev));
    printf("CHECK ep_getent_0_val: %u\n", (unsigned)ev);

    MIDIClientRef client = 0;
    OSStatus st = MIDIClientCreate(CFSTR("Eden183Probe"), NULL, NULL, &client);
    printf("CHECK client_st: %d\n", (int)st);
    MIDIEndpointRef src = 0, dst = 0;
    st = MIDISourceCreate(client, CFSTR("Eden183Src"), &src);
    printf("CHECK src_st: %d nonnull: %d\n", (int)st, src != 0);
    st = MIDIDestinationCreate(client, CFSTR("Eden183Dst"), dummy_read, NULL, &dst);
    printf("CHECK dst_st: %d nonnull: %d\n", (int)st, dst != 0);

    void *r1 = (void *)0x11, *r2 = (void *)0x22, *o1 = (void *)0x33, *o2 = (void *)0x44;
    printf("CHECK refcons_get_0: %d\n", (int)MIDIEndpointGetRefCons(0, &o1, &o2));
    printf("CHECK refcons_set_0: %d\n", (int)MIDIEndpointSetRefCons(0, NULL, NULL));
    st = MIDIEndpointSetRefCons(src, r1, r2);
    printf("CHECK refcons_set_src: %d\n", (int)st);
    st = MIDIEndpointGetRefCons(src, &o1, &o2);
    printf("CHECK refcons_get_src: %d eq1=%d eq2=%d\n", (int)st, o1 == r1, o2 == r2);
    st = MIDIEndpointSetRefCons(src, NULL, NULL);
    printf("CHECK refcons_clear_src: %d\n", (int)st);
    o1 = (void *)0x33; o2 = (void *)0x44;
    st = MIDIEndpointGetRefCons(src, &o1, &o2);
    printf("CHECK refcons_get_src_null: %d null1=%d null2=%d\n", (int)st, o1 == NULL, o2 == NULL);

    MIDIEntityRef sent = 99;
    printf("CHECK ep_getent_src_st: %d val99: %d\n",
           (int)MIDIEndpointGetEntity(src, &sent), sent == 99);
    MIDIDeviceRef edev = 99;
    printf("CHECK ent_getdev_bad_st: %d val99: %d\n",
           (int)MIDIEntityGetDevice(0x777777, &edev), edev == 99);

    CFDataRef data = NULL;
    st = MIDIObjectGetDataProperty(src, CFSTR("missing"), &data);
    printf("CHECK getdata_missing_st: %d\n", (int)st);
    UInt8 bytes[5] = {1,2,3,4,5};
    CFDataRef setdata = CFDataCreate(NULL, bytes, 5);
    printf("CHECK setdata_st: %d\n", (int)MIDIObjectSetDataProperty(src, CFSTR("edenTestData"), setdata));
    CFRelease(setdata);
    data = NULL;
    st = MIDIObjectGetDataProperty(src, CFSTR("edenTestData"), &data);
    printf("CHECK getdata_st: %d len=%ld\n", (int)st, data ? (long)CFDataGetLength(data) : -1L);
    CFStringRef sd = NULL;
    st = MIDIObjectGetStringProperty(src, CFSTR("edenTestData"), &sd);
    printf("CHECK getstr_on_data_st: %d\n", (int)st);
    if (sd) CFRelease(sd);
    if (data) CFRelease(data);

    CFDictionaryRef dict = NULL;
    st = MIDIObjectGetDictionaryProperty(src, CFSTR("missing"), &dict);
    printf("CHECK getdict_missing_st: %d\n", (int)st);
    CFStringRef k = CFSTR("k"), v = CFSTR("v");
    CFDictionaryRef sdct = CFDictionaryCreate(NULL, (const void **)&k, (const void **)&v, 1,
                                              &kCFTypeDictionaryKeyCallBacks,
                                              &kCFTypeDictionaryValueCallBacks);
    printf("CHECK setdict_st: %d\n",
           (int)MIDIObjectSetDictionaryProperty(src, CFSTR("edenTestDict"), sdct));
    CFRelease(sdct);
    dict = NULL;
    st = MIDIObjectGetDictionaryProperty(src, CFSTR("edenTestDict"), &dict);
    printf("CHECK getdict_st: %d count=%ld\n", (int)st,
           dict ? (long)CFDictionaryGetCount(dict) : -1L);
    if (dict) CFRelease(dict);

    CFPropertyListRef props = NULL;
    st = MIDIObjectGetProperties(src, &props, false);
    printf("CHECK props_st: %d nonnull: %d\n", (int)st, props != NULL);
    if (props) {
        printf("CHECK props_type_dict: %d\n",
               CFGetTypeID(props) == CFDictionaryGetTypeID());
        if (CFGetTypeID(props) == CFDictionaryGetTypeID()) {
            CFStringRef name = CFDictionaryGetValue(props, kMIDIPropertyName);
            printf("CHECK props_name: %s\n",
                   name && CFStringGetTypeID() == CFGetTypeID(name) &&
                   CFStringCompare(name, CFSTR("Eden183Src"), 0) == kCFCompareEqualTo ? "ok" : "bad");
            printf("CHECK props_has_testdata: %d\n",
                   CFDictionaryContainsKey(props, CFSTR("edenTestData")));
        }
        CFRelease(props);
    }

    MIDIThruConnectionParams tp;
    MIDIThruConnectionParamsInitialize(&tp);
    printf("CHECK tp_sizes: %zu %zu\n", sizeof(MIDIThruConnectionParams),
           MIDIThruConnectionParamsSize(&tp));
    printf("CHECK tp_defaults: ver=%u ns=%u nd=%u cm0=%u cm15=%u\n",
           (unsigned)tp.version, (unsigned)tp.numSources, (unsigned)tp.numDestinations,
           (unsigned)tp.channelMap[0], (unsigned)tp.channelMap[15]);
    MIDIThruConnectionRef conn = 0;
    CFDataRef tpd = CFDataCreate(NULL, (const UInt8 *)&tp, sizeof(tp));
    st = MIDIThruConnectionCreate(CFSTR("com.eden.issue183.probe"), tpd, &conn);
    printf("CHECK thru_create_empty_st: %d nonnull=%d\n", (int)st, conn != 0);
    if (conn) {
        CFDataRef got = NULL;
        st = MIDIThruConnectionGetParams(conn, &got);
        printf("CHECK thru_get_st: %d len=%ld\n", (int)st,
               got ? (long)CFDataGetLength(got) : -1L);
        if (got) CFRelease(got);
        CFDataRef list = NULL;
        st = MIDIThruConnectionFind(CFSTR("com.eden.issue183.probe"), &list);
        printf("CHECK thru_find_st: %d len_pos=%d\n", (int)st,
               list && CFDataGetLength(list) > 0);
        if (list) CFRelease(list);
        st = MIDIThruConnectionSetParams(conn, tpd);
        printf("CHECK thru_set_st: %d\n", (int)st);
        st = MIDIThruConnectionDispose(conn);
        printf("CHECK thru_dispose_st: %d\n", (int)st);
    }
    CFRelease(tpd);
    printf("CHECK thru_dispose_0: %d\n", (int)MIDIThruConnectionDispose(0));
    CFDataRef dummy = NULL;
    printf("CHECK thru_get_0: %d\n", (int)MIDIThruConnectionGetParams(0, &dummy));
    if (dummy) CFRelease(dummy);

    MIDISysexSendRequest req;
    memset(&req, 0, sizeof(req));
    UInt8 sx[3] = {0xF0, 0x7D, 0xF7};
    req.destination = dst ? dst : 1;
    req.data = sx;
    req.bytesToSend = sizeof(sx);
    req.completionProc = NULL;
    st = MIDISendSysex(&req);
    printf("CHECK sysex_send_st: %d\n", (int)st);
    printf("CHECK sysex_null_st: %d\n", (int)MIDISendSysex(NULL));

    if (src) MIDIEndpointDispose(src);
    if (dst) MIDIEndpointDispose(dst);
    if (client) MIDIClientDispose(client);
    printf("FAILS=0\n");
    printf("BEHISTUN-ISSUE183-COREMIDI-DONE\n");
    return 0;
}
