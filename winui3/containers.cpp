#include "control.hpp"
#include <algorithm>
#include <limits>
#include <vector>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Text.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Automation.Peers.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>

namespace automation = xaml::Automation;

struct BoxChild {
	uiControl *control;
	xaml::FrameworkElement element;
	bool stretchy;
};

struct uiBox {
	WinUIControl base;
	controls::Grid native{nullptr};
	std::vector<BoxChild> children;
	bool vertical = false;
	bool padded = false;
};

struct uiGroup {
	WinUIControl base;
	controls::TextBlock caption{nullptr};
	controls::Border content{nullptr};
	uiControl *child = nullptr;
	bool margined = false;
	xaml::FrameworkElement::Loaded_revoker loaded;
	xaml::FrameworkElement::ActualThemeChanged_revoker themeChanged;
};

struct FormRow {
	uiControl *control;
	xaml::FrameworkElement element;
	controls::TextBlock label;
	bool stretchy;
};

struct uiForm {
	WinUIControl base;
	controls::Grid native{nullptr};
	std::vector<FormRow> rows;
	bool padded = false;
};

struct TabPage {
	uiControl *child;
	controls::TabViewItem item;
	controls::Border content;
};

struct uiTab {
	WinUIControl base;
	controls::TabView native{nullptr};
	std::vector<TabPage> pages;
	winrt::event_token selectionChanged{};
	void (*callback)(uiTab *, void *) = nullptr;
	void *data = nullptr;
	bool updatingItems = false;
};

struct GridRange {
	int start;
	int end;
	bool expand;
};

struct GridChild {
	uiControl *control;
	xaml::FrameworkElement element;
	GridRange columns;
	GridRange rows;
	xaml::HorizontalAlignment originalHorizontal;
	xaml::VerticalAlignment originalVertical;
};

struct uiGrid {
	WinUIControl base;
	controls::Grid native{nullptr};
	std::vector<GridChild> children;
	bool padded = false;
};

template<class Definitions, class AddTrack>
static void layoutGridAxis(const Definitions &definitions, const std::vector<GridChild> &children,
	GridRange GridChild::*range, AddTrack addTrack)
{
	std::vector<int> boundaries;
	for (const auto &child : children) {
		if (uiControlVisible(child.control)) {
			boundaries.push_back((child.*range).start);
			boundaries.push_back((child.*range).end);
		}
	}
	std::sort(boundaries.begin(), boundaries.end());
	boundaries.erase(std::unique(boundaries.begin(), boundaries.end()), boundaries.end());

	// Only content boundaries require a native track. Empty gaps may be large.
	definitions.Clear();
	for (size_t i = 1; i < boundaries.size(); i++) {
		const int start = boundaries[i - 1];
		const int end = boundaries[i];
		const bool expand = std::any_of(children.begin(), children.end(), [=](const GridChild &child) {
			const auto axis = child.*range;
			return axis.expand && axis.start <= start && end <= axis.end && uiControlVisible(child.control);
		});
		addTrack({expand ? static_cast<double>(end) - start : 1.0,
			expand ? xaml::GridUnitType::Star : xaml::GridUnitType::Auto});
	}
	for (const auto &child : children) {
		if (!uiControlVisible(child.control))
			continue;
		const auto axis = child.*range;
		const int start = static_cast<int>(std::lower_bound(boundaries.begin(), boundaries.end(), axis.start) - boundaries.begin());
		const int end = static_cast<int>(std::lower_bound(boundaries.begin(), boundaries.end(), axis.end) - boundaries.begin());
		if (range == &GridChild::columns) {
			controls::Grid::SetColumn(child.element, start);
			controls::Grid::SetColumnSpan(child.element, end - start);
		} else {
			controls::Grid::SetRow(child.element, start);
			controls::Grid::SetRowSpan(child.element, end - start);
		}
	}
}

static void layoutGrid(uiGrid *grid)
{
	const auto columns = grid->native.ColumnDefinitions();
	layoutGridAxis(columns, grid->children, &GridChild::columns, [&](xaml::GridLength length) {
		controls::ColumnDefinition column;
		column.Width(length);
		columns.Append(column);
	});
	const auto rows = grid->native.RowDefinitions();
	layoutGridAxis(rows, grid->children, &GridChild::rows, [&](xaml::GridLength length) {
		controls::RowDefinition row;
		row.Height(length);
		rows.Append(row);
	});
}

static void resetGridChild(const GridChild &child)
{
	controls::Grid::SetColumn(child.element, 0);
	controls::Grid::SetColumnSpan(child.element, 1);
	controls::Grid::SetRow(child.element, 0);
	controls::Grid::SetRowSpan(child.element, 1);
	child.element.HorizontalAlignment(child.originalHorizontal);
	child.element.VerticalAlignment(child.originalVertical);
	uiControlSetParent(child.control, nullptr);
}

static void destroyGrid(uiControl *control)
{
	uiGrid *grid = uiGrid(control);
	if (grid->base.parent != nullptr)
		uiprivUserBug("detach a grid from its parent before destroying it");
	grid->native.Children().Clear();
	auto children = std::move(grid->children);
	for (const auto &child : children) {
		resetGridChild(child);
		uiControlDestroy(child.control);
	}
	uiprivWinUIDestroyChild(grid);
}

uiGrid *uiNewGrid(void)
{
	controls::Grid native;
	auto *grid = uiprivWinUINewControl<struct uiGrid>(uiGridSignature, "uiGrid");
	grid->native = native;
	uiprivWinUIInitChild(grid->base, native, destroyGrid);
	return grid;
}

static int gridCoordinate(int64_t value)
{
	if (value < (std::numeric_limits<int>::min)() || value > (std::numeric_limits<int>::max)())
		uiprivUserBug("grid coordinate and span overflow");
	return static_cast<int>(value);
}

static bool gridOverlaps(GridRange a, GridRange b)
{
	return a.start < b.end && b.start < a.end;
}

void uiGridAppend(uiGrid *grid, uiControl *control, int left, int top, int xspan, int yspan,
	int hexpand, uiAlign halign, int vexpand, uiAlign valign)
{
	if (control == nullptr || xspan < 1 || yspan < 1)
		uiprivUserBug("a grid child requires a control and positive spans");
	if (halign < uiAlignFill || halign > uiAlignEnd || valign < uiAlignFill || valign > uiAlignEnd)
		uiprivUserBug("invalid grid alignment");
	const GridRange columns{left, gridCoordinate(static_cast<int64_t>(left) + xspan), hexpand != 0};
	const GridRange rows{top, gridCoordinate(static_cast<int64_t>(top) + yspan), vexpand != 0};
	for (const auto &child : grid->children) {
		if (gridOverlaps(columns, child.columns) && gridOverlaps(rows, child.rows))
			uiprivUserBug("controls in a grid cannot overlap");
	}
	const auto element = uiprivWinUIAttachable(uiControl(grid), control);
	constexpr xaml::HorizontalAlignment horizontal[] = {xaml::HorizontalAlignment::Stretch,
		xaml::HorizontalAlignment::Left, xaml::HorizontalAlignment::Center, xaml::HorizontalAlignment::Right};
	constexpr xaml::VerticalAlignment vertical[] = {xaml::VerticalAlignment::Stretch,
		xaml::VerticalAlignment::Top, xaml::VerticalAlignment::Center, xaml::VerticalAlignment::Bottom};
	grid->children.push_back({control, element, columns, rows, element.HorizontalAlignment(), element.VerticalAlignment()});
	element.HorizontalAlignment(horizontal[halign]);
	element.VerticalAlignment(vertical[valign]);
	grid->native.Children().Append(element);
	uiControlSetParent(control, uiControl(grid));
	layoutGrid(grid);
}

static auto findGridChild(uiGrid *grid, uiControl *control)
{
	const auto child = std::find_if(grid->children.begin(), grid->children.end(),
		[control](const GridChild &entry) { return entry.control == control; });
	if (child == grid->children.end())
		uiprivUserBug("the control is not a child of this grid");
	return child;
}

void uiGridInsertAt(uiGrid *grid, uiControl *control, uiControl *existing, uiAt at, int xspan, int yspan,
	int hexpand, uiAlign halign, int vexpand, uiAlign valign)
{
	const auto other = findGridChild(grid, existing);
	int64_t left = other->columns.start;
	int64_t top = other->rows.start;
	switch (at) {
	case uiAtLeading: left -= xspan; break;
	case uiAtTop: top -= yspan; break;
	case uiAtTrailing: left = other->columns.end; break;
	case uiAtBottom: top = other->rows.end; break;
	default: uiprivUserBug("invalid relative grid position");
	}
	uiGridAppend(grid, control, gridCoordinate(left), gridCoordinate(top), xspan, yspan,
		hexpand, halign, vexpand, valign);
}

void uiGridDelete(uiGrid *grid, uiControl *control)
{
	const auto found = findGridChild(grid, control);
	const auto child = *found;
	grid->native.Children().RemoveAt(static_cast<uint32_t>(found - grid->children.begin()));
	grid->children.erase(found);
	resetGridChild(child);
	layoutGrid(grid);
}

int uiGridPadded(uiGrid *grid)
{
	return grid->padded;
}

void uiGridSetPadded(uiGrid *grid, int padded)
{
	grid->padded = padded != 0;
	const double spacing = grid->padded ? 8.0 : 0.0;
	grid->native.ColumnSpacing(spacing);
	grid->native.RowSpacing(spacing);
}

static void layoutBox(uiBox *box)
{
	auto rows = box->native.RowDefinitions();
	auto columns = box->native.ColumnDefinitions();
	int trackIndex = 0;

	rows.Clear();
	columns.Clear();
	for (const BoxChild &child : box->children) {
		if (!uiControlVisible(child.control))
			continue;

		const xaml::GridLength length{1.0, child.stretchy ?
			xaml::GridUnitType::Star : xaml::GridUnitType::Auto};
		controls::Grid::SetRow(child.element, box->vertical ? trackIndex : 0);
		controls::Grid::SetColumn(child.element, box->vertical ? 0 : trackIndex);
		if (box->vertical) {
			controls::RowDefinition row;
			row.Height(length);
			rows.Append(row);
		} else {
			controls::ColumnDefinition column;
			column.Width(length);
			columns.Append(column);
		}
		trackIndex++;
	}
}

static void layoutForm(uiForm *form)
{
	auto rows = form->native.RowDefinitions();
	int index = 0;

	rows.Clear();
	for (const FormRow &field : form->rows) {
		if (!uiControlVisible(field.control)) {
			field.label.Visibility(xaml::Visibility::Collapsed);
			continue;
		}
		field.label.Visibility(xaml::Visibility::Visible);
		controls::RowDefinition row;
		row.Height({1.0, field.stretchy ? xaml::GridUnitType::Star : xaml::GridUnitType::Auto});
		rows.Append(row);
		controls::Grid::SetRow(field.label, index);
		controls::Grid::SetRow(field.element, index);
		index++;
	}
}

void uiprivWinUIChildVisibilityChanged(uiControl *parent)
{
	if (parent != nullptr && parent->TypeSignature == uiBoxSignature)
		layoutBox(uiBox(parent));
	else if (parent != nullptr && parent->TypeSignature == uiFormSignature)
		layoutForm(uiForm(parent));
	else if (parent != nullptr && parent->TypeSignature == uiGridSignature)
		layoutGrid(uiGrid(parent));
}

void uiprivWinUISyncDescendants(uiControl *control)
{
	if (control->TypeSignature == uiBoxSignature) {
		for (const BoxChild &child : uiBox(control)->children)
			uiprivWinUISyncEnabled(child.control);
	} else if (control->TypeSignature == uiGroupSignature) {
		if (uiGroup(control)->child != nullptr)
			uiprivWinUISyncEnabled(uiGroup(control)->child);
	} else if (control->TypeSignature == uiFormSignature) {
		for (const FormRow &row : uiForm(control)->rows)
			uiprivWinUISyncEnabled(row.control);
	} else if (control->TypeSignature == uiTabSignature) {
		for (const TabPage &page : uiTab(control)->pages) {
			if (page.child != nullptr)
				uiprivWinUISyncEnabled(page.child);
		}
	} else if (control->TypeSignature == uiGridSignature) {
		for (const auto &child : uiGrid(control)->children)
			uiprivWinUISyncEnabled(child.control);
	}
}

static void destroyBox(uiControl *control)
{
	uiBox *box = uiBox(control);

	if (box->base.parent != nullptr)
		uiprivUserBug("detach a WinUI box from its parent before destroying it");

	box->native.Children().Clear();
	for (const BoxChild &child : box->children) {
		uiControlSetParent(child.control, nullptr);
		uiControlDestroy(child.control);
	}
	uiprivWinUIDestroyChild(box);
}

static uiBox *newBox(bool vertical)
{
	controls::Grid native;
	uiBox *box = uiprivWinUINewControl<struct uiBox>(uiBoxSignature, "uiBox");

	box->native = native;
	box->vertical = vertical;
	uiprivWinUIInitChild(box->base, native, destroyBox);
	return box;
}

uiBox *uiNewHorizontalBox(void)
{
	return newBox(false);
}

uiBox *uiNewVerticalBox(void)
{
	return newBox(true);
}

void uiBoxAppend(uiBox *box, uiControl *child, int stretchy)
{
	xaml::FrameworkElement element = uiprivWinUIAttachable(uiControl(box), child);

	box->children.push_back({child, element, stretchy != 0});
	try {
		box->native.Children().Append(element);
	} catch (const winrt::hresult_error &error) {
		box->children.pop_back();
		uiprivImplBug("cannot append WinUI box child: %s", winrt::to_string(error.message()).c_str());
		return;
	}
	uiControlSetParent(child, uiControl(box));
	layoutBox(box);
}

int uiBoxNumChildren(uiBox *box)
{
	return static_cast<int>(box->children.size());
}

uiControl *uiBoxChildAt(uiBox *box, int index)
{
	if (index < 0 || index >= uiBoxNumChildren(box))
		return nullptr;
	return uiprivWinUIAvailableControl(box->children[index].control);
}

void uiBoxDelete(uiBox *box, int index)
{
	if (index < 0 || index >= uiBoxNumChildren(box))
		uiprivUserBug("uiBoxDelete() index out of range");

	uiControl *child = box->children[index].control;
	box->native.Children().RemoveAt(index);
	box->children.erase(box->children.begin() + index);
	uiControlSetParent(child, nullptr);
	layoutBox(box);
}

int uiBoxPadded(uiBox *box)
{
	return box->padded;
}

void uiBoxSetPadded(uiBox *box, int padded)
{
	box->padded = padded != 0;
	const double spacing = box->padded ? 8.0 : 0.0;

	box->native.RowSpacing(spacing);
	box->native.ColumnSpacing(spacing);
}

static void destroyGroup(uiControl *control)
{
	uiGroup *group = uiGroup(control);

	if (group->base.parent != nullptr)
		uiprivUserBug("detach a WinUI group from its parent before destroying it");
	uiControl *child = group->child;
	uiGroupSetChild(group, nullptr);
	if (child != nullptr)
		uiControlDestroy(child);
	uiprivWinUIDestroyChild(group);
}

static void updateGroupBrushes(const controls::Border &content)
{
	const auto resources = xaml::Application::Current().Resources();
	const auto fillKey = winrt::box_value(L"CardBackgroundFillColorDefaultBrush");
	const auto strokeKey = winrt::box_value(L"CardStrokeColorDefaultBrush");
	content.Background(resources.TryLookup(fillKey).try_as<xaml::Media::Brush>());
	content.BorderBrush(resources.TryLookup(strokeKey).try_as<xaml::Media::Brush>());
}

uiGroup *uiNewGroup(const char *title)
{
	controls::Grid layout;
	controls::RowDefinition captionRow;
	controls::RowDefinition bodyRow;
	controls::TextBlock caption;
	controls::Border content;

	const auto resources = xaml::Application::Current().Resources();
	const auto headingStyle = resources.TryLookup(winrt::box_value(L"BodyStrongTextBlockStyle")).try_as<xaml::Style>();
	if (headingStyle)
		caption.Style(headingStyle);
	else
		caption.FontWeight(winrt::Windows::UI::Text::FontWeights::SemiBold());
	caption.TextTrimming(xaml::TextTrimming::CharacterEllipsis);
	caption.Margin({0.0, 0.0, 0.0, 8.0});
	automation::AutomationProperties::SetHeadingLevel(caption, automation::Peers::AutomationHeadingLevel::Level2);
	captionRow.Height({1.0, xaml::GridUnitType::Auto});
	bodyRow.Height({1.0, xaml::GridUnitType::Star});
	layout.RowDefinitions().Append(captionRow);
	layout.RowDefinitions().Append(bodyRow);
	controls::Grid::SetRow(content, 1);
	content.BorderThickness({1.0, 1.0, 1.0, 1.0});
	content.CornerRadius({4.0, 4.0, 4.0, 4.0});
	layout.Children().Append(caption);
	layout.Children().Append(content);

	uiGroup *group = uiprivWinUINewControl<struct uiGroup>(uiGroupSignature, "uiGroup");
	group->caption = caption;
	group->content = content;
	uiprivWinUIInitChild(group->base, layout, destroyGroup);
	uiGroupSetTitle(group, title);
	uiGroupSetMargined(group, 0);
	group->loaded = content.Loaded(winrt::auto_revoke, [](auto const &sender, auto const &) {
		updateGroupBrushes(sender.template as<controls::Border>());
	});
	group->themeChanged = content.ActualThemeChanged(winrt::auto_revoke, [](auto const &sender, auto const &) {
		updateGroupBrushes(sender.template as<controls::Border>());
	});
	return group;
}

char *uiGroupTitle(uiGroup *group)
{
	return uiprivWinUICopyText(winrt::to_string(group->caption.Text()));
}

void uiGroupSetTitle(uiGroup *group, const char *title)
{
	const auto text = winrt::to_hstring(title);
	group->caption.Text(text);
	group->caption.Visibility(text.empty() ? xaml::Visibility::Collapsed : xaml::Visibility::Visible);
}

int uiGroupMargined(uiGroup *group)
{
	return group->margined;
}

void uiGroupSetMargined(uiGroup *group, int margined)
{
	group->margined = margined != 0;
	const double horizontal = group->margined ? 12.0 : 6.0;
	const double vertical = group->margined ? 8.0 : 4.0;
	group->content.Padding({horizontal, vertical, horizontal, vertical});
}

void uiGroupSetChild(uiGroup *group, uiControl *child)
{
	if (group->child == child)
		return;

	xaml::FrameworkElement element{nullptr};
	if (child != nullptr)
		element = uiprivWinUIAttachable(uiControl(group), child);

	group->content.Child(element);
	if (group->child != nullptr)
		uiControlSetParent(group->child, nullptr);
	group->child = child;
	if (child != nullptr)
		uiControlSetParent(child, uiControl(group));
}

uiControl *uiGroupChild(uiGroup *group)
{
	return uiprivWinUIAvailableControl(group->child);
}

static void detachFormRow(const FormRow &row)
{
	if (automation::AutomationProperties::GetLabeledBy(row.element) == row.label)
		automation::AutomationProperties::SetLabeledBy(row.element, nullptr);
	uiControlSetParent(row.control, nullptr);
}

static void destroyForm(uiControl *control)
{
	uiForm *form = uiForm(control);

	if (form->base.parent != nullptr)
		uiprivUserBug("detach a WinUI form from its parent before destroying it");

	form->native.Children().Clear();
	for (const FormRow &row : form->rows) {
		detachFormRow(row);
		uiControlDestroy(row.control);
	}
	uiprivWinUIDestroyChild(form);
}

uiForm *uiNewForm(void)
{
	controls::Grid native;
	controls::ColumnDefinition labelColumn;
	controls::ColumnDefinition inputColumn;

	labelColumn.Width({1.0, xaml::GridUnitType::Auto});
	inputColumn.Width({1.0, xaml::GridUnitType::Star});
	native.ColumnDefinitions().Append(labelColumn);
	native.ColumnDefinitions().Append(inputColumn);

	uiForm *form = uiprivWinUINewControl<struct uiForm>(uiFormSignature, "uiForm");
	form->native = native;
	uiprivWinUIInitChild(form->base, native, destroyForm);
	return form;
}

void uiFormAppend(uiForm *form, const char *labelText, uiControl *child, int stretchy)
{
	xaml::FrameworkElement element = uiprivWinUIAttachable(uiControl(form), child);
	controls::TextBlock label;
	auto children = form->native.Children();
	const auto originalSize = children.Size();

	label.Text(winrt::to_hstring(labelText));
	label.VerticalAlignment(xaml::VerticalAlignment::Center);
	controls::Grid::SetColumn(element, 1);
	form->rows.push_back({child, element, label, stretchy != 0});
	try {
		children.Append(label);
		children.Append(element);
	} catch (const winrt::hresult_error &error) {
		while (children.Size() > originalSize)
			children.RemoveAtEnd();
		form->rows.pop_back();
		uiprivImplBug("cannot append WinUI form child: %s", winrt::to_string(error.message()).c_str());
		return;
	}
	if (!automation::AutomationProperties::GetLabeledBy(element))
		automation::AutomationProperties::SetLabeledBy(element, label);
	uiControlSetParent(child, uiControl(form));
	layoutForm(form);
}

int uiFormNumChildren(uiForm *form)
{
	return static_cast<int>(form->rows.size());
}

uiControl *uiFormChildAt(uiForm *form, int index)
{
	if (index < 0 || index >= uiFormNumChildren(form))
		return nullptr;
	return uiprivWinUIAvailableControl(form->rows[index].control);
}

void uiFormDelete(uiForm *form, int index)
{
	if (index < 0 || index >= uiFormNumChildren(form))
		uiprivUserBug("uiFormDelete() index out of range");

	const FormRow row = form->rows[index];
	auto children = form->native.Children();
	children.RemoveAt(2 * index + 1);
	children.RemoveAt(2 * index);
	form->rows.erase(form->rows.begin() + index);
	detachFormRow(row);
	layoutForm(form);
}

int uiFormPadded(uiForm *form)
{
	return form->padded;
}

void uiFormSetPadded(uiForm *form, int padded)
{
	form->padded = padded != 0;
	const double spacing = form->padded ? 8.0 : 0.0;

	form->native.RowSpacing(spacing);
	form->native.ColumnSpacing(spacing);
}

static void detachPage(const TabPage &page)
{
	page.content.Child(nullptr);
	page.item.Content(nullptr);
	if (page.child != nullptr)
		uiControlSetParent(page.child, nullptr);
}

static void destroyTab(uiControl *control)
{
	uiTab *tab = uiTab(control);

	if (tab->base.parent != nullptr)
		uiprivUserBug("detach a WinUI tab from its parent before destroying it");

	tab->native.SelectionChanged(tab->selectionChanged);
	tab->native.TabItems().Clear();
	for (const TabPage &page : tab->pages) {
		detachPage(page);
		if (page.child != nullptr)
			uiControlDestroy(page.child);
	}
	uiprivWinUIDestroyChild(tab);
}

uiTab *uiNewTab(void)
{
	controls::TabView native;
	uiTab *tab;

	native.IsAddTabButtonVisible(false);
	native.CanDragTabs(false);
	native.CanReorderTabs(false);
	tab = uiprivWinUINewControl<struct uiTab>(uiTabSignature, "uiTab");
	tab->native = native;
	uiprivWinUIInitChild(tab->base, native, destroyTab);
	tab->selectionChanged = native.SelectionChanged([tab](auto const &, auto const &) {
		if (!tab->updatingItems && uiTabSelected(tab) >= 0)
			uiprivWinUIInvokeCallback(tab, tab->callback, tab->data);
	});
	return tab;
}

int uiTabNumPages(uiTab *tab)
{
	return static_cast<int>(tab->pages.size());
}

uiControl *uiTabChildAt(uiTab *tab, int index)
{
	if (index < 0 || index >= uiTabNumPages(tab))
		return nullptr;
	return uiprivWinUIAvailableControl(tab->pages[index].child);
}

int uiTabSelected(uiTab *tab)
{
	const int selection = tab->native.SelectedIndex();

	return selection >= 0 && selection < uiTabNumPages(tab) ? selection : -1;
}

void uiTabSetSelected(uiTab *tab, int index)
{
	if (index < 0 || index >= uiTabNumPages(tab))
		return;

	WinUIEventGuard guard(tab->updatingItems);
	tab->native.SelectedIndex(index);
}

void uiTabOnSelected(uiTab *tab, void (*callback)(uiTab *, void *), void *data)
{
	tab->callback = callback;
	tab->data = data;
}

void uiTabInsertAt(uiTab *tab, const char *name, int index, uiControl *child)
{
	if (index < 0 || index > uiTabNumPages(tab))
		uiprivUserBug("uiTabInsertAt() index out of range");

	controls::TabViewItem item;
	controls::Border content;
	const int selected = uiTabSelected(tab);

	if (child != nullptr)
		content.Child(uiprivWinUIAttachable(uiControl(tab), child));
	item.Header(winrt::box_value(winrt::to_hstring(name)));
	item.IsClosable(false);
	item.Content(content);

	WinUIEventGuard guard(tab->updatingItems);
	const auto page = tab->pages.insert(tab->pages.begin() + index, {child, item, content});
	try {
		tab->native.TabItems().InsertAt(index, item);
	} catch (const winrt::hresult_error &error) {
		tab->pages.erase(page);
		uiprivImplBug("cannot insert WinUI tab page: %s", winrt::to_string(error.message()).c_str());
		return;
	}
	if (child != nullptr)
		uiControlSetParent(child, uiControl(tab));
	if (selected >= 0)
		tab->native.SelectedIndex(selected >= index ? selected + 1 : selected);
	else if (uiTabNumPages(tab) == 1)
		tab->native.SelectedIndex(0);
}

void uiTabAppend(uiTab *tab, const char *name, uiControl *child)
{
	uiTabInsertAt(tab, name, uiTabNumPages(tab), child);
}

void uiTabDelete(uiTab *tab, int index)
{
	if (index < 0 || index >= uiTabNumPages(tab))
		uiprivUserBug("uiTabDelete() index out of range");

	const int selected = uiTabSelected(tab);
	const TabPage page = tab->pages[index];

	WinUIEventGuard guard(tab->updatingItems);
	tab->native.TabItems().RemoveAt(index);
	tab->pages.erase(tab->pages.begin() + index);
	detachPage(page);
	if (selected >= 0 && uiTabNumPages(tab) > 0) {
		const int afterRemoval = selected > index ? selected - 1 : selected;
		tab->native.SelectedIndex(afterRemoval < uiTabNumPages(tab) ?
			afterRemoval : uiTabNumPages(tab) - 1);
	}
}

int uiTabMargined(uiTab *tab, int index)
{
	if (index < 0 || index >= uiTabNumPages(tab))
		uiprivUserBug("uiTabMargined() index out of range");

	return tab->pages[index].content.Padding().Left != 0;
}

void uiTabSetMargined(uiTab *tab, int index, int margined)
{
	if (index < 0 || index >= uiTabNumPages(tab))
		uiprivUserBug("uiTabSetMargined() index out of range");

	const double inset = margined != 0 ? 12.0 : 0.0;
	tab->pages[index].content.Padding({inset, inset, inset, inset});
}
