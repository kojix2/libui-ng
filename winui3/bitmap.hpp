#ifndef LIBUI_WINUI3_BITMAP_HPP
#define LIBUI_WINUI3_BITMAP_HPP

#include <wincodec.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>

namespace imaging = winrt::Microsoft::UI::Xaml::Media::Imaging;

void uiprivWinUIUpdateBitmap(IWICBitmapSource *source, const imaging::WriteableBitmap &image);

#endif
