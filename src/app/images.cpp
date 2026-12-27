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

Pixels IconPixels(HICON icon) {
    ICONINFO info{};
    if (!GetIconInfo(icon, &info)) return {};
    BITMAP mask{};
    GetObjectW(info.hbmMask, sizeof mask, &mask);
    int w = mask.bmWidth, h = info.hbmColor ? mask.bmHeight : mask.bmHeight / 2;   // without colours, the mask is two in one
    if (info.hbmColor) DeleteObject(info.hbmColor);
    DeleteObject(info.hbmMask);
    if (const int side = std::max(w, h); side > 256) {
        w = std::max(1, MulDiv(w, 256, side));
        h = std::max(1, MulDiv(h, 256, side));
    }
    if (w <= 0 || h <= 0) return {};

    Pixels p;
    const BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}};   // the top row first
    void* bits = nullptr;
    const HDC dc = CreateCompatibleDC(nullptr);
    const HBITMAP bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);   // all zero
    if (dc && bitmap) {
        const HGDIOBJ old = SelectObject(dc, bitmap);
        const auto* const px = static_cast<const uint8_t*>(bits);
        const size_t size = size_t(w) * h * 4;
        if (DrawIconEx(dc, 0, 0, icon, w, h, 0, nullptr, DI_NORMAL)) {   // over nothing: one with alpha comes out premultiplied
            GdiFlush();
            p = {w, h, {px, px + size}};
            bool alpha = false;
            for (size_t i = 3; i < size; i += 4) alpha = alpha || p.bgra[i];
            if (!alpha) {   // it has none: what its mask leaves out is clear, the rest is solid
                if (DrawIconEx(dc, 0, 0, icon, w, h, 0, nullptr, DI_MASK)) {
                    GdiFlush();
                    for (size_t i = 0; i < size; i += 4) {
                        if (px[i]) p.bgra[i] = p.bgra[i + 1] = p.bgra[i + 2] = 0;
                        else p.bgra[i + 3] = 255;
                    }
                } else {
                    p = {};
                }
            }
        }
        SelectObject(dc, old);
    }
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    return p;
}
