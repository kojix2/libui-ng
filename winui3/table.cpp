#include "control.hpp"
#include "../common/table.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Automation.Peers.h>
#include <winrt/Microsoft.UI.Xaml.Markup.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Text.h>

namespace foundation = winrt::Windows::Foundation;
namespace collections = foundation::Collections;
namespace automation = xaml::Automation;

struct uiTableModel {
	uiTableModelHandler *handler;
	std::vector<uiTable *> tables;
};

struct TableColumn {
	winrt::hstring title;
	enum class Kind { Text, Progress } kind;
	int modelColumn;
	int colorColumn;
	int fixedWidth = -1;
	double naturalWidth = 0;
};

struct uiTable {
	WinUIControl base;
	controls::Grid layout{nullptr};
	controls::Grid header{nullptr};
	controls::ListView list{nullptr};
	collections::IObservableVector<foundation::IInspectable> rows{nullptr};
	uiTableModel *model = nullptr;
	std::vector<TableColumn> columns;
	int backgroundColumn = -1;
	uint64_t nextRow = 0;
	double rasterizationScale = 1.0;
	uiTableSelectionMode mode = uiTableSelectionModeZeroOrOne;
	bool settingSelection = false;
	controls::ListView::ContainerContentChanging_revoker containerChanged;
	controls::ListView::SelectionChanged_revoker selectionChanged;
	xaml::FrameworkElement::Loaded_revoker loaded;
	xaml::XamlRoot::Changed_revoker rootChanged;
	void (*onSelectionChanged)(uiTable *, void *) = nullptr;
	void *selectionData = nullptr;
};

using CellValue = std::unique_ptr<uiTableValue, decltype(&uiFreeTableValue)>;

static void requireColumnType(uiTableModel *model, int column, uiTableValueType type)
{
	if (column < 0 || column >= uiprivTableModelNumColumns(model) ||
		uiprivTableModelColumnType(model, column) != type)
		uiprivUserBug("invalid model column for WinUI table");
}

static double scale(const uiTable *table)
{
	if (const auto root = table->layout.XamlRoot())
		return root.RasterizationScale();
	return 1.0;
}

static double width(const uiTable *table, const TableColumn &column)
{
	return column.fixedWidth < 0 ? column.naturalWidth : column.fixedWidth / scale(table);
}

static winrt::hstring cellText(uiTable *table, int row, int column)
{
	const CellValue value(uiprivTableModelCellValue(table->model, row, column), uiFreeTableValue);
	return winrt::to_hstring(uiTableValueString(value.get()));
}

static double measureText(const winrt::hstring &text, bool header)
{
	controls::TextBlock label;
	label.Text(text);
	if (header)
		label.FontWeight(winrt::Windows::UI::Text::FontWeight{600});
	const auto unlimited = std::numeric_limits<float>::infinity();
	label.Measure({unlimited, unlimited});
	return std::ceil(label.DesiredSize().Width) + 16.0;
}

static double naturalWidth(uiTable *table, const TableColumn &column)
{
	double result = measureText(column.title, true);

	if (column.kind == TableColumn::Kind::Progress)
		return (std::max)(result, 72.0);
	for (uint32_t row = 0; row < table->rows.Size(); row++)
		result = (std::max)(result, measureText(cellText(table, row, column.modelColumn), false));
	return result;
}

static winrt::Windows::UI::Color rgba(double r, double g, double b, double a)
{
	return {static_cast<uint8_t>(std::lround(a * 255)), static_cast<uint8_t>(std::lround(r * 255)),
		static_cast<uint8_t>(std::lround(g * 255)), static_cast<uint8_t>(std::lround(b * 255))};
}

static void appendGridCell(const controls::Grid &grid, const xaml::FrameworkElement &element, double cellWidth)
{
	auto tracks = grid.ColumnDefinitions();
	controls::ColumnDefinition track;
	track.Width({cellWidth, xaml::GridUnitType::Pixel});
	controls::Grid::SetColumn(element, tracks.Size());
	tracks.Append(track);
	grid.Children().Append(element);
}

static void populateRow(uiTable *table, const controls::Primitives::SelectorItem &container, int row)
{
	const auto presenter = container.ContentTemplateRoot().try_as<controls::ContentControl>();
	if (!presenter)
		return;

	controls::Grid grid;
	double r, g, b, a;
	std::wstring rowName;
	xaml::Media::Brush defaultText{nullptr};
	if (uiprivTableModelColorIfProvided(table->model, row, table->backgroundColumn, &r, &g, &b, &a)) {
		container.Background(xaml::Media::SolidColorBrush(rgba(r, g, b, a)));
		if (a >= 0.8) {
			const double lightness = 0.2126 * r + 0.7152 * g + 0.0722 * b;
			const double foreground = lightness > 0.55 ? 0.0 : 1.0;
			defaultText = xaml::Media::SolidColorBrush(rgba(foreground, foreground, foreground, 1));
		}
	} else {
		container.ClearValue(controls::Control::BackgroundProperty());
	}

	for (const TableColumn &column : table->columns) {
		xaml::FrameworkElement cell{nullptr};
		if (!rowName.empty())
			rowName += L", ";
		if (column.kind == TableColumn::Kind::Text) {
			controls::TextBlock label;
			const auto text = cellText(table, row, column.modelColumn);
			label.Text(text);
			rowName.append(text.c_str(), text.size());
			label.TextTrimming(xaml::TextTrimming::CharacterEllipsis);
			if (uiprivTableModelColorIfProvided(table->model, row, column.colorColumn, &r, &g, &b, &a))
				label.Foreground(xaml::Media::SolidColorBrush(rgba(r, g, b, a)));
			else if (defaultText)
				label.Foreground(defaultText);
			cell = label;
		} else {
			const CellValue value(uiprivTableModelCellValue(table->model, row, column.modelColumn), uiFreeTableValue);
			const int progressValue = uiTableValueInt(value.get());
			controls::ProgressBar progress;
			progress.IsIndeterminate(progressValue == -1);
			if (progressValue != -1) {
				progress.Value(progressValue);
				rowName += std::to_wstring(progressValue) + L"%";
			} else {
				rowName += L"In progress";
			}
			automation::AutomationProperties::SetName(progress, column.title);
			cell = progress;
		}
		cell.Margin({8, 4, 8, 4});
		cell.VerticalAlignment(xaml::VerticalAlignment::Center);
		appendGridCell(grid, cell, width(table, column));
	}

	container.Padding({0, 0, 0, 0});
	container.MinHeight(30);
	container.HorizontalContentAlignment(xaml::HorizontalAlignment::Stretch);
	automation::AutomationProperties::SetName(container, rowName);
	presenter.Content(grid);
}

static void refreshRow(uiTable *table, int row)
{
	const auto item = table->list.ContainerFromIndex(row).try_as<controls::Primitives::SelectorItem>();
	if (item)
		populateRow(table, item, row);
}

static void refreshRealizedRows(uiTable *table, int start)
{
	const auto panel = table->list.ItemsPanelRoot().try_as<controls::ItemsStackPanel>();
	if (!panel)
		return;
	const auto first = (std::max)(start, panel.FirstCacheIndex());
	const auto last = (std::min)(static_cast<int>(table->rows.Size()) - 1, panel.LastCacheIndex());
	for (int row = first; row <= last; row++)
		refreshRow(table, row);
}

static void layoutColumns(uiTable *table)
{
	table->header.Children().Clear();
	table->header.ColumnDefinitions().Clear();
	for (const TableColumn &column : table->columns) {
		controls::TextBlock label;
		label.Text(column.title);
		label.FontWeight(winrt::Windows::UI::Text::FontWeight{600});
		label.TextTrimming(xaml::TextTrimming::CharacterEllipsis);
		label.Margin({8, 4, 8, 4});
		automation::AutomationProperties::SetHeadingLevel(label, automation::Peers::AutomationHeadingLevel::Level1);
		appendGridCell(table->header, label, width(table, column));
	}
	refreshRealizedRows(table, 0);
}

static std::vector<int> selectedRows(const uiTable *table)
{
	std::vector<int> selected;
	for (const auto &item : table->list.SelectedItems()) {
		uint32_t row;
		if (table->rows.IndexOf(item, row))
			selected.push_back(row);
	}
	std::sort(selected.begin(), selected.end());
	return selected;
}

static bool compatibleSelection(uiTableSelectionMode mode, int count)
{
	if (mode == uiTableSelectionModeNone)
		return count == 0;
	if (mode == uiTableSelectionModeZeroOrMany)
		return true;
	return count <= 1;
}

static void setSelection(uiTable *table, const int *rows, int numRows)
{
	WinUIEventGuard guard(table->settingSelection);
	if (table->mode == uiTableSelectionModeZeroOrMany) {
		const auto selected = table->list.SelectedItems();
		selected.Clear();
		for (int i = 0; i < numRows; i++) {
			const auto item = table->rows.GetAt(rows[i]);
			uint32_t existing;
			if (!selected.IndexOf(item, existing))
				selected.Append(item);
		}
	} else {
		table->list.SelectedIndex(numRows == 0 ? -1 : rows[0]);
	}
}

static void destroyTable(uiControl *control)
{
	auto *table = uiTable(control);
	if (table->base.parent != nullptr)
		uiprivUserBug("detach a WinUI table from its parent before destroying it");
	table->containerChanged.revoke();
	table->selectionChanged.revoke();
	table->loaded.revoke();
	table->rootChanged.revoke();
	auto &tables = table->model->tables;
	tables.erase(std::find(tables.begin(), tables.end(), table));
	uiprivWinUIDestroyChild(table);
}

uiTableModel *uiNewTableModel(uiTableModelHandler *handler)
{
	return new uiTableModel{handler, {}};
}

void uiFreeTableModel(uiTableModel *model)
{
	if (!model->tables.empty())
		uiprivUserBug("free all tables using the model before freeing the model");
	delete model;
}

uiTableModelHandler *uiprivTableModelHandler(uiTableModel *model)
{
	return model->handler;
}

void uiTableModelRowInserted(uiTableModel *model, int newIndex)
{
	const int count = uiprivTableModelNumRows(model);
	if (newIndex < 0 || newIndex >= count)
		uiprivUserBug("inserted table row is out of range");
	for (auto *table : model->tables) {
		if (static_cast<int>(table->rows.Size()) != count - 1)
			uiprivUserBug("update the table model before reporting a row insertion");
		WinUIEventGuard guard(table->settingSelection);
		table->rows.InsertAt(newIndex, winrt::box_value(++table->nextRow));
		refreshRealizedRows(table, newIndex);
	}
}

void uiTableModelRowChanged(uiTableModel *model, int index)
{
	if (index < 0 || index >= uiprivTableModelNumRows(model))
		uiprivUserBug("changed table row is out of range");
	for (auto *table : model->tables)
		refreshRow(table, index);
}

void uiTableModelRowDeleted(uiTableModel *model, int oldIndex)
{
	const int count = uiprivTableModelNumRows(model);
	if (oldIndex < 0 || oldIndex > count)
		uiprivUserBug("deleted table row is out of range");
	for (auto *table : model->tables) {
		if (static_cast<int>(table->rows.Size()) != count + 1)
			uiprivUserBug("update the table model before reporting a row deletion");
		WinUIEventGuard guard(table->settingSelection);
		table->rows.RemoveAt(oldIndex);
		refreshRealizedRows(table, oldIndex);
	}
}

uiTable *uiNewTable(uiTableParams *params)
{
	if (params->Model == nullptr)
		uiprivUserBug("a table requires a model");
	if (params->RowBackgroundColorModelColumn != -1)
		requireColumnType(params->Model, params->RowBackgroundColorModelColumn, uiTableValueTypeColor);

	controls::Grid layout, header;
	controls::ListView list;
	controls::ScrollViewer scroll;
	controls::RowDefinition headerRow, listRow;

	headerRow.Height({1, xaml::GridUnitType::Auto});
	listRow.Height({1, xaml::GridUnitType::Star});
	layout.RowDefinitions().Append(headerRow);
	layout.RowDefinitions().Append(listRow);
	layout.Children().Append(header);
	controls::Grid::SetRow(list, 1);
	layout.Children().Append(list);
	scroll.HorizontalScrollMode(controls::ScrollMode::Enabled);
	scroll.HorizontalScrollBarVisibility(controls::ScrollBarVisibility::Auto);
	scroll.VerticalScrollMode(controls::ScrollMode::Disabled);
	scroll.VerticalScrollBarVisibility(controls::ScrollBarVisibility::Disabled);
	scroll.HorizontalContentAlignment(xaml::HorizontalAlignment::Stretch);
	scroll.Content(layout);
	scroll.IsTabStop(false);
	automation::AutomationProperties::SetName(list, L"Table");

	auto *table = uiprivWinUINewControl<struct uiTable>(uiTableSignature, "uiTable");
	table->layout = layout;
	table->header = header;
	table->list = list;
	table->model = params->Model;
	table->backgroundColumn = params->RowBackgroundColorModelColumn;
	table->rows = winrt::single_threaded_observable_vector<foundation::IInspectable>();
	const int count = uiprivTableModelNumRows(table->model);
	for (int i = 0; i < count; i++)
		table->rows.Append(winrt::box_value(++table->nextRow));
	list.ItemTemplate(xaml::Markup::XamlReader::Load(LR"(
		<DataTemplate xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation">
			<ContentControl HorizontalContentAlignment="Stretch" IsTabStop="False" />
		</DataTemplate>)").as<xaml::DataTemplate>());
	list.SelectionMode(controls::ListViewSelectionMode::Single);
	table->containerChanged = list.ContainerContentChanging(winrt::auto_revoke,
		[table](auto const &, auto const &args) {
			if (!args.InRecycleQueue())
				populateRow(table, args.ItemContainer(), args.ItemIndex());
		});
	table->selectionChanged = list.SelectionChanged(winrt::auto_revoke, [table](auto const &, auto const &args) {
		if (table->settingSelection)
			return;
		if (table->mode == uiTableSelectionModeOne && table->list.SelectedIndex() < 0 &&
			args.RemovedItems().Size() != 0) {
			uint32_t row;
			if (table->rows.IndexOf(args.RemovedItems().GetAt(0), row)) {
				const int oldRow = row;
				setSelection(table, &oldRow, 1);
				return;
			}
		}
		uiprivWinUIInvokeCallback(table, table->onSelectionChanged, table->selectionData);
	});
	table->loaded = layout.Loaded(winrt::auto_revoke, [table](auto const &, auto const &) {
		const auto root = table->layout.XamlRoot();
		table->rasterizationScale = root.RasterizationScale();
		table->rootChanged = root.Changed(winrt::auto_revoke, [table](auto const &sender, auto const &) {
			const auto currentScale = sender.RasterizationScale();
			if (currentScale != table->rasterizationScale) {
				table->rasterizationScale = currentScale;
				layoutColumns(table);
			}
		});
		layoutColumns(table);
	});
	list.ItemsSource(table->rows);
	table->model->tables.push_back(table);
	uiprivWinUIInitChild(table->base, scroll, destroyTable);
	return table;
}

static void appendColumn(uiTable *table, const char *title, TableColumn::Kind kind, int modelColumn, int colorColumn)
{
	requireColumnType(table->model, modelColumn,
		kind == TableColumn::Kind::Text ? uiTableValueTypeString : uiTableValueTypeInt);
	if (colorColumn != -1)
		requireColumnType(table->model, colorColumn, uiTableValueTypeColor);
	TableColumn column{winrt::to_hstring(title), kind, modelColumn, colorColumn};
	column.naturalWidth = naturalWidth(table, column);
	table->columns.push_back(std::move(column));
	layoutColumns(table);
}

void uiTableAppendTextColumn(uiTable *table, const char *name, int textModelColumn, int textEditableModelColumn,
	uiTableTextColumnOptionalParams *textParams)
{
	if (textEditableModelColumn != uiTableModelColumnNeverEditable)
		uiprivUserBug("WinUI table text columns are read-only");
	appendColumn(table, name, TableColumn::Kind::Text, textModelColumn,
		textParams != nullptr ? textParams->ColorModelColumn : -1);
}

void uiTableAppendProgressBarColumn(uiTable *table, const char *name, int progressModelColumn)
{
	appendColumn(table, name, TableColumn::Kind::Progress, progressModelColumn, -1);
}

int uiTableHeaderVisible(uiTable *table)
{
	return table->header.Visibility() == xaml::Visibility::Visible;
}

void uiTableHeaderSetVisible(uiTable *table, int visible)
{
	table->header.Visibility(visible ? xaml::Visibility::Visible : xaml::Visibility::Collapsed);
}

int uiTableColumnWidth(uiTable *table, int column)
{
	if (column < 0 || static_cast<size_t>(column) >= table->columns.size())
		uiprivUserBug("table column is out of range");
	return static_cast<int>(std::lround(width(table, table->columns[column]) * scale(table)));
}

void uiTableColumnSetWidth(uiTable *table, int column, int widthInPixels)
{
	if (column < 0 || static_cast<size_t>(column) >= table->columns.size() || widthInPixels < -1)
		uiprivUserBug("invalid table column width");
	auto &settings = table->columns[column];
	settings.fixedWidth = widthInPixels;
	if (widthInPixels == -1)
		settings.naturalWidth = naturalWidth(table, settings);
	layoutColumns(table);
}

uiTableSelectionMode uiTableGetSelectionMode(uiTable *table)
{
	return table->mode;
}

void uiTableSetSelectionMode(uiTable *table, uiTableSelectionMode mode)
{
	if (mode < uiTableSelectionModeNone || mode > uiTableSelectionModeZeroOrMany)
		uiprivUserBug("invalid table selection mode");
	if (mode == table->mode)
		return;

	const auto selected = selectedRows(table);
	WinUIEventGuard guard(table->settingSelection);
	table->mode = mode;
	table->list.SelectionMode(mode == uiTableSelectionModeNone ? controls::ListViewSelectionMode::None :
		mode == uiTableSelectionModeZeroOrMany ? controls::ListViewSelectionMode::Extended :
		controls::ListViewSelectionMode::Single);
	const int count = static_cast<int>(selected.size());
	setSelection(table, selected.data(), compatibleSelection(mode, count) ? count : 0);
}

void uiTableOnSelectionChanged(uiTable *table, void (*callback)(uiTable *, void *), void *data)
{
	table->onSelectionChanged = callback;
	table->selectionData = data;
}

uiTableSelection *uiTableGetSelection(uiTable *table)
{
	const auto selected = selectedRows(table);
	auto *result = static_cast<uiTableSelection *>(uiprivAlloc(sizeof(uiTableSelection), "uiTableSelection"));
	result->NumRows = static_cast<int>(selected.size());
	result->Rows = nullptr;
	if (!selected.empty()) {
		result->Rows = static_cast<int *>(uiprivAlloc(selected.size() * sizeof(int), "selected table rows"));
		std::copy(selected.begin(), selected.end(), result->Rows);
	}
	return result;
}

void uiTableSetSelection(uiTable *table, uiTableSelection *selection)
{
	const int count = selection->NumRows;
	if (count < 0 || (count > 0 && selection->Rows == nullptr))
		uiprivUserBug("invalid table selection");
	if (!compatibleSelection(table->mode, count))
		return;
	for (int i = 0; i < count; i++)
		if (selection->Rows[i] < 0 || static_cast<uint32_t>(selection->Rows[i]) >= table->rows.Size())
			uiprivUserBug("selected table row is out of range");
	setSelection(table, selection->Rows, count);
}
