// 27 may 2016
#import "uipriv_darwin.h"

@interface uiprivScrollView : NSScrollView
@property NSSize preferredViewportSize;
@end

@implementation uiprivScrollView

- (NSSize)intrinsicContentSize
{
	return [NSScrollView frameSizeForContentSize:self.preferredViewportSize
		horizontalScrollerClass:[self hasHorizontalScroller] ? [NSScroller class] : Nil
		verticalScrollerClass:[self hasVerticalScroller] ? [NSScroller class] : Nil
		borderType:[self borderType]
		controlSize:NSControlSizeRegular
		scrollerStyle:[self scrollerStyle]];
}

@end

// see http://stackoverflow.com/questions/37979445/how-do-i-properly-set-up-a-scrolling-nstableview-using-auto-layout-what-ive-tr for why we don't use auto layout

NSScrollView *uiprivMkScrollView(uiprivScrollViewCreateParams *p)
{
	NSScrollView *sv;
	NSBorderType border;

	if (NSEqualSizes(p->PreferredViewportSize, NSZeroSize))
		sv = [[NSScrollView alloc] initWithFrame:NSZeroRect];
	else {
		uiprivScrollView *sizedView;

		sizedView = [[uiprivScrollView alloc] initWithFrame:NSZeroRect];
		sizedView.preferredViewportSize = p->PreferredViewportSize;
		sv = sizedView;
	}
	if (p->BackgroundColor != nil)
		[sv setBackgroundColor:p->BackgroundColor];
	[sv setDrawsBackground:p->DrawsBackground];
	border = NSNoBorder;
	if (p->Bordered)
		border = NSBezelBorder;
	// document view seems to set the cursor properly
	[sv setBorderType:border];
	[sv setAutohidesScrollers:YES];
	[sv setHasHorizontalRuler:NO];
	[sv setHasVerticalRuler:NO];
	[sv setRulersVisible:NO];
	[sv setScrollerKnobStyle:NSScrollerKnobStyleDefault];
	// the scroller style is documented as being set by default for us
	// LONGTERM verify line and page for programmatically created NSTableView
	[sv setScrollsDynamically:YES];
	[sv setFindBarPosition:NSScrollViewFindBarPositionAboveContent];
	[sv setUsesPredominantAxisScrolling:NO];
	[sv setHorizontalScrollElasticity:NSScrollElasticityAutomatic];
	[sv setVerticalScrollElasticity:NSScrollElasticityAutomatic];
	[sv setAllowsMagnification:NO];

	[sv setDocumentView:p->DocumentView];
	[sv setHasHorizontalScroller:p->HScroll];
	[sv setHasVerticalScroller:p->VScroll];

	return sv;
}
