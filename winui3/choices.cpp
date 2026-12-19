#include "control.hpp"
#include <winrt/Windows.Foundation.Collections.h>

struct uiCombobox {
	WinUIControl base;
	controls::ComboBox native{nullptr};
	winrt::event_token selected{};
	void (*callback)(uiCombobox *, void *) = nullptr;
	void *data = nullptr;
	bool editingItems = false;
};

struct uiEditableCombobox {
	WinUIControl base;
	controls::ComboBox native{nullptr};
	int64_t changed = 0;
	void (*callback)(uiEditableCombobox *, void *) = nullptr;
	void *data = nullptr;
	bool settingText = false;
};

struct uiRadioButtons {
	WinUIControl base;
	controls::RadioButtons native{nullptr};
	winrt::event_token selected{};
	void (*callback)(uiRadioButtons *, void *) = nullptr;
	void *data = nullptr;
	bool settingSelection = false;
};

static void destroyCombobox(uiControl *control)
{
	uiCombobox *combo = uiCombobox(control);

	combo->native.SelectionChanged(combo->selected);
	uiprivWinUIDestroyChild(combo);
}

uiCombobox *uiNewCombobox(void)
{
	controls::ComboBox native;
	uiCombobox *combo = uiprivWinUINewControl<struct uiCombobox>(uiComboboxSignature, "uiCombobox");

	combo->native = native;
	uiprivWinUIInitChild(combo->base, native, destroyCombobox);
	combo->selected = native.SelectionChanged([combo](auto const &, auto const &) {
		if (!combo->editingItems)
			uiprivWinUIInvokeCallback(combo, combo->callback, combo->data);
	});
	return combo;
}

int uiComboboxNumItems(uiCombobox *combo)
{
	return static_cast<int>(combo->native.Items().Size());
}

void uiComboboxAppend(uiCombobox *combo, const char *text)
{
	uiComboboxInsertAt(combo, uiComboboxNumItems(combo), text);
}

void uiComboboxInsertAt(uiCombobox *combo, int index, const char *text)
{
	if (index < 0 || index > uiComboboxNumItems(combo))
		uiprivUserBug("uiComboboxInsertAt() index out of range");

	const int selected = uiComboboxSelected(combo);
	WinUIEventGuard guard(combo->editingItems);
	combo->native.Items().InsertAt(index, winrt::box_value(winrt::to_hstring(text)));
	combo->native.SelectedIndex(selected >= index ? selected + 1 : selected);
}

void uiComboboxDelete(uiCombobox *combo, int index)
{
	if (index < 0 || index >= uiComboboxNumItems(combo))
		uiprivUserBug("uiComboboxDelete() index out of range");

	int selected = uiComboboxSelected(combo);
	WinUIEventGuard guard(combo->editingItems);
	combo->native.Items().RemoveAt(index);
	if (selected > index)
		selected--;
	combo->native.SelectedIndex(selected < uiComboboxNumItems(combo) ? selected : -1);
}

void uiComboboxClear(uiCombobox *combo)
{
	WinUIEventGuard guard(combo->editingItems);

	combo->native.Items().Clear();
}

int uiComboboxSelected(uiCombobox *combo)
{
	return combo->native.SelectedIndex();
}

void uiComboboxSetSelected(uiCombobox *combo, int index)
{
	if (index < -1 || index >= uiComboboxNumItems(combo))
		return;

	WinUIEventGuard guard(combo->editingItems);
	combo->native.SelectedIndex(index);
}

void uiComboboxOnSelected(uiCombobox *combo, void (*callback)(uiCombobox *, void *), void *data)
{
	combo->callback = callback;
	combo->data = data;
}

static void destroyEditableCombobox(uiControl *control)
{
	uiEditableCombobox *combo = uiEditableCombobox(control);

	combo->native.UnregisterPropertyChangedCallback(controls::ComboBox::TextProperty(), combo->changed);
	uiprivWinUIDestroyChild(combo);
}

uiEditableCombobox *uiNewEditableCombobox(void)
{
	controls::ComboBox native;

	native.IsEditable(true);
	native.IsTextSearchEnabled(false);
	uiEditableCombobox *combo = uiprivWinUINewControl<struct uiEditableCombobox>(
		uiEditableComboboxSignature, "uiEditableCombobox");
	combo->native = native;
	uiprivWinUIInitChild(combo->base, native, destroyEditableCombobox);
	combo->changed = native.RegisterPropertyChangedCallback(controls::ComboBox::TextProperty(),
		[combo](auto const &, auto const &) {
			if (!combo->settingText)
				uiprivWinUIInvokeCallback(combo, combo->callback, combo->data);
		});
	return combo;
}

void uiEditableComboboxAppend(uiEditableCombobox *combo, const char *text)
{
	WinUIEventGuard guard(combo->settingText);

	combo->native.Items().Append(winrt::box_value(winrt::to_hstring(text)));
}

char *uiEditableComboboxText(uiEditableCombobox *combo)
{
	return uiprivWinUICopyText(winrt::to_string(combo->native.Text()));
}

void uiEditableComboboxSetText(uiEditableCombobox *combo, const char *text)
{
	WinUIEventGuard guard(combo->settingText);

	combo->native.Text(winrt::to_hstring(text));
}

void uiEditableComboboxOnChanged(uiEditableCombobox *combo,
	void (*callback)(uiEditableCombobox *, void *), void *data)
{
	combo->callback = callback;
	combo->data = data;
}

static void destroyRadioButtons(uiControl *control)
{
	uiRadioButtons *radio = uiRadioButtons(control);

	radio->native.SelectionChanged(radio->selected);
	uiprivWinUIDestroyChild(radio);
}

uiRadioButtons *uiNewRadioButtons(void)
{
	controls::RadioButtons native;
	uiRadioButtons *radio = uiprivWinUINewControl<struct uiRadioButtons>(
		uiRadioButtonsSignature, "uiRadioButtons");

	native.MaxColumns(1);
	radio->native = native;
	uiprivWinUIInitChild(radio->base, native, destroyRadioButtons);
	radio->selected = native.SelectionChanged([radio](auto const &, auto const &) {
		if (!radio->settingSelection)
			uiprivWinUIInvokeCallback(radio, radio->callback, radio->data);
	});
	return radio;
}

void uiRadioButtonsAppend(uiRadioButtons *radio, const char *text)
{
	WinUIEventGuard guard(radio->settingSelection);

	radio->native.Items().Append(winrt::box_value(winrt::to_hstring(text)));
}

int uiRadioButtonsSelected(uiRadioButtons *radio)
{
	return radio->native.SelectedIndex();
}

void uiRadioButtonsSetSelected(uiRadioButtons *radio, int index)
{
	if (index < -1 || index >= static_cast<int>(radio->native.Items().Size()))
		return;

	WinUIEventGuard guard(radio->settingSelection);
	radio->native.SelectedIndex(index);
}

void uiRadioButtonsOnSelected(uiRadioButtons *radio,
	void (*callback)(uiRadioButtons *, void *), void *data)
{
	radio->callback = callback;
	radio->data = data;
}
