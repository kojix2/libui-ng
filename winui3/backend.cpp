#include "control.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <mddbootstrap.h>
#include <WindowsAppSDK-VersionInfo.h>
#include <Microsoft.UI.Dispatching.Interop.h>
#include <microsoft.ui.xaml.window.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.Xaml.Hosting.h>
#include <winrt/Microsoft.UI.Xaml.Markup.h>
#include <winrt/Microsoft.UI.Xaml.XamlTypeInfo.h>
#include <winrt/Windows.Foundation.Collections.h>

namespace dispatching = winrt::Microsoft::UI::Dispatching;
namespace windowing = winrt::Microsoft::UI::Windowing;

static dispatching::DispatcherQueueController dispatcher{nullptr};
static xaml::Application application{nullptr};
static xaml::Hosting::WindowsXamlManager xamlManager{nullptr};
static bool bootstrapped;
static bool apartmentInitialized;
static bool drawingInitialized;
static DWORD uiThread;
static size_t liveControls;
static const uint32_t winui3ControlSignature = 0x57695533;

// A C host has no generated App.xaml metadata provider for the control styles.
struct WinUIApplication : xaml::ApplicationT<WinUIApplication, xaml::Markup::IXamlMetadataProvider> {
	xaml::Markup::IXamlMetadataProvider metadata{nullptr};

	xaml::Markup::IXamlMetadataProvider const &provider()
	{
		if (!metadata)
			metadata = xaml::XamlTypeInfo::XamlControlsXamlMetaDataProvider();
		return metadata;
	}

	xaml::Markup::IXamlType GetXamlType(winrt::Windows::UI::Xaml::Interop::TypeName const &type)
	{
		return provider().GetXamlType(type);
	}

	xaml::Markup::IXamlType GetXamlType(winrt::hstring const &name)
	{
		return provider().GetXamlType(name);
	}

	winrt::com_array<xaml::Markup::XmlnsDefinition> GetXmlnsDefinitions()
	{
		return provider().GetXmlnsDefinitions();
	}
};

struct uiWindow {
	uiControl c;
	xaml::Window native{nullptr};
	windowing::AppWindow appWindow{nullptr};
	controls::Border content{nullptr};
	controls::Border toolbarHost{nullptr};
	controls::MenuBar menu{nullptr};
	uiToolbar *toolbar = nullptr;
	HWND hwnd = nullptr;
	bool enabled = true;
	bool nativeClosed = false;
	uiControl *child = nullptr;
	winrt::event_token closingToken{};
	winrt::event_token closedToken{};
	int (*onClosing)(uiWindow *, void *) = nullptr;
	void *closingData = nullptr;
};

static std::vector<uiWindow *> windows;
static std::vector<HWND> dialogOwners;

static void syncWindowEnabled(uiWindow *window)
{
	const bool blocked = std::any_of(dialogOwners.begin(), dialogOwners.end(), [window](HWND owner) {
		return window->hwnd != owner;
	});
	EnableWindow(window->hwnd, window->enabled && !blocked);
}

void disableAllWindowsExcept(uiWindow *window)
{
	dialogOwners.push_back(window != nullptr ? window->hwnd : nullptr);
	for (auto *other : windows) {
		if (other != window)
			syncWindowEnabled(other);
	}
}

void enableAllWindowsExcept(uiWindow *window)
{
	dialogOwners.pop_back();
	for (auto *other : windows)
		syncWindowEnabled(other);
}

void *uiprivAlloc(size_t size, const char *type)
{
	void *storage = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, size);
	if (storage == nullptr)
		abort();
	return storage;
}

void *uiprivRealloc(void *storage, size_t size, const char *type)
{
	if (storage == nullptr)
		return uiprivAlloc(size, type);
	void *resized = HeapReAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, storage, size);
	if (resized == nullptr)
		abort();
	return resized;
}

void uiprivFree(void *storage)
{
	if (storage != nullptr)
		HeapFree(GetProcessHeap(), 0, storage);
}

int uiprivStricmp(const char *a, const char *b)
{
	return _wcsicmp(winrt::to_hstring(a).c_str(), winrt::to_hstring(b).c_str());
}

void uiprivRealBug(const char *file, const char *line, const char *func,
	const char *prefix, const char *format, va_list arguments)
{
	fprintf(stderr, "%s:%s: %s: %s", file, line, func, prefix);
	vfprintf(stderr, format, arguments);
	fputc('\n', stderr);
	abort();
}

char *uiprivWinUICopyText(const std::string &text)
{
	char *copy = static_cast<char *>(uiprivAlloc(text.size() + 1, "char[]"));
	memcpy(copy, text.c_str(), text.size() + 1);
	return copy;
}

static void shutDownRuntime()
{
	if (drawingInitialized) {
		uiprivWinUIUninitDrawing();
		drawingInitialized = false;
	}
	if (xamlManager) {
		xamlManager.Close();
		xamlManager = nullptr;
	}
	if (dispatcher) {
		dispatcher.ShutdownQueue();
		dispatcher = nullptr;
	}
	application = nullptr;
	if (apartmentInitialized) {
		winrt::uninit_apartment();
		apartmentInitialized = false;
	}
	if (bootstrapped) {
		MddBootstrapShutdown();
		bootstrapped = false;
	}
}

const char *uiInit(uiInitOptions *options)
{
	const char *stage = "initialize the Windows App SDK runtime";

	if (uiThread != 0)
		return uiprivWinUICopyText("libui is already initialized");

	try {
		PACKAGE_VERSION minimum{};
		minimum.Version = WINDOWSAPPSDK_RUNTIME_VERSION_UINT64;
		winrt::check_hresult(MddBootstrapInitialize2(WINDOWSAPPSDK_RELEASE_MAJORMINOR,
			WINDOWSAPPSDK_RELEASE_VERSION_TAG_W, minimum, MddBootstrapInitializeOptions_None));
		bootstrapped = true;

		stage = "initialize the UI thread apartment";
		winrt::init_apartment(winrt::apartment_type::single_threaded);
		apartmentInitialized = true;

		stage = "initialize Windows drawing";
		winrt::check_hresult(uiprivWinUIInitDrawing());
		drawingInitialized = true;

		stage = "create the UI thread dispatcher";
		dispatcher = dispatching::DispatcherQueueController::CreateOnCurrentThread();

		// Initialize XAML without entering Application.Start's event loop.
		stage = "initialize WinUI XAML";
		application = winrt::make<WinUIApplication>();
		xamlManager = xaml::Hosting::WindowsXamlManager::InitializeForCurrentThread();
		stage = "load WinUI control resources";
		application.Resources().MergedDictionaries().Append(controls::XamlControlsResources());
	} catch (const winrt::hresult_error &error) {
		char code[16];
		snprintf(code, sizeof code, "0x%08lx", static_cast<unsigned long>(error.code().value));
		auto message = std::string("Cannot ") + stage + " (" + code + "): " +
			winrt::to_string(error.message());
		shutDownRuntime();
		return uiprivWinUICopyText(message);
	}

	uiThread = GetCurrentThreadId();
	return nullptr;
}

void uiUninit(void)
{
	if (GetCurrentThreadId() != uiThread)
		uiprivUserBug("uiUninit() must be called on the initialized UI thread");
	uiprivControlDestroyUninit();
	if (liveControls != 0)
		uiprivUserBug("destroy all WinUI controls before calling uiUninit()");

	uiprivWinUIResetMenus();
	shutDownRuntime();
	uiThread = 0;
}

void uiFreeInitError(const char *error)
{
	uiprivFree(const_cast<char *>(error));
}

void uiFreeText(char *text)
{
	uiprivFree(text);
}

void uiMainSteps(void)
{
	// uiInit() has already created the dispatcher on this thread.
}

void uiprivScheduleControlDestroyFlush(uintptr_t id)
{
	dispatcher.DispatcherQueue().TryEnqueue([id] { uiprivControlDestroyFlush(id); });
}

int uiMainStep(int wait)
{
	MSG message;
	if (uiprivControlDestroyFlushAtMainLoopBoundary())
		return 1;

	if (wait) {
		if (GetMessageW(&message, nullptr, 0, 0) <= 0) {
			uiprivControlDestroyMainLoopExit();
			return 0;
		}
	} else {
		if (!PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
			return 1;
		if (message.message == WM_QUIT) {
			uiprivControlDestroyMainLoopExit();
			return 0;
		}
	}

	if (!ContentPreTranslateMessage(&message)) {
		TranslateMessage(&message);
		DispatchMessageW(&message);
	}
	return 1;
}

void uiMain(void)
{
	while (uiMainStep(1))
		;
}

void uiQuit(void)
{
	PostQuitMessage(0);
}

uiControl *uiprivWinUIAllocControl(size_t size, uint32_t signature, const char *name)
{
	uiControl *control = uiAllocControl(size, winui3ControlSignature, signature, name);
	liveControls++;
	return control;
}

void uiprivWinUIFreeControl(void *control)
{
	uiprivControlFreeStorage(static_cast<uiControl *>(control));
	liveControls--;
}

static WinUIControl &winuiChild(uiControl *control)
{
	return *reinterpret_cast<WinUIControl *>(control);
}

xaml::FrameworkElement uiprivWinUIAttachable(uiControl *parent, uiControl *child)
{
	if (child == nullptr || child->OSSignature != winui3ControlSignature || uiControlToplevel(child))
		uiprivUserBug("expected a WinUI child control");

	uiControlVerifySetParent(child, parent);
	for (uiControl *ancestor = parent; ancestor != nullptr; ancestor = uiControlParent(ancestor)) {
		if (ancestor == child)
			uiprivUserBug("cannot attach a control to itself or to one of its descendants");
	}
	return winuiChild(child).element;
}

void uiprivWinUISyncEnabled(uiControl *control)
{
	const bool enabled = uiControlEnabledToUser(control) != 0;
	auto element = winuiChild(control).element;
	auto nativeControl = element.try_as<controls::Control>();

	if (nativeControl)
		nativeControl.IsEnabled(enabled);
	else
		element.IsHitTestVisible(enabled);
	if (control->TypeSignature == uiEntrySignature)
		uiprivWinUISyncPasswordEntry(uiEntry(control), enabled);
	uiprivWinUISyncDescendants(control);
}

static void setChildVisibility(uiControl *control, xaml::Visibility visibility)
{
	auto &child = winuiChild(control);

	child.element.Visibility(visibility);
	uiprivWinUIChildVisibilityChanged(child.parent);
}

void uiprivWinUIInitChild(WinUIControl &child, const xaml::FrameworkElement &element,
	void (*destroy)(uiControl *))
{
	child.element = element;
	child.c.Destroy = destroy;
	child.c.Handle = [](uiControl *) -> uintptr_t { return 0; };
	child.c.Parent = [](uiControl *control) { return winuiChild(control).parent; };
	child.c.SetParent = [](uiControl *control, uiControl *parent) {
		uiControlVerifySetParent(control, parent);
		auto &child = winuiChild(control);
		child.parent = parent;
		if (parent != nullptr) {
			const bool center = parent->TypeSignature == uiWindowSignature &&
				control->TypeSignature == uiButtonSignature;
			child.element.HorizontalAlignment(center ? xaml::HorizontalAlignment::Center :
				xaml::HorizontalAlignment::Stretch);
			child.element.VerticalAlignment(center ? xaml::VerticalAlignment::Center :
				xaml::VerticalAlignment::Stretch);
		}
		uiprivWinUISyncEnabled(control);
	};
	child.c.Toplevel = [](uiControl *) { return 0; };
	child.c.Visible = [](uiControl *control) -> int {
		return winuiChild(control).element.Visibility() == xaml::Visibility::Visible;
	};
	child.c.Show = [](uiControl *control) { setChildVisibility(control, xaml::Visibility::Visible); };
	child.c.Hide = [](uiControl *control) { setChildVisibility(control, xaml::Visibility::Collapsed); };
	child.c.Enabled = [](uiControl *control) -> int { return winuiChild(control).enabled; };
	child.c.Enable = [](uiControl *control) {
		winuiChild(control).enabled = true;
		uiprivWinUISyncEnabled(control);
	};
	child.c.Disable = [](uiControl *control) {
		winuiChild(control).enabled = false;
		uiprivWinUISyncEnabled(control);
	};
}

static void releaseWindow(uiWindow *window)
{
	const auto found = std::find(windows.begin(), windows.end(), window);
	if (found != windows.end())
		windows.erase(found);
	uiprivWinUIRemoveMenuBar(window);
	uiWindowSetToolbar(window, nullptr);
	if (window->child != nullptr) {
		uiControl *child = window->child;
		window->content.Child(nullptr);
		window->child = nullptr;
		uiControlSetParent(child, nullptr);
		uiControlDestroy(child);
	}
	std::destroy_at(window);
	uiprivWinUIFreeControl(window);
}

static void destroyWindow(uiControl *control)
{
	uiWindow *window = uiWindow(control);

	if (!window->nativeClosed) {
		window->appWindow.Closing(window->closingToken);
		window->native.Closed(window->closedToken);
		window->native.Content(nullptr);
		window->native.Close();
	}
	releaseWindow(window);
}

uiWindow *uiNewWindow(const char *title, int width, int height, int hasMenubar)
{
	uiprivWinUIFreezeMenuShortcuts();
	xaml::Window native;
	windowing::AppWindow appWindow = native.AppWindow();
	controls::Border content;
	HWND hwnd = nullptr;
	uiWindow *window;

	winrt::check_hresult(native.as<IWindowNative>()->get_WindowHandle(&hwnd));
	native.Title(winrt::to_hstring(title));
	appWindow.ResizeClient({width, height});
	window = uiprivWinUINewControl<struct uiWindow>(uiWindowSignature, "uiWindow");
	window->native = native;
	window->appWindow = appWindow;
	window->content = content;
	window->hwnd = hwnd;
	controls::Grid layout;
	controls::RowDefinition menuRow;
	controls::RowDefinition toolbarRow;
	controls::RowDefinition childRow;
	menuRow.Height({1.0, xaml::GridUnitType::Auto});
	toolbarRow.Height({1.0, xaml::GridUnitType::Auto});
	childRow.Height({1.0, xaml::GridUnitType::Star});
	layout.RowDefinitions().Append(menuRow);
	layout.RowDefinitions().Append(toolbarRow);
	layout.RowDefinitions().Append(childRow);
	if (hasMenubar) {
		window->menu = uiprivWinUIMakeMenuBar(window);
		layout.Children().Append(window->menu);
	}
	window->toolbarHost = controls::Border();
	controls::Grid::SetRow(window->toolbarHost, 1);
	layout.Children().Append(window->toolbarHost);
	controls::Grid::SetRow(content, 2);
	layout.Children().Append(content);
	native.Content(layout);
	window->c.Destroy = destroyWindow;
	window->c.Handle = [](uiControl *c) { return reinterpret_cast<uintptr_t>(uiWindow(c)->hwnd); };
	window->c.Parent = [](uiControl *) -> uiControl * { return nullptr; };
	window->c.SetParent = [](uiControl *, uiControl *) {
		uiprivUserBug("cannot set the parent of a WinUI window");
	};
	window->c.Toplevel = [](uiControl *) { return 1; };
	window->c.Visible = [](uiControl *c) -> int { return uiWindow(c)->appWindow.IsVisible(); };
	window->c.Show = [](uiControl *c) { uiWindow(c)->native.Activate(); };
	window->c.Hide = [](uiControl *c) {
		if (!uiWindow(c)->nativeClosed)
			uiWindow(c)->appWindow.Hide();
	};
	window->c.Enabled = [](uiControl *c) -> int { return uiWindow(c)->enabled; };
	window->c.Enable = [](uiControl *c) {
		uiWindow *window = uiWindow(c);
		window->enabled = true;
		syncWindowEnabled(window);
		if (window->child != nullptr)
			uiprivWinUISyncEnabled(window->child);
	};
	window->c.Disable = [](uiControl *c) {
		uiWindow *window = uiWindow(c);
		window->enabled = false;
		syncWindowEnabled(window);
		if (window->child != nullptr)
			uiprivWinUISyncEnabled(window->child);
	};
	window->closingToken = appWindow.Closing([window](auto const &, auto const &args) {
		args.Cancel(true);
		if (WinUIUserCallback scope{uiControl(window)}; scope && window->onClosing != nullptr) {
			if (window->onClosing(window, window->closingData) != 0)
				uiControlDestroy(uiControl(window));
		}
	});
	window->closedToken = native.Closed([window](auto const &, auto const &) {
		window->appWindow.Closing(window->closingToken);
		window->native.Closed(window->closedToken);
		window->nativeClosed = true;
		uiControlDestroy(uiControl(window));
	});
	windows.push_back(window);
	syncWindowEnabled(window);
	return window;
}

char *uiWindowTitle(uiWindow *window)
{
	return uiprivWinUICopyText(winrt::to_string(window->native.Title()));
}

void uiWindowSetTitle(uiWindow *window, const char *title)
{
	window->native.Title(winrt::to_hstring(title));
}

void uiWindowPosition(uiWindow *window, int *x, int *y)
{
	const auto position = window->appWindow.Position();
	*x = position.X;
	*y = position.Y;
}

void uiWindowSetPosition(uiWindow *window, int x, int y)
{
	window->appWindow.Move({x, y});
}

void uiWindowContentSize(uiWindow *window, int *width, int *height)
{
	const auto client = window->appWindow.ClientSize();
	*width = client.Width;
	*height = client.Height;
	if (const auto root = window->content.XamlRoot()) {
		const double menuHeight = window->menu ? window->menu.ActualHeight() : 0.0;
		const double toolbarHeight = window->toolbarHost.ActualHeight();
		const auto reserved = static_cast<int>(std::lround((menuHeight + toolbarHeight) * root.RasterizationScale()));
		*height = (std::max)(0, *height - reserved);
	}
}

void uiWindowOnClosing(uiWindow *window, int (*callback)(uiWindow *, void *), void *data)
{
	window->onClosing = callback;
	window->closingData = data;
}

void uiWindowSetToolbar(uiWindow *window, uiToolbar *toolbar)
{
	if (window->toolbar == toolbar)
		return;
	uiprivWinUIVerifyToolbarAttachment(toolbar, window);
	if (window->toolbar != nullptr) {
		window->toolbarHost.Child(nullptr);
		uiprivWinUIDetachToolbar(window->toolbar);
	}
	window->toolbar = toolbar;
	if (toolbar != nullptr)
		window->toolbarHost.Child(uiprivWinUIAttachToolbar(toolbar, window));
}

uiToolbar *uiWindowToolbar(uiWindow *window)
{
	return window->toolbar;
}

void uiWindowSetChild(uiWindow *window, uiControl *child)
{
	xaml::UIElement content{nullptr};

	if (window->child == child)
		return;
	if (child != nullptr)
		content = uiprivWinUIAttachable(uiControl(window), child);

	window->content.Child(content);
	if (window->child != nullptr)
		uiControlSetParent(window->child, nullptr);
	window->child = child;
	if (child != nullptr)
		uiControlSetParent(child, uiControl(window));
}

uiControl *uiWindowChild(uiWindow *window)
{
	return uiprivWinUIAvailableControl(window->child);
}

int uiWindowMargined(uiWindow *window)
{
	return window->content.Padding().Left != 0;
}

void uiWindowSetMargined(uiWindow *window, int margined)
{
	const double padding = margined != 0 ? 12.0 : 0.0;

	window->content.Padding({padding, padding, padding, padding});
}
