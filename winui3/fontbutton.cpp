// Activate the library's common-controls manifest for ChooseFontW.
#define ISOLATION_AWARE_ENABLED 1
#include "control.hpp"
#include "../windows/fontmatch.hpp"
#include <commdlg.h>
#include <cmath>
#include <cstdio>
#include <winrt/Microsoft.UI.Xaml.Automation.h>

extern void disableAllWindowsExcept(uiWindow *window);
extern void enableAllWindowsExcept(uiWindow *window);

struct FontSelection {
	LOGFONTW logical{};
	winrt::hstring family;
	double size = 10;
	uiTextWeight weight = uiTextWeightNormal;
	uiTextItalic italic = uiTextItalicNormal;
	uiTextStretch stretch = uiTextStretchNormal;
};

struct uiFontButton {
	WinUIControl base;
	controls::Button native{nullptr};
	controls::TextBlock label{nullptr};
	controls::Button::Click_revoker click;
	FontSelection selected;
	void (*onChanged)(uiFontButton *, void *) = nullptr;
	void *data = nullptr;
};

static winrt::hstring familyName(IDWriteFont *font, const WCHAR *fallback)
{
	winrt::com_ptr<IDWriteFontFamily> family;
	winrt::com_ptr<IDWriteLocalizedStrings> names;
	if (FAILED(font->GetFontFamily(family.put())) || FAILED(family->GetFamilyNames(names.put())) ||
		names->GetCount() == 0)
		return winrt::hstring(fallback);

	WCHAR locale[LOCALE_NAME_MAX_LENGTH];
	UINT32 index = 0;
	BOOL exists = FALSE;
	if (GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH) == 0 ||
		FAILED(names->FindLocaleName(locale, &index, &exists)) || !exists) {
		if (FAILED(names->FindLocaleName(L"en-us", &index, &exists)) || !exists)
			index = 0;
	}
	UINT32 length;
	if (FAILED(names->GetStringLength(index, &length)))
		return winrt::hstring(fallback);
	std::wstring value(length + 1, L'\0');
	if (FAILED(names->GetString(index, value.data(), length + 1)))
		return winrt::hstring(fallback);
	value.resize(length);
	return winrt::hstring(value);
}

static FontSelection describeFont(const LOGFONTW &logical, double size)
{
	FontSelection result;
	result.logical = logical;
	result.family = winrt::hstring(logical.lfFaceName);
	result.size = size;
	if (logical.lfWeight != FW_DONTCARE)
		result.weight = static_cast<uiTextWeight>(logical.lfWeight);
	result.italic = logical.lfItalic ? uiTextItalicItalic : uiTextItalicNormal;

	winrt::com_ptr<IDWriteFactory> factory;
	winrt::com_ptr<IDWriteGdiInterop> interop;
	winrt::com_ptr<IDWriteFont> font;
	if (SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
		reinterpret_cast<IUnknown **>(factory.put()))) &&
		SUCCEEDED(factory->GetGdiInterop(interop.put())) &&
		SUCCEEDED(interop->CreateFontFromLOGFONT(&logical, font.put()))) {
		uiFontDescriptor descriptor{};
		uiprivFontDescriptorFromIDWriteFont(font.get(), &descriptor);
		result.family = familyName(font.get(), logical.lfFaceName);
		result.weight = descriptor.Weight;
		result.italic = descriptor.Italic;
		result.stretch = descriptor.Stretch;
	}
	return result;
}

static void copyDescriptor(const FontSelection &selected, uiFontDescriptor *descriptor)
{
	descriptor->Family = uiprivWinUICopyText(winrt::to_string(selected.family));
	descriptor->Size = selected.size;
	descriptor->Weight = selected.weight;
	descriptor->Italic = selected.italic;
	descriptor->Stretch = selected.stretch;
}

static uiWindow *ownerWindow(uiControl *control)
{
	for (auto *parent = uiControlParent(control); parent != nullptr; parent = uiControlParent(parent)) {
		if (uiControlToplevel(parent))
			return uiWindow(parent);
	}
	return nullptr;
}

static void updateLabel(uiFontButton *button)
{
	const auto &font = button->selected;
	WCHAR size[32];
	swprintf_s(size, L" %g pt", font.size);
	std::wstring label(font.family);
	label += size;
	button->label.Text(label);
}

static void chooseFont(uiFontButton *button)
{
	auto *owner = ownerWindow(uiControl(button));
	if (owner == nullptr)
		return;

	const auto hwnd = reinterpret_cast<HWND>(uiControlHandle(uiControl(owner)));
	const int dpi = GetDpiForWindow(hwnd);
	if (dpi == 0)
		return;
	const auto &original = button->selected;
	LOGFONTW logical = original.logical;
	logical.lfHeight = -MulDiv(static_cast<int>(std::round(original.size * 10)), dpi, 720);

	CHOOSEFONTW dialog{};
	dialog.lStructSize = sizeof dialog;
	dialog.hwndOwner = hwnd;
	dialog.lpLogFont = &logical;
	dialog.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_FORCEFONTEXIST | CF_SCALABLEONLY;

	disableAllWindowsExcept(owner);
	const BOOL accepted = ChooseFontW(&dialog);
	const DWORD error = accepted ? 0 : CommDlgExtendedError();
	enableAllWindowsExcept(owner);

	if (!accepted) {
		if (error != 0)
			fprintf(stderr, "libui: font dialog failed (0x%08lX)\n", error);
		return;
	}
	auto selected = describeFont(logical, dialog.iPointSize / 10.0);
	const bool changed = selected.family != original.family || selected.size != original.size ||
		selected.weight != original.weight || selected.italic != original.italic ||
		selected.stretch != original.stretch;
	button->selected = std::move(selected);
	updateLabel(button);
	if (changed)
		uiprivWinUIInvokeCallback(button, button->onChanged, button->data);
}

static void destroyFontButton(uiControl *control)
{
	uiprivWinUIDestroyChild(uiFontButton(control));
}

uiFontButton *uiNewFontButton(void)
{
	controls::Button native;
	controls::TextBlock label;
	LOGFONTW logical{};
	logical.lfWeight = FW_NORMAL;
	logical.lfCharSet = DEFAULT_CHARSET;
	wcscpy_s(logical.lfFaceName, L"Arial");

	auto *button = uiprivWinUINewControl<struct uiFontButton>(uiFontButtonSignature, "uiFontButton");
	button->native = native;
	button->label = label;
	button->selected = describeFont(logical, 10);
	label.TextTrimming(xaml::TextTrimming::CharacterEllipsis);
	native.Content(label);
	xaml::Automation::AutomationProperties::SetName(native, L"Choose font");
	uiprivWinUIInitChild(button->base, native, destroyFontButton);
	updateLabel(button);
	button->click = native.Click(winrt::auto_revoke, [button](auto const &, auto const &) {
		if (WinUIUserCallback scope{uiControl(button)}; scope)
			chooseFont(button);
	});
	return button;
}

void uiFontButtonFont(uiFontButton *button, uiFontDescriptor *descriptor)
{
	copyDescriptor(button->selected, descriptor);
}

void uiFontButtonOnChanged(uiFontButton *button, void (*callback)(uiFontButton *, void *), void *data)
{
	button->onChanged = callback;
	button->data = data;
}

void uiLoadControlFont(uiFontDescriptor *descriptor)
{
	NONCLIENTMETRICSW metrics{};
	metrics.cbSize = sizeof metrics;
	if (!SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, metrics.cbSize, &metrics, 0)) {
		metrics.lfMessageFont.lfWeight = FW_NORMAL;
		metrics.lfMessageFont.lfCharSet = DEFAULT_CHARSET;
		wcscpy_s(metrics.lfMessageFont.lfFaceName, L"Segoe UI");
	}
	const auto height = metrics.lfMessageFont.lfHeight;
	const auto dpi = GetDpiForSystem();
	const double size = height != 0 && dpi != 0 ? std::abs(height) * 72.0 / dpi : 10.0;
	copyDescriptor(describeFont(metrics.lfMessageFont, size), descriptor);
}

void uiFreeFontDescriptor(uiFontDescriptor *descriptor)
{
	uiFreeText(descriptor->Family);
}

void uiFreeFontButtonFont(uiFontDescriptor *descriptor)
{
	uiFreeFontDescriptor(descriptor);
}
