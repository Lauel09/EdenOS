/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Selector-reference fixture for the Metal coverage scanner gate. */
#import <Foundation/Foundation.h>

__attribute__((used)) SEL ms_fixture_selector(unsigned index) {
    switch (index) {
    case 0:
        return @selector(newCommandQueue);
    case 1:
        return @selector(newBufferWithLength:options:);
    case 2:
        return @selector(newTextureWithDescriptor:);
    case 3:
        return @selector(maxThreadsPerThreadgroup);
    case 4:
        return @selector(supportsFeatureSet:);
    case 5:
        return @selector(hasUnifiedMemory);
    default:
        return NULL;
    }
}

void ms_fixture_anchor(void) {}
