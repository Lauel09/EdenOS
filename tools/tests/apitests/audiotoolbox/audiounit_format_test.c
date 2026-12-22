/* SPDX-License-Identifier: MPL-2.0 */
/*
 * audiounit_format_test.c -- Differential parity oracle for APP-VLC-AUDIOUNIT.
 *
 * Tests AudioUnit.framework re-export of AudioComponent/AudioUnit symbols,
 * AudioFormatGetPropertyInfo / AudioFormatGetProperty, and MusicDeviceMIDIEvent
 * against host macOS ground truth.
 */

#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnit/AudioUnit.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *key, int ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: ok=%d\n", key, ok ? 1 : 0);
}

int main(void) {
    /* 1. AudioUnit umbrella: AudioComponentFindNext / InstanceNew / Dispose */
    AudioComponentDescription any_desc;
    memset(&any_desc, 0, sizeof(any_desc));
    UInt32 comp_count = AudioComponentCount(&any_desc);

    AudioComponentDescription desc;
    memset(&desc, 0, sizeof(desc));
    desc.componentType = kAudioUnitType_Output;
    desc.componentSubType = kAudioUnitSubType_DefaultOutput;
    desc.componentManufacturer = kAudioUnitManufacturer_Apple;

    OSStatus st = noErr;
    if (comp_count > 0) {
        AudioComponent comp = AudioComponentFindNext(NULL, &desc);
        check("au_component_find_default_output", comp != NULL);

        AudioComponentInstance inst = NULL;
        st = comp ? AudioComponentInstanceNew(comp, &inst) : -1;
        check("au_component_instance_new", st == noErr && inst != NULL);

        OSStatus disp_st = inst ? AudioComponentInstanceDispose(inst) : -1;
        check("au_component_instance_dispose", disp_st == noErr);
    } else {
        /* Sandboxed host macOS may block AudioComponentRegistrar XPC (count == 0).
         * Still verify symbols are linked & callable via AudioUnit.framework. */
        AudioComponent comp = AudioComponentFindNext(NULL, &desc);
        check("au_component_find_default_output", comp == NULL);

        AudioComponentInstance inst = NULL;
        AudioComponent null_comp = NULL;
        st = AudioComponentInstanceNew(null_comp, &inst);
        check("au_component_instance_new", st != noErr && inst == NULL);

        AudioComponentInstance null_inst = NULL;
        OSStatus disp_st = AudioComponentInstanceDispose(null_inst);
        check("au_component_instance_dispose", disp_st == noErr || disp_st == kAudio_ParamError);
    }

    /* 2. AudioFormatGetPropertyInfo + AudioFormatGetProperty: PCM FormatInfo */
    UInt32 info_sz = 0;
    st = AudioFormatGetPropertyInfo(kAudioFormatProperty_FormatInfo, 0, NULL, &info_sz);
    check("af_format_info_size", st == noErr && info_sz == sizeof(AudioStreamBasicDescription));

    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof(asbd));
    asbd.mSampleRate = 48000.0;
    asbd.mFormatID = kAudioFormatLinearPCM;
    asbd.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    asbd.mChannelsPerFrame = 2;
    asbd.mBitsPerChannel = 32;
    UInt32 asbd_sz = sizeof(asbd);
    st = AudioFormatGetProperty(kAudioFormatProperty_FormatInfo, 0, NULL, &asbd_sz, &asbd);
    check("af_format_info_pcm", st == noErr && asbd_sz == sizeof(asbd) &&
                                    asbd.mBytesPerFrame == 8 && asbd.mBytesPerPacket == 8 &&
                                    asbd.mFramesPerPacket == 1);

    /* 3. FormatIsVBR / FormatIsExternallyFramed / FormatIsEncrypted */
    UInt32 flag_val = 99;
    UInt32 flag_sz = sizeof(flag_val);
    st =
        AudioFormatGetPropertyInfo(kAudioFormatProperty_FormatIsVBR, sizeof(asbd), &asbd, &info_sz);
    OSStatus st2 = AudioFormatGetProperty(kAudioFormatProperty_FormatIsVBR, sizeof(asbd), &asbd,
                                          &flag_sz, &flag_val);
    check("af_format_is_vbr_pcm",
          st == noErr && info_sz == sizeof(UInt32) && st2 == noErr && flag_val == 0);

    flag_val = 99;
    flag_sz = sizeof(flag_val);
    st = AudioFormatGetPropertyInfo(kAudioFormatProperty_FormatIsExternallyFramed, sizeof(asbd),
                                    &asbd, &info_sz);
    st2 = AudioFormatGetProperty(kAudioFormatProperty_FormatIsExternallyFramed, sizeof(asbd), &asbd,
                                 &flag_sz, &flag_val);
    check("af_format_is_externally_framed_pcm",
          st == noErr && info_sz == sizeof(UInt32) && st2 == noErr && flag_val == 0);

    UInt32 fmt_id = kAudioFormatLinearPCM;
    flag_val = 99;
    flag_sz = sizeof(flag_val);
    st = AudioFormatGetPropertyInfo(kAudioFormatProperty_FormatIsEncrypted, sizeof(fmt_id), &fmt_id,
                                    &info_sz);
    st2 = AudioFormatGetProperty(kAudioFormatProperty_FormatIsEncrypted, sizeof(fmt_id), &fmt_id,
                                 &flag_sz, &flag_val);
    check("af_format_is_encrypted_pcm",
          st == noErr && info_sz == sizeof(UInt32) && st2 == noErr && flag_val == 0);

    /* 4. ChannelLayoutForTag: Mono, Stereo, 5.1 */
    AudioChannelLayoutTag mono_tag = kAudioChannelLayoutTag_Mono;
    UInt32 mono_sz = 0;
    st = AudioFormatGetPropertyInfo(kAudioFormatProperty_ChannelLayoutForTag, sizeof(mono_tag),
                                    &mono_tag, &mono_sz);
    AudioChannelLayout *mono_acl =
        (st == noErr && mono_sz > 0) ? (AudioChannelLayout *)calloc(1, mono_sz) : NULL;
    UInt32 mono_got = mono_sz;
    st2 = mono_acl ? AudioFormatGetProperty(kAudioFormatProperty_ChannelLayoutForTag,
                                            sizeof(mono_tag), &mono_tag, &mono_got, mono_acl)
                   : -1;
    check("af_channel_layout_mono",
          st == noErr && st2 == noErr && mono_acl && mono_acl->mNumberChannelDescriptions == 1);

    AudioChannelLayoutTag stereo_tag = kAudioChannelLayoutTag_Stereo;
    UInt32 stereo_sz = 0;
    st = AudioFormatGetPropertyInfo(kAudioFormatProperty_ChannelLayoutForTag, sizeof(stereo_tag),
                                    &stereo_tag, &stereo_sz);
    AudioChannelLayout *stereo_acl =
        (st == noErr && stereo_sz > 0) ? (AudioChannelLayout *)calloc(1, stereo_sz) : NULL;
    UInt32 stereo_got = stereo_sz;
    st2 = stereo_acl
              ? AudioFormatGetProperty(kAudioFormatProperty_ChannelLayoutForTag, sizeof(stereo_tag),
                                       &stereo_tag, &stereo_got, stereo_acl)
              : -1;
    check("af_channel_layout_stereo",
          st == noErr && st2 == noErr && stereo_acl &&
              stereo_acl->mNumberChannelDescriptions == 2 &&
              stereo_acl->mChannelDescriptions[0].mChannelLabel == kAudioChannelLabel_Left &&
              stereo_acl->mChannelDescriptions[1].mChannelLabel == kAudioChannelLabel_Right);

    AudioChannelLayoutTag l51_tag = kAudioChannelLayoutTag_MPEG_5_1_A;
    UInt32 l51_sz = 0;
    st = AudioFormatGetPropertyInfo(kAudioFormatProperty_ChannelLayoutForTag, sizeof(l51_tag),
                                    &l51_tag, &l51_sz);
    AudioChannelLayout *l51_acl =
        (st == noErr && l51_sz > 0) ? (AudioChannelLayout *)calloc(1, l51_sz) : NULL;
    UInt32 l51_got = l51_sz;
    st2 = l51_acl ? AudioFormatGetProperty(kAudioFormatProperty_ChannelLayoutForTag,
                                           sizeof(l51_tag), &l51_tag, &l51_got, l51_acl)
                  : -1;
    check("af_channel_layout_5_1",
          st == noErr && st2 == noErr && l51_acl && l51_acl->mNumberChannelDescriptions == 6 &&
              l51_acl->mChannelDescriptions[0].mChannelLabel == kAudioChannelLabel_Left &&
              l51_acl->mChannelDescriptions[3].mChannelLabel == kAudioChannelLabel_LFEScreen);

    /* 5. NumberOfChannelsForLayout & TagForChannelLayout & BitmapForLayoutTag */
    UInt32 nch = 0;
    UInt32 nch_sz = sizeof(nch);
    st = l51_acl ? AudioFormatGetProperty(kAudioFormatProperty_NumberOfChannelsForLayout, l51_got,
                                          l51_acl, &nch_sz, &nch)
                 : -1;
    check("af_num_channels_5_1", st == noErr && nch == 6);

    AudioChannelLayoutTag out_tag = 0;
    UInt32 tag_sz = sizeof(out_tag);
    st = l51_acl ? AudioFormatGetProperty(kAudioFormatProperty_TagForChannelLayout, l51_got,
                                          l51_acl, &tag_sz, &out_tag)
                 : -1;
    check("af_tag_for_layout_5_1", st == noErr && out_tag == kAudioChannelLayoutTag_MPEG_5_1_A);

    UInt32 bmp = 0;
    UInt32 bmp_sz = sizeof(bmp);
    st = AudioFormatGetProperty(kAudioFormatProperty_BitmapForLayoutTag, sizeof(l51_tag), &l51_tag,
                                &bmp_sz, &bmp);
    check("af_bitmap_for_5_1", st == noErr && bmp == 0x3FU);

    /* 6. ChannelLayoutName & FormatName */
    CFStringRef layout_name = NULL;
    UInt32 name_sz = sizeof(layout_name);
    st = stereo_acl ? AudioFormatGetProperty(kAudioFormatProperty_ChannelLayoutName, stereo_got,
                                             stereo_acl, &name_sz, &layout_name)
                    : -1;
    check("af_channel_layout_name",
          st == noErr && layout_name != NULL && CFStringGetLength(layout_name) > 0);
    if (layout_name)
        CFRelease(layout_name);

    CFStringRef fmt_name = NULL;
    name_sz = sizeof(fmt_name);
    st = AudioFormatGetProperty(kAudioFormatProperty_FormatName, sizeof(asbd), &asbd, &name_sz,
                                &fmt_name);
    check("af_format_name", st == noErr && fmt_name != NULL && CFStringGetLength(fmt_name) > 0);
    if (fmt_name)
        CFRelease(fmt_name);

    /* 7. Unknown property error */
    UInt32 unk_sz = 0;
    OSStatus unk_st = AudioFormatGetPropertyInfo(0x78787878U, 0, NULL, &unk_sz);
    check("af_unknown_property_error", unk_st == kAudioFormatUnsupportedPropertyError);

    /* 8. MusicDeviceMIDIEvent symbol presence & NULL-unit parameter error */
    MusicDeviceComponent null_unit = NULL;
    OSStatus midi_st = MusicDeviceMIDIEvent(null_unit, 0x90, 60, 100, 0);
    check("music_device_midi_event_null_param_error", midi_st == kAudio_ParamError);

    free(mono_acl);
    free(stereo_acl);
    free(l51_acl);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VLC-AUDIOUNIT-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
