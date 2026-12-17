// 6 april 2015
#include "uipriv_unix.h"

uiInitOptions uiprivOptions;

static GHashTable *timers;

struct queued {
	void (*f)(void *);
	void *data;
	void (*release)(void *);
	guint source;
	gboolean canceled;
	struct queued *next;
	// Points to the link that currently holds this node, or NULL after removal.
	struct queued **prevNext;
};

static GMutex queuedMutex;
static struct queued *queuedCallbacks;
static gboolean acceptQueuedCallbacks;

static void cancelQueuedCallbacks(void);

const char *uiInit(uiInitOptions *o)
{
	GError *err = NULL;
	const char *msg;

	uiprivOptions = *o;
	if (gtk_init_with_args(NULL, NULL, NULL, NULL, NULL, &err) == FALSE) {
		msg = g_strdup(err->message);
		g_error_free(err);
		return msg;
	}
	uiprivInitAlloc();
	uiprivLoadFutures();
	timers = g_hash_table_new(g_direct_hash, g_direct_equal);
	g_mutex_lock(&queuedMutex);
	acceptQueuedCallbacks = TRUE;
	g_mutex_unlock(&queuedMutex);

	// Run the event loop manually by default to ensure we can run uiMainStep()
	// internally to make asynchronous GTK calls appear synchronous.
	uiMainSteps();
	return NULL;
}

struct timer {
	int (*f)(void *);
	void *data;
	void (*release)(void *);
	int milliseconds;
	guint source;
	guint idleSource;
	gint64 nextTick;
};

static void freeTimer(struct timer *t)
{
	if (t->release != NULL)
		t->release(t->data);
	uiprivFree(t);
}

static void uninitTimer(gpointer key, gpointer value, gpointer data)
{
	struct timer *t = (struct timer *) key;

	if (t->source != 0)
		g_source_remove(t->source);
	if (t->idleSource != 0)
		g_source_remove(t->idleSource);
	freeTimer(t);
}

void uiUninit(void)
{
	uiprivUninitShouldQuit();
	cancelQueuedCallbacks();
	uiprivControlDestroyUninit();
	g_hash_table_foreach(timers, uninitTimer, NULL);
	g_hash_table_destroy(timers);
	timers = NULL;
	uiprivUninitMenus();
	uiprivUninitAlloc();
}

static gboolean flushControlDestroys(gpointer data)
{
	uiprivControlDestroyFlush((uintptr_t) data);
	return FALSE;
}

void uiprivScheduleControlDestroyFlush(uintptr_t id)
{
	gdk_threads_add_idle(flushControlDestroys, (gpointer) id);
}

void uiFreeInitError(const char *err)
{
	g_free((gpointer) err);
}

static gboolean (*iteration)(gboolean) = NULL;

void uiMain(void)
{
	iteration = gtk_main_iteration_do;
	gtk_main();
	uiprivControlDestroyMainLoopExit();
}

static gboolean stepsQuit = FALSE;

// the only difference is we ignore the return value from gtk_main_iteration_do(), since it will always be TRUE if gtk_main() was never called
// gtk_main_iteration_do() will still run the main loop regardless
static gboolean stepsIteration(gboolean block)
{
	gtk_main_iteration_do(block);
	return stepsQuit;
}

void uiMainSteps(void)
{
	stepsQuit = FALSE;
	iteration = stepsIteration;
}

int uiMainStep(int wait)
{
	gboolean block;
	int running;

	block = FALSE;
	if (wait)
		block = TRUE;
	running = (*iteration)(block) == FALSE;
	if (!running)
		uiprivControlDestroyMainLoopExit();
	return running;
}

// gtk_main_quit() may run immediately, or it may wait for other pending events; "it depends" (thanks mclasen in irc.gimp.net/#gtk+)
// PostQuitMessage() on Windows always waits, so we must do so too
// we'll do it by using an idle callback
static gboolean quit(gpointer data)
{
	if (iteration == stepsIteration)
		stepsQuit = TRUE;
		// TODO uiMainSteps() bypasses the shutdown housekeeping performed by
		// gtk_main(), including clipboard persistence. Avoid entering a nested
		// gtk_main() here because it may dispatch application callbacks reentrantly.
	else
		gtk_main_quit();
	return FALSE;
}

void uiQuit(void)
{
	gdk_threads_add_idle(quit, NULL);
}

// queuedMutex must be held. The source destructor also calls this after a
// normal callback, when the node has already been removed.
static void removequeued(struct queued *q)
{
	if (q->prevNext == NULL)
		return;
	*(q->prevNext) = q->next;
	if (q->next != NULL)
		q->next->prevNext = q->prevNext;
	q->prevNext = NULL;
	q->next = NULL;
}

static void cancelQueuedCallbacks(void)
{
	g_mutex_lock(&queuedMutex);
	acceptQueuedCallbacks = FALSE;
	while (queuedCallbacks != NULL) {
		struct queued *q = queuedCallbacks;
		void (*release)(void *) = q->release;
		void *data = q->data;
		guint source = q->source;

		removequeued(q);
		q->canceled = TRUE;
		g_mutex_unlock(&queuedMutex);
		// GLib may retain the source past shutdown. Release data here on
		// the UI thread, independently of the source's final reference.
		g_source_remove(source);
		if (release != NULL)
			release(data);
		g_mutex_lock(&queuedMutex);
	}
	g_mutex_unlock(&queuedMutex);
}

static gboolean doqueued(gpointer data)
{
	struct queued *q = (struct queued *) data;
	gboolean canceled;

	g_mutex_lock(&queuedMutex);
	removequeued(q);
	canceled = q->canceled;
	g_mutex_unlock(&queuedMutex);
	if (!canceled) {
		uiprivUserCallbackEnter(NULL);
		(*(q->f))(q->data);
		uiprivUserCallbackLeave();
		if (q->release != NULL)
			q->release(q->data);
	}
	return FALSE;
}

static void freequeued(gpointer data)
{
	struct queued *q = (struct queued *) data;

	g_mutex_lock(&queuedMutex);
	removequeued(q);
	g_mutex_unlock(&queuedMutex);
	g_free(q);
}

void uiQueueMain(void (*f)(void *data), void *data)
{
	uiQueueMainWithRelease(f, data, NULL);
}

int uiQueueMainWithRelease(void (*f)(void *), void *data, void (*release)(void *))
{
	struct queued *q;

	if (f == NULL)
		return 0;
	// we have to use g_new0()/g_free() because uiprivAlloc() is only safe to call on the main thread
	// for some reason it didn't affect me, but it did affect krakjoe
	q = g_new0(struct queued, 1);
	q->f = f;
	q->data = data;
	q->release = release;
	g_mutex_lock(&queuedMutex);
	if (!acceptQueuedCallbacks) {
		g_mutex_unlock(&queuedMutex);
		g_free(q);
		return 0;
	}
	q->next = queuedCallbacks;
	q->prevNext = &queuedCallbacks;
	if (q->next != NULL)
		q->next->prevNext = &q->next;
	queuedCallbacks = q;
	q->source = gdk_threads_add_idle_full(G_PRIORITY_DEFAULT_IDLE,
		doqueued, q, freequeued);
	g_mutex_unlock(&queuedMutex);
	return 1;
}

static gboolean rearmTimer(gpointer data);

static gboolean doTimer(gpointer data)
{
	struct timer *t = (struct timer *) data;
	int repeat;

	t->source = 0;
	t->nextTick = g_get_monotonic_time() + ((gint64) t->milliseconds * 1000);
	uiprivUserCallbackEnter(NULL);
	repeat = (*(t->f))(t->data);
	uiprivUserCallbackLeave();
	if (!repeat) {
		g_hash_table_remove(timers, t);
		freeTimer(t);
		return FALSE;
	}
	// Let redraws and queued callbacks run even when the timer is overdue.
	t->idleSource = g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, rearmTimer, t, NULL);
	return FALSE;
}

static gboolean rearmTimer(gpointer data)
{
	struct timer *t = (struct timer *) data;
	gint64 remaining;
	guint milliseconds;

	t->idleSource = 0;
	remaining = t->nextTick - g_get_monotonic_time();
	milliseconds = remaining <= 0 ? 1 : (guint) ((remaining + 999) / 1000);
	t->source = g_timeout_add_full(G_PRIORITY_DEFAULT, milliseconds, doTimer, t, NULL);
	return FALSE;
}

void uiTimer(int milliseconds, int (*f)(void *data), void *data)
{
	if (milliseconds <= 0)
		uiprivUserBug("uiTimer() milliseconds must be > 0");
	if (f == NULL)
		uiprivUserBug("uiTimer() callback must not be NULL");
	uiTimerWithRelease(milliseconds, f, data, NULL);
}

int uiTimerWithRelease(int milliseconds, int (*f)(void *), void *data, void (*release)(void *))
{
	struct timer *t;

	if (milliseconds <= 0 || f == NULL || timers == NULL)
		return 0;

	t = uiprivNew(struct timer);
	t->f = f;
	t->data = data;
	t->release = release;
	t->milliseconds = milliseconds;
	t->source = g_timeout_add_full(G_PRIORITY_DEFAULT, (guint) milliseconds, doTimer, t, NULL);
	g_hash_table_add(timers, t);
	return 1;
}
