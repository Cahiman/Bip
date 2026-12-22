/*
** monitor.m — CPU and RAM gauges, shown to the right of Bip's world.
**
** Every 3 seconds, while the gauges are on screen, the CPU and the memory
** are read with usage.c. A tap opens Activity Monitor.
*/

#import "monitor.h"
#include "usage.h"

#define MONITOR_WIDTH_PT	130
#define MONITOR_HEIGHT_PT	30
#define MONITOR_INTERVAL	3.0		/* seconds between two measures */
#define FIRST_DELAY			0.5		/* the CPU needs two readings */
#define LABEL_WIDTH			28
#define VALUE_WIDTH			38
#define GAUGE_HEIGHT		5
#define GIGABYTE			1073741824.0

/* Green, yellow from 70%, red from 90% */
static NSColor	*gauge_color(double percent)
{
	if (percent >= 90.0)
		return (NSColor.systemRedColor);
	if (percent >= 70.0)
		return (NSColor.systemYellowColor);
	return (NSColor.systemGreenColor);
}

@implementation MonitorView
{
	NSTimer		*_timer;
	t_cpu_ticks	_ticks;			/* previous reading */
	BOOL		_known;			/* there is something to show */
	double		_cpu;			/* percent */
	uint64_t	_used;			/* memory, in bytes */
	uint64_t	_total;
}

- (instancetype)initWithFrame:(NSRect)frame
{
	self = [super initWithFrame:frame];
	if (self)
		self.allowedTouchTypes = NSTouchTypeMaskDirect;
	return (self);
}

- (NSSize)intrinsicContentSize
{
	return (NSMakeSize(MONITOR_WIDTH_PT, MONITOR_HEIGHT_PT));
}

/* ----- Measures --------------------------------------------------------- */

/* Measures only while on screen and awake. The CPU is a difference between
** two readings: the first one is taken here, the next one comes soon. */
- (void)updateTimer
{
	[_timer invalidate];
	_timer = nil;
	if (self.window == nil || self.paused)
		return ;
	cpu_read(&_ticks);
	_timer = [[NSTimer alloc]
		initWithFireDate:[NSDate dateWithTimeIntervalSinceNow:FIRST_DELAY]
		interval:MONITOR_INTERVAL target:self selector:@selector(measure:)
		userInfo:nil repeats:YES];
	_timer.tolerance = MONITOR_INTERVAL / 10;
	[NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
}

- (void)viewDidMoveToWindow
{
	[super viewDidMoveToWindow];
	[self updateTimer];
}

- (void)setPaused:(BOOL)paused
{
	_paused = paused;
	[self updateTimer];
}

- (void)measure:(NSTimer *)timer
{
	t_cpu_ticks	now;

	(void)timer;
	_known = (cpu_read(&now) == 0 && memory_read(&_used, &_total) == 0);
	if (_known)
	{
		_cpu = cpu_percent(&_ticks, &now);
		_ticks = now;
	}
	self.needsDisplay = YES;
}

/* ----- Drawing ---------------------------------------------------------- */

- (void)drawText:(NSString *)text inZone:(NSRect)zone right:(BOOL)right
{
	NSDictionary	*style;
	NSSize			size;
	NSPoint			p;

	style = @{
		NSFontAttributeName: [NSFont monospacedDigitSystemFontOfSize:11
			weight:NSFontWeightSemibold],
		NSForegroundColorAttributeName: NSColor.whiteColor
	};
	size = [text sizeWithAttributes:style];
	p.x = right ? NSMaxX(zone) - size.width : NSMinX(zone);
	p.y = NSMidY(zone) - size.height / 2;
	[text drawAtPoint:p withAttributes:style];
}

/* One row: label, gauge, value */
- (void)drawRow:(NSString *)label value:(NSString *)value
	percent:(double)percent y:(double)y
{
	const NSRect	row = NSMakeRect(0, y, self.bounds.size.width,
			MONITOR_HEIGHT_PT / 2);
	NSRect			gauge;

	[self drawText:label inZone:row right:NO];
	[self drawText:value inZone:row right:YES];
	gauge = NSMakeRect(LABEL_WIDTH, NSMidY(row) - GAUGE_HEIGHT / 2.0,
			row.size.width - LABEL_WIDTH - VALUE_WIDTH, GAUGE_HEIGHT);
	[[NSColor colorWithWhite:0.25 alpha:1] setFill];
	NSRectFill(gauge);
	gauge.size.width *= MIN(MAX(percent, 0), 100) / 100;
	[gauge_color(percent) setFill];
	NSRectFill(gauge);
}

- (void)drawRect:(NSRect)zone
{
	double		memory;
	NSString	*cpu;
	NSString	*ram;

	(void)zone;
	memory = 0;
	cpu = @"--";
	ram = @"--";
	if (_known)
	{
		cpu = [NSString stringWithFormat:@"%.0f%%", _cpu];
		ram = [NSString stringWithFormat:@"%.1fG", _used / GIGABYTE];
		memory = 100.0 * _used / _total;
	}
	[self drawRow:@"CPU" value:cpu percent:(_known ? _cpu : 0)
		y:MONITOR_HEIGHT_PT / 2];
	[self drawRow:@"RAM" value:ram percent:memory y:0];
}

/* ----- Tap -------------------------------------------------------------- */

- (void)touchesBeganWithEvent:(NSEvent *)event
{
	NSURL	*app;

	(void)event;
	app = [NSWorkspace.sharedWorkspace
		URLForApplicationWithBundleIdentifier:@"com.apple.ActivityMonitor"];
	if (app != nil)
		[NSWorkspace.sharedWorkspace openApplicationAtURL:app
			configuration:NSWorkspaceOpenConfiguration.configuration
			completionHandler:nil];
}

@end
