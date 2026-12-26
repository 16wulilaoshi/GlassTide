#include "ui/deck_items.h"

#include "app_runtime.h"
#include "localization.h"
#include "settings.h"
#include "shell/app_catalog.h"
#include "shell/app_catalog_rules.h"

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>

#include <algorithm>
#include <optional>
#include <cmath>
#include <utility>

namespace atrium {
namespace {

namespace json = winrt::Windows::Data::Json;

struct Builtin {
    const wchar_t* id;
    const wchar_t* title;
};
constexpr Builtin kBuiltins[] = {
    {L"calculator", L"Calculator"},       {L"settings", L"Settings"},         {L"screenshot", L"Screenshot"},
    {L"darkmode", L"Dark mode"},         {L"record", L"Screen recording"},   {L"dnd", L"Do Not Disturb"},
    {L"hotspot", L"Mobile hotspot"},      {L"energysaver", L"Energy saver"},   {L"hideicons", L"Hide desktop icons"},
    {L"airplane", L"Airplane mode"},
};

DeckItem Module(const Builtin& b) { return {b.id, Tr(b.title), false}; }

bool ValidText(const std::wstring& text, size_t limit)
{
    return !text.empty() && text.size() <= limit && std::ranges::none_of(text, [](wchar_t c) { return c < L' '; });
}

bool Available(const CatalogApp& app)
{
    return ValidText(app.id, 4096) && ValidText(app.name, 512) && !app.searchOnly && AppCatalog::IsLaunchable(app);
}

// Resolve afresh: even an edited file can only select an existing AppsFolder entry.
std::optional<CatalogApp> Resolve(const std::wstring& id)
{
    if (!g_app.catalog || !ValidText(id, 4096))
        return std::nullopt;
    for (const auto& app : g_app.catalog->Apps())
        if (app.id == id && Available(app))
            return app;
    return std::nullopt;
}

bool Contains(const std::vector<DeckItem>& items, const DeckItem& item)
{
    return std::ranges::any_of(items, [&](const DeckItem& other) {
        return other.app == item.app && CompareStringOrdinal(other.id.c_str(), -1, item.id.c_str(), -1, TRUE) == CSTR_EQUAL;
    });
}

// Keep the positions and the indexed shortcuts in one atomic, version-1
// document. Old builds ignore the optional field and can still read the list.
std::wstring Encode(const std::vector<DeckItem>& items, const deck::Grid& layout)
{
    json::JsonArray list;
    for (const auto& item : items) {
        json::JsonObject obj;
        obj.SetNamedValue(L"id", json::JsonValue::CreateStringValue(item.id));
        obj.SetNamedValue(L"app", json::JsonValue::CreateBooleanValue(item.app));
        if (item.app)
            obj.SetNamedValue(L"label", json::JsonValue::CreateStringValue(item.label));
        list.Append(obj);
    }
    json::JsonObject root;
    root.SetNamedValue(L"version", json::JsonValue::CreateNumberValue(1));
    root.SetNamedValue(L"items", list);
    json::JsonArray cells;
    for (const auto& c : layout) {
        json::JsonArray p;
        for (int v : {c.x, c.y, c.w, c.h, c.page})
            p.Append(json::JsonValue::CreateNumberValue(v));
        cells.Append(p);
    }
    root.SetNamedValue(L"layout", cells);
    return std::wstring(root.Stringify());
}

} // namespace

void DeckItems::Load()
{
    items_.clear();
    for (size_t i = 0; i < 4; ++i)
        items_.push_back(Module(kBuiltins[i]));
    layout_ = deck::DefaultGrid(items_.size());
    iconIds_.clear();
    iconsReady_ = writable_ = needsBackup_ = existed_ = false;
    original_.clear();
    const auto directory = DataDirectory();
    if (directory.empty())
        return;
    path_ = directory + L"\\deck-items.json";
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(path_.c_str(), GetFileExInfoStandard, &info)) {
        writable_ = GetLastError() == ERROR_FILE_NOT_FOUND;
        return;
    }
    if ((info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) || info.nFileSizeHigh || info.nFileSizeLow > 2 * 1024 * 1024)
        return;
    existed_ = true;
    original_ = ReadTextFile(path_);
    if (original_.empty() && info.nFileSizeLow)
        return; // Unreadable: do not replace with defaults.
    writable_ = needsBackup_ = true;
    try {
        json::JsonObject root{nullptr};
        if (!json::JsonObject::TryParse(original_, root))
            return;
        const auto version = root.GetNamedNumber(L"version", 0);
        if (version > 1) {
            writable_ = false;
            return;
        }
        if (version != 1)
            return;
        const auto list = root.GetNamedArray(L"items");
        if (list.Size() > kMax)
            return;
        std::vector<DeckItem> parsed;
        for (const auto& value : list) {
            const auto obj = value.GetObject();
            DeckItem item{std::wstring(obj.GetNamedString(L"id")), {}, obj.GetNamedBoolean(L"app")};
            if (!ValidText(item.id, 4096))
                return;
            if (item.app) {
                item.label = std::wstring(obj.GetNamedString(L"label"));
                if (!ValidText(item.label, 512))
                    return;
            } else {
                const auto b = std::ranges::find_if(kBuiltins, [&](const Builtin& x) { return x.id == item.id; });
                if (b == std::end(kBuiltins))
                    return;
                item = Module(*b);
            }
            if (!Contains(parsed, item))
                parsed.push_back(std::move(item));
        }
        items_ = std::move(parsed); // An explicit empty array is a valid user choice.
        layout_ = deck::DefaultGrid(items_.size());
        if (root.HasKey(L"layout")) {
            const auto cells = root.GetNamedArray(L"layout");
            if (cells.Size() != layout_.size())
                return;
            deck::Grid restored;
            for (const auto& entry : cells) {
                auto p = entry.GetArray();
                if (p.Size() != 5)
                    return;
                int v[5]{};
                for (unsigned i = 0; i < 5; ++i) {
                    const double n = p.GetNumberAt(i);
                    if (!std::isfinite(n) || n < 0 || n > 54 || std::floor(n) != n)
                        return;
                    v[i] = int(n);
                }
                restored.push_back({v[0], v[1], v[2], v[3], v[4]});
            }
            if (!deck::ValidGrid(restored))
                return;
            layout_ = std::move(restored);
        }
        needsBackup_ = false;
    } catch (const winrt::hresult_error&) {
        // Preserve malformed files as-is until a successful backup on the first edit.
    }
}

bool DeckItems::SaveLayout(deck::Grid next)
{
    return Save(items_, std::move(next));
}

bool DeckItems::Save(std::vector<DeckItem> next, deck::Grid layout)
{
    if (!writable_ || next.size() > kMax || layout.size() != 6 + next.size() || !deck::ValidGrid(layout))
        return false;
    const DWORD attrs = GetFileAttributesW(path_.c_str());
    if (existed_) {
        if ((attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) || ReadTextFile(path_) != original_)
            return false;
    } else if (attrs != INVALID_FILE_ATTRIBUTES || GetLastError() != ERROR_FILE_NOT_FOUND) {
        return false;
    }
    try {
        auto text = Encode(next, layout);
        if (needsBackup_) {
            if (!BackupCorruptSettings(path_))
                return false;
            needsBackup_ = false;
        }
        if (!WriteTextFile(path_, text))
            return false;
        original_ = std::move(text);
        existed_ = true;
        items_ = std::move(next);
        layout_ = std::move(layout);
        return true;
    } catch (const winrt::hresult_error&) {
        return false;
    }
}

bool DeckItems::Has(const DeckItem& item) const { return Contains(items_, item); }

bool DeckItems::Add(const DeckItem& item)
{
    if (items_.size() >= kMax || Has(item))
        return false;
    auto next = items_;
    if (item.app) {
        const auto app = Resolve(item.id);
        if (!app)
            return false;
        next.push_back({app->id, app->name, true});
        iconIds_.insert(app->id);
    } else {
        const auto b = std::ranges::find_if(kBuiltins, [&](const Builtin& x) { return x.id == item.id; });
        if (b == std::end(kBuiltins))
            return false;
        next.push_back(Module(*b));
    }
    auto layout = layout_;
    deck::AppendTile(layout);
    return Save(std::move(next), std::move(layout));
}

bool DeckItems::Remove(size_t index)
{
    if (index >= items_.size())
        return false;
    auto next = items_;
    next.erase(next.begin() + static_cast<std::ptrdiff_t>(index));
    auto layout = layout_;
    deck::RemoveTile(layout, 6 + index);
    return Save(std::move(next), std::move(layout));
}

bool DeckItems::Move(size_t from, size_t to)
{
    if (from >= items_.size() || to >= items_.size())
        return false;
    if (from == to)
        return true;
    auto next = items_;
    auto item = std::move(next[from]);
    next.erase(next.begin() + static_cast<std::ptrdiff_t>(from));
    next.insert(next.begin() + static_cast<std::ptrdiff_t>(to), std::move(item));
    return Save(std::move(next), layout_);
}

bool DeckItems::Launch(const DeckItem& item)
{
    if (!item.app)
        return false;
    const auto app = Resolve(item.id);
    return app && AppCatalog::Launch(*app);
}

IconImage DeckItems::Icon(const DeckItem& item, int px)
{
    if (!item.app || !g_app.catalog || px <= 0)
        return {};
    // Avoid resolving arbitrary shell paths from JSON or copying the catalog on every frame.
    if (!iconsReady_ && g_app.catalog->Loaded()) {
        for (const auto& app : g_app.catalog->Apps())
            if (Available(app))
                iconIds_.insert(app.id);
        iconsReady_ = true;
    }
    return iconIds_.contains(item.id) ? g_app.catalog->Icon(item.id, px) : IconImage{};
}

std::vector<DeckItem> DeckItems::Choices(const std::wstring& query)
{
    const auto prepared = AppCatalog::PrepareQuery(query);
    std::vector<DeckItem> result;
    for (const auto& b : kBuiltins) {
        auto item = Module(b);
        CatalogApp candidate;
        candidate.id = item.id;
        candidate.name = item.label;
        candidate.searchAliases = {b.title, b.id};
        if (AppCatalog::MatchesPrepared(candidate, prepared))
            result.push_back(std::move(item));
    }
    if (!g_app.catalog)
        return result;
    iconIds_.clear();
    iconsReady_ = g_app.catalog->Loaded();
    std::unordered_set<std::wstring> seen;
    for (const auto& app : g_app.catalog->Apps()) {
        if (!Available(app) || !seen.insert(FoldCatalogText(app.id)).second)
            continue;
        iconIds_.insert(app.id);
        if (AppCatalog::MatchesPrepared(app, prepared))
            result.push_back({app.id, app.name, true});
    }
    return result;
}

} // namespace atrium
