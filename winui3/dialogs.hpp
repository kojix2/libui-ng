#ifndef LIBUI_WINUI3_DIALOGS_HPP
#define LIBUI_WINUI3_DIALOGS_HPP

#include "../windows/winapi.hpp"
#include <cstdio>
#include <winrt/base.h>
#include "../ui.h"
#include "../common/uipriv.h"

extern void disableAllWindowsExcept(uiWindow *window);
extern void enableAllWindowsExcept(uiWindow *window);
extern char *uiprivWinUICopyText(const std::string &text);

static WCHAR *toUTF16(const char *input)
{
	const auto text = winrt::to_hstring(input);
	const size_t bytes = (text.size() + 1) * sizeof (WCHAR);
	auto *copy = static_cast<WCHAR *>(uiprivAlloc(bytes, "WCHAR[]"));

	memcpy(copy, text.c_str(), bytes);
	return copy;
}

static char *toUTF8(const WCHAR *input)
{
	return uiprivWinUICopyText(winrt::to_string(winrt::hstring(input)));
}

static void logHRESULT(const WCHAR *what, HRESULT error)
{
	fwprintf(stderr, L"libui: %ls (0x%08lX)\n", what, static_cast<unsigned long>(error));
}

#endif
