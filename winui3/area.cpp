#include "control.hpp"
#include "bitmap.hpp"
#include <cmath>
#include <cstdio>
#include <d2d1.h>
#include <limits>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include "../windows/draw.hpp"
#include "../windows/attrstr.hpp"
#include "../windows/image.hpp"

struct AreaSurface {
	winrt::com_ptr<IWICBitmap> bitmap;
	winrt::com_ptr<ID2D1RenderTarget> target;
	imaging::WriteableBitmap image{nullptr};
	UINT width = 0;
	UINT height = 0;
	double scale = 0;
};

struct AreaRedraw {
	uiArea *area = nullptr;
	bool queued = false;
};

struct uiArea {
	WinUIControl base;
	controls::Border host{nullptr};
	controls::Image image{nullptr};
	uiAreaHandler *handler = nullptr;
	AreaSurface surface;
	std::shared_ptr<AreaRedraw> redraw;
	double scale = 1;
	xaml::FrameworkElement::Loaded_revoker loaded;
	xaml::FrameworkElement::Unloaded_revoker unloaded;
	xaml::FrameworkElement::SizeChanged_revoker sizeChanged;
	xaml::XamlRoot::Changed_revoker rootChanged;
};

HRESULT uiprivWinUIInitDrawing()
{
	HRESULT result = initDraw();
	if (FAILED(result))
		return result;
	result = uiprivInitDrawText();
	if (FAILED(result)) {
		uninitDraw();
		return result;
	}
	result = uiprivInitImage();
	if (FAILED(result)) {
		uiprivUninitDrawText();
		uninitDraw();
	}
	return result;
}

void uiprivWinUIUninitDrawing()
{
	uiprivUninitImage();
	uiprivUninitDrawText();
	uninitDraw();
}

static AreaSurface newSurface(UINT width, UINT height, double scale)
{
	AreaSurface surface;
	surface.width = width;
	surface.height = height;
	surface.scale = scale;

	winrt::check_hresult(uiprivWICFactory->CreateBitmap(width, height, GUID_WICPixelFormat32bppPBGRA,
		WICBitmapCacheOnLoad, surface.bitmap.put()));
	const float dpi = static_cast<float>(96.0 * scale);
	const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
		D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi);
	winrt::check_hresult(d2dfactory->CreateWicBitmapRenderTarget(surface.bitmap.get(), properties, surface.target.put()));
	surface.target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
	surface.image = imaging::WriteableBitmap(width, height);
	return surface;
}

static void paint(const std::shared_ptr<AreaRedraw> &request)
{
	uiArea *area = request->area;
	WinUIUserCallback callback{uiControl(area)};
	if (!callback)
		return;
	const auto root = area->host.XamlRoot();
	if (!root || !uiControlVisible(uiControl(area)))
		return;
	const double width = area->host.ActualWidth();
	const double height = area->host.ActualHeight();
	const double scale = root.RasterizationScale();
	if (width <= 0 || height <= 0 || scale <= 0)
		return;

	const double pixelWidth = std::ceil(width * scale);
	const double pixelHeight = std::ceil(height * scale);
	if (pixelWidth * pixelHeight * 4 > (std::numeric_limits<UINT>::max)())
		return;
	const auto w = static_cast<UINT>(pixelWidth);
	const auto h = static_cast<UINT>(pixelHeight);
	if (w != area->surface.width || h != area->surface.height || scale != area->surface.scale)
		area->surface = newSurface(w, h, scale);

	// Keep the render resources alive if the C callback destroys its area.
	const AreaSurface surface = area->surface;
	std::unique_ptr<uiDrawContext, decltype(&freeContext)> context(newContext(surface.target.get()), freeContext);
	uiAreaDrawParams params{context.get(), width, height, 0, 0, width, height};
	surface.target->BeginDraw();
	surface.target->Clear(D2D1::ColorF(0, 0.0f));
	area->handler->Draw(area->handler, area, &params);
	context.reset();
	winrt::check_hresult(surface.target->EndDraw());
	if (uiprivControlDestroyPending(uiControl(area)))
		return;

	uiprivWinUIUpdateBitmap(surface.bitmap.get(), surface.image);
	if (area->image.Source() != surface.image)
		area->image.Source(surface.image);
	if (!area->host.Child())
		area->host.Child(area->image);
}

void uiAreaQueueRedrawAll(uiArea *area)
{
	const auto request = area->redraw;
	if (request->queued)
		return;
	request->queued = true;
	if (!area->host.DispatcherQueue().TryEnqueue([request] {
		request->queued = false;
		if (request->area == nullptr)
			return;
		try {
			paint(request);
		} catch (const winrt::hresult_error &error) {
			if (request->area != nullptr)
				request->area->surface = {};
			fprintf(stderr, "libui: drawing the WinUI area failed (0x%08lX)\n",
				static_cast<unsigned long>(error.code().value));
		}
	}))
		request->queued = false;
}

static void destroyArea(uiControl *control)
{
	auto *area = uiArea(control);
	area->redraw->area = nullptr;
	uiprivWinUIDestroyChild(area);
}

uiArea *uiNewArea(uiAreaHandler *handler)
{
	if (handler == nullptr || handler->Draw == nullptr)
		uiprivUserBug("an area requires a draw handler");

	controls::Border host;
	controls::Image image;
	image.Stretch(xaml::Media::Stretch::Fill);
	image.IsHitTestVisible(false);
	xaml::Automation::AutomationProperties::SetName(image, L"Drawing area");
	auto *area = uiprivWinUINewControl<struct uiArea>(uiAreaSignature, "uiArea");
	area->host = host;
	area->image = image;
	area->handler = handler;
	area->redraw = std::make_shared<AreaRedraw>(AreaRedraw{area, false});
	uiprivWinUIInitChild(area->base, host, destroyArea);

	area->loaded = host.Loaded(winrt::auto_revoke, [area](auto const &, auto const &) {
		const auto root = area->host.XamlRoot();
		area->scale = root.RasterizationScale();
		area->rootChanged = root.Changed(winrt::auto_revoke, [area](auto const &sender, auto const &) {
			const double scale = sender.RasterizationScale();
			if (scale != area->scale) {
				area->scale = scale;
				uiAreaQueueRedrawAll(area);
			}
		});
		uiAreaQueueRedrawAll(area);
	});
	area->unloaded = host.Unloaded(winrt::auto_revoke, [area](auto const &, auto const &) {
		area->rootChanged.revoke();
	});
	area->sizeChanged = host.SizeChanged(winrt::auto_revoke, [area](auto const &, auto const &) {
		uiAreaQueueRedrawAll(area);
	});
	return area;
}
