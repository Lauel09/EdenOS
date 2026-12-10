#ifndef _LINUX_TYPES_H
#define _LINUX_TYPES_H

#include <sys/types.h>

/* Basic Linux kernel type aliases */
#ifndef __u8
#define __u8 uint8_t
#endif
#ifndef __u16
#define __u16 uint16_t
#endif
#ifndef __u32
#define __u32 uint32_t
#endif
#ifndef __u64
#define __u64 uint64_t
#endif
#ifndef __s8
#define __s8 int8_t
#endif
#ifndef __s16
#define __s16 int16_t
#endif
#ifndef __s32
#define __s32 int32_t
#endif
#ifndef __s64
#define __s64 int64_t
#endif

/* size_t, ssize_t already in sys/types.h */

#endif /* _LINUX_TYPES_H */
