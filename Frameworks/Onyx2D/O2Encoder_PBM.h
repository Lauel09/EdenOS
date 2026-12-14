// SPDX-License-Identifier: MPL-2.0
#import <Onyx2D/O2DataConsumer.h>
#import <Onyx2D/O2Image.h>
#import <stdbool.h>

typedef struct O2PBMEncoder {
    O2DataConsumerRef _consumer;
    bool _wroteImage;
} * O2PBMEncoderRef;

O2PBMEncoderRef O2PBMEncoderCreate(O2DataConsumerRef consumer);
void O2PBMEncoderDealloc(O2PBMEncoderRef self);

void O2PBMEncoderWriteImage(O2PBMEncoderRef self, O2ImageRef image, CFDictionaryRef properties);
