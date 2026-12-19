#include <stdio.h>
#include <string.h>
#include <time.h>
#include "../ui.h"
#include "gallery_resources.h"

#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			fprintf(stderr, "winui3 controls:%d: %s\n", __LINE__, #condition); \
			return 1; \
		} \
	} while (0)

static int textEquals(char *actual, const char *expected)
{
	const int equal = strcmp(actual, expected) == 0;

	uiFreeText(actual);
	return equal;
}

static void entryChanged(uiEntry *entry, void *data)
{
	++*(int *) data;
}

static void checkboxToggled(uiCheckbox *checkbox, void *data)
{
	++*(int *) data;
}

static void tabSelected(uiTab *tab, void *data)
{
	++*(int *) data;
}

static void multilineChanged(uiMultilineEntry *entry, void *data)
{
	++*(int *) data;
}

static int testGroupedForm(void)
{
	uiGroup *group = uiNewGroup("First title");
	uiForm *form = uiNewForm();
	uiMultilineEntry *entry = uiNewMultilineEntry();
	uiMultilineEntry *plain = uiNewNonWrappingMultilineEntry();
	uiSeparator *separator = uiNewHorizontalSeparator();
	int changes = 0;

	uiGroupSetTitle(group, "Inputs");
	CHECK(textEquals(uiGroupTitle(group), "Inputs"));
	uiGroupSetMargined(group, 1);
	CHECK(uiGroupMargined(group));
	uiGroupSetChild(group, uiControl(form));
	CHECK(uiControlParent(uiControl(form)) == uiControl(group));
	uiFormSetPadded(form, 1);
	CHECK(uiFormPadded(form));

	uiMultilineEntryOnChanged(entry, multilineChanged, &changes);
	uiMultilineEntrySetText(entry, "line 1\nline 2\r\nline 3");
	uiMultilineEntryAppend(entry, "\nlast");
	CHECK(textEquals(uiMultilineEntryText(entry), "line 1\nline 2\nline 3\nlast"));
	uiMultilineEntrySetReadOnly(entry, 1);
	CHECK(uiMultilineEntryReadOnly(entry));
	uiMultilineEntrySetText(plain, "nonwrapping");
	CHECK(textEquals(uiMultilineEntryText(plain), "nonwrapping"));

	uiFormAppend(form, "Multiline", uiControl(entry), 1);
	uiFormAppend(form, "", uiControl(separator), 0);
	uiFormAppend(form, "Nonwrapping", uiControl(plain), 0);
	CHECK(uiFormNumChildren(form) == 3);
	uiFormDelete(form, 0);
	CHECK(uiControlParent(uiControl(entry)) == NULL);
	uiFormAppend(form, "Reattached", uiControl(entry), 1);
	uiControlHide(uiControl(plain));
	CHECK(!uiControlVisible(uiControl(plain)));
	uiControlShow(uiControl(plain));
	uiControlDisable(uiControl(group));
	CHECK(!uiControlEnabledToUser(uiControl(entry)));
	uiControlEnable(uiControl(group));
	CHECK(uiControlEnabledToUser(uiControl(entry)));
	CHECK(changes == 0);
	uiControlDestroy(uiControl(group));
	return 0;
}

static void spinboxChanged(uiSpinbox *spinbox, void *data)
{
	++*(int *) data;
}

static void sliderChanged(uiSlider *slider, void *data)
{
	++*(int *) data;
}

static void comboChanged(uiCombobox *combo, void *data)
{
	++*(int *) data;
}

static void editableChanged(uiEditableCombobox *combo, void *data)
{
	++*(int *) data;
}

static void radioChanged(uiRadioButtons *radio, void *data)
{
	++*(int *) data;
}

static int testNumbersAndChoices(void)
{
	uiBox *box = uiNewVerticalBox();
	uiSpinbox *spinbox = uiNewSpinbox(20, -5);
	uiSlider *slider = uiNewSlider(30, -10);
	uiProgressBar *progress = uiNewProgressBar();
	uiCombobox *combo = uiNewCombobox();
	uiEditableCombobox *editable = uiNewEditableCombobox();
	uiRadioButtons *radio = uiNewRadioButtons();
	int changes = 0, rangeChanges = 0;

	uiSpinboxOnChanged(spinbox, spinboxChanged, &changes);
	CHECK(uiSpinboxValue(spinbox) == -5);
	uiSpinboxSetValue(spinbox, 99);
	CHECK(uiSpinboxValue(spinbox) == 20);
	uiSpinboxSetValue(spinbox, -99);
	CHECK(uiSpinboxValue(spinbox) == -5);

	uiSliderOnChanged(slider, sliderChanged, &rangeChanges);
	CHECK(uiSliderValue(slider) == -10 && uiSliderHasToolTip(slider));
	uiSliderSetHasToolTip(slider, 0);
	CHECK(!uiSliderHasToolTip(slider));
	uiSliderSetValue(slider, 99);
	CHECK(uiSliderValue(slider) == 30 && rangeChanges == 0);
	uiSliderSetRange(slider, 90, 80);
	CHECK(uiSliderValue(slider) == 80 && rangeChanges == 1);
	uiSliderSetRange(slider, 90, 0);
	CHECK(uiSliderValue(slider) == 80 && rangeChanges == 1);
	uiProgressBarSetValue(progress, -1);
	CHECK(uiProgressBarValue(progress) == -1);
	uiProgressBarSetValue(progress, 100);
	CHECK(uiProgressBarValue(progress) == 100);

	uiComboboxOnSelected(combo, comboChanged, &changes);
	CHECK(uiComboboxSelected(combo) == -1);
	uiComboboxAppend(combo, "A");
	uiComboboxAppend(combo, "B");
	uiComboboxSetSelected(combo, 0);
	uiComboboxInsertAt(combo, 0, "C");
	CHECK(uiComboboxSelected(combo) == 1 && uiComboboxNumItems(combo) == 3);
	uiComboboxDelete(combo, 1);
	CHECK(uiComboboxSelected(combo) == 1);
	uiComboboxDelete(combo, 1);
	CHECK(uiComboboxSelected(combo) == -1);
	uiComboboxClear(combo);
	CHECK(uiComboboxNumItems(combo) == 0);
	uiEditableComboboxOnChanged(editable, editableChanged, &changes);
	uiEditableComboboxAppend(editable, "Choice");
	uiEditableComboboxSetText(editable, "Custom choice");
	CHECK(textEquals(uiEditableComboboxText(editable), "Custom choice"));
	uiRadioButtonsOnSelected(radio, radioChanged, &changes);
	uiRadioButtonsAppend(radio, "A");
	uiRadioButtonsAppend(radio, "B");
	uiRadioButtonsSetSelected(radio, 1);
	CHECK(uiRadioButtonsSelected(radio) == 1);
	uiRadioButtonsSetSelected(radio, -1);
	CHECK(uiRadioButtonsSelected(radio) == -1);

	uiBoxAppend(box, uiControl(spinbox), 0);
	uiBoxAppend(box, uiControl(slider), 0);
	uiBoxAppend(box, uiControl(progress), 0);
	uiBoxAppend(box, uiControl(combo), 0);
	uiBoxAppend(box, uiControl(editable), 0);
	uiBoxAppend(box, uiControl(radio), 0);
	CHECK(changes == 0);
	uiControlDestroy(uiControl(box));
	return 0;
}

static void dateTimeChanged(uiDateTimePicker *picker, void *data)
{
	++*(int *) data;
}

static int testDateTimePickers(void)
{
	uiDateTimePicker *pickers[] = { uiNewDatePicker(), uiNewTimePicker(), uiNewDateTimePicker() };
	uiBox *box = uiNewVerticalBox();
	int changes = 0;
	struct tm value = {0};

	value.tm_year = 1904 - 1900;
	value.tm_mon = 1;
	value.tm_mday = 29;
	value.tm_hour = 23;
	value.tm_min = 46;
	value.tm_sec = 37;
	for (size_t i = 0; i < sizeof pickers / sizeof pickers[0]; i++) {
		struct tm initial, actual;
		struct tm invalid = value;
		uiDateTimePicker *picker = pickers[i];

		uiDateTimePickerTime(picker, &initial);
		CHECK(initial.tm_year >= 100 && initial.tm_mon >= 0 && initial.tm_mon <= 11);
		uiBoxAppend(box, uiControl(picker), 0);
		uiDateTimePickerOnChanged(picker, dateTimeChanged, &changes);
		uiDateTimePickerSetTime(picker, &value);
		invalid.tm_year++;
		uiDateTimePickerSetTime(picker, &invalid);
		uiDateTimePickerTime(picker, &actual);
		CHECK(actual.tm_year == value.tm_year && actual.tm_mon == value.tm_mon &&
			actual.tm_mday == value.tm_mday);
		CHECK(actual.tm_hour == value.tm_hour && actual.tm_min == value.tm_min &&
			actual.tm_sec == value.tm_sec && actual.tm_isdst == -1);
	}
	CHECK(changes == 0);
	uiControlDestroy(uiControl(box));
	return 0;
}

static int testFontButton(void)
{
	uiFontButton *button = uiNewFontButton();
	uiFontDescriptor first, second, control;

	uiFontButtonFont(button, &first);
	uiFontButtonFont(button, &second);
	CHECK(first.Family != second.Family && *first.Family != '\0');
	CHECK(strcmp(first.Family, second.Family) == 0 && first.Size == 10.0);
	CHECK(first.Weight == uiTextWeightNormal && first.Italic == uiTextItalicNormal);
	CHECK(first.Stretch == uiTextStretchNormal);
	uiFreeFontButtonFont(&first);
	uiControlDestroy(uiControl(button));
	CHECK(*second.Family != '\0' && second.Size == 10.0);
	uiFreeFontButtonFont(&second);

	uiLoadControlFont(&control);
	CHECK(*control.Family != '\0' && control.Size > 0);
	uiFreeFontDescriptor(&control);
	return 0;
}

static void colorChanged(uiColorButton *button, void *data)
{
	++*(int *) data;
}

static int testColorButton(void)
{
	uiColorButton *button = uiNewColorButton();
	double r, g, b, a;
	int changes = 0;

	uiColorButtonColor(button, &r, &g, &b, &a);
	CHECK(r == 0.0 && g == 0.0 && b == 0.0 && a == 1.0);
	uiColorButtonOnChanged(button, colorChanged, &changes);
	uiColorButtonSetColor(button, 0.04, 0.36, 0.92, 0.61);
	uiColorButtonColor(button, &r, &g, &b, &a);
	CHECK(r == 0.04 && g == 0.36 && b == 0.92 && a == 0.61);
	CHECK(changes == 0);
	uiControlDestroy(uiControl(button));
	return 0;
}

struct tableFixture {
	uiTableModelHandler handler;
	int count;
	const char *rows[4];
};

static int testTableNumColumns(uiTableModelHandler *handler, uiTableModel *model)
{
	return 2;
}

static uiTableValueType testTableColumnType(uiTableModelHandler *handler, uiTableModel *model, int column)
{
	return column == 0 ? uiTableValueTypeString : uiTableValueTypeInt;
}

static int testTableNumRows(uiTableModelHandler *handler, uiTableModel *model)
{
	return ((struct tableFixture *) handler)->count;
}

static uiTableValue *testTableCellValue(uiTableModelHandler *handler, uiTableModel *model, int row, int column)
{
	const struct tableFixture *fixture = (struct tableFixture *) handler;

	return column == 0 ? uiNewTableValueString(fixture->rows[row]) : uiNewTableValueInt(50);
}

static void testTableSetCellValue(uiTableModelHandler *handler, uiTableModel *model, int row,
	int column, const uiTableValue *value)
{
}

static void tableSelectionChanged(uiTable *table, void *data)
{
	++*(int *) data;
}

static int tableSelectionEquals(uiTable *table, const int *rows, int count)
{
	uiTableSelection *selection = uiTableGetSelection(table);
	int equal = selection->NumRows == count;

	if (equal)
		equal = count == 0 ? selection->Rows == NULL : memcmp(selection->Rows, rows, count * sizeof(int)) == 0;
	uiFreeTableSelection(selection);
	return equal;
}

static int testTable(void)
{
	struct tableFixture fixture = {
		{testTableNumColumns, testTableColumnType, testTableNumRows, testTableCellValue, testTableSetCellValue},
		3,
		{"Alpha", "Beta", "Gamma", NULL},
	};
	uiTableModel *model = uiNewTableModel(&fixture.handler);
	uiTableParams params = {model, -1};
	uiTable *first = uiNewTable(&params);
	uiTable *second = uiNewTable(&params);
	int changes = 0;
	int rows[] = {1, 2};
	uiTableSelection selection = {1, rows};

	uiTableAppendTextColumn(first, "Item", 0, uiTableModelColumnNeverEditable, NULL);
	uiTableAppendTextColumn(second, "Item", 0, uiTableModelColumnNeverEditable, NULL);
	uiTableAppendProgressBarColumn(first, "Value", 1);
	CHECK(uiTableHeaderVisible(first));
	uiTableHeaderSetVisible(first, 0);
	CHECK(!uiTableHeaderVisible(first));
	const int automatic = uiTableColumnWidth(first, 0);
	CHECK(automatic > 20);
	uiTableColumnSetWidth(first, 0, 134);
	CHECK(uiTableColumnWidth(first, 0) == 134);
	uiTableColumnSetWidth(first, 0, -1);
	CHECK(uiTableColumnWidth(first, 0) == automatic);

	uiTableOnSelectionChanged(first, tableSelectionChanged, &changes);
	CHECK(uiTableGetSelectionMode(first) == uiTableSelectionModeZeroOrOne);
	CHECK(tableSelectionEquals(first, NULL, 0));
	uiTableSetSelection(first, &selection);
	uiTableSetSelection(second, &selection);
	CHECK(tableSelectionEquals(first, rows, 1) && tableSelectionEquals(second, rows, 1));
	selection.NumRows = 2;
	uiTableSetSelection(first, &selection);
	CHECK(tableSelectionEquals(first, rows, 1));
	uiTableSetSelectionMode(first, uiTableSelectionModeZeroOrMany);
	uiTableSetSelection(first, &selection);
	CHECK(tableSelectionEquals(first, rows, 2));
	uiTableSetSelectionMode(first, uiTableSelectionModeOne);
	CHECK(tableSelectionEquals(first, NULL, 0));
	selection.NumRows = 1;
	uiTableSetSelection(first, &selection);

	memmove(fixture.rows + 1, fixture.rows, 3 * sizeof fixture.rows[0]);
	fixture.rows[0] = "Inserted";
	fixture.count++;
	uiTableModelRowInserted(model, 0);
	CHECK(tableSelectionEquals(first, rows + 1, 1) && tableSelectionEquals(second, rows + 1, 1));
	fixture.rows[2] = "Changed";
	uiTableModelRowChanged(model, 2);
	fixture.rows[2] = fixture.rows[3];
	fixture.count--;
	uiTableModelRowDeleted(model, 2);
	CHECK(tableSelectionEquals(first, NULL, 0) && tableSelectionEquals(second, NULL, 0));
	CHECK(changes == 0);
	uiControlDestroy(uiControl(first));
	uiControlDestroy(uiControl(second));
	uiFreeTableModel(model);
	return 0;
}

static int testDrawing(void)
{
	uiAttributedString *text = uiNewAttributedString("Hello");
	uiFontDescriptor font;
	uiDrawTextLayoutParams params = {text, &font, 240, uiDrawTextAlignCenter};
	uiDrawTextLayout *layout;
	uiDrawPath *path;
	double width, height;

	uiAttributedStringAppendUnattributed(text, " World");
	CHECK(uiAttributedStringLen(text) == 11 && strcmp(uiAttributedStringString(text), "Hello World") == 0);
	uiAttributedStringSetAttribute(text, uiNewColorAttribute(1, 1, 1, 1), 0, 11);
	uiLoadControlFont(&font);
	font.Size = 18;
	font.Weight = uiTextWeightBold;
	layout = uiDrawNewTextLayout(&params);
	uiDrawTextLayoutExtents(layout, &width, &height);
	CHECK(width > 80 && width < 240 && height > 18);
	uiDrawFreeTextLayout(layout);
	uiFreeFontDescriptor(&font);
	uiFreeAttributedString(text);

	path = uiDrawNewPath(uiDrawFillModeWinding);
	CHECK(!uiDrawPathEnded(path));
	uiDrawPathNewFigureWithArc(path, 12, 12, 6, 0, 2 * uiPi, 0);
	uiDrawPathCloseFigure(path);
	uiDrawPathEnd(path);
	CHECK(uiDrawPathEnded(path));
	uiDrawFreePath(path);
	return 0;
}

static int testImageView(void)
{
	unsigned char pixels[] = {120, 20, 10, 128, 0, 0, 0, 0};
	uiImage *image = uiNewImage(2, 1);
	uiImage *copy;
	uiImageView *view = uiNewImageView();
	double width, height;

	CHECK(uiprivWinUIGalleryLoadPNG(NULL, 0) == NULL);
	uiImageViewSetImage(view, image);
	uiImageAppend(image, pixels, 2, 1, sizeof pixels);
	memset(pixels, 0, sizeof pixels);
	copy = uiImageCopy(image);
	uiFreeImage(image);
	uiImageGetSize(copy, &width, &height);
	CHECK(width == 2 && height == 1);
	uiImageViewSetContentMode(view, uiImageViewContentCenter);
	uiImageViewSetImage(view, copy);
	uiFreeImage(copy);
	uiImageViewSetContentMode(view, uiImageViewContentFit);
	uiImageViewSetImage(view, NULL);
	uiControlDestroy(uiControl(view));
	return 0;
}

static void menuClicked(uiMenuItem *item, uiWindow *window, void *data)
{
	++*(int *) data;
}

static int testMenus(void)
{
	uiMenu *file = uiNewMenu("File");
	uiMenuItem *check = uiMenuAppendCheckItem(file, "Check");
	uiMenuItem *plain = uiMenuAppendItem(file, "Plain");
	uiWindow *first, *second;
	int clicks = 0;

	uiMenuItemOnClicked(check, menuClicked, &clicks);
	CHECK(!uiMenuItemChecked(check));
	uiMenuItemSetChecked(check, 1);
	uiMenuItemDisable(plain);
	uiMenuAppendQuitItem(file);
	first = uiNewWindow("First menu window", 360, 240, 1);
	second = uiNewWindow("Second menu window", 360, 240, 1);
	CHECK(uiMenuItemChecked(check));
	uiMenuItemSetChecked(check, 0);
	uiMenuItemEnable(plain);
	CHECK(!uiMenuItemChecked(check));
	uiControlDestroy(uiControl(first));
	uiMenuItemSetChecked(check, 1);
	CHECK(uiMenuItemChecked(check) && clicks == 0);
	uiControlDestroy(uiControl(second));
	return 0;
}

struct destructionTest {
	uiWindow *window;
	uiToolbar *toolbar;
	int pending;
	int childDestroyed;
	int windowDestroyed;
};

static void destroyFromSlider(uiSlider *slider, void *data)
{
	struct destructionTest *test = data;
	uiControlDestroy(uiControl(test->window));
	test->pending = uiControlDestroyPending(uiControl(test->window)) &&
		uiControlDestroyPending(uiControl(slider)) && uiWindowChild(test->window) == NULL &&
		test->childDestroyed == 0 && test->windowDestroyed == 0;
}

static void recordChildDestroyed(uiControl *control, void *data)
{
	struct destructionTest *test = data;
	test->childDestroyed += uiControlDestroyPending(control);
}

static void freeToolbarAfterWindowDestroyed(uiControl *control, void *data)
{
	struct destructionTest *test = data;
	test->windowDestroyed += uiControlDestroyPending(control);
	uiFreeToolbar(test->toolbar);
}

static int testToolbarAndDeferredDestruction(void)
{
	struct destructionTest test = {0};
	uiSlider *slider = uiNewSlider(0, 100);
	uiWindow *previous = uiNewWindow("Toolbar detach", 340, 200, 0);
	test.window = uiNewWindow("Toolbar destruction", 340, 200, 0);
	test.toolbar = uiNewToolbar();
	uiToolbarItem *toggle = uiToolbarAppendToggleButton(test.toolbar, "Off", NULL);
	uiToolbarAppendSeparator(test.toolbar);
	uiToolbarItem *button = uiToolbarAppendButton(test.toolbar, "Action", NULL);
	CHECK(uiToolbarGetDisplayMode(test.toolbar) == uiToolbarDisplayModeIconAndTextVertical);
	uiWindowSetToolbar(previous, test.toolbar);
	CHECK(uiWindowToolbar(previous) == test.toolbar);
	uiWindowSetToolbar(previous, NULL);
	CHECK(uiWindowToolbar(previous) == NULL);
	uiControlDestroy(uiControl(previous));
	uiWindowSetToolbar(test.window, test.toolbar);
	uiToolbarSetDisplayMode(test.toolbar, uiToolbarDisplayModeTextOnly);
	CHECK(uiToolbarGetDisplayMode(test.toolbar) == uiToolbarDisplayModeTextOnly);
	uiToolbarItemSetText(toggle, "On");
	uiToolbarItemSetChecked(toggle, 1);
	uiToolbarItemSetTooltip(button, "Run the action");
	uiToolbarItemDisable(button);
	CHECK(uiToolbarItemChecked(toggle) && textEquals(uiToolbarItemText(toggle), "On"));
	CHECK(!uiToolbarItemEnabled(button) && textEquals(uiToolbarItemTooltip(button), "Run the action"));
	uiToolbarItemEnable(button);
	CHECK(uiToolbarItemEnabled(button));
	uiWindowSetChild(test.window, uiControl(slider));
	CHECK(uiWindowChild(test.window) == uiControl(slider));
	uiControlOnDestroyed(uiControl(slider), recordChildDestroyed, &test);
	uiControlOnDestroyed(uiControl(test.window), freeToolbarAfterWindowDestroyed, &test);
	uiSliderSetValue(slider, 15);
	uiSliderOnChanged(slider, destroyFromSlider, &test);
	uiSliderSetRange(slider, 20, 100);
	CHECK(test.pending && !test.childDestroyed && !test.windowDestroyed);
	CHECK(uiMainStep(0));
	CHECK(test.childDestroyed == 1 && test.windowDestroyed == 1);
	return 0;
}

int main(void)
{
	uiInitOptions options = {0};
	const char *error;
	uiWindow *window;
	uiBox *box, *row;
	uiTab *tabs;
	uiLabel *label;
	uiEntry *entry, *password, *search;
	uiCheckbox *checkbox;
	int entryEvents = 0, checkboxEvents = 0, tabEvents = 0;
	int width, height, x, y, movedX, movedY;

	options.Size = sizeof options;
	error = uiInit(&options);
	if (error != NULL) {
		fprintf(stderr, "%s\n", error);
		uiFreeInitError(error);
		return 1;
	}
	CHECK(testGroupedForm() == 0);
	CHECK(testNumbersAndChoices() == 0);
	CHECK(testDateTimePickers() == 0);
	CHECK(testFontButton() == 0);
	CHECK(testColorButton() == 0);
	CHECK(testTable() == 0);
	CHECK(testDrawing() == 0);
	CHECK(testImageView() == 0);
	CHECK(testMenus() == 0);
	CHECK(testToolbarAndDeferredDestruction() == 0);

	window = uiNewWindow("WinUI control test", 400, 280, 0);
	uiWindowContentSize(window, &width, &height);
	CHECK(width == 400 && height == 280);
	uiWindowPosition(window, &x, &y);
	uiWindowSetPosition(window, x + 13, y + 17);
	uiWindowPosition(window, &movedX, &movedY);
	CHECK(movedX == x + 13 && movedY == y + 17);
	CHECK(!uiWindowMargined(window));
	uiWindowSetMargined(window, 1);
	CHECK(uiWindowMargined(window));
	uiWindowSetMargined(window, 0);
	CHECK(!uiWindowMargined(window));
	box = uiNewVerticalBox();
	row = uiNewHorizontalBox();
	label = uiNewLabel("before");
	entry = uiNewEntry();
	password = uiNewPasswordEntry();
	search = uiNewSearchEntry();
	checkbox = uiNewCheckbox("before");
	tabs = uiNewTab();

	uiLabelSetText(label, "UTF-8: \xe6\x97\xa5");
	CHECK(textEquals(uiLabelText(label), "UTF-8: \xe6\x97\xa5"));

	uiEntryOnChanged(entry, entryChanged, &entryEvents);
	uiEntryOnChanged(password, entryChanged, &entryEvents);
	uiEntryOnChanged(search, entryChanged, &entryEvents);
	uiEntrySetText(entry, "plain");
	uiEntrySetText(search, "search");
	uiEntrySetText(password, "masked");
	uiEntrySetReadOnly(entry, 1);
	uiEntrySetReadOnly(password, 1);
	uiEntrySetText(password, "updated password");
	CHECK(uiEntryReadOnly(entry) && uiEntryReadOnly(password));
	CHECK(textEquals(uiEntryText(entry), "plain"));
	CHECK(textEquals(uiEntryText(search), "search"));
	CHECK(textEquals(uiEntryText(password), "updated password"));
	uiEntrySetReadOnly(password, 0);
	CHECK(!uiEntryReadOnly(password));
	CHECK(textEquals(uiEntryText(password), "updated password"));

	uiCheckboxOnToggled(checkbox, checkboxToggled, &checkboxEvents);
	uiCheckboxSetText(checkbox, "after");
	uiCheckboxSetChecked(checkbox, 1);
	CHECK(uiCheckboxChecked(checkbox));
	CHECK(textEquals(uiCheckboxText(checkbox), "after"));
	uiCheckboxSetChecked(checkbox, 0);
	CHECK(!uiCheckboxChecked(checkbox));

	uiBoxSetPadded(box, 1);
	CHECK(uiBoxPadded(box));
	uiBoxAppend(box, uiControl(label), 0);
	uiBoxAppend(box, uiControl(entry), 0);
	uiBoxAppend(box, uiControl(checkbox), 0);
	CHECK(uiBoxNumChildren(box) == 3);
	uiBoxDelete(box, 0);
	CHECK(uiControlParent(uiControl(label)) == NULL);
	uiBoxAppend(row, uiControl(label), 1);
	uiBoxAppend(row, uiControl(password), 1);
	uiBoxAppend(row, uiControl(search), 1);
	CHECK(uiControlParent(uiControl(label)) == uiControl(row));
	uiControlDisable(uiControl(row));
	CHECK(uiControlEnabled(uiControl(label)) && !uiControlEnabledToUser(uiControl(label)));
	uiControlEnable(uiControl(row));
	CHECK(uiControlEnabledToUser(uiControl(label)));
	uiControlHide(uiControl(label));
	CHECK(!uiControlVisible(uiControl(label)));
	uiControlShow(uiControl(label));
	CHECK(uiControlVisible(uiControl(label)));

	CHECK(uiTabSelected(tabs) == -1);
	uiTabAppend(tabs, "First", uiControl(box));
	uiTabOnSelected(tabs, tabSelected, &tabEvents);
	uiTabInsertAt(tabs, "Second", 0, uiControl(row));
	CHECK(uiTabNumPages(tabs) == 2 && uiTabSelected(tabs) == 1);
	uiTabSetMargined(tabs, 0, 1);
	CHECK(uiTabMargined(tabs, 0) && !uiTabMargined(tabs, 1));
	uiTabSetSelected(tabs, 0);
	uiTabSetSelected(tabs, -1);
	uiTabSetSelected(tabs, 2);
	CHECK(uiTabSelected(tabs) == 0);
	uiTabDelete(tabs, 0);
	CHECK(uiTabNumPages(tabs) == 1 && uiTabSelected(tabs) == 0);
	CHECK(uiControlParent(uiControl(row)) == NULL);
	uiTabAppend(tabs, "Reattached", uiControl(row));
	CHECK(uiControlParent(uiControl(row)) == uiControl(tabs));

	uiWindowSetChild(window, uiControl(tabs));
	uiWindowSetChild(window, NULL);
	CHECK(uiControlParent(uiControl(tabs)) == NULL);
	uiWindowSetChild(window, uiControl(tabs));
	uiMainSteps();
	CHECK(uiMainStep(0));
	CHECK(entryEvents == 0 && checkboxEvents == 0 && tabEvents == 0);
	uiControlDestroy(uiControl(window));
	uiUninit();
	return 0;
}
