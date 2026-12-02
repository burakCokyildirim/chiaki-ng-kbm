// macOS mouse look: the counterpart of mouselook_win.cpp.
//
// Windows gets unaccelerated deltas from WM_INPUT and keeps the cursor inside the window
// with ClipCursor. macOS has neither, so:
//   * an NSEvent local monitor reads deltaX/deltaY of mouse-moved/dragged events and the
//     button transitions, and pushes them to the callback set with MouseLookSetRawCallback;
//   * CGAssociateMouseAndMouseCursorPosition(false) freezes the (hidden) cursor in the
//     middle of the window while the mouse keeps reporting movement.
//
// While captured, the events the callback consumes are swallowed so Qt never sees them
// (otherwise fast left clicks would also reach Qt as double clicks and toggle fullscreen).
//
// Set CHIAKI_MOUSELOOK_DEBUG=1 in the environment to print one line per second with the
// number of packets and the summed movement to stderr.

#include "mouselook_win.h"

#ifdef __APPLE__

#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>
#import <GameController/GameController.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

MouseLookRawCallback g_cb = nullptr;
void *g_ctx = nullptr;
id g_monitor = nil;
void *g_view = nullptr; // NSView * of the stream window, not retained
bool g_captured = false;
bool g_coalescing_before = true;

// Raw movement from GameController's GCMouse: not affected by macOS pointer speed or
// acceleration. NSEvent movement is ignored while raw packets keep arriving; when they stop
// (no GCMouse, a device that doesn't report one, a mouse unplugged) NSEvent deltas take over.
constexpr CFTimeInterval RAW_FRESH = 0.1;
bool g_raw_wanted = true;
CFAbsoluteTime g_raw_last = 0;
id g_raw_observer = nil;
double g_raw_rem_x = 0.0;
double g_raw_rem_y = 0.0;
long g_dbg_raw = 0;
uint32_t g_swallowed_down = 0; // buttons whose press was kept from Qt: keep their release too
double g_rem_x = 0.0;
double g_rem_y = 0.0;

bool g_debug = false;
long g_dbg_packets = 0;
double g_dbg_max_gap = 0; // longest pause between packets while moving (under 0.2 s)
CFAbsoluteTime g_dbg_last_packet = 0;
long g_dbg_sum_x = 0;
long g_dbg_sum_y = 0;
CFAbsoluteTime g_dbg_last = 0;

NSView *View()
{
	return (__bridge NSView *)g_view;
}

bool IsMoveEvent(NSEventType type)
{
	return type == NSEventTypeMouseMoved || type == NSEventTypeLeftMouseDragged
		|| type == NSEventTypeRightMouseDragged || type == NSEventTypeOtherMouseDragged;
}

uint16_t ButtonFlags(NSEvent *event)
{
	switch(event.type)
	{
		case NSEventTypeLeftMouseDown: return MOUSELOOK_LEFT_DOWN;
		case NSEventTypeLeftMouseUp: return MOUSELOOK_LEFT_UP;
		case NSEventTypeRightMouseDown: return MOUSELOOK_RIGHT_DOWN;
		case NSEventTypeRightMouseUp: return MOUSELOOK_RIGHT_UP;
		case NSEventTypeOtherMouseDown:
			// 2 = middle, 3 = back side button, 4 = forward side button (same as XBUTTON1/2)
			switch(event.buttonNumber)
			{
				case 2: return MOUSELOOK_MIDDLE_DOWN;
				case 3: return MOUSELOOK_X1_DOWN;
				case 4: return MOUSELOOK_X2_DOWN;
				default: return 0;
			}
		case NSEventTypeOtherMouseUp:
			switch(event.buttonNumber)
			{
				case 2: return MOUSELOOK_MIDDLE_UP;
				case 3: return MOUSELOOK_X1_UP;
				case 4: return MOUSELOOK_X2_UP;
				default: return 0;
			}
		default:
			return 0;
	}
}

bool IsButtonDown(NSEventType type)
{
	return type == NSEventTypeLeftMouseDown || type == NSEventTypeRightMouseDown
		|| type == NSEventTypeOtherMouseDown;
}

bool IsButtonUp(NSEventType type)
{
	return type == NSEventTypeLeftMouseUp || type == NSEventTypeRightMouseUp
		|| type == NSEventTypeOtherMouseUp;
}

// Content area of the view in Cocoa screen coordinates (origin bottom-left of the primary display)
NSRect ViewScreenRect(NSView *view)
{
	if(!view || !view.window)
		return NSZeroRect;
	NSRect in_window = [view convertRect:view.bounds toView:nil];
	return [view.window convertRectToScreen:in_window];
}

// Cocoa screen coordinates -> Quartz global display coordinates (origin top-left of the primary display)
CGPoint ToQuartz(NSPoint p)
{
	NSScreen *primary = NSScreen.screens.firstObject;
	CGFloat height = primary ? primary.frame.size.height : 0;
	return CGPointMake(p.x, height - p.y);
}

void WarpToCenter(NSView *view)
{
	NSRect r = ViewScreenRect(view);
	if(NSIsEmptyRect(r))
		return;
	CGWarpMouseCursorPosition(ToQuartz(NSMakePoint(NSMidX(r), NSMidY(r))));
}

bool CursorInside(NSView *view)
{
	NSRect r = NSInsetRect(ViewScreenRect(view), 4, 4);
	if(NSIsEmptyRect(r))
		return true;
	return NSPointInRect(NSEvent.mouseLocation, r);
}

void DebugPacket(int dx, int dy, bool raw)
{
	if(!g_debug)
		return;
	g_dbg_packets++;
	if(raw)
		g_dbg_raw++;
	g_dbg_sum_x += dx;
	g_dbg_sum_y += dy;
	CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
	double gap = now - g_dbg_last_packet;
	if(gap < 0.2)
		g_dbg_max_gap = std::fmax(g_dbg_max_gap, gap);
	g_dbg_last_packet = now;
	if(now - g_dbg_last >= 1.0)
	{
		fprintf(stderr, "[mouselook] packets=%ld sum_dx=%ld sum_dy=%ld captured=%d raw=%ld secs=%.1f max_gap_ms=%.0f\n",
				g_dbg_packets, g_dbg_sum_x, g_dbg_sum_y, g_captured ? 1 : 0, g_dbg_raw,
				g_dbg_last > 0 ? now - g_dbg_last : 0.0, g_dbg_max_gap * 1000);
		g_dbg_max_gap = 0;
		g_dbg_raw = 0;
		g_dbg_packets = g_dbg_sum_x = g_dbg_sum_y = 0;
		g_dbg_last = now;
	}
}

NSEvent *HandleEvent(NSEvent *event)
{
	NSEventType type = event.type;
	bool down = IsButtonDown(type);
	bool up = IsButtonUp(type);
	uint32_t bit = (down || up) ? 1u << (event.buttonNumber & 31) : 0;
	// Qt must see press and release in pairs: a release is only kept from it when its press
	// was. A button held before capture began still gets its release delivered to Qt.
	bool swallow = !up || (g_swallowed_down & bit);
	g_swallowed_down &= ~bit;

	NSView *view = View();
	// Events for other windows of the app (dialogs, settings) are not ours
	bool ours = g_captured && g_cb && !(view && event.window && event.window != view.window);
	if(!ours)
		return (up && swallow) ? nil : event;

	int dx = 0;
	int dy = 0;
	bool raw_active = g_raw_wanted && CFAbsoluteTimeGetCurrent() - g_raw_last < RAW_FRESH;
	if(IsMoveEvent(event.type) && !raw_active)
	{
		// Deltas are in points and fractional on some devices: carry the remainder over
		double fx = event.deltaX + g_rem_x;
		double fy = event.deltaY + g_rem_y;
		dx = (int)std::trunc(fx);
		dy = (int)std::trunc(fy);
		g_rem_x = fx - dx;
		g_rem_y = fy - dy;
	}
	uint16_t flags = ButtonFlags(event);
	// Not consumed: mouse look ended but the capture timer hasn't released the cursor yet
	if(!g_cb(g_ctx, dx, dy, flags))
		return (up && swallow) ? nil : event;
	if(dx || dy || flags)
		DebugPacket(dx, dy, false);
	if(down)
		g_swallowed_down |= bit;
	return swallow ? nil : event;
}

void HandleRawMove(float delta_x, float delta_y)
{
	if(!g_raw_wanted || !g_captured || !g_cb)
		return;
	// Like NSEvents for other windows: a dialog in front gets the mouse
	NSView *view = View();
	if(view && NSApp.keyWindow != view.window)
		return;
	g_raw_last = CFAbsoluteTimeGetCurrent();
	// GameController's y axis points up, NSEvent's (and the stick math's) down
	double fx = delta_x + g_raw_rem_x;
	double fy = -delta_y + g_raw_rem_y;
	int dx = (int)std::trunc(fx);
	int dy = (int)std::trunc(fy);
	g_raw_rem_x = fx - dx;
	g_raw_rem_y = fy - dy;
	if((dx || dy) && g_cb(g_ctx, dx, dy, 0))
		DebugPacket(dx, dy, true);
}

void WatchRawMouse(GCMouse *mouse) API_AVAILABLE(macos(11.0))
{
	mouse.handlerQueue = dispatch_get_main_queue();
	mouse.mouseInput.mouseMovedHandler = ^(GCMouseInput *, float delta_x, float delta_y) {
		HandleRawMove(delta_x, delta_y);
	};
}

void StartRawMouse()
{
	if(@available(macOS 11.0, *))
	{
		if(g_raw_observer)
			return;
		for(GCMouse *mouse in GCMouse.mice)
			WatchRawMouse(mouse);
		id observer = [NSNotificationCenter.defaultCenter addObserverForName:GCMouseDidConnectNotification
			object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *note) {
				WatchRawMouse((GCMouse *)note.object);
			}];
#if __has_feature(objc_arc)
		g_raw_observer = observer;
#else
		g_raw_observer = [observer retain];
#endif
	}
}

void StopRawMouse()
{
	if(@available(macOS 11.0, *))
	{
		if(!g_raw_observer)
			return;
		[NSNotificationCenter.defaultCenter removeObserver:g_raw_observer];
#if !__has_feature(objc_arc)
		[g_raw_observer release];
#endif
		g_raw_observer = nil;
		for(GCMouse *mouse in GCMouse.mice)
			mouse.mouseInput.mouseMovedHandler = nil;
	}
}

void RemoveMonitor()
{
	if(!g_monitor)
		return;
	[NSEvent removeMonitor:g_monitor];
#if !__has_feature(objc_arc)
	[g_monitor release];
#endif
	g_monitor = nil;
	g_swallowed_down = 0;
}

} // namespace

bool MouseLookRegisterRawInput(void *nsview)
{
	if(nsview)
		g_view = nsview;
	if(g_monitor)
		return true;
	g_debug = getenv("CHIAKI_MOUSELOOK_DEBUG") != nullptr;

	NSEventMask mask = NSEventMaskMouseMoved
		| NSEventMaskLeftMouseDragged | NSEventMaskRightMouseDragged | NSEventMaskOtherMouseDragged
		| NSEventMaskLeftMouseDown | NSEventMaskLeftMouseUp
		| NSEventMaskRightMouseDown | NSEventMaskRightMouseUp
		| NSEventMaskOtherMouseDown | NSEventMaskOtherMouseUp;
	id monitor = [NSEvent addLocalMonitorForEventsMatchingMask:mask handler:^NSEvent *(NSEvent *event) {
		return HandleEvent(event);
	}];
	if(!monitor)
		return false;
	StartRawMouse();
#if __has_feature(objc_arc)
	g_monitor = monitor;
#else
	g_monitor = [monitor retain];
#endif
	return true;
}

bool MouseLookParseRawInput(void *, int *, int *, uint16_t *)
{
	// Packets arrive through the NSEvent monitor, never through nativeEvent()
	return false;
}

void MouseLookClipCursor(void *nsview, bool on)
{
	if(!on || !nsview)
	{
		if(g_captured)
		{
			CGAssociateMouseAndMouseCursorPosition(true);
			NSEvent.mouseCoalescingEnabled = g_coalescing_before;
			g_captured = false;
		}
		g_rem_x = g_rem_y = 0.0;
		g_raw_rem_x = g_raw_rem_y = 0.0;
		return;
	}

	g_view = nsview;
	NSView *view = View();
	if(!g_captured)
	{
		// Without this, macOS ignores real mouse movement for ~0.25 s after a warp
		CGEventSourceRef source = CGEventSourceCreate(kCGEventSourceStateCombinedSessionState);
		if(source)
		{
			CGEventSourceSetLocalEventsSuppressionInterval(source, 0.0);
			CFRelease(source);
		}
		WarpToCenter(view);
		CGAssociateMouseAndMouseCursorPosition(false);
		g_rem_x = g_rem_y = 0.0;
		g_captured = true;
		// Merged events arrive less often than the stick is updated
		g_coalescing_before = NSEvent.mouseCoalescingEnabled;
		NSEvent.mouseCoalescingEnabled = NO;
		// NSWindow only generates mouse-moved events when asked to
		if(view.window)
			view.window.acceptsMouseMovedEvents = YES;
		return;
	}

	// Called again every capture tick: the window may have moved, resized or gone fullscreen.
	// Clicks go to whatever is under the (hidden, frozen) cursor, so keep it inside the window.
	if(!CursorInside(view))
		WarpToCenter(view);
}

void MouseLookBeep(bool on)
{
	NSSound *sound = [NSSound soundNamed:(on ? @"Tink" : @"Pop")];
	if(sound)
		[sound play];
	else
		NSBeep();
}

void MouseLookSetRawCallback(MouseLookRawCallback cb, void *ctx)
{
	g_cb = cb;
	g_ctx = ctx;
	if(!cb)
	{
		StopRawMouse();
		RemoveMonitor();
		g_view = nullptr;
	}
}

void MouseLookSetRawInput(bool raw)
{
	g_raw_wanted = raw;
}

#endif
