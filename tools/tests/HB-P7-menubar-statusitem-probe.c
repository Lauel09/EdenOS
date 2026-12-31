/* SPDX-License-Identifier: MPL-2.0
 * tools/tests/HB-P7-menubar-statusitem-probe.c
 *
 * Automated guest verification probe for P7-T9:
 *   1. SUI_SERVICE_LIVE
 *   2. SUI_AUDIO_LIVE_SYNC
 *   3. SUI_STATUSITEM_LIFECYCLE
 *   4. SUI_DEAD_CLIENT_REAP
 *   5. SUI_APPEARANCE_TOGGLE
 *   6. SUI_MENUBAR_CLICK_TO_SWITCH
 *   7. SUI_HELP_MENU_HITTEST
 *   8. SUI_EDEN_SETTINGS_ACTION
 *   9. SUI_DISPLAY_GEOMETRY_ALIGN
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <math.h>
#include <signal.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <CoreAudio/CoreAudio.h>
#include "../../include/eden/HarmonyMetrics.h"
#include "../../CoreServices/SkyLightServer/CARenderProto.h"
#include "../../CoreServices/SystemUIServer/StatusBarIPC.h"

#ifndef SUI_ACT_ACTIVATE_MENU_ROW
#define SUI_ACT_ACTIVATE_MENU_ROW 12u
#endif

static int g_fails = 0;

static void report_check(const char *name, int ok, const char *detail)
{
    if (ok) {
        printf("PASS  %s (%s)\n", name, detail ? detail : "ok");
    } else {
        printf("FAIL  %s (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
    fflush(stdout);
}

static uint64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ull + (uint64_t)ts.tv_nsec / 1000000ull;
}

static mach_port_t lookup_sui(void)
{
    mach_port_t p = MACH_PORT_NULL;
    for (int i = 0; i < 40; i++) {
        if (bootstrap_look_up(bootstrap_port, EDEN_SUI_SERVICE_NAME, &p) == KERN_SUCCESS &&
            p != MACH_PORT_NULL)
            return p;
        usleep(100000);
    }
    return MACH_PORT_NULL;
}

static int sui_query(mach_port_t sui, sui_msg_query_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    sui_msg_query_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = sui;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = SUI_MSG_QUERY;

    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
        struct {
            sui_msg_query_rep_t rep;
            mach_msg_trailer_t trailer;
        } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
            *out = rbuf.rep;
            rc = rbuf.rep.status;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static int sui_query_ex(mach_port_t sui, sui_msg_query_ex_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    sui_msg_query_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = sui;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = SUI_MSG_QUERY_EX;

    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
        struct {
            sui_msg_query_ex_rep_t rep;
            mach_msg_trailer_t trailer;
        } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
            *out = rbuf.rep;
            rc = rbuf.rep.status;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static int sui_query_ux(mach_port_t sui, sui_msg_query_ux_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    sui_msg_query_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = sui;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = SUI_MSG_QUERY_UX;

    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
        struct {
            sui_msg_query_ux_rep_t rep;
            mach_msg_trailer_t trailer;
        } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
            *out = rbuf.rep;
            rc = rbuf.rep.status;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static int sui_dispatch_action(mach_port_t sui, uint32_t action, uint32_t arg1,
                               int32_t arg2, float fval, sui_msg_action_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    sui_msg_action_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = sui;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = SUI_MSG_DISPATCH_ACTION;
    req.action = action;
    req.arg1 = arg1;
    req.arg2 = arg2;
    req.fval = fval;

    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, 15000, MACH_PORT_NULL) == KERN_SUCCESS) {
        struct {
            sui_msg_action_rep_t rep;
            mach_msg_trailer_t trailer;
        } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
#if defined(__x86_64__)
        const mach_msg_timeout_t rcv_to_ms = 90000;
#else
        const mach_msg_timeout_t rcv_to_ms = 20000;
#endif
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, rcv_to_ms, MACH_PORT_NULL) == KERN_SUCCESS) {
            if (out) *out = rbuf.rep;
            rc = rbuf.rep.status;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static int sui_add_item(mach_port_t sui, mach_port_t cb_port, const char *title,
                        float length, IOSurfaceRef icon_surf, sui_msg_add_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    int rc = -1;
    if (icon_surf == NULL) {
        sui_msg_add_req_t req;
        memset(&req, 0, sizeof(req));
        req.header.msgh_bits = MACH_MSGH_BITS_COMPLEX |
            MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
        req.header.msgh_size = sizeof(req);
        req.header.msgh_remote_port = sui;
        req.header.msgh_local_port = reply;
        req.header.msgh_id = SUI_MSG_ADD_ITEM;
        req.body.msgh_descriptor_count = 1;
        req.callback_port.name = cb_port;
        req.callback_port.disposition = MACH_MSG_TYPE_MAKE_SEND;
        req.callback_port.type = MACH_MSG_PORT_DESCRIPTOR;
        req.pid = (int32_t)getpid();
        req.length = length;
        req.visible = 1;
        strncpy(req.title, title, SUI_TITLE_MAX - 1);
        if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                     sizeof(req), 0, MACH_PORT_NULL, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
            struct { sui_msg_add_rep_t rep; mach_msg_trailer_t tr; } rbuf;
            memset(&rbuf, 0, sizeof(rbuf));
            if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                         0, sizeof(rbuf), reply, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
                *out = rbuf.rep;
                rc = rbuf.rep.status;
            }
        }
    } else {
        mach_port_t sport = IOSurfaceCreateMachPort(icon_surf);
        if (sport != MACH_PORT_NULL) {
            sui_msg_add_port_req_t req;
            memset(&req, 0, sizeof(req));
            req.header.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
            req.header.msgh_size = sizeof(req);
            req.header.msgh_remote_port = sui;
            req.header.msgh_local_port = reply;
            req.header.msgh_id = SUI_MSG_ADD_ITEM_PORT;
            req.body.msgh_descriptor_count = 2;
            req.callback_port.name = cb_port;
            req.callback_port.disposition = MACH_MSG_TYPE_MAKE_SEND;
            req.callback_port.type = MACH_MSG_PORT_DESCRIPTOR;
            req.icon_surface_port.name = sport;
            req.icon_surface_port.disposition = MACH_MSG_TYPE_COPY_SEND;
            req.icon_surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
            req.pid = (int32_t)getpid();
            req.length = length;
            req.visible = 1;
            strncpy(req.title, title, SUI_TITLE_MAX - 1);
            if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                         sizeof(req), 0, MACH_PORT_NULL, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
                struct { sui_msg_add_rep_t rep; mach_msg_trailer_t tr; } rbuf;
                memset(&rbuf, 0, sizeof(rbuf));
                if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                             0, sizeof(rbuf), reply, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
                    *out = rbuf.rep;
                    rc = rbuf.rep.status;
                }
            }
            mach_port_deallocate(mach_task_self(), sport);
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static int sui_update_item(mach_port_t sui, uint32_t item_id, const char *title,
                           float length, sui_msg_update_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    sui_msg_update_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = sui;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = SUI_MSG_UPDATE_ITEM;
    req.item_id = item_id;
    req.length = length;
    req.visible = 1;
    strncpy(req.title, title, SUI_TITLE_MAX - 1);
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
        struct { sui_msg_update_rep_t rep; mach_msg_trailer_t tr; } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
            *out = rbuf.rep;
            rc = rbuf.rep.status;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static int sui_remove_item(mach_port_t sui, uint32_t item_id)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    sui_msg_remove_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = sui;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = SUI_MSG_REMOVE_ITEM;
    req.item_id = item_id;
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
        struct { sui_msg_remove_rep_t rep; mach_msg_trailer_t tr; } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
            rc = rbuf.rep.status;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static AudioDeviceID get_default_output_dev(void)
{
    AudioDeviceID dev = kAudioObjectUnknown;
    UInt32 sz = sizeof(dev);
    AudioObjectPropertyAddress addr = {
        kAudioHardwarePropertyDefaultOutputDevice,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) != noErr)
        return kAudioObjectUnknown;
    return dev;
}

static int hal_get_audio(AudioDeviceID dev, float *vol, int *muted)
{
    Float32 v = -1.0f;
    UInt32 m = 0;
    UInt32 sz = sizeof(v);
    AudioObjectPropertyAddress vaddr = {
        kAudioDevicePropertyVolumeScalar,
        kAudioObjectPropertyScopeOutput,
        kAudioObjectPropertyElementMain
    };
    AudioObjectPropertyAddress maddr = {
        kAudioDevicePropertyMute,
        kAudioObjectPropertyScopeOutput,
        kAudioObjectPropertyElementMain
    };
    if (AudioObjectGetPropertyData(dev, &vaddr, 0, NULL, &sz, &v) != noErr) return -1;
    sz = sizeof(m);
    if (AudioObjectGetPropertyData(dev, &maddr, 0, NULL, &sz, &m) != noErr) return -1;
    *vol = v;
    *muted = (m != 0) ? 1 : 0;
    return 0;
}

static int hal_set_audio(AudioDeviceID dev, float vol, int muted)
{
    Float32 v = vol;
    UInt32 m = muted ? 1u : 0u;
    AudioObjectPropertyAddress vaddr = {
        kAudioDevicePropertyVolumeScalar,
        kAudioObjectPropertyScopeOutput,
        kAudioObjectPropertyElementMain
    };
    AudioObjectPropertyAddress maddr = {
        kAudioDevicePropertyMute,
        kAudioObjectPropertyScopeOutput,
        kAudioObjectPropertyElementMain
    };
    if (AudioObjectSetPropertyData(dev, &vaddr, 0, NULL, sizeof(v), &v) != noErr) return -1;
    if (AudioObjectSetPropertyData(dev, &maddr, 0, NULL, sizeof(m), &m) != noErr) return -1;
    return 0;
}

static IOSurfaceRef create_test_icon_surface(void)
{
    int w = 16, h = 16, bpe = 4, bpr = 64, pf = (int)0x42475241;
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef nW = CFNumberCreate(NULL, kCFNumberIntType, &w);
    CFNumberRef nH = CFNumberCreate(NULL, kCFNumberIntType, &h);
    CFNumberRef nBPE = CFNumberCreate(NULL, kCFNumberIntType, &bpe);
    CFNumberRef nBPR = CFNumberCreate(NULL, kCFNumberIntType, &bpr);
    CFNumberRef nPF = CFNumberCreate(NULL, kCFNumberIntType, &pf);
    CFDictionarySetValue(props, kIOSurfaceWidth, nW);
    CFDictionarySetValue(props, kIOSurfaceHeight, nH);
    CFDictionarySetValue(props, kIOSurfaceBytesPerElement, nBPE);
    CFDictionarySetValue(props, kIOSurfaceBytesPerRow, nBPR);
    CFDictionarySetValue(props, kIOSurfacePixelFormat, nPF);
    IOSurfaceRef s = IOSurfaceCreate(props);
    CFRelease(nW); CFRelease(nH); CFRelease(nBPE); CFRelease(nBPR); CFRelease(nPF);
    CFRelease(props);
    if (s && IOSurfaceLock(s, 0, NULL) == KERN_SUCCESS) {
        uint32_t *px = (uint32_t *)IOSurfaceGetBaseAddress(s);
        for (int i = 0; i < 16 * 16; i++) px[i] = 0xFF2A84F4u;
        IOSurfaceUnlock(s, 0, NULL);
    }
    return s;
}

static int lw_send_cmd(const char *cmd, char *out, size_t out_sz)
{
    if (out && out_sz > 0)
        out[0] = '\0';
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    strncpy(sa.sun_path, "/var/run/eden-loginwindow.sock", sizeof(sa.sun_path) - 1);
    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        close(fd);
        return -1;
    }
    size_t len = strlen(cmd);
    if (write(fd, cmd, len) != (ssize_t)len) {
        close(fd);
        return -1;
    }
    if (out && out_sz > 1) {
        ssize_t n = read(fd, out, out_sz - 1);
        if (n > 0) {
            out[n] = '\0';
            while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == '\r'))
                out[--n] = '\0';
        }
    }
    close(fd);
    return 0;
}

static int auth_loginwindow_session(void)
{
    char rep[256] = "";
    int connected = 0;
    for (int i = 0; i < 50; i++) {
        if (lw_send_cmd("STATUS\n", rep, sizeof(rep)) == 0) {
            connected = 1;
            break;
        }
        usleep(100000);
    }
    if (!connected) {
        printf("SUI_GATE_AUTH: no loginwindow socket (continuing)\n");
        return 0;
    }
    if (strstr(rep, "state=SESSION") != NULL) {
        printf("SUI_GATE_AUTH: already active (%s)\n", rep);
        return 0;
    }
    char auth_rep[256] = "";
    (void)lw_send_cmd("AUTH edenpass\n", auth_rep, sizeof(auth_rep));
    for (int i = 0; i < 150; i++) {
        if (lw_send_cmd("STATUS\n", rep, sizeof(rep)) == 0 &&
            strstr(rep, "state=SESSION") != NULL) {
            printf("SUI_GATE_AUTH: session ready (%s)\n", rep);
            return 0;
        }
        usleep(200000);
    }
    printf("SUI_GATE_AUTH: timeout waiting for SESSION (last='%s', auth='%s')\n", rep, auth_rep);
    return 1;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc > 1 && strcmp(argv[1], "--auth-session") == 0)
        return auth_loginwindow_session();
    mach_port_t sui = lookup_sui();
    if (sui == MACH_PORT_NULL) {
        report_check("SUI_SERVICE_LIVE", 0, "com.apple.systemuiserver not found");
        printf("HB-P7-MENUBAR-STATUSITEM-PROBE: FAILS=%d\n", g_fails);
        return 1;
    }

    AudioDeviceID dev = get_default_output_dev();

    /* ---- Check 1: SUI_SERVICE_LIVE ---- */
    {
        sui_msg_query_rep_t q;
        sui_msg_query_ex_rep_t qx;
        memset(&q, 0, sizeof(q));
        memset(&qx, 0, sizeof(qx));
        float hvol = -1.0f;
        int hmut = -1;
        int qok = 0;
        for (int attempt = 0; attempt < 30; attempt++) {
            if (sui_query(sui, &q) == 0 && sui_query_ex(sui, &qx) == 0 && qx.clock_str[0] != '\0') {
                qok = 1;
                break;
            }
            usleep(500000);
        }
        int hok = (dev != kAudioObjectUnknown && hal_get_audio(dev, &hvol, &hmut) == 0);
        int clk_ok = (strlen(qx.clock_str) >= 9 && qx.clock_str[3] == ' ' && qx.clock_str[6] == ':');
        int net_ok = (qx.ipv4_str[0] != '\0' && qx.dns_str[0] != '\0');
        int aud_ok = (hok && fabsf(qx.audio_volume - hvol) < 0.02f && qx.audio_muted == hmut);

        /* Also exercise popover open + clean dismissal (1 retry on cold TCG startup timeout) */
        sui_msg_action_rep_t ar1, ar2;
        memset(&ar1, 0, sizeof(ar1));
        memset(&ar2, 0, sizeof(ar2));
        int p1 = sui_dispatch_action(sui, SUI_ACT_OPEN_POPOVER, SUI_POPOVER_SOUND, 0, 0.0f, &ar1);
        if (p1 != 0) {
            usleep(250000);
            p1 = sui_dispatch_action(sui, SUI_ACT_OPEN_POPOVER, SUI_POPOVER_SOUND, 0, 0.0f, &ar1);
        }
        uint32_t a1 = ar1.active_popover;
        int p2 = sui_dispatch_action(sui, SUI_ACT_OPEN_POPOVER, SUI_POPOVER_NETWORK, 0, 0.0f, &ar1);
        if (p2 != 0) {
            usleep(250000);
            p2 = sui_dispatch_action(sui, SUI_ACT_OPEN_POPOVER, SUI_POPOVER_NETWORK, 0, 0.0f, &ar1);
        }
        uint32_t a2 = ar1.active_popover;
        int p3 = sui_dispatch_action(sui, SUI_ACT_OPEN_POPOVER, SUI_POPOVER_CLOCK, 0, 0.0f, &ar1);
        if (p3 != 0) {
            usleep(250000);
            p3 = sui_dispatch_action(sui, SUI_ACT_OPEN_POPOVER, SUI_POPOVER_CLOCK, 0, 0.0f, &ar1);
        }
        uint32_t a3 = ar1.active_popover;
        int p4 = sui_dispatch_action(sui, SUI_ACT_CLOSE_POPOVER, 0, 0, 0.0f, &ar2);
        if (p4 != 0) {
            usleep(250000);
            p4 = sui_dispatch_action(sui, SUI_ACT_CLOSE_POPOVER, 0, 0, 0.0f, &ar2);
        }
        uint32_t a4 = ar2.active_popover;
        int pop_ok = (p1 == 0 && a1 == SUI_POPOVER_SOUND && p2 == 0 && a2 == SUI_POPOVER_NETWORK &&
                      p3 == 0 && a3 == SUI_POPOVER_CLOCK && p4 == 0 && a4 == SUI_POPOVER_NONE);

        char det[256];
        snprintf(det, sizeof(det),
                 "clock='%s' ipv4='%s' dns='%s' vol=%.2f/%.2f muted=%d/%d pop=%d(%d/%u,%d/%u,%d/%u,%d/%u)",
                 qx.clock_str, qx.ipv4_str, qx.dns_str, qx.audio_volume, hvol, qx.audio_muted, hmut,
                 pop_ok, p1, a1, p2, a2, p3, a3, p4, a4);
        report_check("SUI_SERVICE_LIVE", qok && clk_ok && net_ok && aud_ok && pop_ok, det);
    }

    /* ---- Check 2: SUI_AUDIO_LIVE_SYNC ---- */
    {
        float orig_vol = 0.75f;
        int orig_mut = 0;
        int ok = 0;
        char det[256] = "hal unavailable";
        if (dev != kAudioObjectUnknown && hal_get_audio(dev, &orig_vol, &orig_mut) == 0) {
            sui_msg_query_ex_rep_t q0, q1;
            sui_query_ex(sui, &q0);

            /* External HAL mutation -> SystemUIServer live listener sync */
            hal_set_audio(dev, 0.42f, 1);
            int synced_ext = 0;
            for (int i = 0; i < 25; i++) {
                usleep(25000);
                if (sui_query_ex(sui, &q1) == 0 &&
                    fabsf(q1.audio_volume - 0.42f) < 0.02f && q1.audio_muted == 1) {
                    synced_ext = 1;
                    break;
                }
            }

            /* Reverse: SystemUIServer IPC mutation -> HAL live state */
            sui_msg_action_rep_t ar;
            int rev_ipc = (sui_dispatch_action(sui, SUI_ACT_SET_VOLUME, 0, 0, 0.68f, &ar) == 0 &&
                           sui_dispatch_action(sui, SUI_ACT_SET_MUTE, 0, 0, 0.0f, &ar) == 0);
            float rvol = -1.0f;
            int rmut = -1;
            int synced_rev = (rev_ipc && hal_get_audio(dev, &rvol, &rmut) == 0 &&
                              fabsf(rvol - 0.68f) < 0.02f && rmut == 0);

            /* Restore original HAL mixer state */
            hal_set_audio(dev, orig_vol, orig_mut);

            ok = synced_ext && synced_rev;
            snprintf(det, sizeof(det), "ext_sync=%d(cb=%u->%u) rev_sync=%d(vol=%.2f mut=%d)",
                     synced_ext, q0.audio_callback_count, q1.audio_callback_count,
                     synced_rev, rvol, rmut);
        }
        report_check("SUI_AUDIO_LIVE_SYNC", ok, det);
    }

    /* ---- Check 3: SUI_STATUSITEM_LIFECYCLE ---- */
    {
        mach_port_t cb1 = MACH_PORT_NULL, cb2 = MACH_PORT_NULL;
        mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &cb1);
        mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &cb2);
        IOSurfaceRef iconSurf = create_test_icon_surface();
        uint32_t iconSid = iconSurf ? IOSurfaceGetID(iconSurf) : 0;

        sui_msg_add_rep_t a1, a2;
        int r1 = sui_add_item(sui, cb1, "Alpha", 0.0f, NULL, &a1);
        int r2 = sui_add_item(sui, cb2, "Beta", 0.0f, iconSurf, &a2);

        sui_msg_query_rep_t q;
        int qok = (sui_query(sui, &q) == 0);
        int found1 = -1, found2 = -1;
        for (uint32_t i = 0; i < q.item_count; i++) {
            if (q.item_ids[i] == a1.item_id) found1 = (int)i;
            if (q.item_ids[i] == a2.item_id) found2 = (int)i;
        }
        int non_overlap = 0;
        if (found1 >= 0 && found2 >= 0) {
            int x1 = q.item_x[found1], w1 = q.item_w[found1];
            int x2 = q.item_x[found2], w2 = q.item_w[found2];
            non_overlap = (w1 > 0 && w2 > 0 && (x1 + w1 <= x2 || x2 + w2 <= x1));
        }

        /* Update item 1 title & length */
        sui_msg_update_rep_t u1;
        int upd_ok = (sui_update_item(sui, a1.item_id, "AlphaUpd", 96.0f, &u1) == 0 && u1.screen_w >= 96);

        /* Dispatch click on item 1 -> receive SUI_MSG_ITEM_CLICKED on cb1 */
        sui_msg_action_rep_t act;
        int clk_send = (sui_dispatch_action(sui, SUI_ACT_CLICK_ITEM, a1.item_id, 0, 0.0f, &act) == 0);
        struct {
            sui_msg_clicked_t msg;
            mach_msg_trailer_t tr;
        } cbuf;
        memset(&cbuf, 0, sizeof(cbuf));
        int clk_recv = (clk_send &&
                        mach_msg(&cbuf.msg.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                                 0, sizeof(cbuf), cb1, 1000, MACH_PORT_NULL) == KERN_SUCCESS &&
                        cbuf.msg.header.msgh_id == SUI_MSG_ITEM_CLICKED &&
                        cbuf.msg.item_id == a1.item_id);

        /* Remove item 1, verify removed while item 2 remains, then remove item 2 */
        int rem1 = (sui_remove_item(sui, a1.item_id) == 0);
        sui_msg_query_rep_t qafter;
        int q2ok = (sui_query(sui, &qafter) == 0);
        int still1 = 0, still2 = 0;
        for (uint32_t i = 0; i < qafter.item_count; i++) {
            if (qafter.item_ids[i] == a1.item_id) still1 = 1;
            if (qafter.item_ids[i] == a2.item_id) still2 = 1;
        }
        int rem2 = (sui_remove_item(sui, a2.item_id) == 0);

        char det[256];
        snprintf(det, sizeof(det), "add=%d/%d non_overlap=%d upd=%d(w=%d) click=%d rem=%d/%d(s1=%d,s2=%d) sid=%u",
                 r1 == 0, r2 == 0, non_overlap, upd_ok, u1.screen_w, clk_recv, rem1, rem2, still1, still2, iconSid);
        report_check("SUI_STATUSITEM_LIFECYCLE",
                     r1 == 0 && r2 == 0 && qok && non_overlap && upd_ok && clk_recv &&
                     rem1 && q2ok && !still1 && still2 && rem2, det);

        if (iconSurf) CFRelease(iconSurf);
        mach_port_destroy(mach_task_self(), cb1);
        mach_port_destroy(mach_task_self(), cb2);
    }

    /* ---- Check 4: SUI_DEAD_CLIENT_REAP ---- */
    {
        sui_msg_query_ex_rep_t qbefore;
        sui_query_ex(sui, &qbefore);

        int pfd[2];
        int ok = 0;
        char det[256] = "pipe/fork failed";
        if (pipe(pfd) == 0) {
            pid_t ch = fork();
            if (ch == 0) {
                close(pfd[0]);
                mach_port_t csui = lookup_sui();
                mach_port_t ccb = MACH_PORT_NULL;
                mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &ccb);
                sui_msg_add_rep_t arep;
                memset(&arep, 0, sizeof(arep));
                uint32_t cid_out = 0;
                if (csui != MACH_PORT_NULL && sui_add_item(csui, ccb, "GhostApp", 0.0f, 0, &arep) == 0)
                    cid_out = arep.item_id;
                (void)write(pfd[1], &cid_out, sizeof(cid_out));
                close(pfd[1]);
                for (;;) pause();
                _exit(0);
            } else if (ch > 0) {
                close(pfd[1]);
                uint32_t ghost_id = 0;
                ssize_t nr = read(pfd[0], &ghost_id, sizeof(ghost_id));
                close(pfd[0]);

                int seen_alive = 0;
                if (nr == (ssize_t)sizeof(ghost_id) && ghost_id != 0) {
                    sui_msg_query_rep_t qa;
                    if (sui_query(sui, &qa) == 0) {
                        for (uint32_t i = 0; i < qa.item_count; i++)
                            if (qa.item_ids[i] == ghost_id) seen_alive = 1;
                    }
                }

                uint64_t t0 = now_ms();
                kill(ch, SIGKILL);
                int status = 0;
                waitpid(ch, &status, 0);

                int reaped = 0;
                uint64_t reap_ms = 9999;
                sui_msg_query_ex_rep_t qafter;
                memset(&qafter, 0, sizeof(qafter));
                for (int i = 0; i < 25; i++) {
                    if (sui_query_ex(sui, &qafter) == 0) {
                        int present = 0;
                        for (uint32_t j = 0; j < qafter.item_count; j++)
                            if (qafter.item_ids[j] == ghost_id) present = 1;
                        if (!present && qafter.dead_reap_count > qbefore.dead_reap_count) {
                            reaped = 1;
                            reap_ms = now_ms() - t0;
                            break;
                        }
                    }
                    usleep(20000);
                }
#if defined(__x86_64__)
                const uint64_t reap_budget_ms = 2000;
#else
                const uint64_t reap_budget_ms = 500;
#endif
                ok = (ghost_id != 0 && seen_alive && reaped && reap_ms < reap_budget_ms);
                snprintf(det, sizeof(det), "ghost_id=%u alive=%d reaped=%d reap_ms=%llu count=%u->%u",
                         ghost_id, seen_alive, reaped, (unsigned long long)reap_ms,
                         qbefore.dead_reap_count, qafter.dead_reap_count);
            }
        }
        report_check("SUI_DEAD_CLIENT_REAP", ok, det);
    }

    /* ---- Check 5: SUI_APPEARANCE_TOGGLE ---- */
    {
        sui_msg_query_ex_rep_t q0, q1, q2;
        int ok = 0;
        char det[256] = "query failed";
        if (sui_query_ex(sui, &q0) == 0) {
            int orig_dark = q0.dark_mode;
            int target_dark = !orig_dark;

            /* External toggle via NSGlobalDomain + AppleInterfaceThemeChangedNotification */
            CFTypeRef val = target_dark ? (CFTypeRef)CFSTR("Dark") : NULL;
            CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), val,
                                  kCFPreferencesAnyApplication,
                                  kCFPreferencesCurrentUser,
                                  kCFPreferencesAnyHost);
            CFPreferencesSynchronize(kCFPreferencesAnyApplication,
                                     kCFPreferencesCurrentUser,
                                     kCFPreferencesAnyHost);
            CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
            if (dist != NULL) {
                CFNotificationCenterPostNotification(
                    dist, CFSTR("AppleInterfaceThemeChangedNotification"),
                    NULL, NULL, true);
            }

            int saw_ext = 0;
            for (int i = 0; i < 20; i++) {
                usleep(50000);
                if (sui_query_ex(sui, &q1) == 0 && q1.dark_mode == target_dark) {
                    saw_ext = 1;
                    break;
                }
            }

            /* Toggle back via SystemUIServer's built-in Appearance quick-toggle */
            sui_msg_action_rep_t ar;
            int tog_ok = (sui_dispatch_action(sui, SUI_ACT_TOGGLE_APPEARANCE, 0, 0, 0.0f, &ar) == 0 &&
                          ar.dark_mode == orig_dark);
            int q2ok = (sui_query_ex(sui, &q2) == 0 && q2.dark_mode == orig_dark);

            ok = (saw_ext && tog_ok && q2ok);
            snprintf(det, sizeof(det), "orig=%d target=%d ext_saw=%d tog_back=%d final=%d",
                     orig_dark, target_dark, saw_ext, tog_ok, q2.dark_mode);
        }
        report_check("SUI_APPEARANCE_TOGGLE", ok, det);
    }

    /* ---- Check 6: SUI_MENUBAR_CLICK_TO_SWITCH (P1-LIVE-16) ---- */
    {
        sui_msg_query_ux_rep_t u0, u1;
        sui_msg_action_rep_t ar;
        int ok = 0;
        char det[256] = "query_ux failed";
        memset(&u0, 0, sizeof(u0));
        memset(&u1, 0, sizeof(u1));
        if (sui_query_ux(sui, &u0) == 0 && u0.menubar_title_count >= 6) {
            uint32_t sw0 = u0.menu_switch_count;
            int steps_ok = (sui_dispatch_action(sui, SUI_ACT_OPEN_MENU, 0, 0, 0.0f, &ar) == 0);
            uint32_t switched = 0;
            for (uint32_t idx = 1; steps_ok && idx < u0.menubar_title_count; idx++) {
                if (sui_dispatch_action(sui, SUI_ACT_SCRUB_MENU, idx, 0, 0.0f, &ar) != 0 ||
                    sui_query_ux(sui, &u1) != 0 ||
                    u1.active_menu_idx != (int32_t)idx) {
                    steps_ok = 0;
                    break;
                }
                switched++;
            }
            int dis_ok = (sui_dispatch_action(sui, SUI_ACT_DISMISS_ALL, 0, 0, 0.0f, &ar) == 0 &&
                          sui_query_ux(sui, &u1) == 0 && u1.active_menu_idx == -1);
            ok = (steps_ok && dis_ok && u1.menu_switch_count >= sw0 + switched);
            snprintf(det, sizeof(det), "titles=%u switched=%u sw=%u->%u dismiss=%d",
                     u0.menubar_title_count, switched, sw0, u1.menu_switch_count, dis_ok);
        }
        report_check("SUI_MENUBAR_CLICK_TO_SWITCH", ok, det);
    }

    /* ---- Check 7: SUI_HELP_MENU_HITTEST (P1-LIVE-22) ---- */
    {
        sui_msg_query_ex_rep_t qx;
        sui_msg_query_ux_rep_t u0, u1;
        sui_msg_action_rep_t ar;
        int ok = 0;
        char det[256] = "Help menu not found";
        memset(&qx, 0, sizeof(qx));
        memset(&u0, 0, sizeof(u0));
        memset(&u1, 0, sizeof(u1));
        if (sui_query_ex(sui, &qx) == 0 && sui_query_ux(sui, &u0) == 0 && u0.menubar_title_count >= 2) {
            int help_idx = -1;
            int mono_ok = 1;
            for (uint32_t i = 0; i < u0.menubar_title_count && i < SUI_MAX_MENUBAR_TITLES; i++) {
                if (i > 0 && u0.menubar_x[i] < u0.menubar_x[i - 1] + u0.menubar_w[i - 1])
                    mono_ok = 0;
                if (strcasecmp(u0.menubar_titles[i], "Help") == 0)
                    help_idx = (int)i;
            }
            if (help_idx >= 0) {
                int hx = u0.menubar_x[help_idx];
                int hw = u0.menubar_w[help_idx];
                int hit_ok = (hw >= (int)HM_MIN_HIT_TARGET_PT && hx > 0 && hx + hw <= qx.strip_x);
                int open_ok = (sui_dispatch_action(sui, SUI_ACT_OPEN_MENU, (uint32_t)help_idx, 0, 0.0f, &ar) == 0 &&
                               sui_query_ux(sui, &u1) == 0 &&
                               u1.active_menu_idx == help_idx &&
                               strcasecmp(u1.active_menu_title, "Help") == 0 &&
                               u1.menu_popup_w > 0 && u1.menu_popup_h > 0);
                (void)sui_dispatch_action(sui, SUI_ACT_DISMISS_ALL, 0, 0, 0.0f, &ar);
                ok = (mono_ok && hit_ok && open_ok);
                snprintf(det, sizeof(det), "idx=%d x=%d w=%d strip_x=%d mono=%d open=%d pop=%dx%d",
                         help_idx, hx, hw, qx.strip_x, mono_ok, open_ok, u1.menu_popup_w, u1.menu_popup_h);
            }
        }
        report_check("SUI_HELP_MENU_HITTEST", ok, det);
    }

    /* ---- Check 8: SUI_EDEN_SETTINGS_ACTION (P1-LIVE-16) ---- */
    {
        sui_msg_action_rep_t ar;
        sui_msg_query_ux_rep_t u1;
        int ok = 0;
        char det[256] = "action dispatch failed";
        memset(&ar, 0, sizeof(ar));
        memset(&u1, 0, sizeof(u1));
        int open_ok = (sui_dispatch_action(sui, SUI_ACT_OPEN_MENU, 0, 0, 0.0f, &ar) == 0);
        /* Row 2 in Eden menu is "System Settings..." */
        int act_ok = (open_ok &&
                      sui_dispatch_action(sui, SUI_ACT_ACTIVATE_MENU_ROW, 2, 0, 0.0f, &ar) == 0 &&
                      ar.status == 0);
        int closed_ok = (sui_query_ux(sui, &u1) == 0 && u1.active_menu_idx == -1);
        ok = (open_ok && act_ok && closed_ok);
        snprintf(det, sizeof(det), "open=%d act=%d(status=%d) closed=%d",
                 open_ok, act_ok, ar.status, closed_ok);
        report_check("SUI_EDEN_SETTINGS_ACTION", ok, det);
    }

    /* ---- Check 9: SUI_DISPLAY_GEOMETRY_ALIGN (P1-LIVE-24 / P0-LIVE-11) ---- */
    {
        sui_msg_query_rep_t q;
        memset(&q, 0, sizeof(q));
        int ok = 0;
        char det[256] = "query failed";
        mach_port_t ca = MACH_PORT_NULL;
        int disp_w_px = 0, disp_h_px = 0;
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &ca) == KERN_SUCCESS &&
            ca != MACH_PORT_NULL) {
            mach_port_t rp = MACH_PORT_NULL;
            if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp) == KERN_SUCCESS) {
                union {
                    ca_msg_desktop_ctrl_req_t req;
                    ca_msg_desktop_ctrl_rep_t rep;
                    uint8_t pad[sizeof(ca_msg_desktop_ctrl_rep_t) + 64];
                } u;
                memset(&u, 0, sizeof(u));
                u.req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
                u.req.header.msgh_size = sizeof(u.req);
                u.req.header.msgh_remote_port = ca;
                u.req.header.msgh_local_port = rp;
                u.req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
                u.req.action = CA_DESKTOP_ACT_QUERY;
                if (mach_msg(&u.req.header,
                             MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                             sizeof(u.req), sizeof(u), rp, 8000, MACH_PORT_NULL) == KERN_SUCCESS) {
                    disp_w_px = (int)u.rep.disp_width;
                    disp_h_px = (int)u.rep.disp_height;
                }
                mach_port_destroy(mach_task_self(), rp);
            }
        }
        double scale = 1.0;
        FILE *rf = fopen("/tmp/systemuiserver.ready", "r");
        if (rf) {
            char line[512];
            if (fgets(line, sizeof(line), rf)) {
                const char *sp = strstr(line, "scale=");
                if (sp)
                    scale = hm_clamp_scale(atof(sp + 6));
            }
            fclose(rf);
        }
        if (sui_query(sui, &q) == 0 && disp_w_px > 0 && disp_h_px > 0) {
            int disp_w = (int)llround(hm_px_to_pt((double)disp_w_px, scale));
            int expected_x = (disp_w > q.strip_w) ? (disp_w - q.strip_w) : 0;
            ok = (disp_w > 0 && q.strip_w > 0 && q.strip_x == expected_x &&
                  (q.strip_x + q.strip_w == disp_w || disp_w < q.strip_w));
            snprintf(det, sizeof(det), "px=%dx%d scale=%.1f disp_w=%d strip=(x=%d,w=%d) right=%d",
                     disp_w_px, disp_h_px, scale, disp_w, q.strip_x, q.strip_w, q.strip_x + q.strip_w);
        }
        report_check("SUI_DISPLAY_GEOMETRY_ALIGN", ok, det);
    }

    /* ---- Check 10: SUI_ESC_CLEARS_PILL (P1-LIVE-22) ---- */
    {
        sui_msg_action_rep_t ar;
        sui_msg_query_ux_rep_t u1;
        int ok = 0;
        char det[256] = "dismiss failed";
        memset(&ar, 0, sizeof(ar));
        memset(&u1, 0, sizeof(u1));
        int open_ok = (sui_dispatch_action(sui, SUI_ACT_OPEN_POPOVER, SUI_POPOVER_CLOCK, 0, 0.0f, &ar) == 0);
        int dis_ok = (open_ok && sui_dispatch_action(sui, SUI_ACT_DISMISS_ALL, 0, 0, 0.0f, &ar) == 0);
        int ux_ok = (dis_ok && sui_query_ux(sui, &u1) == 0 &&
                     u1.active_popover == SUI_POPOVER_NONE &&
                     u1.open_surface_count == 0);
        int hover_cleared = 0;
        FILE *rf = fopen("/tmp/systemuiserver.ready", "r");
        if (rf) {
            char line[512];
            if (fgets(line, sizeof(line), rf)) {
                if (strstr(line, "hover_builtin=0") && strstr(line, "hover_item=0") &&
                    strstr(line, "popover=0"))
                    hover_cleared = 1;
            }
            fclose(rf);
        }
        ok = (open_ok && dis_ok && ux_ok && hover_cleared);
        snprintf(det, sizeof(det), "open=%d dismiss=%d pop=%u surf=%u hover_cleared=%d",
                 open_ok, dis_ok, u1.active_popover, u1.open_surface_count, hover_cleared);
        report_check("SUI_ESC_CLEARS_PILL", ok, det);
    }

    /* ---- Check 11: SUI_NETWORK_NON_LOOPBACK (P2-LIVE-4) ---- */
    {
        sui_msg_action_rep_t ar;
        sui_msg_query_ex_rep_t qx;
        int ok = 0;
        char det[256] = "network query failed";
        memset(&ar, 0, sizeof(ar));
        memset(&qx, 0, sizeof(qx));
        (void)sui_dispatch_action(sui, SUI_ACT_OPEN_POPOVER, SUI_POPOVER_NETWORK, 0, 0.0f, &ar);
        (void)sui_dispatch_action(sui, SUI_ACT_REFRESH_NOW, 0, 0, 0.0f, &ar);
        int qok = (sui_query_ex(sui, &qx) == 0);
        (void)sui_dispatch_action(sui, SUI_ACT_DISMISS_ALL, 0, 0, 0.0f, &ar);
        if (qok) {
            int not_loopback = (strncmp(qx.ipv4_str, "127.", 4) != 0 &&
                                strcmp(qx.ipv4_str, "0.0.0.0") != 0 &&
                                qx.ipv4_str[0] != '\0');
            int consistent = (qx.net_up ? (strcmp(qx.ipv4_str, "Not Connected") != 0)
                                        : (strcmp(qx.ipv4_str, "Not Connected") == 0));
            ok = (not_loopback && consistent);
            snprintf(det, sizeof(det), "net=%d wifi=%d ipv4='%s'",
                     qx.net_up, qx.wifi_up, qx.ipv4_str);
        }
        report_check("SUI_NETWORK_NON_LOOPBACK", ok, det);
    }

    /* ---- Check 12: SUI_SINGLE_INSTANCE_SETTINGS (P2-LIVE-17 / QA-72) ---- */
    {
        int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
        int before_cnt = 0, after_cnt = 0;
        pid_t before_pid = 0, after_pid = 0;
        /* Wait briefly for Check 8's System Settings spawn to be visible in process table */
        for (int tries = 0; tries < 20; tries++) {
            size_t sz = 0;
            before_cnt = 0;
            before_pid = 0;
            if (sysctl(mib, 3, NULL, &sz, NULL, 0) == 0 && sz > 0) {
                sz += sz / 8 + sizeof(struct kinfo_proc) * 4;
                struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz);
                if (procs) {
                    if (sysctl(mib, 3, procs, &sz, NULL, 0) == 0) {
                        int n = (int)(sz / sizeof(struct kinfo_proc));
                        for (int i = 0; i < n; i++) {
                            const char *c = procs[i].kp_proc.p_comm;
                            if (procs[i].kp_proc.p_pid > 1 &&
                                (strcasecmp(c, "System Settings") == 0 ||
                                 strcasecmp(c, "SystemSettings") == 0)) {
                                if (before_pid == 0)
                                    before_pid = procs[i].kp_proc.p_pid;
                                before_cnt++;
                            }
                        }
                    }
                    free(procs);
                }
            }
            if (before_cnt >= 1)
                break;
            usleep(100000);
        }

        /* Trigger both About This Eden (row 0) and System Settings... (row 2) while running */
        sui_msg_action_rep_t ar1, ar2;
        memset(&ar1, 0, sizeof(ar1));
        memset(&ar2, 0, sizeof(ar2));
        int about_ok = (sui_dispatch_action(sui, SUI_ACT_OPEN_MENU, 0, 0, 0.0f, &ar1) == 0 &&
                        sui_dispatch_action(sui, SUI_ACT_ACTIVATE_MENU_ROW, 0, 0, 0.0f, &ar1) == 0 &&
                        ar1.status == 0);
        int set_ok = (sui_dispatch_action(sui, SUI_ACT_OPEN_MENU, 0, 0, 0.0f, &ar2) == 0 &&
                      sui_dispatch_action(sui, SUI_ACT_ACTIVATE_MENU_ROW, 2, 0, 0.0f, &ar2) == 0 &&
                      ar2.status == 0);
        usleep(400000);

        size_t sz2 = 0;
        if (sysctl(mib, 3, NULL, &sz2, NULL, 0) == 0 && sz2 > 0) {
            sz2 += sz2 / 8 + sizeof(struct kinfo_proc) * 4;
            struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz2);
            if (procs) {
                if (sysctl(mib, 3, procs, &sz2, NULL, 0) == 0) {
                    int n = (int)(sz2 / sizeof(struct kinfo_proc));
                    for (int i = 0; i < n; i++) {
                        const char *c = procs[i].kp_proc.p_comm;
                        if (procs[i].kp_proc.p_pid > 1 &&
                            (strcasecmp(c, "System Settings") == 0 ||
                             strcasecmp(c, "SystemSettings") == 0)) {
                            if (after_pid == 0)
                                after_pid = procs[i].kp_proc.p_pid;
                            after_cnt++;
                        }
                    }
                }
                free(procs);
            }
        }

        int ok = (before_cnt == 1 && after_cnt == 1 && before_pid == after_pid && about_ok && set_ok);
        char det[256];
        snprintf(det, sizeof(det), "before=%d(pid=%d) after=%d(pid=%d) about=%d settings=%d",
                 before_cnt, (int)before_pid, after_cnt, (int)after_pid, about_ok, set_ok);
        report_check("SUI_SINGLE_INSTANCE_SETTINGS", ok, det);
    }

    printf("HB-P7-MENUBAR-STATUSITEM-PROBE: FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
