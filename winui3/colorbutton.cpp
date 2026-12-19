#include "control.hpp"
#include <algorithm>
#include <cmath>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.h>

using winrt::Windows::UI::Color;

struct ColorChannels {
	double red;
	double green;
	double blue;
	double alpha;
};

struct uiColorButton {
	WinUIControl base;
	controls::Button native{nullptr};
	controls::ColorPicker picker{nullptr};
	controls::Flyout flyout{nullptr};
	xaml::Media::SolidColorBrush swatch{nullptr};
	controls::Flyout::Opening_revoker opening;
	controls::Button::Click_revoker accept;
	controls::Button::Click_revoker cancel;
	ColorChannels value{0, 0, 0, 1};
	void (*onChanged)(uiColorButton *, void *) = nullptr;
	void *data = nullptr;
};

static double clampChannel(double value)
{
	return std::isnan(value) ? 0.0 : std::clamp(value, 0.0, 1.0);
}

static uint8_t channelByte(double value)
{
	return static_cast<uint8_t>(std::round(value * 255));
}

static Color toColor(const ColorChannels &channels)
{
	return {channelByte(channels.alpha), channelByte(channels.red),
		channelByte(channels.green), channelByte(channels.blue)};
}

static double readChannel(uint8_t selected, uint8_t original, double fullPrecision)
{
	return selected == original ? fullPrecision : selected / 255.0;
}

static void refreshColor(uiColorButton *button)
{
	const Color color = toColor(button->value);
	button->swatch.Color(color);
	button->picker.Color(color);
}

static void destroyColorButton(uiControl *control)
{
	auto *button = uiColorButton(control);

	button->flyout.Hide();
	button->native.Flyout(nullptr);
	uiprivWinUIDestroyChild(button);
}

uiColorButton *uiNewColorButton(void)
{
	controls::Button native, accept, cancel;
	controls::Border swatch;
	controls::StackPanel content, actions;
	controls::ScrollViewer scroll;
	controls::Flyout flyout;
	controls::ColorPicker picker;
	auto *button = uiprivWinUINewControl<struct uiColorButton>(uiColorButtonSignature, "uiColorButton");

	button->native = native;
	button->picker = picker;
	button->flyout = flyout;
	button->swatch = xaml::Media::SolidColorBrush(toColor(button->value));
	swatch.Background(button->swatch);
	swatch.BorderBrush(uiprivWinUIOutlineBrush());
	swatch.BorderThickness({1, 1, 1, 1});
	swatch.Width(44);
	swatch.Height(16);
	native.Content(swatch);
	xaml::Automation::AutomationProperties::SetName(native, L"Color");
	uiprivWinUIInitChild(button->base, native, destroyColorButton);

	picker.IsAlphaEnabled(true);
	picker.IsAlphaSliderVisible(true);
	picker.IsAlphaTextInputVisible(true);
	refreshColor(button);
	accept.Content(winrt::box_value(L"OK"));
	cancel.Content(winrt::box_value(L"Cancel"));
	actions.Orientation(controls::Orientation::Horizontal);
	actions.HorizontalAlignment(xaml::HorizontalAlignment::Right);
	actions.Spacing(8);
	actions.Children().Append(accept);
	actions.Children().Append(cancel);
	content.Spacing(12);
	scroll.Content(picker);
	scroll.MaxHeight(320);
	content.Children().Append(scroll);
	content.Children().Append(actions);
	flyout.Content(content);
	flyout.Placement(controls::Primitives::FlyoutPlacementMode::Right);
	native.Flyout(flyout);

	button->opening = flyout.Opening(winrt::auto_revoke, [button, scroll](auto const &, auto const &) {
		if (auto root = button->native.XamlRoot())
			scroll.MaxHeight(std::clamp(static_cast<double>(root.Size().Height) - 100.0, 0.0, 320.0));
		button->picker.Color(toColor(button->value));
	});
	button->cancel = cancel.Click(winrt::auto_revoke, [button](auto const &, auto const &) {
		button->flyout.Hide();
	});
	button->accept = accept.Click(winrt::auto_revoke, [button](auto const &, auto const &) {
		const Color original = toColor(button->value);
		const Color selected = button->picker.Color();

		button->flyout.Hide();
		if (selected == original)
			return;
		auto &value = button->value;
		value = {
			readChannel(selected.R, original.R, value.red),
			readChannel(selected.G, original.G, value.green),
			readChannel(selected.B, original.B, value.blue),
			readChannel(selected.A, original.A, value.alpha),
		};
		button->swatch.Color(selected);
		uiprivWinUIInvokeCallback(button, button->onChanged, button->data);
	});
	return button;
}

void uiColorButtonColor(uiColorButton *button, double *r, double *g, double *b, double *a)
{
	*r = button->value.red;
	*g = button->value.green;
	*b = button->value.blue;
	*a = button->value.alpha;
}

void uiColorButtonSetColor(uiColorButton *button, double r, double g, double b, double a)
{
	button->value = {clampChannel(r), clampChannel(g), clampChannel(b), clampChannel(a)};
	refreshColor(button);
}

void uiColorButtonOnChanged(uiColorButton *button, void (*callback)(uiColorButton *, void *), void *data)
{
	button->onChanged = callback;
	button->data = data;
}
