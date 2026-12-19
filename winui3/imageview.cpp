#include "control.hpp"
#include "bitmap.hpp"
#include "gallery_resources.h"
#include "../windows/image.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Windows.Foundation.Collections.h>

struct uiImageView {
	WinUIControl base;
	controls::Canvas viewport{nullptr};
	controls::Image native{nullptr};
	xaml::Media::RectangleGeometry clip{nullptr};
	std::unique_ptr<uiImage, decltype(&uiFreeImage)> image{nullptr, uiFreeImage};
	IWICBitmap *displayed = nullptr;
	uiImageViewContentMode mode = uiImageViewContentFit;
	double density = 1.0;
	xaml::FrameworkElement::SizeChanged_revoker sizeChanged;
	xaml::FrameworkElement::Loaded_revoker loaded;
	xaml::FrameworkElement::Unloaded_revoker unloaded;
	xaml::XamlRoot::Changed_revoker rootChanged;
};

static constexpr uint32_t imageViewSignature = 0x5769496d;

static int targetPixels(double length, double density)
{
	return static_cast<int>((std::min)(std::ceil(length * density),
		static_cast<double>((std::numeric_limits<int>::max)())));
}

static void updateImageView(uiImageView *view)
{
	const double viewWidth = view->viewport.ActualWidth();
	const double viewHeight = view->viewport.ActualHeight();
	view->clip.Rect({0, 0, static_cast<float>(viewWidth), static_cast<float>(viewHeight)});
	if (!view->image || viewWidth <= 0 || viewHeight <= 0)
		return;

	double width, height;
	uiImageGetSize(view->image.get(), &width, &height);
	if (!std::isfinite(width) || !std::isfinite(height) || width <= 0 || height <= 0)
		return;
	if (view->mode == uiImageViewContentFit) {
		if (width / height >= viewWidth / viewHeight) {
			height = viewWidth * (height / width);
			width = viewWidth;
		} else {
			width = viewHeight * (width / height);
			height = viewHeight;
		}
	}

	view->native.Width(width);
	view->native.Height(height);
	controls::Canvas::SetLeft(view->native, (viewWidth - width) / 2);
	controls::Canvas::SetTop(view->native, (viewHeight - height) / 2);
	auto *source = uiprivImageForPixelSize(view->image.get(),
		targetPixels(width, view->density), targetPixels(height, view->density));
	if (source == view->displayed || source == nullptr)
		return;
	try {
		UINT pixelWidth, pixelHeight;
		winrt::check_hresult(source->GetSize(&pixelWidth, &pixelHeight));
		if (pixelWidth == 0 || pixelHeight == 0 ||
			static_cast<uint64_t>(pixelWidth) * pixelHeight > (std::numeric_limits<UINT>::max)() / 4)
			return;
		imaging::WriteableBitmap bitmap(static_cast<int>(pixelWidth), static_cast<int>(pixelHeight));
		uiprivWinUIUpdateBitmap(source, bitmap);
		view->native.Source(bitmap);
		view->displayed = source;
	} catch (const winrt::hresult_error &error) {
		fprintf(stderr, "libui: displaying an image failed (0x%08lX)\n",
			static_cast<unsigned long>(error.code().value));
	}
}

static void destroyImageView(uiControl *control)
{
	uiprivWinUIDestroyChild(uiImageView(control));
}

uiImageView *uiNewImageView(void)
{
	controls::Canvas viewport;
	controls::Image native;
	xaml::Media::RectangleGeometry clip;

	native.Width(0);
	native.Height(0);
	native.Stretch(xaml::Media::Stretch::Fill);
	viewport.Clip(clip);
	viewport.Children().Append(native);

	auto *view = uiprivWinUINewControl<struct uiImageView>(imageViewSignature, "uiImageView");
	view->viewport = viewport;
	view->native = native;
	view->clip = clip;
	uiprivWinUIInitChild(view->base, viewport, destroyImageView);
	view->sizeChanged = viewport.SizeChanged(winrt::auto_revoke, [view](auto const &, auto const &) {
		updateImageView(view);
	});
	view->loaded = viewport.Loaded(winrt::auto_revoke, [view](auto const &, auto const &) {
		const auto root = view->viewport.XamlRoot();
		view->density = root.RasterizationScale();
		view->rootChanged = root.Changed(winrt::auto_revoke, [view](auto const &sender, auto const &) {
			const double density = sender.RasterizationScale();
			if (density != view->density) {
				view->density = density;
				updateImageView(view);
			}
		});
		updateImageView(view);
	});
	view->unloaded = viewport.Unloaded(winrt::auto_revoke, [view](auto const &, auto const &) {
		view->rootChanged.revoke();
	});
	return view;
}

void uiImageViewSetImage(uiImageView *view, const uiImage *image)
{
	view->image.reset(image != nullptr ? uiImageCopy(image) : nullptr);
	view->displayed = nullptr;
	view->native.Source(nullptr);
	view->native.Width(0);
	view->native.Height(0);
	updateImageView(view);
}

void uiImageViewSetContentMode(uiImageView *view, uiImageViewContentMode mode)
{
	if (mode != uiImageViewContentCenter && mode != uiImageViewContentFit)
		uiprivUserBug("invalid image view content mode %d", mode);
	view->mode = mode;
	updateImageView(view);
}

void uiprivWinUIGallerySetImageDescription(uiImageView *view, const char *description)
{
	xaml::Automation::AutomationProperties::SetName(view->native, winrt::to_hstring(description));
}
