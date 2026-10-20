// 6 april 2015
#include "uipriv_windows.hpp"
#include <cstdlib>
#include <mutex>

static HHOOK filter;

static LRESULT CALLBACK filterProc(int code, WPARAM wParam, LPARAM lParam)
{
	MSG *msg = (MSG *) lParam;

	if (code < 0)
		goto callNext;

	// Let uiArea consume key messages before dialog processing.
	if (areaFilter(msg))
		goto discard;

	// otherwise keep going
	goto callNext;

discard:
	// we handled it; discard the message so the dialog manager doesn't see it
	return 1;

callNext:
	return CallNextHookEx(filter, code, wParam, lParam);
}

int registerMessageFilter(void)
{
	filter = SetWindowsHookExW(WH_MSGFILTER,
		filterProc,
		hInstance,
		GetCurrentThreadId());
	return filter != NULL;
}

void unregisterMessageFilter(void)
{
	if (UnhookWindowsHookEx(filter) == 0)
		logLastError(L"error unregistering libui message filter");
}

static void processMessage(MSG *msg)
{
	HWND correctParent;

	if (msg->hwnd != NULL)
		correctParent = parentToplevel(msg->hwnd);
	else		// just to be safe
		correctParent = GetActiveWindow();
	if (correctParent != NULL) {
		if (GetMenu(correctParent) != NULL && menuAccelerators() != NULL)
			if (TranslateAcceleratorW(correctParent, menuAccelerators(), msg) != 0)
				return;
		// IsDialogMessage calls our WH_MSGFILTER hook.
		if (IsDialogMessage(correctParent, msg) != 0)
			return;
	}
	TranslateMessage(msg);
	DispatchMessageW(msg);
}

static int waitMessage(MSG *msg)
{
	int res;

	res = GetMessageW(msg, NULL, 0, 0);
	if (res < 0) {
		logLastError(L"error calling GetMessage()");
		std::abort();		// uiMainStep() cannot distinguish this from WM_QUIT
	}
	return res != 0;		// returns false on WM_QUIT
}

void uiMain(void)
{
	while (uiMainStep(1))
		;
}

void uiMainSteps(void)
{
	// don't need to do anything here
}

static int peekMessage(MSG *msg)
{
	BOOL res;

	res = PeekMessageW(msg, NULL, 0, 0, PM_REMOVE);
	if (res == 0)
		return 2;		// no message available
	if (msg->message != WM_QUIT)
		return 1;		// a message
	return 0;			// WM_QUIT
}

int uiMainStep(int wait)
{
	MSG msg;

	// A full posted-message queue may have forced deferred destruction onto
	// a timer. This is also a safe point to flush it before the next wait.
	uiprivFlushFailedControlDestroyPost();

	if (wait) {
		if (!waitMessage(&msg)) {
			uiprivControlDestroyMainLoopExit();
			return 0;
		}
		processMessage(&msg);
		return 1;
	}

	// don't wait for a message
	switch (peekMessage(&msg)) {
	case 0:		// quit
		// WM_QUIT was removed from the queue; returning 0 consumes the quit request.
		uiprivControlDestroyMainLoopExit();
		return 0;
	case 1:		// process a message
		processMessage(&msg);
		// fall out to the case for no message
	}
	return 1;		// no message
}

void uiQuit(void)
{
	PostQuitMessage(0);
}

struct queued {
	void (*f)(void *);
	void *data;
	void (*release)(void *);
};

static std::mutex queueMutex;
static bool acceptQueuedCallbacks;
static std::map<WPARAM, queued> queuedCallbacks;
// Never reset on reinit. A stale posted message must not claim a new callback.
static WPARAM nextQueueID;

void uiprivInitQueue(void)
{
	std::lock_guard<std::mutex> lock(queueMutex);
	acceptQueuedCallbacks = true;
}

void uiprivUninitQueue(void)
{
	std::map<WPARAM, queued> canceled;
	{
		std::lock_guard<std::mutex> lock(queueMutex);
		acceptQueuedCallbacks = false;
		canceled.swap(queuedCallbacks);
	}
	for (const auto &entry : canceled) {
		const queued &q = entry.second;
		if (q.release != NULL)
			q.release(q.data);
	}
}

void uiprivRunQueued(WPARAM id)
{
	queued q;
	{
		std::lock_guard<std::mutex> lock(queueMutex);
		auto it = queuedCallbacks.find(id);
		if (it == queuedCallbacks.end())
			return;
		q = it->second;
		queuedCallbacks.erase(it);
	}
	uiprivUserCallbackEnter(NULL);
	q.f(q.data);
	uiprivUserCallbackLeave();
	if (q.release != NULL)
		q.release(q.data);
}

int uiQueueMainWithRelease(void (*f)(void *), void *data, void (*release)(void *))
{
	std::lock_guard<std::mutex> lock(queueMutex);
	if (!acceptQueuedCallbacks || f == NULL)
		return 0;
	do {
		nextQueueID++;
	} while (queuedCallbacks.count(nextQueueID) != 0);
	queuedCallbacks.emplace(nextQueueID, queued{f, data, release});
	if (!PostMessageW(utilWindow, msgQueued, nextQueueID, 0)) {
		queuedCallbacks.erase(nextQueueID);
		logLastError(L"error queueing function to run on main thread");
		return 0;
	}
	return 1;
}

void uiQueueMain(void (*f)(void *data), void *data)
{
	if (!uiQueueMainWithRelease(f, data, NULL)) {
		// There is no error return in uiQueueMain(), and returning here would
		// silently discard the caller's callback and data.
		std::abort();
	}
}

static std::map<uiprivTimer *, bool> timers;

BOOL uiprivTimerBeginCallback(uiprivTimer *timer)
{
	auto it = timers.find(timer);
	if (it == timers.end() || it->second)
		return FALSE;
	it->second = true;
	return TRUE;
}

void uiprivTimerEndCallback(uiprivTimer *timer)
{
	auto it = timers.find(timer);
	if (it != timers.end())
		it->second = false;
}

void uiTimer(int milliseconds, int (*f)(void *data), void *data)
{
	if (milliseconds <= 0)
		uiprivUserBug("uiTimer() milliseconds must be > 0");
	if (f == NULL)
		uiprivUserBug("uiTimer() callback must not be NULL");
	if (!uiTimerWithRelease(milliseconds, f, data, NULL))
		std::abort();
}

int uiTimerWithRelease(int milliseconds, int (*f)(void *), void *data, void (*release)(void *))
{
	uiprivTimer *timer;

	if (milliseconds <= 0 || f == NULL || !acceptQueuedCallbacks)
		return 0;

	timer = uiprivNew(uiprivTimer);
	timer->f = f;
	timer->data = data;
	timer->release = release;
	// note that timer IDs are pointer sized precisely so we can use them as timer IDs; see https://blogs.msdn.microsoft.com/oldnewthing/20150924-00/?p=91521
	if (SetTimer(utilWindow, (UINT_PTR) timer, milliseconds, NULL) == 0) {
		logLastError(L"error calling SetTimer() in uiTimer()");
		uiprivFree(timer);
		return 0;
	}
	timers[timer] = false;
	return 1;
}

void uiprivFreeTimer(uiprivTimer *t)
{
	if (timers.erase(t) != 0) {
		if (t->release != NULL)
			t->release(t->data);
		uiprivFree(t);
	}
}

// since timers use uiprivAlloc(), we have to clean them up in uiUninit(), or else we'll get dangling allocation errors
void uiprivUninitTimers(void)
{
	while (!timers.empty()) {
		uiprivTimer *t = timers.begin()->first;
		if (KillTimer(utilWindow, (UINT_PTR) t) == 0)
			logLastError(L"error calling KillTimer() to clean up uiTimer() procedure");
		uiprivFreeTimer(t);
	}
}
