#include "../../ui.h"
#include <stdio.h>
#include <windows.h>
#include <commctrl.h>

struct tooltipSearch {
	HWND tool;
	int matches;
};

static BOOL CALLBACK findTooltip(HWND hwnd, LPARAM data)
{
	struct tooltipSearch *search = (struct tooltipSearch *) data;
	WCHAR className[64];
	TTTOOLINFOW info = { 0 };

	if (!GetClassNameW(hwnd, className, 64) ||
		lstrcmpW(className, TOOLTIPS_CLASSW) != 0)
		return TRUE;
	if (search->tool == NULL) {
		search->matches++;
		return TRUE;
	}
	info.cbSize = sizeof info;
	info.hwnd = search->tool;
	info.uId = (UINT_PTR) search->tool;
	if (SendMessageW(hwnd, TTM_GETTOOLINFOW, 0, (LPARAM) &info))
		search->matches++;
	return TRUE;
}

static int tooltipsFor(HWND tool)
{
	struct tooltipSearch search = { 0 };

	search.tool = tool;
	EnumThreadWindows(GetCurrentThreadId(), findTooltip, (LPARAM) &search);
	return search.matches;
}

static int spinboxTooltipSurvivesRelayout(void)
{
	uiSpinbox *spinbox;
	HWND container, oldUpdown, newUpdown;
	int ok, count, i;

	spinbox = uiNewSpinbox(0, 10);
	container = (HWND) uiControlHandle(uiControl(spinbox));
	oldUpdown = FindWindowExW(container, NULL, UPDOWN_CLASSW, NULL);
	uiControlSetTooltip(uiControl(spinbox), "spinbox tooltip");
	ok = oldUpdown != NULL && tooltipsFor(oldUpdown) == 1;
	count = tooltipsFor(NULL);
	for (i = 0; i < 3; i++) {
		MoveWindow(container, 0, 0, 240 + i, 40, TRUE);
		newUpdown = FindWindowExW(container, NULL, UPDOWN_CLASSW, NULL);
		ok = ok && newUpdown != NULL && tooltipsFor(newUpdown) == 1 &&
			tooltipsFor(NULL) == count;
		if (oldUpdown != newUpdown)
			ok = ok && tooltipsFor(oldUpdown) == 0;
		oldUpdown = newUpdown;
	}
	uiControlSetTooltip(uiControl(spinbox), NULL);
	uiControlDestroy(uiControl(spinbox));
	return ok;
}

static int windowIsAbove(HWND front, HWND back)
{
	HWND next;

	for (next = GetWindow(front, GW_HWNDNEXT); next != NULL;
		next = GetWindow(next, GW_HWNDNEXT))
		if (next == back)
			return 1;
	return 0;
}

static int tooltipKeepsOwnerZOrder(void)
{
	uiWindow *owner, *other;
	uiLabel *label;
	HWND ownerHandle, otherHandle, labelHandle;
	int offscreenX, y, ok;
	UINT showFlags = SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW;

	owner = uiNewWindow("Tooltip owner", 200, 100, 0);
	other = uiNewWindow("Other window", 200, 100, 0);
	label = uiNewLabel("status");
	uiWindowSetChild(owner, uiControl(label));
	ownerHandle = (HWND) uiControlHandle(uiControl(owner));
	otherHandle = (HWND) uiControlHandle(uiControl(other));
	labelHandle = (HWND) uiControlHandle(uiControl(label));
	// Win32 does not reorder a hidden owner the same way as a visible one.
	offscreenX = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN);
	y = GetSystemMetrics(SM_YVIRTUALSCREEN);
	ok = SetWindowPos(ownerHandle, HWND_TOP, offscreenX, y, 0, 0, showFlags);
	uiControlSetTooltip(uiControl(label), "initial tooltip");
	ok = SetWindowPos(otherHandle, HWND_TOP, offscreenX, y, 0, 0, showFlags) && ok &&
		windowIsAbove(otherHandle, ownerHandle);
	if (!ok)
		fputs("Could not establish initial window order for tooltip test.\n", stderr);
	else {
		uiControlSetTooltip(uiControl(label), "replacement tooltip");
		if (!windowIsAbove(otherHandle, ownerHandle)) {
			fputs("Updating a tooltip changed the window order.\n", stderr);
			ok = 0;
		} else if (tooltipsFor(labelHandle) != 1) {
			fputs("Updating a tooltip lost the tooltip.\n", stderr);
			ok = 0;
		}
	}
	uiControlDestroy(uiControl(other));
	uiControlDestroy(uiControl(owner));
	return ok;
}

int main(void)
{
	uiInitOptions options = { 0 };
	uiImageView *imageView;
	uiLabel *label;
	const char *error;
	HINSTANCE imageViewInstance;
	WNDCLASSW imageViewClass;
	int ok;

	error = uiInit(&options);
	if (error != NULL) {
		uiFreeInitError(error);
		return 1;
	}
	label = uiNewLabel("status");
	uiControlSetTooltip(uiControl(label), "label tooltip");
	uiControlDestroy(uiControl(label));
	imageView = uiNewImageView();
	imageViewInstance = (HINSTANCE) GetWindowLongPtrW(
		(HWND) uiControlHandle(uiControl(imageView)), GWLP_HINSTANCE);
	uiControlSetTooltip(uiControl(imageView), "image view tooltip");
	uiControlDestroy(uiControl(imageView));
	ok = spinboxTooltipSurvivesRelayout();
	ok = tooltipKeepsOwnerZOrder() && ok;
	uiUninit();
	if (GetClassInfoW(imageViewInstance, L"libui_uiImageViewClass", &imageViewClass))
		ok = 0;
	// A later initialization must register and release the class again.
	error = uiInit(&options);
	if (error != NULL) {
		uiFreeInitError(error);
		return 1;
	}
	imageView = uiNewImageView();
	uiControlDestroy(uiControl(imageView));
	uiUninit();
	if (GetClassInfoW(imageViewInstance, L"libui_uiImageViewClass", &imageViewClass))
		ok = 0;
	return ok ? 0 : 1;
}
