/* SPDX-License-Identifier: MPL-2.0 */
/*
 * F41 bisect probe: only symbols the baseline CoreGraphics already exports,
 * so it can run with or without the lane's CoreGraphics overlay.
 */
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("mini start\n");
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    printf("mini cs %d\n", cs != NULL);
    CGContextRef ctx = CGBitmapContextCreate(NULL, 4, 4, 8, 16, cs, kCGImageAlphaPremultipliedLast);
    printf("mini ctx %d\n", ctx != NULL);
    if (ctx) {
        CGContextSetRGBFillColor(ctx, 1, 0, 0, 1);
        CGContextFillRect(ctx, CGRectMake(0, 0, 2, 2));
        printf("mini filled\n");
    }
    printf("mini end\n");
    return 0;
}
