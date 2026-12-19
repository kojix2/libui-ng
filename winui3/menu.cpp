#include "control.hpp"
#include <algorithm>
#include <array>
#include <vector>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.System.h>

namespace input = xaml::Input;
using winrt::Windows::System::VirtualKey;
using winrt::Windows::System::VirtualKeyModifiers;

enum class MenuKind { Item, Check, Quit, Preferences, About, Separator, Count };

struct uiMenuItem {
	winrt::hstring name;
	MenuKind kind;
	bool enabled = true;
	bool checked = false;
	VirtualKey shortcut = VirtualKey::None;
	VirtualKeyModifiers modifiers = VirtualKeyModifiers::None;
	void (*onClicked)(uiMenuItem *, uiWindow *, void *) = nullptr;
	void *data = nullptr;
};

struct uiMenu {
	winrt::hstring name;
	std::vector<std::unique_ptr<uiMenuItem>> items;
};

struct MenuBinding {
	uiMenuItem *item;
	controls::MenuFlyoutItem::Click_revoker click;
	controls::MenuFlyoutItem native;
	controls::ToggleMenuFlyoutItem toggle;
};

struct WindowMenu {
	uiWindow *window;
	std::vector<MenuBinding> bindings;
};

static std::vector<std::unique_ptr<uiMenu>> menus;
static std::vector<WindowMenu> menubars;
static bool menusFinalized;
static bool shortcutsFinalized;
static std::array<bool, static_cast<size_t>(MenuKind::Count)> specialItems{};

static void syncItem(uiMenuItem *item)
{
	for (const WindowMenu &window : menubars) {
		for (const MenuBinding &binding : window.bindings) {
			if (binding.item != item)
				continue;
			binding.native.IsEnabled(item->enabled);
			if (binding.toggle)
				binding.toggle.IsChecked(item->checked);
		}
	}
}

static uiMenuItem *appendItem(uiMenu *menu, MenuKind kind, const char *name)
{
	if (menusFinalized)
		uiprivUserBug("cannot append a menu item after creating a window with a menu bar");

	auto item = std::make_unique<uiMenuItem>();
	item->kind = kind;
	item->name = winrt::to_hstring(name);
	auto *result = item.get();
	menu->items.push_back(std::move(item));
	return result;
}

static uiMenuItem *appendSpecialItem(uiMenu *menu, MenuKind kind, const char *name)
{
	bool &exists = specialItems[static_cast<size_t>(kind)];
	if (exists)
		uiprivUserBug("only one %s menu item may exist", name);

	uiMenuAppendSeparator(menu);
	uiMenuItem *item = appendItem(menu, kind, name);
	exists = true;
	return item;
}

uiMenu *uiNewMenu(const char *name)
{
	if (menusFinalized)
		uiprivUserBug("cannot create a menu after creating a window with a menu bar");

	auto menu = std::make_unique<uiMenu>();
	menu->name = winrt::to_hstring(name);
	auto *result = menu.get();
	menus.push_back(std::move(menu));
	return result;
}

uiMenuItem *uiMenuAppendItem(uiMenu *menu, const char *name)
{
	return appendItem(menu, MenuKind::Item, name);
}

uiMenuItem *uiMenuAppendCheckItem(uiMenu *menu, const char *name)
{
	return appendItem(menu, MenuKind::Check, name);
}

void uiMenuAppendSeparator(uiMenu *menu)
{
	appendItem(menu, MenuKind::Separator, "");
}

uiMenuItem *uiMenuAppendQuitItem(uiMenu *menu)
{
	return appendSpecialItem(menu, MenuKind::Quit, "Quit");
}

uiMenuItem *uiMenuAppendPreferencesItem(uiMenu *menu)
{
	return appendSpecialItem(menu, MenuKind::Preferences, "Preferences...");
}

uiMenuItem *uiMenuAppendAboutItem(uiMenu *menu)
{
	return appendSpecialItem(menu, MenuKind::About, "About");
}

void uiMenuItemEnable(uiMenuItem *item)
{
	item->enabled = true;
	syncItem(item);
}

void uiMenuItemDisable(uiMenuItem *item)
{
	item->enabled = false;
	syncItem(item);
}

int uiMenuItemChecked(uiMenuItem *item)
{
	return item->checked;
}

void uiMenuItemSetChecked(uiMenuItem *item, int checked)
{
	item->checked = checked != 0;
	syncItem(item);
}

void uiMenuItemOnClicked(uiMenuItem *item, void (*callback)(uiMenuItem *, uiWindow *, void *), void *data)
{
	if (item->kind == MenuKind::Quit)
		uiprivUserBug("use uiOnShouldQuit() for the Quit menu item");
	item->onClicked = callback;
	item->data = data;
}

static VirtualKey shortcutKey(unsigned int key)
{
	if (key == uiExtKeyNone)
		return VirtualKey::None;
	if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'))
		return static_cast<VirtualKey>(key);
	if (key >= uiExtKeyF1 && key <= uiExtKeyF12)
		return static_cast<VirtualKey>(static_cast<unsigned>(VirtualKey::F1) + key - uiExtKeyF1);
	switch (key) {
	case uiExtKeyDelete: return VirtualKey::Delete;
	case uiExtKeyUp: return VirtualKey::Up;
	case uiExtKeyDown: return VirtualKey::Down;
	case uiExtKeyLeft: return VirtualKey::Left;
	case uiExtKeyRight: return VirtualKey::Right;
	}
	uiprivUserBug("invalid menu shortcut key %u", key);
	return VirtualKey::None;
}

void uiMenuItemSetShortcut(uiMenuItem *item, unsigned int key, uiModifiers modifiers)
{
	if (shortcutsFinalized || item->kind == MenuKind::Separator)
		uiprivUserBug("menu shortcuts require a menu item before the first window is created");
	constexpr unsigned primaryOrAccess = uiModifierPrimary | uiModifierCtrl | uiModifierAlt;
	const unsigned bits = static_cast<unsigned>(modifiers);
	if ((bits & ~(primaryOrAccess | uiModifierShift)) != 0 ||
		((bits & uiModifierPrimary) && (bits & uiModifierCtrl)) ||
		(key == uiExtKeyNone && bits != 0) ||
		(key != uiExtKeyNone && (key < uiExtKeyF1 || key > uiExtKeyF12) && !(bits & primaryOrAccess)))
		uiprivUserBug("invalid menu shortcut modifiers");

	const auto nativeKey = shortcutKey(key);
	auto nativeModifiers = VirtualKeyModifiers::None;
	if (bits & (uiModifierPrimary | uiModifierCtrl))
		nativeModifiers |= VirtualKeyModifiers::Control;
	if (bits & uiModifierAlt)
		nativeModifiers |= VirtualKeyModifiers::Menu;
	if (bits & uiModifierShift)
		nativeModifiers |= VirtualKeyModifiers::Shift;
	if (nativeKey != VirtualKey::None) {
		for (const auto &menu : menus) {
			for (const auto &other : menu->items) {
				if (other.get() != item && other->shortcut == nativeKey && other->modifiers == nativeModifiers)
					uiprivUserBug("duplicate menu shortcut");
			}
		}
	}
	item->shortcut = nativeKey;
	item->modifiers = nativeModifiers;
}

void uiprivWinUIFreezeMenuShortcuts()
{
	shortcutsFinalized = true;
}

controls::MenuBar uiprivWinUIMakeMenuBar(uiWindow *window)
{
	controls::MenuBar bar;
	WindowMenu windowMenu{window, {}};

	for (const auto &menu : menus) {
		controls::MenuBarItem top;
		top.Title(menu->name);
		for (const auto &ownedItem : menu->items) {
			auto *item = ownedItem.get();
			if (item->kind == MenuKind::Separator) {
				top.Items().Append(controls::MenuFlyoutSeparator());
				continue;
			}

			controls::MenuFlyoutItem native{nullptr};
			controls::ToggleMenuFlyoutItem toggle{nullptr};
			if (item->kind == MenuKind::Check) {
				toggle = controls::ToggleMenuFlyoutItem();
				toggle.IsChecked(item->checked);
				native = toggle;
			} else {
				native = controls::MenuFlyoutItem();
			}

			native.Text(item->name);
			native.IsEnabled(item->enabled);
			if (item->shortcut != VirtualKey::None) {
				input::KeyboardAccelerator accelerator;
				accelerator.Key(item->shortcut);
				accelerator.Modifiers(item->modifiers);
				native.KeyboardAccelerators().Append(accelerator);
			}
			auto click = native.Click(winrt::auto_revoke, [item, window](auto const &, auto const &) {
				WinUIUserCallback callback{uiControl(window)};
				if (!callback || !item->enabled)
					return;
				if (item->kind == MenuKind::Quit) {
					if (uiprivShouldQuit())
						uiQuit();
					return;
				}
				if (item->kind == MenuKind::Check)
					uiMenuItemSetChecked(item, !item->checked);
				if (item->onClicked != nullptr)
					item->onClicked(item, window, item->data);
			});
			top.Items().Append(native);
			windowMenu.bindings.push_back({item, std::move(click), native, toggle});
		}
		bar.Items().Append(top);
	}

	menubars.push_back(std::move(windowMenu));
	menusFinalized = true;
	return bar;
}

void uiprivWinUIRemoveMenuBar(uiWindow *window)
{
	const auto found = std::find_if(menubars.begin(), menubars.end(), [window](const WindowMenu &menu) {
		return menu.window == window;
	});

	if (found != menubars.end())
		menubars.erase(found);
}

void uiprivWinUIResetMenus()
{
	menubars.clear();
	menus.clear();
	specialItems.fill(false);
	menusFinalized = false;
	shortcutsFinalized = false;
	uiprivResetShouldQuit();
}
