#include "control.hpp"
#include "bitmap.hpp"
#include "../windows/image.hpp"
#include <vector>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Windows.Foundation.Collections.h>

struct uiToolbarItem {
	uiToolbar *toolbar;
	controls::AppBarButton button{nullptr};
	controls::AppBarToggleButton toggle{nullptr};
	controls::ImageIcon icon{nullptr};
	imaging::WriteableBitmap normalBitmap{nullptr};
	imaging::WriteableBitmap denseBitmap{nullptr};
	winrt::hstring text;
	winrt::hstring tooltip;
	void (*onClicked)(uiToolbarItem *, void *) = nullptr;
	void *clickData = nullptr;
	bool enabled = true;
	bool settingChecked = false;
	controls::Primitives::ButtonBase::Click_revoker clicked;
	controls::Primitives::ToggleButton::Checked_revoker checked;
	controls::Primitives::ToggleButton::Unchecked_revoker unchecked;

	controls::Control control() const
	{
		return toggle ? controls::Control(toggle) : controls::Control(button);
	}
};

struct uiToolbar {
	controls::CommandBar native;
	std::vector<std::unique_ptr<uiToolbarItem>> items;
	uiToolbarDisplayMode mode = uiToolbarDisplayModeIconAndTextVertical;
	uiWindow *window = nullptr;
	bool sealed = false;
	bool highDensity = false;
	xaml::FrameworkElement::Loaded_revoker loaded;
	xaml::FrameworkElement::Unloaded_revoker unloaded;
	xaml::XamlRoot::Changed_revoker rootChanged;
};

static imaging::WriteableBitmap toolbarBitmap(IWICBitmap *source)
{
	if (source == nullptr)
		return nullptr;
	UINT width, height;
	winrt::check_hresult(source->GetSize(&width, &height));
	imaging::WriteableBitmap bitmap(static_cast<int>(width), static_cast<int>(height));
	uiprivWinUIUpdateBitmap(source, bitmap);
	return bitmap;
}

static void applyItemDisplay(uiToolbarItem *item)
{
	const auto mode = item->toolbar->mode;
	const auto icon = mode == uiToolbarDisplayModeTextOnly ? nullptr : item->icon;
	const auto label = mode == uiToolbarDisplayModeIconOnly && icon ?
		controls::CommandBarLabelPosition::Collapsed : controls::CommandBarLabelPosition::Default;
	if (item->toggle) {
		item->toggle.Icon(icon);
		item->toggle.LabelPosition(label);
	} else {
		item->button.Icon(icon);
		item->button.LabelPosition(label);
	}
}

static void updateDensity(uiToolbar *toolbar, double scale)
{
	const bool highDensity = scale > 1.0;
	if (highDensity == toolbar->highDensity)
		return;
	toolbar->highDensity = highDensity;
	for (const auto &item : toolbar->items) {
		if (item->icon)
			item->icon.Source(highDensity ? item->denseBitmap : item->normalBitmap);
	}
}

uiToolbar *uiNewToolbar(void)
{
	auto owner = std::make_unique<uiToolbar>();
	auto *toolbar = owner.get();
	const auto native = toolbar->native;
	native.HorizontalAlignment(xaml::HorizontalAlignment::Left);
	native.DefaultLabelPosition(controls::CommandBarDefaultLabelPosition::Bottom);
	native.OverflowButtonVisibility(controls::CommandBarOverflowButtonVisibility::Auto);
	xaml::Automation::AutomationProperties::SetName(native, L"Toolbar");
	toolbar->loaded = native.Loaded(winrt::auto_revoke, [toolbar](auto const &sender, auto const &) {
		const auto root = sender.template as<xaml::FrameworkElement>().XamlRoot();
		if (!root)
			return;
		updateDensity(toolbar, root.RasterizationScale());
		toolbar->rootChanged = root.Changed(winrt::auto_revoke, [toolbar](auto const &sender, auto const &) {
			updateDensity(toolbar, sender.RasterizationScale());
		});
	});
	toolbar->unloaded = native.Unloaded(winrt::auto_revoke, [toolbar](auto const &, auto const &) {
		toolbar->rootChanged.revoke();
	});
	return owner.release();
}

void uiFreeToolbar(uiToolbar *toolbar)
{
	if (toolbar == nullptr || toolbar->window != nullptr)
		uiprivUserBug("free a toolbar only after detaching it from its window");
	const auto release = +[](void *data) { delete static_cast<uiToolbar *>(data); };
	if (!uiprivUserCallbackDeferFree(toolbar, release))
		release(toolbar);
}

void uiprivWinUIVerifyToolbarAttachment(uiToolbar *toolbar, uiWindow *window)
{
	if (toolbar != nullptr && toolbar->window != nullptr && toolbar->window != window)
		uiprivUserBug("a toolbar cannot be attached to more than one window");
}

void uiprivWinUIDetachToolbar(uiToolbar *toolbar)
{
	toolbar->rootChanged.revoke();
	toolbar->window = nullptr;
}

controls::CommandBar uiprivWinUIAttachToolbar(uiToolbar *toolbar, uiWindow *window)
{
	toolbar->window = window;
	toolbar->sealed = true;
	return toolbar->native;
}

uiToolbarDisplayMode uiToolbarGetDisplayMode(uiToolbar *toolbar)
{
	return toolbar->mode;
}

void uiToolbarSetDisplayMode(uiToolbar *toolbar, uiToolbarDisplayMode mode)
{
	if (mode < uiToolbarDisplayModeIconOnly || mode > uiToolbarDisplayModeTextOnly)
		uiprivUserBug("invalid toolbar display mode %d", static_cast<int>(mode));
	toolbar->mode = mode;
	toolbar->native.DefaultLabelPosition(mode == uiToolbarDisplayModeIconAndTextVertical ?
		controls::CommandBarDefaultLabelPosition::Bottom : controls::CommandBarDefaultLabelPosition::Right);
	for (const auto &item : toolbar->items)
		applyItemDisplay(item.get());
}

static void checkCanAppend(uiToolbar *toolbar)
{
	if (toolbar == nullptr || toolbar->sealed)
		uiprivUserBug("append toolbar items before attaching the toolbar for the first time");
}

static void toolbarItemClicked(uiToolbarItem *item)
{
	if (item->settingChecked || item->toolbar->window == nullptr || item->onClicked == nullptr)
		return;
	if (WinUIUserCallback scope{uiControl(item->toolbar->window)}; scope)
		item->onClicked(item, item->clickData);
}

static uiToolbarItem *appendToolbarItem(uiToolbar *toolbar, const char *text, uiImage *icon, bool toggle)
{
	checkCanAppend(toolbar);
	auto owner = std::make_unique<uiToolbarItem>();
	auto *item = owner.get();
	item->toolbar = toolbar;
	const auto onClicked = [item](auto const &, auto const &) { toolbarItemClicked(item); };
	if (toggle) {
		item->toggle = controls::AppBarToggleButton();
		item->checked = item->toggle.Checked(winrt::auto_revoke, onClicked);
		item->unchecked = item->toggle.Unchecked(winrt::auto_revoke, onClicked);
	} else {
		item->button = controls::AppBarButton();
		item->clicked = item->button.Click(winrt::auto_revoke, onClicked);
	}
	uiToolbarItemSetText(item, text);
	uiToolbarItemSetIcon(item, icon);
	toolbar->items.push_back(std::move(owner));
	toolbar->native.PrimaryCommands().Append(item->control().as<controls::ICommandBarElement>());
	return item;
}

uiToolbarItem *uiToolbarAppendButton(uiToolbar *toolbar, const char *text, uiImage *icon)
{
	return appendToolbarItem(toolbar, text, icon, false);
}

uiToolbarItem *uiToolbarAppendToggleButton(uiToolbar *toolbar, const char *text, uiImage *icon)
{
	return appendToolbarItem(toolbar, text, icon, true);
}

void uiToolbarAppendSeparator(uiToolbar *toolbar)
{
	checkCanAppend(toolbar);
	toolbar->native.PrimaryCommands().Append(controls::AppBarSeparator());
}

char *uiToolbarItemText(uiToolbarItem *item)
{
	return uiprivWinUICopyText(winrt::to_string(item->text));
}

void uiToolbarItemSetText(uiToolbarItem *item, const char *text)
{
	if (text == nullptr)
		uiprivUserBug("a toolbar item requires a label");
	item->text = winrt::to_hstring(text);
	if (item->toggle)
		item->toggle.Label(item->text);
	else
		item->button.Label(item->text);
	xaml::Automation::AutomationProperties::SetName(item->control(), item->text);
}

void uiToolbarItemSetIcon(uiToolbarItem *item, uiImage *image)
{
	IWICBitmap *normal = image == nullptr ? nullptr : uiprivImageForPixelSize(image, 16, 16);
	IWICBitmap *dense = image == nullptr ? nullptr : uiprivImageForPixelSize(image, 32, 32);
	item->normalBitmap = toolbarBitmap(normal);
	item->denseBitmap = dense == normal ? item->normalBitmap : toolbarBitmap(dense);
	if (item->normalBitmap) {
		item->icon = controls::ImageIcon();
		item->icon.Source(item->toolbar->highDensity ? item->denseBitmap : item->normalBitmap);
	} else {
		item->icon = nullptr;
	}
	applyItemDisplay(item);
}

char *uiToolbarItemTooltip(uiToolbarItem *item)
{
	return uiprivWinUICopyText(winrt::to_string(item->tooltip));
}

void uiToolbarItemSetTooltip(uiToolbarItem *item, const char *tooltip)
{
	if (tooltip == nullptr)
		uiprivUserBug("a toolbar tooltip requires a string");
	item->tooltip = winrt::to_hstring(tooltip);
	const auto control = item->control();
	controls::ToolTipService::SetToolTip(control, item->tooltip.empty() ? nullptr : winrt::box_value(item->tooltip));
	xaml::Automation::AutomationProperties::SetHelpText(control, item->tooltip);
}

int uiToolbarItemEnabled(uiToolbarItem *item)
{
	return item->enabled;
}

void uiToolbarItemEnable(uiToolbarItem *item)
{
	item->enabled = true;
	item->control().IsEnabled(true);
}

void uiToolbarItemDisable(uiToolbarItem *item)
{
	item->enabled = false;
	item->control().IsEnabled(false);
}

void uiToolbarItemOnClicked(uiToolbarItem *item, void (*callback)(uiToolbarItem *, void *), void *data)
{
	if (callback == nullptr)
		uiprivUserBug("a toolbar item requires a click callback");
	item->onClicked = callback;
	item->clickData = data;
}

int uiToolbarItemChecked(uiToolbarItem *item)
{
	if (!item->toggle)
		uiprivUserBug("only toggle toolbar items have a checked state");
	const auto checked = item->toggle.IsChecked();
	return checked && checked.Value();
}

void uiToolbarItemSetChecked(uiToolbarItem *item, int checked)
{
	if (!item->toggle)
		uiprivUserBug("only toggle toolbar items have a checked state");
	WinUIEventGuard guard(item->settingChecked);
	item->toggle.IsChecked(checked != 0);
}
