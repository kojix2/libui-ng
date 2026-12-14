// 3 june 2018
#import "uipriv_darwin.h"
#import "table.h"
#include <math.h>

// Space AppKit normally leaves between header text and the sort indicator.
#define tableHeaderIndicatorSpacing 4

// TODO verify that a newly created table initially shows its first row on all supported macOS versions.

@interface uiprivTableModel : NSObject<NSTableViewDataSource, NSTableViewDelegate> {
	uiTableModel *m;
}
- (id)initWithModel:(uiTableModel *)model;
- (NSIndexSet *)tableView:(NSTableView *)tv selectionIndexesForProposedSelection:(NSIndexSet *)set;
@end

// TODO consolidate ownership and access to uiTable and uiTableModel across the AppKit wrapper objects.
@interface uiprivTableView : NSTableView {
	uiTable *uiprivT;
	uiTableModel *uiprivM;
	NSTableHeaderView *headerViewRef;
}
@property uiTableSelectionMode selectionMode;

- (id)initWithFrame:(NSRect)r uiprivT:(uiTable *)t uiprivM:(uiTableModel *)m;
- (uiTable *)uiTable;
- (void)restoreHeaderView;
- (void)onClicked:(id)sender;
- (void)onDoubleClicked:(id)sender;
@end

@implementation uiprivTableView

@synthesize selectionMode;

- (id)initWithFrame:(NSRect)r uiprivT:(uiTable *)t uiprivM:(uiTableModel *)m
{
	self = [super initWithFrame:r];
	if (self) {
		self->uiprivT = t;
		self->uiprivM = m;
		self->headerViewRef = [[self headerView] retain];
	}
	return self;
}

- (void)dealloc
{
	[self->headerViewRef release];
	self->headerViewRef = nil;
	[super dealloc];
}

- (uiTable *)uiTable
{
	return self->uiprivT;
}

- (void)restoreHeaderView
{
	[self setHeaderView:self->headerViewRef];
}

- (void)onClicked:(id)sender
{
	uiTable *t = self->uiprivT;
	NSInteger row = [self clickedRow];

	if (row < 0)
		return;

	if (!uiprivUserCallbackEnter(uiControl(t)))
		return;
	(*(t->onRowClicked))(t, row, t->onRowClickedData);
	uiprivUserCallbackLeave();
}

- (void)onDoubleClicked:(id)sender
{
	uiTable *t = self->uiprivT;
	NSInteger row = [self clickedRow];

	if (row < 0)
		return;

	if (!uiprivUserCallbackEnter(uiControl(t)))
		return;
	(*(t->onRowDoubleClicked))(t, row, t->onRowDoubleClickedData);
	uiprivUserCallbackLeave();
}

// TODO verify custom row backgrounds while scrolling through and beyond populated rows.
static void setBackgroundColor(uiprivTableView *t, NSTableRowView *rv, NSInteger row)
{
	NSColor *color;
	double r, g, b, a;

	if (t->uiprivT->backgroundColumn == -1)
		return;		// let Cocoa do its default thing
	if (uiprivTableModelColorIfProvided(t->uiprivM, row, t->uiprivT->backgroundColumn, &r, &g, &b, &a))
		color = [NSColor colorWithSRGBRed:r green:g blue:b alpha:a];
	else {
		NSArray *colors;
		NSInteger index;

		// AppKit provides the colors in row-alternation order.
		colors = [NSColor controlAlternatingRowBackgroundColors];
		index = row % [colors count];
		color = (NSColor *) [colors objectAtIndex:index];
	}
	[rv setBackgroundColor:color];
	// color is autoreleased in all cases
}

@end

@implementation uiprivTableModel

- (id)initWithModel:(uiTableModel *)model
{
	self = [super init];
	if (self)
		self->m = model;
	return self;
}

- (NSIndexSet *)tableView:(uiprivTableView *)tv selectionIndexesForProposedSelection:(NSIndexSet *)set
{
	if ([tv selectionMode] == uiTableSelectionModeNone)
		return nil;
	return set;
}

- (NSInteger)numberOfRowsInTableView:(NSTableView *)tv
{
	return uiprivTableModelNumRows(self->m);
}

 - (NSView *)tableView:(NSTableView *)tv viewForTableColumn:(NSTableColumn *)cc row:(NSInteger)row
{
	uiprivTableColumn *c = (uiprivTableColumn *) cc;
	uiprivTableCellView *cv;

	cv = (uiprivTableCellView *) [tv makeViewWithIdentifier:[c identifier] owner:self];
	if (cv == nil)
		cv = [c uiprivMakeCellView];
	[cv uiprivUpdate:row];
	return cv;
}

- (void)tableView:(NSTableView *)tv didAddRowView:(NSTableRowView *)rv forRow:(NSInteger)row
{
	setBackgroundColor((uiprivTableView *) tv, rv, row);
}

- (void)tableView:(uiprivTableView *)tv didClickTableColumn:(NSTableColumn *) tc
{
	uiTable *t = [tv uiTable];
	if (!uiprivUserCallbackEnter(uiControl(t)))
		return;
	t->headerOnClicked(t, [[tc identifier] intValue], t->headerOnClickedData);
	uiprivUserCallbackLeave();
}

- (void)tableViewSelectionDidChange:(NSNotification *)notification
{
	uiTable *t = [(uiprivTableView*)[notification object] uiTable];
	if (t->suppressSelectionChanged == 0) {
		if (!uiprivUserCallbackEnter(uiControl(t)))
			return;
		t->onSelectionChanged(t, t->onSelectionChangedData);
		uiprivUserCallbackLeave();
	}
}

@end

uiTableModel *uiNewTableModel(uiTableModelHandler *mh)
{
	uiTableModel *m;

	m = uiprivNew(uiTableModel);
	m->mh = mh;
	m->m = [[uiprivTableModel alloc] initWithModel:m];
	m->tables = [NSMutableArray new];
	return m;
}

static void freeTableModel(void *p)
{
	uiTableModel *m = p;

	if ([m->tables count] != 0)
		uiprivUserBug("You cannot free a uiTableModel while uiTables are using it.");
	[m->tables release];
	[m->m release];
	uiprivFree(m);
}

static void validateTableModelFreeRequest(uiTableModel *m)
{
	uiprivTableView *tv;

	for (tv in m->tables)
		if (!uiprivControlDestroyPending(uiControl([tv uiTable])))
			uiprivUserBug("You cannot free a uiTableModel while uiTables are using it.");
}

void uiFreeTableModel(uiTableModel *m)
{
	validateTableModelFreeRequest(m);
	if (uiprivUserCallbackDeferFree(m, freeTableModel))
		return;
	freeTableModel(m);
}

void uiTableModelRowInserted(uiTableModel *m, int newIndex)
{
	NSTableView *tv;
	NSIndexSet *set;

	set = [NSIndexSet indexSetWithIndex:newIndex];
	for (tv in m->tables)
		[tv insertRowsAtIndexes:set withAnimation:NSTableViewAnimationEffectNone];
	// set is autoreleased
}

void uiTableModelRowChanged(uiTableModel *m, int index)
{
	uiprivTableView *tv;
	NSTableRowView *rv;
	NSUInteger i, n;
	uiprivTableCellView *cv;

	for (tv in m->tables) {
		rv = [tv rowViewAtRow:index makeIfNecessary:NO];
		if (rv != nil)
			setBackgroundColor(tv, rv, index);
		n = [[tv tableColumns] count];
		for (i = 0; i < n; i++) {
			cv = (uiprivTableCellView *) [tv viewAtColumn:i row:index makeIfNecessary:NO];
			if (cv != nil)
				[cv uiprivUpdate:index];
		}
	}
}

void uiTableModelRowDeleted(uiTableModel *m, int oldIndex)
{
	NSTableView *tv;
	NSIndexSet *set;

	set = [NSIndexSet indexSetWithIndex:oldIndex];
	for (tv in m->tables)
		[tv removeRowsAtIndexes:set withAnimation:NSTableViewAnimationEffectNone];
	// set is autoreleased
}

uiTableModelHandler *uiprivTableModelHandler(uiTableModel *m)
{
	return m->mh;
}

uiDarwinControlAllDefaultsExceptDestroy(uiTable, sv)

static void uiTableDestroy(uiControl *c)
{
	uiTable *t = uiTable(c);

	[t->m->tables removeObject:t->tv];
	[t->tv release];
	[t->sv release];
	uiFreeControl(uiControl(t));
}

int uiTableHeaderVisible(uiTable *t)
{
	return [t->tv headerView] != nil;
}

void uiTableHeaderSetVisible(uiTable *t, int visible)
{
	if (visible)
		[(uiprivTableView*)t->tv restoreHeaderView];
	else
		[t->tv setHeaderView:nil];
}

void uiTableHeaderOnClicked(uiTable *t, void (*f)(uiTable *, int, void *), void *data)
{
	t->headerOnClicked = f;
	t->headerOnClickedData = data;
}

static void defaultHeaderOnClicked(uiTable *table, int column, void *data)
{
	// do nothing
}

static void defaultOnSelectionChanged(uiTable *t, void *data)
{
	// do nothing
}

uiTableSelectionMode uiTableGetSelectionMode(uiTable *t)
{
	return [(uiprivTableView*)t->tv selectionMode];
}

void uiTableSetSelectionMode(uiTable *t, uiTableSelectionMode mode)
{
	t->suppressSelectionChanged++;
	switch (mode) {
		case uiTableSelectionModeNone:
			if ([t->tv numberOfSelectedRows] > 0)
				[t->tv deselectAll: t->tv];
			break;
		case uiTableSelectionModeZeroOrOne:
			if ([t->tv numberOfSelectedRows] > 1)
				[t->tv deselectAll: t->tv];
			[t->tv setAllowsMultipleSelection: NO];
			[t->tv setAllowsEmptySelection: YES];
			break;
		case uiTableSelectionModeOne:
			if ([t->tv numberOfSelectedRows] > 1)
				[t->tv deselectAll: t->tv];
			[t->tv setAllowsMultipleSelection: NO];
			[t->tv setAllowsEmptySelection: NO];
			break;
		case uiTableSelectionModeZeroOrMany:
			[t->tv setAllowsMultipleSelection: YES];
			[t->tv setAllowsEmptySelection: YES];
			break;
		default:
			t->suppressSelectionChanged--;
			uiprivUserBug("Invalid table selection mode %d", mode);
			return;
	}
	[(uiprivTableView*)t->tv setSelectionMode: mode];
	t->suppressSelectionChanged--;
}

void uiTableOnSelectionChanged(uiTable *t, void (*f)(uiTable *, void *), void *data)
{
	t->onSelectionChanged = f;
	t->onSelectionChangedData = data;
}

static void defaultOnRowClicked(uiTable *table, int row, void *data)
{
	// do nothing
}

static void defaultOnRowDoubleClicked(uiTable *table, int row, void *data)
{
	// do nothing
}

void uiTableOnRowClicked(uiTable *t, void (*f)(uiTable *, int, void *), void *data)
{
	t->onRowClicked = f;
	t->onRowClickedData = data;
}

void uiTableOnRowDoubleClicked(uiTable *t, void (*f)(uiTable *, int, void *), void *data)
{
	t->onRowDoubleClicked = f;
	t->onRowDoubleClickedData = data;
}

uiTableSelection* uiTableGetSelection(uiTable *t)
{
	__block int i = 0;
	NSIndexSet *set = [t->tv selectedRowIndexes];
	uiTableSelection *s = uiprivNew(uiTableSelection);

	s->NumRows = [set count];
	if (s->NumRows == 0)
		s->Rows = NULL;
	else
		s->Rows = uiprivAlloc(s->NumRows * sizeof(*s->Rows), "uiTableSelection->Rows");

	[set enumerateIndexesUsingBlock:^(NSUInteger row, BOOL *stop) {
		s->Rows[i++] = row;
	}];

	return s;
}

void uiTableSetSelection(uiTable *t, uiTableSelection *sel)
{
	int i;
	NSMutableIndexSet *set;
	uiTableSelectionMode mode = [(uiprivTableView*)t->tv selectionMode];

	uiprivValidateTableSelection(t->m, sel);
	if ((mode == uiTableSelectionModeNone && sel->NumRows > 0) ||
	    (mode == uiTableSelectionModeZeroOrOne && sel->NumRows > 1) ||
	    (mode == uiTableSelectionModeOne && sel->NumRows > 1))
		return;

	set = [NSMutableIndexSet new];
	for (i = 0; i < sel->NumRows; ++i)
		[set addIndex: sel->Rows[i]];
	t->suppressSelectionChanged++;
	[t->tv selectRowIndexes: set byExtendingSelection: FALSE];
	t->suppressSelectionChanged--;
	[set release];
}

uiTable *uiNewTable(uiTableParams *p)
{
	uiTable *t;
	uiprivScrollViewCreateParams sp;

	uiDarwinNewControl(uiTable, t);
	t->m = p->Model;
	t->backgroundColumn = p->RowBackgroundColorModelColumn;

	t->tv = [[uiprivTableView alloc] initWithFrame:NSZeroRect uiprivT:t uiprivM:t->m];

	[t->tv setDataSource:t->m->m];
	[t->tv setDelegate:t->m->m];
	[t->tv reloadData];
	[t->m->tables addObject:t->tv];

	[t->tv setAllowsColumnReordering:NO];
	[t->tv setAllowsColumnResizing:YES];
	[t->tv setAllowsColumnSelection:NO];
	[t->tv setUsesAlternatingRowBackgroundColors:YES];
	[t->tv setSelectionHighlightStyle:NSTableViewSelectionHighlightStyleRegular];
	[t->tv setGridStyleMask:NSTableViewGridNone];
	[t->tv setAllowsTypeSelect:YES];

	uiTableOnRowClicked(t, defaultOnRowClicked, NULL);
	uiTableOnRowDoubleClicked(t, defaultOnRowDoubleClicked, NULL);
	[t->tv setAction: @selector(onClicked:)];
	[t->tv setDoubleAction: @selector(onDoubleClicked:)];

	memset(&sp, 0, sizeof (uiprivScrollViewCreateParams));
	sp.DocumentView = t->tv;
	// Reserve room for the header and two rows, independent of model size.
	sp.PreferredViewportSize = NSMakeSize(96,
		3 * [t->tv rowHeight] + 2 * [t->tv intercellSpacing].height);
	// Match NSTableView's default background, including system appearance changes.
	sp.BackgroundColor = [NSColor controlBackgroundColor];
	sp.DrawsBackground = YES;
	sp.Bordered = YES;
	sp.HScroll = YES;
	sp.VScroll = YES;
	t->sv = uiprivMkScrollView(&sp);

	uiTableSetSelectionMode(t, uiTableSelectionModeZeroOrOne);
	uiTableHeaderOnClicked(t, defaultHeaderOnClicked, NULL);
	uiTableOnSelectionChanged(t, defaultOnSelectionChanged, NULL);

	// TODO verify whether explicit layer backing is still required; removing it historically caused graphical glitches.
	[t->sv setWantsLayer:YES];

	return t;
}

uiSortIndicator uiTableHeaderSortIndicator(uiTable *t, int lcol)
{
	NSTableColumn *tc = [t->tv tableColumnWithIdentifier:[@(lcol) stringValue]];
	NSString *si = [[t->tv indicatorImageInTableColumn:tc] name];
	if ([si isEqualToString:@"NSAscendingSortIndicator"])
		return uiSortIndicatorAscending;
	else if ([si isEqualToString:@"NSDescendingSortIndicator"])
		return uiSortIndicatorDescending;
	return uiSortIndicatorNone;
}

void uiTableHeaderSetSortIndicator(uiTable *t, int lcol, uiSortIndicator indicator)
{
	NSTableColumn *tc = [t->tv tableColumnWithIdentifier:[@(lcol) stringValue]];
	NSImage *img;
	if (indicator == uiSortIndicatorAscending)
		img = [NSImage imageNamed:@"NSAscendingSortIndicator"];
	else if (indicator == uiSortIndicatorDescending)
		img = [NSImage imageNamed:@"NSDescendingSortIndicator"];
	else
		img = nil;
	[t->tv setIndicatorImage:img inTableColumn:tc];
}

int uiTableColumnWidth(uiTable *t, int column)
{
	NSTableColumn *tc = [t->tv tableColumnWithIdentifier:[@(column) stringValue]];
	return [tc width];
}

static CGFloat tableColumnContentWidth(uiTable *t, uiprivTableColumn *tc)
{
	uiprivTableCellView *cv;
	CGFloat width;
	NSInteger row;
	NSInteger n;

	cv = [tc uiprivMakeCellView];
	[cv addConstraint:[NSLayoutConstraint constraintWithItem:cv
		attribute:NSLayoutAttributeHeight
		relatedBy:NSLayoutRelationEqual
		toItem:nil
		attribute:NSLayoutAttributeNotAnAttribute
		multiplier:1
		constant:[t->tv rowHeight]]];

	width = [cv uiprivFittingWidth];
	n = uiprivTableModelNumRows(t->m);
	for (row = 0; [tc uiprivWidthVariesByRow] && row < n; row++) {
		CGFloat rowWidth;

		[cv uiprivUpdate:row];
		rowWidth = [cv uiprivFittingWidth];
		if (rowWidth > width)
			width = rowWidth;
	}

	return width;
}

void uiTableColumnSetWidth(uiTable *t, int column, int width)
{
	uiprivTableColumn *tc;

	if (column < 0 || column >= (int) [[t->tv tableColumns] count])
		return;
	tc = (uiprivTableColumn *) [t->tv tableColumnWithIdentifier:[@(column) stringValue]];
	if (width == -1) {
		CGFloat contentWidth;
		CGFloat headerWidth;
		NSImage *indicator;

		contentWidth = tableColumnContentWidth(t, tc);
		headerWidth = [[tc headerCell] cellSize].width;
		indicator = [t->tv indicatorImageInTableColumn:tc];
		if (indicator != nil)
			headerWidth += [indicator size].width + tableHeaderIndicatorSpacing;
		width = (int) ceil(MAX(contentWidth, headerWidth));
	}
	[tc setWidth:width];
}
