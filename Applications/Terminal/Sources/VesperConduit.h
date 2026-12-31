/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>
#import "VesperLedger.h"
#import "VesperOracle.h"

NS_ASSUME_NONNULL_BEGIN

@class VesperConduit;

@protocol VesperConduitHerald <NSObject>
- (void)conduitDidChangeLedger:(VesperConduit *)conduit;
- (void)conduitDidChangeBanner:(VesperConduit *)conduit;
- (void)conduitDidDropSelection:(VesperConduit *)conduit;
- (void)conduitDidExpire:(VesperConduit *)conduit;
- (void)conduitDidChime:(VesperConduit *)conduit;
@end

// PTY + shell process + non-blocking I/O pump. Counterpart of Terminal.app's
// TTShell (process, login command, write buffer) and TTIOManager (select loop),
// implemented with GCD dispatch sources on the main queue instead of a
// dedicated IOThread + select().
@interface VesperConduit : NSObject <VesperLedgerHerald, VesperOracleHerald>

@property (nonatomic, weak, nullable) id<VesperConduitHerald> herald;
@property (nonatomic, strong, readonly) VesperLedger *mosaic;
@property (nonatomic, strong, readonly) VesperOracle *oracle;
@property (nonatomic, readonly, getter=isAlive) BOOL alive;
@property (nonatomic, readonly, copy) NSString *conduitLabel; // e.g. @"-zsh"

- (instancetype)initWithStacks:(int)stacks ridges:(int)ridges NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

- (BOOL)ignite;
- (void)quench;
- (void)pourOctets:(const void *)octets reach:(size_t)reach;
- (void)reshapeToStacks:(int)stacks ridges:(int)ridges;

@end

NS_ASSUME_NONNULL_END
