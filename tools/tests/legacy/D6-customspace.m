/* D6 item 1 gate: the SDK declares NSCustomColorSpace in NSGraphics.h.
 * This source includes no other AppKit header and declares nothing locally. */
#import <Foundation/Foundation.h>
#import <AppKit/NSGraphics.h>
#include <stdio.h>

int main(void)
{
    printf("D6 CUSTOM name=%s\n", [NSCustomColorSpace UTF8String]);
    return 0;
}
