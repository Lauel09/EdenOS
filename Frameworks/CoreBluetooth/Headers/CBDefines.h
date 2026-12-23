/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _CB_DEFINES_H_
#define _CB_DEFINES_H_

#ifndef CB_EXTERN
#ifdef __cplusplus
#define CB_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define CB_EXTERN extern __attribute__((visibility("default")))
#endif
#endif

#ifndef CB_EXTERN_CLASS
#define CB_EXTERN_CLASS __attribute__((visibility("default")))
#endif

#endif /* _CB_DEFINES_H_ */
