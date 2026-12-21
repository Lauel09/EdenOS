/* SPDX-License-Identifier: MPL-2.0 */
/*
 * PKPayloadStreamer.h -- Zero-OOM streaming pbzx+xz / xz / gzip / bzip2 / raw CPIO
 * payload extractor & lister directly feeding libarchive.2.dylib (<= 64 KiB buffers).
 */

#ifndef _PACKAGEKIT_PKPAYLOADSTREAMER_H
#define _PACKAGEKIT_PKPAYLOADSTREAMER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*pk_payload_entry_cb)(const char *path, uint32_t mode, uint64_t size, void *user);

/* Extract a Payload stream (pbzx+xz, raw xz, gzip, bzip2, or uncompressed CPIO)
 * from in_fd directly into dest_dir via libarchive archive_read_open2(). */
int pk_payload_extract_fd(int in_fd, const char *dest_dir, char *errbuf, size_t errlen);
int pk_payload_extract_file(const char *payload_path, const char *dest_dir, char *errbuf, size_t errlen);

/* List all CPIO entry paths in a Payload stream without writing to disk. */
int pk_payload_list_fd(int in_fd, pk_payload_entry_cb cb, void *user, char *errbuf, size_t errlen);
int pk_payload_list_file(const char *payload_path, pk_payload_entry_cb cb, void *user, char *errbuf, size_t errlen);

#ifdef __cplusplus
}
#endif

#ifdef __OBJC__
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface PKPayloadStreamer : NSObject
+ (BOOL)extractPayloadAtPath:(NSString *)payloadPath
                 toDirectory:(NSString *)destDir
                       error:(NSError * _Nullable * _Nullable)error;
+ (BOOL)extractPayloadFromFD:(int)fd
                 toDirectory:(NSString *)destDir
                       error:(NSError * _Nullable * _Nullable)error;
+ (nullable NSArray *)listPayloadFilesAtPath:(NSString *)payloadPath
                                                   error:(NSError * _Nullable * _Nullable)error;
@end

NS_ASSUME_NONNULL_END
#endif

#endif /* _PACKAGEKIT_PKPAYLOADSTREAMER_H */
