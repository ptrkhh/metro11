#pragma once
#include <winrt/Windows.Data.Json.h>
#include <string_view>

// The JSON object in a file's text, a UTF-8 BOM allowed (it would make TryParse fail). Null if there is none.
inline winrt::Windows::Data::Json::JsonObject ParseJsonObject(std::string_view text) {
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    winrt::Windows::Data::Json::JsonObject o{nullptr};
    try {
        if (winrt::Windows::Data::Json::JsonObject::TryParse(winrt::to_hstring(text), o)) return o;
    } catch (const winrt::hresult_error&) {   // it does throw at text nested too deep
    }
    return nullptr;
}
