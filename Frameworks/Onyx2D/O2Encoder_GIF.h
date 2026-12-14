// SPDX-License-Identifier: MPL-2.0
#import <Onyx2D/O2DataConsumer.h>
#import <Onyx2D/O2Image.h>
#import <stdbool.h>

typedef struct O2GIFEncoder {
    O2DataConsumerRef _consumer;
    bool _wroteImage;
    bool _buffering;
    uint8_t *_buf;
    size_t _buflen;
    size_t _bufcap;
} * O2GIFEncoderRef;

O2GIFEncoderRef O2GIFEncoderCreate(O2DataConsumerRef consumer);
void O2GIFEncoderDealloc(O2GIFEncoderRef self);

void O2GIFEncoderWriteImage(O2GIFEncoderRef self, O2ImageRef image, CFDictionaryRef properties);
