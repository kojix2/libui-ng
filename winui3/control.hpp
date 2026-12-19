#ifndef LIBUI_WINUI3_CONTROL_HPP
#define LIBUI_WINUI3_CONTROL_HPP

#include <windows.h>
#undef GetCurrentTime
#include <memory>
#include <new>
#include <string>
#include <winrt/Windows.Foundation.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include "../ui.h"
#include "../common/uipriv.h"

namespace xaml = winrt::Microsoft::UI::Xaml;
namespace controls = xaml::Controls;

struct WinUIControl {
	uiControl c;
	xaml::FrameworkElement element{nullptr};
	uiControl *parent = nullptr;
	bool enabled = true;
};

uiControl *uiprivWinUIAllocControl(size_t size, uint32_t signature, const char *name);
void uiprivWinUIFreeControl(void *control);
void uiprivWinUIInitChild(WinUIControl &child, const xaml::FrameworkElement &element,
	void (*destroy)(uiControl *));
xaml::FrameworkElement uiprivWinUIAttachable(uiControl *parent, uiControl *child);
void uiprivWinUISyncEnabled(uiControl *control);
void uiprivWinUISyncDescendants(uiControl *control);
void uiprivWinUISyncPasswordEntry(uiEntry *entry, bool enabled);
void uiprivWinUIChildVisibilityChanged(uiControl *parent);
char *uiprivWinUICopyText(const std::string &text);
HRESULT uiprivWinUIInitDrawing();
void uiprivWinUIUninitDrawing();
xaml::Media::Brush uiprivWinUIOutlineBrush();
controls::MenuBar uiprivWinUIMakeMenuBar(uiWindow *window);
void uiprivWinUIFreezeMenuShortcuts();
void uiprivWinUIRemoveMenuBar(uiWindow *window);
void uiprivWinUIResetMenus();
void uiprivWinUIVerifyToolbarAttachment(uiToolbar *toolbar, uiWindow *window);
void uiprivWinUIDetachToolbar(uiToolbar *toolbar);
controls::CommandBar uiprivWinUIAttachToolbar(uiToolbar *toolbar, uiWindow *window);

inline uiControl *uiprivWinUIAvailableControl(uiControl *control)
{
	return uiprivControlDestroyPending(control) ? nullptr : control;
}

class WinUIUserCallback {
	const bool entered;

public:
	explicit WinUIUserCallback(uiControl *control) : entered(uiprivUserCallbackEnter(control)) {}
	~WinUIUserCallback()
	{
		if (entered)
			uiprivUserCallbackLeave();
	}
	explicit operator bool() const { return entered; }
	WinUIUserCallback(const WinUIUserCallback &) = delete;
	WinUIUserCallback &operator=(const WinUIUserCallback &) = delete;
};

template<typename Class, typename... Args>
void uiprivWinUIInvokeCallback(Class *sender, void (*callback)(Class *, Args...), Args... args)
{
	if (callback == nullptr)
		return;
	if (WinUIUserCallback scope{uiControl(sender)}; scope)
		callback(sender, args...);
}

template<typename T>
T *uiprivWinUINewControl(uint32_t signature, const char *name)
{
	uiControl *storage = uiprivWinUIAllocControl(sizeof(T), signature, name);
	const uiControl base = *storage;

	return new (storage) T{{base}};
}

template<typename T>
void uiprivWinUIDestroyChild(T *child)
{
	if (child->base.parent != nullptr)
		uiprivUserBug("detach a WinUI control from its parent before destroying it");
	std::destroy_at(child);
	uiprivWinUIFreeControl(child);
}

class WinUIEventGuard {
	bool &suppressed;
	const bool previous;

public:
	explicit WinUIEventGuard(bool &flag) : suppressed(flag), previous(flag)
	{
		suppressed = true;
	}

	~WinUIEventGuard()
	{
		suppressed = previous;
	}

	WinUIEventGuard(const WinUIEventGuard &) = delete;
	WinUIEventGuard &operator=(const WinUIEventGuard &) = delete;
};

#endif
