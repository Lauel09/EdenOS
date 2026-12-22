/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _LOCALAUTHENTICATION_LABASE_H_
#define _LOCALAUTHENTICATION_LABASE_H_

#ifndef LA_EXPORT
#define LA_EXPORT __attribute__((visibility("default")))
#endif

#ifndef LA_EXTERN
#ifdef __cplusplus
#define LA_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define LA_EXTERN extern __attribute__((visibility("default")))
#endif
#endif

#endif /* _LOCALAUTHENTICATION_LABASE_H_ */
