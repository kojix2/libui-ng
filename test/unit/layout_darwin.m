#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <cmocka.h>

#import <AppKit/AppKit.h>

#include "../../ui.h"

#define EPSILON 0.001

static NSView *controlView(uiControl *c)
{
	return (NSView *) uiControlHandle(c);
}

static NSLayoutConstraint *minimumConstraint(NSView *view,
	NSLayoutAttribute attribute)
{
	NSLayoutConstraint *constraint;

	for (constraint in [view constraints])
		if ([constraint firstItem] == view &&
			[constraint firstAttribute] == attribute &&
			[[constraint identifier]
				isEqualToString:@"uiControl minimum size override"])
			return constraint;
	return nil;
}

#define assertNear(actual, expected) \
	assert_float_equal((actual), (expected), EPSILON)

static void spinboxHasStableNaturalWidthAndHeight(void **state)
{
	uiSpinbox *spinbox;
	NSSize natural;
	NSSize changed;
	NSTextField *field;
	NSStepper *stepper;
	NSView *view;
	NSView *subview;
	NSRect fieldAlignmentRect;
	NSRect stepperAlignmentRect;
	CGFloat expectedBaseline;

	(void) state;
	spinbox = uiNewSpinbox(-1000, 1000);
	view = controlView(uiControl(spinbox));
	field = nil;
	stepper = nil;
	for (subview in [view subviews]) {
		if ([subview isKindOfClass:[NSStepper class]])
			stepper = (NSStepper *) subview;
		else if ([subview isKindOfClass:[NSTextField class]])
			field = (NSTextField *) subview;
	}
	assert_non_null(field);
	assert_non_null(stepper);

	natural = [view intrinsicContentSize];
	assertNear(natural.width,
		[field intrinsicContentSize].width +
		[stepper intrinsicContentSize].width);
	assertNear(natural.height, MAX([field intrinsicContentSize].height,
		[stepper intrinsicContentSize].height));

	uiSpinboxSetValue(spinbox, 1);
	changed = [view intrinsicContentSize];
	assertNear(changed.width, natural.width);
	assertNear(changed.height, natural.height);
	uiSpinboxSetValue(spinbox, 1000);
	changed = [view intrinsicContentSize];
	assertNear(changed.width, natural.width);
	assertNear(changed.height, natural.height);

	[view setFrameSize:NSMakeSize(natural.width, 80)];
	[view layoutSubtreeIfNeeded];
	// Auto Layout sizes and positions alignment rects. On some macOS versions,
	// NSStepper's frame includes vertical alignment insets (for example, a
	// 28-point frame around a 20-point intrinsic alignment rect).
	fieldAlignmentRect = [field alignmentRectForFrame:[field frame]];
	stepperAlignmentRect = [stepper alignmentRectForFrame:[stepper frame]];
	assertNear(NSHeight(fieldAlignmentRect), [field intrinsicContentSize].height);
	assertNear(NSHeight(stepperAlignmentRect), [stepper intrinsicContentSize].height);
	assertNear(NSMidY(fieldAlignmentRect), NSMidY(stepperAlignmentRect));
	assertNear(NSMidY(stepperAlignmentRect), NSMidY([view bounds]));
	expectedBaseline = (NSHeight([view bounds]) -
		[field intrinsicContentSize].height) / 2 +
		[field firstBaselineOffsetFromTop];
	assertNear([view firstBaselineOffsetFromTop], expectedBaseline);

	uiControlDestroy(uiControl(spinbox));
}

static void boxGivesSpareHeightToStretchyTab(void **state)
{
	uiBox *box;
	uiBox *page;
	uiEntry *entry;
	uiSpinbox *spinbox;
	uiTab *tab;
	NSView *boxView;
	NSView *spinboxView;
	NSView *tabView;
	CGFloat tabHeight;

	(void) state;
	box = uiNewVerticalBox();
	spinbox = uiNewSpinbox(0, 100);
	tab = uiNewTab();
	page = uiNewHorizontalBox();
	entry = uiNewEntry();
	uiBoxAppend(page, uiControl(entry), 1);
	uiTabAppend(tab, "Entry", uiControl(page));
	uiTabAppend(tab, "Empty", uiControl(uiNewHorizontalBox()));
	uiBoxAppend(box, uiControl(spinbox), 0);
	uiBoxAppend(box, uiControl(tab), 1);

	boxView = controlView(uiControl(box));
	spinboxView = controlView(uiControl(spinbox));
	tabView = controlView(uiControl(tab));
	[boxView setFrameSize:NSMakeSize(400, 200)];
	[boxView layoutSubtreeIfNeeded];
	assertNear(NSHeight([spinboxView frame]), [spinboxView intrinsicContentSize].height);
	assert_true(NSHeight([tabView frame]) > 100);
	tabHeight = NSHeight([tabView frame]);

	[boxView setFrameSize:NSMakeSize(400, 320)];
	[boxView layoutSubtreeIfNeeded];
	assertNear(NSHeight([spinboxView frame]), [spinboxView intrinsicContentSize].height);
	assertNear(NSHeight([tabView frame]), tabHeight + 120);
	uiControlDestroy(uiControl(box));
}

static void boxKeepsNestedBoxCompactWhileStretchyChildrenShareSpace(void **state)
{
	uiBox *box;
	uiBox *nested;
	uiRadioButtons *radio;
	uiEntry *first;
	uiEntry *second;
	NSView *boxView;
	NSView *nestedView;
	NSView *firstView;
	NSView *secondView;
	CGFloat naturalHeight;
	CGFloat share;

	(void) state;
	box = uiNewVerticalBox();
	nested = uiNewVerticalBox();
	radio = uiNewRadioButtons();
	uiRadioButtonsAppend(radio, "One");
	uiRadioButtonsAppend(radio, "Two");
	uiBoxAppend(nested, uiControl(radio), 1);
	nestedView = controlView(uiControl(nested));
	naturalHeight = [nestedView fittingSize].height;
	assert_true(naturalHeight > 0);

	first = uiNewEntry();
	second = uiNewEntry();
	uiBoxAppend(box, uiControl(nested), 0);
	uiBoxAppend(box, uiControl(first), 1);
	uiBoxAppend(box, uiControl(second), 1);

	boxView = controlView(uiControl(box));
	firstView = controlView(uiControl(first));
	secondView = controlView(uiControl(second));
	[boxView setFrameSize:NSMakeSize(400, 240)];
	[boxView layoutSubtreeIfNeeded];
	assertNear(NSHeight([nestedView frame]), naturalHeight);
	share = NSHeight([firstView frame]);
	assertNear(share, NSHeight([secondView frame]));
	assert_true(share > 70);

	uiControlHide(uiControl(first));
	[boxView layoutSubtreeIfNeeded];
	assertNear(NSHeight([nestedView frame]), naturalHeight);
	assertNear(NSHeight([secondView frame]), 2 * share);
	uiControlShow(uiControl(first));
	[boxView layoutSubtreeIfNeeded];
	assertNear(NSHeight([firstView frame]), share);
	assertNear(NSHeight([secondView frame]), share);
	uiControlDestroy(uiControl(box));
}

static void formGivesSpareHeightToStretchyRows(void **state)
{
	uiForm *form;
	uiBox *nested;
	uiMultilineEntry *entry;
	NSView *formView;
	NSView *nestedView;
	NSView *entryView;
	CGFloat compactHeight;
	CGFloat stretchyHeight;

	(void) state;
	form = uiNewForm();
	nested = uiNewVerticalBox();
	uiBoxAppend(nested, uiControl(uiNewEntry()), 0);
	entry = uiNewMultilineEntry();
	uiFormAppend(form, "Fixed", uiControl(nested), 0);
	uiFormAppend(form, "Stretchy", uiControl(entry), 1);

	formView = controlView(uiControl(form));
	nestedView = controlView(uiControl(nested));
	entryView = controlView(uiControl(entry));
	[formView setFrameSize:NSMakeSize(400, 240)];
	[formView layoutSubtreeIfNeeded];
	compactHeight = NSHeight([nestedView frame]);
	stretchyHeight = NSHeight([entryView frame]);
	assert_true(compactHeight < 60);
	assert_true(stretchyHeight > 120);

	[formView setFrameSize:NSMakeSize(400, 360)];
	[formView layoutSubtreeIfNeeded];
	assertNear(NSHeight([nestedView frame]), compactHeight);
	assertNear(NSHeight([entryView frame]), stretchyHeight + 120);
	uiControlDestroy(uiControl(form));
}

static void gridReservesSpareSpaceForExpandableTracks(void **state)
{
	uiGrid *grid;
	uiSpinbox *spinbox;
	uiEntry *wide;
	uiEntry *tall;
	NSView *gridView;
	NSView *spinboxView;
	NSView *wideView;
	NSView *tallView;
	NSSize compactSize;
	CGFloat width;
	CGFloat height;

	(void) state;
	grid = uiNewGrid();
	spinbox = uiNewSpinbox(0, 100);
	wide = uiNewEntry();
	tall = uiNewEntry();
	uiGridAppend(grid, uiControl(spinbox), 0, 0, 1, 1, 0, uiAlignFill, 0, uiAlignFill);
	uiGridAppend(grid, uiControl(wide), 1, 0, 1, 1, 1, uiAlignFill, 0, uiAlignFill);
	uiGridAppend(grid, uiControl(tall), 0, 1, 1, 1, 0, uiAlignFill, 1, uiAlignFill);

	gridView = controlView(uiControl(grid));
	spinboxView = controlView(uiControl(spinbox));
	wideView = controlView(uiControl(wide));
	tallView = controlView(uiControl(tall));
	[gridView setFrameSize:NSMakeSize(400, 240)];
	[gridView layoutSubtreeIfNeeded];
	compactSize = [spinboxView frame].size;
	assertNear(compactSize.width, [spinboxView intrinsicContentSize].width);
	assertNear(compactSize.height, [spinboxView intrinsicContentSize].height);
	width = NSWidth([wideView frame]);
	height = NSHeight([tallView frame]);

	[gridView setFrameSize:NSMakeSize(480, 360)];
	[gridView layoutSubtreeIfNeeded];
	assertNear(NSWidth([spinboxView frame]), compactSize.width);
	assertNear(NSHeight([spinboxView frame]), compactSize.height);
	assertNear(NSWidth([wideView frame]), width + 80);
	assertNear(NSHeight([tallView frame]), height + 120);
	uiControlDestroy(uiControl(grid));
}

static void gridGivesSpareSpaceToMergedExpandableRows(void **state)
{
	uiGrid *grid;
	uiSpinbox *spinbox;
	uiTab *tab;
	uiTab *secondTab;
	NSView *gridView;
	NSView *spinboxView;
	NSView *tabView;
	NSView *secondView;
	CGFloat compactHeight;
	CGFloat tabHeight;
	CGFloat secondHeight;

	(void) state;
	grid = uiNewGrid();
	uiGridSetPadded(grid, 1);
	spinbox = uiNewSpinbox(0, 100);
	tab = uiNewTab();
	uiTabAppend(tab, "Entry", uiControl(uiNewEntry()));
	uiGridAppend(grid, uiControl(spinbox), 0, 0, 1, 1, 1, uiAlignFill, 0, uiAlignFill);
	uiGridAppend(grid, uiControl(tab), 0, 1, 1, 2, 1, uiAlignFill, 1, uiAlignFill);

	gridView = controlView(uiControl(grid));
	spinboxView = controlView(uiControl(spinbox));
	tabView = controlView(uiControl(tab));
	compactHeight = [spinboxView intrinsicContentSize].height;
	[gridView setFrameSize:NSMakeSize(420, 320)];
	[gridView layoutSubtreeIfNeeded];
	assertNear(NSHeight([spinboxView frame]), compactHeight);
	tabHeight = NSHeight([tabView frame]);

	[gridView setFrameSize:NSMakeSize(420, 440)];
	[gridView layoutSubtreeIfNeeded];
	assertNear(NSHeight([spinboxView frame]), compactHeight);
	assertNear(NSHeight([tabView frame]), tabHeight + 120);

	secondTab = uiNewTab();
	uiTabAppend(secondTab, "Second", uiControl(uiNewEntry()));
	uiGridAppend(grid, uiControl(secondTab), 0, 3, 1, 1, 1, uiAlignFill, 1, uiAlignFill);
	secondView = controlView(uiControl(secondTab));
	[gridView layoutSubtreeIfNeeded];
	tabHeight = NSHeight([tabView frame]);
	secondHeight = NSHeight([secondView frame]);

	[gridView setFrameSize:NSMakeSize(420, 560)];
	[gridView layoutSubtreeIfNeeded];
	assertNear(NSHeight([spinboxView frame]), compactHeight);
	assert_true(NSHeight([tabView frame]) > tabHeight);
	assert_true(NSHeight([secondView frame]) > secondHeight);

	// With the compact row hidden, the remaining rows still share the space.
	uiControlHide(uiControl(spinbox));
	[gridView layoutSubtreeIfNeeded];
	tabHeight = NSHeight([tabView frame]);
	secondHeight = NSHeight([secondView frame]);
	[gridView setFrameSize:NSMakeSize(420, 440)];
	[gridView layoutSubtreeIfNeeded];
	assert_true(NSHeight([tabView frame]) < tabHeight);
	assert_true(NSHeight([secondView frame]) < secondHeight);
	uiControlDestroy(uiControl(grid));
}

static void tabReservesRoomForItsSelectedPage(void **state)
{
	uiBox *box;
	uiBox *page;
	uiBox *empty;
	uiEntry *entry;
	uiTab *tab;
	NSTabView *tabView;
	NSView *boxView;
	NSView *entryView;
	NSRect entryInTab;
	CGFloat filledHeight;

	(void) state;
	box = uiNewVerticalBox();
	tab = uiNewTab();
	page = uiNewHorizontalBox();
	entry = uiNewEntry();
	uiBoxAppend(page, uiControl(entry), 1);
	uiTabAppend(tab, "Entry", uiControl(page));
	empty = uiNewHorizontalBox();
	uiTabAppend(tab, "Empty", uiControl(empty));

	uiBoxAppend(box, uiControl(tab), 0);
	uiBoxAppend(box, uiControl(uiNewEntry()), 1);

	boxView = controlView(uiControl(box));
	tabView = (NSTabView *) controlView(uiControl(tab));
	entryView = controlView(uiControl(entry));
	[boxView setFrameSize:NSMakeSize(400, 240)];
	[boxView layoutSubtreeIfNeeded];

	entryInTab = [entryView convertRect:[entryView bounds] toView:tabView];
	assert_true(NSContainsRect([tabView contentRect], entryInTab));
	filledHeight = NSHeight([tabView frame]);
	[boxView setFrameSize:NSMakeSize(400, 360)];
	[boxView layoutSubtreeIfNeeded];
	assertNear(NSHeight([tabView frame]), filledHeight);

	uiTabSetSelected(tab, 1);
	[boxView layoutSubtreeIfNeeded];
	assert_true(NSHeight([tabView frame]) < filledHeight);
	uiTabSetSelected(tab, 0);
	[boxView layoutSubtreeIfNeeded];
	assertNear(NSHeight([tabView frame]), filledHeight);
	uiTabDelete(tab, 0);
	uiControlDestroy(uiControl(page));
	[boxView layoutSubtreeIfNeeded];
	assert_true(NSHeight([tabView frame]) < filledHeight);
	uiControlDestroy(uiControl(box));
}

static void nonStretchyMultilineEntryKeepsAnEditingViewport(void **state)
{
	uiBox *box;
	uiMultilineEntry *entry;
	NSView *boxView;
	NSView *entryView;
	CGFloat height;

	(void) state;
	box = uiNewVerticalBox();
	entry = uiNewMultilineEntry();
	uiBoxAppend(box, uiControl(entry), 0);
	uiBoxAppend(box, uiControl(uiNewEntry()), 1);
	boxView = controlView(uiControl(box));
	entryView = controlView(uiControl(entry));
	[boxView setFrameSize:NSMakeSize(400, 160)];
	[boxView layoutSubtreeIfNeeded];
	height = NSHeight([entryView frame]);
	assert_true(height > 0);
	assertNear(height, [entryView intrinsicContentSize].height);

	uiMultilineEntrySetText(entry, "First row\nSecond row\nThird row\nFourth row");
	[boxView setFrameSize:NSMakeSize(400, 320)];
	[boxView layoutSubtreeIfNeeded];
	assertNear(NSHeight([entryView frame]), height);
	uiControlDestroy(uiControl(box));
}

static void formTracksCenteredSpinboxBaseline(void **state)
{
	uiForm *form;
	uiSpinbox *spinbox;
	NSGridView *grid;
	NSTextField *field;
	NSTextField *label;
	NSStepper *stepper;
	NSView *spinboxView;
	NSView *subview;
	NSRect fieldFrame;
	NSRect labelFrame;
	CGFloat fieldBaseline;
	CGFloat labelBaseline;

	(void) state;
	form = uiNewForm();
	spinbox = uiNewSpinbox(0, 1000);
	uiFormAppend(form, "Spinbox", uiControl(spinbox), 0);
	uiControlSetMinimumSize(uiControl(spinbox), -1, 80);
	grid = (NSGridView *) controlView(uiControl(form));
	spinboxView = controlView(uiControl(spinbox));
	label = (NSTextField *) [[grid cellAtColumnIndex:0 rowIndex:0] contentView];
	field = nil;
	stepper = nil;
	for (subview in [spinboxView subviews]) {
		if ([subview isKindOfClass:[NSStepper class]])
			stepper = (NSStepper *) subview;
		else if ([subview isKindOfClass:[NSTextField class]])
			field = (NSTextField *) subview;
	}
	assert_non_null(field);
	assert_non_null(stepper);
	[grid setFrameSize:NSMakeSize(320, [grid fittingSize].height)];
	[grid layoutSubtreeIfNeeded];
	assertNear(NSMidY([field frame]), NSMidY([spinboxView bounds]));
	assertNear(NSMidY([stepper frame]), NSMidY([spinboxView bounds]));
	fieldFrame = [field convertRect:[field bounds] toView:grid];
	labelFrame = [label convertRect:[label bounds] toView:grid];
	fieldBaseline = NSMaxY(fieldFrame) - [field firstBaselineOffsetFromTop];
	labelBaseline = NSMaxY(labelFrame) - [label firstBaselineOffsetFromTop];
	assertNear(fieldBaseline, labelBaseline);

	uiControlSetMinimumSize(uiControl(spinbox), -1, -1);
	[grid layoutSubtreeIfNeeded];
	fieldFrame = [field convertRect:[field bounds] toView:grid];
	labelFrame = [label convertRect:[label bounds] toView:grid];
	fieldBaseline = NSMaxY(fieldFrame) - [field firstBaselineOffsetFromTop];
	labelBaseline = NSMaxY(labelFrame) - [label firstBaselineOffsetFromTop];
	assertNear(fieldBaseline, labelBaseline);
	uiControlDestroy(uiControl(form));
}

static void minimumSizeBeforeAndAfterInsertionDoesNotConflict(void **state)
{
	uiBox *box;
	uiEntry *before;
	uiEntry *after;
	NSLayoutConstraint *constraint;
	NSLayoutPriority beforeHorizontalHugging;
	NSLayoutPriority beforeCompression;
	NSLayoutPriority afterHorizontalHugging;
	NSView *beforeView;
	NSView *afterView;

	(void) state;
	box = uiNewHorizontalBox();
	before = uiNewEntry();
	beforeView = controlView(uiControl(before));
	beforeHorizontalHugging = [beforeView
		contentHuggingPriorityForOrientation:
			NSLayoutConstraintOrientationHorizontal];
	beforeCompression = [beforeView
		contentCompressionResistancePriorityForOrientation:
			NSLayoutConstraintOrientationHorizontal];
	uiControlSetMinimumSize(uiControl(before), 160, -1);
	uiBoxAppend(box, uiControl(before), 0);
	assertNear([beforeView contentHuggingPriorityForOrientation:
		NSLayoutConstraintOrientationHorizontal],
		NSLayoutPriorityRequired - 1);
	constraint = minimumConstraint(beforeView, NSLayoutAttributeWidth);
	assert_non_null(constraint);
	assertNear([constraint constant], 160);
	assertNear([constraint priority], NSLayoutPriorityRequired);

	after = uiNewEntry();
	afterView = controlView(uiControl(after));
	afterHorizontalHugging = [afterView
		contentHuggingPriorityForOrientation:
			NSLayoutConstraintOrientationHorizontal];
	uiBoxAppend(box, uiControl(after), 0);
	uiControlSetMinimumSize(uiControl(after), 160, -1);
	assertNear([afterView contentHuggingPriorityForOrientation:
		NSLayoutConstraintOrientationHorizontal],
		NSLayoutPriorityRequired - 1);
	constraint = minimumConstraint(afterView, NSLayoutAttributeWidth);
	assert_non_null(constraint);
	assertNear([constraint constant], 160);
	assertNear([constraint priority], NSLayoutPriorityRequired);

	uiControlSetMinimumSize(uiControl(before), -1, -1);
	assert_null(minimumConstraint(beforeView, NSLayoutAttributeWidth));
	assertNear([beforeView contentCompressionResistancePriorityForOrientation:
		NSLayoutConstraintOrientationHorizontal], beforeCompression);
	uiControlSetMinimumSize(uiControl(after), 0, 48);
	assertNear([minimumConstraint(afterView, NSLayoutAttributeWidth) constant], 0);
	assertNear([minimumConstraint(afterView, NSLayoutAttributeHeight) constant], 48);
	uiControlSetMinimumSize(uiControl(after), -1, -1);
	assert_null(minimumConstraint(afterView, NSLayoutAttributeWidth));
	assert_null(minimumConstraint(afterView, NSLayoutAttributeHeight));

	uiBoxDelete(box, 1);
	assertNear([afterView contentHuggingPriorityForOrientation:
		NSLayoutConstraintOrientationHorizontal], afterHorizontalHugging);
	uiControlDestroy(uiControl(after));
	uiBoxDelete(box, 0);
	assertNear([beforeView contentHuggingPriorityForOrientation:
		NSLayoutConstraintOrientationHorizontal], beforeHorizontalHugging);
	uiControlDestroy(uiControl(before));
	uiControlDestroy(uiControl(box));
}

static void formUsesOptionalPreferredHeight(void **state)
{
	uiEntry *entry;
	uiForm *form;
	NSLayoutPriority original;
	NSView *view;

	(void) state;
	form = uiNewForm();
	entry = uiNewEntry();
	view = controlView(uiControl(entry));
	original = [view contentHuggingPriorityForOrientation:
		NSLayoutConstraintOrientationVertical];
	uiFormAppend(form, "Entry", uiControl(entry), 0);
	assertNear([view contentHuggingPriorityForOrientation:
		NSLayoutConstraintOrientationVertical],
		NSLayoutPriorityRequired - 1);
	uiControlSetMinimumSize(uiControl(entry), -1, 80);
	assertNear([minimumConstraint(view, NSLayoutAttributeHeight) priority],
		NSLayoutPriorityRequired);
	uiControlSetMinimumSize(uiControl(entry), -1, -1);
	uiFormDelete(form, 0);
	assertNear([view contentHuggingPriorityForOrientation:
		NSLayoutConstraintOrientationVertical], original);
	uiControlDestroy(uiControl(entry));
	uiControlDestroy(uiControl(form));
}

static void radioButtonsUseStackHuggingAndRestoreIt(void **state)
{
	uiBox *horizontalBox;
	uiBox *verticalBox;
	uiRadioButtons *radioButtons;
	NSLayoutPriority horizontal;
	NSLayoutPriority vertical;
	NSStackView *view;

	(void) state;
	radioButtons = uiNewRadioButtons();
	uiRadioButtonsAppend(radioButtons, "Short");
	uiRadioButtonsAppend(radioButtons, "A much longer option");
	view = (NSStackView *) controlView(uiControl(radioButtons));
	horizontal = [view huggingPriorityForOrientation:
		NSLayoutConstraintOrientationHorizontal];
	vertical = [view huggingPriorityForOrientation:
		NSLayoutConstraintOrientationVertical];

	horizontalBox = uiNewHorizontalBox();
	uiBoxAppend(horizontalBox, uiControl(radioButtons), 0);
	assertNear([view huggingPriorityForOrientation:
		NSLayoutConstraintOrientationHorizontal],
		NSLayoutPriorityRequired - 1);
	uiBoxDelete(horizontalBox, 0);
	assertNear([view huggingPriorityForOrientation:
		NSLayoutConstraintOrientationHorizontal], horizontal);
	uiControlDestroy(uiControl(horizontalBox));

	verticalBox = uiNewVerticalBox();
	uiBoxAppend(verticalBox, uiControl(radioButtons), 0);
	assertNear([view huggingPriorityForOrientation:
		NSLayoutConstraintOrientationVertical],
		NSLayoutPriorityRequired - 1);
	uiBoxDelete(verticalBox, 0);
	assertNear([view huggingPriorityForOrientation:
		NSLayoutConstraintOrientationVertical], vertical);
	uiControlDestroy(uiControl(verticalBox));
	uiControlDestroy(uiControl(radioButtons));
}

static void gridKeepsNonexpandingAxisAtFittingSize(void **state)
{
	uiBox *box;
	uiButton *spanning;
	uiGrid *grid;
	uiLabel *rowLabel;
	uiLabel *spacer;
	NSGridView *nativeGrid;
	NSSize before;
	NSSize hidden;
	NSSize restored;
	NSView *boxView;
	NSView *outer;
	NSView *subview;
	CGFloat originalFrameHeight;

	(void) state;
	grid = uiNewGrid();
	uiGridSetPadded(grid, 1);
	rowLabel = uiNewLabel("Expandable entry");
	uiGridAppend(grid, uiControl(rowLabel),
		0, 0, 1, 1, 0, uiAlignEnd, 0, uiAlignCenter);
	uiGridAppend(grid, uiControl(uiNewEntry()),
		1, 0, 1, 1, 1, uiAlignFill, 0, uiAlignCenter);
	spanning = uiNewButton("Two-column spanning control");
	uiGridAppend(grid, uiControl(spanning),
		0, 1, 2, 1, 1, uiAlignFill, 0, uiAlignCenter);
	outer = controlView(uiControl(grid));
	nativeGrid = nil;
	for (subview in [outer subviews])
		if ([subview isKindOfClass:[NSGridView class]])
			nativeGrid = (NSGridView *) subview;
	assert_non_null(nativeGrid);
	before = [outer intrinsicContentSize];
	assert_true(before.width == NSViewNoIntrinsicMetric);
	assertNear(before.height, [nativeGrid fittingSize].height);
	box = uiNewVerticalBox();
	uiBoxAppend(box, uiControl(grid), 0);
	spacer = uiNewLabel("");
	uiBoxAppend(box, uiControl(spacer), 1);
	boxView = controlView(uiControl(box));
	[boxView setFrameSize:NSMakeSize(500, 300)];
	[boxView layoutSubtreeIfNeeded];
	assertNear(NSHeight([outer frame]), before.height);
	assert_true(NSHeight([controlView(uiControl(spacer)) frame]) > 100);

	uiControlHide(uiControl(spanning));
	[boxView layoutSubtreeIfNeeded];
	hidden = [outer intrinsicContentSize];
	assert_true(hidden.width == NSViewNoIntrinsicMetric);
	assert_true(hidden.height < before.height);
	assertNear(NSHeight([outer frame]), hidden.height);
	uiControlShow(uiControl(spanning));
	[boxView layoutSubtreeIfNeeded];
	restored = [outer intrinsicContentSize];
	assertNear(restored.height, before.height);
	assertNear(NSHeight([outer frame]), before.height);
	originalFrameHeight = NSHeight([outer frame]);
	uiLabelSetText(rowLabel, "Expandable entry\nsecond line\nthird line");
	[boxView layoutSubtreeIfNeeded];
	assert_true(NSHeight([outer frame]) > originalFrameHeight);
	assertNear(NSHeight([outer frame]), [outer intrinsicContentSize].height);

	uiControlDestroy(uiControl(box));
}

static void gridRebuildsWithCompositeChildren(void **state)
{
	uiGrid *grid;
	uiGroup *group;
	uiTab *tab;
	NSView *outer;
	NSGridView *nativeGrid;
	NSView *subview;

	(void) state;
	grid = uiNewGrid();
	group = uiNewGroup("Files");
	uiGroupSetChild(group, uiControl(uiNewLabel("Input")));
	tab = uiNewTab();
	uiTabAppend(tab, "Preview", uiControl(uiNewLabel("Frame")));

	// Setting a Group or Tab's hugging priority notifies its parent Grid.
	// Appending and rebuilding them must not recursively rebuild the Grid.
	uiGridAppend(grid, uiControl(group),
		0, 0, 1, 1, 1, uiAlignFill, 0, uiAlignFill);
	uiGridAppend(grid, uiControl(tab),
		0, 1, 1, 1, 1, uiAlignFill, 1, uiAlignFill);
	uiControlHide(uiControl(tab));
	uiControlShow(uiControl(tab));

	outer = controlView(uiControl(grid));
	nativeGrid = nil;
	for (subview in [outer subviews])
		if ([subview isKindOfClass:[NSGridView class]])
			nativeGrid = (NSGridView *) subview;
	assert_non_null(nativeGrid);
	assert_true([controlView(uiControl(group)) isDescendantOf:
		[[nativeGrid cellAtColumnIndex:0 rowIndex:0] contentView]]);
	assert_true([controlView(uiControl(tab)) isDescendantOf:
		[[nativeGrid cellAtColumnIndex:0 rowIndex:1] contentView]]);

	uiControlDestroy(uiControl(grid));
}

static NSUInteger constraintsWithIdentifierPrefix(NSView *view,
	NSString *prefix)
{
	NSLayoutConstraint *constraint;
	NSUInteger count;

	count = 0;
	for (constraint in [view constraints])
		if ([[constraint identifier] hasPrefix:prefix])
			count++;
	return count;
}

static void singleChildConstraintsFollowVisibility(void **state)
{
	uiButton *child;
	uiGroup *group;
	uiTab *tab;
	uiWindow *window;
	NSBox *groupView;
	NSView *owner;
	NSTabView *tabView;
	NSWindow *nativeWindow;
	NSUInteger visibleCount;

	(void) state;
	group = uiNewGroup("Group");
	child = uiNewButton("group child");
	uiControlSetMinimumSize(uiControl(child), 600, 400);
	uiGroupSetChild(group, uiControl(child));
	groupView = (NSBox *) controlView(uiControl(group));
	owner = [groupView contentView];
	visibleCount = constraintsWithIdentifierPrefix(owner, @"uiGroup");
	assert_true(visibleCount != 0);
	uiControlHide(uiControl(child));
	assert_int_equal(constraintsWithIdentifierPrefix(owner, @"uiGroup"), 0);
	uiControlShow(uiControl(child));
	assert_int_equal(constraintsWithIdentifierPrefix(owner, @"uiGroup"),
		visibleCount);
	uiControlDestroy(uiControl(group));

	window = uiNewWindow("Window", 320, 200, 0);
	child = uiNewButton("window child");
	uiControlSetMinimumSize(uiControl(child), 600, 400);
	uiWindowSetChild(window, uiControl(child));
	nativeWindow = (NSWindow *) uiControlHandle(uiControl(window));
	owner = [nativeWindow contentView];
	visibleCount = constraintsWithIdentifierPrefix(owner, @"uiWindow");
	assert_true(visibleCount != 0);
	uiControlHide(uiControl(child));
	assert_int_equal(constraintsWithIdentifierPrefix(owner, @"uiWindow"), 0);
	uiControlShow(uiControl(child));
	assert_int_equal(constraintsWithIdentifierPrefix(owner, @"uiWindow"),
		visibleCount);
	uiControlDestroy(uiControl(window));

	tab = uiNewTab();
	child = uiNewButton("tab child");
	uiControlSetMinimumSize(uiControl(child), 600, 400);
	uiTabAppend(tab, "Page", uiControl(child));
	tabView = (NSTabView *) controlView(uiControl(tab));
	owner = [[tabView tabViewItemAtIndex:0] view];
	visibleCount = constraintsWithIdentifierPrefix(owner, @"uiTab page");
	assert_true(visibleCount != 0);
	uiControlHide(uiControl(child));
	assert_int_equal(constraintsWithIdentifierPrefix(owner, @"uiTab page"), 0);
	uiControlShow(uiControl(child));
	assert_int_equal(constraintsWithIdentifierPrefix(owner, @"uiTab page"),
		visibleCount);
	uiControlDestroy(uiControl(tab));
}

static void imageViewDefaultMinimumCanBeOverriddenAndRestored(void **state)
{
	uiImageView *imageView;
	NSLayoutConstraint *height;
	NSLayoutConstraint *width;
	NSSize intrinsic;
	NSView *view;

	(void) state;
	imageView = uiNewImageView();
	view = controlView(uiControl(imageView));
	intrinsic = [view intrinsicContentSize];
	assert_true(intrinsic.width == NSViewNoIntrinsicMetric);
	assert_true(intrinsic.height == NSViewNoIntrinsicMetric);
	width = minimumConstraint(view, NSLayoutAttributeWidth);
	height = minimumConstraint(view, NSLayoutAttributeHeight);
	assert_non_null(width);
	assert_non_null(height);
	assertNear([width constant], 16);
	assertNear([height constant], 16);

	uiControlSetMinimumSize(uiControl(imageView), 0, 0);
	assertNear([width constant], 0);
	assertNear([height constant], 0);
	uiControlSetMinimumSize(uiControl(imageView), 48, -1);
	assertNear([width constant], 48);
	assertNear([height constant], 16);
	uiControlSetMinimumSize(uiControl(imageView), -1, -1);
	assertNear([width constant], 16);
	assertNear([height constant], 16);

	uiControlDestroy(uiControl(imageView));
}

static void fontSizeUpdatesNativeTextControls(void **state)
{
	(void) state;
	uiLabel *label = uiNewLabel("Label");
	uiMultilineEntry *entry = uiNewMultilineEntry();
	NSTextField *field = (NSTextField *) controlView(uiControl(label));
	NSScrollView *scrollView = (NSScrollView *) controlView(uiControl(entry));
	NSTextView *textView = (NSTextView *) [scrollView documentView];
	CGFloat labelSize = [[field font] pointSize];
	CGFloat entrySize = [[textView font] pointSize];

	uiLabelSetFontSize(label, labelSize + 5);
	uiMultilineEntrySetFontSize(entry, entrySize + 5);
	assertNear([[field font] pointSize], labelSize + 5);
	assertNear([[textView font] pointSize], entrySize + 5);

	uiLabelResetFontSize(label);
	uiMultilineEntryResetFontSize(entry);
	assertNear([[field font] pointSize], labelSize);
	assertNear([[textView font] pointSize], entrySize);

	uiControlDestroy(uiControl(entry));
	uiControlDestroy(uiControl(label));
}

static void toolbarReappliesModeAfterNativeChange(void **state)
{
	(void) state;
	uiWindow *window = uiNewWindow("Toolbar modes", 320, 200, 0);
	uiToolbar *toolbar = uiNewToolbar();
	uiToolbarAppendButton(toolbar, "Action", NULL);
	uiToolbarItem *toggle = uiToolbarAppendToggleButton(toolbar, "Pinned", NULL);
	uiToolbarItemSetChecked(toggle, 1);
	uiWindowSetToolbar(window, toolbar);
	NSToolbar *native = [(NSWindow *) uiControlHandle(uiControl(window)) toolbar];
	assert_int_equal([[native items] count], 2);
	NSToolbarItem *button = [[native items] objectAtIndex:0];
	NSToolbarItem *check = [[native items] objectAtIndex:1];
	uiToolbarSetDisplayMode(toolbar, uiToolbarDisplayModeIconAndTextVertical);
	[native setDisplayMode:NSToolbarDisplayModeIconOnly];
	uiToolbarSetDisplayMode(toolbar, uiToolbarDisplayModeIconAndTextVertical);
	assert_int_equal([native displayMode], NSToolbarDisplayModeIconAndLabel);
	assert_null([button view]);
	for (int i = 0; i < 4; i++) {
		uiToolbarSetDisplayMode(toolbar, uiToolbarDisplayModeIconOnly);
		assert_non_null([button view]);
		uiToolbarSetDisplayMode(toolbar, uiToolbarDisplayModeTextOnly);
		assert_null([button view]);
		assert_true([[button label] isEqualToString:@"Action"]);
		assert_int_equal([(NSButton *) [check view] state], NSControlStateValueOn);
	}
	uiWindowSetToolbar(window, NULL);
	uiFreeToolbar(toolbar);
	uiControlDestroy(uiControl(window));
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(spinboxHasStableNaturalWidthAndHeight),
		cmocka_unit_test(boxGivesSpareHeightToStretchyTab),
		cmocka_unit_test(boxKeepsNestedBoxCompactWhileStretchyChildrenShareSpace),
		cmocka_unit_test(formGivesSpareHeightToStretchyRows),
		cmocka_unit_test(gridReservesSpareSpaceForExpandableTracks),
		cmocka_unit_test(gridGivesSpareSpaceToMergedExpandableRows),
		cmocka_unit_test(tabReservesRoomForItsSelectedPage),
		cmocka_unit_test(nonStretchyMultilineEntryKeepsAnEditingViewport),
		cmocka_unit_test(formTracksCenteredSpinboxBaseline),
		cmocka_unit_test(minimumSizeBeforeAndAfterInsertionDoesNotConflict),
		cmocka_unit_test(formUsesOptionalPreferredHeight),
		cmocka_unit_test(radioButtonsUseStackHuggingAndRestoreIt),
		cmocka_unit_test(gridKeepsNonexpandingAxisAtFittingSize),
		cmocka_unit_test(gridRebuildsWithCompositeChildren),
		cmocka_unit_test(singleChildConstraintsFollowVisibility),
		cmocka_unit_test(imageViewDefaultMinimumCanBeOverriddenAndRestored),
		cmocka_unit_test(fontSizeUpdatesNativeTextControls),
		cmocka_unit_test(toolbarReappliesModeAfterNativeChange),
	};
	NSAutoreleasePool *pool;
	uiInitOptions options = {0};
	const char *error;
	int result;

	pool = [NSAutoreleasePool new];
	error = uiInit(&options);
	if (error != NULL) {
		fprintf(stderr, "error initializing ui: %s\n", error);
		uiFreeInitError(error);
		[pool drain];
		return 1;
	}
	result = cmocka_run_group_tests_name("Darwin layout", tests, NULL, NULL);
	uiUninit();
	[pool drain];
	return result;
}
