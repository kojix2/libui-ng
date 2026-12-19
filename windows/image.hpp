#ifndef LIBUI_WINDOWS_IMAGE_HPP
#define LIBUI_WINDOWS_IMAGE_HPP

#include <wincodec.h>
#include "../ui.h"

HRESULT uiprivInitImage(void);
void uiprivUninitImage(void);
extern IWICImagingFactory *uiprivWICFactory;
void uiprivImageAppendWICBitmap(uiImage *image, IWICBitmap *bitmap);
IWICBitmap *uiprivImageForPixelSize(const uiImage *image, int width, int height);

#endif
