/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _ACCESSIBILITY_AXCUSTOMCONTENT_H_
#define _ACCESSIBILITY_AXCUSTOMCONTENT_H_

#import <Foundation/Foundation.h>

#ifndef AX_EXTERN
#ifdef __cplusplus
#define AX_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define AX_EXTERN extern __attribute__((visibility("default")))
#endif
#endif

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSUInteger, AXCustomContentImportance) {
    AXCustomContentImportanceDefault = 0,
    AXCustomContentImportanceHigh = 1,
};

AX_EXTERN
@interface AXCustomContent : NSObject <NSCopying, NSSecureCoding> {
@private
    NSAttributedString *_attributedLabel;
    NSAttributedString *_attributedValue;
    AXCustomContentImportance _importance;
}

+ (instancetype)customContentWithLabel:(NSString *)label value:(NSString *)value;
+ (instancetype)customContentWithAttributedLabel:(NSAttributedString *)label
                                 attributedValue:(NSAttributedString *)value;

@property (nonatomic, copy, readonly) NSString *label;
@property (nonatomic, copy, readonly) NSAttributedString *attributedLabel;
@property (nonatomic, copy, readonly) NSString *value;
@property (nonatomic, copy, readonly) NSAttributedString *attributedValue;
@property (nonatomic, assign) AXCustomContentImportance importance;

- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;

@end

typedef NSArray<AXCustomContent *> *_Nullable (^AXCustomContentReturnBlock)(void);

@protocol AXCustomContentProvider <NSObject>
@property (nonatomic, copy, null_resettable) NSArray<AXCustomContent *> *accessibilityCustomContent;
@optional
@property (nonatomic, copy, nullable) AXCustomContentReturnBlock accessibilityCustomContentBlock;
@end

NS_ASSUME_NONNULL_END

#endif /* _ACCESSIBILITY_AXCUSTOMCONTENT_H_ */
