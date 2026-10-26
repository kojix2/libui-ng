#include "unit.h"
#include "../../common/uipriv.h"
#include <limits.h>

typedef struct testControl testControl;
struct testControl {
	uiControl c;
	uiControl *parent;
	testControl *child;
	testControl *destroyFromCallback;
	int *destroyCount;
	int hideCount;
};

static int scheduleCount;
static uintptr_t scheduledID;

typedef struct deferredFreeState deferredFreeState;
struct deferredFreeState {
	int *destroyCount;
	int freeCount;
};

typedef struct reregisterDestroyedState reregisterDestroyedState;
struct reregisterDestroyedState {
	int firstCount;
	int secondCount;
};

static void freeAfterControl(void *p)
{
	deferredFreeState *s = p;

	assert_int_equal(*(s->destroyCount), 1);
	s->freeCount++;
}

static void countDestroyed(uiControl *c, void *data)
{
	int *count = data;

	(*count)++;
}

static void reregisterWhenDestroyed(uiControl *c, void *data)
{
	reregisterDestroyedState *s = data;

	s->firstCount++;
	uiControlOnDestroyed(c, countDestroyed, &(s->secondCount));
}

static void destroyAgainWhenDestroyed(uiControl *c, void *data)
{
	int *count = data;

	(*count)++;
	uiControlDestroy(c);
}

static void captureSchedule(uintptr_t id)
{
	scheduleCount++;
	scheduledID = id;
}

static void testControlDestroy(uiControl *c)
{
	testControl *tc = (testControl *) c;

	if (tc->child != NULL) {
		tc->child->parent = NULL;
		uiControlDestroy(uiControl(tc->child));
	}
	if (tc->destroyFromCallback != NULL) {
		uiprivUserCallbackEnter(NULL);
		uiControlDestroy(uiControl(tc->destroyFromCallback));
		uiprivUserCallbackLeave();
	}
	(*tc->destroyCount)++;
	uiFreeControl(c);
}

static uintptr_t testControlHandle(uiControl *c)
{
	return 0;
}

static uiControl *testControlParent(uiControl *c)
{
	return ((testControl *) c)->parent;
}

static void testControlSetParent(uiControl *c, uiControl *parent)
{
	((testControl *) c)->parent = parent;
}

static int testControlFalse(uiControl *c)
{
	return 0;
}

static void testControlVoid(uiControl *c)
{
}

static void testControlHide(uiControl *c)
{
	((testControl *) c)->hideCount++;
}

static testControl *newTestControl(int *destroyCount)
{
	testControl *tc;

	tc = (testControl *) uiAllocControl(sizeof (testControl), 0, 0, "testControl");
	tc->c.Destroy = testControlDestroy;
	tc->c.Handle = testControlHandle;
	tc->c.Parent = testControlParent;
	tc->c.SetParent = testControlSetParent;
	tc->c.Toplevel = testControlFalse;
	tc->c.Visible = testControlFalse;
	tc->c.Show = testControlVoid;
	tc->c.Hide = testControlHide;
	tc->c.Enabled = testControlFalse;
	tc->c.Enable = testControlVoid;
	tc->c.Disable = testControlVoid;
	tc->destroyCount = destroyCount;
	return tc;
}

static void destroyIsDeferred(void **state)
{
	int destroyCount = 0;
	testControl *tc = newTestControl(&destroyCount);

	uiprivUserCallbackEnter(NULL);
	uiControlDestroy(uiControl(tc));
	assert_true(uiprivControlDestroyPending(uiControl(tc)));
	assert_int_equal(destroyCount, 0);
	uiprivUserCallbackLeave();
	assert_int_equal(destroyCount, 0);
	uiprivControlDestroyFlushPending();
	assert_int_equal(destroyCount, 1);
}

static void nestedCallbacksDeferUntilOutermostLeave(void **state)
{
	int destroyCount = 0;
	testControl *tc = newTestControl(&destroyCount);

	uiprivUserCallbackEnter(NULL);
	uiprivUserCallbackEnter(NULL);
	uiControlDestroy(uiControl(tc));
	uiprivUserCallbackLeave();
	assert_int_equal(destroyCount, 0);
	uiprivUserCallbackLeave();
	assert_int_equal(destroyCount, 0);
	uiprivControlDestroyFlushPending();
	assert_int_equal(destroyCount, 1);
}

static void nestedMainLoopExitDefersUntilCallbackLeave(void **state)
{
	int destroyCount = 0;
	testControl *tc = newTestControl(&destroyCount);

	uiprivUserCallbackEnter(NULL);
	uiControlDestroy(uiControl(tc));
	uiprivControlDestroyMainLoopExit();
	assert_int_equal(destroyCount, 0);
	uiprivUserCallbackLeave();
	uiprivControlDestroyMainLoopExit();
	assert_int_equal(destroyCount, 1);
}

static void duplicateDestroyIsCoalesced(void **state)
{
	int destroyCount = 0;
	testControl *tc = newTestControl(&destroyCount);

	uiprivUserCallbackEnter(NULL);
	uiControlDestroy(uiControl(tc));
	uiControlDestroy(uiControl(tc));
	uiprivUserCallbackLeave();
	assert_int_equal(destroyCount, 0);
	uiprivControlDestroyFlushPending();
	assert_int_equal(destroyCount, 1);
}

static void parentDestroyCancelsQueuedChild(void **state)
{
	int parentDestroyCount = 0;
	int childDestroyCount = 0;
	testControl *parent = newTestControl(&parentDestroyCount);
	testControl *child = newTestControl(&childDestroyCount);

	parent->child = child;
	child->parent = uiControl(parent);
	uiprivUserCallbackEnter(NULL);
	uiControlDestroy(uiControl(parent));
	uiControlDestroy(uiControl(child));
	uiprivUserCallbackLeave();
	assert_int_equal(parentDestroyCount, 0);
	assert_int_equal(childDestroyCount, 0);
	uiprivControlDestroyFlushPending();
	assert_int_equal(parentDestroyCount, 1);
	assert_int_equal(childDestroyCount, 1);
}

static void pendingAncestorMakesChildPending(void **state)
{
	int parentDestroyCount = 0;
	int childDestroyCount = 0;
	testControl *parent = newTestControl(&parentDestroyCount);
	testControl *child = newTestControl(&childDestroyCount);

	parent->child = child;
	child->parent = uiControl(parent);
	assert_false(uiControlDestroyPending(uiControl(child)));
	uiprivUserCallbackEnter(NULL);
	uiControlDestroy(uiControl(parent));
	assert_true(uiControlDestroyPending(uiControl(parent)));
	assert_true(uiControlDestroyPending(uiControl(child)));
	uiprivUserCallbackLeave();
	uiprivControlDestroyFlushPending();
	assert_int_equal(parentDestroyCount, 1);
	assert_int_equal(childDestroyCount, 1);
}

static void callbackDuringFlushAppendsDestroy(void **state)
{
	int firstDestroyCount = 0;
	int secondDestroyCount = 0;
	testControl *first = newTestControl(&firstDestroyCount);
	testControl *second = newTestControl(&secondDestroyCount);

	first->destroyFromCallback = second;
	uiprivUserCallbackEnter(NULL);
	uiControlDestroy(uiControl(first));
	uiprivUserCallbackLeave();
	assert_int_equal(firstDestroyCount, 0);
	assert_int_equal(secondDestroyCount, 0);
	uiprivControlDestroyFlushPending();
	assert_int_equal(firstDestroyCount, 1);
	assert_int_equal(secondDestroyCount, 1);
}

static void scheduledFlushChecksIDAndWaitsForOutermostLeave(void **state)
{
	int destroyCount = 0;
	testControl *tc = newTestControl(&destroyCount);
	uintptr_t firstID;

	scheduleCount = 0;
	scheduledID = 0;
	uiprivUserCallbackEnter(NULL);
	uiControlDestroy(uiControl(tc));
	uiprivUserCallbackLeave();
	assert_int_equal(scheduleCount, 1);
	assert_true(scheduledID != 0);
	firstID = scheduledID;

	// A stale backend task must not consume the pending destroy.
	uiprivControlDestroyFlush(firstID + 1);
	assert_int_equal(destroyCount, 0);
	assert_int_equal(scheduleCount, 1);

	// A matching task inside a nested loop must neither destroy nor busy-spin.
	uiprivUserCallbackEnter(NULL);
	uiprivControlDestroyFlush(firstID);
	assert_int_equal(destroyCount, 0);
	assert_int_equal(scheduleCount, 1);
	uiprivUserCallbackLeave();
	assert_int_equal(scheduleCount, 2);
	assert_true(scheduledID != firstID);

	uiprivControlDestroyFlush(scheduledID);
	assert_int_equal(destroyCount, 1);
}

static void mainLoopBoundaryOnlyFlushesOutsideCallback(void **state)
{
	int destroyCount = 0;
	testControl *tc = newTestControl(&destroyCount);
	uintptr_t id;

	uiprivUserCallbackEnter(NULL);
	uiControlDestroy(uiControl(tc));
	uiprivUserCallbackLeave();
	id = scheduledID;
	uiprivUserCallbackEnter(NULL);
	assert_int_equal(uiprivControlDestroyFlushAtMainLoopBoundary(), 0);
	assert_int_equal(destroyCount, 0);
	uiprivUserCallbackLeave();
	assert_int_equal(uiprivControlDestroyFlushAtMainLoopBoundary(), 1);
	assert_int_equal(destroyCount, 1);
	// A previously scheduled notification cannot run the destructor twice.
	uiprivControlDestroyFlush(id);
	assert_int_equal(uiprivControlDestroyFlushAtMainLoopBoundary(), 0);
	assert_int_equal(destroyCount, 1);
}

static void destroyedHandlerRunsAtFree(void **state)
{
	int destroyCount = 0;
	int destroyedHandlerCount = 0;
	testControl *tc = newTestControl(&destroyCount);

	uiControlOnDestroyed(uiControl(tc), countDestroyed, &destroyedHandlerCount);
	uiprivUserCallbackEnter(NULL);
	uiControlDestroy(uiControl(tc));
	assert_int_equal(destroyedHandlerCount, 0);
	uiprivUserCallbackLeave();
	assert_int_equal(destroyedHandlerCount, 0);
	uiprivControlDestroyFlushPending();
	assert_int_equal(destroyedHandlerCount, 1);
}

static void checkParentDuringChildDestroy(uiControl *child, void *data)
{
	uiControl *parent = data;

	assert_true(uiprivControlDestroyPending(child));
	assert_true(uiprivControlDestroyPending(parent));
	assert_false(uiprivUserCallbackEnter(parent));
	// Requesting the same parent again must not enqueue a stale pointer.
	uiControlDestroy(parent);
}

static void parentStaysPendingDuringChildDestroy(void **state)
{
	int deferred;

	for (deferred = 0; deferred <= 1; deferred++) {
		int destroyCount = 0;
		testControl *parent = newTestControl(&destroyCount);
		testControl *child = newTestControl(&destroyCount);

		parent->child = child;
		child->parent = uiControl(parent);
		uiControlOnDestroyed(uiControl(child), checkParentDuringChildDestroy, parent);
		scheduleCount = 0;
		if (deferred)
			uiprivUserCallbackEnter(NULL);
		uiControlDestroy(uiControl(parent));
		if (deferred)
			uiprivUserCallbackLeave();
		uiprivControlDestroyFlushPending();
		assert_int_equal(destroyCount, 2);
		assert_int_equal(scheduleCount, deferred);
	}
}

static void parentDestroyNotifiesForChild(void **state)
{
	int parentDestroyCount = 0;
	int childDestroyCount = 0;
	int childDestroyedHandlerCount = 0;
	testControl *parent = newTestControl(&parentDestroyCount);
	testControl *child = newTestControl(&childDestroyCount);

	parent->child = child;
	child->parent = uiControl(parent);
	uiControlOnDestroyed(uiControl(child), countDestroyed,
		&childDestroyedHandlerCount);
	uiControlDestroy(uiControl(parent));
	assert_int_equal(parentDestroyCount, 1);
	assert_int_equal(childDestroyCount, 1);
	assert_int_equal(childDestroyedHandlerCount, 1);
}

struct nestedContainers {
	uiWindow *window;
	uiBox *box;
	uiGroup *group;
	uiTab *tab;
	uiForm *form;
	int destroyed;
};

static void checkUnavailableChildren(struct nestedContainers *s)
{
	assert_null(uiWindowChild(s->window));
	assert_null(uiBoxChildAt(s->box, 0));
	assert_null(uiGroupChild(s->group));
	assert_null(uiTabChildAt(s->tab, 0));
	assert_null(uiFormChildAt(s->form, 0));
}

static void checkContainersDuringDestroy(uiControl *c, void *data)
{
	struct nestedContainers *s = data;

	checkUnavailableChildren(s);
	s->destroyed++;
}

static void childGettersDuringParentDestroy(void **state)
{
	struct nestedContainers s = {0};
	uiControl *child = uiControl(uiNewLabel("child"));

	s.window = uiNewWindow("Nested controls", 200, 100, 0);
	s.box = uiNewVerticalBox();
	s.group = uiNewGroup("Group");
	s.tab = uiNewTab();
	s.form = uiNewForm();
	uiFormAppend(s.form, "Row", child, 0);
	uiTabAppend(s.tab, "Page", uiControl(s.form));
	uiGroupSetChild(s.group, uiControl(s.tab));
	uiBoxAppend(s.box, uiControl(s.group), 1);
	uiWindowSetChild(s.window, uiControl(s.box));
	uiControlOnDestroyed(child, checkContainersDuringDestroy, &s);

	uiprivUserCallbackEnter(NULL);
	uiControlDestroy(uiControl(s.window));
	checkUnavailableChildren(&s);
	uiprivUserCallbackLeave();
	uiprivControlDestroyFlushPending();
	assert_int_equal(s.destroyed, 1);
}

static void destroyedHandlerCanBeReplacedAndRemoved(void **state)
{
	int destroyCount = 0;
	int firstCount = 0;
	int secondCount = 0;
	testControl *tc = newTestControl(&destroyCount);

	uiControlOnDestroyed(uiControl(tc), countDestroyed, &firstCount);
	uiControlOnDestroyed(uiControl(tc), countDestroyed, &secondCount);
	uiControlOnDestroyed(uiControl(tc), NULL, NULL);
	uiControlDestroy(uiControl(tc));
	assert_int_equal(firstCount, 0);
	assert_int_equal(secondCount, 0);
}

static void destroyedHandlerCannotQueueSelfAgain(void **state)
{
	int destroyCount = 0;
	int destroyedHandlerCount = 0;
	testControl *tc = newTestControl(&destroyCount);

	uiControlOnDestroyed(uiControl(tc), destroyAgainWhenDestroyed,
		&destroyedHandlerCount);
	uiControlDestroy(uiControl(tc));
	assert_int_equal(destroyCount, 1);
	assert_int_equal(destroyedHandlerCount, 1);
	uiprivControlDestroyFlushPending();
	assert_int_equal(destroyCount, 1);
}

static void destroyedHandlerCannotReregister(void **state)
{
	int destroyCount = 0;
	reregisterDestroyedState handlerState = { 0, 0 };
	testControl *tc = newTestControl(&destroyCount);

	uiControlOnDestroyed(uiControl(tc), reregisterWhenDestroyed,
		&handlerState);
	uiControlDestroy(uiControl(tc));
	assert_int_equal(destroyCount, 1);
	assert_int_equal(handlerState.firstCount, 1);
	assert_int_equal(handlerState.secondCount, 0);
}

static void pendingControlIsHiddenAndSuppressesCallbacks(void **state)
{
	int destroyCount = 0;
	testControl *tc = newTestControl(&destroyCount);

	uiprivUserCallbackEnter(NULL);
	uiControlDestroy(uiControl(tc));
	assert_int_equal(tc->hideCount, 1);
	assert_false(uiprivUserCallbackEnter(uiControl(tc)));
	uiControlSetFocus(uiControl(tc));
	assert_false(uiControlFocused(uiControl(tc)));
	uiprivUserCallbackLeave();
	uiprivControlDestroyFlushPending();
	assert_int_equal(destroyCount, 1);
}

static void pendingAncestorSuppressesChildCallbacks(void **state)
{
	int parentDestroyCount = 0;
	int childDestroyCount = 0;
	testControl *parent = newTestControl(&parentDestroyCount);
	testControl *child = newTestControl(&childDestroyCount);

	parent->child = child;
	child->parent = uiControl(parent);
	uiprivUserCallbackEnter(NULL);
	uiControlDestroy(uiControl(parent));
	assert_false(uiprivUserCallbackEnter(uiControl(child)));
	uiControlSetFocus(uiControl(child));
	assert_false(uiControlFocused(uiControl(child)));
	uiprivUserCallbackLeave();
	uiprivControlDestroyFlushPending();
	assert_int_equal(parentDestroyCount, 1);
	assert_int_equal(childDestroyCount, 1);
}
static void resourceFreeIsDeferredInFifoOrder(void **state)
{
	int destroyCount = 0;
	testControl *tc = newTestControl(&destroyCount);
	deferredFreeState freeState = { &destroyCount, 0 };

	uiprivUserCallbackEnter(NULL);
	uiControlDestroy(uiControl(tc));
	assert_true(uiprivUserCallbackDeferFree(&freeState, freeAfterControl));
	assert_true(uiprivUserCallbackDeferFree(&freeState, freeAfterControl));
	uiprivUserCallbackLeave();
	assert_int_equal(destroyCount, 0);
	assert_int_equal(freeState.freeCount, 0);
	uiprivControlDestroyFlushPending();
	assert_int_equal(destroyCount, 1);
	assert_int_equal(freeState.freeCount, 1);
}

static void minimumSizeOverridesArePerAxisAndDoNotChangeControlABI(void **state)
{
	int destroyCount = 0;
	testControl *tc = newTestControl(&destroyCount);
	int width, height;

	uiprivControlMinimumSizeGet(uiControl(tc), &width, &height);
	assert_int_equal(width, -1);
	assert_int_equal(height, -1);

	uiControlSetMinimumSize(uiControl(tc), 60, -1);
	uiprivControlMinimumSizeGet(uiControl(tc), &width, &height);
	assert_int_equal(width, 60);
	assert_int_equal(height, -1);
	width = 120;
	height = 24;
	uiprivControlMinimumSizeApply(uiControl(tc), &width, &height, 0);
	assert_int_equal(width, 60);
	assert_int_equal(height, 24);

	// A container's own setting is additive: its children's structural
	// minimum remains the lower bound.
	width = 120;
	height = 24;
	uiprivControlMinimumSizeApply(uiControl(tc), &width, &height, 1);
	assert_int_equal(width, 120);
	assert_int_equal(height, 24);

	uiControlSetMinimumSize(uiControl(tc), 80, 20);
	width = 10;
	height = 10;
	uiprivControlMinimumSizeApply(uiControl(tc), &width, &height, 0);
	assert_int_equal(width, 80);
	assert_int_equal(height, 20);

	uiControlSetMinimumSize(uiControl(tc), -1, -1);
	uiprivControlMinimumSizeGet(uiControl(tc), &width, &height);
	assert_int_equal(width, -1);
	assert_int_equal(height, -1);
	uiControlDestroy(uiControl(tc));
	assert_int_equal(destroyCount, 1);
}

static void minimumSizeArithmeticDoesNotWrap(void **state)
{
	assert_int_equal(uiprivMinimumSizeAdd(10, 20), 30);
	assert_int_equal(uiprivMinimumSizeAdd(INT_MAX, 1), INT_MAX);
	assert_int_equal(uiprivMinimumSizeAdd(INT_MAX - 1, 1), INT_MAX);
	assert_int_equal(uiprivMinimumSizeMultiply(10, 20), 200);
	assert_int_equal(uiprivMinimumSizeMultiply(INT_MAX, 2), INT_MAX);
	assert_int_equal(uiprivMinimumSizeMultiply(INT_MAX, 0), 0);
}

static int controlSetup(void **state)
{
	uiInitOptions o = {0};

	assert_null(uiInit(&o));
	uiprivControlDestroySetScheduleFuncForTests(captureSchedule);
	scheduleCount = 0;
	scheduledID = 0;
	return 0;
}

static int controlTeardown(void **state)
{
	uiprivControlDestroyFlushPending();
	uiprivControlDestroySetScheduleFuncForTests(NULL);
	uiUninit();
	return 0;
}

int controlRunUnitTests(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(destroyIsDeferred),
		cmocka_unit_test(nestedCallbacksDeferUntilOutermostLeave),
		cmocka_unit_test(nestedMainLoopExitDefersUntilCallbackLeave),
		cmocka_unit_test(duplicateDestroyIsCoalesced),
		cmocka_unit_test(parentDestroyCancelsQueuedChild),
		cmocka_unit_test(pendingAncestorMakesChildPending),
		cmocka_unit_test(callbackDuringFlushAppendsDestroy),
		cmocka_unit_test(scheduledFlushChecksIDAndWaitsForOutermostLeave),
		cmocka_unit_test(mainLoopBoundaryOnlyFlushesOutsideCallback),
		cmocka_unit_test(destroyedHandlerRunsAtFree),
		cmocka_unit_test(parentDestroyNotifiesForChild),
		cmocka_unit_test(parentStaysPendingDuringChildDestroy),
		cmocka_unit_test(childGettersDuringParentDestroy),
		cmocka_unit_test(destroyedHandlerCanBeReplacedAndRemoved),
		cmocka_unit_test(destroyedHandlerCannotQueueSelfAgain),
		cmocka_unit_test(destroyedHandlerCannotReregister),
		cmocka_unit_test(pendingControlIsHiddenAndSuppressesCallbacks),
		cmocka_unit_test(pendingAncestorSuppressesChildCallbacks),
		cmocka_unit_test(resourceFreeIsDeferredInFifoOrder),
		cmocka_unit_test(minimumSizeOverridesArePerAxisAndDoNotChangeControlABI),
		cmocka_unit_test(minimumSizeArithmeticDoesNotWrap),
	};

	return cmocka_run_group_tests_name("uiControl deferred destruction", tests,
		controlSetup, controlTeardown);
}
