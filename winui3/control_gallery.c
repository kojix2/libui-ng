#include <stdio.h>
#include <time.h>
#define UNICODE
#include <windows.h>
#include "gallery_resources.h"

struct galleryArea {
	uiAreaHandler handler;
	uiAttributedString *text;
	uiFontDescriptor font;
};

struct gallery {
	uiWindow *window;
	uiWindow *preferences;
	uiMenuItem *shouldQuit;
	uiTab *tabs;
	uiEntry *entry;
	uiEntry *search;
	uiEntry *password;
	uiToolbarItem *pinnedItem;
	int pinned;
	uiCheckbox *showError;
	uiLabel *entryPreview;
	uiLabel *searchPreview;
	uiLabel *status;
	uiSpinbox *spinbox;
	uiSlider *slider;
	uiProgressBar *progress;
	uiTableModel *tableModel;
	struct galleryArea area;
};

static const struct tableRow {
	const char *item;
	const char *category;
	int value;
	double red, green, blue;
} tableRows[] = {
	{"Alpha", "Group A", 72, 0.93, 0.95, 0.98},
	{"Beta",  "Group B", 48, 0.97, 0.95, 0.92},
	{"Gamma", "Group A", 88, 0.93, 0.97, 0.94},
	{"Delta", "Group C", 24, 0.95, 0.95, 0.96},
};

static const void *galleryResource(int id, size_t *length)
{
	HMODULE executable = GetModuleHandleW(NULL);
	HRSRC resource = FindResourceW(executable, MAKEINTRESOURCEW(id), RT_RCDATA);
	HGLOBAL loaded;

	*length = 0;
	if (resource == NULL)
		return NULL;
	loaded = LoadResource(executable, resource);
	if (loaded == NULL)
		return NULL;
	*length = SizeofResource(executable, resource);
	return LockResource(loaded);
}

static void appendLabel(uiBox *box, const char *text)
{
	uiBoxAppend(box, uiControl(uiNewLabel(text)), 0);
}

static uiGroup *makeGroup(const char *title, uiControl *child)
{
	uiGroup *group = uiNewGroup(title);

	uiGroupSetMargined(group, 1);
	uiGroupSetChild(group, child);
	return group;
}

static void updatePreview(struct gallery *gallery)
{
	if (gallery->pinned)
		return;

	char *entryText = uiEntryText(gallery->entry);
	char *searchText = uiEntryText(gallery->search);
	uiLabelSetText(gallery->entryPreview, *entryText != '\0' ? entryText : "(empty)");
	uiLabelSetText(gallery->searchPreview, *searchText != '\0' ? searchText : "(empty)");
	uiFreeText(entryText);
	uiFreeText(searchText);
}

static void onEntryChanged(uiEntry *entry, void *data)
{
	updatePreview((struct gallery *) data);
}

static void onPinned(uiToolbarItem *item, void *data)
{
	struct gallery *gallery = (struct gallery *) data;
	const int checked = uiToolbarItemChecked(item);

	gallery->pinned = checked;
	updatePreview(gallery);
	uiLabelSetText(gallery->status, checked ?
		"Preview pinned" : "Preview follows the input");
}

static void onNew(uiToolbarItem *item, void *data)
{
	struct gallery *gallery = (struct gallery *) data;

	uiEntrySetText(gallery->entry, "");
	uiEntrySetText(gallery->search, "");
	uiEntrySetText(gallery->password, "");
	gallery->pinned = 0;
	uiToolbarItemSetChecked(gallery->pinnedItem, 0);
	uiCheckboxSetChecked(gallery->showError, 0);
	uiTabSetSelected(gallery->tabs, 0);
	updatePreview(gallery);
	uiLabelSetText(gallery->status, "Ready for new input");
}

static void onHelp(uiToolbarItem *item, void *data)
{
	struct gallery *gallery = (struct gallery *) data;

	uiTabSetSelected(gallery->tabs, 2);
	uiMsgBox(gallery->window, "Help", "This is the toolbar control.");
}

static void onBasicButton(uiButton *button, void *data)
{
	struct gallery *gallery = (struct gallery *) data;

	if (uiCheckboxChecked(gallery->showError)) {
		uiLabelSetText(gallery->status, "Error: You clicked the button");
		uiMsgBoxError(gallery->window, "Error", "You clicked the button");
	} else {
		uiLabelSetText(gallery->status, "Information: You clicked the button");
		uiMsgBox(gallery->window, "Information", "You clicked the button");
	}
}

static void reportPath(uiWindow *window, const char *title, char *path)
{
	if (path == NULL)
		return;
	uiMsgBox(window, title, path);
	uiFreeText(path);
}

static void onOpen(uiMenuItem *item, uiWindow *window, void *data)
{
	reportPath(window, "File selected", uiOpenFile(window));
}

static void onSave(uiMenuItem *item, uiWindow *window, void *data)
{
	reportPath(window, "Save location", uiSaveFile(window));
}

static void onOpenButton(uiToolbarItem *item, void *data)
{
	struct gallery *gallery = (struct gallery *) data;

	onOpen(NULL, gallery->window, NULL);
}

static uiToolbar *makeToolbar(struct gallery *gallery)
{
	enum { icon16 = 16, icon32 = 32, pixelBytes = 4, iconCount = 4 };
	const size_t bytes16 = icon16 * icon16 * pixelBytes;
	const size_t iconBytes = bytes16 + icon32 * icon32 * pixelBytes;
	size_t length;
	const unsigned char *pixels = galleryResource(LIBUI_WINUI3_GALLERY_TOOLBAR_ICONS, &length);
	uiImage *icons[iconCount] = {0};

	if (pixels != NULL && length == iconCount * iconBytes) {
		for (int i = 0; i < iconCount; ++i) {
			const unsigned char *icon = pixels + i * iconBytes;

			icons[i] = uiNewImage(icon16, icon16);
			uiImageAppend(icons[i], (void *) icon, icon16, icon16, icon16 * pixelBytes);
			uiImageAppend(icons[i], (void *) (icon + bytes16), icon32, icon32, icon32 * pixelBytes);
		}
	}
	uiToolbar *toolbar = uiNewToolbar();
	uiToolbarItem *newItem = uiToolbarAppendButton(toolbar, "New", icons[0]);
	uiToolbarItem *openItem = uiToolbarAppendButton(toolbar, "Open", icons[1]);
	uiToolbarAppendSeparator(toolbar);
	gallery->pinnedItem = uiToolbarAppendToggleButton(toolbar, "Pinned", icons[2]);
	uiToolbarAppendSeparator(toolbar);
	uiToolbarItem *helpItem = uiToolbarAppendButton(toolbar, "Help", icons[3]);
	uiToolbarItemSetTooltip(newItem, "New document");
	uiToolbarItemSetTooltip(openItem, "Open document");
	uiToolbarItemSetTooltip(gallery->pinnedItem, "Pin document");
	uiToolbarItemSetTooltip(helpItem, "Show help");
	uiToolbarItemOnClicked(newItem, onNew, gallery);
	uiToolbarItemOnClicked(openItem, onOpenButton, gallery);
	uiToolbarItemOnClicked(gallery->pinnedItem, onPinned, gallery);
	uiToolbarItemOnClicked(helpItem, onHelp, gallery);
	for (int i = 0; i < iconCount; ++i)
		if (icons[i] != NULL)
			uiFreeImage(icons[i]);
	return toolbar;
}

static void onDateTimeChanged(uiDateTimePicker *picker, void *data)
{
	struct gallery *gallery = (struct gallery *) data;
	struct tm selected;
	char text[48];

	uiDateTimePickerTime(picker, &selected);
	if (strftime(text, sizeof text, "Selected %Y-%m-%d %H:%M:%S", &selected) != 0)
		uiLabelSetText(gallery->status, text);
}

static void onFontChanged(uiFontButton *button, void *data)
{
	struct gallery *gallery = (struct gallery *) data;
	uiFontDescriptor font;
	char text[256];

	uiFontButtonFont(button, &font);
	snprintf(text, sizeof text, "Font: %s %g pt (weight %d, italic %d, stretch %d)",
		font.Family, font.Size, font.Weight, font.Italic, font.Stretch);
	uiLabelSetText(gallery->status, text);
	uiFreeFontButtonFont(&font);
}

static void onColorChanged(uiColorButton *button, void *data)
{
	struct gallery *gallery = (struct gallery *) data;
	double r, g, b, a;
	char text[64];

	uiColorButtonColor(button, &r, &g, &b, &a);
	snprintf(text, sizeof text, "RGBA %.2f, %.2f, %.2f, %.2f", r, g, b, a);
	uiLabelSetText(gallery->status, text);
}

static uiForm *makePickerForm(struct gallery *gallery)
{
	uiForm *form = uiNewForm();
	uiDateTimePicker *date = uiNewDatePicker();
	uiDateTimePicker *time = uiNewTimePicker();
	uiDateTimePicker *both = uiNewDateTimePicker();
	uiFontButton *font = uiNewFontButton();
	uiColorButton *color = uiNewColorButton();

	uiFormSetPadded(form, 1);
	uiDateTimePickerOnChanged(date, onDateTimeChanged, gallery);
	uiDateTimePickerOnChanged(time, onDateTimeChanged, gallery);
	uiDateTimePickerOnChanged(both, onDateTimeChanged, gallery);
	uiFormAppend(form, "Date", uiControl(date), 0);
	uiFormAppend(form, "Time", uiControl(time), 0);
	uiFormAppend(form, "Date and time", uiControl(both), 0);
	uiFontButtonOnChanged(font, onFontChanged, gallery);
	uiFormAppend(form, "Font", uiControl(font), 0);
	uiColorButtonOnChanged(color, onColorChanged, gallery);
	uiFormAppend(form, "Color", uiControl(color), 0);
	return form;
}

static uiGroup *makeBasicControls(struct gallery *gallery)
{
	uiBox *column = uiNewVerticalBox();
	uiForm *form = uiNewForm();
	uiButton *button = uiNewButton("Button");
	uiBox *fontSizes = uiNewHorizontalBox();

	uiBoxSetPadded(column, 1);
	uiBoxSetPadded(fontSizes, 1);
	uiFormSetPadded(form, 1);
	gallery->showError = uiNewCheckbox("Show error dialog");
	gallery->entry = uiNewEntry();
	gallery->search = uiNewSearchEntry();
	gallery->password = uiNewPasswordEntry();
	uiEntrySetText(gallery->entry, "Sample text");
	uiEntrySetText(gallery->search, "Search text");
	uiEntryOnChanged(gallery->entry, onEntryChanged, gallery);
	uiEntryOnChanged(gallery->search, onEntryChanged, gallery);
	uiButtonOnClicked(button, onBasicButton, gallery);

	uiBoxAppend(column, uiControl(button), 0);
	uiBoxAppend(column, uiControl(gallery->showError), 0);
	for (int size = 8; size <= 16; size += 4) {
		char caption[20];
		snprintf(caption, sizeof caption, "Label %dpt", size);
		uiLabel *label = uiNewLabel(caption);
		uiLabelSetFontSize(label, size);
		uiBoxAppend(fontSizes, uiControl(label), 0);
	}
	uiBoxAppend(column, uiControl(fontSizes), 0);
	uiBoxAppend(column, uiControl(uiNewHorizontalSeparator()), 0);
	uiBoxAppend(column, uiControl(makePickerForm(gallery)), 0);
	uiBoxAppend(column, uiControl(uiNewHorizontalSeparator()), 0);
	uiFormAppend(form, "Entry", uiControl(gallery->entry), 0);
	uiFormAppend(form, "Search", uiControl(gallery->search), 0);
	uiFormAppend(form, "Password", uiControl(gallery->password), 0);
	uiBoxAppend(column, uiControl(form), 0);
	return makeGroup("Basic Controls", uiControl(column));
}

static uiBox *makePreview(struct gallery *gallery)
{
	uiBox *row = uiNewHorizontalBox();
	uiBox *inputs = uiNewHorizontalBox();

	uiBoxSetPadded(row, 1);
	uiBoxSetPadded(inputs, 1);
	gallery->entryPreview = uiNewLabel("");
	gallery->searchPreview = uiNewLabel("");
	gallery->status = uiNewLabel("Preview follows the input");

	appendLabel(inputs, "Entry preview");
	uiBoxAppend(inputs, uiControl(gallery->entryPreview), 1);
	appendLabel(inputs, "Search preview");
	uiBoxAppend(inputs, uiControl(gallery->searchPreview), 1);
	uiBoxAppend(row, uiControl(inputs), 1);
	uiBoxAppend(row, uiControl(gallery->status), 1);
	updatePreview(gallery);
	return row;
}

static uiDrawPath *areaCircle(double x, double y, double radius)
{
	uiDrawPath *path = uiDrawNewPath(uiDrawFillModeWinding);

	uiDrawPathNewFigureWithArc(path, x, y, radius, 0, 2 * uiPi, 0);
	uiDrawPathCloseFigure(path);
	uiDrawPathEnd(path);
	return path;
}

static void drawDroplet(uiAreaDrawParams *params)
{
	const double x = params->AreaWidth * 0.18;
	const double y = params->AreaHeight * 0.50;
	const double size = params->AreaWidth < params->AreaHeight ? params->AreaWidth : params->AreaHeight;
	const double radius = size * 0.15;
	const double glassRed = 0.30 + 0.70 * 0.258 / 0.832;
	const double glassGreen = 0.30 + 0.70 * 0.314 / 0.832;
	const struct {
		double x, y, scale;
		double r, g, b, a;
	} layers[] = {
		{ 0.08,  0.11, 1.04, 0.258 * 0.55, 0.314 * 0.55, 0.832 * 0.55, 0.16},
		{ 0.00,  0.00, 1.00, glassRed, glassGreen, 1.0, 0.16},
		{-0.07, -0.09, 0.78, glassRed, glassGreen, 1.0, 0.06},
		{ 0.27,  0.30, 0.30, glassRed, glassGreen, 1.0, 0.18},
		{-0.29, -0.31, 0.16, 1.0, 1.0, 1.0, 0.78},
		{-0.18, -0.20, 0.05, 1.0, 1.0, 1.0, 0.94},
	};

	for (size_t n = 0; n < sizeof layers / sizeof layers[0]; n++) {
		uiDrawBrush fill = {0};
		uiDrawPath *path = areaCircle(x + radius * layers[n].x, y + radius * layers[n].y,
			radius * layers[n].scale);

		fill.Type = uiDrawBrushTypeSolid;
		fill.R = layers[n].r;
		fill.G = layers[n].g;
		fill.B = layers[n].b;
		fill.A = layers[n].a;
		uiDrawFill(params->Context, path, &fill);
		uiDrawFreePath(path);
	}

	uiDrawBrush rim = {uiDrawBrushTypeSolid, glassRed, glassGreen, 1.0, 0.55};
	uiDrawStrokeParams stroke = {uiDrawLineCapFlat, uiDrawLineJoinRound, 1.1, uiDrawDefaultMiterLimit};
	uiDrawPath *outline = areaCircle(x, y, radius);
	uiDrawStroke(params->Context, outline, &rim, &stroke);
	uiDrawFreePath(outline);
}

static void drawGalleryArea(uiAreaHandler *handler, uiArea *area, uiAreaDrawParams *params)
{
	struct galleryArea *galleryArea = (struct galleryArea *) handler;
	uiDrawBrushGradientStop stops[] = {
		{0.0, 0.15, 0.35, 0.85, 1},
		{0.5, 0.45, 0.25, 0.80, 1},
		{1.0, 0.95, 0.35, 0.45, 1},
	};
	uiDrawBrush background = {0};
	uiDrawPath *rectangle = uiDrawNewPath(uiDrawFillModeWinding);
	uiDrawTextLayoutParams text = {
		galleryArea->text, &galleryArea->font, params->AreaWidth * 0.74, uiDrawTextAlignCenter,
	};
	uiDrawTextLayout *layout;
	double textWidth, textHeight;

	background.Type = uiDrawBrushTypeLinearGradient;
	background.X1 = params->AreaWidth;
	background.Y1 = params->AreaHeight;
	background.Stops = stops;
	background.NumStops = sizeof stops / sizeof stops[0];
	uiDrawPathAddRectangle(rectangle, 0, 0, params->AreaWidth, params->AreaHeight);
	uiDrawPathEnd(rectangle);
	uiDrawFill(params->Context, rectangle, &background);
	uiDrawFreePath(rectangle);
	drawDroplet(params);

	layout = uiDrawNewTextLayout(&text);
	uiDrawTextLayoutExtents(layout, &textWidth, &textHeight);
	uiDrawText(params->Context, layout, params->AreaWidth * 0.26, (params->AreaHeight - textHeight) / 2);
	uiDrawFreeTextLayout(layout);
}

static uiGroup *makeArea(struct gallery *gallery)
{
	struct galleryArea *area = &gallery->area;

	area->handler.Draw = drawGalleryArea;
	area->text = uiNewAttributedString("Hello World");
	uiAttributedStringSetAttribute(area->text, uiNewColorAttribute(1, 1, 1, 1), 0,
		uiAttributedStringLen(area->text));
	uiLoadControlFont(&area->font);
	area->font.Size = 18;
	area->font.Weight = uiTextWeightBold;
	return makeGroup("Area", uiControl(uiNewArea(&area->handler)));
}

static uiGroup *makeImageView(void)
{
	size_t length;
	const void *pixels = galleryResource(LIBUI_WINUI3_GALLERY_CRYS, &length);
	uiImage *image = uiprivWinUIGalleryLoadPNG(pixels, length);

	if (image == NULL)
		return makeGroup("ImageView", uiControl(uiNewLabel("Image unavailable")));
	uiImageView *view = uiNewImageView();
	uiImageViewSetImage(view, image);
	uiImageViewSetContentMode(view, uiImageViewContentFit);
	uiprivWinUIGallerySetImageDescription(view, "Crys, the Crystal mascot");
	uiFreeImage(image);
	return makeGroup("ImageView", uiControl(view));
}

static uiBox *makeTabPage(const char *heading, const char *initialText, double size)
{
	uiBox *column = uiNewVerticalBox();
	uiMultilineEntry *entry = uiNewMultilineEntry();

	uiBoxSetPadded(column, 1);
	uiMultilineEntrySetText(entry, initialText);
	if (size > 0)
		uiMultilineEntrySetFontSize(entry, size);
	appendLabel(column, heading);
	uiBoxAppend(column, uiControl(entry), 1);
	return column;
}

static uiGroup *makeTabs(struct gallery *gallery)
{
	gallery->tabs = uiNewTab();
	uiTabAppend(gallery->tabs, "Page 1", uiControl(makeTabPage("Text", "Please enter your feelings", 0)));
	uiTabAppend(gallery->tabs, "Page 2", uiControl(makeTabPage("Notes", "", 16)));
	uiTabAppend(gallery->tabs, "Page 3", uiControl(makeTabPage("Help",
		"Edit Entry or Search to update the preview.\nPinned keeps the current preview in place.", 24)));
	for (int i = 0; i < uiTabNumPages(gallery->tabs); i++)
		uiTabSetMargined(gallery->tabs, i, 1);

	return makeGroup("Tabs", uiControl(gallery->tabs));
}

static void updateNumbers(struct gallery *gallery, int value)
{
	char status[40];

	uiSpinboxSetValue(gallery->spinbox, value);
	uiSliderSetValue(gallery->slider, value);
	uiProgressBarSetValue(gallery->progress, value);
	snprintf(status, sizeof status, "Progress: %d%%", value);
	uiLabelSetText(gallery->status, status);
}

static void onSpinboxChanged(uiSpinbox *spinbox, void *data)
{
	updateNumbers((struct gallery *) data, uiSpinboxValue(spinbox));
}

static void onSliderChanged(uiSlider *slider, void *data)
{
	updateNumbers((struct gallery *) data, uiSliderValue(slider));
}

static uiGroup *makeNumbers(struct gallery *gallery)
{
	uiForm *form = uiNewForm();

	uiFormSetPadded(form, 1);
	gallery->spinbox = uiNewSpinbox(0, 100);
	gallery->slider = uiNewSlider(0, 100);
	gallery->progress = uiNewProgressBar();
	uiSpinboxSetValue(gallery->spinbox, 42);
	uiSliderSetValue(gallery->slider, 42);
	uiProgressBarSetValue(gallery->progress, 42);
	uiSpinboxOnChanged(gallery->spinbox, onSpinboxChanged, gallery);
	uiSliderOnChanged(gallery->slider, onSliderChanged, gallery);
	uiFormAppend(form, "Spinbox", uiControl(gallery->spinbox), 0);
	uiFormAppend(form, "Slider", uiControl(gallery->slider), 0);
	uiFormAppend(form, "Progress", uiControl(gallery->progress), 0);
	return makeGroup("Numbers", uiControl(form));
}

static void onListSelection(uiCombobox *combo, void *data)
{
	struct gallery *gallery = (struct gallery *) data;
	char status[48];

	snprintf(status, sizeof status, "Combobox selected: %d", uiComboboxSelected(combo) + 1);
	uiLabelSetText(gallery->status, status);
}

static void onListText(uiEditableCombobox *combo, void *data)
{
	struct gallery *gallery = (struct gallery *) data;
	char *text = uiEditableComboboxText(combo);

	uiLabelSetText(gallery->status, text);
	uiFreeText(text);
}

static void onRadioSelection(uiRadioButtons *radio, void *data)
{
	struct gallery *gallery = (struct gallery *) data;
	char status[48];

	snprintf(status, sizeof status, "Radio selected: %d", uiRadioButtonsSelected(radio) + 1);
	uiLabelSetText(gallery->status, status);
}

static uiGroup *makeLists(struct gallery *gallery)
{
	uiBox *column = uiNewVerticalBox();
	uiCombobox *combo = uiNewCombobox();
	uiEditableCombobox *editable = uiNewEditableCombobox();
	uiRadioButtons *radio = uiNewRadioButtons();

	uiBoxSetPadded(column, 1);
	for (int i = 1; i <= 3; i++) {
		char text[48];

		snprintf(text, sizeof text, "Combobox Item %d", i);
		uiComboboxAppend(combo, text);
		snprintf(text, sizeof text, "Editable Item %d", i);
		uiEditableComboboxAppend(editable, text);
		snprintf(text, sizeof text, "Radio Button %d", i);
		uiRadioButtonsAppend(radio, text);
	}
	uiComboboxSetSelected(combo, 0);
	uiEditableComboboxSetText(editable, "Editable Item 1");
	uiRadioButtonsSetSelected(radio, 0);
	uiComboboxOnSelected(combo, onListSelection, gallery);
	uiEditableComboboxOnChanged(editable, onListText, gallery);
	uiRadioButtonsOnSelected(radio, onRadioSelection, gallery);
	uiBoxAppend(column, uiControl(combo), 0);
	uiBoxAppend(column, uiControl(editable), 0);
	uiBoxAppend(column, uiControl(radio), 0);
	return makeGroup("Lists", uiControl(column));
}

static int tableNumColumns(uiTableModelHandler *handler, uiTableModel *model)
{
	return 4;
}

static uiTableValueType tableColumnType(uiTableModelHandler *handler, uiTableModel *model, int column)
{
	static const uiTableValueType types[] = {
		uiTableValueTypeString, uiTableValueTypeString, uiTableValueTypeInt, uiTableValueTypeColor,
	};
	return types[column];
}

static int tableNumRows(uiTableModelHandler *handler, uiTableModel *model)
{
	return sizeof tableRows / sizeof tableRows[0];
}

static uiTableValue *tableCellValue(uiTableModelHandler *handler, uiTableModel *model, int row, int column)
{
	const struct tableRow *entry = &tableRows[row];

	switch (column) {
	case 0: return uiNewTableValueString(entry->item);
	case 1: return uiNewTableValueString(entry->category);
	case 2: return uiNewTableValueInt(entry->value);
	case 3: return uiNewTableValueColor(entry->red, entry->green, entry->blue, 1);
	}
	return NULL;
}

static void tableSetCellValue(uiTableModelHandler *handler, uiTableModel *model, int row, int column,
	const uiTableValue *value)
{
}

static void onTableSelection(uiTable *table, void *data)
{
	struct gallery *gallery = (struct gallery *) data;
	uiTableSelection *selection = uiTableGetSelection(table);
	char status[48];

	if (selection->NumRows == 0)
		uiLabelSetText(gallery->status, "No row selected");
	else {
		const struct tableRow *row = &tableRows[selection->Rows[0]];
		snprintf(status, sizeof status, "Selected %s (%d%%)", row->item, row->value);
		uiLabelSetText(gallery->status, status);
	}
	uiFreeTableSelection(selection);
}

static uiGroup *makeTable(struct gallery *gallery)
{
	static uiTableModelHandler handler = {
		tableNumColumns, tableColumnType, tableNumRows, tableCellValue, tableSetCellValue,
	};
	uiTableParams params = {0};
	uiTable *table;

	gallery->tableModel = uiNewTableModel(&handler);
	params.Model = gallery->tableModel;
	params.RowBackgroundColorModelColumn = 3;
	table = uiNewTable(&params);
	uiTableAppendTextColumn(table, "Item", 0, uiTableModelColumnNeverEditable, NULL);
	uiTableAppendTextColumn(table, "Category", 1, uiTableModelColumnNeverEditable, NULL);
	uiTableAppendProgressBarColumn(table, "Value", 2);
	uiTableHeaderSetVisible(table, 1);
	uiTableSetSelectionMode(table, uiTableSelectionModeZeroOrOne);
	uiTableOnSelectionChanged(table, onTableSelection, gallery);
	return makeGroup("Table", uiControl(table));
}

static uiBox *makeContent(struct gallery *gallery)
{
	uiBox *root = uiNewVerticalBox();
	uiBox *columns = uiNewHorizontalBox();
	uiBox *middle = uiNewVerticalBox();
	uiBox *right = uiNewVerticalBox();

	uiBoxSetPadded(root, 1);
	uiBoxSetPadded(columns, 1);
	uiBoxSetPadded(middle, 1);
	uiBoxSetPadded(right, 1);
	uiBoxAppend(columns, uiControl(makeBasicControls(gallery)), 1);
	uiBoxAppend(middle, uiControl(makeArea(gallery)), 1);
	uiBoxAppend(middle, uiControl(makeImageView()), 1);
	uiBoxAppend(middle, uiControl(makeTable(gallery)), 1);
	uiBoxAppend(columns, uiControl(middle), 1);
	uiBoxAppend(right, uiControl(makeNumbers(gallery)), 0);
	uiBoxAppend(right, uiControl(makeLists(gallery)), 0);
	uiBoxAppend(right, uiControl(makeTabs(gallery)), 1);
	uiBoxAppend(columns, uiControl(right), 1);
	uiBoxAppend(root, uiControl(columns), 1);
	uiBoxAppend(root, uiControl(makePreview(gallery)), 0);
	return root;
}

static void closePreferences(struct gallery *gallery)
{
	if (gallery->preferences == NULL)
		return;
	uiControlDestroy(uiControl(gallery->preferences));
	gallery->preferences = NULL;
}

static int onPreferencesClosing(uiWindow *window, void *data)
{
	struct gallery *gallery = (struct gallery *) data;

	gallery->preferences = NULL;
	return 1;
}

static void onPreferencesSaved(uiButton *button, void *data)
{
	uiLabelSetText((uiLabel *) data, "Preferences saved");
}

static uiBox *makePreferencesContent(void)
{
	uiBox *column = uiNewVerticalBox();
	uiForm *form = uiNewForm();
	uiGrid *checks = uiNewGrid();
	uiLabel *label = uiNewLabel("Preferences");
	uiButton *ok = uiNewButton("OK");

	uiBoxSetPadded(column, 1);
	uiFormSetPadded(form, 1);
	uiBoxAppend(column, uiControl(label), 0);
	uiFormAppend(form, "Name", uiControl(uiNewEntry()), 0);
	uiFormAppend(form, "Mail", uiControl(uiNewEntry()), 0);
	uiFormAppend(form, "Password", uiControl(uiNewPasswordEntry()), 0);
	uiBoxAppend(column, uiControl(form), 0);
	uiGridSetPadded(checks, 1);
	for (int i = 0; i < 6; ++i) {
		char text[16];

		snprintf(text, sizeof text, "Check %d", i + 1);
		uiGridAppend(checks, uiControl(uiNewCheckbox(text)), i % 2, i / 2,
			1, 1, 1, uiAlignFill, 0, uiAlignFill);
	}
	uiBoxAppend(column, uiControl(checks), 0);
	uiButtonOnClicked(ok, onPreferencesSaved, label);
	uiBoxAppend(column, uiControl(ok), 0);
	return column;
}

static void onPreferences(uiMenuItem *item, uiWindow *window, void *data)
{
	struct gallery *gallery = (struct gallery *) data;

	if (gallery->preferences == NULL) {
		RECT ownerRect, preferencesRect;

		gallery->preferences = uiNewWindow("Preferences", 340, 390, 0);
		uiWindowSetMargined(gallery->preferences, 1);
		uiWindowOnClosing(gallery->preferences, onPreferencesClosing, gallery);
		uiWindowSetChild(gallery->preferences, uiControl(makePreferencesContent()));
		if (GetWindowRect((HWND) uiControlHandle(uiControl(window)), &ownerRect) &&
			GetWindowRect((HWND) uiControlHandle(uiControl(gallery->preferences)), &preferencesRect)) {
			uiWindowSetPosition(gallery->preferences,
				(ownerRect.left + ownerRect.right - (preferencesRect.right - preferencesRect.left)) / 2,
				(ownerRect.top + ownerRect.bottom - (preferencesRect.bottom - preferencesRect.top)) / 2);
		}
	}
	uiControlShow(uiControl(gallery->preferences));
}

static void onCheckItem(uiMenuItem *item, uiWindow *window, void *data)
{
	struct gallery *gallery = (struct gallery *) data;

	uiLabelSetText(gallery->status, uiMenuItemChecked(item) ? "Menu item checked" : "Menu item unchecked");
}

static void onGalleryHelp(uiMenuItem *item, uiWindow *window, void *data)
{
	uiMsgBox(window, "Help", "This is the control gallery example.");
}

static void onAbout(uiMenuItem *item, uiWindow *window, void *data)
{
	uiMsgBox(window, "About", "libui-ng Control Gallery");
}

static int onShouldQuit(void *data)
{
	struct gallery *gallery = (struct gallery *) data;

	if (!uiMenuItemChecked(gallery->shouldQuit)) {
		uiMsgBox(gallery->window, "Warning", "Please check \"Should Quit\"");
		return 0;
	}
	return 1;
}

static void setupMenus(struct gallery *gallery)
{
	uiMenu *file = uiNewMenu("File");
	uiMenu *edit = uiNewMenu("Edit");
	uiMenu *help = uiNewMenu("Help");
	uiMenuItem *open = uiMenuAppendItem(file, "Open");
	uiMenuItem *save = uiMenuAppendItem(file, "Save");
	uiMenuItem *checkable = uiMenuAppendCheckItem(edit, "Checkable Item");
	uiMenuItem *helpItem = uiMenuAppendItem(help, "Help");

	uiMenuItemSetShortcut(open, 'O', uiModifierPrimary);
	uiMenuItemSetShortcut(save, 'S', uiModifierPrimary);
	uiMenuItemSetShortcut(checkable, 'C', uiModifierPrimary | uiModifierShift);
	uiMenuItemSetShortcut(helpItem, uiExtKeyF1, 0);
	uiMenuItemOnClicked(open, onOpen, gallery);
	uiMenuItemOnClicked(save, onSave, gallery);
	uiMenuAppendSeparator(file);
	gallery->shouldQuit = uiMenuAppendCheckItem(file, "Should Quit");
	uiMenuItemSetChecked(gallery->shouldQuit, 1);
	uiMenuAppendQuitItem(file);
	uiOnShouldQuit(onShouldQuit, gallery);
	uiMenuItemOnClicked(uiMenuAppendPreferencesItem(file), onPreferences, gallery);

	uiMenuItemOnClicked(checkable, onCheckItem, gallery);
	uiMenuAppendSeparator(edit);
	uiMenuItemDisable(uiMenuAppendItem(edit, "Disabled Item"));

	uiMenuItemOnClicked(helpItem, onGalleryHelp, gallery);
	uiMenuItemOnClicked(uiMenuAppendAboutItem(help), onAbout, gallery);
}

static int onClosing(uiWindow *window, void *data)
{
	uiQuit();
	return 0; /* main() owns the window. */
}

int main(void)
{
	uiInitOptions options = {0};
	const char *error;
	struct gallery gallery = {0};

	options.Size = sizeof options;
	error = uiInit(&options);
	if (error != NULL) {
		fprintf(stderr, "%s\n", error);
		uiFreeInitError(error);
		return 1;
	}

	setupMenus(&gallery);
	gallery.window = uiNewWindow("Control Gallery", 900, 600, 1);
	uiToolbar *toolbar = makeToolbar(&gallery);
	uiWindowSetToolbar(gallery.window, toolbar);
	uiWindowSetMargined(gallery.window, 1);
	uiWindowSetChild(gallery.window, uiControl(makeContent(&gallery)));
	uiWindowOnClosing(gallery.window, onClosing, NULL);
	uiControlShow(uiControl(gallery.window));

	uiMain();
	closePreferences(&gallery);
	uiControlDestroy(uiControl(gallery.window));
	uiFreeToolbar(toolbar);
	uiFreeTableModel(gallery.tableModel);
	uiFreeAttributedString(gallery.area.text);
	uiFreeFontDescriptor(&gallery.area.font);
	uiUninit();
	return 0;
}
