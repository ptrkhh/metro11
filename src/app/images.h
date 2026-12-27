#pragma once
#include <windows.h>
#include <string>
#include "pixels.h"

// WIC: an image (JPEG, PNG ...) scaled to cover w x h and cropped to it, centred. Empty if it can't be read. Any thread
// with COM.
Pixels DecodeImage(const void* data, size_t size, int w, int h);
Pixels LoadImageFile(const std::wstring& path, int w, int h);

Pixels IconPixels(HICON icon);   // at its own size, at most 256 x 256. Empty if it can't be drawn. Any thread
