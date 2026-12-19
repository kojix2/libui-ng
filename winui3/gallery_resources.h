#ifndef LIBUI_WINUI3_GALLERY_RESOURCES_H
#define LIBUI_WINUI3_GALLERY_RESOURCES_H

#define LIBUI_WINUI3_GALLERY_CRYS 101
#define LIBUI_WINUI3_GALLERY_TOOLBAR_ICONS 102
#define LIBUI_WINUI3_GALLERY_TOOLBAR_LICENSE 103

#ifndef RC_INVOKED
#include "../ui.h"

#ifdef __cplusplus
extern "C" {
#endif

// Private to the WinUI 3 example.
_UI_EXTERN uiImage *uiprivWinUIGalleryLoadPNG(const void *data, size_t length);
_UI_EXTERN void uiprivWinUIGallerySetImageDescription(uiImageView *view, const char *description);

#ifdef __cplusplus
}
#endif
#endif

#endif
