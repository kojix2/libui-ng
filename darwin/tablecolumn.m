// 3 june 2018
#import "uipriv_darwin.h"
#import "table.h"

// values from interface builder
#define textColumnLeading 2
#define textColumnTrailing 2
#define imageColumnLeading 3
#define imageTextColumnLeading 7
// these aren't provided by IB; let's just choose one
#define progressBarColumnLeading imageColumnLeading
#define progressBarColumnTrailing progressBarColumnLeading
#define progressBarColumnMinimumWidth 80
#define buttonColumnLeading imageColumnLeading
#define buttonColumnTrailing buttonColumnLeading

@implementation uiprivTableCellView

- (void)uiprivUpdate:(NSInteger)row
{
	[self doesNotRecognizeSelector:_cmd];
}

- (CGFloat)uiprivFittingWidth
{
	return [self fittingSize].width;
}

@end

@implementation uiprivTableColumn

- (uiprivTableCellView *)uiprivMakeCellView
{
	[self doesNotRecognizeSelector:_cmd];
	return nil;			// appease compiler
}

- (BOOL)uiprivWidthVariesByRow
{
	return YES;
}

@end

struct textColumnCreateParams {
	uiTable *t;
	uiTableModel *m;

	BOOL makeTextField;
	int textModelColumn;
	int textEditableModelColumn;
	uiTableTextColumnOptionalParams textParams;

	BOOL makeImageView;
	int imageModelColumn;

	BOOL makeCheckbox;
	int checkboxModelColumn;
	int checkboxEditableModelColumn;
};

@interface uiprivTextImageCheckboxTableCellView : uiprivTableCellView {
	uiTable *t;
	uiTableModel *m;

	NSTextField *tf;
	int textModelColumn;
	int textEditableModelColumn;
	uiTableTextColumnOptionalParams textParams;

	NSImageView *iv;
	int imageModelColumn;

	NSButton *cb;
	int checkboxModelColumn;
	int checkboxEditableModelColumn;
}
- (id)initWithFrame:(NSRect)r params:(struct textColumnCreateParams *)p;
- (IBAction)uiprivOnTextFieldAction:(id)sender;
- (IBAction)uiprivOnCheckboxAction:(id)sender;
@end

@implementation uiprivTextImageCheckboxTableCellView

- (id)initWithFrame:(NSRect)r params:(struct textColumnCreateParams *)p
{
	self = [super initWithFrame:r];
	if (self) {
		NSMutableArray *constraints;

		self->t = p->t;
		self->m = p->m;
		constraints = [NSMutableArray new];

		self->tf = nil;
		if (p->makeTextField) {
			self->textModelColumn = p->textModelColumn;
			self->textEditableModelColumn = p->textEditableModelColumn;
			self->textParams = p->textParams;

			self->tf = uiprivNewLabel(@"");
			[[self->tf cell] setUsesSingleLineMode:YES];
			[[self->tf cell] setLineBreakMode:NSLineBreakByTruncatingTail];
			[self->tf setTarget:self];
			[self->tf setAction:@selector(uiprivOnTextFieldAction:)];
			[self->tf setTranslatesAutoresizingMaskIntoConstraints:NO];
			[self addSubview:self->tf];

			// TODO verify horizontal hugging and compression priorities for text/image/checkbox combinations.
			[constraints addObject:uiprivMkConstraint(self, NSLayoutAttributeLeading,
				NSLayoutRelationEqual,
				self->tf, NSLayoutAttributeLeading,
				1, -textColumnLeading,
				@"uiTable cell text leading constraint")];
			[constraints addObject:uiprivMkConstraint(self, NSLayoutAttributeTop,
				NSLayoutRelationEqual,
				self->tf, NSLayoutAttributeTop,
				1, 0,
				@"uiTable cell text top constraint")];
			[constraints addObject:uiprivMkConstraint(self, NSLayoutAttributeTrailing,
				NSLayoutRelationEqual,
				self->tf, NSLayoutAttributeTrailing,
				1, textColumnTrailing,
				@"uiTable cell text trailing constraint")];
			[constraints addObject:uiprivMkConstraint(self, NSLayoutAttributeBottom,
				NSLayoutRelationEqual,
				self->tf, NSLayoutAttributeBottom,
				1, 0,
				@"uiTable cell text bottom constraint")];
		}

		self->iv = nil;
		if (p->makeImageView) {
			self->imageModelColumn = p->imageModelColumn;

			self->iv = [[NSImageView alloc] initWithFrame:NSZeroRect];
			[self->iv setImageFrameStyle:NSImageFrameNone];
			[self->iv setImageAlignment:NSImageAlignCenter];
			[self->iv setImageScaling:NSImageScaleProportionallyDown];
			[self->iv setAnimates:NO];
			[self->iv setEditable:NO];
			[self->iv setTranslatesAutoresizingMaskIntoConstraints:NO];
			[self addSubview:self->iv];

			[constraints addObject:uiprivMkConstraint(self->iv, NSLayoutAttributeWidth,
				NSLayoutRelationEqual,
				self->iv, NSLayoutAttributeHeight,
				1, 0,
				@"uiTable image squareness constraint")];
			if (self->tf != nil) {
				[constraints addObject:uiprivMkConstraint(self, NSLayoutAttributeLeading,
					NSLayoutRelationEqual,
					self->iv, NSLayoutAttributeLeading,
					1, -imageColumnLeading,
					@"uiTable cell image leading constraint")];
				[constraints replaceObjectAtIndex:0
					withObject:uiprivMkConstraint(self->iv, NSLayoutAttributeTrailing,
						NSLayoutRelationEqual,
						self->tf, NSLayoutAttributeLeading,
						1, -imageTextColumnLeading,
						@"uiTable cell image-text spacing constraint")];
			} else
				[constraints addObject:uiprivMkConstraint(self, NSLayoutAttributeCenterX,
					NSLayoutRelationEqual,
					self->iv, NSLayoutAttributeCenterX,
					1, 0,
					@"uiTable cell image centering constraint")];
			[constraints addObject:uiprivMkConstraint(self, NSLayoutAttributeTop,
				NSLayoutRelationEqual,
				self->iv, NSLayoutAttributeTop,
				1, 0,
				@"uiTable cell image top constraint")];
			[constraints addObject:uiprivMkConstraint(self, NSLayoutAttributeBottom,
				NSLayoutRelationEqual,
				self->iv, NSLayoutAttributeBottom,
				1, 0,
				@"uiTable cell image bottom constraint")];
		}

		self->cb = nil;
		if (p->makeCheckbox) {
			self->checkboxModelColumn = p->checkboxModelColumn;
			self->checkboxEditableModelColumn = p->checkboxEditableModelColumn;

			self->cb = [[NSButton alloc] initWithFrame:NSZeroRect];
			[self->cb setTitle:@""];
			[self->cb setButtonType:NSSwitchButton];
			// doesn't seem to have an associated bezel style
			[self->cb setBordered:NO];
			[self->cb setTransparent:NO];
			[self->cb setTranslatesAutoresizingMaskIntoConstraints:NO];
			[self->cb setTarget:self];
			[self->cb setAction:@selector(uiprivOnCheckboxAction:)];
			[self addSubview:self->cb];

			if (self->tf != nil) {
				[constraints addObject:uiprivMkConstraint(self, NSLayoutAttributeLeading,
					NSLayoutRelationEqual,
					self->cb, NSLayoutAttributeLeading,
					1, -imageColumnLeading,
					@"uiTable cell checkbox leading constraint")];
				[constraints replaceObjectAtIndex:0
					withObject:uiprivMkConstraint(self->cb, NSLayoutAttributeTrailing,
						NSLayoutRelationEqual,
						self->tf, NSLayoutAttributeLeading,
						1, -imageTextColumnLeading,
						@"uiTable cell checkbox-text spacing constraint")];
			} else
				[constraints addObject:uiprivMkConstraint(self, NSLayoutAttributeCenterX,
					NSLayoutRelationEqual,
					self->cb, NSLayoutAttributeCenterX,
					1, 0,
					@"uiTable cell checkbox centering constraint")];
			[constraints addObject:uiprivMkConstraint(self, NSLayoutAttributeTop,
				NSLayoutRelationEqual,
				self->cb, NSLayoutAttributeTop,
				1, 0,
				@"uiTable cell checkbox top constraint")];
			[constraints addObject:uiprivMkConstraint(self, NSLayoutAttributeBottom,
				NSLayoutRelationEqual,
				self->cb, NSLayoutAttributeBottom,
				1, 0,
				@"uiTable cell checkbox bottom constraint")];
		}

		[self addConstraints:constraints];
		[constraints release];

		// take advantage of NSTableCellView-provided accessibility features
		if (self->tf != nil)
			[self setTextField:self->tf];
		if (self->iv != nil)
			[self setImageView:self->iv];
	}
	return self;
}

- (void)dealloc
{
	if (self->cb != nil) {
		[self->cb release];
		self->cb = nil;
	}
	if (self->iv != nil) {
		[self->iv release];
		self->iv = nil;
	}
	if (self->tf != nil) {
		[self->tf release];
		self->tf = nil;
	}
	[super dealloc];
}

- (void)uiprivUpdate:(NSInteger)row
{
	uiTableValue *value;

	if (self->tf != nil) {
		NSString *str;
		NSColor *color;
		double r, g, b, a;

		value = uiprivTableModelCellValue(self->m, row, self->textModelColumn);
		str = uiprivToNSString(uiTableValueString(value));
		uiFreeTableValue(value);
		[self->tf setStringValue:str];

		[self->tf setEditable:uiprivTableModelCellEditable(self->m, row, self->textEditableModelColumn)];

		color = [NSColor controlTextColor];
		if (uiprivTableModelColorIfProvided(self->m, row, self->textParams.ColorModelColumn, &r, &g, &b, &a))
			color = [NSColor colorWithSRGBRed:r green:g blue:b alpha:a];
		[self->tf setTextColor:color];
		// we don't own color in ether case; don't release
	}
	if (self->iv != nil) {
		uiImage *img;

		value = uiprivTableModelCellValue(self->m, row, self->imageModelColumn);
		img = uiTableValueImage(value);
		uiFreeTableValue(value);
		[self->iv setImage:uiprivImageNSImage(img)];
	}
	if (self->cb != nil) {
		value = uiprivTableModelCellValue(self->m, row, self->checkboxModelColumn);
		if (uiTableValueInt(value) != 0)
			[self->cb setState:NSControlStateValueOn];
		else
			[self->cb setState:NSControlStateValueOff];
		uiFreeTableValue(value);

		[self->cb setEnabled:uiprivTableModelCellEditable(self->m, row, self->checkboxEditableModelColumn)];
	}
}

- (CGFloat)uiprivFittingWidth
{
	if (self->tf != nil) {
		BOOL editable;
		CGFloat width;

		// Editable NSTextFields have no useful intrinsic horizontal size and
		// collapse to their padding. This is an offscreen measurement view, so
		// temporarily use the label behavior to include the current text.
		editable = [self->tf isEditable];
		if (editable)
			[self->tf setEditable:NO];
		width = [self fittingSize].width;
		if (editable)
			[self->tf setEditable:YES];
		return width;
	}
	// Centering alone does not make the parent fitting size contain its child,
	// so account for fixed-size image and checkbox cells explicitly.
	if (self->iv != nil)
		return [self->t->tv rowHeight] + 2 * imageColumnLeading;
	if (self->cb != nil)
		return [self->cb fittingSize].width + 2 * imageColumnLeading;
	return [self fittingSize].width;
}

- (IBAction)uiprivOnTextFieldAction:(id)sender
{
	NSInteger row;
	uiTableValue *value;

	row = [self->t->tv rowForView:self->tf];
	value = uiNewTableValueString([[self->tf stringValue] UTF8String]);
	uiprivTableModelSetCellValue(self->m, row, self->textModelColumn, value);
	uiFreeTableValue(value);
}

- (IBAction)uiprivOnCheckboxAction:(id)sender
{
	NSInteger row;
	uiTableValue *value;

	row = [self->t->tv rowForView:self->cb];
	value = uiNewTableValueInt([self->cb state] != NSControlStateValueOff);
	uiprivTableModelSetCellValue(self->m, row, self->checkboxModelColumn, value);
	uiFreeTableValue(value);
}

@end

@interface uiprivTextImageCheckboxTableColumn : uiprivTableColumn {
	struct textColumnCreateParams params;
}
- (id)initWithIdentifier:(NSString *)ident params:(struct textColumnCreateParams *)p;
@end

@implementation uiprivTextImageCheckboxTableColumn

- (id)initWithIdentifier:(NSString *)ident params:(struct textColumnCreateParams *)p
{
	self = [super initWithIdentifier:ident];
	if (self)
		self->params = *p;
	return self;
}

- (uiprivTableCellView *)uiprivMakeCellView
{
	uiprivTableCellView *cv;

	cv = [[[uiprivTextImageCheckboxTableCellView alloc] initWithFrame:NSZeroRect params:&(self->params)] autorelease];
	[cv setIdentifier:[self identifier]];
	return cv;
}

- (BOOL)uiprivWidthVariesByRow
{
	// Images are constrained to the row height and checkboxes have a fixed size.
	return self->params.makeTextField;
}

@end

@interface uiprivProgressBarTableCellView : uiprivTableCellView {
	uiTableModel *m;
	NSProgressIndicator *p;
	int modelColumn;
}
- (id)initWithFrame:(NSRect)r model:(uiTableModel *)model modelColumn:(int)mc;
@end

@implementation uiprivProgressBarTableCellView

- (id)initWithFrame:(NSRect)r model:(uiTableModel *)model modelColumn:(int)mc
{
	self = [super initWithFrame:r];
	if (self) {
		self->m = model;
		self->modelColumn = mc;

		self->p = [[NSProgressIndicator alloc] initWithFrame:NSZeroRect];
		[self->p setControlSize:NSControlSizeRegular];
		[self->p setBezeled:YES];
		[self->p setStyle:NSProgressIndicatorStyleBar];
		[self->p setTranslatesAutoresizingMaskIntoConstraints:NO];
		[self addSubview:self->p];

		// TODO verify progress bar hugging and compression priorities while resizing columns.
		[self addConstraint:uiprivMkConstraint(self, NSLayoutAttributeLeading,
			NSLayoutRelationEqual,
			self->p, NSLayoutAttributeLeading,
			1, -progressBarColumnLeading,
			@"uiTable cell progressbar leading constraint")];
		[self addConstraint:uiprivMkConstraint(self, NSLayoutAttributeTop,
			NSLayoutRelationEqual,
			self->p, NSLayoutAttributeTop,
			1, 0,
			@"uiTable cell progressbar top constraint")];
		[self addConstraint:uiprivMkConstraint(self, NSLayoutAttributeTrailing,
			NSLayoutRelationEqual,
			self->p, NSLayoutAttributeTrailing,
			1, progressBarColumnTrailing,
			@"uiTable cell progressbar trailing constraint")];
		[self addConstraint:uiprivMkConstraint(self, NSLayoutAttributeBottom,
			NSLayoutRelationEqual,
			self->p, NSLayoutAttributeBottom,
			1, 0,
			@"uiTable cell progressbar bottom constraint")];
	}
	return self;
}

- (void)dealloc
{
	[self->p release];
	self->p = nil;
	[super dealloc];
}

- (void)uiprivUpdate:(NSInteger)row
{
	uiTableValue *value;
	int progress;

	value = uiprivTableModelCellValue(self->m, row, self->modelColumn);
	progress = uiTableValueInt(value);
	uiFreeTableValue(value);
	if (progress == -1) {
		[self->p setIndeterminate:YES];
		[self->p startAnimation:self->p];
	} else if (progress == 100) {
		[self->p stopAnimation:self->p];
		[self->p setIndeterminate:NO];
		[self->p setMaxValue:101];
		[self->p setDoubleValue:101];
		[self->p setDoubleValue:100];
		[self->p setMaxValue:100];
	} else {
		[self->p stopAnimation:self->p];
		[self->p setIndeterminate:NO];
		[self->p setDoubleValue:(progress + 1)];
		[self->p setDoubleValue:progress];
	}
}

- (CGFloat)uiprivFittingWidth
{
	CGFloat width;

	// Bar-style progress indicators have no useful intrinsic width. Preserve a
	// compact but usable control when the column header is empty or very short.
	width = [self->p fittingSize].width;
	return MAX(width, progressBarColumnMinimumWidth) +
		progressBarColumnLeading + progressBarColumnTrailing;
}

@end

@interface uiprivProgressBarTableColumn : uiprivTableColumn {
	uiTableModel *m;
	int modelColumn;
}
- (id)initWithIdentifier:(NSString *)ident model:(uiTableModel *)model modelColumn:(int)mc;
@end

@implementation uiprivProgressBarTableColumn

- (id)initWithIdentifier:(NSString *)ident model:(uiTableModel *)model modelColumn:(int)mc
{
	self = [super initWithIdentifier:ident];
	if (self) {
		self->m = model;
		self->modelColumn = mc;
	}
	return self;
}

- (uiprivTableCellView *)uiprivMakeCellView
{
	uiprivTableCellView *cv;

	cv = [[[uiprivProgressBarTableCellView alloc] initWithFrame:NSZeroRect model:self->m modelColumn:self->modelColumn] autorelease];
	[cv setIdentifier:[self identifier]];
	return cv;
}

- (BOOL)uiprivWidthVariesByRow
{
	// Progress indicators have the same fitting width for every value. Avoid
	// updating a temporary view, which would start indeterminate animation.
	return NO;
}

@end

@interface uiprivButtonTableCellView : uiprivTableCellView {
	uiTable *t;
	uiTableModel *m;
	NSButton *b;
	int modelColumn;
	int editableColumn;
}
- (id)initWithFrame:(NSRect)r table:(uiTable *)table model:(uiTableModel *)model modelColumn:(int)mc editableColumn:(int)ec;
- (IBAction)uiprivOnClicked:(id)sender;
@end

@implementation uiprivButtonTableCellView

- (id)initWithFrame:(NSRect)r table:(uiTable *)table model:(uiTableModel *)model modelColumn:(int)mc editableColumn:(int)ec
{
	self = [super initWithFrame:r];
	if (self) {
		self->t = table;
		self->m = model;
		self->modelColumn = mc;
		self->editableColumn = ec;

		self->b = [[NSButton alloc] initWithFrame:NSZeroRect];
		[self->b setButtonType:NSMomentaryPushInButton];
		[self->b setBordered:YES];
		[self->b setBezelStyle:NSRoundRectBezelStyle];
		[self->b setTarget:self];
		[self->b setAction:@selector(uiprivOnClicked:)];
		[self->b setTranslatesAutoresizingMaskIntoConstraints:NO];
		[self addSubview:self->b];

		// TODO verify button hugging and compression priorities while resizing columns.
		[self addConstraint:uiprivMkConstraint(self, NSLayoutAttributeLeading,
			NSLayoutRelationEqual,
			self->b, NSLayoutAttributeLeading,
			1, -buttonColumnLeading,
			@"uiTable cell button leading constraint")];
		[self addConstraint:uiprivMkConstraint(self, NSLayoutAttributeTop,
			NSLayoutRelationEqual,
			self->b, NSLayoutAttributeTop,
			1, 0,
			@"uiTable cell button top constraint")];
		[self addConstraint:uiprivMkConstraint(self, NSLayoutAttributeTrailing,
			NSLayoutRelationEqual,
			self->b, NSLayoutAttributeTrailing,
			1, buttonColumnTrailing,
			@"uiTable cell button trailing constraint")];
		[self addConstraint:uiprivMkConstraint(self, NSLayoutAttributeBottom,
			NSLayoutRelationEqual,
			self->b, NSLayoutAttributeBottom,
			1, 0,
			@"uiTable cell button bottom constraint")];
	}
	return self;
}

- (void)dealloc
{
	[self->b release];
	self->b = nil;
	[super dealloc];
}

- (void)uiprivUpdate:(NSInteger)row
{
	uiTableValue *value;
	NSString *str;

	value = uiprivTableModelCellValue(self->m, row, self->modelColumn);
	str = uiprivToNSString(uiTableValueString(value));
	uiFreeTableValue(value);
	[self->b setTitle:str];

	[self->b setEnabled:uiprivTableModelCellEditable(self->m, row, self->editableColumn)];
}

- (IBAction)uiprivOnClicked:(id)sender
{
	NSInteger row;

	row = [self->t->tv rowForView:self->b];
	uiprivTableModelSetCellValue(self->m, row, self->modelColumn, NULL);
}

@end

@interface uiprivButtonTableColumn : uiprivTableColumn {
	uiTable *t;
	uiTableModel *m;
	int modelColumn;
	int editableColumn;
}
- (id)initWithIdentifier:(NSString *)ident table:(uiTable *)table model:(uiTableModel *)model modelColumn:(int)mc editableColumn:(int)ec;
@end

@implementation uiprivButtonTableColumn

- (id)initWithIdentifier:(NSString *)ident table:(uiTable *)table model:(uiTableModel *)model modelColumn:(int)mc editableColumn:(int)ec
{
	self = [super initWithIdentifier:ident];
	if (self) {
		self->t = table;
		self->m = model;
		self->modelColumn = mc;
		self->editableColumn = ec;
	}
	return self;
}

- (uiprivTableCellView *)uiprivMakeCellView
{
	uiprivTableCellView *cv;

	cv = [[[uiprivButtonTableCellView alloc] initWithFrame:NSZeroRect table:self->t model:self->m modelColumn:self->modelColumn editableColumn:self->editableColumn] autorelease];
	[cv setIdentifier:[self identifier]];
	return cv;
}

@end

void uiTableAppendTextColumn(uiTable *t, const char *name, int textModelColumn, int textEditableModelColumn, uiTableTextColumnOptionalParams *textParams)
{
	struct textColumnCreateParams p;
	uiprivTableColumn *col;
	NSString *str;
	NSString *ident;

	memset(&p, 0, sizeof (struct textColumnCreateParams));
	p.t = t;
	p.m = t->m;

	p.makeTextField = YES;
	p.textModelColumn = textModelColumn;
	p.textEditableModelColumn = textEditableModelColumn;
	if (textParams != NULL)
		p.textParams = *textParams;
	else
		p.textParams = uiprivDefaultTextColumnOptionalParams;

	ident = [@([[t->tv tableColumns] count]) stringValue];
	col = [[uiprivTextImageCheckboxTableColumn alloc] initWithIdentifier:ident params:&p];
	str = [NSString stringWithUTF8String:name];
	[col setTitle:str];
	[t->tv addTableColumn:col];
	[col release];
}

void uiTableAppendImageColumn(uiTable *t, const char *name, int imageModelColumn)
{
	struct textColumnCreateParams p;
	uiprivTableColumn *col;
	NSString *str;
	NSString *ident;

	memset(&p, 0, sizeof (struct textColumnCreateParams));
	p.t = t;
	p.m = t->m;

	p.makeImageView = YES;
	p.imageModelColumn = imageModelColumn;

	ident = [@([[t->tv tableColumns] count]) stringValue];
	col = [[uiprivTextImageCheckboxTableColumn alloc] initWithIdentifier:ident params:&p];
	str = [NSString stringWithUTF8String:name];
	[col setTitle:str];
	[t->tv addTableColumn:col];
	[col release];
}

void uiTableAppendImageTextColumn(uiTable *t, const char *name, int imageModelColumn, int textModelColumn, int textEditableModelColumn, uiTableTextColumnOptionalParams *textParams)
{
	struct textColumnCreateParams p;
	uiprivTableColumn *col;
	NSString *str;
	NSString *ident;

	memset(&p, 0, sizeof (struct textColumnCreateParams));
	p.t = t;
	p.m = t->m;

	p.makeTextField = YES;
	p.textModelColumn = textModelColumn;
	p.textEditableModelColumn = textEditableModelColumn;
	if (textParams != NULL)
		p.textParams = *textParams;
	else
		p.textParams = uiprivDefaultTextColumnOptionalParams;

	p.makeImageView = YES;
	p.imageModelColumn = imageModelColumn;

	ident = [@([[t->tv tableColumns] count]) stringValue];
	col = [[uiprivTextImageCheckboxTableColumn alloc] initWithIdentifier:ident params:&p];
	str = [NSString stringWithUTF8String:name];
	[col setTitle:str];
	[t->tv addTableColumn:col];
	[col release];
}

void uiTableAppendCheckboxColumn(uiTable *t, const char *name, int checkboxModelColumn, int checkboxEditableModelColumn)
{
	struct textColumnCreateParams p;
	uiprivTableColumn *col;
	NSString *str;
	NSString *ident;

	memset(&p, 0, sizeof (struct textColumnCreateParams));
	p.t = t;
	p.m = t->m;

	p.makeCheckbox = YES;
	p.checkboxModelColumn = checkboxModelColumn;
	p.checkboxEditableModelColumn = checkboxEditableModelColumn;

	ident = [@([[t->tv tableColumns] count]) stringValue];
	col = [[uiprivTextImageCheckboxTableColumn alloc] initWithIdentifier:ident params:&p];
	str = [NSString stringWithUTF8String:name];
	[col setTitle:str];
	[t->tv addTableColumn:col];
	[col release];
}

void uiTableAppendCheckboxTextColumn(uiTable *t, const char *name, int checkboxModelColumn, int checkboxEditableModelColumn, int textModelColumn, int textEditableModelColumn, uiTableTextColumnOptionalParams *textParams)
{
	struct textColumnCreateParams p;
	uiprivTableColumn *col;
	NSString *str;
	NSString *ident;

	memset(&p, 0, sizeof (struct textColumnCreateParams));
	p.t = t;
	p.m = t->m;

	p.makeTextField = YES;
	p.textModelColumn = textModelColumn;
	p.textEditableModelColumn = textEditableModelColumn;
	if (textParams != NULL)
		p.textParams = *textParams;
	else
		p.textParams = uiprivDefaultTextColumnOptionalParams;

	p.makeCheckbox = YES;
	p.checkboxModelColumn = checkboxModelColumn;
	p.checkboxEditableModelColumn = checkboxEditableModelColumn;

	ident = [@([[t->tv tableColumns] count]) stringValue];
	col = [[uiprivTextImageCheckboxTableColumn alloc] initWithIdentifier:ident params:&p];
	str = [NSString stringWithUTF8String:name];
	[col setTitle:str];
	[t->tv addTableColumn:col];
	[col release];
}

void uiTableAppendProgressBarColumn(uiTable *t, const char *name, int progressModelColumn)
{
	uiprivTableColumn *col;
	NSString *str;
	NSString *ident;

	ident = [@([[t->tv tableColumns] count]) stringValue];
	col = [[uiprivProgressBarTableColumn alloc] initWithIdentifier:ident model:t->m modelColumn:progressModelColumn];
	str = [NSString stringWithUTF8String:name];
	[col setTitle:str];
	[t->tv addTableColumn:col];
	[col release];
}

void uiTableAppendButtonColumn(uiTable *t, const char *name, int buttonModelColumn, int buttonClickableModelColumn)
{
	uiprivTableColumn *col;
	NSString *str;
	NSString *ident;

	ident = [@([[t->tv tableColumns] count]) stringValue];
	col = [[uiprivButtonTableColumn alloc] initWithIdentifier:ident table:t model:t->m modelColumn:buttonModelColumn editableColumn:buttonClickableModelColumn];
	str = [NSString stringWithUTF8String:name];
	[col setTitle:str];
	[t->tv addTableColumn:col];
	[col release];
}
