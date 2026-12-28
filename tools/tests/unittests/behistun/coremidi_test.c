/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * EdenOS-specific CoreMIDI notification and error behavior (#183).
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/CoreMIDI.h>
#include <CoreMIDI/MIDIThruConnection.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static int g_fails = 0;
static void ck(const char *key, long got, long want) {
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) g_fails++;
}

typedef struct {
    MIDINotificationMessageID msg;
    UInt32 size;
    MIDIObjectRef object;
    MIDIObjectType objectType;
    MIDIObjectRef parent;
    MIDIObjectType parentType;
    MIDIObjectRef child;
    MIDIObjectType childType;
    char property[128];
} ev_t;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static ev_t g_events[128];
static int g_event_count = 0;

static void notify_proc(const MIDINotification *message, void *refcon) {
    (void)refcon;
    if (message == NULL) return;
    pthread_mutex_lock(&g_lock);
    if (g_event_count < 128) {
        ev_t *e = &g_events[g_event_count++];
        memset(e, 0, sizeof(*e));
        e->msg = message->messageID;
        e->size = message->messageSize;
        if (message->messageID == kMIDIMsgObjectAdded ||
            message->messageID == kMIDIMsgObjectRemoved) {
            const MIDIObjectAddRemoveNotification *n =
                (const MIDIObjectAddRemoveNotification *)message;
            e->parent = n->parent;
            e->parentType = n->parentType;
            e->child = n->child;
            e->childType = n->childType;
        } else if (message->messageID == kMIDIMsgPropertyChanged) {
            const MIDIObjectPropertyChangeNotification *n =
                (const MIDIObjectPropertyChangeNotification *)message;
            e->object = n->object;
            e->objectType = n->objectType;
            if (n->propertyName != NULL) {
                CFStringGetCString(n->propertyName, e->property,
                                   (CFIndex)sizeof(e->property), kCFStringEncodingUTF8);
            }
        }
    }
    pthread_mutex_unlock(&g_lock);
}

static void reset_events(void) {
    pthread_mutex_lock(&g_lock);
    g_event_count = 0;
    memset(g_events, 0, sizeof(g_events));
    pthread_mutex_unlock(&g_lock);
}

static int count_events(MIDINotificationMessageID msg) {
    int n = 0;
    for (int i = 0; i < g_event_count; i++)
        if (g_events[i].msg == msg) n++;
    return n;
}

static ev_t *find_event(MIDINotificationMessageID msg) {
    for (int i = 0; i < g_event_count; i++)
        if (g_events[i].msg == msg) return &g_events[i];
    return NULL;
}

static ev_t *find_property(MIDIObjectRef ref, const char *prop) {
    for (int i = 0; i < g_event_count; i++) {
        if (g_events[i].msg == kMIDIMsgPropertyChanged &&
            g_events[i].object == ref && strcmp(g_events[i].property, prop) == 0)
            return &g_events[i];
    }
    return NULL;
}

static void dummy_read(const MIDIPacketList *pktlist, void *refcon, void *srcRefcon) {
    (void)pktlist; (void)refcon; (void)srcRefcon;
}

int main(void) {
    setbuf(stdout, NULL);
    ck("restart_unimp", (long)MIDIRestart(), -4);

    MIDIClientRef obs = 0, subj = 0;
    ck("obs_client_create", (long)MIDIClientCreate(CFSTR("behistun-obs"),
                                                   notify_proc, NULL, &obs), 0);
    ck("subj_client_create", (long)MIDIClientCreate(CFSTR("behistun-subj"),
                                                    NULL, NULL, &subj), 0);

    reset_events();
    MIDIEndpointRef src = 0, dst = 0;
    ck("source_create", (long)MIDISourceCreate(subj, CFSTR("eden-src"), &src), 0);
    ck("source_nonzero", src != 0 ? 1 : 0, 1);
    ck("added_count", count_events(kMIDIMsgObjectAdded), 1);
    ev_t *added = find_event(kMIDIMsgObjectAdded);
    ck("added_msg", added != NULL ? 1 : 0, 1);
    if (added) {
        ck("added_size", (long)added->size, (long)sizeof(MIDIObjectAddRemoveNotification));
        ck("added_child", added->child == src ? 1 : 0, 1);
        ck("added_child_type", added->childType, kMIDIObjectType_Source);
        ck("added_parent", added->parent == subj ? 1 : 0, 1);
        ck("added_parent_type", added->parentType, kMIDIObjectType_Other);
    }

    reset_events();
    ck("dest_create", (long)MIDIDestinationCreate(subj, CFSTR("eden-dst"),
                                                  dummy_read, NULL, &dst), 0);
    added = find_event(kMIDIMsgObjectAdded);
    ck("dest_added", count_events(kMIDIMsgObjectAdded), 1);
    if (added) {
        ck("dest_added_child", added->child == dst ? 1 : 0, 1);
        ck("dest_added_type", added->childType, kMIDIObjectType_Destination);
    }

    reset_events();
    ck("set_string_prop", (long)MIDIObjectSetStringProperty(src, kMIDIPropertyName,
                                                            CFSTR("renamed-src")), 0);
    ev_t *prop = find_property(src, "name");
    ck("prop_name_notified", prop != NULL ? 1 : 0, 1);
    if (prop) {
        ck("prop_size", (long)prop->size,
           (long)sizeof(MIDIObjectPropertyChangeNotification));
        ck("prop_object_type", prop->objectType, kMIDIObjectType_Source);
    }

    reset_events();
    ck("set_int_prop", (long)MIDIObjectSetIntegerProperty(src, CFSTR("edenInt"), 7), 0);
    prop = find_property(src, "edenInt");
    ck("prop_int_notified", prop != NULL ? 1 : 0, 1);

    reset_events();
    MIDIThruConnectionParams tp;
    MIDIThruConnectionParamsInitialize(&tp);
    CFDataRef tpd = CFDataCreate(NULL, (const UInt8 *)&tp, sizeof(tp));
    MIDIThruConnectionRef thru = 0;
    ck("thru_create", (long)MIDIThruConnectionCreate(CFSTR("com.eden.183.midi"),
                                                     tpd, &thru), 0);
    ck("thru_changed_create", count_events(kMIDIMsgThruConnectionsChanged), 1);
    ev_t *thru_ev = find_event(kMIDIMsgThruConnectionsChanged);
    if (thru_ev)
        ck("thru_notify_size", (long)thru_ev->size, (long)sizeof(MIDINotification));
    reset_events();
    ck("thru_dispose", (long)MIDIThruConnectionDispose(thru), 0);
    ck("thru_changed_dispose", count_events(kMIDIMsgThruConnectionsChanged), 1);
    CFRelease(tpd);

    reset_events();
    ck("endpoint_dispose", (long)MIDIEndpointDispose(src), 0);
    ck("removed_count", count_events(kMIDIMsgObjectRemoved), 1);
    ev_t *removed = find_event(kMIDIMsgObjectRemoved);
    ck("removed_msg", removed != NULL ? 1 : 0, 1);
    if (removed) {
        ck("removed_size", (long)removed->size, (long)sizeof(MIDIObjectAddRemoveNotification));
        ck("removed_child", removed->child == src ? 1 : 0, 1);
        ck("removed_child_type", removed->childType, kMIDIObjectType_Source);
        ck("removed_parent", removed->parent == subj ? 1 : 0, 1);
    }
    src = 0;

    MIDIEndpointRef src2 = 0;
    ck("source2_create", (long)MIDISourceCreate(subj, CFSTR("eden-src2"), &src2), 0);
    reset_events();
    ck("client_dispose", (long)MIDIClientDispose(subj), 0);
    int saw_src2 = 0, saw_dst = 0;
    for (int i = 0; i < g_event_count; i++) {
        if (g_events[i].msg == kMIDIMsgObjectRemoved) {
            if (g_events[i].child == src2 && g_events[i].childType == kMIDIObjectType_Source)
                saw_src2 = 1;
            if (g_events[i].child == dst &&
                g_events[i].childType == kMIDIObjectType_Destination)
                saw_dst = 1;
        }
    }
    ck("client_dispose_removed_src", saw_src2, 1);
    ck("client_dispose_removed_dst", saw_dst, 1);
    subj = 0;
    dst = 0;
    src2 = 0;

    ck("obs_client_dispose", (long)MIDIClientDispose(obs), 0);

    printf("FAILS=%d\n", g_fails);
    printf("BEHISTUN-ISSUE183-EDEN-COREMIDI-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
