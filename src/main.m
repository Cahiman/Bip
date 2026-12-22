/*
** main.m — Bip's Cocoa layer.
**
** The whole game lives in the C engine (bip.c, render.c, save.c). This
** file only connects it to the Mac:
**   - shows the engine's pixels on the Touch Bar (the world and the icon);
**   - forwards taps to the engine;
**   - runs a timer: 10 frames/s when the world is visible, 2 otherwise;
**   - reads ~/.bip/commits every second, saves every 30 s;
**   - finds where the Mac is (Location Services) and asks Open-Meteo for
**     the real weather every 30 min;
**   - handles the menu bar, opening at login, sleep, screen lock and
**     quitting.
**
** Staying on screen relies on Apple's private APIs (the ones MTMR and Pock
** use), checked at launch: if one is missing, Bip says so and quits.
**
** To quit: Bip's menu in the menu bar, or Ctrl+C after make run.
*/

#import <Cocoa/Cocoa.h>
#import <CoreLocation/CoreLocation.h>
#import <MapKit/MapKit.h>
#import <ServiceManagement/ServiceManagement.h>
#include <dlfcn.h>
#include <signal.h>
#include <unistd.h>
#include "bip.h"
#import "monitor.h"

/* ========================================================================== */
/*  Constants                                                                 */
/* ========================================================================== */

#define WORLD_WIDTH_PT		(FB_WIDTH * PT_PER_PIXEL)
#define WORLD_HEIGHT_PT		(FB_HEIGHT * PT_PER_PIXEL)
#define ICON_SIZE_PT		NSMakeSize(ICON_WIDTH * PT_PER_PIXEL, \
								ICON_HEIGHT * PT_PER_PIXEL)
#define MENU_ICON_SIZE_PT	NSMakeSize(ICON_WIDTH, ICON_HEIGHT)
#define ICON_ONLY_FPS		2		/* frames/s while the world is closed */
#define SAVE_INTERVAL		30		/* seconds */
#define MENU_STILL_FRAME	4		/* icon frame without blink or breath */
#define WEATHER_INTERVAL	(30 * 60)	/* seconds between two forecasts */
#define WEATHER_RETRY		(5 * 60)	/* after a failure (offline…) */
#define WEATHER_EXPIRY		(3 * 3600)	/* older: weather unknown */
#define WEATHER_TIMEOUT		20			/* seconds */
#define LOCATE_INTERVAL		(30 * 60)	/* seconds between two positions */
#define ZONE_TAB			"/usr/share/zoneinfo/zone.tab"

/* Placement of the modal bar: 0 keeps the Control Strip */
#define PLACEMENT_WITH_CONTROL_STRIP	0

static NSString *const	ID_ICON = @"local.bip.icon";
static NSString *const	ID_WORLD = @"local.bip.world";
static NSString *const	ID_MONITOR = @"local.bip.monitor";

/*
** The world is anchored to an identifier that is not in the Control Strip.
** If it were anchored to ID_ICON, macOS would hide the icon while the world
** is open (the ✕ close box would take its place).
*/
static NSString *const	ID_ANCHOR = @"local.bip.anchor";

/*
** Open-Meteo: free, no account, no key. Bip only sends the place, rounded
** to a tenth of a degree (about 10 km).
*/
static NSString *const	WEATHER_URL = @"https://api.open-meteo.com/v1/forecast"
	"?latitude=%.1f&longitude=%.1f&current=weather_code";

static const char		*DFR_PATH =
	"/System/Library/PrivateFrameworks/DFRFoundation.framework/DFRFoundation";

/* ========================================================================== */
/*  Private APIs                                                              */
/* ========================================================================== */

/*
** An Objective-C "category" adds methods to an existing class. They are not
** implemented here: this only tells the compiler they already exist in
** AppKit (they are simply hidden).
*/
@interface NSTouchBarItem (Private)
+ (void)addSystemTrayItem:(NSTouchBarItem *)item;
+ (void)removeSystemTrayItem:(NSTouchBarItem *)item;
@end

@interface NSTouchBar (Private)
+ (void)presentSystemModalTouchBar:(NSTouchBar *)touchBar
						 placement:(long long)placement
		  systemTrayItemIdentifier:(NSTouchBarItemIdentifier)identifier;
+ (void)dismissSystemModalTouchBar:(NSTouchBar *)touchBar;
+ (void)minimizeSystemModalTouchBar:(NSTouchBar *)touchBar;
@end

/* C functions of the private DFRFoundation framework, loaded with dlsym() */
typedef void	(*t_fn_presence)(NSTouchBarItemIdentifier, BOOL);
typedef void	(*t_fn_close_box)(BOOL);

static t_fn_presence	g_control_strip_presence;
static t_fn_close_box	g_show_close_box;

/* Shows the error in the terminal and in a window, then quits */
static void	fatal_error(NSString *message)
{
	NSAlert	*alert;

	fprintf(stderr, "Bip: %s\n", message.UTF8String);
	alert = [[NSAlert alloc] init];
	alert.messageText = @"Bip cannot start";
	alert.informativeText = message;
	[NSApp activate];
	[alert runModal];
	exit(1);
}

/* Loads the DFR… functions; returns nil, or the name of what is missing */
static NSString	*load_dfr_functions(void)
{
	void	*dfr;

	dfr = dlopen(DFR_PATH, RTLD_LAZY);
	if (dfr == NULL)
		return (@"the private DFRFoundation framework");
	g_control_strip_presence = (t_fn_presence)dlsym(dfr,
			"DFRElementSetControlStripPresenceForIdentifier");
	if (g_control_strip_presence == NULL)
		return (@"DFRElementSetControlStripPresenceForIdentifier()");
	g_show_close_box = (t_fn_close_box)dlsym(dfr,
			"DFRSystemModalShowsCloseBoxWhenFrontMost");
	if (g_show_close_box == NULL)
		return (@"DFRSystemModalShowsCloseBoxWhenFrontMost()");
	return (nil);
}

/* Checks the private methods; returns nil, or the missing one */
static NSString	*check_private_methods(void)
{
	if (![NSTouchBarItem respondsToSelector:@selector(addSystemTrayItem:)])
		return (@"+[NSTouchBarItem addSystemTrayItem:]");
	if (![NSTouchBarItem respondsToSelector:@selector(removeSystemTrayItem:)])
		return (@"+[NSTouchBarItem removeSystemTrayItem:]");
	if (![NSTouchBar respondsToSelector:@selector(
			presentSystemModalTouchBar:placement:systemTrayItemIdentifier:)])
		return (@"+[NSTouchBar presentSystemModalTouchBar:placement:"
				"systemTrayItemIdentifier:]");
	if (![NSTouchBar respondsToSelector:@selector(dismissSystemModalTouchBar:)])
		return (@"+[NSTouchBar dismissSystemModalTouchBar:]");
	if (![NSTouchBar
			respondsToSelector:@selector(minimizeSystemModalTouchBar:)])
		return (@"+[NSTouchBar minimizeSystemModalTouchBar:]");
	return (nil);
}

static void	check_private_apis(void)
{
	NSString	*missing;

	missing = load_dfr_functions();
	if (missing == nil)
		missing = check_private_methods();
	if (missing != nil)
		fatal_error([NSString stringWithFormat:@"Private API not found: "
			"%@.\nApple probably changed or removed it in this version of "
			"macOS: Bip cannot show itself on the Touch Bar.", missing]);
}

/* ========================================================================== */
/*  Open at login                                                             */
/* ========================================================================== */

/* True if macOS opens Bip at every login (it then shows in System
** Settings → General → Login Items) */
static BOOL	opens_at_login(void)
{
	return (SMAppService.mainAppService.status == SMAppServiceStatusEnabled);
}

/* Adds Bip to the login items, or takes it out. NO (and why) on failure */
static BOOL	set_open_at_login(BOOL on)
{
	SMAppService	*service;
	NSError			*error;
	BOOL			done;

	service = SMAppService.mainAppService;
	if (on == opens_at_login())
		return (YES);
	error = nil;
	if (on)
		done = [service registerAndReturnError:&error];
	else
		done = [service unregisterAndReturnError:&error];
	if (on && service.status == SMAppServiceStatusRequiresApproval)
	{
		fprintf(stderr, "Bip: allow it in System Settings → General → "
			"Login Items.\n");
		[SMAppService openSystemSettingsLoginItems];
	}
	if (!done)
		fprintf(stderr, "Bip: cannot change the login items (%s).\n",
			error.localizedDescription.UTF8String);
	return (done);
}

/* "Bip --open-at-login" (make login) or "Bip --no-open-at-login": changes
** the login item, then quits. -1: not one of these options */
static int	login_option(const char *option)
{
	BOOL	on;

	if (strcmp(option, "--open-at-login") == 0)
		on = YES;
	else if (strcmp(option, "--no-open-at-login") == 0)
		on = NO;
	else
		return (-1);
	if (!set_open_at_login(on))
		return (1);
	if (on)
		fprintf(stderr, "Bip will open at every login.\n");
	else
		fprintf(stderr, "Bip will no longer open at login.\n");
	return (0);
}

/* ========================================================================== */
/*  From engine pixels to Mac images                                          */
/* ========================================================================== */

/* Copies the engine's RGBA pixels into a Core Graphics image */
static CGImageRef	image_cg(const t_color *pixels, int width, int height)
{
	CGColorSpaceRef		space;
	CFDataRef			data;
	CGDataProviderRef	provider;
	CGImageRef			image;

	space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
	data = CFDataCreate(NULL, (const UInt8 *)pixels,
			(CFIndex)(width * height * sizeof(t_color)));
	provider = CGDataProviderCreateWithCFData(data);
	image = CGImageCreate(width, height, 8, 32, width * sizeof(t_color),
			space, (CGBitmapInfo)kCGImageAlphaLast, provider, NULL, false,
			kCGRenderingIntentDefault);
	CGDataProviderRelease(provider);
	CFRelease(data);
	CGColorSpaceRelease(space);
	return (image);
}

/* Draws an image without smoothing: every pixel stays a sharp square */
static void	draw_sharp(CGImageRef image, NSRect zone)
{
	CGContextRef	context;

	context = NSGraphicsContext.currentContext.CGContext;
	CGContextSetInterpolationQuality(context, kCGInterpolationNone);
	CGContextDrawImage(context, NSRectToCGRect(zone), image);
}

/* AppKit image (for a button) that redraws itself sharp at any size */
static NSImage	*sharp_image(const t_color *pixels, int width, int height,
					NSSize size)
{
	id	image;

	image = CFBridgingRelease(image_cg(pixels, width, height));
	return ([NSImage imageWithSize:size flipped:NO
		drawingHandler:^BOOL(NSRect zone) {
			draw_sharp((__bridge CGImageRef)image, zone);
			return (YES);
		}]);
}

/* Same place once rounded like in the weather request */
static BOOL	same_area(t_place a, t_place b)
{
	return (round(a.latitude * 10.0) == round(b.latitude * 10.0)
		&& round(a.longitude * 10.0) == round(b.longitude * 10.0));
}

/* WMO code of the current weather in Open-Meteo's answer; -1 if none */
static int	weather_code(NSData *data, NSURLResponse *response)
{
	id	json;

	if (data == nil || ![response isKindOfClass:NSHTTPURLResponse.class]
		|| ((NSHTTPURLResponse *)response).statusCode != 200)
		return (-1);
	json = [NSJSONSerialization JSONObjectWithData:data options:0 error:NULL];
	if ([json isKindOfClass:NSDictionary.class])
		json = json[@"current"];
	if ([json isKindOfClass:NSDictionary.class])
		json = json[@"weather_code"];
	if (![json isKindOfClass:NSNumber.class])
		return (-1);
	return ([json intValue]);
}

/* ========================================================================== */
/*  The world view                                                            */
/* ========================================================================== */

@class WorldView;

/* What the world view reports to the application */
@protocol WorldViewDelegate
- (void)worldView:(WorldView *)view touchX:(int)x y:(int)y;
- (void)worldView:(WorldView *)view isVisible:(BOOL)visible;
@end

/* Shows the world's pixels (480 × 30 pt), the fine text layer on top, and
** receives taps */
@interface WorldView : NSView
@property (nonatomic, assign) const t_color					*pixels;
@property (nonatomic, assign) const t_color					*textPixels;
@property (nonatomic, weak) id<WorldViewDelegate>			delegate;
@end

@implementation WorldView

- (instancetype)initWithFrame:(NSRect)frame
{
	self = [super initWithFrame:frame];
	if (self)
		self.allowedTouchTypes = NSTouchTypeMaskDirect;
	return (self);
}

/* Wanted size: the Touch Bar uses it to lay out the item */
- (NSSize)intrinsicContentSize
{
	return (NSMakeSize(WORLD_WIDTH_PT, WORLD_HEIGHT_PT));
}

- (void)drawRect:(NSRect)zone
{
	CGImageRef	image;

	(void)zone;
	if (self.pixels == NULL || self.textPixels == NULL)
		return ;
	image = image_cg(self.pixels, FB_WIDTH, FB_HEIGHT);
	draw_sharp(image, self.bounds);
	CGImageRelease(image);
	image = image_cg(self.textPixels, FINE_WIDTH, FINE_HEIGHT);
	draw_sharp(image, self.bounds);
	CGImageRelease(image);
}

/* A finger lands: position converted to logical pixels (0,0 at the top) */
- (void)touchesBeganWithEvent:(NSEvent *)event
{
	NSSet<NSTouch *>	*touches;
	NSPoint				p;

	touches = [event touchesMatchingPhase:NSTouchPhaseBegan inView:self];
	for (NSTouch *touch in touches)
	{
		p = [touch locationInView:self];
		[self.delegate worldView:self touchX:(int)(p.x / PT_PER_PIXEL)
			y:(int)((WORLD_HEIGHT_PT - p.y) / PT_PER_PIXEL)];
	}
}

/* The Touch Bar puts the view in a window when the world shows up, and
** takes it out when it closes (✕ close box included) */
- (void)viewDidMoveToWindow
{
	[self.delegate worldView:self isVisible:(self.window != nil)];
}

@end

/* ========================================================================== */
/*  Application delegate                                                      */
/* ========================================================================== */

@interface AppDelegate : NSObject
	<NSApplicationDelegate, NSTouchBarDelegate, NSMenuDelegate,
	CLLocationManagerDelegate, WorldViewDelegate>
@end

@implementation AppDelegate
{
	/* The engine */
	t_bip					_bip;
	t_scene					_scene;
	char					_save_path[1024];
	char					_commits_path[1024];
	time_t					_last_save;
	time_t					_last_read;		/* of the commits */

	/* What is on screen, to only redraw what changed */
	t_color					_shown_world[FB_HEIGHT * FB_WIDTH];
	t_color					_shown_text[FINE_HEIGHT * FINE_WIDTH];
	t_color					_shown_icon[ICON_HEIGHT * ICON_WIDTH];
	unsigned long			_icon_frames;
	unsigned long			_ticks;
	int						_menu_state;

	/* Real sky: where the Mac is, and the last forecast */
	t_place					_place;
	NSString				*_place_name;	/* for the menu; nil: guessed */
	BOOL					_place_from_file;	/* ~/.bip/location */
	BOOL					_located;		/* Location Services answered */
	time_t					_located_at;	/* last position asked */
	CLLocationManager		*_locator;
	MKReverseGeocodingRequest	*_geocoding;	/* city name being found */
	t_weather				_weather;
	time_t					_weather_time;	/* of the last forecast */
	time_t					_weather_asked;	/* last request */
	BOOL					_weather_waiting;	/* for an answer */
	BOOL					_weather_failing;
	NSURLSession			*_session;

	/* World state */
	BOOL					_world_visible;	/* on screen right now */
	BOOL					_world_wanted;	/* opened by the user */
	BOOL					_mac_asleep;	/* screen or Mac asleep */
	BOOL					_locked;		/* screen locked */

	/*
	** Strong references: without them, ARC would release these objects
	** and the Touch Bar would go empty.
	*/
	NSTimer					*_timer;
	NSCustomTouchBarItem	*_icon;
	NSButton				*_icon_button;
	NSTouchBar				*_world;
	NSCustomTouchBarItem	*_world_item;
	WorldView				*_view;
	NSCustomTouchBarItem	*_monitor_item;
	MonitorView				*_monitor;		/* nil without minitop */
	NSStatusItem			*_status_item;
	NSMenuItem				*_weather_item;
	NSMenuItem				*_login_item;
	id<NSObject>			_activity;
}

/* ----- Save file and commits -------------------------------------------- */

- (void)loadBip
{
	t_load	result;

	if (bip_path(_save_path, sizeof(_save_path), "save") != 0
		|| bip_path(_commits_path, sizeof(_commits_path), "commits"))
		fatal_error(@"Cannot create the ~/.bip folder.");
	result = save_load(&_bip, _save_path, time(NULL), arc4random() | 1);
	if (result == LOAD_CORRUPT)
		NSLog(@"Corrupt save file: kept as ~/.bip/save.old, "
			"Bip starts again from an egg.");
	scene_init(&_scene, arc4random() | 1);
	[self saveBip];
}

- (void)saveBip
{
	_last_save = time(NULL);
	if (save_write(&_bip, _save_path) != 0)
		NSLog(@"Cannot write %s", _save_path);
}

/* Once per second: the commits added by the git hook */
- (void)readCommits:(time_t)now
{
	int	count;

	if (now == _last_read)
		return ;
	_last_read = now;
	count = commits_read(_commits_path);
	if (count <= 0)
		return ;
	bip_commits(&_bip, count, now);
	[self saveBip];
}

/* ----- Place and weather ------------------------------------------------ */

/*
** Where the Mac is, from the most precise source at hand:
**   1. ~/.bip/location, if it exists ("48.85 2.35");
**   2. Location Services, once they have answered (see startLocating);
**   3. the main city of the time zone;
**   4. a guess from the time zone's offset: the sun is about right, and
**      the weather is not asked.
*/
- (void)findPlace
{
	char		path[1024];
	NSTimeZone	*zone;

	[NSTimeZone resetSystemTimeZone];
	zone = NSTimeZone.systemTimeZone;
	_place_from_file = (bip_path(path, sizeof(path), "location") == 0
		&& place_read(&_place, path) == 0);
	if (_place_from_file)
		_place_name = @"~/.bip/location";
	if (_place_from_file || _located)
		return ;
	_place_name = zone.name;
	if (place_from_zone(&_place, zone.name.UTF8String, ZONE_TAB) == 0)
		return ;
	_place_name = nil;
	_place.latitude = 45.0;
	_place.longitude = (zone.secondsFromGMT
			- zone.daylightSavingTimeOffset) / 240.0;
}

/*
** Location Services: the Mac's position (from Wi-Fi), as in Maps. macOS
** asks the user once; until then, or if refused, the time zone's city
** stays. When ~/.bip/location exists, it wins and nothing is asked.
*/
- (void)startLocating
{
	if (_place_from_file)
		return ;
	_locator = [[CLLocationManager alloc] init];
	_locator.delegate = self;
	_locator.desiredAccuracy = kCLLocationAccuracyKilometer;
	if (_locator.authorizationStatus == kCLAuthorizationStatusNotDetermined)
		[_locator requestWhenInUseAuthorization];
}

/* Every 30 min, and right after a wake: the Mac may have traveled */
- (void)locate:(time_t)now
{
	if (_locator == nil
		|| (now - _located_at < LOCATE_INTERVAL && now >= _located_at))
		return ;
	_located_at = now;
	if (_locator.authorizationStatus == kCLAuthorizationStatusAuthorizedAlways)
		[_locator requestLocation];
}

/* CLLocationManagerDelegate: permission given (or taken back) */
- (void)locationManagerDidChangeAuthorization:(CLLocationManager *)manager
{
	(void)manager;
	_located_at = 0;
}

/* CLLocationManagerDelegate: here is the Mac. In a new area (more than
** about 10 km away), the forecast and the city name are asked again. */
- (void)locationManager:(CLLocationManager *)manager
	didUpdateLocations:(NSArray<CLLocation *> *)locations
{
	CLLocation	*where;
	t_place		place;

	(void)manager;
	where = locations.lastObject;
	if (where == nil || where.horizontalAccuracy < 0 || _place_from_file)
		return ;
	place.latitude = where.coordinate.latitude;
	place.longitude = where.coordinate.longitude;
	if (!_located || !same_area(place, _place))
	{
		_place_name = @"your location";
		_weather_asked = 0;
		[self findCity:place];
	}
	_place = place;
	_located = YES;
}

- (void)locationManager:(CLLocationManager *)manager
	didFailWithError:(NSError *)error
{
	(void)manager;
	NSLog(@"No position from Location Services (%@): the sky stays "
		"where it was.", error.localizedDescription);
}

/* The city's name, for the menu: Apple Maps (MapKit) gets the position
** rounded to about a kilometer */
- (void)findCity:(t_place)place
{
	CLLocation	*rounded;

	rounded = [[CLLocation alloc]
		initWithLatitude:round(place.latitude * 100.0) / 100.0
		longitude:round(place.longitude * 100.0) / 100.0];
	_geocoding = [[MKReverseGeocodingRequest alloc] initWithLocation:rounded];
	[_geocoding getMapItemsWithCompletionHandler:
		^(NSArray<MKMapItem *> *items, NSError *error) {
			NSString	*city;

			(void)error;
			city = items.firstObject.addressRepresentations.cityName;
			dispatch_async(dispatch_get_main_queue(), ^{
				if (city.length == 0)
					return ;
				self->_place_name = city;
				fprintf(stderr, "Sky of %s.\n", city.UTF8String);
			});
		}];
}

- (void)createSession
{
	NSURLSessionConfiguration	*config;

	config = NSURLSessionConfiguration.ephemeralSessionConfiguration;
	config.timeoutIntervalForRequest = WEATHER_TIMEOUT;
	config.timeoutIntervalForResource = WEATHER_TIMEOUT;
	_session = [NSURLSession sessionWithConfiguration:config];
}

/* Every 30 min (5 min after a failure): asks for the weather. The answer
** arrives on another thread, and is handed back to the main one. */
- (void)askWeather:(time_t)now
{
	time_t		wait;
	NSString	*address;

	wait = WEATHER_INTERVAL;
	if (_weather_time < _weather_asked)
		wait = WEATHER_RETRY;
	if (_place_name == nil || _weather_waiting
		|| (now - _weather_asked < wait && now >= _weather_asked))
		return ;
	_weather_asked = now;
	_weather_waiting = YES;
	address = [NSString stringWithFormat:WEATHER_URL, _place.latitude,
		_place.longitude];
	[[_session dataTaskWithURL:[NSURL URLWithString:address]
		completionHandler:^(NSData *data, NSURLResponse *response,
			NSError *error) {
			int	code;

			(void)error;
			code = weather_code(data, response);
			dispatch_async(dispatch_get_main_queue(), ^{
				[self receiveWeather:code];
			});
		}] resume];
}

- (void)receiveWeather:(int)code
{
	_weather_waiting = NO;
	if (code < 0)
	{
		if (!_weather_failing)
			NSLog(@"No weather from Open-Meteo: trying again in 5 minutes.");
		_weather_failing = YES;
		return ;
	}
	_weather_failing = NO;
	_weather = weather_from_code(code);
	_weather_time = time(NULL);
}

/* The sky right now: real sun, and the weather if it is recent */
- (t_sky)skyAt:(time_t)now
{
	t_sky	sky;

	sky_sun(&sky, _place, now);
	sky.weather = WEATHER_UNKNOWN;
	if (_weather_time != 0 && now >= _weather_time
		&& now - _weather_time < WEATHER_EXPIRY)
		sky.weather = _weather;
	return (sky);
}

/* Moved to another time zone: new place, new forecast (with Location
** Services, they will tell where the Mac now is) */
- (void)timeZoneChanged:(NSNotification *)notification
{
	(void)notification;
	_located_at = 0;
	if (_located)
		return ;
	[self findPlace];
	_weather_time = 0;
	_weather_asked = 0;
}

/* ----- Drawing ---------------------------------------------------------- */

/* Draws the world; the view is only redrawn if the image changed */
- (void)drawWorld
{
	t_sky	sky;

	sky = [self skyAt:time(NULL)];
	scene_draw(&_scene, &_bip, &sky);
	if (memcmp(_shown_world, _scene.pixels, sizeof(_shown_world)) == 0
		&& memcmp(_shown_text, _scene.text, sizeof(_shown_text)) == 0)
		return ;
	memcpy(_shown_world, _scene.pixels, sizeof(_shown_world));
	memcpy(_shown_text, _scene.text, sizeof(_shown_text));
	_view.needsDisplay = YES;
}

/* Next frame of the Control Strip icon */
- (void)drawIcon
{
	scene_icon(&_scene, &_bip, ++_icon_frames, time(NULL));
	if (memcmp(_shown_icon, _scene.icon, sizeof(_shown_icon)) == 0)
		return ;
	memcpy(_shown_icon, _scene.icon, sizeof(_shown_icon));
	_icon_button.image = sharp_image(_scene.icon, ICON_WIDTH,
			ICON_HEIGHT, ICON_SIZE_PT);
}

/* Menu bar: a still image, only changed when Bip's state changes */
- (void)updateStatusItem
{
	int	state;

	state = _bip.stage + 4 * _bip.asleep + 8 * bip_sulks(&_bip)
		+ 16 * bip_needs_care(&_bip) + 32 * _bip.egg_taps
		+ 256 * (bip_level(&_bip) >= CROWN_LEVEL);
	if (state == _menu_state)
		return ;
	_menu_state = state;
	scene_icon(&_scene, &_bip, MENU_STILL_FRAME, 0);
	_status_item.button.image = sharp_image(_scene.icon, ICON_WIDTH,
			ICON_HEIGHT, MENU_ICON_SIZE_PT);
}

/* ----- Timer ------------------------------------------------------------ */

/* 10 frames/s while the world is visible, 2 otherwise, none while asleep */
- (void)scheduleTimer
{
	double	interval;

	if (_mac_asleep)
		return ;
	interval = 1.0 / ICON_ONLY_FPS;
	if (_world_visible)
		interval = 1.0 / FRAMES_PER_SECOND;
	if (_timer != nil && _timer.timeInterval == interval)
		return ;
	[_timer invalidate];
	_timer = [NSTimer timerWithTimeInterval:interval target:self
		selector:@selector(tick:) userInfo:nil repeats:YES];
	_timer.tolerance = interval / 10;
	[NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
}

- (void)stopTimer
{
	[_timer invalidate];
	_timer = nil;
}

/* Called 10 or 2 times per second */
- (void)tick:(NSTimer *)timer
{
	time_t	now;

	(void)timer;
	now = time(NULL);
	bip_advance(&_bip, now);
	[self readCommits:now];
	[self locate:now];
	[self askWeather:now];
	if (now - _last_save >= SAVE_INTERVAL)
		[self saveBip];
	if (_world_visible)
	{
		scene_animate(&_scene, &_bip, now);
		[self drawWorld];
	}
	_ticks++;
	if (!_world_visible
		|| _ticks % (FRAMES_PER_SECOND / ICON_ONLY_FPS) == 0)
		[self drawIcon];
	[self updateStatusItem];
}

/* ----- Touch Bar -------------------------------------------------------- */

/* The Control Strip icon: a button that opens or closes the world */
- (void)createIcon
{
	scene_icon(&_scene, &_bip, 0, time(NULL));
	_icon_button = [NSButton buttonWithImage:sharp_image(_scene.icon,
			ICON_WIDTH, ICON_HEIGHT, ICON_SIZE_PT)
		target:self action:@selector(toggleWorld:)];
	_icon_button.imageScaling = NSImageScaleProportionallyDown;
	_icon = [[NSCustomTouchBarItem alloc] initWithIdentifier:ID_ICON];
	_icon.view = _icon_button;
}

/*
** Registers the icon in the Control Strip and makes it visible there. It
** can be called while the icon is already there: it does not show twice.
*/
- (void)installIcon
{
	[NSTouchBarItem addSystemTrayItem:_icon];
	g_control_strip_presence(ID_ICON, YES);
}

/* Prepares the world bar (its content comes from the delegate) */
- (void)createWorld
{
	_view = [[WorldView alloc] initWithFrame:
		NSMakeRect(0, 0, WORLD_WIDTH_PT, WORLD_HEIGHT_PT)];
	_view.pixels = _shown_world;
	_view.textPixels = _shown_text;
	_view.delegate = self;
	_world = [[NSTouchBar alloc] init];
	_world.delegate = self;
	_world.defaultItemIdentifiers = @[ID_WORLD];
	if ([MonitorView isAvailable])
	{
		_monitor = [[MonitorView alloc] initWithFrame:NSZeroRect];
		_world.defaultItemIdentifiers = @[ID_WORLD, ID_MONITOR];
	}
	[self drawWorld];
}

/* NSTouchBarDelegate: builds the item the bar asks for */
- (NSTouchBarItem *)touchBar:(NSTouchBar *)bar
	makeItemForIdentifier:(NSTouchBarItemIdentifier)identifier
{
	(void)bar;
	if ([identifier isEqualToString:ID_MONITOR])
	{
		_monitor_item = [[NSCustomTouchBarItem alloc]
			initWithIdentifier:ID_MONITOR];
		_monitor_item.view = _monitor;
		return (_monitor_item);
	}
	if (![identifier isEqualToString:ID_WORLD])
		return (nil);
	_world_item = [[NSCustomTouchBarItem alloc] initWithIdentifier:ID_WORLD];
	_world_item.view = _view;
	return (_world_item);
}

/* Shows the world on top of every app */
- (void)showWorld:(id)sender
{
	(void)sender;
	_world_wanted = YES;
	[NSTouchBar presentSystemModalTouchBar:_world
		placement:PLACEMENT_WITH_CONTROL_STRIP
		systemTrayItemIdentifier:ID_ANCHOR];
}

/* "Show Bip" menu: also puts the icon back, in case macOS removed it from
** the Control Strip */
- (void)showBipFromMenu:(id)sender
{
	[self installIcon];
	[self showWorld:sender];
}

/* Puts the icon back and reopens the world if it was open before sleep or
** the screen lock */
- (void)restoreTouchBar
{
	if (_world_wanted && !_world_visible)
		[self showBipFromMenu:nil];
	else
		[self installIcon];
}

/* Tap on the icon: opens the world, or closes it if it is open */
- (void)toggleWorld:(id)sender
{
	if (_world_visible)
		[NSTouchBar minimizeSystemModalTouchBar:_world];
	else
		[self showWorld:sender];
}

/* WorldViewDelegate: a tap, forwarded to the engine */
- (void)worldView:(WorldView *)view touchX:(int)x y:(int)y
{
	(void)view;
	if (scene_touch(&_scene, &_bip, x, y, time(NULL)) != RES_IGNORED)
		[self saveBip];
	[self drawWorld];
	[self updateStatusItem];
}

/* WorldViewDelegate: the world shows up or goes away */
- (void)worldView:(WorldView *)view isVisible:(BOOL)visible
{
	(void)view;
	_world_visible = visible;
	if (!_mac_asleep && !_locked)
		_world_wanted = visible;
	[self scheduleTimer];
}

/* ----- Menu bar --------------------------------------------------------- */

- (void)createStatusItem
{
	NSMenu		*menu;
	NSMenuItem	*show_item;

	_status_item = [NSStatusBar.systemStatusBar
		statusItemWithLength:NSVariableStatusItemLength];
	menu = [[NSMenu alloc] init];
	show_item = [menu addItemWithTitle:@"Show Bip"
		action:@selector(showBipFromMenu:) keyEquivalent:@""];
	show_item.target = self;
	_weather_item = [menu addItemWithTitle:@"" action:NULL
		keyEquivalent:@""];
	menu.delegate = self;
	[menu addItem:NSMenuItem.separatorItem];
	_login_item = [menu addItemWithTitle:@"Open at Login"
		action:@selector(toggleOpenAtLogin:) keyEquivalent:@""];
	_login_item.target = self;
	[menu addItemWithTitle:@"Quit" action:@selector(terminate:)
		keyEquivalent:@"q"];
	_status_item.menu = menu;
	_menu_state = -1;
	[self updateStatusItem];
}

/* "Open at Login" menu item: ticked when macOS opens Bip at login */
- (void)toggleOpenAtLogin:(id)sender
{
	(void)sender;
	set_open_at_login(!opens_at_login());
}

/* NSMenuDelegate: the menu opens, its weather line (greyed out: it has no
** action) and the "Open at Login" tick are brought up to date */
- (void)menuNeedsUpdate:(NSMenu *)menu
{
	t_sky	sky;

	(void)menu;
	_login_item.state = opens_at_login() ? NSControlStateValueOn
		: NSControlStateValueOff;
	sky = [self skyAt:time(NULL)];
	if (_place_name == nil)
		_weather_item.title = @"Weather: place unknown";
	else if (sky.weather != WEATHER_UNKNOWN)
		_weather_item.title = [NSString stringWithFormat:@"Weather (%@): %s",
			_place_name, weather_name(sky.weather)];
	else
		_weather_item.title = _weather_failing ? @"Weather: unavailable"
			: @"Weather: on its way";
}

/* ----- Sleep and screen lock -------------------------------------------- */

- (void)observeSleep
{
	NSNotificationCenter	*center;

	center = NSWorkspace.sharedWorkspace.notificationCenter;
	[center addObserver:self selector:@selector(macWillSleep:)
		name:NSWorkspaceWillSleepNotification object:nil];
	[center addObserver:self selector:@selector(macWillSleep:)
		name:NSWorkspaceScreensDidSleepNotification object:nil];
	[center addObserver:self selector:@selector(macDidWake:)
		name:NSWorkspaceDidWakeNotification object:nil];
	[center addObserver:self selector:@selector(macDidWake:)
		name:NSWorkspaceScreensDidWakeNotification object:nil];
	[NSNotificationCenter.defaultCenter addObserver:self
		selector:@selector(timeZoneChanged:)
		name:NSSystemTimeZoneDidChangeNotification object:nil];
}

/*
** These two notifications are not documented by Apple: loginwindow sends
** them (they exist on macOS 27.2.1). Bip is almost never the active app:
** without "DeliverImmediately", macOS would hold them until it becomes one.
*/
- (void)observeLock
{
	NSDistributedNotificationCenter	*center;

	center = NSDistributedNotificationCenter.defaultCenter;
	[center addObserver:self selector:@selector(screenLocked:)
		name:@"com.apple.screenIsLocked" object:nil
		suspensionBehavior:NSNotificationSuspensionBehaviorDeliverImmediately];
	[center addObserver:self selector:@selector(screenUnlocked:)
		name:@"com.apple.screenIsUnlocked" object:nil
		suspensionBehavior:NSNotificationSuspensionBehaviorDeliverImmediately];
}

/* Screen off or Mac asleep: save and stop animating. Whatever the Touch
** Bar does with the world during sleep does not count. */
- (void)macWillSleep:(NSNotification *)notification
{
	(void)notification;
	_mac_asleep = YES;
	_monitor.paused = YES;
	[self stopTimer];
	[self saveBip];
}

/*
** On wake: catch up the time, then restore the Touch Bar. If the screen is
** locked, macOS refuses to let Bip touch the Control Strip: wait for the
** unlock. The icon is never removed before being put back: removing works
** even when locked, putting back does not.
*/
- (void)macDidWake:(NSNotification *)notification
{
	(void)notification;
	if (!_mac_asleep)
		return ;
	_mac_asleep = NO;
	_monitor.paused = NO;
	_located_at = 0;
	bip_advance(&_bip, time(NULL));
	if (!_locked)
		[self restoreTouchBar];
	[self scheduleTimer];
	[self saveBip];
}

- (void)screenLocked:(NSNotification *)notification
{
	(void)notification;
	_locked = YES;
}

/* Unlocked: the Control Strip accepts Bip's icon again */
- (void)screenUnlocked:(NSNotification *)notification
{
	(void)notification;
	_locked = NO;
	if (!_mac_asleep)
		[self restoreTouchBar];
}

/* ----- Launch and quit -------------------------------------------------- */

/* Without this, macOS slows down the timers of a windowless app (App Nap)
** and Bip would move in fits and starts */
- (void)preventAppNap
{
	_activity = [NSProcessInfo.processInfo beginActivityWithOptions:
		NSActivityUserInitiatedAllowingIdleSystemSleep
		reason:@"Bip animates the Touch Bar"];
}

/* The order of the Touch Bar calls follows MTMR's */
- (void)applicationDidFinishLaunching:(NSNotification *)notification
{
	(void)notification;
	check_private_apis();
	[self loadBip];
	[self findPlace];
	[self startLocating];
	[self createSession];
	[self preventAppNap];
	g_show_close_box(YES);
	[self createIcon];
	[self installIcon];
	[self createWorld];
	[self createStatusItem];
	[self observeSleep];
	[self observeLock];
	[self showWorld:nil];
	[self scheduleTimer];
	fprintf(stderr, "Bip is running (save file: %s).\n", _save_path);
	fprintf(stderr, "Sky of %s.\n", _place_name ? _place_name.UTF8String
		: "an unknown place: no weather");
}

- (void)applicationWillTerminate:(NSNotification *)notification
{
	(void)notification;
	if (_icon == nil)
		return ;
	[self saveBip];
	[NSTouchBar dismissSystemModalTouchBar:_world];
	g_control_strip_presence(ID_ICON, NO);
	[NSTouchBarItem removeSystemTrayItem:_icon];
	fprintf(stderr, "\nBip has stopped, it is saved.\n");
}

@end

/* ========================================================================== */
/*  Entry point                                                               */
/* ========================================================================== */

/* Globals: NSApp.delegate is only a weak reference, and the signal sources
** must stay alive as long as the app runs. */
static AppDelegate			*g_delegate;
static dispatch_source_t	g_signals[2];

/* True if another copy of Bip is already running */
static BOOL	already_running(void)
{
	NSString	*identifier;
	NSArray		*copies;

	identifier = NSBundle.mainBundle.bundleIdentifier;
	if (identifier == nil)
		return (NO);
	copies = [NSRunningApplication
		runningApplicationsWithBundleIdentifier:identifier];
	for (NSRunningApplication *app in copies)
		if (app.processIdentifier != getpid())
			return (YES);
	return (NO);
}

/* Ctrl+C (SIGINT) or kill (SIGTERM): quit cleanly through AppKit, which
** saves Bip and removes the icon */
static dispatch_source_t	watch_signal(int number)
{
	dispatch_source_t	source;

	signal(number, SIG_IGN);
	source = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, number, 0,
		dispatch_get_main_queue());
	dispatch_source_set_event_handler(source, ^{
		[NSApp terminate:nil];
	});
	dispatch_resume(source);
	return (source);
}

int	main(int argc, char **argv)
{
	int	status;

	@autoreleasepool
	{
		status = (argc == 2) ? login_option(argv[1]) : -1;
		if (status >= 0)
			return (status);
		[NSApplication sharedApplication];
		if (already_running())
		{
			fprintf(stderr, "Bip is already running: this copy quits.\n");
			return (0);
		}
		[NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
		g_delegate = [[AppDelegate alloc] init];
		NSApp.delegate = g_delegate;
		g_signals[0] = watch_signal(SIGINT);
		g_signals[1] = watch_signal(SIGTERM);
		[NSApp run];
	}
	return (0);
}
