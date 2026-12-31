
#import <AppKit/AppKit.h>
#import "NSColorPickerWheel.h"

@implementation NSColorPickerWheel

-(id)initWithPickerMask:(NSUInteger)mask colorPanel:(NSColorPanel *)colorPanel {
	
	if ((self = [super initWithPickerMask:mask colorPanel:colorPanel])) {
	}
    return self;
}

- (void)_syncToNewColor
{
	NSColor* color = [[self colorPanel] color];
	
	CGFloat hue, saturation, brightness, alpha;

	color = [color colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
	
	[color getHue: &hue saturation: &saturation brightness: &brightness alpha: &alpha];
	
	[_wheelView setHue: hue * 360];
	[_wheelView setSaturation: saturation * 100];
	[_wheelView setBrightness: brightness * 100];
	
	[valueSlider setFloatValue: brightness * 100];
}

- (void)awakeFromNib
{
	_subview = currentView;
}

- (NSImage *)provideNewButtonImage
{
    return [NSImage imageNamed:@"NSColorPickerWheelIcon"];
}

- (void)colorPickerWheelView:(NSColorPickerWheelView*)view didSelectHue:(CGFloat)hue saturation:(CGFloat)saturation andBrightness:(CGFloat)brightness
{

	[[self colorPanel] setColor:[NSColor colorWithCalibratedHue: hue/360.0
													 saturation: saturation/100.0
													 brightness: brightness/100.0
														  alpha:[[self colorPanel] alpha]]];
}

- (void)setColor:(NSColor *)color
{
	[self _syncToNewColor];
}

- (void)setMode:(NSColorPanelMode)mode
{
	// MACOS-NOOP: macOS wheel picker supports only wheel mode; wheel mode leaves view unchanged.
	(void)mode;
}

- (BOOL)supportsMode:(NSColorPanelMode)mode
{
	return mode == NSWheelModeColorPanel;
}

- (void)viewSizeChanged:sender
{
	// MACOS-NOOP: macOS leaves wheel view frame and bounds unchanged.
	(void)sender;
}

- (NSSize)minContentSize
{
	NSSize size = [_subview bounds].size;
	if (size.width <= 0.0 || size.height <= 0.0)
		size = NSMakeSize(200.0, 200.0);
	return size;
}

- (NSString *)buttonToolTip
{
	return @"Wheel";
}

@end
