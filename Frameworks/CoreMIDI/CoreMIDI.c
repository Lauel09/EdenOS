/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CoreMIDI.c - Thread-safe in-process CoreMIDI registry and packet list runtime.
 */

#include <Block.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/MIDIServices.h>
#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Standard Mac OSStatus codes not always exposed by minimal MacTypes.h */
#ifndef paramErr
enum {
    paramErr = -50,
    memFullErr = -108
};
#endif

/* Exported property key constants (matching Apple CoreMIDI) */
const CFStringRef kMIDIPropertyName = CFSTR("name");
const CFStringRef kMIDIPropertyManufacturer = CFSTR("manufacturer");
const CFStringRef kMIDIPropertyModel = CFSTR("model");
const CFStringRef kMIDIPropertyUniqueID = CFSTR("uniqueID");
const CFStringRef kMIDIPropertyDriverVersion = CFSTR("driverVersion");
const CFStringRef kMIDIPropertyDisplayName = CFSTR("displayName");

typedef enum {
    CM_PROP_STRING = 1,
    CM_PROP_INT = 2
} cm_prop_kind_t;

typedef struct {
    CFStringRef key;
    cm_prop_kind_t kind;
    CFStringRef str_val;
    SInt32 int_val;
} cm_prop_t;

typedef struct {
    cm_prop_t *items;
    size_t count;
    size_t cap;
} cm_props_t;

typedef struct {
    MIDIEndpointRef source;
    void *conn_refcon;
} cm_conn_t;

typedef enum {
    CM_OBJ_CLIENT = 1,
    CM_OBJ_INPUT_PORT = 2,
    CM_OBJ_OUTPUT_PORT = 3,
    CM_OBJ_SOURCE = 4,
    CM_OBJ_DESTINATION = 5
} cm_obj_kind_t;

typedef struct {
    MIDIObjectRef ref;
    MIDIUniqueID unique_id;
    cm_obj_kind_t kind;
    MIDIClientRef owner_client;
    cm_props_t props;

    /* Client notify callback */
    MIDINotifyProc notify_proc;
    void *notify_refcon;
    MIDINotifyBlock notify_block;

    /* Input port / virtual destination read callback */
    MIDIReadProc read_proc;
    void *read_refcon;
    MIDIReadBlock read_block;

    /* Input port source connections */
    cm_conn_t *conns;
    size_t conn_count;
    size_t conn_cap;
} cm_obj_t;

typedef struct {
    MIDIReadProc read_proc;
    void *read_refcon;
    MIDIReadBlock read_block;
    void *conn_refcon;
} cm_dispatch_target_t;

static pthread_mutex_t g_midi_lock = PTHREAD_MUTEX_INITIALIZER;
static cm_obj_t **g_objects = NULL;
static size_t g_object_count = 0;
static size_t g_object_cap = 0;
static MIDIObjectRef g_next_ref = 1;
static MIDIUniqueID g_next_uid = 1000;

static void cm_props_free(cm_props_t *props)
{
    for (size_t i = 0; i < props->count; i++) {
        if (props->items[i].key != NULL) {
            CFRelease(props->items[i].key);
        }
        if (props->items[i].kind == CM_PROP_STRING && props->items[i].str_val != NULL) {
            CFRelease(props->items[i].str_val);
        }
    }
    free(props->items);
    props->items = NULL;
    props->count = 0;
    props->cap = 0;
}

static cm_prop_t *cm_props_find(cm_props_t *props, CFStringRef key)
{
    if (key == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < props->count; i++) {
        if (CFEqual(props->items[i].key, key)) {
            return &props->items[i];
        }
    }
    return NULL;
}

static OSStatus cm_props_set_string(cm_props_t *props, CFStringRef key, CFStringRef val)
{
    if (key == NULL || val == NULL) {
        return paramErr;
    }
    CFStringRef val_copy = CFStringCreateCopy(kCFAllocatorDefault, val);
    if (val_copy == NULL) {
        return memFullErr;
    }

    cm_prop_t *existing = cm_props_find(props, key);
    if (existing != NULL) {
        if (existing->kind == CM_PROP_STRING && existing->str_val != NULL) {
            CFRelease(existing->str_val);
        }
        existing->kind = CM_PROP_STRING;
        existing->str_val = val_copy;
        existing->int_val = 0;
        return noErr;
    }

    if (props->count == props->cap) {
        size_t new_cap = props->cap == 0 ? 8 : props->cap * 2;
        cm_prop_t *next = realloc(props->items, new_cap * sizeof(cm_prop_t));
        if (next == NULL) {
            CFRelease(val_copy);
            return memFullErr;
        }
        props->items = next;
        props->cap = new_cap;
    }

    CFStringRef key_copy = CFStringCreateCopy(kCFAllocatorDefault, key);
    if (key_copy == NULL) {
        CFRelease(val_copy);
        return memFullErr;
    }

    props->items[props->count].key = key_copy;
    props->items[props->count].kind = CM_PROP_STRING;
    props->items[props->count].str_val = val_copy;
    props->items[props->count].int_val = 0;
    props->count++;
    return noErr;
}

static OSStatus cm_props_set_int(cm_props_t *props, CFStringRef key, SInt32 val)
{
    if (key == NULL) {
        return paramErr;
    }
    cm_prop_t *existing = cm_props_find(props, key);
    if (existing != NULL) {
        if (existing->kind == CM_PROP_STRING && existing->str_val != NULL) {
            CFRelease(existing->str_val);
            existing->str_val = NULL;
        }
        existing->kind = CM_PROP_INT;
        existing->int_val = val;
        return noErr;
    }

    if (props->count == props->cap) {
        size_t new_cap = props->cap == 0 ? 8 : props->cap * 2;
        cm_prop_t *next = realloc(props->items, new_cap * sizeof(cm_prop_t));
        if (next == NULL) {
            return memFullErr;
        }
        props->items = next;
        props->cap = new_cap;
    }

    CFStringRef key_copy = CFStringCreateCopy(kCFAllocatorDefault, key);
    if (key_copy == NULL) {
        return memFullErr;
    }

    props->items[props->count].key = key_copy;
    props->items[props->count].kind = CM_PROP_INT;
    props->items[props->count].str_val = NULL;
    props->items[props->count].int_val = val;
    props->count++;
    return noErr;
}

static cm_obj_t *cm_find_locked(MIDIObjectRef ref)
{
    if (ref == 0) {
        return NULL;
    }
    for (size_t i = 0; i < g_object_count; i++) {
        if (g_objects[i]->ref == ref) {
            return g_objects[i];
        }
    }
    return NULL;
}

static bool cm_uid_in_use_locked(MIDIUniqueID uid, MIDIObjectRef ignore_ref)
{
    for (size_t i = 0; i < g_object_count; i++) {
        if (g_objects[i]->ref != ignore_ref && g_objects[i]->unique_id == uid) {
            return true;
        }
    }
    return false;
}

static MIDIUniqueID cm_alloc_uid_locked(void)
{
    MIDIUniqueID uid = g_next_uid++;
    while (uid == kMIDIInvalidUniqueID || cm_uid_in_use_locked(uid, 0)) {
        uid = g_next_uid++;
    }
    return uid;
}

static cm_obj_t *cm_create_obj_locked(cm_obj_kind_t kind, MIDIClientRef owner, CFStringRef name)
{
    if (g_object_count == g_object_cap) {
        size_t new_cap = g_object_cap == 0 ? 16 : g_object_cap * 2;
        cm_obj_t **next = realloc(g_objects, new_cap * sizeof(cm_obj_t *));
        if (next == NULL) {
            return NULL;
        }
        g_objects = next;
        g_object_cap = new_cap;
    }

    cm_obj_t *obj = calloc(1, sizeof(cm_obj_t));
    if (obj == NULL) {
        return NULL;
    }

    MIDIObjectRef ref = g_next_ref++;
    while (ref == 0 || cm_find_locked(ref) != NULL) {
        ref = g_next_ref++;
    }

    obj->ref = ref;
    obj->unique_id = cm_alloc_uid_locked();
    obj->kind = kind;
    obj->owner_client = owner;

    if (cm_props_set_int(&obj->props, kMIDIPropertyUniqueID, obj->unique_id) != noErr) {
        cm_props_free(&obj->props);
        free(obj);
        return NULL;
    }
    if (name != NULL) {
        if (cm_props_set_string(&obj->props, kMIDIPropertyName, name) != noErr ||
            cm_props_set_string(&obj->props, kMIDIPropertyDisplayName, name) != noErr) {
            cm_props_free(&obj->props);
            free(obj);
            return NULL;
        }
    }

    g_objects[g_object_count++] = obj;
    return obj;
}

static void cm_destroy_obj_fields(cm_obj_t *obj)
{
    if (obj->notify_block != NULL) {
        Block_release(obj->notify_block);
        obj->notify_block = NULL;
    }
    if (obj->read_block != NULL) {
        Block_release(obj->read_block);
        obj->read_block = NULL;
    }
    free(obj->conns);
    obj->conns = NULL;
    obj->conn_count = 0;
    obj->conn_cap = 0;
    cm_props_free(&obj->props);
    free(obj);
}

static void cm_remove_source_from_ports_locked(MIDIEndpointRef source)
{
    for (size_t i = 0; i < g_object_count; i++) {
        cm_obj_t *p = g_objects[i];
        if (p->kind != CM_OBJ_INPUT_PORT) {
            continue;
        }
        size_t dst = 0;
        for (size_t j = 0; j < p->conn_count; j++) {
            if (p->conns[j].source != source) {
                p->conns[dst++] = p->conns[j];
            }
        }
        p->conn_count = dst;
    }
}

static bool cm_remove_obj_locked(MIDIObjectRef ref)
{
    for (size_t i = 0; i < g_object_count; i++) {
        if (g_objects[i]->ref == ref) {
            cm_obj_t *obj = g_objects[i];
            if (obj->kind == CM_OBJ_SOURCE) {
                cm_remove_source_from_ports_locked(ref);
            }
            for (size_t j = i + 1; j < g_object_count; j++) {
                g_objects[j - 1] = g_objects[j];
            }
            g_object_count--;
            cm_destroy_obj_fields(obj);
            return true;
        }
    }
    return false;
}

static MIDIObjectType cm_kind_to_type(cm_obj_kind_t kind)
{
    switch (kind) {
    case CM_OBJ_SOURCE:
        return kMIDIObjectType_Source;
    case CM_OBJ_DESTINATION:
        return kMIDIObjectType_Destination;
    default:
        return kMIDIObjectType_Other;
    }
}

/* ---------- Clients ---------- */

OSStatus MIDIClientCreate(CFStringRef name, MIDINotifyProc notifyProc, void *notifyRefCon,
                          MIDIClientRef *outClient)
{
    if (outClient == NULL) {
        return paramErr;
    }
    *outClient = 0;

    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *client = cm_create_obj_locked(CM_OBJ_CLIENT, 0, name);
    if (client == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return memFullErr;
    }
    client->notify_proc = notifyProc;
    client->notify_refcon = notifyRefCon;
    *outClient = client->ref;
    pthread_mutex_unlock(&g_midi_lock);
    return noErr;
}

OSStatus MIDIClientCreateWithBlock(CFStringRef name, MIDIClientRef *outClient,
                                   MIDINotifyBlock notifyBlock)
{
    if (outClient == NULL) {
        return paramErr;
    }
    *outClient = 0;

    MIDINotifyBlock copied = notifyBlock != NULL ? Block_copy(notifyBlock) : NULL;
    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *client = cm_create_obj_locked(CM_OBJ_CLIENT, 0, name);
    if (client == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        if (copied != NULL) {
            Block_release(copied);
        }
        return memFullErr;
    }
    client->notify_block = copied;
    *outClient = client->ref;
    pthread_mutex_unlock(&g_midi_lock);
    return noErr;
}

OSStatus MIDIClientDispose(MIDIClientRef client)
{
    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *c = cm_find_locked(client);
    if (c == NULL || c->kind != CM_OBJ_CLIENT) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIInvalidClient;
    }

    /* Dispose all child ports and virtual endpoints owned by this client */
    size_t i = 0;
    while (i < g_object_count) {
        if (g_objects[i]->owner_client == client) {
            MIDIObjectRef child_ref = g_objects[i]->ref;
            cm_remove_obj_locked(child_ref);
            continue;
        }
        i++;
    }

    cm_remove_obj_locked(client);
    pthread_mutex_unlock(&g_midi_lock);
    return noErr;
}

/* ---------- Ports ---------- */

OSStatus MIDIInputPortCreate(MIDIClientRef client, CFStringRef portName, MIDIReadProc readProc,
                             void *refCon, MIDIPortRef *outPort)
{
    if (outPort == NULL) {
        return paramErr;
    }
    *outPort = 0;

    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *c = cm_find_locked(client);
    if (c == NULL || c->kind != CM_OBJ_CLIENT) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIInvalidClient;
    }

    cm_obj_t *port = cm_create_obj_locked(CM_OBJ_INPUT_PORT, client, portName);
    if (port == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return memFullErr;
    }
    port->read_proc = readProc;
    port->read_refcon = refCon;
    *outPort = port->ref;
    pthread_mutex_unlock(&g_midi_lock);
    return noErr;
}

OSStatus MIDIInputPortCreateWithBlock(MIDIClientRef client, CFStringRef portName,
                                      MIDIPortRef *outPort, MIDIReadBlock readBlock)
{
    if (outPort == NULL) {
        return paramErr;
    }
    *outPort = 0;

    MIDIReadBlock copied = readBlock != NULL ? Block_copy(readBlock) : NULL;
    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *c = cm_find_locked(client);
    if (c == NULL || c->kind != CM_OBJ_CLIENT) {
        pthread_mutex_unlock(&g_midi_lock);
        if (copied != NULL) {
            Block_release(copied);
        }
        return kMIDIInvalidClient;
    }

    cm_obj_t *port = cm_create_obj_locked(CM_OBJ_INPUT_PORT, client, portName);
    if (port == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        if (copied != NULL) {
            Block_release(copied);
        }
        return memFullErr;
    }
    port->read_block = copied;
    *outPort = port->ref;
    pthread_mutex_unlock(&g_midi_lock);
    return noErr;
}

OSStatus MIDIOutputPortCreate(MIDIClientRef client, CFStringRef portName, MIDIPortRef *outPort)
{
    if (outPort == NULL) {
        return paramErr;
    }
    *outPort = 0;

    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *c = cm_find_locked(client);
    if (c == NULL || c->kind != CM_OBJ_CLIENT) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIInvalidClient;
    }

    cm_obj_t *port = cm_create_obj_locked(CM_OBJ_OUTPUT_PORT, client, portName);
    if (port == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return memFullErr;
    }
    *outPort = port->ref;
    pthread_mutex_unlock(&g_midi_lock);
    return noErr;
}

OSStatus MIDIPortDispose(MIDIPortRef port)
{
    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *p = cm_find_locked(port);
    if (p == NULL || (p->kind != CM_OBJ_INPUT_PORT && p->kind != CM_OBJ_OUTPUT_PORT)) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIInvalidPort;
    }
    cm_remove_obj_locked(port);
    pthread_mutex_unlock(&g_midi_lock);
    return noErr;
}

OSStatus MIDIPortConnectSource(MIDIPortRef port, MIDIEndpointRef source, void *connRefCon)
{
    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *p = cm_find_locked(port);
    if (p == NULL || p->kind != CM_OBJ_INPUT_PORT) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIInvalidPort;
    }
    cm_obj_t *s = cm_find_locked(source);
    if (s == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIUnknownEndpoint;
    }
    if (s->kind != CM_OBJ_SOURCE) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIWrongEndpointType;
    }

    for (size_t i = 0; i < p->conn_count; i++) {
        if (p->conns[i].source == source) {
            p->conns[i].conn_refcon = connRefCon;
            pthread_mutex_unlock(&g_midi_lock);
            return noErr;
        }
    }

    if (p->conn_count == p->conn_cap) {
        size_t new_cap = p->conn_cap == 0 ? 4 : p->conn_cap * 2;
        cm_conn_t *next = realloc(p->conns, new_cap * sizeof(cm_conn_t));
        if (next == NULL) {
            pthread_mutex_unlock(&g_midi_lock);
            return memFullErr;
        }
        p->conns = next;
        p->conn_cap = new_cap;
    }

    p->conns[p->conn_count].source = source;
    p->conns[p->conn_count].conn_refcon = connRefCon;
    p->conn_count++;
    pthread_mutex_unlock(&g_midi_lock);
    return noErr;
}

OSStatus MIDIPortDisconnectSource(MIDIPortRef port, MIDIEndpointRef source)
{
    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *p = cm_find_locked(port);
    if (p == NULL || p->kind != CM_OBJ_INPUT_PORT) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIInvalidPort;
    }
    cm_obj_t *s = cm_find_locked(source);
    if (s == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIUnknownEndpoint;
    }
    if (s->kind != CM_OBJ_SOURCE) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIWrongEndpointType;
    }

    for (size_t i = 0; i < p->conn_count; i++) {
        if (p->conns[i].source == source) {
            for (size_t j = i + 1; j < p->conn_count; j++) {
                p->conns[j - 1] = p->conns[j];
            }
            p->conn_count--;
            pthread_mutex_unlock(&g_midi_lock);
            return noErr;
        }
    }

    pthread_mutex_unlock(&g_midi_lock);
    return kMIDINoConnection;
}

/* ---------- Devices & Endpoints ---------- */

ItemCount MIDIGetNumberOfDevices(void)
{
    return 0;
}

MIDIDeviceRef MIDIGetDevice(ItemCount deviceIndex0)
{
    (void)deviceIndex0;
    return 0;
}

ItemCount MIDIGetNumberOfSources(void)
{
    ItemCount count = 0;
    pthread_mutex_lock(&g_midi_lock);
    for (size_t i = 0; i < g_object_count; i++) {
        if (g_objects[i]->kind == CM_OBJ_SOURCE) {
            count++;
        }
    }
    pthread_mutex_unlock(&g_midi_lock);
    return count;
}

MIDIEndpointRef MIDIGetSource(ItemCount sourceIndex0)
{
    ItemCount idx = 0;
    MIDIEndpointRef found = 0;
    pthread_mutex_lock(&g_midi_lock);
    for (size_t i = 0; i < g_object_count; i++) {
        if (g_objects[i]->kind == CM_OBJ_SOURCE) {
            if (idx == sourceIndex0) {
                found = g_objects[i]->ref;
                break;
            }
            idx++;
        }
    }
    pthread_mutex_unlock(&g_midi_lock);
    return found;
}

ItemCount MIDIGetNumberOfDestinations(void)
{
    ItemCount count = 0;
    pthread_mutex_lock(&g_midi_lock);
    for (size_t i = 0; i < g_object_count; i++) {
        if (g_objects[i]->kind == CM_OBJ_DESTINATION) {
            count++;
        }
    }
    pthread_mutex_unlock(&g_midi_lock);
    return count;
}

MIDIEndpointRef MIDIGetDestination(ItemCount destIndex0)
{
    ItemCount idx = 0;
    MIDIEndpointRef found = 0;
    pthread_mutex_lock(&g_midi_lock);
    for (size_t i = 0; i < g_object_count; i++) {
        if (g_objects[i]->kind == CM_OBJ_DESTINATION) {
            if (idx == destIndex0) {
                found = g_objects[i]->ref;
                break;
            }
            idx++;
        }
    }
    pthread_mutex_unlock(&g_midi_lock);
    return found;
}

OSStatus MIDISourceCreate(MIDIClientRef client, CFStringRef name, MIDIEndpointRef *outSrc)
{
    if (outSrc == NULL) {
        return paramErr;
    }
    *outSrc = 0;

    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *c = cm_find_locked(client);
    if (c == NULL || c->kind != CM_OBJ_CLIENT) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIInvalidClient;
    }

    cm_obj_t *src = cm_create_obj_locked(CM_OBJ_SOURCE, client, name);
    if (src == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return memFullErr;
    }
    *outSrc = src->ref;
    pthread_mutex_unlock(&g_midi_lock);
    return noErr;
}

OSStatus MIDIDestinationCreate(MIDIClientRef client, CFStringRef name, MIDIReadProc readProc,
                               void *refCon, MIDIEndpointRef *outDest)
{
    if (outDest == NULL) {
        return paramErr;
    }
    *outDest = 0;

    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *c = cm_find_locked(client);
    if (c == NULL || c->kind != CM_OBJ_CLIENT) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIInvalidClient;
    }

    cm_obj_t *dst = cm_create_obj_locked(CM_OBJ_DESTINATION, client, name);
    if (dst == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return memFullErr;
    }
    dst->read_proc = readProc;
    dst->read_refcon = refCon;
    *outDest = dst->ref;
    pthread_mutex_unlock(&g_midi_lock);
    return noErr;
}

OSStatus MIDIDestinationCreateWithBlock(MIDIClientRef client, CFStringRef name,
                                        MIDIEndpointRef *outDest, MIDIReadBlock readBlock)
{
    if (outDest == NULL) {
        return paramErr;
    }
    *outDest = 0;

    MIDIReadBlock copied = readBlock != NULL ? Block_copy(readBlock) : NULL;
    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *c = cm_find_locked(client);
    if (c == NULL || c->kind != CM_OBJ_CLIENT) {
        pthread_mutex_unlock(&g_midi_lock);
        if (copied != NULL) {
            Block_release(copied);
        }
        return kMIDIInvalidClient;
    }

    cm_obj_t *dst = cm_create_obj_locked(CM_OBJ_DESTINATION, client, name);
    if (dst == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        if (copied != NULL) {
            Block_release(copied);
        }
        return memFullErr;
    }
    dst->read_block = copied;
    *outDest = dst->ref;
    pthread_mutex_unlock(&g_midi_lock);
    return noErr;
}

OSStatus MIDIEndpointDispose(MIDIEndpointRef endpt)
{
    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *e = cm_find_locked(endpt);
    if (e == NULL || (e->kind != CM_OBJ_SOURCE && e->kind != CM_OBJ_DESTINATION)) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIUnknownEndpoint;
    }
    cm_remove_obj_locked(endpt);
    pthread_mutex_unlock(&g_midi_lock);
    return noErr;
}

/* ---------- Properties ---------- */

OSStatus MIDIObjectGetStringProperty(MIDIObjectRef obj, CFStringRef propertyID, CFStringRef *str)
{
    if (str == NULL) {
        return paramErr;
    }
    *str = NULL;
    if (propertyID == NULL) {
        return kMIDIUnknownProperty;
    }

    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *o = cm_find_locked(obj);
    if (o == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIObjectNotFound;
    }
    cm_prop_t *p = cm_props_find(&o->props, propertyID);
    if (p == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIUnknownProperty;
    }
    if (p->kind != CM_PROP_STRING) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIWrongPropertyType;
    }
    *str = CFStringCreateCopy(kCFAllocatorDefault, p->str_val);
    pthread_mutex_unlock(&g_midi_lock);
    return *str != NULL ? noErr : memFullErr;
}

OSStatus MIDIObjectSetStringProperty(MIDIObjectRef obj, CFStringRef propertyID, CFStringRef str)
{
    if (propertyID == NULL || str == NULL) {
        return paramErr;
    }

    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *o = cm_find_locked(obj);
    if (o == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIObjectNotFound;
    }
    OSStatus st = cm_props_set_string(&o->props, propertyID, str);
    if (st == noErr && CFEqual(propertyID, kMIDIPropertyName) &&
        cm_props_find(&o->props, kMIDIPropertyDisplayName) == NULL) {
        (void)cm_props_set_string(&o->props, kMIDIPropertyDisplayName, str);
    }
    pthread_mutex_unlock(&g_midi_lock);
    return st;
}

OSStatus MIDIObjectGetIntegerProperty(MIDIObjectRef obj, CFStringRef propertyID, SInt32 *outValue)
{
    if (outValue == NULL) {
        return paramErr;
    }
    if (propertyID == NULL) {
        return kMIDIUnknownProperty;
    }

    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *o = cm_find_locked(obj);
    if (o == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIObjectNotFound;
    }
    cm_prop_t *p = cm_props_find(&o->props, propertyID);
    if (p == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIUnknownProperty;
    }
    if (p->kind != CM_PROP_INT) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIWrongPropertyType;
    }
    *outValue = p->int_val;
    pthread_mutex_unlock(&g_midi_lock);
    return noErr;
}

OSStatus MIDIObjectSetIntegerProperty(MIDIObjectRef obj, CFStringRef propertyID, SInt32 value)
{
    if (propertyID == NULL) {
        return paramErr;
    }

    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *o = cm_find_locked(obj);
    if (o == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIObjectNotFound;
    }
    if (CFEqual(propertyID, kMIDIPropertyUniqueID)) {
        if (value == kMIDIInvalidUniqueID || cm_uid_in_use_locked(value, o->ref)) {
            pthread_mutex_unlock(&g_midi_lock);
            return kMIDIIDNotUnique;
        }
        o->unique_id = value;
    }
    OSStatus st = cm_props_set_int(&o->props, propertyID, value);
    pthread_mutex_unlock(&g_midi_lock);
    return st;
}

OSStatus MIDIObjectFindByUniqueID(MIDIUniqueID inUniqueID, MIDIObjectRef *outObject,
                                  MIDIObjectType *outObjectType)
{
    if (inUniqueID == kMIDIInvalidUniqueID) {
        return kMIDIObjectNotFound;
    }

    pthread_mutex_lock(&g_midi_lock);
    for (size_t i = 0; i < g_object_count; i++) {
        if (g_objects[i]->unique_id == inUniqueID) {
            if (outObject != NULL) {
                *outObject = g_objects[i]->ref;
            }
            if (outObjectType != NULL) {
                *outObjectType = cm_kind_to_type(g_objects[i]->kind);
            }
            pthread_mutex_unlock(&g_midi_lock);
            return noErr;
        }
    }
    pthread_mutex_unlock(&g_midi_lock);
    return kMIDIObjectNotFound;
}

/* ---------- I/O ---------- */

OSStatus MIDIReceived(MIDIEndpointRef src, const MIDIPacketList *pktlist)
{
    if (pktlist == NULL) {
        return paramErr;
    }

    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *s = cm_find_locked(src);
    if (s == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIUnknownEndpoint;
    }
    if (s->kind != CM_OBJ_SOURCE) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIWrongEndpointType;
    }

    cm_dispatch_target_t stack_targets[8];
    cm_dispatch_target_t *targets = stack_targets;
    size_t target_cap = 8;
    size_t target_count = 0;

    for (size_t i = 0; i < g_object_count; i++) {
        cm_obj_t *p = g_objects[i];
        if (p->kind != CM_OBJ_INPUT_PORT) {
            continue;
        }
        for (size_t j = 0; j < p->conn_count; j++) {
            if (p->conns[j].source != src) {
                continue;
            }
            if (p->read_proc == NULL && p->read_block == NULL) {
                continue;
            }
            if (target_count == target_cap) {
                size_t new_cap = target_cap * 2;
                cm_dispatch_target_t *grown =
                    malloc(new_cap * sizeof(cm_dispatch_target_t));
                if (grown == NULL) {
                    break;
                }
                memcpy(grown, targets, target_count * sizeof(cm_dispatch_target_t));
                if (targets != stack_targets) {
                    free(targets);
                }
                targets = grown;
                target_cap = new_cap;
            }
            targets[target_count].read_proc = p->read_proc;
            targets[target_count].read_refcon = p->read_refcon;
            targets[target_count].read_block =
                p->read_block != NULL ? Block_copy(p->read_block) : NULL;
            targets[target_count].conn_refcon = p->conns[j].conn_refcon;
            target_count++;
        }
    }
    pthread_mutex_unlock(&g_midi_lock);

    for (size_t i = 0; i < target_count; i++) {
        if (targets[i].read_proc != NULL) {
            targets[i].read_proc(pktlist, targets[i].read_refcon, targets[i].conn_refcon);
        }
        if (targets[i].read_block != NULL) {
            targets[i].read_block(pktlist, targets[i].conn_refcon);
            Block_release(targets[i].read_block);
        }
    }

    if (targets != stack_targets) {
        free(targets);
    }
    return noErr;
}

OSStatus MIDISend(MIDIPortRef port, MIDIEndpointRef dest, const MIDIPacketList *pktlist)
{
    if (pktlist == NULL) {
        return paramErr;
    }

    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *p = cm_find_locked(port);
    if (p == NULL || p->kind != CM_OBJ_OUTPUT_PORT) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIInvalidPort;
    }
    cm_obj_t *d = cm_find_locked(dest);
    if (d == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIUnknownEndpoint;
    }
    if (d->kind != CM_OBJ_DESTINATION) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIWrongEndpointType;
    }

    MIDIReadProc read_proc = d->read_proc;
    void *read_refcon = d->read_refcon;
    MIDIReadBlock read_block = d->read_block != NULL ? Block_copy(d->read_block) : NULL;
    pthread_mutex_unlock(&g_midi_lock);

    if (read_proc != NULL) {
        read_proc(pktlist, read_refcon, NULL);
    }
    if (read_block != NULL) {
        read_block(pktlist, NULL);
        Block_release(read_block);
    }
    return noErr;
}

OSStatus MIDIFlushOutput(MIDIEndpointRef dest)
{
    if (dest == 0) {
        return noErr;
    }
    pthread_mutex_lock(&g_midi_lock);
    cm_obj_t *d = cm_find_locked(dest);
    if (d == NULL) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIUnknownEndpoint;
    }
    if (d->kind != CM_OBJ_DESTINATION) {
        pthread_mutex_unlock(&g_midi_lock);
        return kMIDIWrongEndpointType;
    }
    pthread_mutex_unlock(&g_midi_lock);
    return noErr;
}

OSStatus MIDIRestart(void)
{
    return noErr;
}

/* ---------- Packet Lists ---------- */

MIDIPacket *MIDIPacketListInit(MIDIPacketList *pktlist)
{
    if (pktlist == NULL) {
        return NULL;
    }
    pktlist->numPackets = 0;
    return &pktlist->packet[0];
}

MIDIPacket *MIDIPacketListAdd(MIDIPacketList *pktlist, ByteCount listSize, MIDIPacket *curPacket,
                              MIDITimeStamp time, ByteCount nData, const Byte *data)
{
    if (pktlist == NULL || curPacket == NULL) {
        return NULL;
    }
    if (nData > 0 && data == NULL) {
        return NULL;
    }
    if (nData > 65535u || listSize > 65536u) {
        return NULL;
    }

    uintptr_t base = (uintptr_t)pktlist;
    uintptr_t start = base + offsetof(MIDIPacketList, packet);
    if (listSize < offsetof(MIDIPacketList, packet)) {
        return NULL;
    }
    uintptr_t end = base + (uintptr_t)listSize;
    uintptr_t cur_addr = (uintptr_t)curPacket;
    if (cur_addr < start || cur_addr > end) {
        return NULL;
    }

    const size_t hdr_size = offsetof(MIDIPacket, data);

    if (pktlist->numPackets == 0) {
        if (hdr_size + nData > (size_t)(end - cur_addr)) {
            return NULL;
        }
        curPacket->timeStamp = time;
        curPacket->length = (UInt16)nData;
        if (nData > 0) {
            memcpy(curPacket->data, data, nData);
        }
        pktlist->numPackets = 1;
        return curPacket;
    }

    /* Coalesce non-SysEx events sharing the exact same timestamp up to 256 bytes */
    bool cur_sysex = (curPacket->length > 0 && curPacket->data[0] == 0xF0);
    bool new_sysex = (nData > 0 && data[0] == 0xF0);
    if (curPacket->timeStamp == time && !cur_sysex && !new_sysex &&
        (size_t)curPacket->length + nData <= 256u) {
        uintptr_t tail = (uintptr_t)&curPacket->data[curPacket->length];
        if (tail <= end && nData <= (size_t)(end - tail)) {
            if (nData > 0) {
                memcpy(&curPacket->data[curPacket->length], data, nData);
            }
            curPacket->length = (UInt16)(curPacket->length + nData);
            return curPacket;
        }
        return NULL;
    }

    MIDIPacket *next = MIDIPacketNext(curPacket);
    uintptr_t next_addr = (uintptr_t)next;
    if (next_addr < start || next_addr > end) {
        return NULL;
    }
    if (hdr_size + nData > (size_t)(end - next_addr)) {
        return NULL;
    }

    next->timeStamp = time;
    next->length = (UInt16)nData;
    if (nData > 0) {
        memcpy(next->data, data, nData);
    }
    pktlist->numPackets++;
    return next;
}
