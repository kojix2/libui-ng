// 11 june 2015
#include "uipriv_unix.h"
#include "drop.h"
#include "../common/toolbar.h"

struct uiWindow {
	uiUnixControl c;
	uiprivDropEndpoint *drop;

	GtkWidget *widget;
	GtkContainer *container;
	GtkWindow *window;

	GtkWidget *vboxWidget;
	GtkContainer *vboxContainer;

	GtkWidget *childHolderWidget;
	GtkContainer *childHolderContainer;

	GtkWidget *menubar;
	uiToolbar *toolbar;

	uiControl *child;
	int margined;
	int resizeable;
	int focused;

	int (*onClosing)(uiWindow *, void *);
	void *onClosingData;
	void (*onContentSizeChanged)(uiWindow *, void *);
	void *onContentSizeChangedData;
	void (*onFocusChanged)(uiWindow *, void *);
	void *onFocusChangedData;
	gboolean fullscreen;
	void (*onPositionChanged)(uiWindow *, void *);
	void *onPositionChangedData;
	/*
	GTK events have no request ID, and the window manager may alter or ignore
	requested geometry. Suppress the first corresponding event instead of
	matching its value. If a request produces no event, a later event may be
	suppressed. Do not run the event loop in a setter to resolve this, since
	that would allow application callbacks to run reentrantly.
	*/
	gboolean changingPosition;
	gboolean changingSize;

	gint cachedPosX;
	gint cachedPosY;
	gint cachedWidth;
	gint cachedHeight;
};

static gboolean onClosing(GtkWidget *win, GdkEvent *e, gpointer data)
{
	uiWindow *w = uiWindow(data);
	int close;

	// manually destroy the window ourselves; don't let the delete-event handler do it
	if (!uiprivUserCallbackEnter(uiControl(w)))
		return TRUE;
	close = (*(w->onClosing))(w, w->onClosingData);
	if (close)
		uiControlDestroy(uiControl(w));
	uiprivUserCallbackLeave();
	// don't continue to the default delete-event handler; we destroyed the window by now
	return TRUE;
}

static void onSizeAllocate(GtkWidget *widget, GdkRectangle *allocation, gpointer data)
{
	int width, height;
	gboolean suppress;
	uiWindow *w = uiWindow(data);

	// Consume the flag even if GTK reports a constrained size.
	suppress = w->changingSize;
	w->changingSize = FALSE;

	// Ignore spurious size-allocate events
	uiWindowContentSize(w, &width, &height);
	if (width != w->cachedWidth || height != w->cachedHeight) {
		w->cachedWidth = width;
		w->cachedHeight = height;
		if (!suppress) {
			if (!uiprivUserCallbackEnter(uiControl(w)))
				return;
			(*(w->onContentSizeChanged))(w, w->onContentSizeChangedData);
			uiprivUserCallbackLeave();
		}
	}
}

static gboolean onGetFocus(GtkWidget *win, GdkEvent *e, gpointer data)
{
	uiWindow *w = uiWindow(data);
	w->focused = 1;
	if (!uiprivUserCallbackEnter(uiControl(w)))
		return FALSE;
	w->onFocusChanged(w, w->onFocusChangedData);
	uiprivUserCallbackLeave();
	return FALSE;
}

static gboolean onLoseFocus(GtkWidget *win, GdkEvent *e, gpointer data)
{
	uiWindow *w = uiWindow(data);
	w->focused = 0;
	if (!uiprivUserCallbackEnter(uiControl(w)))
		return FALSE;
	w->onFocusChanged(w, w->onFocusChangedData);
	uiprivUserCallbackLeave();
	return FALSE;
}

static gboolean onWindowState(GtkWidget *win, GdkEventWindowState *e, gpointer data)
{
	uiWindow *w = uiWindow(data);

	if ((e->changed_mask & GDK_WINDOW_STATE_FULLSCREEN) != 0)
		w->fullscreen = (e->new_window_state & GDK_WINDOW_STATE_FULLSCREEN) != 0;

	return FALSE;
}

static gboolean onConfigure(GtkWidget *win, GdkEvent *e, gpointer data)
{
	uiWindow *w = uiWindow(data);

	gboolean suppress;
	int x, y;

	// Consume the flag even if the window manager reports another position.
	suppress = w->changingPosition;
	w->changingPosition = FALSE;

	// Ignore resize events
	uiWindowPosition(w, &x, &y);
	if (x != w->cachedPosX || y != w->cachedPosY) {
		w->cachedPosX = x;
		w->cachedPosY = y;
		if (!suppress) {
			if (!uiprivUserCallbackEnter(uiControl(w)))
				return FALSE;
			(*(w->onPositionChanged))(w, w->onPositionChangedData);
			uiprivUserCallbackLeave();
		}
	}

	return FALSE;
}

static int defaultOnClosing(uiWindow *w, void *data)
{
	return 0;
}

static void defaultOnPositionContentSizeChanged(uiWindow *w, void *data)
{
	// do nothing
}

static void defaultOnFocusChanged(uiWindow *w, void *data)
{
	// do nothing
}

static void uiWindowDestroy(uiControl *c)
{
	uiWindow *w = uiWindow(c);

	uiprivDropDestroy(w->drop);
	w->drop = NULL;

	// first hide ourselves
	gtk_widget_hide(w->widget);
	// now destroy the child
	if (w->child != NULL) {
		uiControlSetParent(w->child, NULL);
		uiUnixControlSetContainer(uiUnixControl(w->child), w->childHolderContainer, TRUE);
		uiControlDestroy(w->child);
	}
	// now destroy the menus, if any
	if (w->toolbar != NULL) {
		uiprivToolbarDetach(w->toolbar, w);
		w->toolbar = NULL;
	}
	if (w->menubar != NULL)
		uiprivFreeMenubar(w->menubar);
	gtk_widget_destroy(w->childHolderWidget);
	gtk_widget_destroy(w->vboxWidget);
	// and finally free ourselves
	// use gtk_widget_destroy() instead of g_object_unref() because GTK+ has internal references (see #165)
	gtk_widget_destroy(w->widget);
	uiFreeControl(uiControl(w));
}

uiUnixControlDefaultHandle(uiWindow)

uiControl *uiWindowParent(uiControl *c)
{
	return NULL;
}

void uiWindowSetParent(uiControl *c, uiControl *parent)
{
	uiUserBugCannotSetParentOnToplevel("uiWindow");
}

static int uiWindowToplevel(uiControl *c)
{
	return 1;
}

uiUnixControlDefaultVisible(uiWindow)

static void uiWindowShow(uiControl *c)
{
	uiWindow *w = uiWindow(c);

	// don't use gtk_widget_show_all() as that will show all children, regardless of user settings
	// don't use gtk_widget_show(); that doesn't bring to front or give keyboard focus
	// (gtk_window_present() does call gtk_widget_show() though)
	gtk_window_present(w->window);
}

uiUnixControlDefaultHide(uiWindow)
uiUnixControlDefaultEnabled(uiWindow)
uiUnixControlDefaultEnable(uiWindow)
uiUnixControlDefaultDisable(uiWindow)
uiUnixControlDefaultSetContainer(uiWindow)

char *uiWindowTitle(uiWindow *w)
{
	return uiUnixStrdupText(gtk_window_get_title(w->window));
}

void uiWindowSetTitle(uiWindow *w, const char *title)
{
	gtk_window_set_title(w->window, title);
}

void uiWindowPosition(uiWindow *w, int *x, int *y)
{
	gtk_window_get_position(w->window, x, y);
}

void uiWindowSetPosition(uiWindow *w, int x, int y)
{
	w->changingPosition = TRUE;
	gtk_window_move(w->window, x, y);
}

void uiWindowOnPositionChanged(uiWindow *w, void (*f)(uiWindow *, void *), void *data)
{
	w->onPositionChanged = f;
	w->onPositionChangedData = data;
}

void uiWindowContentSize(uiWindow *w, int *width, int *height)
{
	gtk_window_get_size(w->window, width, height);
}

void uiWindowSetContentSize(uiWindow *w, int width, int height)
{
	w->changingSize = TRUE;
	gtk_window_resize(w->window, width, height);
}

int uiWindowFullscreen(uiWindow *w)
{
	return w->fullscreen;
}

void uiWindowSetFullscreen(uiWindow *w, int fullscreen)
{
	if (fullscreen)
		gtk_window_fullscreen(w->window);
	else
		gtk_window_unfullscreen(w->window);
}

void uiWindowOnContentSizeChanged(uiWindow *w, void (*f)(uiWindow *, void *), void *data)
{
	w->onContentSizeChanged = f;
	w->onContentSizeChangedData = data;
}

void uiWindowOnClosing(uiWindow *w, int (*f)(uiWindow *, void *), void *data)
{
	w->onClosing = f;
	w->onClosingData = data;
}

int uiWindowFocused(uiWindow *w)
{
	return w->focused;
}

void uiWindowOnFocusChanged(uiWindow *w, void (*f)(uiWindow *, void *), void *data)
{
	w->onFocusChanged = f;
	w->onFocusChangedData = data;
}

int uiWindowBorderless(uiWindow *w)
{
	return gtk_window_get_decorated(w->window) == FALSE;
}

void uiWindowSetBorderless(uiWindow *w, int borderless)
{
	gtk_window_set_decorated(w->window, borderless == 0);
}

uiControl *uiWindowChild(uiWindow *w)
{
	if (uiprivControlDestroyPending(uiControl(w)))
		return NULL;
	return w->child;
}

void uiWindowSetChild(uiWindow *w, uiControl *child)
{
	if (w->child != NULL) {
		uiControlSetParent(w->child, NULL);
		uiUnixControlSetContainer(uiUnixControl(w->child), w->childHolderContainer, TRUE);
	}
	w->child = child;
	if (w->child != NULL) {
		uiControlSetParent(w->child, uiControl(w));
		uiUnixControlSetContainer(uiUnixControl(w->child), w->childHolderContainer, FALSE);
	}
}

void uiWindowSetToolbar(uiWindow *w, uiToolbar *t)
{
	GtkWidget *widget;

	if (w->toolbar == t)
		return;
	if (!uiprivToolbarCanAttach(t, w))
		return;
	if (w->toolbar != NULL)
		uiprivToolbarDetach(w->toolbar, w);
	w->toolbar = t;
	if (t == NULL)
		return;
	uiprivToolbarAttach(t, w);
	widget = uiprivToolbarWidget(t);
	gtk_box_pack_start(GTK_BOX(w->vboxWidget), widget, FALSE, FALSE, 0);
	gtk_box_reorder_child(GTK_BOX(w->vboxWidget), widget,
		w->menubar == NULL ? 0 : 1);
	gtk_widget_show(widget);
}

uiToolbar *uiWindowToolbar(uiWindow *w)
{
	return w->toolbar;
}

int uiWindowMargined(uiWindow *w)
{
	return w->margined;
}

void uiWindowSetMargined(uiWindow *w, int margined)
{
	w->margined = margined;
	uiprivSetMargined(w->childHolderContainer, w->margined);
}

int uiWindowResizeable(uiWindow *w)
{
	return w->resizeable;
}

void uiWindowSetResizeable(uiWindow *w, int resizeable)
{
	// workaround for https://gitlab.gnome.org/GNOME/gtk/-/issues/4945
	// calling gtk_window_set_resizable(w->window, 0) will cause the window to resize to default size
	// (default is smallest size here because we're using gtk_window_resize() when creating the window)
	// to prevent this we call gtk_window_set_default_size() on the current window size so that it doesn't resize
	if (resizeable == 0) {
		gint width, height;
		gtk_window_get_size(w->window, &width, &height);
		gtk_window_set_default_size(w->window, width, height);
	}

	w->resizeable = resizeable;
	gtk_window_set_resizable(w->window, resizeable);
}

uiWindow *uiNewWindow(const char *title, int width, int height, int hasMenubar)
{
	uiWindow *w;

	uiprivFreezeMenuShortcuts();

	uiUnixNewControl(uiWindow, w);

	w->resizeable = TRUE;
	w->widget = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	w->container = GTK_CONTAINER(w->widget);
	w->window = GTK_WINDOW(w->widget);

	w->cachedPosX = 0;
	w->cachedPosY = 0;
	w->cachedWidth = width;
	w->cachedHeight = height;

	gtk_window_set_title(w->window, title);
	gtk_window_resize(w->window, width, height);

	w->vboxWidget = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	w->vboxContainer = GTK_CONTAINER(w->vboxWidget);

	// set the vbox as the GtkWindow child
	gtk_container_add(w->container, w->vboxWidget);

	if (hasMenubar) {
		w->menubar = uiprivMakeMenubar(uiWindow(w));
		gtk_container_add(w->vboxContainer, w->menubar);
	}

	w->childHolderWidget = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	w->childHolderContainer = GTK_CONTAINER(w->childHolderWidget);
	gtk_widget_set_hexpand(w->childHolderWidget, TRUE);
	gtk_widget_set_halign(w->childHolderWidget, GTK_ALIGN_FILL);
	gtk_widget_set_vexpand(w->childHolderWidget, TRUE);
	gtk_widget_set_valign(w->childHolderWidget, GTK_ALIGN_FILL);
	gtk_container_add(w->vboxContainer, w->childHolderWidget);

	// show everything in the vbox, but not the GtkWindow itself
	gtk_widget_show_all(w->vboxWidget);

	// create resources to return the correct content size after creation
	// but before display
	gtk_widget_realize(w->widget);

	// and connect our events
	g_signal_connect(w->widget, "delete-event", G_CALLBACK(onClosing), w);
	g_signal_connect(w->childHolderWidget, "size-allocate", G_CALLBACK(onSizeAllocate), w);
	g_signal_connect(w->widget, "focus-in-event", G_CALLBACK(onGetFocus), w);
	g_signal_connect(w->widget, "focus-out-event", G_CALLBACK(onLoseFocus), w);
	g_signal_connect(w->widget, "window-state-event", G_CALLBACK(onWindowState), w);
	g_signal_connect(w->widget, "configure-event", G_CALLBACK(onConfigure), w);

	uiWindowOnClosing(w, defaultOnClosing, NULL);
	uiWindowOnContentSizeChanged(w, defaultOnPositionContentSizeChanged, NULL);
	uiWindowOnFocusChanged(w, defaultOnFocusChanged, NULL);
	uiWindowOnPositionChanged(w, defaultOnPositionContentSizeChanged, NULL);

	return w;
}

uiDropStatus uiWindowSetDropHandler(uiWindow *w, unsigned int formats,
	const uiDropHandler *handler, void *data)
{
	uiDropStatus status = uiprivDropValidate(formats, handler, data);
	if (w == NULL || status != uiDropStatusOK)
		return uiDropStatusInvalidArgument;
	if (uiprivControlDestroyPending(uiControl(w)))
		return uiDropStatusUnavailable;
	if (w->drop == NULL) {
		if (handler == NULL)
			return uiDropStatusOK;
		w->drop = uiprivUnixDropNew(uiControl(w), w->childHolderWidget, w->widget);
	}
	return uiprivDropSetHandler(w->drop, formats, handler, data);
}
