#include "unit.h"

#ifdef _WIN32
#include <windows.h>
#endif

#define uiWindowFromState(s) (((struct state *)*(s))->w)

static void windowNew(void **state)
{
	uiInitOptions o = {0};
	uiWindow *w;

	assert_null(uiInit(&o));
	w = uiNewWindow(UNIT_TEST_WINDOW_TITLE, UNIT_TEST_WINDOW_WIDTH, UNIT_TEST_WINDOW_HEIGHT, 0);
	uiWindowOnClosing(w, unitWindowOnClosingQuit, NULL);
	uiControlShow(uiControl(w));

	//uiMain();
	uiMainSteps();
	uiMainStep(1);
	uiControlDestroy(uiControl(w));
	uiUninit();
}

static void windowSetChild(void **state)
{
	uiWindow *w = uiWindowFromState(state);
	uiControl *child = uiControl(uiNewLabel("child"));
	uiControl *replacement = uiControl(uiNewButton("replacement"));

	assert_null(uiWindowChild(w));
	uiWindowSetChild(w, child);
	assert_ptr_equal(uiWindowChild(w), child);
	uiWindowSetChild(w, replacement);
	assert_null(uiControlParent(child));
	assert_ptr_equal(uiWindowChild(w), replacement);
	uiWindowSetChild(w, NULL);
	assert_null(uiWindowChild(w));
	assert_null(uiControlParent(replacement));
	uiControlDestroy(replacement);
	uiControlDestroy(child);
}

static void windowDefaultMargined(void **state)
{
	uiWindow *w = uiWindowFromState(state);

	assert_int_equal(uiWindowMargined(w), 0);
}

static void windowMargined(void **state)
{
	uiWindow *w = uiWindowFromState(state);

	uiWindowSetMargined(w, 1);
	assert_int_equal(uiWindowMargined(w), 1);

	uiWindowSetMargined(w, 0);
	assert_int_equal(uiWindowMargined(w), 0);
}

static void windowDefaultTitle(void **state)
{
	uiWindow *w = uiWindowFromState(state);
	char *rv;

	rv = uiWindowTitle(w);
	assert_string_equal(rv, UNIT_TEST_WINDOW_TITLE);
	uiFreeText(rv);
}

static void windowSetTitle(void **state)
{
	uiWindow *w = uiWindowFromState(state);
	const char *text = "SetTitle";
	char *rv;

	uiWindowSetTitle(w, text);
	rv = uiWindowTitle(w);
	assert_string_equal(rv, text);
	uiFreeText(rv);
}

static void windowDefaultContentSize(void **state)
{
	uiWindow *w = uiWindowFromState(state);
	int width, height;

	uiWindowContentSize(w, &width, &height);
	assert_int_equal(width, UNIT_TEST_WINDOW_WIDTH);
	assert_int_equal(height, UNIT_TEST_WINDOW_HEIGHT);
}

static void windowSetPosition(void **state)
{
	uiWindow *w = uiWindowFromState(state);
	int x, y;

	uiWindowSetPosition(w, 0, 0);
	uiWindowPosition(w, &x, &y);
	assert_int_equal(x, 0);
	assert_int_equal(y, 0);

	uiWindowSetPosition(w, 1, 1);
	uiWindowPosition(w, &x, &y);
	assert_int_equal(x, 1);
	assert_int_equal(y, 1);
}

static void windowSetContentSize(void **state)
{
	uiWindow *w = uiWindowFromState(state);
	int width, height;

	uiWindowSetContentSize(w, UNIT_TEST_WINDOW_WIDTH + 10, UNIT_TEST_WINDOW_HEIGHT + 10);

	uiWindowContentSize(w, &width, &height);
	assert_int_equal(width, UNIT_TEST_WINDOW_WIDTH + 10);
	assert_int_equal(height, UNIT_TEST_WINDOW_HEIGHT + 10);
}

static void windowMarginedSetContentSize(void **state)
{
	uiWindow *w = uiWindowFromState(state);
	int width, height;

	uiWindowSetMargined(w, 0);
	uiWindowSetContentSize(w, UNIT_TEST_WINDOW_WIDTH + 10, UNIT_TEST_WINDOW_HEIGHT + 10);

	uiWindowContentSize(w, &width, &height);
	assert_int_equal(width, UNIT_TEST_WINDOW_WIDTH + 10);
	assert_int_equal(height, UNIT_TEST_WINDOW_HEIGHT + 10);

	uiWindowSetMargined(w, 1);
	uiWindowSetContentSize(w, UNIT_TEST_WINDOW_WIDTH + 10, UNIT_TEST_WINDOW_HEIGHT + 10);

	uiWindowContentSize(w, &width, &height);
	assert_int_equal(width, UNIT_TEST_WINDOW_WIDTH + 10);
	assert_int_equal(height, UNIT_TEST_WINDOW_HEIGHT + 10);
}

void onContentSizeChangedNoCall(uiWindow *w, void *data)
{
	function_called();
}

static void onWindowChangedIgnored(uiWindow *w, void *data)
{
	// Accept notifications after the setter has returned.
}

static void windowSetContentSizeNoSynchronousCallback(void **state)
{
	uiWindow *w = uiWindowFromState(state);

	uiWindowOnContentSizeChanged(w, onContentSizeChangedNoCall, NULL);
	uiWindowSetContentSize(w, UNIT_TEST_WINDOW_WIDTH + 10, UNIT_TEST_WINDOW_HEIGHT + 10);
	uiWindowSetContentSize(w, UNIT_TEST_WINDOW_WIDTH + 20, UNIT_TEST_WINDOW_HEIGHT + 20);

	// Accept notifications after the setters have returned.
	uiWindowOnContentSizeChanged(w, onWindowChangedIgnored, NULL);
}

static void windowSetConstrainedContentSizeNoSynchronousCallback(void **state)
{
	uiWindow *w = uiWindowFromState(state);
	uiButton *button;

	// Give the window a minimum size larger than the following request.
	button = uiNewButton("Window cannot shrink below its child");
	uiWindowSetChild(w, uiControl(button));
	uiWindowOnContentSizeChanged(w, onContentSizeChangedNoCall, NULL);
	uiWindowSetContentSize(w, 1, 1);

	/*
	The setter must not invoke the callback while it runs. The initial layout
	may later report a platform-constrained size when teardown shows the window;
	that notification is outside the scope of this test.
	*/
	uiWindowOnContentSizeChanged(w, onWindowChangedIgnored, NULL);
}

static void onPositionChangedNoCall(uiWindow *w, void *data)
{
	function_called();
}

static void windowSetPositionNoSynchronousCallback(void **state)
{
	uiWindow *w = uiWindowFromState(state);

	uiWindowOnPositionChanged(w, onPositionChangedNoCall, NULL);
	uiWindowSetPosition(w, 0, 0);
	uiWindowSetPosition(w, 1, 1);

	/*
	The setter must not invoke the callback while it runs. AppKit may later
	constrain the position when teardown shows the window; that notification is
	outside the scope of this test.
	*/
	uiWindowOnPositionChanged(w, onWindowChangedIgnored, NULL);
}

static int queuedCallbackCalled;

static void queuedCallback(void *data)
{
	queuedCallbackCalled = 1;
}

static void windowSettersDoNotRunEventLoop(void **state)
{
	uiWindow *w = uiWindowFromState(state);

	queuedCallbackCalled = 0;
	uiQueueMain(queuedCallback, NULL);
	uiWindowSetPosition(w, 1, 1);
	uiWindowSetContentSize(w, UNIT_TEST_WINDOW_WIDTH + 10, UNIT_TEST_WINDOW_HEIGHT + 10);
	assert_int_equal(queuedCallbackCalled, 0);
}

#ifdef _WIN32
static SIZE minimumWindowSize(uiWindow *w)
{
	MINMAXINFO info;
	SIZE size;

	ZeroMemory(&info, sizeof (MINMAXINFO));
	SendMessageW((HWND) uiControlHandle(uiControl(w)),
		WM_GETMINMAXINFO, 0, (LPARAM) (&info));
	size.cx = info.ptMinTrackSize.x;
	size.cy = info.ptMinTrackSize.y;
	return size;
}

static void assertHidingControlReducesWindowMinimum(uiWindow *w, uiControl *c)
{
	SIZE visible;
	SIZE hidden;
	SIZE restored;

	visible = minimumWindowSize(w);
	uiControlHide(c);
	hidden = minimumWindowSize(w);
	assert_true(hidden.cx < visible.cx);
	assert_true(hidden.cy < visible.cy);
	uiControlShow(c);
	restored = minimumWindowSize(w);
	assert_int_equal(restored.cx, visible.cx);
	assert_int_equal(restored.cy, visible.cy);
}

static void windowMinimumExcludesHiddenSingleChildren(void **state)
{
	uiWindow *w = uiWindowFromState(state);
	uiControl *child;
	uiGroup *group;
	uiTab *tab;

	child = uiControl(uiNewButton("window child"));
	uiControlSetMinimumSize(child, 600, 400);
	uiWindowSetChild(w, child);
	assertHidingControlReducesWindowMinimum(w, child);
	uiWindowSetChild(w, NULL);
	uiControlDestroy(child);

	group = uiNewGroup("group");
	child = uiControl(uiNewButton("group child"));
	uiControlSetMinimumSize(child, 600, 400);
	uiGroupSetChild(group, child);
	uiWindowSetChild(w, uiControl(group));
	assertHidingControlReducesWindowMinimum(w, child);
	uiWindowSetChild(w, NULL);
	uiControlDestroy(uiControl(group));

	tab = uiNewTab();
	child = uiControl(uiNewButton("tab child"));
	uiControlSetMinimumSize(child, 600, 400);
	uiTabAppend(tab, "Page", child);
	uiWindowSetChild(w, uiControl(tab));
	assertHidingControlReducesWindowMinimum(w, child);
	uiWindowSetChild(w, NULL);
	uiControlDestroy(uiControl(tab));
}

static int controlHeight(uiControl *c)
{
	RECT rect;

	assert_true(GetWindowRect((HWND) uiControlHandle(c), &rect));
	return rect.bottom - rect.top;
}

static void windowRelayoutsAncestorsWhenChildIsHidden(void **state)
{
	uiWindow *w = uiWindowFromState(state);
	uiBox *outer;
	uiBox *inner;
	uiControl *largeChild;
	uiControl *stretchySibling;
	int before;

	outer = uiNewVerticalBox();
	inner = uiNewVerticalBox();
	largeChild = uiControl(uiNewButton("large child"));
	stretchySibling = uiControl(uiNewButton("stretchy sibling"));
	uiControlSetMinimumSize(largeChild, 50, 100);
	uiBoxAppend(inner, largeChild, 0);
	uiBoxAppend(outer, uiControl(inner), 0);
	uiBoxAppend(outer, stretchySibling, 1);
	uiWindowSetChild(w, uiControl(outer));
	uiControlShow(uiControl(w));

	before = controlHeight(stretchySibling);
	assert_true(before > 0);
	uiControlHide(largeChild);
	assert_true(controlHeight(stretchySibling) > before);
}

static void windowRelayoutsAncestorsWhenGroupChildIsRemoved(void **state)
{
	uiWindow *w = uiWindowFromState(state);
	uiBox *outer;
	uiGroup *group;
	uiControl *largeChild;
	uiControl *stretchySibling;
	int before;

	outer = uiNewVerticalBox();
	group = uiNewGroup("group");
	largeChild = uiControl(uiNewButton("large child"));
	stretchySibling = uiControl(uiNewButton("stretchy sibling"));
	uiControlSetMinimumSize(largeChild, 50, 100);
	uiGroupSetChild(group, largeChild);
	uiBoxAppend(outer, uiControl(group), 0);
	uiBoxAppend(outer, stretchySibling, 1);
	uiWindowSetChild(w, uiControl(outer));
	uiControlShow(uiControl(w));

	before = controlHeight(stretchySibling);
	assert_true(before > 0);
	uiGroupSetChild(group, NULL);
	assert_true(controlHeight(stretchySibling) > before);
	uiControlDestroy(largeChild);
}
#endif

#define windowUnitTest(f) cmocka_unit_test_setup_teardown((f), \
		unitTestSetup, unitTestTeardown)

int windowRunUnitTests(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(windowNew),
		windowUnitTest(windowSetChild),
		windowUnitTest(windowDefaultMargined),
		windowUnitTest(windowMargined),
		windowUnitTest(windowDefaultTitle),
		windowUnitTest(windowDefaultContentSize),
		windowUnitTest(windowSetTitle),
		windowUnitTest(windowSetPosition),
		windowUnitTest(windowSetContentSize),
		windowUnitTest(windowMarginedSetContentSize),
		windowUnitTest(windowSetContentSizeNoSynchronousCallback),
		windowUnitTest(windowSetConstrainedContentSizeNoSynchronousCallback),
		windowUnitTest(windowSetPositionNoSynchronousCallback),
		windowUnitTest(windowSettersDoNotRunEventLoop),
	#ifdef _WIN32
		windowUnitTest(windowMinimumExcludesHiddenSingleChildren),
		windowUnitTest(windowRelayoutsAncestorsWhenChildIsHidden),
		windowUnitTest(windowRelayoutsAncestorsWhenGroupChildIsRemoved),
	#endif
	};

	return cmocka_run_group_tests_name("uiWindow", tests, unitTestsSetup, unitTestsTeardown);
}
