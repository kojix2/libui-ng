#import "uipriv_darwin.h"
#include "../common/toolbar.h"

@interface uiprivToolbarDelegate : NSObject<NSToolbarDelegate> {
@public
	uiToolbar *toolbar;
	NSMutableArray *identifiers;
}
- (id)initWithToolbar:(uiToolbar *)t;
- (IBAction)itemClicked:(id)sender;
@end

static uiToolbarDisplayMode effectiveToolbarDisplayMode(uiToolbarDisplayMode mode)
{
	/* Horizontal labels are not a native macOS toolbar convention. */
	if (mode == uiToolbarDisplayModeIconAndTextHorizontal)
		return uiToolbarDisplayModeIconAndTextVertical;
	return mode;
}

static NSToolbarDisplayMode nativeToolbarDisplayMode(uiToolbarDisplayMode mode)
{
	switch (effectiveToolbarDisplayMode(mode)) {
	case uiToolbarDisplayModeIconOnly:
		return NSToolbarDisplayModeIconOnly;
	case uiToolbarDisplayModeIconAndTextHorizontal:
	case uiToolbarDisplayModeIconAndTextVertical:
		return NSToolbarDisplayModeIconAndLabel;
	case uiToolbarDisplayModeTextOnly:
		return NSToolbarDisplayModeLabelOnly;
	}
	return NSToolbarDisplayModeIconAndLabel;
}

static int customButtonShowsText(uiToolbarItem *item)
{
	return item->icon == NULL ||
		effectiveToolbarDisplayMode(item->toolbar->displayMode) ==
			uiToolbarDisplayModeTextOnly;
}

static void syncCustomButtonContent(uiToolbarItem *item, NSButton *button,
	NSString *text)
{
	if (customButtonShowsText(item)) {
		[button setTitle:text];
		[button setImage:nil];
		[button setImagePosition:NSNoImage];
		return;
	}
	[button setTitle:@""];
	[button setImage:uiprivImageNSImage(item->icon)];
	[button setImagePosition:NSImageOnly];
}

static NSString *itemIdentifier(uiToolbarItem *item, size_t index)
{
	return [NSString stringWithFormat:@"org.libui-ng.toolbar.%p.%lu",
		(void *) item->toolbar, (unsigned long) index];
}

static int itemNeedsCustomButton(uiToolbarItem *item)
{
	if (item->type == uiprivToolbarItemToggleButton)
		return 1;
	return item->type == uiprivToolbarItemButton &&
		effectiveToolbarDisplayMode(item->toolbar->displayMode) ==
			uiToolbarDisplayModeIconOnly;
}

static void syncCustomButtonView(uiToolbarItem *item, NSToolbarItem *native)
{
	if (!itemNeedsCustomButton(item)) {
		if (item->type == uiprivToolbarItemButton && [native view] != nil) {
			id target = [native target];
			SEL action = [native action];

			[native setView:nil];
			// Removing a custom view discards its target and action.
			[native setTarget:target];
			[native setAction:action];
			[native setMenuFormRepresentation:nil];
		}
		return;
	}
	if ([native view] != nil)
		return;
	NSButton *button = [[NSButton alloc] initWithFrame:NSZeroRect];
	NSMenuItem *menuItem = [[NSMenuItem alloc] initWithTitle:@""
		action:@selector(itemClicked:) keyEquivalent:@""];
	[button setButtonType:item->type == uiprivToolbarItemToggleButton ?
		NSPushOnPushOffButton : NSMomentaryPushInButton];
	[button setBezelStyle:NSTexturedRoundedBezelStyle];
	[button setTag:[native tag]];
	[button setTarget:[native target]];
	[button setAction:@selector(itemClicked:)];
	[native setView:button];
	[button release];
	[menuItem setTag:[native tag]];
	[menuItem setTarget:[native target]];
	[native setMenuFormRepresentation:menuItem];
	[menuItem release];
}

static void syncItem(uiToolbarItem *item)
{
	NSToolbarItem *native = (NSToolbarItem *) item->native;
	NSString *text;
	int customButton;

	if (native == nil)
		return;
	syncCustomButtonView(item, native);
	text = uiprivToNSString(item->text);
	customButton = itemNeedsCustomButton(item);
	[native setLabel:customButton && customButtonShowsText(item) ? @"" : text];
	[native setPaletteLabel:text];
	[native setToolTip:item->tooltip[0] == '\0' ? nil : uiprivToNSString(item->tooltip)];
	[native setImage:uiprivImageNSImage(item->icon)];
	[native setEnabled:item->enabled != 0];
	if (customButton) {
		NSButton *button = (NSButton *) [native view];
		NSMenuItem *menuItem = [native menuFormRepresentation];

		syncCustomButtonContent(item, button, text);
		[button setToolTip:item->tooltip[0] == '\0' ? nil : uiprivToNSString(item->tooltip)];
		[button setEnabled:item->enabled != 0];
		[button setState:item->checked ? NSControlStateValueOn : NSControlStateValueOff];
		[button sizeToFit];
		[native setMinSize:[button frame].size];
		[native setMaxSize:[button frame].size];
		[menuItem setTitle:text];
		[menuItem setToolTip:item->tooltip[0] == '\0' ? nil : uiprivToNSString(item->tooltip)];
		[menuItem setEnabled:item->enabled != 0];
		[menuItem setState:item->checked ? NSControlStateValueOn : NSControlStateValueOff];
	}
}

@implementation uiprivToolbarDelegate

- (id)initWithToolbar:(uiToolbar *)t
{
	self = [super init];
	if (self) {
		self->toolbar = t;
		self->identifiers = [[NSMutableArray alloc] init];
	}
	return self;
}

- (void)dealloc
{
	[self->identifiers release];
	[super dealloc];
}

- (NSArray *)toolbarAllowedItemIdentifiers:(NSToolbar *)native
{
	return self->identifiers;
}

- (NSArray *)toolbarDefaultItemIdentifiers:(NSToolbar *)native
{
	return self->identifiers;
}

- (NSArray *)toolbarSelectableItemIdentifiers:(NSToolbar *)native
{
	return [NSArray array];
}

- (NSToolbarItem *)toolbar:(NSToolbar *)native
	itemForItemIdentifier:(NSString *)identifier
	willBeInsertedIntoToolbar:(BOOL)flag
{
	size_t i;

	for (i = 0; i < self->toolbar->len; i++) {
		uiToolbarItem *item = self->toolbar->items[i];
		NSToolbarItem *nativeItem = (NSToolbarItem *) item->native;
		if (nativeItem != nil && [[nativeItem itemIdentifier] isEqualToString:identifier])
			return nativeItem;
	}
	return nil;
}

- (IBAction)itemClicked:(id)sender
{
	NSInteger tag = [sender tag];
	uiToolbarItem *item;
	int checked = 0;

	if (tag < 0 || (size_t) tag >= self->toolbar->len)
		return;
	item = self->toolbar->items[tag];
	if (item->type == uiprivToolbarItemToggleButton) {
		if ([sender isKindOfClass:[NSButton class]])
			checked = [sender state] == NSControlStateValueOn;
		else
			checked = !item->checked;
	}
	uiprivToolbarItemClicked(item, checked);
	// Menu-form items do not toggle themselves. Sync after dispatch so a
	// pending window can reject the click without changing the item state.
	if (item->type == uiprivToolbarItemToggleButton &&
		![sender isKindOfClass:[NSButton class]])
		syncItem(item);
}

@end

void uiprivToolbarPlatformNew(uiToolbar *t)
{
	/* Native objects are created on first attachment. */
}

void uiprivToolbarPlatformFree(uiToolbar *t)
{
	size_t i;

	if (t->native != NULL)
		[(NSToolbar *) t->native release];
	if (t->nativeAux != NULL)
		[(uiprivToolbarDelegate *) t->nativeAux release];
	for (i = 0; i < t->len; i++)
		if (t->items[i]->native != NULL)
			[(NSToolbarItem *) t->items[i]->native release];
}

void uiprivToolbarPlatformAttach(uiToolbar *t, uiWindow *w)
{
	NSToolbar *native;
	uiprivToolbarDelegate *delegate;
	size_t i;

	if (t->native == NULL) {
		delegate = [[uiprivToolbarDelegate alloc] initWithToolbar:t];
		native = [[NSToolbar alloc] initWithIdentifier:
			[NSString stringWithFormat:@"org.libui-ng.toolbar.%p", (void *) t]];
		[native setAllowsUserCustomization:NO];
		[native setAutosavesConfiguration:NO];
		[native setDisplayMode:nativeToolbarDisplayMode(t->displayMode)];
		for (i = 0; i < t->len; i++) {
			uiToolbarItem *item = t->items[i];
			NSString *identifier = itemIdentifier(item, i);
			[delegate->identifiers addObject:identifier];
			NSToolbarItem *nativeItem = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
			item->native = nativeItem;
			[nativeItem setTag:(NSInteger) i];
			[nativeItem setTarget:delegate];
			[nativeItem setAction:@selector(itemClicked:)];
			if (item->type == uiprivToolbarItemSeparator) {
				NSBox *separator = [[NSBox alloc] initWithFrame:NSMakeRect(0, 0, 1, 24)];
				[separator setBoxType:NSBoxSeparator];
				[nativeItem setView:separator];
				[nativeItem setMinSize:NSMakeSize(1, 24)];
				[nativeItem setMaxSize:NSMakeSize(1, 24)];
				[separator release];
			}
			syncItem(item);
		}
		[native setDelegate:delegate];
		t->native = native;
		t->nativeAux = delegate;
	}
	[(NSWindow *) uiControlHandle(uiControl(w)) setToolbar:(NSToolbar *) t->native];
}

void uiprivToolbarPlatformDetach(uiToolbar *t, uiWindow *w)
{
	NSWindow *window = (NSWindow *) uiControlHandle(uiControl(w));
	if ([window toolbar] == (NSToolbar *) t->native)
		[window setToolbar:nil];
}

void uiprivToolbarPlatformSyncItem(uiToolbarItem *item, uiprivToolbarItemProperty property)
{
	NSToolbarItem *native = (NSToolbarItem *) item->native;
	if (native == nil)
		return;
	NSButton *button = itemNeedsCustomButton(item) ? (NSButton *) [native view] : nil;
	NSMenuItem *menuItem = [native menuFormRepresentation];
	switch (property) {
	case uiprivToolbarItemText:
		syncItem(item);
		break;
	case uiprivToolbarItemTooltip: {
		NSString *tooltip = item->tooltip[0] == '\0' ? nil : uiprivToNSString(item->tooltip);
		[native setToolTip:tooltip];
		[button setToolTip:tooltip];
		[menuItem setToolTip:tooltip];
		break;
	}
	case uiprivToolbarItemEnabled:
		[native setEnabled:item->enabled != 0];
		[button setEnabled:item->enabled != 0];
		[menuItem setEnabled:item->enabled != 0];
		break;
	case uiprivToolbarItemChecked:
		[button setState:item->checked ? NSControlStateValueOn : NSControlStateValueOff];
		[menuItem setState:item->checked ? NSControlStateValueOn : NSControlStateValueOff];
		break;
	}
}

int uiprivToolbarPlatformSetDisplayMode(uiToolbar *t, uiToolbarDisplayMode previous)
{
	if (t->native != NULL) {
		[(NSToolbar *) t->native setDisplayMode:nativeToolbarDisplayMode(t->displayMode)];
		for (size_t i = 0; i < t->len; i++)
			syncItem(t->items[i]);
	}
	return 1;
}

void uiprivToolbarPlatformSyncItemIcon(uiToolbarItem *item)
{
	syncItem(item);
}

char *uiprivToolbarPlatformDupText(const char *text)
{
	return uiDarwinNSStringToText(uiprivToNSString(text));
}
