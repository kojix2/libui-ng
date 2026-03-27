// 16 may 2015
#include "uipriv_windows.hpp"
#include <cstdlib>
#include <limits.h>

// You don't add controls directly to a tab control on Windows; instead you make them siblings and swap between them on a TCN_SELCHANGING/TCN_SELCHANGE notification pair.
// In addition, you use dialogs because they can be textured properly; other controls cannot. (Things will look wrong if the tab background in the current theme is fancy if you just use the tab background by itself; see http://stackoverflow.com/questions/30087540/why-are-my-programss-tab-controls-rendering-their-background-in-a-blocky-way-b.)

struct uiTab {
	uiWindowsControl c;
	HWND hwnd;			// of the outer container
	HWND tabHWND;		// of the tab control itself
	std::vector<struct tabPage *> *pages;
	HWND parent;
	void (*onSelected)(uiTab *, void *);
	void *onSelectedData;
	int suppressOnSelected;
};

// utility functions

static LRESULT curpage(uiTab *t)
{
	return SendMessageW(t->tabHWND, TCM_GETCURSEL, 0, 0);
}

static int currentPageIndex(uiTab *t)
{
	LRESULT page;

	page = curpage(t);
	if (page < 0 || ((size_t) page) >= t->pages->size())
		return -1;
	return (int) page;
}

static void setCurrentPage(uiTab *t, int i)
{
	SendMessageW(t->tabHWND, TCM_SETCURSEL, (WPARAM) i, 0);
}

static struct tabPage *tabPage(uiTab *t, int i)
{
	return (*(t->pages))[i];
}

static void tabPageRect(uiTab *t, RECT *r)
{
	// this rect needs to be in parent window coordinates, but TCM_ADJUSTRECT wants a window rect, which is screen coordinates
	// because we have each page as a sibling of the tab, use the tab's own rect as the input rect
	uiWindowsEnsureGetWindowRect(t->tabHWND, r);
	SendMessageW(t->tabHWND, TCM_ADJUSTRECT, (WPARAM) FALSE, (LPARAM) r);
	// and get it in terms of the container instead of the screen
	mapWindowRect(NULL, t->hwnd, r);
}

static void tabRelayout(uiTab *t)
{
	struct tabPage *page;
	RECT r;
	LONG_PTR controlID;
	HWND insertAfter;
	int current;

	// first move the tab control itself
	uiWindowsEnsureGetClientRect(t->hwnd, &r);
	uiWindowsEnsureMoveWindowDuringResize(t->tabHWND, r.left, r.top, r.right - r.left, r.bottom - r.top);

	// then the current page
	current = currentPageIndex(t);
	if (current == -1)
		return;
	page = tabPage(t, current);
	tabPageRect(t, &r);
	controlID = 100;
	insertAfter = NULL;
	uiWindowsEnsureMoveWindowDuringResize(page->hwnd, r.left, r.top, r.right - r.left, r.bottom - r.top);
	uiWindowsEnsureAssignControlIDZOrder(page->hwnd, &controlID, &insertAfter);
}

static void showHidePage(uiTab *t, LRESULT which, int hide)
{
	struct tabPage *page;

	if (which < 0 || ((size_t) which) >= t->pages->size())
		return;
	if (!uiprivUserCallbackEnter(uiControl(t)))
		return;
	page = tabPage(t, (int) which);
	if (hide)
		ShowWindow(page->hwnd, SW_HIDE);
	else {
		ShowWindow(page->hwnd, SW_SHOW);
		// we only resize the current page, so we have to resize it; before we can do that, we need to make sure we are of the right size
		uiWindowsControlMinimumSizeChanged(uiWindowsControl(t));
		if (!t->suppressOnSelected && !uiprivControlDestroyPending(uiControl(t)))
			(*t->onSelected)(t, t->onSelectedData);
	}
	uiprivUserCallbackLeave();
}

// control implementation

static BOOL onWM_NOTIFY(uiControl *c, HWND hwnd, NMHDR *nm, LRESULT *lResult)
{
	uiTab *t = uiTab(c);

	if (nm->code != TCN_SELCHANGING && nm->code != TCN_SELCHANGE)
		return FALSE;
	if (!uiprivUserCallbackEnter(uiControl(t))) {
		*lResult = 0;
		return TRUE;
	}
	showHidePage(t, curpage(t), nm->code == TCN_SELCHANGING);
	*lResult = 0;
	if (nm->code == TCN_SELCHANGING)
		*lResult = FALSE;
	uiprivUserCallbackLeave();
	return TRUE;
}

static void defaultOnSelected(uiTab *t, void *data)
{
	// do nothing
}

static void uiTabDestroy(uiControl *c)
{
	uiTab *t = uiTab(c);
	uiControl *child;

	uiTabOnSelected(t, defaultOnSelected, NULL);
	for (struct tabPage *&page : *(t->pages)) {
		child = page->child;
		tabPageDestroy(page);
		if (child != NULL) {
			uiControlSetParent(child, NULL);
			uiControlDestroy(child);
		}
	}
	delete t->pages;
	uiWindowsUnregisterWM_NOTIFYHandler(t->tabHWND);
	uiprivDestroyTooltip(c);
	uiWindowsEnsureDestroyWindow(t->tabHWND);
	uiWindowsEnsureDestroyWindow(t->hwnd);
	uiFreeControl(uiControl(t));
}

uiWindowsControlDefaultHandle(uiTab)
uiWindowsControlDefaultParent(uiTab)
uiWindowsControlDefaultSetParent(uiTab)
uiWindowsControlDefaultToplevel(uiTab)
uiWindowsControlDefaultVisible(uiTab)
uiWindowsControlDefaultShow(uiTab)
uiWindowsControlDefaultHide(uiTab)
uiWindowsControlDefaultEnabled(uiTab)
uiWindowsControlDefaultEnable(uiTab)
uiWindowsControlDefaultDisable(uiTab)

static void uiTabSyncEnableState(uiWindowsControl *c, int enabled)
{
	uiTab *t = uiTab(c);

	if (uiWindowsShouldStopSyncEnableState(uiWindowsControl(t), enabled))
		return;
	EnableWindow(t->tabHWND, enabled);
	for (struct tabPage *&page : *(t->pages))
		if (page->child != NULL)
			uiWindowsControlSyncEnableState(uiWindowsControl(page->child), enabled);
}

uiWindowsControlDefaultSetParentHWND(uiTab)

static void uiTabMinimumSize(uiWindowsControl *c, int *width, int *height)
{
	uiTab *t = uiTab(c);
	int pagewid, pageht;
	struct tabPage *page;
	RECT r;
	int current;
	int measuredWidth, measuredHeight;
	int64_t adjustedWidth, adjustedHeight;

	// only consider the current page
	pagewid = 0;
	pageht = 0;
	current = currentPageIndex(t);
	if (current != -1) {
		page = tabPage(t, current);
		tabPageMinimumSize(page, &pagewid, &pageht);
	}

	r.left = 0;
	r.top = 0;
	measuredWidth = pagewid;
	measuredHeight = pageht;
	if (measuredWidth > INT_MAX / 2)
		measuredWidth = INT_MAX / 2;
	if (measuredHeight > INT_MAX / 2)
		measuredHeight = INT_MAX / 2;
	r.right = measuredWidth;
	r.bottom = measuredHeight;
	// this also includes the tabs themselves
	SendMessageW(t->tabHWND, TCM_ADJUSTRECT, (WPARAM) TRUE, (LPARAM) (&r));
	adjustedWidth = (int64_t) pagewid + (int64_t) r.right -
		(int64_t) r.left - measuredWidth;
	adjustedHeight = (int64_t) pageht + (int64_t) r.bottom -
		(int64_t) r.top - measuredHeight;
	if (adjustedWidth < 0)
		adjustedWidth = 0;
	if (adjustedHeight < 0)
		adjustedHeight = 0;
	*width = adjustedWidth > INT_MAX ? INT_MAX : (int) adjustedWidth;
	*height = adjustedHeight > INT_MAX ? INT_MAX : (int) adjustedHeight;
}

static void uiTabMinimumSizeChanged(uiWindowsControl *c)
{
	uiTab *t = uiTab(c);

	tabRelayout(t);
}

uiWindowsControlDefaultLayoutRect(uiTab)
uiWindowsControlDefaultAssignControlIDZOrder(uiTab)

uiWindowsControlRelayoutOnChildVisibilityChanged(uiTab)

static void tabArrangePages(uiTab *t)
{
	LONG_PTR controlID = 100;
	HWND insertAfter = NULL;

	// TODO is this first or last?
	uiWindowsEnsureAssignControlIDZOrder(t->tabHWND, &controlID, &insertAfter);
	for (struct tabPage *&page : *(t->pages))
		uiWindowsEnsureAssignControlIDZOrder(page->hwnd, &controlID, &insertAfter);
}

void uiTabAppend(uiTab *t, const char *name, uiControl *child)
{
	uiTabInsertAt(t, name, (int) t->pages->size(), child);
}

void uiTabInsertAt(uiTab *t, const char *name, int n, uiControl *child)
{
	struct tabPage *page;
	LRESULT res;
	TCITEMW item;
	WCHAR *wname;
	int old;
	int selected;

	old = currentPageIndex(t);

	if (child != NULL)
		uiControlSetParent(child, uiControl(t));

	page = newTabPage(child);
	if (page == NULL) {
		if (child != NULL)
			uiControlSetParent(child, NULL);
		return;
	}
	uiWindowsEnsureSetParentHWND(page->hwnd, t->hwnd);

	ZeroMemory(&item, sizeof (TCITEMW));
	item.mask = TCIF_TEXT;
	wname = toUTF16(name);
	item.pszText = wname;
	res = SendMessageW(t->tabHWND, TCM_INSERTITEM, (WPARAM) n, (LPARAM) (&item));
	if (res == (LRESULT) -1) {
		logLastError(L"error adding tab to uiTab");
		tabPageDestroy(page);
		if (child != NULL)
			uiControlSetParent(child, NULL);
		uiprivFree(wname);
		return;
	}
	uiprivFree(wname);

	t->pages->insert(t->pages->begin() + (int) res, page);
	tabArrangePages(t);

	if (old == -1)
		selected = (int) res;
	else if (((int) res) <= old)
		selected = old + 1;
	else
		selected = old;
	setCurrentPage(t, selected);
	if (old == -1)
		showHidePage(t, selected, 0);
	else
		tabRelayout(t);
}

void uiTabDelete(uiTab *t, int n)
{
	struct tabPage *page;
	int old;
	int selected;
	int deletedCurrent;

	old = currentPageIndex(t);
	deletedCurrent = old == n;
	if (deletedCurrent)
		showHidePage(t, old, 1);
	// first delete the tab from the tab control
	// if this was the current tab, select and show another page below
	if (SendMessageW(t->tabHWND, TCM_DELETEITEM, (WPARAM) n, 0) == FALSE) {
		logLastError(L"error deleting uiTab tab");
		std::abort();
	}

	// now delete the page itself
	page = tabPage(t, n);
	if (page->child != NULL)
		uiControlSetParent(page->child, NULL);
	tabPageDestroy(page);
	t->pages->erase(t->pages->begin() + n);

	if (t->pages->size() == 0) {
		uiWindowsControlMinimumSizeChanged(uiWindowsControl(t));
		if (deletedCurrent && uiprivUserCallbackEnter(uiControl(t))) {
			(*t->onSelected)(t, t->onSelectedData);
			uiprivUserCallbackLeave();
		}
		return;
	}

	if (old == -1) {
		selected = n;
		if (((size_t) selected) >= t->pages->size())
			selected = (int) t->pages->size() - 1;
	} else if (n < old)
		selected = old - 1;
	else if (n > old)
		selected = old;
	else {
		selected = n;
		if (((size_t) selected) >= t->pages->size())
			selected = (int) t->pages->size() - 1;
	}
	setCurrentPage(t, selected);
	if (deletedCurrent || old == -1)
		showHidePage(t, selected, 0);
	else
		tabRelayout(t);
}

uiControl *uiTabChildAt(uiTab *t, int index)
{
	if (uiprivControlDestroyPending(uiControl(t)) || index < 0 || index >= uiTabNumPages(t))
		return NULL;
	return tabPage(t, index)->child;
}

int uiTabNumPages(uiTab *t)
{
	return (int) t->pages->size();
}

int uiTabMargined(uiTab *t, int n)
{
	return tabPage(t, n)->margined;
}

void uiTabSetMargined(uiTab *t, int n, int margined)
{
	struct tabPage *page;

	page = tabPage(t, n);
	page->margined = margined;
	// even if the page doesn't have a child it might still have a new minimum size with margins; this is the easiest way to verify it
	uiWindowsControlMinimumSizeChanged(uiWindowsControl(t));
}

static void onResize(uiWindowsControl *c)
{
	tabRelayout(uiTab(c));
}

void uiTabOnSelected(uiTab *t, void (*f)(uiTab *, void *), void *data)
{
	t->onSelected = f;
	t->onSelectedData = data;
}

int uiTabSelected(uiTab *t)
{
	return (int) curpage(t);
}

void uiTabSetSelected(uiTab *t, int index)
{
	int old;

	if (index < 0 || index >= uiTabNumPages(t))
		return;
	old = currentPageIndex(t);
	if (old == index)
		return;
	t->suppressOnSelected++;
	showHidePage(t, curpage(t), 1);
	setCurrentPage(t, index);
	showHidePage(t, index, 0);
	t->suppressOnSelected--;
}

uiTab *uiNewTab(void)
{
	uiTab *t;

	uiWindowsNewControl(uiTab, t);

	t->hwnd = uiWindowsMakeContainer(uiWindowsControl(t), onResize);

	t->tabHWND = uiWindowsEnsureCreateControlHWND(0,
		WC_TABCONTROLW, L"",
		TCS_TOOLTIPS | WS_TABSTOP,
		hInstance, NULL,
		TRUE);
	uiWindowsEnsureSetParentHWND(t->tabHWND, t->hwnd);

	uiWindowsRegisterWM_NOTIFYHandler(t->tabHWND, onWM_NOTIFY, uiControl(t));

	t->pages = new std::vector<struct tabPage *>;
	uiTabOnSelected(t, defaultOnSelected, NULL);

	return t;
}
