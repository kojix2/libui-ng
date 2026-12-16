// 8 december 2015
#include <float.h>
#import "uipriv_darwin.h"

// NSTextView has no intrinsic content size by default, which wreaks havoc on a pure-Auto Layout system
// we'll have to take over to get it to work
// see also http://stackoverflow.com/questions/24210153/nstextview-not-properly-resizing-with-auto-layout and http://stackoverflow.com/questions/11237622/using-autolayout-with-expanding-nstextviews
@interface intrinsicSizeTextView : NSTextView {
	uiMultilineEntry *libui_e;
}
- (id)initWithFrame:(NSRect)r e:(uiMultilineEntry *)e;
@end

struct uiMultilineEntry {
	uiDarwinControl c;
	NSScrollView *sv;
	intrinsicSizeTextView *tv;
	double fontSize;
	double defaultFontSize;
	void (*onChanged)(uiMultilineEntry *, void *);
	void *onChangedData;
	BOOL changing;
	BOOL readonly;
};

@implementation intrinsicSizeTextView

- (id)initWithFrame:(NSRect)r e:(uiMultilineEntry *)e
{
	self = [super initWithFrame:r];
	if (self)
		self->libui_e = e;
	return self;
}

- (NSSize)intrinsicContentSize
{
	NSTextContainer *textContainer;
	NSLayoutManager *layoutManager;
	NSRect rect;

	textContainer = [self textContainer];
	layoutManager = [self layoutManager];
	[layoutManager ensureLayoutForTextContainer:textContainer];
	rect = [layoutManager usedRectForTextContainer:textContainer];
	return rect.size;
}

- (void)didChangeText
{
	[super didChangeText];
	[self invalidateIntrinsicContentSize];
	if (!self->libui_e->changing) {
		if (!uiprivUserCallbackEnter(uiControl(self->libui_e)))
			return;
		(*(self->libui_e->onChanged))(self->libui_e, self->libui_e->onChangedData);
		uiprivUserCallbackLeave();
	}
}

@end

uiDarwinControlDefaultHandle(uiMultilineEntry, sv)
uiDarwinControlDefaultParent(uiMultilineEntry, sv)
uiDarwinControlDefaultSetParent(uiMultilineEntry, sv)
uiDarwinControlDefaultToplevel(uiMultilineEntry, sv)
uiDarwinControlDefaultVisible(uiMultilineEntry, sv)
uiDarwinControlDefaultShow(uiMultilineEntry, sv)
uiDarwinControlDefaultHide(uiMultilineEntry, sv)
uiDarwinControlDefaultEnabled(uiMultilineEntry, sv)
uiDarwinControlDefaultEnable(uiMultilineEntry, sv)
uiDarwinControlDefaultDisable(uiMultilineEntry, sv)

static void uiMultilineEntrySyncEnableState(uiDarwinControl *c, int enabled)
{
	uiMultilineEntry *e = uiMultilineEntry(c);

	if (uiDarwinShouldStopSyncEnableState(c, enabled))
		return;
	[e->tv setEditable:(enabled && !e->readonly)];
	[e->tv setSelectable:enabled];
}

uiDarwinControlDefaultSetSuperview(uiMultilineEntry, sv)
uiDarwinControlDefaultHugsTrailingEdge(uiMultilineEntry, sv)
uiDarwinControlDefaultHugsBottom(uiMultilineEntry, sv)
uiDarwinControlDefaultChildEdgeHuggingChanged(uiMultilineEntry, sv)
uiDarwinControlDefaultHuggingPriority(uiMultilineEntry, sv)
uiDarwinControlDefaultSetHuggingPriority(uiMultilineEntry, sv)
uiDarwinControlDefaultChildVisibilityChanged(uiMultilineEntry, sv)

static void uiMultilineEntryDestroy(uiControl *c)
{
	uiMultilineEntry *e = uiMultilineEntry(c);

	[e->tv release];
	[e->sv release];
	uiFreeControl(uiControl(e));
}

static void defaultOnChanged(uiMultilineEntry *e, void *data)
{
	// do nothing
}

char *uiMultilineEntryText(uiMultilineEntry *e)
{
	return uiDarwinNSStringToText([e->tv string]);
}

static void multilineEntryReplaceText(uiMultilineEntry *e, NSRange range, NSString *text)
{
	e->changing = YES;
	@try {
		// Programmatic changes must work even when the view is read only.
		// shouldChangeTextInRange: rejects changes when editable is NO.
		[[e->tv textStorage] replaceCharactersInRange:range
			withString:text];
		[e->tv didChangeText];
	}
	@finally {
		e->changing = NO;
	}
}

void uiMultilineEntrySetText(uiMultilineEntry *e, const char *text)
{
	multilineEntryReplaceText(e, NSMakeRange(0, [[e->tv string] length]),
		uiprivToNSString(text));
}

void uiMultilineEntryAppend(uiMultilineEntry *e, const char *text)
{
	multilineEntryReplaceText(e, NSMakeRange([[e->tv string] length], 0),
		uiprivToNSString(text));
}

void uiMultilineEntryOnChanged(uiMultilineEntry *e, void (*f)(uiMultilineEntry *e, void *data), void *data)
{
	e->onChanged = f;
	e->onChangedData = data;
}

static void setMultilineEntryFontSize(uiMultilineEntry *e, double size)
{
	NSFont *font;
	NSMutableDictionary *typingAttributes;

	font = [e->tv font];
	if (font == nil)
		font = [NSFont systemFontOfSize:
			[NSFont systemFontSizeForControlSize:NSControlSizeRegular]];
	font = [[NSFontManager sharedFontManager] convertFont:font toSize:(CGFloat) size];
	[e->tv setFont:font];

	typingAttributes = [[e->tv typingAttributes] mutableCopy];
	if (typingAttributes == nil)
		typingAttributes = [[NSMutableDictionary alloc] init];
	[typingAttributes setObject:font forKey:NSFontAttributeName];
	[e->tv setTypingAttributes:typingAttributes];
	[typingAttributes release];

	[e->tv invalidateIntrinsicContentSize];
	e->fontSize = size;
}

double uiMultilineEntryFontSize(uiMultilineEntry *e)
{
	return e->fontSize;
}

void uiMultilineEntrySetFontSize(uiMultilineEntry *e, double size)
{
	if (!(size > 0) || size > DBL_MAX) {
		uiprivUserBug(
			"uiMultilineEntrySetFontSize() size must be finite and positive.");
		return;
	}

	setMultilineEntryFontSize(e, size);
}

void uiMultilineEntryResetFontSize(uiMultilineEntry *e)
{
	setMultilineEntryFontSize(e, e->defaultFontSize);
}

int uiMultilineEntryReadOnly(uiMultilineEntry *e)
{
	return e->readonly;
}

void uiMultilineEntrySetReadOnly(uiMultilineEntry *e, int readonly)
{
	e->readonly = readonly != 0;
	[e->tv setEditable:(uiControlEnabledToUser(uiControl(e)) && !e->readonly)];
}

static uiMultilineEntry *finishMultilineEntry(BOOL hscroll)
{
	uiMultilineEntry *e;
	NSFont *font;
	uiprivScrollViewCreateParams p;

	uiDarwinNewControl(uiMultilineEntry, e);

	e->tv = [[intrinsicSizeTextView alloc] initWithFrame:NSZeroRect e:e];
	e->readonly = NO;
if (@available(macOS 10.14, *)) {
	[e->tv setUsesAdaptiveColorMappingForDarkAppearance:YES];
}

	// verified against Interface Builder for a sufficiently customized text view

	// NSText properties:
	// this is what Interface Builder sets the background color to
	[e->tv setBackgroundColor:[NSColor colorWithCalibratedWhite:1.0 alpha:1.0]];
	[e->tv setDrawsBackground:YES];
	[e->tv setEditable:YES];
	[e->tv setSelectable:YES];
	[e->tv setFieldEditor:NO];
	[e->tv setRichText:NO];
	[e->tv setImportsGraphics:NO];
	[e->tv setUsesFontPanel:NO];
	[e->tv setRulerVisible:NO];
	// we'll handle font last
	// while setAlignment: has been around since 10.0, the named constant "NSTextAlignmentNatural" seems to have only been introduced in 10.11
#define ourNSTextAlignmentNatural 4
	[e->tv setAlignment:ourNSTextAlignmentNatural];
	// textColor is set to nil, just keep the dfault
	[e->tv setBaseWritingDirection:NSWritingDirectionNatural];
	[e->tv setHorizontallyResizable:NO];
	[e->tv setVerticallyResizable:YES];

	// NSTextView properties:
	[e->tv setAllowsDocumentBackgroundColorChange:NO];
	[e->tv setAllowsUndo:YES];
	// default paragraph style is nil; keep default
	[e->tv setAllowsImageEditing:NO];
	[e->tv setAutomaticQuoteSubstitutionEnabled:NO];
	[e->tv setAutomaticLinkDetectionEnabled:NO];
	[e->tv setDisplaysLinkToolTips:YES];
	[e->tv setUsesRuler:NO];
	[e->tv setUsesInspectorBar:NO];
	[e->tv setSelectionGranularity:NSSelectByCharacter];
	// there is a dedicated named insertion point color but oh well
	[e->tv setInsertionPointColor:[NSColor controlTextColor]];
	// typing attributes is nil; keep default (we change it below for fonts though)
	[e->tv setSmartInsertDeleteEnabled:NO];
	[e->tv setContinuousSpellCheckingEnabled:NO];
	[e->tv setGrammarCheckingEnabled:NO];
	[e->tv setUsesFindPanel:YES];
	[e->tv setEnabledTextCheckingTypes:0];
	[e->tv setAutomaticDashSubstitutionEnabled:NO];
	[e->tv setAutomaticDataDetectionEnabled:NO];
	[e->tv setAutomaticSpellingCorrectionEnabled:NO];
	[e->tv setAutomaticTextReplacementEnabled:NO];
	[e->tv setUsesFindBar:NO];
	[e->tv setIncrementalSearchingEnabled:NO];

	// NSTextContainer properties:
	[[e->tv textContainer] setWidthTracksTextView:YES];
	[[e->tv textContainer] setHeightTracksTextView:NO];

	// NSLayoutManager properties:
	[[e->tv layoutManager] setAllowsNonContiguousLayout:YES];

	// now just to be safe; this will do some of the above but whatever
	uiprivDisableAutocorrect(e->tv);

	// see https://developer.apple.com/library/mac/documentation/Cocoa/Conceptual/TextUILayer/Tasks/TextInScrollView.html
	// notice we don't use the Auto Layout code; see scrollview.m for more details
	[e->tv setMaxSize:NSMakeSize(CGFLOAT_MAX, CGFLOAT_MAX)];
	[e->tv setVerticallyResizable:YES];
	[e->tv setHorizontallyResizable:hscroll];
	if (hscroll) {
		[e->tv setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
		[[e->tv textContainer] setWidthTracksTextView:NO];
	} else {
		[e->tv setAutoresizingMask:NSViewWidthSizable];
		[[e->tv textContainer] setWidthTracksTextView:YES];
	}
	[[e->tv textContainer] setContainerSize:NSMakeSize(CGFLOAT_MAX, CGFLOAT_MAX)];

	// NSTextView has no default font, so set the native regular control font explicitly.
	font = [NSFont systemFontOfSize:[NSFont systemFontSizeForControlSize:NSControlSizeRegular]];
	[e->tv setTypingAttributes:[NSDictionary
		dictionaryWithObject:font
		forKey:NSFontAttributeName]];
	// e->tv font from Interface Builder is nil, but setFont:nil throws an exception
	// let's just set it to the standard control font anyway, just to be safe
	[e->tv setFont:font];
	e->fontSize = (double) [font pointSize];
	e->defaultFontSize = e->fontSize;

	memset(&p, 0, sizeof (uiprivScrollViewCreateParams));
	p.DocumentView = e->tv;
	// Keep a small editing viewport even when the document is empty.
	p.PreferredViewportSize = NSMakeSize(96,
		ceil(2 * [[e->tv layoutManager] defaultLineHeightForFont:font] +
			2 * [e->tv textContainerInset].height));
	// this is what Interface Builder sets it to
	p.BackgroundColor = [NSColor colorWithCalibratedWhite:1.0 alpha:1.0];
	p.DrawsBackground = YES;
	p.Bordered = YES;
	p.HScroll = hscroll;
	p.VScroll = YES;
	e->sv = uiprivMkScrollView(&p);

	uiMultilineEntryOnChanged(e, defaultOnChanged, NULL);

	return e;
}

uiMultilineEntry *uiNewMultilineEntry(void)
{
	return finishMultilineEntry(NO);
}

uiMultilineEntry *uiNewNonWrappingMultilineEntry(void)
{
	return finishMultilineEntry(YES);
}
