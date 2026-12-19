#ifndef LIBUI_WINDOWS_DRAWPLATFORM_HPP
#define LIBUI_WINDOWS_DRAWPLATFORM_HPP

#ifdef LIBUI_USE_WINUI3
#include "winapi.hpp"
#include "../ui.h"
#include "../common/uipriv.h"
#include <cstdlib>

#define emptyUTF16() ((WCHAR *) uiprivAlloc(sizeof (WCHAR), "WCHAR[]"))
#define emptyUTF8() ((char *) uiprivAlloc(sizeof (char), "char[]"))

WCHAR *toUTF16(const char *text);
WCHAR *vstrf(const WCHAR *format, va_list arguments);

[[noreturn]] static inline void logHRESULT(const WCHAR *operation, HRESULT error)
{
	fwprintf(stderr, L"libui: %ls (0x%08lX)\n", operation, static_cast<unsigned long>(error));
	std::abort();
}
#else
#include "uipriv_windows.hpp"
#endif

#endif
