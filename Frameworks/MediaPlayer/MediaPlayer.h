/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _MEDIAPLAYER_MEDIAPLAYER_H_
#define _MEDIAPLAYER_MEDIAPLAYER_H_

#ifndef MP_EXTERN
#ifdef __cplusplus
#define MP_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define MP_EXTERN extern __attribute__((visibility("default")))
#endif
#endif

#import <MediaPlayer/MPMediaItem.h>
#import <MediaPlayer/MPNowPlayingInfoCenter.h>
#import <MediaPlayer/MPRemoteCommand.h>
#import <MediaPlayer/MPRemoteCommandCenter.h>
#import <MediaPlayer/MPRemoteCommandEvent.h>

#endif /* _MEDIAPLAYER_MEDIAPLAYER_H_ */
