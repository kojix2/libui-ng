#include "control.hpp"
#include "bitmap.hpp"
#include "gallery_resources.h"
#include "../windows/image.hpp"
#include <cstdio>
#include <limits>
#include <robuffer.h>
#include <winrt/Windows.Storage.Streams.h>

void uiprivWinUIUpdateBitmap(IWICBitmapSource *source, const imaging::WriteableBitmap &image)
{
	// Both buffers use premultiplied BGRA with a four-byte pixel.
	const auto pixels = image.PixelBuffer();
	BYTE *data = nullptr;
	winrt::check_hresult(pixels.as<::Windows::Storage::Streams::IBufferByteAccess>()->Buffer(&data));
	winrt::check_hresult(source->CopyPixels(nullptr, static_cast<UINT>(image.PixelWidth()) * 4,
		pixels.Capacity(), data));
	image.Invalidate();
}

uiImage *uiprivWinUIGalleryLoadPNG(const void *data, size_t length)
{
	if (data == nullptr || length == 0 || length > (std::numeric_limits<DWORD>::max)())
		return nullptr;

	try {
		winrt::com_ptr<IWICStream> stream;
		winrt::com_ptr<IWICBitmapDecoder> decoder;
		winrt::com_ptr<IWICBitmapFrameDecode> frame;
		winrt::com_ptr<IWICFormatConverter> converter;
		winrt::com_ptr<IWICBitmap> bitmap;
		UINT width, height;

		winrt::check_hresult(uiprivWICFactory->CreateStream(stream.put()));
		// The resource stays live until the pixels have been copied into the bitmap.
		winrt::check_hresult(stream->InitializeFromMemory(
			static_cast<BYTE *>(const_cast<void *>(data)), static_cast<DWORD>(length)));
		winrt::check_hresult(uiprivWICFactory->CreateDecoderFromStream(stream.get(), nullptr,
			WICDecodeMetadataCacheOnLoad, decoder.put()));
		winrt::check_hresult(decoder->GetFrame(0, frame.put()));
		winrt::check_hresult(frame->GetSize(&width, &height));
		if (width == 0 || height == 0 || static_cast<uint64_t>(width) * height > (std::numeric_limits<UINT>::max)() / 4)
			return nullptr;
		winrt::check_hresult(uiprivWICFactory->CreateFormatConverter(converter.put()));
		winrt::check_hresult(converter->Initialize(frame.get(), GUID_WICPixelFormat32bppPBGRA,
			WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom));
		winrt::check_hresult(uiprivWICFactory->CreateBitmapFromSource(converter.get(), WICBitmapCacheOnLoad, bitmap.put()));

		std::unique_ptr<uiImage, decltype(&uiFreeImage)> image(uiNewImage(width, height), uiFreeImage);
		uiprivImageAppendWICBitmap(image.get(), bitmap.get());
		return image.release();
	} catch (const winrt::hresult_error &error) {
		fprintf(stderr, "libui: loading the gallery image failed (0x%08lX)\n",
			static_cast<unsigned long>(error.code().value));
		return nullptr;
	}
}
