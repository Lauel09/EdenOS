/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>
#import "VesperLedger.h"

NS_ASSUME_NONNULL_BEGIN

@class VesperOracle;

@protocol VesperOracleHerald <NSObject>
// Terminal-to-host bytes such as DA, DSR and DECRQM replies.
- (void)oracle:(VesperOracle *)oracle emittedReply:(NSData *)answer;
- (void)oracleDidChime:(VesperOracle *)oracle;
@end

// Byte-stream -> logical screen. This is the counterpart of Terminal.app's
// TTVT100Emulator: UTF-8 decoding, ECMA-48 escape parsing, SGR attributes and
// DEC private modes. Editing operations are delegated to VesperLedger.
@interface VesperOracle : NSObject

@property (nonatomic, strong, readonly) VesperLedger *mosaic;
@property (nonatomic, weak, nullable) id<VesperOracleHerald> herald;
@property (nonatomic, readonly) BOOL cursorApplicationMode;
@property (nonatomic, readonly) BOOL keypadApplicationMode;
@property (nonatomic, readonly) BOOL lineFeedNewline;
@property (nonatomic, readonly) BOOL originBound;
@property (nonatomic, readonly) BOOL insertArmed;
@property (nonatomic, readonly) int marginSummit;
@property (nonatomic, readonly) int marginFoot;

- (instancetype)initWithMosaic:(VesperLedger *)mosaic NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

- (void)ingestOctets:(const uint8_t *)octets reach:(size_t)reach;
- (void)mosaicReshaped;
- (void)scourEverything;
- (void)temperReset;

@end

NS_ASSUME_NONNULL_END
