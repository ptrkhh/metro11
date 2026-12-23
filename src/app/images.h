#pragma once
#include <string>
#include "pixels.h"

// WIC: an image (JPEG, PNG ...) scaled to cover w x h and cropped to it, centred. Empty if it can't be read. Any thread
// with COM.
Pixels DecodeImage(const void* data, size_t size, int w, int h);
Pixels LoadImageFile(const std::wstring& path, int w, int h);
