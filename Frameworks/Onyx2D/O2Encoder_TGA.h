// SPDX-License-Identifier: MPL-2.0
#import <Onyx2D/O2DataConsumer.h>
#import <Onyx2D/O2Image.h>
#import <stdbool.h>

typedef struct O2TGAEncoder {
    O2DataConsumerRef _consumer;
    bool _wroteImage;
} * O2TGAEncoderRef;

O2TGAEncoderRef O2TGAEncoderCreate(O2DataConsumerRef consumer);
void O2TGAEncoderDealloc(O2TGAEncoderRef self);

void O2TGAEncoderWriteImage(O2TGAEncoderRef self, O2ImageRef image, CFDictionaryRef properties);
