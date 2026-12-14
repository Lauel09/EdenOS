// SPDX-License-Identifier: MPL-2.0
#import <Onyx2D/O2DataConsumer.h>
#import <Onyx2D/O2Image.h>
#import <stdbool.h>
#import <stdint.h>

typedef struct O2BMPEncoder {
    O2DataConsumerRef _consumer;
    bool _wroteImage;
} * O2BMPEncoderRef;

O2BMPEncoderRef O2BMPEncoderCreate(O2DataConsumerRef consumer);
void O2BMPEncoderDealloc(O2BMPEncoderRef self);

void O2BMPEncoderWriteImage(O2BMPEncoderRef self, O2ImageRef image, CFDictionaryRef properties);
