#include "control.hpp"
#include <algorithm>
#include <cmath>
#include <winrt/Windows.Globalization.NumberFormatting.h>
#include <winrt/Microsoft.UI.Input.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>

namespace input = xaml::Input;
namespace primitives = controls::Primitives;

struct uiSpinbox {
	WinUIControl base;
	controls::NumberBox native{nullptr};
	winrt::event_token changed{};
	void (*callback)(uiSpinbox *, void *) = nullptr;
	void *data = nullptr;
	int value = 0;
	bool settingValue = false;
};

struct uiSlider {
	WinUIControl base;
	controls::Slider native{nullptr};
	winrt::event_token changed{};
	winrt::Windows::Foundation::IInspectable pressed{nullptr};
	winrt::Windows::Foundation::IInspectable released{nullptr};
	winrt::Windows::Foundation::IInspectable canceled{nullptr};
	void (*onChanged)(uiSlider *, void *) = nullptr;
	void *changedData = nullptr;
	void (*onReleased)(uiSlider *, void *) = nullptr;
	void *releasedData = nullptr;
	uint32_t pointerId = 0;
	bool tracking = false;
	bool settingValue = false;
};

struct uiProgressBar {
	WinUIControl base;
	controls::ProgressBar native{nullptr};
};

template<typename T>
static void setRange(const T &range, int min, int max)
{
	if (min > range.Maximum()) {
		range.Maximum(max);
		range.Minimum(min);
	} else {
		range.Minimum(min);
		range.Maximum(max);
	}
}

static void destroySpinbox(uiControl *control)
{
	uiSpinbox *spinbox = uiSpinbox(control);

	spinbox->native.ValueChanged(spinbox->changed);
	uiprivWinUIDestroyChild(spinbox);
}

uiSpinbox *uiNewSpinbox(int min, int max)
{
	controls::NumberBox native;
	winrt::Windows::Globalization::NumberFormatting::DecimalFormatter formatter;

	if (min > max)
		std::swap(min, max);
	formatter.FractionDigits(0);
	native.NumberFormatter(formatter);
	native.SmallChange(1.0);
	native.SpinButtonPlacementMode(controls::NumberBoxSpinButtonPlacementMode::Inline);
	setRange(native, min, max);
	native.Value(min);

	uiSpinbox *spinbox = uiprivWinUINewControl<struct uiSpinbox>(uiSpinboxSignature, "uiSpinbox");
	spinbox->native = native;
	spinbox->value = min;
	uiprivWinUIInitChild(spinbox->base, native, destroySpinbox);
	spinbox->changed = native.ValueChanged([spinbox](auto const &sender, auto const &args) {
		if (spinbox->settingValue)
			return;

		const double entered = args.NewValue();
		const int previous = spinbox->value;
		const int value = std::isfinite(entered) ?
			static_cast<int>(std::clamp(std::round(entered), sender.Minimum(), sender.Maximum())) :
			previous;

		spinbox->value = value;
		if (entered != value) {
			WinUIEventGuard guard(spinbox->settingValue);
			sender.Value(value);
		}
		if (previous != value)
			uiprivWinUIInvokeCallback(spinbox, spinbox->callback, spinbox->data);
	});
	return spinbox;
}

int uiSpinboxValue(uiSpinbox *spinbox)
{
	return spinbox->value;
}

void uiSpinboxSetValue(uiSpinbox *spinbox, int value)
{
	WinUIEventGuard guard(spinbox->settingValue);

	spinbox->value = std::clamp(value, static_cast<int>(spinbox->native.Minimum()),
		static_cast<int>(spinbox->native.Maximum()));
	spinbox->native.Value(spinbox->value);
}

void uiSpinboxOnChanged(uiSpinbox *spinbox, void (*callback)(uiSpinbox *, void *), void *data)
{
	spinbox->callback = callback;
	spinbox->data = data;
}

static void destroySlider(uiControl *control)
{
	uiSlider *slider = uiSlider(control);

	slider->native.ValueChanged(slider->changed);
	slider->native.RemoveHandler(xaml::UIElement::PointerPressedEvent(), slider->pressed);
	slider->native.RemoveHandler(xaml::UIElement::PointerReleasedEvent(), slider->released);
	slider->native.RemoveHandler(xaml::UIElement::PointerCanceledEvent(), slider->canceled);
	uiprivWinUIDestroyChild(slider);
}

uiSlider *uiNewSlider(int min, int max)
{
	controls::Slider native;

	if (min > max)
		std::swap(min, max);
	setRange(native, min, max);
	native.Value(min);
	native.StepFrequency(1.0);
	native.SnapsTo(primitives::SliderSnapsTo::StepValues);
	native.IsThumbToolTipEnabled(true);

	uiSlider *slider = uiprivWinUINewControl<struct uiSlider>(uiSliderSignature, "uiSlider");
	slider->native = native;
	uiprivWinUIInitChild(slider->base, native, destroySlider);
	slider->changed = native.ValueChanged([slider](auto const &, auto const &) {
		if (!slider->settingValue)
			uiprivWinUIInvokeCallback(slider, slider->onChanged, slider->changedData);
	});
	slider->pressed = winrt::box_value(input::PointerEventHandler([slider](auto const &, auto const &args) {
		const auto pointer = args.Pointer();
		if (pointer.PointerDeviceType() == winrt::Microsoft::UI::Input::PointerDeviceType::Mouse &&
			!args.GetCurrentPoint(slider->native).Properties().IsLeftButtonPressed())
			return;
		slider->tracking = true;
		slider->pointerId = pointer.PointerId();
	}));
	slider->released = winrt::box_value(input::PointerEventHandler([slider](auto const &, auto const &args) {
		if (!slider->tracking || slider->pointerId != args.Pointer().PointerId())
			return;
		slider->tracking = false;
		uiprivWinUIInvokeCallback(slider, slider->onReleased, slider->releasedData);
	}));
	slider->canceled = winrt::box_value(input::PointerEventHandler([slider](auto const &, auto const &args) {
		if (slider->pointerId == args.Pointer().PointerId())
			slider->tracking = false;
	}));
	native.AddHandler(xaml::UIElement::PointerPressedEvent(), slider->pressed, true);
	native.AddHandler(xaml::UIElement::PointerReleasedEvent(), slider->released, true);
	native.AddHandler(xaml::UIElement::PointerCanceledEvent(), slider->canceled, true);
	return slider;
}

int uiSliderValue(uiSlider *slider)
{
	return static_cast<int>(std::round(slider->native.Value()));
}

void uiSliderSetValue(uiSlider *slider, int value)
{
	WinUIEventGuard guard(slider->settingValue);

	slider->native.Value(std::clamp(static_cast<double>(value), slider->native.Minimum(),
		slider->native.Maximum()));
}

int uiSliderHasToolTip(uiSlider *slider)
{
	return slider->native.IsThumbToolTipEnabled();
}

void uiSliderSetHasToolTip(uiSlider *slider, int hasToolTip)
{
	slider->native.IsThumbToolTipEnabled(hasToolTip != 0);
}

void uiSliderOnChanged(uiSlider *slider, void (*callback)(uiSlider *, void *), void *data)
{
	slider->onChanged = callback;
	slider->changedData = data;
}

void uiSliderOnReleased(uiSlider *slider, void (*callback)(uiSlider *, void *), void *data)
{
	slider->onReleased = callback;
	slider->releasedData = data;
}

void uiSliderSetRange(uiSlider *slider, int min, int max)
{
	if (min > max)
		std::swap(min, max);

	const int previous = uiSliderValue(slider);
	const int value = std::clamp(previous, min, max);
	{
		WinUIEventGuard guard(slider->settingValue);
		setRange(slider->native, min, max);
		slider->native.Value(value);
	}
	if (value != previous)
		uiprivWinUIInvokeCallback(slider, slider->onChanged, slider->changedData);
}

uiProgressBar *uiNewProgressBar(void)
{
	controls::ProgressBar native;

	native.Minimum(0.0);
	native.Maximum(100.0);
	native.Value(0.0);
	uiProgressBar *progress = uiprivWinUINewControl<struct uiProgressBar>(uiProgressBarSignature,
		"uiProgressBar");
	progress->native = native;
	uiprivWinUIInitChild(progress->base, native, [](uiControl *control) {
		uiprivWinUIDestroyChild(uiProgressBar(control));
	});
	return progress;
}

int uiProgressBarValue(uiProgressBar *progress)
{
	return progress->native.IsIndeterminate() ? -1 : static_cast<int>(progress->native.Value());
}

void uiProgressBarSetValue(uiProgressBar *progress, int value)
{
	if (value < -1 || value > 100)
		uiprivUserBug("Value %d is out of range for uiProgressBars.", value);

	progress->native.IsIndeterminate(value == -1);
	if (value >= 0)
		progress->native.Value(value);
}
