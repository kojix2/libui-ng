// 6 april 2015
// note: this file should not include ui.h, as the OS-specific ui_*.h files are included between that one and this one in the OS-specific uipriv_*.h* files
#include <stdarg.h>
#include <string.h>
#include "controlsigs.h"
#include "utf.h"

#ifdef __cplusplus
extern "C" {
#endif

// OS-specific init.* or main.* files
extern uiInitOptions uiprivOptions;

// OS-specific alloc.* files
extern void *uiprivAlloc(size_t, const char *);
#define uiprivNew(T) ((T *) uiprivAlloc(sizeof (T), #T))
extern void *uiprivRealloc(void *, size_t, const char *);
extern void uiprivFree(void *);

// textarray.c
extern char **uiprivNewTextArray(size_t count);

// debug.c and OS-specific debug.* files
// MSVC 2013 does not provide C99's __func__; use its
// __FUNCTION__ extension instead.
#ifdef _MSC_VER
#define uiprivMacro__func__ __FUNCTION__
#else
#define uiprivMacro__func__ __func__
#endif
extern void uiprivRealBug(const char *file, const char *line, const char *func, const char *prefix, const char *format, va_list ap);
#define uiprivMacro_ns2(s) #s
#define uiprivMacro_ns(s) uiprivMacro_ns2(s)
extern void uiprivDoImplBug(const char *file, const char *line, const char *func, const char *format, ...);
#define uiprivImplBug(...) uiprivDoImplBug(__FILE__, uiprivMacro_ns(__LINE__), uiprivMacro__func__, __VA_ARGS__)
extern void uiprivDoUserBug(const char *file, const char *line, const char *func, const char *format, ...);
#define uiprivUserBug(...) uiprivDoUserBug(__FILE__, uiprivMacro_ns(__LINE__), uiprivMacro__func__, __VA_ARGS__)

// shouldquit.c
extern int uiprivShouldQuit(void);
extern void uiprivUninitShouldQuit(void);

// control.c
// These delimit backend work that invokes user callbacks.  Destruction
// requested inside a protected region is queued for a later main-loop turn.
// Returns zero without entering when c or one of its ancestors is pending
// destruction. NULL always enters for callbacks not associated with a control.
extern int uiprivUserCallbackEnter(uiControl *);
extern void uiprivUserCallbackLeave(void);
// Queues a non-control resource free in the same FIFO as control destruction.
// Returns nonzero when queued; returns zero outside a user callback.
extern int uiprivUserCallbackDeferFree(void *, void (*)(void *));
// Returns nonzero when c or an ancestor is queued for destruction or being destroyed.
extern int uiprivControlDestroyPending(uiControl *);
extern void uiprivControlDestroyFlush(uintptr_t);
extern void uiprivControlDestroyFlushPending(void);
// At a native message-loop boundary, flush if no user callback is active.
// Returns nonzero when pending work was flushed.
extern int uiprivControlDestroyFlushAtMainLoopBoundary(void);
// Completes pending work when an outer event loop stops. A nested loop that
// returns inside a user callback leaves the work for that callback's Leave().
extern void uiprivControlDestroyMainLoopExit(void);
extern void uiprivControlDestroyUninit(void);
extern void uiprivScheduleControlDestroyFlush(uintptr_t);
#ifdef _UI_STATIC
extern void uiprivControlDestroySetScheduleFuncForTests(void (*)(uintptr_t));
#endif

// controlsize.c
// Backends ignore controls with another OS signature (including test controls).
extern void uiprivControlMinimumSizeChanged(uiControl *);
extern void uiprivControlMinimumSizeDestroyed(uiControl *);
extern void uiprivControlMinimumSizeRemove(uiControl *);
extern void uiprivControlMinimumSizeGet(uiControl *, int *, int *);
extern void uiprivControlMinimumSizeApply(uiControl *, int *, int *, int);
extern int uiprivMinimumSizeAdd(int, int);
extern int uiprivMinimumSizeMultiply(int, int);

// controlfocus.c (platform implementation)
extern void uiprivControlSetFocus(uiControl *);
extern int uiprivControlFocused(uiControl *);

// gridutil.c
// Validates the dimensions of the dense native grid implementations.
extern int uiprivGridDimensions(int, int, int, int, int *, int *, int *);

// areaevents.c
typedef struct uiprivClickCounter uiprivClickCounter;
// Call uiprivClickCounterReset() to initialize a new instance.
struct uiprivClickCounter {
	int curButton;
	int64_t rectX0;
	int64_t rectY0;
	int64_t rectX1;
	int64_t rectY1;
	uintptr_t prevTime;
	int count;
};
extern int uiprivClickCounterClick(uiprivClickCounter *c, int button, int x, int y, uintptr_t time, uintptr_t maxTime, int32_t xdist, int32_t ydist);
// GTK event timestamps wrap at 32 bits even on 64-bit hosts.
extern int uiprivClickCounterClick32(uiprivClickCounter *c, int button, int x, int y, uint32_t time, uint32_t maxTime, int32_t xdist, int32_t ydist);
extern void uiprivClickCounterReset(uiprivClickCounter *);
extern int uiprivFromScancode(uintptr_t, uiAreaKeyEvent *);

// matrix.c
extern void uiprivFallbackSkew(uiDrawMatrix *, double, double, double, double);
extern void uiprivFallbackTransformSize(uiDrawMatrix *, double *, double *);

// imageview.c
extern int uiprivImageViewContentModeValid(uiImageViewContentMode mode);
extern void uiprivImageViewComputeRect(double viewWidth, double viewHeight,
	double imageWidth, double imageHeight, uiImageViewContentMode mode,
	double *x, double *y, double *width, double *height);

// imagebuffer.c and platform image implementations
// CPU contents are authoritative. Native resources and their lifetimes remain
// backend private; future caches must not change the public ownership contract.
typedef enum uiprivImageBufferOrder {
	uiprivImageBufferBGRA,
	uiprivImageBufferRGBA,
	uiprivImageBufferARGB32
} uiprivImageBufferOrder;

struct uiImageBuffer {
	int width;
	int height;
	uiImageBufferFormat format;
	size_t stride;
	unsigned char *pixels;
	uiprivImageBufferOrder order;
	void *native;
};

// Whole-image and rectangle operations share span validation and row conversion.
int uiprivImageBufferInputSpan(int width, int height, size_t stride, size_t *span);
int uiprivImageBufferStorageSize(int width, int height, size_t stride, size_t *size);
int uiprivImageBufferRectValid(const uiImageBuffer *buffer,
	int x, int y, int width, int height);
void uiprivImageBufferConvert(unsigned char *dest, size_t destStride,
	const unsigned char *source, size_t sourceStride, int width, int height,
	uiImageBufferFormat format, uiprivImageBufferOrder order);
int uiprivImageBufferDrawValid(const uiDrawContext *c, const uiImageBuffer *buffer,
	double x, double y, double width, double height,
	uiImageBufferInterpolation interpolation);
int uiprivImageBufferDrawParamsValid(const uiDrawContext *c,
	const uiImageBuffer *buffer, const uiDrawImageBufferParams *params);

// Create establishes pixels/stride/order/native and cleans up on failure.
// Destroy releases CPU storage too (Cairo owns its image-surface data).
int uiprivImageBufferCreate(uiImageBuffer *buffer);
void uiprivImageBufferDestroy(uiImageBuffer *buffer);
// Prepare must finish any fallible work before the first pixel is overwritten.
int uiprivImageBufferPrepareUpdate(uiImageBuffer *buffer);
void uiprivImageBufferUpdated(uiImageBuffer *buffer, int x, int y, int width, int height);


// imagerep.c
extern int uiprivImageFinite(double value);
extern int uiprivImagePositiveFinite(double value);
extern int uiprivImageTargetPixelSize(double size);
extern int uiprivImagePixelBufferSpan(int pixelWidth, int pixelHeight,
	int byteStride, size_t *span);
typedef struct uiprivImageRepMatcher uiprivImageRepMatcher;
struct uiprivImageRepMatcher {
	int targetWidth;
	int targetHeight;
	int bestWidth;
	int bestHeight;
	int64_t bestDistance;
	int bestIsLargeEnough;
	int hasBest;
};
extern void uiprivImageRepMatcherInit(uiprivImageRepMatcher *m,
	int targetWidth, int targetHeight);
extern int uiprivImageRepMatcherAdd(uiprivImageRepMatcher *m,
	int width, int height);
extern void uiprivImageFitRect(int imageWidth, int imageHeight,
	int boundsWidth, int boundsHeight,
	int *x, int *y, int *width, int *height);

// OS-specific text.* files
extern int uiprivStricmp(const char *a, const char *b);

#ifdef __cplusplus
}
#endif
