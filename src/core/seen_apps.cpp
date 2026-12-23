#include "seen_apps.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <utility>
#include "json_object.h"
#include "same_text.h"

using namespace winrt::Windows::Data::Json;

namespace {
bool Has(const std::vector<std::wstring>& ids, std::wstring_view id) {
    return std::any_of(ids.begin(), ids.end(), [&](const std::wstring& x) { return SameText(x, id); });
}
}   // namespace

// ponytail: a plain loop over both lists, fine up to a few thousand apps; a case-folded set if that grows
bool SeeApps(SeenApps& s, const std::vector<InstalledApp>& apps, int64_t now) {
    const bool first = s.since == 0;
    bool changed = first || s.since > now;
    if (changed) s.since = now;
    for (const InstalledApp& a : apps) {
        if (Has(s.known, a.id) || Has(s.fresh, a.id)) continue;
        if (!first && !a.installed) continue;
        (!first && a.installed > s.since ? s.fresh : s.known).push_back(a.id);
        changed = true;
    }
    return changed;
}

bool AppOpened(SeenApps& s, std::wstring_view id) {
    const bool wasNew = std::erase_if(s.fresh, [&](const std::wstring& x) { return SameText(x, id); }) != 0;
    if (s.since && !Has(s.known, id)) s.known.emplace_back(id);
    return wasNew;
}

std::string SeenAppsToJson(const SeenApps& s) {
    JsonObject o;
    o.SetNamedValue(L"version", JsonValue::CreateNumberValue(1));
    o.SetNamedValue(L"since", JsonValue::CreateNumberValue(double(s.since)));
    for (const auto& [key, ids] : {std::pair{L"known", &s.known}, std::pair{L"new", &s.fresh}}) {
        JsonArray a;
        for (const auto& id : *ids) a.Append(JsonValue::CreateStringValue(id));
        o.SetNamedValue(key, a);
    }
    return winrt::to_string(o.Stringify());
}

std::optional<SeenApps> SeenAppsFromJson(const std::string& json) {
    const JsonObject o = ParseJsonObject(json);
    if (!o) return std::nullopt;
    SeenApps s;
    if (o.HasKey(L"since")) {
        const IJsonValue v = o.GetNamedValue(L"since");
        if (v.ValueType() != JsonValueType::Number) return std::nullopt;
        const double since = v.GetNumber();
        if (since > 0 && since < 1e15) s.since = int64_t(since);   // other numbers: it hasn't looked yet
    }
    for (const auto& [key, ids] : {std::pair{L"known", &s.known}, std::pair{L"new", &s.fresh}}) {
        if (!o.HasKey(key)) continue;
        const IJsonValue v = o.GetNamedValue(key);
        if (v.ValueType() != JsonValueType::Array) return std::nullopt;
        for (const IJsonValue& e : v.GetArray())
            if (e.ValueType() == JsonValueType::String) ids->emplace_back(e.GetString());
    }
    return s;
}
