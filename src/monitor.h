/*
** monitor.h — CPU and RAM gauges, shown to the right of Bip's world.
*/

#ifndef MONITOR_H
# define MONITOR_H

# import <Cocoa/Cocoa.h>

@interface MonitorView : NSView

/* True if minitop is installed (~/bin/minitop): without it, no gauges */
+ (BOOL)isAvailable;

/* YES while the Mac or its screen sleeps: nothing is measured */
@property (nonatomic, assign) BOOL	paused;

@end

#endif
