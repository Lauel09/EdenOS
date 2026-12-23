/* SPDX-License-Identifier: MPL-2.0
 * app_shared_carbon_events_test.c -- Differential parity test for Carbon Event
 * Manager parameter storage, LIFO handler dispatch, CallNextEventHandler,
 * re-entrant handler callbacks, and HotKey / queue lifecycle
 * (APP-SHARED-CARBON-EVENTS-1; shared by iTerm2 and VSCodium).
 */
#include <Carbon/Carbon.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;
static int g_require_live = 0;

static void check_i64(const char *key, int64_t got, int64_t want) {
    g_checks++;
    printf("CHECK %s: %lld\n", key, (long long)got);
    if (got != want) {
        g_fails++;
        fprintf(stderr, "FAIL %s: got=%lld want=%lld\n", key, (long long)got, (long long)want);
    }
}

static void check_u32(const char *key, uint32_t got, uint32_t want) {
    g_checks++;
    printf("CHECK %s: 0x%08x\n", key, got);
    if (got != want) {
        g_fails++;
        fprintf(stderr, "FAIL %s: got=0x%08x want=0x%08x\n", key, got, want);
    }
}

typedef struct DispatchState {
    char order[32];
    size_t order_len;
    EventHandlerRef self_remove_ref;
    EventHotKeyID seen_hkid;
    OSStatus reentrant_get_rc;
    OSStatus reentrant_reg_rc;
    OSStatus reentrant_unreg_rc;
    OSStatus reentrant_remove_rc;
    OSStatus next_handler_rc;
} DispatchState;

static void record_step(DispatchState *st, char c) {
    if (st->order_len + 1 < sizeof(st->order)) {
        st->order[st->order_len++] = c;
        st->order[st->order_len] = '\0';
    }
}

static OSStatus handler_a(EventHandlerCallRef next_ref, EventRef event, void *user_data) {
    (void)next_ref;
    DispatchState *st = (DispatchState *)user_data;
    record_step(st, 'A');

    EventHotKeyID got_id;
    memset(&got_id, 0, sizeof(got_id));
    EventParamType actual_type = 0;
    ByteCount actual_size = 0;
    st->reentrant_get_rc = GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID,
                                             &actual_type, sizeof(got_id), &actual_size, &got_id);
    st->seen_hkid = got_id;

    EventHotKeyRef tmp_hk = NULL;
    EventHotKeyID tmp_id = {0x544d5031U, 77U}; /* 'TMP1' */
    st->reentrant_reg_rc = RegisterEventHotKey(0x26U, cmdKey | optionKey, tmp_id,
                                               GetApplicationEventTarget(), 0, &tmp_hk);
    if (tmp_hk != NULL) {
        st->reentrant_unreg_rc = UnregisterEventHotKey(tmp_hk);
    } else {
        st->reentrant_unreg_rc = st->reentrant_reg_rc;
    }
    return noErr;
}

static OSStatus handler_b_fallthrough(EventHandlerCallRef next_ref, EventRef event,
                                      void *user_data) {
    (void)next_ref;
    (void)event;
    DispatchState *st = (DispatchState *)user_data;
    record_step(st, 'B');
    return eventNotHandledErr;
}

static OSStatus handler_c_chain_and_self_remove(EventHandlerCallRef next_ref, EventRef event,
                                                void *user_data) {
    DispatchState *st = (DispatchState *)user_data;
    record_step(st, 'C');
    st->next_handler_rc = CallNextEventHandler(next_ref, event);
    if (st->self_remove_ref != NULL) {
        EventHandlerRef to_remove = st->self_remove_ref;
        st->self_remove_ref = NULL;
        st->reentrant_remove_rc = RemoveEventHandler(to_remove);
    }
    return st->next_handler_rc;
}

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--require-live") == 0) {
            g_require_live = 1;
        }
    }

    EventTargetRef app_target = GetApplicationEventTarget();
    EventTargetRef disp_target = GetEventDispatcherTarget();
    check_i64("app_target_nonnull", app_target != NULL ? 1 : 0, 1);
    check_i64("disp_target_nonnull", disp_target != NULL ? 1 : 0, 1);
    check_i64("targets_distinct", app_target != disp_target ? 1 : 0, 1);

    /* 1. CreateEvent / GetEventClass / GetEventKind / RetainEvent / ReleaseEvent */
    EventRef ev = NULL;
    OSStatus rc =
        CreateEvent(NULL, kEventClassKeyboard, kEventHotKeyPressed, 0.0, kEventAttributeNone, &ev);
    check_i64("create_event_rc", rc, noErr);
    check_i64("create_event_nonnull", ev != NULL ? 1 : 0, 1);
    check_u32("event_class", GetEventClass(ev), kEventClassKeyboard);
    check_u32("event_kind", GetEventKind(ev), kEventHotKeyPressed);
    check_i64("retain_count_initial", (int64_t)GetEventRetainCount(ev), 1);

    EventRef retained = RetainEvent(ev);
    check_i64("retain_returns_same", retained == ev ? 1 : 0, 1);
    check_i64("retain_count_after_retain", (int64_t)GetEventRetainCount(ev), 2);
    ReleaseEvent(ev);
    check_i64("retain_count_after_release", (int64_t)GetEventRetainCount(ev), 1);

    /* 2. Parameter error paths before setting */
    EventParamType actual_type = 0;
    ByteCount actual_size = 0;
    EventHotKeyID hk_out;
    memset(&hk_out, 0, sizeof(hk_out));

    rc = GetEventParameter(NULL, kEventParamDirectObject, typeEventHotKeyID, &actual_type,
                           sizeof(hk_out), &actual_size, &hk_out);
    check_i64("get_param_null_event_rc", rc, paramErr);

    rc = GetEventParameter(ev, kEventParamDirectObject, typeEventHotKeyID, &actual_type,
                           sizeof(hk_out), &actual_size, &hk_out);
    check_i64("get_param_missing_rc", rc, eventParameterNotFoundErr);

    /* 3. SetEventParameter + GetEventParameter (exact, wildcard, size-query, truncation, mismatch, overwrite) */
    EventHotKeyID hk_in = {0x4954524dU, 42U}; /* 'ITRM', 42 */
    rc = SetEventParameter(ev, kEventParamDirectObject, typeEventHotKeyID, sizeof(hk_in), &hk_in);
    check_i64("set_param_hkid_rc", rc, noErr);

    actual_type = 0;
    actual_size = 0;
    memset(&hk_out, 0, sizeof(hk_out));
    rc = GetEventParameter(ev, kEventParamDirectObject, typeEventHotKeyID, &actual_type,
                           sizeof(hk_out), &actual_size, &hk_out);
    check_i64("get_param_exact_rc", rc, noErr);
    check_u32("get_param_exact_type", actual_type, typeEventHotKeyID);
    check_i64("get_param_exact_size", (int64_t)actual_size, (int64_t)sizeof(EventHotKeyID));
    check_u32("get_param_exact_sig", hk_out.signature, hk_in.signature);
    check_u32("get_param_exact_id", hk_out.id, hk_in.id);

    /* Wildcard type: macOS supports typeWildCard for type/size query (outData==NULL), returns paramErr with outData!=NULL */
    actual_type = 0;
    actual_size = 0;
    rc = GetEventParameter(ev, kEventParamDirectObject, typeWildCard, &actual_type, 0, &actual_size,
                           NULL);
    check_i64("get_param_wildcard_query_rc", rc, noErr);
    check_u32("get_param_wildcard_query_type", actual_type, typeEventHotKeyID);
    check_i64("get_param_wildcard_query_size", (int64_t)actual_size,
              (int64_t)sizeof(EventHotKeyID));

    actual_type = 0;
    actual_size = 0;
    memset(&hk_out, 0, sizeof(hk_out));
    rc = GetEventParameter(ev, kEventParamDirectObject, typeWildCard, &actual_type, sizeof(hk_out),
                           &actual_size, &hk_out);
    check_i64("get_param_wildcard_data_rc", rc, paramErr);

    /* Non-coercible mismatched type returns errAECoercionFail (-1700) */
    rc = GetEventParameter(ev, kEventParamDirectObject, 0x7a7a7a7aU, /* 'zzzz' */
                           NULL, sizeof(hk_out), NULL, &hk_out);
    check_i64("get_param_mismatch_rc", rc, errAECoercionFail);

    /* Exact-type size query (outData == NULL, inBufferSize == 0) */
    actual_type = 0;
    actual_size = 0;
    rc = GetEventParameter(ev, kEventParamDirectObject, typeEventHotKeyID, &actual_type, 0,
                           &actual_size, NULL);
    check_i64("get_param_size_query_rc", rc, noErr);
    check_u32("get_param_size_query_type", actual_type, typeEventHotKeyID);
    check_i64("get_param_size_query_size", (int64_t)actual_size, (int64_t)sizeof(EventHotKeyID));

    /* Truncated buffer read (4 bytes of an 8-byte payload) */
    uint8_t trunc_buf[8];
    memset(trunc_buf, 0xaa, sizeof(trunc_buf));
    actual_size = 0;
    rc = GetEventParameter(ev, kEventParamDirectObject, typeEventHotKeyID, NULL, 4, &actual_size,
                           trunc_buf);
    check_i64("get_param_trunc_rc", rc, noErr);
    check_i64("get_param_trunc_actual_size", (int64_t)actual_size, (int64_t)sizeof(EventHotKeyID));
    check_i64("get_param_trunc_prefix_ok", memcmp(trunc_buf, &hk_in, 4) == 0 ? 1 : 0, 1);
    check_i64("get_param_trunc_guard_ok", trunc_buf[4] == 0xaa ? 1 : 0, 1);

    /* Overwrite parameter with new value */
    const uint32_t custom_name = 0x74657374U; /* 'test' */
    const uint32_t custom_type = 0x6d616763U; /* 'magc' */
    uint32_t v1 = 0x11223344U;
    uint32_t v2 = 0x55667788U;
    uint32_t v_out = 0;
    check_i64("set_custom_v1_rc", SetEventParameter(ev, custom_name, custom_type, sizeof(v1), &v1),
              noErr);
    check_i64("set_custom_v2_rc", SetEventParameter(ev, custom_name, custom_type, sizeof(v2), &v2),
              noErr);
    rc = GetEventParameter(ev, custom_name, custom_type, NULL, sizeof(v_out), &actual_size, &v_out);
    check_i64("get_custom_v2_rc", rc, noErr);
    check_u32("get_custom_v2_val", v_out, v2);

    /* 4. Handler Dispatch: LIFO, fallthrough, CallNextEventHandler, re-entrancy on kEventClassKeyboard/kEventHotKeyPressed */
    check_i64("send_null_event_rc", SendEventToEventTarget(NULL, app_target), eventNotHandledErr);
    check_i64("send_null_target_rc", SendEventToEventTarget(ev, NULL), paramErr);
    check_i64("send_no_handler_rc", SendEventToEventTarget(ev, app_target), eventNotHandledErr);

    EventTypeSpec hk_spec = {kEventClassKeyboard, kEventHotKeyPressed};
    DispatchState st;
    memset(&st, 0, sizeof(st));
    st.reentrant_get_rc = -1;
    st.reentrant_reg_rc = -1;
    st.reentrant_unreg_rc = -1;
    st.reentrant_remove_rc = -1;
    st.next_handler_rc = -1;

    EventHandlerRef ref_a = NULL;
    EventHandlerRef ref_b = NULL;
    EventHandlerRef ref_c = NULL;
    check_i64(
        "install_a_rc",
        InstallEventHandler(app_target, NewEventHandlerUPP(handler_a), 1, &hk_spec, &st, &ref_a),
        noErr);
    check_i64("install_b_rc",
              InstallEventHandler(app_target, NewEventHandlerUPP(handler_b_fallthrough), 1,
                                  &hk_spec, &st, &ref_b),
              noErr);
    check_i64("install_c_rc",
              InstallEventHandler(app_target, NewEventHandlerUPP(handler_c_chain_and_self_remove),
                                  1, &hk_spec, &st, &ref_c),
              noErr);
    st.self_remove_ref = ref_c;

    rc = SendEventToEventTarget(ev, app_target);
    check_i64("send_chain_rc", rc, noErr);
    check_i64("dispatch_order_cba", strcmp(st.order, "CBA") == 0 ? 1 : 0, 1);
    check_i64("reentrant_get_rc", st.reentrant_get_rc, noErr);
    check_u32("reentrant_hkid_sig", st.seen_hkid.signature, hk_in.signature);
    check_u32("reentrant_hkid_id", st.seen_hkid.id, hk_in.id);
    check_i64("reentrant_remove_rc", st.reentrant_remove_rc, noErr);
    check_i64("call_next_handler_rc", st.next_handler_rc, noErr);
    {
        int reentrant_hk_ok = (st.reentrant_reg_rc == noErr && st.reentrant_unreg_rc == noErr) ||
                              (!g_require_live && st.reentrant_reg_rc == eventInternalErr);
        check_i64("reentrant_hotkey_ok", reentrant_hk_ok ? 1 : 0, 1);
    }
    if (g_require_live) {
        check_i64("reentrant_reg_live_rc", st.reentrant_reg_rc, noErr);
        check_i64("reentrant_unreg_live_rc", st.reentrant_unreg_rc, noErr);
    }

    /* Send again: C was removed re-entrantly, so order should be BA */
    st.order_len = 0;
    st.order[0] = '\0';
    rc = SendEventToEventTarget(ev, app_target);
    check_i64("send_after_self_remove_rc", rc, noErr);
    check_i64("dispatch_order_ba", strcmp(st.order, "BA") == 0 ? 1 : 0, 1);

    check_i64("remove_b_rc", RemoveEventHandler(ref_b), noErr);
    check_i64("remove_a_rc", RemoveEventHandler(ref_a), noErr);
    check_i64("send_after_all_removed_rc", SendEventToEventTarget(ev, app_target),
              eventNotHandledErr);

    /* 5. HotKey lifecycle */
    EventHotKeyRef hk_ref = NULL;
    rc = RegisterEventHotKey(0x28U, cmdKey | shiftKey, hk_in, app_target, 0, &hk_ref);
    {
        OSStatus unreg_rc = (hk_ref != NULL) ? UnregisterEventHotKey(hk_ref) : rc;
        int hk_ok = (rc == noErr && hk_ref != NULL && unreg_rc == noErr) ||
                    (!g_require_live && rc == eventInternalErr && hk_ref == NULL);
        check_i64("register_hotkey_ok", hk_ok ? 1 : 0, 1);
        if (g_require_live) {
            check_i64("register_hotkey_live_rc", rc, noErr);
            check_i64("register_hotkey_live_nonnull", hk_ref != NULL ? 1 : 0, 1);
            check_i64("unregister_hotkey_live_rc", unreg_rc, noErr);
        }
    }
    check_i64("register_hotkey_null_target_rc",
              RegisterEventHotKey(0x28U, cmdKey, hk_in, NULL, 0, &hk_ref), paramErr);
    check_i64("unregister_hotkey_null_rc", UnregisterEventHotKey(NULL), paramErr);

    /* 6. ReceiveNextEvent empty queue timeout & invalid outEvent */
    EventRef next_ev = (EventRef)(uintptr_t)0x1;
    rc = ReceiveNextEvent(1, &hk_spec, 0.0, true, &next_ev);
    check_i64("receive_next_timeout_rc", rc, eventLoopTimedOutErr);
    check_i64("receive_next_null_out_rc", ReceiveNextEvent(1, &hk_spec, 0.0, true, NULL), paramErr);

    ReleaseEvent(ev);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-CARBON-EVENTS-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
