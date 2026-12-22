/*
** monitor.m — CPU and RAM gauges, shown to the right of Bip's world.
**
** The numbers come from another project, minitop: every 3 seconds, while
** the gauges are on screen, "minitop --bar" prints a line such as
** "CPU 23% RAM 9.8G", which is read here. A tap opens Activity Monitor.
*/

#import "monitor.h"

#define MONITOR_WIDTH_PT	130
#define MONITOR_HEIGHT_PT	30
#define MONITOR_INTERVAL	3.0		/* seconds between two measures */
#define LABEL_WIDTH			28
#define VALUE_WIDTH			38
#define GAUGE_HEIGHT		5
#define GIGABYTE			1073741824.0

static NSString	*minitop_path(void)
{
	return ([NSHomeDirectory() stringByAppendingPathComponent:@"bin/minitop"]);
}

/* Same thresholds as minitop --bar */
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
	NSTimer	*_timer;
	NSTask	*_task;			/* the measure under way */
	BOOL	_known;			/* the last measure worked */
	int		_cpu;			/* percent */
	double	_ram;			/* gigabytes */
}

+ (BOOL)isAvailable
{
	return ([NSFileManager.defaultManager
		isExecutableFileAtPath:minitop_path()]);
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

/* Measures only while on screen and awake */
- (void)updateTimer
{
	[_timer invalidate];
	_timer = nil;
	if (self.window == nil || self.paused)
		return ;
	_timer = [NSTimer timerWithTimeInterval:MONITOR_INTERVAL target:self
		selector:@selector(measure:) userInfo:nil repeats:YES];
	_timer.tolerance = MONITOR_INTERVAL / 10;
	[NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
	[self measure:nil];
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

/* Runs minitop without waiting for it: Bip keeps moving meanwhile. Its
** single line fits in the pipe, so it can be read once it has ended. */
- (void)measure:(NSTimer *)timer
{
	NSTask				*task;
	NSPipe				*pipe;
	__weak MonitorView	*view;

	(void)timer;
	if (_task != nil)
		return ;
	view = self;
	pipe = [NSPipe pipe];
	task = [[NSTask alloc] init];
	task.executableURL = [NSURL fileURLWithPath:minitop_path()];
	task.arguments = @[@"--bar"];
	task.standardInput = NSFileHandle.fileHandleWithNullDevice;
	task.standardError = NSFileHandle.fileHandleWithNullDevice;
	task.standardOutput = pipe;
	task.terminationHandler = ^(NSTask *ended) {
		NSData	*data;

		(void)ended;
		data = [pipe.fileHandleForReading
			readDataToEndOfFileAndReturnError:NULL];
		dispatch_async(dispatch_get_main_queue(), ^{
			[view receive:data];
		});
	};
	_task = task;
	if (![task launchAndReturnError:NULL])
		[self receive:nil];
}

/* minitop's line may start with a color code: skip to "CPU" */
- (void)receive:(NSData *)data
{
	NSString	*text;
	const char	*line;

	_task = nil;
	text = nil;
	if (data != nil)
		text = [[NSString alloc] initWithData:data
			encoding:NSUTF8StringEncoding];
	line = NULL;
	if (text != nil)
		line = strstr(text.UTF8String, "CPU");
	_known = (line != NULL
			&& sscanf(line, "CPU %d%% RAM %lfG", &_cpu, &_ram) == 2);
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
	double		total;
	NSString	*cpu;
	NSString	*ram;

	(void)zone;
	total = NSProcessInfo.processInfo.physicalMemory / GIGABYTE;
	cpu = @"--";
	ram = @"--";
	if (_known)
	{
		cpu = [NSString stringWithFormat:@"%d%%", _cpu];
		ram = [NSString stringWithFormat:@"%.1fG", _ram];
	}
	[self drawRow:@"CPU" value:cpu percent:(_known ? _cpu : 0)
		y:MONITOR_HEIGHT_PT / 2];
	[self drawRow:@"RAM" value:ram percent:(_known ? 100 * _ram / total : 0)
		y:0];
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
