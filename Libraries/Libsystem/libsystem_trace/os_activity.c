/* SPDX-License-Identifier: MPL-2.0 */
#include "activity.h"
#include "log_internal.h"
#include <objc/runtime.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct os_activity_s {
    void *isa;
    uintptr_t os_obj_refcnt;
    os_activity_id_t aid;
    char *description;
    struct os_activity_s *parent;
    uint32_t flags;
};

struct os_activity_s _os_activity_none;
struct os_activity_s _os_activity_current;

static pthread_once_t activity_class_once = PTHREAD_ONCE_INIT;
static Class activity_class = Nil;
static uint64_t next_aid;
static _Thread_local struct os_activity_s *tls_current;

static void
activity_class_init(void)
{
    activity_class = objc_getClass("OS_activity");
    if (!activity_class) {
        Class super = objc_getClass("NSObject");
        activity_class = objc_allocateClassPair(super, "OS_activity", 0);
        if (activity_class)
            objc_registerClassPair(activity_class);
    }
    _os_activity_none.isa = activity_class;
    _os_activity_current.isa = activity_class;
    next_aid = 0x8000000000000000ULL | ((uint64_t)getpid() << 20);
}

static struct os_activity_s *
resolve(os_activity_t activity)
{
    if ((struct os_activity_s *)activity == &_os_activity_current)
        return tls_current;
    if ((struct os_activity_s *)activity == &_os_activity_none)
        return NULL;
    return (struct os_activity_s *)activity;
}

static os_activity_t
activity_create(const char *description, os_activity_t parent, os_activity_flag_t flags)
{
    pthread_once(&activity_class_once, activity_class_init);

    struct os_activity_s *parent_activity = resolve(parent);
    if ((flags & OS_ACTIVITY_FLAG_IF_NONE_PRESENT) && parent_activity)
        return (os_activity_t)parent_activity;

    struct os_activity_s *activity = calloc(1, sizeof(struct os_activity_s));
    if (!activity)
        return OS_ACTIVITY_NONE;
    activity->isa = activity_class;
    activity->os_obj_refcnt = 1;
    activity->aid = __atomic_add_fetch(&next_aid, 1, __ATOMIC_RELAXED);
    activity->description = description ? strdup(description) : NULL;
    activity->parent = (flags & OS_ACTIVITY_FLAG_DETACHED) ? NULL : parent_activity;
    activity->flags = flags;

    uint64_t parent_aid = activity->parent ? activity->parent->aid : 0;
    _libtrace_emit_activity(activity->aid, parent_aid,
        description ? description : "");
    return (os_activity_t)activity;
}

os_activity_t
_os_activity_create(void *dso, const char *description, os_activity_t activity,
    os_activity_flag_t flags)
{
    (void)dso;
    return activity_create(description, activity, flags);
}

os_activity_t
_os_activity_create_impl(void *dso, const char *description, os_activity_t activity,
    os_activity_flag_t flags)
{
    (void)dso;
    return activity_create(description, activity, flags);
}

os_activity_id_t
os_activity_get_identifier(os_activity_t activity, os_activity_id_t *parent_id)
{
    struct os_activity_s *a = resolve(activity);
    if (!a) {
        if (parent_id)
            *parent_id = 0;
        return 0;
    }
    if (parent_id)
        *parent_id = a->parent ? a->parent->aid : 0;
    return a->aid;
}

void
os_activity_scope_enter(os_activity_t activity, os_activity_scope_state_t state)
{
    struct os_activity_s *a = resolve(activity);
    if (!state)
        return;
    state->opaque[0] = a ? a->aid : 0;
    state->opaque[1] = (uint64_t)(uintptr_t)tls_current;
    tls_current = a;
}

void
os_activity_scope_leave(os_activity_scope_state_t state)
{
    if (!state)
        return;
    uint64_t cur_aid = tls_current ? tls_current->aid : 0;
    if (cur_aid == state->opaque[0]) {
        tls_current = (struct os_activity_s *)(uintptr_t)state->opaque[1];
        state->opaque[0] = 0;
        state->opaque[1] = 0;
    }
}

void
os_activity_apply(os_activity_t activity, os_block_t block)
{
    struct os_activity_scope_state_s state;
    os_activity_scope_enter(activity, &state);
    if (block)
        block();
    os_activity_scope_leave(&state);
}

void
os_activity_apply_f(os_activity_t activity, void *context, os_function_t function)
{
    struct os_activity_scope_state_s state;
    os_activity_scope_enter(activity, &state);
    if (function)
        function(context);
    os_activity_scope_leave(&state);
}

void
_os_activity_initiate(void *dso, const char *description,
    os_activity_flag_t flags, os_block_t activity_block)
{
    os_activity_t activity = _os_activity_create(dso, description,
        OS_ACTIVITY_CURRENT, flags);
    os_activity_apply(activity, activity_block);
}

void
_os_activity_initiate_f(void *dso, const char *description,
    os_activity_flag_t flags, void *context, os_function_t function)
{
    os_activity_t activity = _os_activity_create(dso, description,
        OS_ACTIVITY_CURRENT, flags);
    os_activity_apply_f(activity, context, function);
}

os_activity_t
_os_activity_start(void *dso, const char *description, os_activity_flag_t flags)
{
    (void)dso;
    (void)description;
    (void)flags;
    return NULL;
}

void
os_activity_end(os_activity_t activity)
{
    (void)activity;
}

unsigned int
os_activity_get_active(os_activity_id_t *entries, unsigned int *count)
{
    unsigned int n = 0;
    unsigned int max = count ? *count : 0;
    for (struct os_activity_s *a = tls_current; a && n < max; a = a->parent)
        entries[n++] = a->aid;
    if (count)
        *count = n;
    return n;
}

void
_os_activity_label_useraction(void *dso, const char *name)
{
    (void)dso;
    uint64_t parent_aid = 0;
    uint64_t aid = os_activity_get_identifier(OS_ACTIVITY_CURRENT, &parent_aid);
    _libtrace_emit_activity(aid, parent_aid, name ? name : "");
}

void
_os_activity_set_breadcrumb(void *dso, const char *name)
{
    (void)dso;
    uint64_t parent_aid = 0;
    uint64_t aid = os_activity_get_identifier(OS_ACTIVITY_CURRENT, &parent_aid);
    _libtrace_emit_activity(aid, parent_aid, name ? name : "");
}
