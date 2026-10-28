// 15 august 2015
#import "uipriv_darwin.h"
#include "drop.h"
#include "../common/toolbar.h"

#define defaultStyleMask (NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable)

struct uiWindow {
	uiDarwinControl c;
	uiprivDropEndpoint *drop;
	NSWindow *window;
	uiControl *child;
	uiToolbar *toolbar;
	int margined;
	int (*onClosing)(uiWindow *, void *);
	void *onClosingData;
	uiprivSingleChildConstraints constraints;
	void (*onContentSizeChanged)(uiWindow *, void *);
	void *onContentSizeChangedData;
	BOOL suppressSizeChanged;
	void (*onFocusChanged)(uiWindow*, void *);
	void *onFocusChangedData;
	void (*onPositionChanged)(uiWindow*, void *);
	void *onPositionChangedData;
	BOOL suppressPositionChanged;
	int fullscreen;
	int borderless;
	int resizeable;
	int focused;
};

static NSWindowStyleMask windowStyleMask(uiWindow *w)
{
	NSWindowStyleMask styleMask;

	styleMask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
	if (w->resizeable)
		styleMask |= NSWindowStyleMaskResizable;
	return styleMask;
}

@implementation uiprivNSWindow

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender
{
	return uiprivDarwinDropOver(uiprivDarwinDropEndpoint(self), sender, [self contentView], YES);
}
- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender
{
	return [self draggingEntered:sender];
}
- (void)draggingExited:(id<NSDraggingInfo>)sender
{
	uiprivDarwinDropLeave(uiprivDarwinDropEndpoint(self), sender);
}
- (void)draggingEnded:(id<NSDraggingInfo>)sender
{
	uiprivDarwinDropLeave(uiprivDarwinDropEndpoint(self), sender);
}
- (BOOL)prepareForDragOperation:(id<NSDraggingInfo>)sender
{
	return uiprivDarwinDropPrepare(uiprivDarwinDropEndpoint(self), sender);
}
- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender
{
	return uiprivDarwinDropPerform(uiprivDarwinDropEndpoint(self), sender, [self contentView], YES);
}

- (void)uiprivDoMove:(NSEvent *)initialEvent
{
	uiprivDoManualMove(self, initialEvent);
}

- (void)uiprivDoResize:(NSEvent *)initialEvent on:(uiWindowResizeEdge)edge
{
	uiprivDoManualResize(self, initialEvent, edge);
}

- (id)initWithWidth:(CGFloat)width height:(CGFloat)height uiWindow:(uiWindow *)w
{
	self = [super initWithContentRect:NSMakeRect(0, 0, width, height)
		styleMask:defaultStyleMask
		backing:NSBackingStoreBuffered
		defer:YES];

	if (self) {
		self->window = w;

		// Do NOT release when closed, we manually do so by calling
		// uiWindowDestroy()
		[self setReleasedWhenClosed:NO];

		[self setDelegate:self];
	}
	return self;
}

- (BOOL)windowShouldClose:(id)sender
{
	uiWindow *w = self->window;
	int close;

	if (!uiprivUserCallbackEnter(uiControl(w)))
		return NO;
	close = (*(w->onClosing))(w, w->onClosingData);
	if (close)
		uiControlDestroy(uiControl(w));
	uiprivUserCallbackLeave();
	return NO;
}

- (void)windowDidResize:(NSNotification *)note
{
	uiWindow *w = self->window;

	if (!w->suppressSizeChanged) {
		if (!uiprivUserCallbackEnter(uiControl(w)))
			return;
		(*(w->onContentSizeChanged))(w, w->onContentSizeChangedData);
		uiprivUserCallbackLeave();
	}
}

- (void)windowDidMove:(NSNotification *)note
{
	uiWindow *w = self->window;

	if (!w->suppressPositionChanged) {
		if (!uiprivUserCallbackEnter(uiControl(w)))
			return;
		(*(w->onPositionChanged))(w, w->onPositionChangedData);
		uiprivUserCallbackLeave();
	}
}

- (void)windowDidEnterFullScreen:(NSNotification *)note
{
	uiWindow *w = self->window;

	if (!w->suppressSizeChanged)
		w->fullscreen = 1;
}

- (void)windowDidExitFullScreen:(NSNotification *)note
{
	uiWindow *w = self->window;

	if (!w->suppressSizeChanged)
		w->fullscreen = 0;
	if (w->borderless)
		[w->window setStyleMask:NSWindowStyleMaskBorderless];
}

- (void)windowDidBecomeKey:(NSNotification *)note
{
	uiWindow *w = self->window;

	w->focused = 1;
	if (!uiprivUserCallbackEnter(uiControl(w)))
		return;
	(*(w->onFocusChanged))(w, w->onFocusChangedData);
	uiprivUserCallbackLeave();
}

- (void)windowDidResignKey:(NSNotification *)note
{
	uiWindow *w = self->window;

	w->focused = 0;
	if (!uiprivUserCallbackEnter(uiControl(w)))
		return;
	(*(w->onFocusChanged))(w, w->onFocusChangedData);
	uiprivUserCallbackLeave();
}

- (uiWindow *)window
{
	return self->window;
}

@end

static void removeConstraints(uiWindow *w)
{
	NSView *cv;

	cv = [w->window contentView];
	uiprivSingleChildConstraintsRemove(&(w->constraints), cv);
}

static void uiWindowDestroy(uiControl *c)
{
	uiWindow *w = uiWindow(c);

	uiprivDropDestroy(w->drop);
	w->drop = NULL;

	// hide the window
	[w->window orderOut:w->window];
	if (w->toolbar != NULL) {
		uiprivToolbarDetach(w->toolbar, w);
		w->toolbar = NULL;
	}
	removeConstraints(w);
	if (w->child != NULL) {
		uiControlSetParent(w->child, NULL);
		uiDarwinControlSetSuperview(uiDarwinControl(w->child), nil);
		uiControlDestroy(w->child);
	}
	[w->window release];
	uiFreeControl(uiControl(w));
}

uiDarwinControlDefaultHandle(uiWindow, window)

uiControl *uiWindowParent(uiControl *c)
{
	return NULL;
}

void uiWindowSetParent(uiControl *c, uiControl *parent)
{
	uiUserBugCannotSetParentOnToplevel("uiWindow");
}

static int uiWindowToplevel(uiControl *c)
{
	return 1;
}

static int uiWindowVisible(uiControl *c)
{
	uiWindow *w = uiWindow(c);

	return [w->window isVisible];
}

static void uiWindowShow(uiControl *c)
{
	uiWindow *w = uiWindow(c);

	[w->window makeKeyAndOrderFront:w->window];
}

static void uiWindowHide(uiControl *c)
{
	uiWindow *w = uiWindow(c);

	[w->window orderOut:w->window];
}

uiDarwinControlDefaultEnabled(uiWindow, window)
uiDarwinControlDefaultEnable(uiWindow, window)
uiDarwinControlDefaultDisable(uiWindow, window)

static void uiWindowSyncEnableState(uiDarwinControl *c, int enabled)
{
	uiWindow *w = uiWindow(c);

	if (uiDarwinShouldStopSyncEnableState(uiDarwinControl(w), enabled))
		return;
	if (w->child != NULL)
		uiDarwinControlSyncEnableState(uiDarwinControl(w->child), enabled);
}

static void uiWindowSetSuperview(uiDarwinControl *c, NSView *superview)
{
	// uiWindow is a top-level control and never has a superview.
}

static void windowRelayout(uiWindow *w)
{
	NSView *childView;
	NSView *contentView;

	removeConstraints(w);
	if (w->child == NULL || !uiControlVisible(w->child))
		return;
	childView = (NSView *) uiControlHandle(w->child);
	contentView = [w->window contentView];
	uiprivSingleChildConstraintsEstablish(&(w->constraints),
		contentView, childView,
		uiDarwinControlHugsTrailingEdge(uiDarwinControl(w->child)),
		uiDarwinControlHugsBottom(uiDarwinControl(w->child)),
		w->margined,
		@"uiWindow");
}

uiDarwinControlDefaultHugsTrailingEdge(uiWindow, window)
uiDarwinControlDefaultHugsBottom(uiWindow, window)

static void uiWindowChildEdgeHuggingChanged(uiDarwinControl *c)
{
	uiWindow *w = uiWindow(c);

	windowRelayout(w);
}

uiDarwinControlDefaultHuggingPriority(uiWindow, window)
uiDarwinControlDefaultSetHuggingPriority(uiWindow, window)

static void uiWindowChildVisibilityChanged(uiDarwinControl *c)
{
	uiWindow *w = uiWindow(c);

	windowRelayout(w);
}

char *uiWindowTitle(uiWindow *w)
{
	return uiDarwinNSStringToText([w->window title]);
}

void uiWindowSetTitle(uiWindow *w, const char *title)
{
	[w->window setTitle:uiprivToNSString(title)];
}

static CGFloat primaryScreenTop(void)
{
	NSArray *screens;

	screens = [NSScreen screens];
	if ([screens count] == 0)
		return 0;
	return NSMaxY([[screens objectAtIndex:0] frame]);
}

void uiWindowPosition(uiWindow *w, int *x, int *y)
{
	NSRect window;

	window = [w->window frame];
	*x = window.origin.x;
	*y = primaryScreenTop() - NSMaxY(window);
}

void uiWindowSetPosition(uiWindow *w, int x, int y)
{
	y = primaryScreenTop() - y;

	w->suppressPositionChanged = YES;
	[w->window setFrameTopLeftPoint:NSMakePoint(x, y)];
	w->suppressPositionChanged = NO;
}

void uiWindowOnPositionChanged(uiWindow *w, void (*f)(uiWindow *, void *), void *data)
{
	w->onPositionChanged = f;
	w->onPositionChangedData = data;
}

void uiWindowContentSize(uiWindow *w, int *width, int *height)
{
	NSRect r;

	r = [w->window contentRectForFrameRect:[w->window frame]];
	*width = r.size.width;
	*height = r.size.height;
}

void uiWindowSetContentSize(uiWindow *w, int width, int height)
{
	w->suppressSizeChanged = YES;
	[w->window setContentSize:NSMakeSize(width, height)];
	w->suppressSizeChanged = NO;
}

int uiWindowFullscreen(uiWindow *w)
{
	return w->fullscreen;
}

void uiWindowSetFullscreen(uiWindow *w, int fullscreen)
{
	if (w->fullscreen && fullscreen)
		return;
	if (!w->fullscreen && !fullscreen)
		return;
	if (fullscreen && w->borderless)		// borderless doesn't play nice with fullscreen; don't toggle while borderless
		return;
	w->fullscreen = fullscreen;
	w->suppressSizeChanged = YES;
	[w->window toggleFullScreen:w->window];
	w->suppressSizeChanged = NO;
	if (!w->fullscreen && w->borderless)		// borderless doesn't play nice with fullscreen; restore borderless after removing
		[w->window setStyleMask:NSWindowStyleMaskBorderless];
}

void uiWindowOnContentSizeChanged(uiWindow *w, void (*f)(uiWindow *, void *), void *data)
{
	w->onContentSizeChanged = f;
	w->onContentSizeChangedData = data;
}

void uiWindowOnFocusChanged(uiWindow *w, void (*f)(uiWindow *, void *), void *data)
{
	w->onFocusChanged = f;
	w->onFocusChangedData = data;
}

int uiWindowFocused(uiWindow *w)
{
	return w->focused;
}

void uiWindowOnClosing(uiWindow *w, int (*f)(uiWindow *, void *), void *data)
{
	w->onClosing = f;
	w->onClosingData = data;
}

int uiWindowBorderless(uiWindow *w)
{
	return w->borderless;
}

void uiWindowSetBorderless(uiWindow *w, int borderless)
{
	w->borderless = borderless;
	if (w->borderless) {
		// borderless doesn't play nice with fullscreen; wait for later
		if (!w->fullscreen)
			[w->window setStyleMask:NSWindowStyleMaskBorderless];
	} else {
		[w->window setStyleMask:windowStyleMask(w)];
	}
}

uiControl *uiWindowChild(uiWindow *w)
{
	if (uiprivControlDestroyPending(uiControl(w)))
		return NULL;
	return w->child;
}

void uiWindowSetChild(uiWindow *w, uiControl *child)
{
	NSView *childView;

	if (w->child != NULL) {
		childView = (NSView *) uiControlHandle(w->child);
		[childView removeFromSuperview];
		uiControlSetParent(w->child, NULL);
	}
	w->child = child;
	if (w->child != NULL) {
		uiControlSetParent(w->child, uiControl(w));
		childView = (NSView *) uiControlHandle(w->child);
		uiDarwinControlSetSuperview(uiDarwinControl(w->child), [w->window contentView]);
		uiDarwinControlSyncEnableState(uiDarwinControl(w->child), uiControlEnabledToUser(uiControl(w)));
	}
	windowRelayout(w);
}

void uiWindowSetToolbar(uiWindow *w, uiToolbar *t)
{
	if (w->toolbar == t)
		return;
	if (!uiprivToolbarCanAttach(t, w))
		return;
	if (w->toolbar != NULL)
		uiprivToolbarDetach(w->toolbar, w);
	w->toolbar = t;
	if (t != NULL)
		uiprivToolbarAttach(t, w);
}

uiToolbar *uiWindowToolbar(uiWindow *w)
{
	return w->toolbar;
}

int uiWindowMargined(uiWindow *w)
{
	return w->margined;
}

void uiWindowSetMargined(uiWindow *w, int margined)
{
	w->margined = margined;
	windowRelayout(w);
}

int uiWindowResizeable(uiWindow *w)
{
	return w->resizeable;
}

void uiWindowSetResizeable(uiWindow *w, int resizeable)
{
	w->resizeable = resizeable;
	if(resizeable) {
		[w->window setStyleMask:[w->window styleMask] | NSWindowStyleMaskResizable];
	} else {
		[w->window setStyleMask:[w->window styleMask] & ~NSWindowStyleMaskResizable];
	}
}

static int defaultOnClosing(uiWindow *w, void *data)
{
	return 0;
}

static void defaultOnPositionContentSizeChanged(uiWindow *w, void *data)
{
	// do nothing
}

static void defaultOnFocusChanged(uiWindow *w, void *data)
{
	// do nothing
}

uiWindow *uiNewWindow(const char *title, int width, int height, int hasMenubar)
{
	uiWindow *w;

	uiprivFinalizeMenus();

	uiDarwinNewControl(uiWindow, w);

	w->window = [[uiprivNSWindow alloc] initWithWidth:(CGFloat)width
		height:(CGFloat)height
		uiWindow:w];
	uiWindowSetTitle(w, title);
	uiWindowSetResizeable(w, 1);

	uiWindowOnClosing(w, defaultOnClosing, NULL);
	uiWindowOnFocusChanged(w, defaultOnFocusChanged, NULL);
	uiWindowOnContentSizeChanged(w, defaultOnPositionContentSizeChanged, NULL);
	uiWindowOnPositionChanged(w, defaultOnPositionContentSizeChanged, NULL);
	[w->window center];

	return w;
}

// utility function for menus
uiWindow *uiprivWindowFromNSWindow(NSWindow *w)
{
	if (w == nil)
		return NULL;
	// Apparently we might get called with a "fake" window prior to us creating
	// any window - at least this is what the previous comments here suggested.
	if (![w isKindOfClass:[uiprivNSWindow class]])
		return NULL;

	return [(uiprivNSWindow *)w window];
}

uiDropStatus uiWindowSetDropHandler(uiWindow *w, unsigned int formats,
	const uiDropHandler *handler, void *data)
{
	uiDropStatus status = uiprivDropValidate(formats, handler, data);
	if (w == NULL || status != uiDropStatusOK)
		return uiDropStatusInvalidArgument;
	if (uiprivControlDestroyPending(uiControl(w)))
		return uiDropStatusUnavailable;
	if (w->drop == NULL) {
		if (handler == NULL)
			return uiDropStatusOK;
		w->drop = uiprivDarwinDropNew(uiControl(w), w->window);
	}
	return uiprivDropSetHandler(w->drop, formats, handler, data);
}
