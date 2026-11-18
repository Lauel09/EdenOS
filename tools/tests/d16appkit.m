/*
 * d16appkit — D16 gate: AppKit loads in the guest and basic colour/geometry
 * classes work without a window server.  Prints D16-APPKIT-OK.
 */
#import <Foundation/Foundation.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSGraphics.h>
#include <stdio.h>

int main(void)
{
	@autoreleasepool {
		NSColor *c = [[NSColor colorWithCalibratedRed:0.25 green:0.5 blue:0.75
		    alpha:1.0] colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
		CGFloat r = [c redComponent], g = [c greenComponent], b = [c blueComponent];

		if (c == nil || r < 0.24 || r > 0.26 || g < 0.49 || g > 0.51 ||
		    b < 0.74 || b > 0.76) {
			printf("D16-APPKIT-FAIL colour %f %f %f\n", (double)r, (double)g, (double)b);
			return 1;
		}
		printf("D16-APPKIT-OK %.2f %.2f %.2f\n", (double)r, (double)g, (double)b);
	}
	return 0;
}
