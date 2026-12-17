// 6 april 2015
#import "uipriv_darwin.h"
#import "attrstr.h"
#include <pthread.h>

static BOOL canQuit = NO;
static NSAutoreleasePool *globalPool;
static uiprivApplicationClass *app;
static uiprivAppDelegate *delegate;
static NSMutableSet *timers;

struct queued {
	void (*f)(void *);
	void *data;
	void (*release)(void *);
	struct queued *next;
	// Points to the link that currently holds this node, or NULL after removal.
	struct queued **prevNext;
};

static pthread_mutex_t queuedMutex = PTHREAD_MUTEX_INITIALIZER;
static struct queued *queuedCallbacks;
static BOOL acceptQueuedCallbacks;

static void cancelQueuedCallbacks(void)
{
	struct queued *q;

	pthread_mutex_lock(&queuedMutex);
	acceptQueuedCallbacks = NO;
	while ((q = queuedCallbacks) != NULL) {
		queuedCallbacks = q->next;
		if (queuedCallbacks != NULL)
			queuedCallbacks->prevNext = &queuedCallbacks;
		// GCD owns the queued node until delivery, even after uiUninit().
		q->prevNext = NULL;
		pthread_mutex_unlock(&queuedMutex);
		if (q->release != NULL)
			q->release(q->data);
		pthread_mutex_lock(&queuedMutex);
	}
	pthread_mutex_unlock(&queuedMutex);
}

static BOOL (^isRunning)(void);
static BOOL stepsIsRunning;

@implementation uiprivApplicationClass

- (void)sendEvent:(NSEvent *)e
{
	if (uiprivSendAreaEvents(e) != 0)
		return;
	if (uiprivSendKeyboardEditEvents(self, e))
		return;
	[super sendEvent:e];
}

// NSColorPanel always sends changeColor: to the first responder regardless of whether there's a target set on it
// we can override it here (see colorbutton.m)
// thanks to mikeash in irc.freenode.net/#macdev for informing me this is how the first responder chain is initiated
// it turns out NSFontManager also sends changeFont: through this; let's inhibit that here too (see fontbutton.m)
- (BOOL)sendAction:(SEL)sel to:(id)to from:(id)from
{
	if (uiprivColorButtonInhibitSendAction(sel, from, to))
		return NO;
	if (uiprivFontButtonInhibitSendAction(sel, from, to))
		return NO;
	return [super sendAction:sel to:to from:from];
}

// likewise, NSFontManager also sends NSFontPanelValidation messages to the first responder, however it does NOT use sendAction:from:to:!
// instead, it uses this one (thanks swillits in irc.freenode.net/#macdev)
// we also need to override it (see fontbutton.m)
- (id)targetForAction:(SEL)sel to:(id)to from:(id)from
{
	id override;

	if (uiprivFontButtonOverrideTargetForAction(sel, from, to, &override))
		return override;
	return [super targetForAction:sel to:to from:from];
}

// hey look! we're overriding terminate:!
// we're going to make sure we can go back to main() whether Cocoa likes it or not!
// and just how are we going to do that, hm?
// (note: this is called after applicationShouldTerminate:)
- (void)terminate:(id)sender
{
	// yes that's right folks: DO ABSOLUTELY NOTHING.
	// the magic is [NSApp run] will just... stop.

	// well let's not do nothing; let's actually quit our graceful way
	NSEvent *e;

	if (!canQuit)
		uiprivImplBug("call to [NSApp terminate:] when not ready to terminate; definitely contact andlabs");

	[uiprivNSApp() stop:uiprivNSApp()];
	// stop: won't register until another event has passed; let's synthesize one
	e = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
		location:NSZeroPoint
		modifierFlags:0
		timestamp:[[NSProcessInfo processInfo] systemUptime]
		windowNumber:0
		context:[NSGraphicsContext currentContext]
		subtype:0
		data1:0
		data2:0];
	[uiprivNSApp() postEvent:e atStart:NO];		// let pending events take priority (this is what PostQuitMessage() on Windows does so we have to do it here too for parity; thanks to mikeash in irc.freenode.net/#macdev for confirming that this parameter should indeed be NO)

	// and in case uiMainSteps() was called
	stepsIsRunning = NO;
}

@end

@implementation uiprivAppDelegate

- (void)dealloc
{
	// Apple docs: "Don't Use Accessor Methods in Initializer Methods and dealloc"
	[_menuManager release];
	[super dealloc];
}

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)app
{
	// for debugging
	NSLog(@"in applicationShouldTerminate:");
	if (uiprivShouldQuit()) {
		canQuit = YES;
		// this will call terminate:, which is the same as uiQuit()
		return NSTerminateNow;
	}
	return NSTerminateCancel;
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)app
{
	return NO;
}

@end

uiInitOptions uiprivOptions;

const char *uiInit(uiInitOptions *o)
{
	canQuit = NO;
	stepsIsRunning = NO;

	@autoreleasepool {
		uiprivOptions = *o;
		app = [[uiprivApplicationClass sharedApplication] retain];
		// don't check for a NO return; something (launch services?) causes running from application bundles to always return NO when asking to change activation policy, even if the change is to the same activation policy!
		// see https://github.com/andlabs/ui/issues/6
		[uiprivNSApp() setActivationPolicy:NSApplicationActivationPolicyRegular];
		delegate = [uiprivAppDelegate new];
		[uiprivNSApp() setDelegate:delegate];

		uiprivInitAlloc();
		timers = [NSMutableSet new];
		uiprivLoadUndocumented();

		// always do this so we always have an application menu
		uiprivAppDelegate().menuManager = [[uiprivMenuManager new] autorelease];
		[uiprivNSApp() setMainMenu:[uiprivAppDelegate().menuManager makeMenubar]];

		uiprivSetupFontPanel();

		uiprivInitUnderlineColors();
	}

	globalPool = [[NSAutoreleasePool alloc] init];
	pthread_mutex_lock(&queuedMutex);
	acceptQueuedCallbacks = YES;
	pthread_mutex_unlock(&queuedMutex);

	return NULL;
}

@interface uiprivTimerDelegate : NSObject {
	int (*f)(void *data);
	void *data;
	void (*releaseData)(void *);
}
- (id)initWithCallback:(int (*)(void *))callback data:(void *)callbackData releaseData:(void (*)(void *))release;
- (void)doTimer:(NSTimer *)timer;
- (void)releaseCallbackData;
@end

static void uiprivUninitTimers(void)
{
	NSArray *activeTimers;
	NSTimer *timer;

	if (timers == nil)
		return;
	activeTimers = [[timers allObjects] retain];
	[timers removeAllObjects];
	for (timer in activeTimers) {
		[[timer userInfo] releaseCallbackData];
		[timer invalidate];
	}
	[activeTimers release];
	[timers release];
	timers = nil;
}

void uiUninit(void)
{
	if (!globalPool)
		uiprivUserBug("You must call uiInit() first!");
	uiprivUninitShouldQuit();
	cancelQueuedCallbacks();
	uiprivControlDestroyUninit();
	uiprivUninitTimers();
	[globalPool release];
	globalPool = nil;

	@autoreleasepool {
		uiprivUninitUnderlineColors();
		uiprivAppDelegate().menuManager = nil;
		[uiprivNSApp() setDelegate:nil];
		[delegate release];
		delegate = nil;
		[app release];
		app = nil;
		uiprivUninitAlloc();
	}
}

void uiFreeInitError(const char *err)
{
}

void uiMain(void)
{
	isRunning = ^{
		return [uiprivNSApp() isRunning];
	};
	[uiprivNSApp() run];
	uiprivControlDestroyMainLoopExit();
}

void uiMainSteps(void)
{
	// SDL does this and it seems to be necessary for the menubar to work (see #182)
	[uiprivNSApp() finishLaunching];
	isRunning = ^{
		return stepsIsRunning;
	};
	stepsIsRunning = YES;
}

int uiMainStep(int wait)
{
	uiprivNextEventArgs nea;
	int running;

	nea.mask = NSEventMaskAny;

	// ProPuke did this in his original PR requesting this
	// I'm not sure if this will work, but I assume it will...
	nea.duration = [NSDate distantPast];
	if (wait)		// but this is normal so it will work
		nea.duration = [NSDate distantFuture];

	nea.mode = NSDefaultRunLoopMode;
	nea.dequeue = YES;

	running = uiprivMainStep(&nea, ^(NSEvent *e) {
		return NO;
	});
	if (!running)
		uiprivControlDestroyMainLoopExit();
	return running;
}

// see also:
// - http://www.cocoawithlove.com/2009/01/demystifying-nsapplication-by.html
// - https://github.com/gnustep/gui/blob/master/Source/NSApplication.m
int uiprivMainStep(uiprivNextEventArgs *nea, BOOL (^interceptEvent)(NSEvent *e))
{
	NSEvent *e;
	NSEventType type;

	@autoreleasepool {
		if (!isRunning())
			return 0;

		e = [uiprivNSApp() nextEventMatchingMask:nea->mask
			untilDate:nea->duration
			inMode:nea->mode
			dequeue:nea->dequeue];
		if (e == nil)
			return 1;

		type = [e type];
		if (!interceptEvent(e))
			[uiprivNSApp() sendEvent:e];
		[uiprivNSApp() updateWindows];

		// GNUstep does this
		// it also updates the Services menu but there doesn't seem to be a public API for that so
		if (type != NSEventTypePeriodic && type != NSEventTypeMouseMoved)
			[[uiprivNSApp() mainMenu] update];

		return 1;
	}
}

void uiQuit(void)
{
	canQuit = YES;
	[uiprivNSApp() terminate:uiprivNSApp()];
}

static void flushControlDestroys(void *data)
{
	uiprivControlDestroyFlush((uintptr_t) data);
}

void uiprivScheduleControlDestroyFlush(uintptr_t id)
{
	dispatch_async_f(dispatch_get_main_queue(), (void *) id, flushControlDestroys);
}

// thanks to mikeash in irc.freenode.net/#macdev for suggesting the use of Grand Central Dispatch for this
// LONGTERM will dispatch_get_main_queue() break after _CFRunLoopSetCurrent()?
static void doQueued(void *data)
{
	struct queued *q = data;

	pthread_mutex_lock(&queuedMutex);
	if (q->prevNext == NULL) {
		pthread_mutex_unlock(&queuedMutex);
		free(q);
		return;
	}
	*q->prevNext = q->next;
	if (q->next != NULL)
		q->next->prevNext = q->prevNext;
	q->prevNext = NULL;
	q->next = NULL;
	pthread_mutex_unlock(&queuedMutex);
	uiprivUserCallbackEnter(NULL);
	(*(q->f))(q->data);
	uiprivUserCallbackLeave();
	if (q->release != NULL)
		q->release(q->data);
	free(q);
}

void uiQueueMain(void (*f)(void *data), void *data)
{
	uiQueueMainWithRelease(f, data, NULL);
}

int uiQueueMainWithRelease(void (*f)(void *), void *data, void (*release)(void *))
{
	struct queued *q;

	if (f == NULL)
		return 0;
	// dispatch_get_main_queue() is a serial queue so it will not execute multiple uiQueueMain() functions concurrently
	// Use calloc()/free() because uiQueueMain() may be called off the main thread.
	q = calloc(1, sizeof (struct queued));
	if (q == NULL) {
		fprintf(stderr, "memory exhausted in uiQueueMain()\n");
		abort();
	}
	q->f = f;
	q->data = data;
	q->release = release;
	pthread_mutex_lock(&queuedMutex);
	if (!acceptQueuedCallbacks) {
		pthread_mutex_unlock(&queuedMutex);
		free(q);
		return 0;
	}
	q->next = queuedCallbacks;
	q->prevNext = &queuedCallbacks;
	if (q->next != NULL)
		q->next->prevNext = &q->next;
	queuedCallbacks = q;
	dispatch_async_f(dispatch_get_main_queue(), q, doQueued);
	pthread_mutex_unlock(&queuedMutex);
	return 1;
}

@implementation uiprivTimerDelegate

- (id)initWithCallback:(int (*)(void *))callback data:(void *)callbackData releaseData:(void (*)(void *))release
{
        self = [super init];
        if (self) {
                self->f = callback;
                self->data = callbackData;
                self->releaseData = release;
        }
        return self;
}

- (void)releaseCallbackData
{
	if (releaseData != NULL)
		releaseData(data);
}

- (void)doTimer:(NSTimer *)timer
{
	int repeat;

	uiprivUserCallbackEnter(NULL);
	repeat = (*(self->f))(self->data);
	uiprivUserCallbackLeave();
	if (!repeat) {
		[timers removeObject:timer];
		[self releaseCallbackData];
		[timer invalidate];
	}
}

@end

void uiTimer(int milliseconds, int (*f)(void *data), void *data)
{
        if (milliseconds <= 0)
                uiprivUserBug("uiTimer() milliseconds must be > 0");
        if (f == NULL)
                uiprivUserBug("uiTimer() callback must not be NULL");
        if (timers == nil)
                uiprivUserBug("uiTimer() called before uiInit() or after uiUninit()");

        uiTimerWithRelease(milliseconds, f, data, NULL);
}

int uiTimerWithRelease(int milliseconds, int (*f)(void *), void *data, void (*release)(void *))
{
        uiprivTimerDelegate *delegate;
        NSTimer *timer;

        if (milliseconds <= 0 || f == NULL || timers == nil)
                return 0;
        delegate = [[uiprivTimerDelegate alloc] initWithCallback:f data:data releaseData:release];
        if (delegate == nil)
                return 0;
        timer = [NSTimer scheduledTimerWithTimeInterval:(milliseconds / 1000.0)
                target:delegate
                selector:@selector(doTimer:)
                userInfo:delegate
                repeats:YES];
        if (timer != nil)
                [timers addObject:timer];
        [delegate release];
        return timer != nil;
}
