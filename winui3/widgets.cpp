#include "control.hpp"
#include <cmath>
#include <string_view>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>

struct uiButton {
	WinUIControl base;
	controls::Button native{nullptr};
	winrt::event_token clicked{};
	void (*callback)(uiButton *, void *) = nullptr;
	void *data = nullptr;
};

struct uiLabel {
	WinUIControl base;
	controls::TextBlock native{nullptr};
};

struct uiEntry {
	WinUIControl base;
	controls::TextBox textBox{nullptr};
	controls::PasswordBox passwordBox{nullptr};
	controls::Border passwordHost{nullptr};
	controls::TextBox maskedText{nullptr};
	winrt::event_token changed{};
	void (*callback)(uiEntry *, void *) = nullptr;
	void *data = nullptr;
	bool settingText = false;
	bool passwordReadOnly = false;
};

struct uiCheckbox {
	WinUIControl base;
	controls::CheckBox native{nullptr};
	winrt::event_token checked{};
	winrt::event_token unchecked{};
	void (*callback)(uiCheckbox *, void *) = nullptr;
	void *data = nullptr;
	bool settingChecked = false;
};

static void destroyButton(uiControl *control)
{
	uiButton *button = uiButton(control);

	button->native.Click(button->clicked);
	uiprivWinUIDestroyChild(button);
}

uiButton *uiNewButton(const char *text)
{
	controls::Button native;
	uiButton *button;

	native.Content(winrt::box_value(winrt::to_hstring(text)));
	button = uiprivWinUINewControl<struct uiButton>(uiButtonSignature, "uiButton");
	button->native = native;
	uiprivWinUIInitChild(button->base, native, destroyButton);
	button->clicked = native.Click([button](auto const &, auto const &) {
		uiprivWinUIInvokeCallback(button, button->callback, button->data);
	});
	return button;
}

char *uiButtonText(uiButton *button)
{
	return uiprivWinUICopyText(winrt::to_string(winrt::unbox_value<winrt::hstring>(button->native.Content())));
}

void uiButtonSetText(uiButton *button, const char *text)
{
	button->native.Content(winrt::box_value(winrt::to_hstring(text)));
}

void uiButtonOnClicked(uiButton *button, void (*callback)(uiButton *, void *), void *data)
{
	button->callback = callback;
	button->data = data;
}

uiLabel *uiNewLabel(const char *text)
{
	controls::TextBlock native;
	uiLabel *label;

	native.Text(winrt::to_hstring(text));
	label = uiprivWinUINewControl<struct uiLabel>(uiLabelSignature, "uiLabel");
	label->native = native;
	uiprivWinUIInitChild(label->base, native, [](uiControl *control) {
		uiprivWinUIDestroyChild(uiLabel(control));
	});
	return label;
}

char *uiLabelText(uiLabel *label)
{
	return uiprivWinUICopyText(winrt::to_string(label->native.Text()));
}

void uiLabelSetText(uiLabel *label, const char *text)
{
	label->native.Text(winrt::to_hstring(text));
}

static constexpr double dipsPerPoint = 96.0 / 72.0;

static double fontSizeInDips(double points)
{
	const double dips = points * dipsPerPoint;
	if (!(dips > 0.0) || !std::isfinite(dips))
		uiprivUserBug("font size must be finite and positive");
	return dips;
}

double uiLabelFontSize(uiLabel *label)
{
	return label->native.FontSize() / dipsPerPoint;
}

void uiLabelSetFontSize(uiLabel *label, double size)
{
	label->native.FontSize(fontSizeInDips(size));
}

static void destroyEntry(uiControl *control)
{
	uiEntry *entry = uiEntry(control);

	if (entry->passwordBox)
		entry->passwordBox.PasswordChanged(entry->changed);
	else
		entry->textBox.TextChanging(entry->changed);
	uiprivWinUIDestroyChild(entry);
}

static void entryChanged(uiEntry *entry)
{
	if (!entry->settingText)
		uiprivWinUIInvokeCallback(entry, entry->callback, entry->data);
}

static uiEntry *newTextEntry(controls::TextBox const &textBox)
{
	uiEntry *entry = uiprivWinUINewControl<struct uiEntry>(uiEntrySignature, "uiEntry");

	entry->textBox = textBox;
	uiprivWinUIInitChild(entry->base, textBox, destroyEntry);
	entry->changed = textBox.TextChanging([entry](auto const &, auto const &) {
		entryChanged(entry);
	});
	return entry;
}

uiEntry *uiNewEntry(void)
{
	return newTextEntry(controls::TextBox());
}

uiEntry *uiNewSearchEntry(void)
{
	controls::TextBox textBox;
	xaml::Input::InputScope inputScope;
	xaml::Input::InputScopeName name;

	name.NameValue(xaml::Input::InputScopeNameValue::Search);
	inputScope.Names().Append(name);
	textBox.InputScope(inputScope);
	return newTextEntry(textBox);
}

uiEntry *uiNewPasswordEntry(void)
{
	controls::Border host;
	controls::PasswordBox password;
	uiEntry *entry;

	password.PasswordRevealMode(controls::PasswordRevealMode::Hidden);
	host.Child(password);
	entry = uiprivWinUINewControl<struct uiEntry>(uiEntrySignature, "uiEntry");
	entry->passwordBox = password;
	entry->passwordHost = host;
	uiprivWinUIInitChild(entry->base, host, destroyEntry);
	entry->changed = password.PasswordChanged([entry](auto const &, auto const &) {
		entryChanged(entry);
	});
	return entry;
}

char *uiEntryText(uiEntry *entry)
{
	return uiprivWinUICopyText(winrt::to_string(entry->passwordBox ?
		entry->passwordBox.Password() : entry->textBox.Text()));
}

static void updateMaskedText(uiEntry *entry)
{
	// PasswordBox has no read-only property. The alternate view stores only bullets.
	entry->maskedText.Text(std::wstring(entry->passwordBox.Password().size(), L'\u2022'));
}

void uiEntrySetText(uiEntry *entry, const char *text)
{
	WinUIEventGuard guard(entry->settingText);

	if (entry->passwordBox) {
		entry->passwordBox.Password(winrt::to_hstring(text));
		if (entry->passwordReadOnly)
			updateMaskedText(entry);
	} else {
		entry->textBox.Text(winrt::to_hstring(text));
	}
}

void uiEntryOnChanged(uiEntry *entry, void (*callback)(uiEntry *, void *), void *data)
{
	entry->callback = callback;
	entry->data = data;
}

int uiEntryReadOnly(uiEntry *entry)
{
	return entry->passwordBox ? entry->passwordReadOnly : entry->textBox.IsReadOnly();
}

void uiEntrySetReadOnly(uiEntry *entry, int readOnly)
{
	const bool value = readOnly != 0;

	if (!entry->passwordBox) {
		entry->textBox.IsReadOnly(value);
		return;
	}
	if (entry->passwordReadOnly == value)
		return;

	if (value) {
		if (!entry->maskedText) {
			entry->maskedText = controls::TextBox();
			entry->maskedText.IsReadOnly(true);
		}
		updateMaskedText(entry);
		entry->passwordHost.Child(entry->maskedText);
	} else {
		entry->passwordHost.Child(entry->passwordBox);
	}
	entry->passwordReadOnly = value;
	uiprivWinUISyncEnabled(uiControl(entry));
}

void uiprivWinUISyncPasswordEntry(uiEntry *entry, bool enabled)
{
	if (entry->passwordBox)
		entry->passwordBox.IsEnabled(enabled);
	if (entry->maskedText)
		entry->maskedText.IsEnabled(enabled);
}

static void destroyCheckbox(uiControl *control)
{
	uiCheckbox *checkbox = uiCheckbox(control);

	checkbox->native.Checked(checkbox->checked);
	checkbox->native.Unchecked(checkbox->unchecked);
	uiprivWinUIDestroyChild(checkbox);
}

uiCheckbox *uiNewCheckbox(const char *text)
{
	controls::CheckBox native;
	uiCheckbox *checkbox;

	native.Content(winrt::box_value(winrt::to_hstring(text)));
	native.IsThreeState(false);
	checkbox = uiprivWinUINewControl<struct uiCheckbox>(uiCheckboxSignature, "uiCheckbox");
	checkbox->native = native;
	uiprivWinUIInitChild(checkbox->base, native, destroyCheckbox);

	auto toggled = [checkbox](auto const &, auto const &) {
		if (!checkbox->settingChecked)
			uiprivWinUIInvokeCallback(checkbox, checkbox->callback, checkbox->data);
	};
	checkbox->checked = native.Checked(toggled);
	checkbox->unchecked = native.Unchecked(toggled);
	return checkbox;
}

char *uiCheckboxText(uiCheckbox *checkbox)
{
	return uiprivWinUICopyText(winrt::to_string(winrt::unbox_value<winrt::hstring>(checkbox->native.Content())));
}

void uiCheckboxSetText(uiCheckbox *checkbox, const char *text)
{
	checkbox->native.Content(winrt::box_value(winrt::to_hstring(text)));
}

int uiCheckboxChecked(uiCheckbox *checkbox)
{
	auto checked = checkbox->native.IsChecked();

	return checked && checked.Value();
}

void uiCheckboxSetChecked(uiCheckbox *checkbox, int checked)
{
	WinUIEventGuard guard(checkbox->settingChecked);

	checkbox->native.IsChecked(checked != 0);
}

void uiCheckboxOnToggled(uiCheckbox *checkbox, void (*callback)(uiCheckbox *, void *), void *data)
{
	checkbox->callback = callback;
	checkbox->data = data;
}

struct uiSeparator {
	WinUIControl base;
};

struct uiMultilineEntry {
	WinUIControl base;
	controls::TextBox native{nullptr};
	winrt::event_token changed{};
	void (*callback)(uiMultilineEntry *, void *) = nullptr;
	void *data = nullptr;
	bool settingText = false;
};

xaml::Media::Brush uiprivWinUIOutlineBrush()
{
	auto color = winrt::Windows::UI::ViewManagement::UISettings().GetColorValue(
		winrt::Windows::UI::ViewManagement::UIColorType::Foreground);

	color.A = 72;
	return xaml::Media::SolidColorBrush(color);
}

static uiSeparator *newSeparator(bool horizontal)
{
	controls::Border native;
	uiSeparator *separator = uiprivWinUINewControl<struct uiSeparator>(uiSeparatorSignature, "uiSeparator");

	native.Background(uiprivWinUIOutlineBrush());
	if (horizontal)
		native.Height(1.0);
	else
		native.Width(1.0);

	uiprivWinUIInitChild(separator->base, native, [](uiControl *control) {
		uiprivWinUIDestroyChild(uiSeparator(control));
	});
	return separator;
}

uiSeparator *uiNewHorizontalSeparator(void)
{
	return newSeparator(true);
}

uiSeparator *uiNewVerticalSeparator(void)
{
	return newSeparator(false);
}

static void destroyMultilineEntry(uiControl *control)
{
	uiMultilineEntry *entry = uiMultilineEntry(control);

	entry->native.TextChanging(entry->changed);
	uiprivWinUIDestroyChild(entry);
}

static uiMultilineEntry *newMultilineEntry(bool wrap)
{
	controls::TextBox native;

	native.AcceptsReturn(true);
	native.TextWrapping(wrap ? xaml::TextWrapping::Wrap : xaml::TextWrapping::NoWrap);
	controls::ScrollViewer::SetVerticalScrollBarVisibility(native, controls::ScrollBarVisibility::Auto);
	controls::ScrollViewer::SetHorizontalScrollBarVisibility(native,
		wrap ? controls::ScrollBarVisibility::Disabled : controls::ScrollBarVisibility::Auto);

	uiMultilineEntry *entry = uiprivWinUINewControl<struct uiMultilineEntry>(uiMultilineEntrySignature,
		"uiMultilineEntry");
	entry->native = native;
	uiprivWinUIInitChild(entry->base, native, destroyMultilineEntry);
	entry->changed = native.TextChanging([entry](auto const &, auto const &) {
		if (!entry->settingText)
			uiprivWinUIInvokeCallback(entry, entry->callback, entry->data);
	});
	return entry;
}

uiMultilineEntry *uiNewMultilineEntry(void)
{
	return newMultilineEntry(true);
}

uiMultilineEntry *uiNewNonWrappingMultilineEntry(void)
{
	return newMultilineEntry(false);
}

// WinUI TextBox uses CR internally. Expose newlines to C apps as LF.
static std::wstring multilineNewlines(std::wstring_view text, wchar_t newline)
{
	std::wstring normalized;

	normalized.reserve(text.size());
	for (size_t i = 0; i < text.size(); i++) {
		if (text[i] == L'\r') {
			normalized += newline;
			if (i + 1 < text.size() && text[i + 1] == L'\n')
				i++;
		} else {
			normalized += text[i] == L'\n' ? newline : text[i];
		}
	}
	return normalized;
}

char *uiMultilineEntryText(uiMultilineEntry *entry)
{
	const auto text = multilineNewlines(entry->native.Text(), L'\n');

	return uiprivWinUICopyText(winrt::to_string(std::wstring_view(text)));
}

void uiMultilineEntrySetText(uiMultilineEntry *entry, const char *text)
{
	WinUIEventGuard guard(entry->settingText);
	entry->native.Text(multilineNewlines(winrt::to_hstring(text), L'\r'));
}

double uiMultilineEntryFontSize(uiMultilineEntry *entry)
{
	return entry->native.FontSize() / dipsPerPoint;
}

void uiMultilineEntrySetFontSize(uiMultilineEntry *entry, double size)
{
	entry->native.FontSize(fontSizeInDips(size));
}

void uiMultilineEntryAppend(uiMultilineEntry *entry, const char *text)
{
	const int start = entry->native.SelectionStart();
	const int length = entry->native.SelectionLength();
	std::wstring combined(entry->native.Text());

	combined += multilineNewlines(winrt::to_hstring(text), L'\r');
	WinUIEventGuard guard(entry->settingText);
	entry->native.Text(combined);
	entry->native.Select(start, length);
}

void uiMultilineEntryOnChanged(uiMultilineEntry *entry,
	void (*callback)(uiMultilineEntry *, void *), void *data)
{
	entry->callback = callback;
	entry->data = data;
}

int uiMultilineEntryReadOnly(uiMultilineEntry *entry)
{
	return entry->native.IsReadOnly();
}

void uiMultilineEntrySetReadOnly(uiMultilineEntry *entry, int readOnly)
{
	entry->native.IsReadOnly(readOnly != 0);
}
