#include "images.h"
#include <windows.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <winrt/base.h>
#include <algorithm>

namespace {
winrt::com_ptr<IWICImagingFactory> Factory() {
    winrt::com_ptr<IWICImagingFactory> wic;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.put()));
    return wic;
}

Pixels Cover(IWICImagingFactory* wic, IWICBitmapDecoder* decoder, int w, int h) {
    Pixels p;
    winrt::com_ptr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, frame.put()))) return p;
    UINT iw = 0, ih = 0;
    frame->GetSize(&iw, &ih);
    if (!iw || !ih || w <= 0 || h <= 0) return p;
    const double k = std::max(double(w) / iw, double(h) / ih);   // cover
    const UINT sw = std::max(UINT(w), UINT(iw * k + 0.5)), sh = std::max(UINT(h), UINT(ih * k + 0.5));
    winrt::com_ptr<IWICBitmapScaler> scaler;
    winrt::com_ptr<IWICBitmapClipper> clipper;
    winrt::com_ptr<IWICFormatConverter> converter;
    const WICRect crop{INT((sw - w) / 2), INT((sh - h) / 2), w, h};
    if (FAILED(wic->CreateBitmapScaler(scaler.put())) ||
        FAILED(scaler->Initialize(frame.get(), sw, sh, WICBitmapInterpolationModeHighQualityCubic)) ||
        FAILED(wic->CreateBitmapClipper(clipper.put())) || FAILED(clipper->Initialize(scaler.get(), &crop)) ||
        FAILED(wic->CreateFormatConverter(converter.put())) ||
        FAILED(converter->Initialize(clipper.get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                     WICBitmapPaletteTypeCustom)))
        return p;
    p.w = w;
    p.h = h;
    p.bgra.resize(size_t(w) * h * 4);
    if (FAILED(converter->CopyPixels(nullptr, UINT(w * 4), UINT(p.bgra.size()), p.bgra.data()))) p = {};
    return p;
}
}   // namespace

Pixels DecodeImage(const void* data, size_t size, int w, int h) {
    const auto wic = Factory();
    winrt::com_ptr<IStream> stream;
    stream.attach(SHCreateMemStream(static_cast<const BYTE*>(data), UINT(size)));
    winrt::com_ptr<IWICBitmapDecoder> decoder;
    if (!wic || !stream || FAILED(wic->CreateDecoderFromStream(stream.get(), nullptr, WICDecodeMetadataCacheOnDemand, decoder.put())))
        return {};
    return Cover(wic.get(), decoder.get(), w, h);
}

Pixels LoadImageFile(const std::wstring& path, int w, int h) {
    const auto wic = Factory();
    winrt::com_ptr<IWICBitmapDecoder> decoder;
    if (!wic || FAILED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, decoder.put())))
        return {};
    return Cover(wic.get(), decoder.get(), w, h);
}
