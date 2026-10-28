#ifndef __LIBUI_UIPRIV_WINDOWS_HPP__
#define __LIBUI_UIPRIV_WINDOWS_HPP__

#include "winapi.hpp"
#include "../ui.h"
#include "../ui_windows.h"
#include "../common/uipriv.h"
#include "resources.hpp"
#include "compilerver.hpp"

// Private messages for libui-owned window classes.
enum {
	msgQueued = WM_USER + 0x43,
	msgControlDestroyFlush,
	msgD2DScratchPaint,
	msgD2DScratchLButtonDown,
};

// alloc.cpp
extern void initAlloc(void);
extern void uninitAlloc(void);

// events.cpp
extern BOOL runWM_COMMAND(WPARAM wParam, LPARAM lParam, LRESULT *lResult);
extern BOOL runWM_NOTIFY(WPARAM wParam, LPARAM lParam, LRESULT *lResult);
extern BOOL runWM_HSCROLL(WPARAM wParam, LPARAM lParam, LRESULT *lResult);
extern void issueWM_WININICHANGE(WPARAM wParam, LPARAM lParam);

// utf16.cpp
#define emptyUTF16() ((WCHAR *) uiprivAlloc(1 * sizeof (WCHAR), "WCHAR[]"))
#define emptyUTF8() ((char *) uiprivAlloc(1 * sizeof (char), "char[]"))
extern WCHAR *toUTF16(const char *str);
extern char *toUTF8(const WCHAR *wstr);
extern WCHAR *utf16dup(const WCHAR *orig);
extern WCHAR *strf(const WCHAR *format, ...);
extern WCHAR *vstrf(const WCHAR *format, va_list ap);
extern char *LFtoCRLF(const char *lfonly);
extern void CRLFtoLF(char *s);
extern WCHAR *ftoutf16(double d);
extern WCHAR *itoutf16(int i);

// debug.cpp
// These helpers only report an error and return it. Callers must recover,
// return the failure, or terminate explicitly before using invalid state.
// see http://stackoverflow.com/questions/14421656/is-there-widely-available-wide-character-variant-of-file
// we turn __LINE__ into a string because PRIiMAX can't be converted to a wide string in MSVC (it seems to be defined as "ll" "i" according to the compiler errors)
// also note the use of __FUNCTION__ here; __func__ doesn't seem to work for some reason
#define _ws2(m) L ## m
#define _ws(m) _ws2(m)
#define _ws2n(m) L ## #m
#define _wsn(m) _ws2n(m)
#define debugargs const WCHAR *file, const WCHAR *line, const WCHAR *func
extern HRESULT _logLastError(debugargs, const WCHAR *s);
#ifdef _MSC_VER
#define logLastError(s) _logLastError(_ws(__FILE__), _wsn(__LINE__), _ws(__FUNCTION__), s)
#else
#define logLastError(s) _logLastError(_ws(__FILE__), _wsn(__LINE__), L"(function name unavailable)", s)
#endif
extern HRESULT _logHRESULT(debugargs, const WCHAR *s, HRESULT hr);
#ifdef _MSC_VER
#define logHRESULT(s, hr) _logHRESULT(_ws(__FILE__), _wsn(__LINE__), _ws(__FUNCTION__), s, hr)
#else
#define logHRESULT(s, hr) _logHRESULT(_ws(__FILE__), _wsn(__LINE__), L"(function name unavailable)", s, hr)
#endif

// winutil.cpp
extern int windowClassOf(HWND hwnd, ...);
extern void mapWindowRect(HWND from, HWND to, RECT *r);
extern DWORD getStyle(HWND hwnd);
extern void setStyle(HWND hwnd, DWORD style);
extern DWORD getExStyle(HWND hwnd);
extern void clientSizeToWindowSize(HWND hwnd, int *width, int *height, BOOL hasMenubar);
extern HWND parentOf(HWND child);
extern HWND parentToplevel(HWND child);
extern void setWindowInsertAfter(HWND hwnd, HWND insertAfter);
extern HWND getDlgItem(HWND hwnd, int id);
extern void invalidateRect(HWND hwnd, RECT *r, BOOL erase);

// text.cpp
extern double uiprivControlFontSize(HWND hwnd, HFONT font);
extern HFONT uiprivControlFontForSize(HWND hwnd, HFONT baseFont, double size);
extern WCHAR *windowTextAndLen(HWND hwnd, LRESULT *len);
extern WCHAR *windowText(HWND hwnd);
extern void setWindowText(HWND hwnd, WCHAR *wtext);
extern void uiprivWindowTextSize(HWND hwnd, HFONT font, int *width, int *height);

// init.cpp
extern HINSTANCE hInstance;
extern int nCmdShow;
extern HFONT hMessageFont;
extern HBRUSH hollowBrush;
extern uiInitOptions options;

// utilwin.cpp
extern HWND utilWindow;
extern const char *initUtilWindow(HICON hDefaultIcon, HCURSOR hDefaultCursor);
extern void uninitUtilWindow(void);
extern void uiprivFlushFailedControlDestroyPost(void);

// main.cpp
typedef struct uiprivTimer uiprivTimer;
struct uiprivTimer {
	int (*f)(void *);
	void *data;
	void (*release)(void *);
};
extern void uiprivInitQueue(void);
extern void uiprivUninitQueue(void);
extern void uiprivRunQueued(WPARAM id);
extern int registerMessageFilter(void);
extern void unregisterMessageFilter(void);
extern void uiprivFreeTimer(uiprivTimer *t);
extern BOOL uiprivTimerBeginCallback(uiprivTimer *timer);
extern void uiprivTimerEndCallback(uiprivTimer *timer);
extern void uiprivUninitTimers(void);

// parent.cpp
extern BOOL handleParentMessages(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam, LRESULT *lResult);

// d2dscratch.cpp
extern ATOM registerD2DScratchClass(HICON hDefaultIcon, HCURSOR hDefaultCursor);
extern void unregisterD2DScratchClass(void);
extern HWND newD2DScratch(HWND parent, RECT *rect, HMENU controlID, SUBCLASSPROC subclass, DWORD_PTR subclassData);

// area.cpp
#define areaClass L"libui_uiAreaClass"
extern ATOM registerAreaClass(HICON, HCURSOR);
extern void unregisterArea(void);

// areaevents.cpp
extern BOOL areaFilter(MSG *);

// window.cpp
extern ATOM registerWindowClass(HICON, HCURSOR);
extern void unregisterWindowClass(void);
extern void ensureMinimumWindowSize(uiWindow *);
extern uiWindow *activeWindow(void);
extern void disableAllWindowsExcept(uiWindow *which);
extern void enableAllWindowsExcept(uiWindow *which);

// toolbar.cpp
extern BOOL uiprivToolbarWindowsCommand(uiToolbar *, UINT);
extern BOOL uiprivToolbarWindowsNotify(uiToolbar *, NMHDR *, LRESULT *);
extern int uiprivToolbarWindowsHeight(uiToolbar *);
extern int uiprivToolbarWindowsLayout(uiToolbar *, int);

// container.cpp
#define containerClass L"libui_uiContainerClass"
extern ATOM initContainer(HICON, HCURSOR);
extern void uninitContainer(void);

// tabpage.cpp
struct tabPage {
	HWND hwnd;
	uiControl *child;
	BOOL margined;
};
extern struct tabPage *newTabPage(uiControl *child);
extern void tabPageDestroy(struct tabPage *tp);
extern void tabPageMinimumSize(struct tabPage *tp, int *width, int *height);

// colordialog.cpp
struct colorDialogRGBA {
	double r;
	double g;
	double b;
	double a;
};
extern BOOL showColorDialog(HWND parent, struct colorDialogRGBA *c);

// sizing.cpp
extern void getSizing(HWND hwnd, uiWindowsSizing *sizing, HFONT font);
extern void uiWindowsStandardPadding(HWND hwnd, int padded, int *x, int *y);

// MinGW workaround for the ID2D1RenderTarget::GetSize() ABI mismatch.
extern D2D1_SIZE_F realGetSize(ID2D1RenderTarget *rt);

// Declarations retained under their legacy names during the internal API migration.
#include "_uipriv_migrate.hpp"

// draw.cpp
extern ID2D1DCRenderTarget *makeHDCRenderTarget(HDC dc, RECT *r);

// image.cpp
extern IWICImagingFactory *uiprivWICFactory;
extern HRESULT uiprivInitImage(void);
extern void uiprivUninitImage(void);
extern void uiprivUninitImageView(void);
extern uiImage *uiprivImageCopy(const uiImage *i);
extern void uiprivImageSize(const uiImage *i, double *width, double *height);
extern IWICBitmap *uiprivImageAppropriateForDC(const uiImage *i, HDC dc);
extern IWICBitmap *uiprivImageAppropriateForSize(const uiImage *i,
	int pixelWidth, int pixelHeight);
extern HRESULT uiprivWICToGDI(IWICBitmap *b, HDC dc, int width, int height, HBITMAP *hb);
extern ID2D1Bitmap *uiprivImageBufferBitmap(const uiImageBuffer *, ID2D1RenderTarget *,
	const uiDrawImageBufferParams *, D2D1_RECT_F *);
extern void uiprivImageBufferForgetRenderTarget(ID2D1RenderTarget *);

// radiobuttons.cpp
extern void uiprivRadioButtonsSetFocus(uiRadioButtons *);

// tooltip.cpp
extern void uiprivDestroyTooltip(uiControl *c);
extern void uiprivAddTooltipToHWND(uiControl *c, HWND hwnd);
extern void uiprivRemoveTooltipFromHWND(uiControl *c, HWND hwnd);

extern void uiprivSliderSetControlTooltip(uiSlider *s, int active);

#endif
