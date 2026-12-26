/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSMovie — legacy movie wrapper (archive-only on modern AppKit). */
#ifndef EDEN_NS_MOVIE_H
#define EDEN_NS_MOVIE_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface NSMovie : NSObject <NSCoding>

- (nullable instancetype)initWithMovie:(nullable id)movie;

@property (readonly, nullable) NSData *data;
@property (readonly, nullable) NSURL *URL;
@property (readonly, nullable) id QTMovie;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_MOVIE_H */
