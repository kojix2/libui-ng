// 15 august 2015
#import "uipriv_darwin.h"

@interface tabPage : NSObject {
	uiprivSingleChildConstraints constraints;
	int margined;
	NSView *view;		// the NSTabViewItem view itself
}
@property uiControl *c;
@property NSLayoutPriority oldHorzHuggingPri;
@property NSLayoutPriority oldVertHuggingPri;
- (id)initWithView:(NSView *)v;
- (NSView *)childView;
- (void)establishChildConstraints;
- (void)removeChildConstraints;
- (int)isMargined;
- (void)setMargined:(int)m;
@end

struct uiTab {
	uiDarwinControl c;
	NSTabView *tabview;
	NSMutableArray *pages;
	CGFloat pageHeightInset;
	NSLayoutConstraint *pageHeightConstraint;
	NSLayoutPriority horzHuggingPri;
	NSLayoutPriority vertHuggingPri;
	void (*onSelected)(uiTab *, void *);
	void *onSelectedData;
	int suppressOnSelected;
};

@implementation tabPage

- (id)initWithView:(NSView *)v
{
	self = [super init];
	if (self != nil)
		self->view = [v retain];
	return self;
}

- (void)dealloc
{
	[self removeChildConstraints];
	[self->view release];
	[super dealloc];
}

- (NSView *)childView
{
	return (NSView *) uiControlHandle(self.c);
}

- (void)establishChildConstraints
{
	[self removeChildConstraints];
	if (self.c == NULL || !uiControlVisible(self.c))
		return;
	uiprivSingleChildConstraintsEstablish(&(self->constraints),
		self->view, [self childView],
		uiDarwinControlHugsTrailingEdge(uiDarwinControl(self.c)),
		uiDarwinControlHugsBottom(uiDarwinControl(self.c)),
		self->margined,
		@"uiTab page");
}

- (void)removeChildConstraints
{
	uiprivSingleChildConstraintsRemove(&(self->constraints), self->view);
}

- (int)isMargined
{
	return self->margined;
}

- (void)setMargined:(int)m
{
	self->margined = m;
	[self establishChildConstraints];
}

@end

static void tabConstrainPageHeight(uiTab *t, NSView *page)
{
	if ([t->pageHeightConstraint secondItem] == page)
		return;
	if (t->pageHeightConstraint != nil) {
		[t->tabview removeConstraint:t->pageHeightConstraint];
		[t->pageHeightConstraint release];
		t->pageHeightConstraint = nil;
	}
	if (![page isDescendantOf:t->tabview])
		return;
	// AppKit can fit a short tab view by letting its page extend across
	// the tab bar. Reserve the chrome as well as the page's fitting height.
	t->pageHeightConstraint = [uiprivMkConstraint(t->tabview,
		NSLayoutAttributeHeight, NSLayoutRelationGreaterThanOrEqual,
		page, NSLayoutAttributeHeight, 1, t->pageHeightInset,
		@"uiTab page height including tab bar") retain];
	[t->pageHeightConstraint setPriority:NSLayoutPriorityDefaultHigh];
	[t->tabview addConstraint:t->pageHeightConstraint];
}

@interface uiprivTabDelegate: NSObject<NSTabViewDelegate> {
	uiTab *tab;
}
- (id)initWithTab:(uiTab *)t;
- (void)tabView:(NSTabView *)tabView didSelectTabViewItem:(NSTabViewItem *)tabViewItem;
@end

@implementation uiprivTabDelegate

- (id)initWithTab:(uiTab *)t
{
	self = [super init];
	if (self)
		self->tab = t;
	return self;

}

- (void)tabView:(NSTabView *)tabView didSelectTabViewItem:(NSTabViewItem *)tabViewItem
{
	uiTab *t = self->tab;
	tabConstrainPageHeight(t, [tabViewItem view]);
	uiprivJiggleViewLayout(tabView);
	if (!t->suppressOnSelected) {
		if (!uiprivUserCallbackEnter(uiControl(t)))
			return;
		(*(t->onSelected))(t, t->onSelectedData);
		uiprivUserCallbackLeave();
	}
}

@end

static void defaultOnSelected(uiTab *t, void*data)
{
	// do nothing
}

static void uiTabDestroy(uiControl *c)
{
	uiTab *t = uiTab(c);
	tabPage *page;
	uiprivTabDelegate *delegate;

	delegate = [t->tabview delegate];
	[t->tabview setDelegate:nil];
	[delegate release];
	tabConstrainPageHeight(t, nil);
	// first remove all tab pages so we can destroy all the children
	while ([t->tabview numberOfTabViewItems] != 0)
		[t->tabview removeTabViewItem:[t->tabview tabViewItemAtIndex:0]];
	// then destroy all the children
	for (page in t->pages) {
		[page removeChildConstraints];
		uiControlSetParent(page.c, NULL);
		uiDarwinControlSetSuperview(uiDarwinControl(page.c), nil);
		uiControlDestroy(page.c);
	}
	// and finally destroy ourselves
	[t->pages release];
	[t->tabview release];
	uiFreeControl(uiControl(t));
}

uiDarwinControlDefaultHandle(uiTab, tabview)
uiDarwinControlDefaultParent(uiTab, tabview)
uiDarwinControlDefaultSetParent(uiTab, tabview)
uiDarwinControlDefaultToplevel(uiTab, tabview)
uiDarwinControlDefaultVisible(uiTab, tabview)
uiDarwinControlDefaultShow(uiTab, tabview)
uiDarwinControlDefaultHide(uiTab, tabview)
uiDarwinControlDefaultEnabled(uiTab, tabview)
uiDarwinControlDefaultEnable(uiTab, tabview)
uiDarwinControlDefaultDisable(uiTab, tabview)

static void uiTabSyncEnableState(uiDarwinControl *c, int enabled)
{
	uiTab *t = uiTab(c);
	tabPage *page;

	if (uiDarwinShouldStopSyncEnableState(uiDarwinControl(t), enabled))
		return;
	for (page in t->pages)
		uiDarwinControlSyncEnableState(uiDarwinControl(page.c), enabled);
}

uiDarwinControlDefaultSetSuperview(uiTab, tabview)

static void tabRelayout(uiTab *t)
{
	tabPage *page;

	for (page in t->pages)
		[page establishChildConstraints];
	tabConstrainPageHeight(t, [[t->tabview selectedTabViewItem] view]);
	// and this gets rid of some weird issues with regards to box alignment
	uiprivJiggleViewLayout(t->tabview);
}

BOOL uiTabHugsTrailingEdge(uiDarwinControl *c)
{
	uiTab *t = uiTab(c);

	return t->horzHuggingPri < NSLayoutPriorityWindowSizeStayPut;
}

BOOL uiTabHugsBottom(uiDarwinControl *c)
{
	uiTab *t = uiTab(c);

	return t->vertHuggingPri < NSLayoutPriorityWindowSizeStayPut;
}

static void uiTabChildEdgeHuggingChanged(uiDarwinControl *c)
{
	uiTab *t = uiTab(c);

	tabRelayout(t);
}

static NSLayoutPriority uiTabHuggingPriority(uiDarwinControl *c, NSLayoutConstraintOrientation orientation)
{
	uiTab *t = uiTab(c);

	if (orientation == NSLayoutConstraintOrientationHorizontal)
		return t->horzHuggingPri;
	return t->vertHuggingPri;
}

static void uiTabSetHuggingPriority(uiDarwinControl *c, NSLayoutPriority priority, NSLayoutConstraintOrientation orientation)
{
	uiTab *t = uiTab(c);

	if (orientation == NSLayoutConstraintOrientationHorizontal)
		t->horzHuggingPri = priority;
	else
		t->vertHuggingPri = priority;
	uiDarwinNotifyEdgeHuggingChanged(uiDarwinControl(t));
}

static void uiTabChildVisibilityChanged(uiDarwinControl *c)
{
	uiTab *t = uiTab(c);

	tabRelayout(t);
}

void uiTabAppend(uiTab *t, const char *name, uiControl *child)
{
	uiTabInsertAt(t, name, [t->pages count], child);
}

void uiTabInsertAt(uiTab *t, const char *name, int n, uiControl *child)
{
	tabPage *page;
	NSView *view;
	NSTabViewItem *i;
	NSObject *pageID;

	uiControlSetParent(child, uiControl(t));

	view = [[[NSView alloc] initWithFrame:NSZeroRect] autorelease];
	// note: if we turn off the autoresizing mask, nothing shows up
	uiDarwinControlSetSuperview(uiDarwinControl(child), view);
	uiDarwinControlSyncEnableState(uiDarwinControl(child), uiControlEnabledToUser(uiControl(t)));

	// the documentation says these can be nil but the headers say these must not be; let's be safe and make them non-nil anyway
	pageID = [NSObject new];
	page = [[[tabPage alloc] initWithView:view] autorelease];
	page.c = child;

	// don't hug, just in case we're a stretchy tab
	page.oldHorzHuggingPri = uiDarwinControlHuggingPriority(uiDarwinControl(page.c), NSLayoutConstraintOrientationHorizontal);
	page.oldVertHuggingPri = uiDarwinControlHuggingPriority(uiDarwinControl(page.c), NSLayoutConstraintOrientationVertical);
	uiDarwinControlSetHuggingPriority(uiDarwinControl(page.c), NSLayoutPriorityDefaultLow, NSLayoutConstraintOrientationHorizontal);
	uiDarwinControlSetHuggingPriority(uiDarwinControl(page.c), NSLayoutPriorityDefaultLow, NSLayoutConstraintOrientationVertical);

	[t->pages insertObject:page atIndex:n];

	i = [[[NSTabViewItem alloc] initWithIdentifier:pageID] autorelease];
	[pageID release];
	[i setLabel:uiprivToNSString(name)];
	[i setView:view];
	[t->tabview insertTabViewItem:i atIndex:n];

	tabRelayout(t);
}

void uiTabDelete(uiTab *t, int n)
{
	tabPage *page;
	uiControl *child;
	NSTabViewItem *i;

	page = (tabPage *) [t->pages objectAtIndex:n];

	uiDarwinControlSetHuggingPriority(uiDarwinControl(page.c), page.oldHorzHuggingPri, NSLayoutConstraintOrientationHorizontal);
	uiDarwinControlSetHuggingPriority(uiDarwinControl(page.c), page.oldVertHuggingPri, NSLayoutConstraintOrientationVertical);

	child = page.c;
	[page removeChildConstraints];
	[t->pages removeObjectAtIndex:n];

	uiControlSetParent(child, NULL);
	uiDarwinControlSetSuperview(uiDarwinControl(child), nil);

	i = [t->tabview tabViewItemAtIndex:n];
	if (i == [t->tabview selectedTabViewItem])
		tabConstrainPageHeight(t, nil);
	[t->tabview removeTabViewItem:i];

	tabRelayout(t);
}

uiControl *uiTabChildAt(uiTab *t, int index)
{
	if (uiprivControlDestroyPending(uiControl(t)) || index < 0 || index >= uiTabNumPages(t))
		return NULL;
	return ((tabPage *) [t->pages objectAtIndex:index]).c;
}

int uiTabNumPages(uiTab *t)
{
	return [t->pages count];
}

int uiTabMargined(uiTab *t, int n)
{
	tabPage *page;

	page = (tabPage *) [t->pages objectAtIndex:n];
	return [page isMargined];
}

void uiTabSetMargined(uiTab *t, int n, int margined)
{
	tabPage *page;

	page = (tabPage *) [t->pages objectAtIndex:n];
	[page setMargined:margined];
}


int uiTabSelected(uiTab *t)
{
	NSTabViewItem *selectedTabViewItem = [t->tabview selectedTabViewItem];
	return [t->tabview indexOfTabViewItem:selectedTabViewItem];
}

void uiTabSetSelected(uiTab *t, int index)
{
	if (index < 0 || index >= uiTabNumPages(t))
		return;
	if (index == uiTabSelected(t))
		return;
	t->suppressOnSelected++;
	[t->tabview selectTabViewItemAtIndex:index];
	t->suppressOnSelected--;
}

void uiTabOnSelected(uiTab *t, void (*f)(uiTab *, void *), void *data)
{
	t->onSelected = f;
	t->onSelectedData = data;
}

uiTab *uiNewTab(void)
{
	uiTab *t;
	uiprivTabDelegate *delegate;

	uiDarwinNewControl(uiTab, t);

	// Use a roomy frame to measure the native tab bar and borders before
	// the tab is attached. contentRect can have a negative height at zero.
	t->tabview = [[NSTabView alloc] initWithFrame:NSMakeRect(0, 0, 200, 200)];
	t->pageHeightInset = NSHeight([t->tabview bounds]) -
		NSHeight([t->tabview contentRect]);
	delegate = [[uiprivTabDelegate alloc] initWithTab:t];
	[t->tabview setDelegate:delegate];

	t->pages = [NSMutableArray new];

	// default to low hugging to not hug edges
	t->horzHuggingPri = NSLayoutPriorityDefaultLow;
	t->vertHuggingPri = NSLayoutPriorityDefaultLow;

	uiTabOnSelected(t, defaultOnSelected, NULL);
	return t;
}
