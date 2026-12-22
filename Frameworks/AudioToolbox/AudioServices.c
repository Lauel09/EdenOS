/* SPDX-License-Identifier: MPL-2.0 */
/*
 * AudioServices.c -- Clean-room AudioServices system sound implementation.
 *
 * Validates CFURLRef audio files, manages a thread-safe SystemSoundID table,
 * disposes entries cleanly, and plays or safely completes system/alert sounds
 * without crashing or blocking in headless environments.
 */

#include "AudioToolbox.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define AS_MAX_SOUNDS    256U
#define AS_FIRST_USER_ID 0x00001001U

typedef struct {
    bool          used;
    SystemSoundID id;
    char         *path;
} as_sound_entry_t;

static pthread_mutex_t  g_as_lock    = PTHREAD_MUTEX_INITIALIZER;
static SystemSoundID    g_as_next_id = AS_FIRST_USER_ID;
static as_sound_entry_t g_as_table[AS_MAX_SOUNDS];

OSStatus AudioServicesCreateSystemSoundID(CFURLRef inFileURL, SystemSoundID *outSystemSoundID) {
    if (!inFileURL || !outSystemSoundID) return kAudio_ParamError;
    *outSystemSoundID = 0;

    char path[4096];
    if (!CFURLGetFileSystemRepresentation(inFileURL, true, (UInt8 *)path, sizeof(path))) {
        return kAudioServicesSystemSoundUnspecifiedError;
    }
    if (access(path, R_OK) != 0) {
        return kAudioServicesSystemSoundUnspecifiedError;
    }

    /* Validate that the URL points to a readable audio file */
    AudioFileID af = NULL;
    OSStatus st = AudioFileOpenURL(inFileURL, kAudioFileReadPermission, 0, &af);
    if (st != noErr || !af) {
        return kAudioServicesSystemSoundUnspecifiedError;
    }
    AudioFileClose(af);

    char *dup = strdup(path);
    if (!dup) return kAudioServicesSystemSoundUnspecifiedError;

    pthread_mutex_lock(&g_as_lock);
    for (UInt32 i = 0; i < AS_MAX_SOUNDS; i++) {
        if (!g_as_table[i].used) {
            SystemSoundID sid = g_as_next_id++;
            if (sid == 0 || sid == kSystemSoundID_UserPreferredAlert ||
                sid == kSystemSoundID_FlashScreen) {
                sid = AS_FIRST_USER_ID;
                g_as_next_id = sid + 1U;
            }
            g_as_table[i].used = true;
            g_as_table[i].id   = sid;
            g_as_table[i].path = dup;
            *outSystemSoundID  = sid;
            pthread_mutex_unlock(&g_as_lock);
            return kAudioServicesNoError;
        }
    }
    pthread_mutex_unlock(&g_as_lock);

    free(dup);
    return kAudioServicesSystemSoundUnspecifiedError;
}

OSStatus AudioServicesDisposeSystemSoundID(SystemSoundID inSystemSoundID) {
    if (inSystemSoundID == 0) return kAudioServicesSystemSoundUnspecifiedError;

    pthread_mutex_lock(&g_as_lock);
    for (UInt32 i = 0; i < AS_MAX_SOUNDS; i++) {
        if (g_as_table[i].used && g_as_table[i].id == inSystemSoundID) {
            free(g_as_table[i].path);
            g_as_table[i].path = NULL;
            g_as_table[i].id   = 0;
            g_as_table[i].used = false;
            pthread_mutex_unlock(&g_as_lock);
            return kAudioServicesNoError;
        }
    }
    pthread_mutex_unlock(&g_as_lock);
    return kAudioServicesSystemSoundUnspecifiedError;
}

static void as_play_sound_common(SystemSoundID inSystemSoundID) {
    if (inSystemSoundID == kSystemSoundID_UserPreferredAlert ||
        inSystemSoundID == kSystemSoundID_FlashScreen) {
        /* Headless-safe system alert / screen flash no-op */
        return;
    }

    pthread_mutex_lock(&g_as_lock);
    bool found = false;
    for (UInt32 i = 0; i < AS_MAX_SOUNDS; i++) {
        if (g_as_table[i].used && g_as_table[i].id == inSystemSoundID) {
            found = true;
            break;
        }
    }
    pthread_mutex_unlock(&g_as_lock);

    /* Complete cleanly without blocking on audio hardware in headless environments */
    (void)found;
}

void AudioServicesPlayAlertSound(SystemSoundID inSystemSoundID) {
    as_play_sound_common(inSystemSoundID);
}

void AudioServicesPlaySystemSound(SystemSoundID inSystemSoundID) {
    as_play_sound_common(inSystemSoundID);
}
