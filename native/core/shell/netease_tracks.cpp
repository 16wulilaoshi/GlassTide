#include "shell/netease_tracks.h"

#include "log.h"
#include "shell/shell_icon.h"

#include "win32_path.h"

#include <windows.h>
#include <roapi.h>
#include <shlobj.h>
#include <wincodec.h>
#include <winhttp.h>
#include <windows.data.json.h>
#include <winstring.h>

#include <winrt/base.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <string_view>
#include <utility>
#include <vector>

namespace atrium {

namespace {

namespace Wdj = ABI::Windows::Data::Json;
using JsonVector = __FIVector_1_Windows__CData__CJson__CIJsonValue;

std::wstring TakeHString(HSTRING hs)
{
    if (!hs)
        return {};
    UINT32 len = 0;
    const wchar_t* raw = WindowsGetStringRawBuffer(hs, &len);
    std::wstring out = raw ? std::wstring(raw, len) : std::wstring{};
    WindowsDeleteString(hs);
    return out;
}

bool TryParseJsonObject(const std::wstring& text, winrt::com_ptr<Wdj::IJsonObject>& out)
{
    out = nullptr;
    if (text.empty())
        return false;
    HSTRING_HEADER clsHdr{};
    HSTRING cls = nullptr;
    const wchar_t* name = RuntimeClass_Windows_Data_Json_JsonObject;
    if (FAILED(WindowsCreateStringReference(name, static_cast<UINT32>(wcslen(name)), &clsHdr, &cls)))
        return false;
    winrt::com_ptr<Wdj::IJsonObjectStatics> statics;
    if (FAILED(RoGetActivationFactory(cls, IID_PPV_ARGS(statics.put()))) || !statics)
        return false;
    HSTRING_HEADER inHdr{};
    HSTRING inHs = nullptr;
    if (FAILED(WindowsCreateStringReference(text.c_str(), static_cast<UINT32>(text.size()), &inHdr, &inHs)))
        return false;
    boolean ok = FALSE;
    if (FAILED(statics->TryParse(inHs, out.put(), &ok)) || !ok || !out) {
        out = nullptr;
        return false;
    }
    return true;
}

bool NamedValue(Wdj::IJsonObject* obj, const wchar_t* key, winrt::com_ptr<Wdj::IJsonValue>& out)
{
    out = nullptr;
    if (!obj || !key)
        return false;
    HSTRING_HEADER hdr{};
    HSTRING hs = nullptr;
    if (FAILED(WindowsCreateStringReference(key, static_cast<UINT32>(wcslen(key)), &hdr, &hs)))
        return false;
    if (FAILED(obj->GetNamedValue(hs, out.put())) || !out) {
        out = nullptr;
        return false;
    }
    return true;
}

Wdj::JsonValueType JsonType(Wdj::IJsonValue* v)
{
    Wdj::JsonValueType t = Wdj::JsonValueType_Null;
    if (!v || FAILED(v->get_ValueType(&t)))
        return Wdj::JsonValueType_Null;
    return t;
}

bool JsonString(Wdj::IJsonValue* v, std::wstring& out)
{
    if (JsonType(v) != Wdj::JsonValueType_String)
        return false;
    HSTRING hs = nullptr;
    if (FAILED(v->GetString(&hs)))
        return false;
    out = TakeHString(hs);
    return true;
}

bool JsonNumber(Wdj::IJsonValue* v, double& out) { return JsonType(v) == Wdj::JsonValueType_Number && SUCCEEDED(v->GetNumber(&out)); }

bool JsonObjectVal(Wdj::IJsonValue* v, winrt::com_ptr<Wdj::IJsonObject>& out)
{
    out = nullptr;
    return JsonType(v) == Wdj::JsonValueType_Object && SUCCEEDED(v->GetObject(out.put())) && out != nullptr;
}

bool JsonArrayVal(Wdj::IJsonValue* v, winrt::com_ptr<JsonVector>& out)
{
    out = nullptr;
    winrt::com_ptr<Wdj::IJsonArray> arr;
    if (JsonType(v) != Wdj::JsonValueType_Array || FAILED(v->GetArray(arr.put())) || !arr)
        return false;
    out = arr.try_as<JsonVector>();
    return out != nullptr;
}

const std::wstring& PlayerRoot()
{
    static const std::wstring kRoot = [] {
        PWSTR dir = nullptr;
        std::wstring out;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &dir)) && dir)
            out = std::wstring(dir) + L"\\NetEase\\CloudMusic\\";
        CoTaskMemFree(dir);
        return out;
    }();
    return kRoot;
}

std::wstring PlayerPath(const wchar_t* within)
{
    const std::wstring& root = PlayerRoot();
    return root.empty() ? std::wstring() : root + within;
}

std::wstring QueuePath() { return PlayerPath(L"webdata\\file\\playingList"); }

std::wstring ParseJsonId(Wdj::IJsonValue* v)
{
    std::wstring s;
    if (JsonString(v, s))
        return s;
    double n = 0.0;
    if (JsonNumber(v, n) && std::isfinite(n))
        return std::to_wstring(static_cast<int64_t>(n));
    return {};
}

uint64_t WriteTime(const std::wstring& path, uint64_t* size = nullptr)
{
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (path.empty() || !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info))
        return 0;
    if (size)
        *size = (uint64_t(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
    return (uint64_t(info.ftLastWriteTime.dwHighDateTime) << 32) | info.ftLastWriteTime.dwLowDateTime;
}

// The file as text (UTF-8), up to 32 MB; empty if unreadable.
std::wstring ReadText(const std::wstring& path)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return {};
    LARGE_INTEGER size{};
    std::string bytes;
    if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart < (32LL << 20)) {
        bytes.resize(size_t(size.QuadPart));
        DWORD read = 0;
        if (!ReadFile(file, bytes.data(), DWORD(bytes.size()), &read, nullptr))
            read = 0;
        bytes.resize(read);
    }
    CloseHandle(file);
    const int n = MultiByteToWideChar(CP_UTF8, 0, bytes.data(), int(bytes.size()), nullptr, 0);
    std::wstring text(size_t(std::max(n, 0)), L'\0');
    if (n > 0)
        MultiByteToWideChar(CP_UTF8, 0, bytes.data(), int(bytes.size()), text.data(), n);
    return text;
}

// Never pass a queue URL to a general-purpose URL handler. Rebuild a single JPEG
// path from a numeric CDN shard, a URL-safe opaque key, and a decimal image ID.
std::wstring CanonicalCover(std::wstring_view url)
{
    if (url.size() > 192)
        return {};
    if (url.starts_with(L"https://"))
        url.remove_prefix(8);
    else if (url.starts_with(L"http://"))
        url.remove_prefix(7);
    else
        return {};
    auto decimal = [](std::wstring_view s, size_t limit) {
        return !s.empty() && s.size() <= limit && std::ranges::all_of(s, [](wchar_t c) { return c >= L'0' && c <= L'9'; });
    };
    const size_t dot = url.find(L'.');
    constexpr std::wstring_view suffix = L".music.126.net/";
    if (!url.starts_with(L'p') || dot == url.npos || !decimal(url.substr(1, dot - 1), 4) || !url.substr(dot).starts_with(suffix))
        return {};
    const auto shard = url.substr(1, dot - 1);
    url.remove_prefix(dot + suffix.size());
    const size_t slash = url.find(L'/');
    if (slash == url.npos || slash < 8 || slash > 96)
        return {};
    const auto key = url.substr(0, slash);
    const auto rawKey = key.substr(0, key.find(L'='));
    if (rawKey.size() < 8 || (key.size() != rawKey.size() && key.substr(rawKey.size()) != L"=" && key.substr(rawKey.size()) != L"=="))
        return {};
    for (wchar_t c : rawKey)
        if (!(c >= L'0' && c <= L'9') && !(c >= L'a' && c <= L'z') && !(c >= L'A' && c <= L'Z') && c != L'_' && c != L'-')
            return {};
    url.remove_prefix(slash + 1);
    if (const auto query = url.find(L'?'); query != url.npos) {
        auto param = url.substr(query);
        if (!param.starts_with(L"?param="))
            return {};
        param.remove_prefix(7);
        const auto y = param.find(L'y');
        if (y == param.npos || !decimal(param.substr(0, y), 4) || !decimal(param.substr(y + 1), 4))
            return {};
        url = url.substr(0, query);
    }
    if (!url.ends_with(L".jpg") || !decimal(url.substr(0, url.size() - 4), 20))
        return {};
    return L"https://p" + std::wstring(shard) + std::wstring(suffix) + std::wstring(key) + L"/" + std::wstring(url) + L"?param=180y180";
}

std::wstring AlbumCover(Wdj::IJsonObject* track)
{
    winrt::com_ptr<Wdj::IJsonValue> value;
    winrt::com_ptr<Wdj::IJsonObject> album;
    if (!NamedValue(track, L"album", value) || !JsonObjectVal(value.get(), album))
        return {};
    for (auto key : {L"picUrl", L"cover"}) {
        std::wstring raw;
        if (NamedValue(album.get(), key, value) && JsonString(value.get(), raw)) {
            auto url = CanonicalCover(raw);
            if (!url.empty())
                return url;
        }
    }
    return {};
}

NeteaseQueuedTrack ParseTrackObject(Wdj::IJsonObject* track)
{
    NeteaseQueuedTrack t;
    if (!track)
        return t;
    t.coverUrl = AlbumCover(track);
    winrt::com_ptr<Wdj::IJsonValue> val;
    if (NamedValue(track, L"name", val))
        JsonString(val.get(), t.title);
    double ms = 0.0;
    if (NamedValue(track, L"duration", val) && JsonNumber(val.get(), ms) && std::isfinite(ms) && ms > 0.0 && ms < 86400000.0)
        t.lengthUs = static_cast<int64_t>(std::llround(ms * 1000.0));
    winrt::com_ptr<JsonVector> artists;
    if (NamedValue(track, L"artists", val) && JsonArrayVal(val.get(), artists)) {
        UINT32 count = 0;
        if (SUCCEEDED(artists->get_Size(&count))) {
            for (UINT32 i = 0; i < count; ++i) {
                winrt::com_ptr<Wdj::IJsonValue> elem;
                winrt::com_ptr<Wdj::IJsonObject> obj;
                std::wstring artistName;
                if (SUCCEEDED(artists->GetAt(i, elem.put())) && JsonObjectVal(elem.get(), obj) && NamedValue(obj.get(), L"name", val) &&
                    JsonString(val.get(), artistName)) {
                    t.artists += (t.artists.empty() ? L"" : L"/") + artistName;
                }
            }
        }
    }
    return t;
}

bool ParseQueue(const std::wstring& text, std::vector<NeteaseQueuedTrack>& out)
{
    out.clear();
    winrt::com_ptr<Wdj::IJsonObject> root;
    winrt::com_ptr<Wdj::IJsonValue> listVal;
    winrt::com_ptr<JsonVector> list;
    if (!TryParseJsonObject(text, root) || !NamedValue(root.get(), L"list", listVal) || !JsonArrayVal(listVal.get(), list))
        return false;
    UINT32 count = 0;
    if (FAILED(list->get_Size(&count)))
        return false;
    for (UINT32 i = 0; i < count; ++i) {
        winrt::com_ptr<Wdj::IJsonValue> item;
        winrt::com_ptr<Wdj::IJsonObject> entry;
        winrt::com_ptr<Wdj::IJsonValue> trackVal;
        winrt::com_ptr<Wdj::IJsonObject> trackObj;
        if (FAILED(list->GetAt(i, item.put())) || !JsonObjectVal(item.get(), entry) || !NamedValue(entry.get(), L"track", trackVal) ||
            !JsonObjectVal(trackVal.get(), trackObj))
            continue;
        NeteaseQueuedTrack t = ParseTrackObject(trackObj.get());
        winrt::com_ptr<Wdj::IJsonValue> idVal;
        if (NamedValue(entry.get(), L"id", idVal))
            t.id = ParseJsonId(idVal.get());
        if (!t.title.empty())
            out.push_back(std::move(t));
    }
    return true;
}

} // namespace

bool NeteaseQueueCache::Update(const std::wstring& text, uint64_t writeTime, uint64_t sizeBytes)
{
    if (text.empty())
        return false;
    std::vector<NeteaseQueuedTrack> parsed;
    if (!ParseQueue(text, parsed))
        return false;
    tracks_ = std::move(parsed);
    writeTime_ = writeTime;
    sizeBytes_ = sizeBytes;
    return true;
}

const NeteaseQueuedTrack* NeteaseQueueCache::Find(const std::wstring& title, const std::wstring& artist) const
{
    const std::wstring wantArtist = FoldCase(artist);
    const NeteaseQueuedTrack* byName = nullptr;
    for (const NeteaseQueuedTrack& t : tracks_) {
        if (t.title != title || t.lengthUs <= 0)
            continue;
        const std::wstring has = FoldCase(t.artists);
        if (!wantArtist.empty() && !has.empty() &&
            (has == wantArtist || wantArtist.find(has) != std::wstring::npos || has.find(wantArtist) != std::wstring::npos))
            return &t;
        if (!byName)
            byName = &t;
    }
    return byName;
}

int64_t NeteaseQueueCache::FindLengthUs(const std::wstring& title, const std::wstring& artist) const
{
    const NeteaseQueuedTrack* t = Find(title, artist);
    return t ? t->lengthUs : 0;
}

// The queue, read again when its file changes.
const NeteaseQueueCache& Queue()
{
    static NeteaseQueueCache cache;
    const std::wstring path = QueuePath();
    uint64_t size = 0;
    const uint64_t writeTime = WriteTime(path, &size);
    if (writeTime && cache.NeedsRead(writeTime, size)) {
        const std::wstring text = ReadText(path);
        if (!text.empty())
            cache.Update(text, writeTime, size);
    }
    return cache;
}

int64_t NeteaseTrackLengthUs(const std::wstring& title, const std::wstring& artist) { return Queue().FindLengthUs(title, artist); }

std::wstring NeteaseQueueCache::FindCoverUrl(const std::wstring& title, const std::wstring& artist) const
{
    if (title.empty() || artist.empty())
        return {};
    const NeteaseQueuedTrack* match = nullptr;
    for (const auto& t : tracks_) {
        if (t.title != title || t.artists != artist)
            continue;
        if (match)
            return {}; // Ambiguous, even if only one entry supplies artwork.
        match = &t;
    }
    return match ? match->coverUrl : std::wstring{};
}

std::wstring NeteaseCoverUrl(const std::wstring& title, const std::wstring& artist)
{
    if (title.empty() || artist.empty())
        return {};
    // Never share the media thread's mutable duration cache or fall back to stale data.
    const auto path = QueuePath();
    uint64_t size = 0;
    const uint64_t stamp = WriteTime(path, &size);
    NeteaseQueueCache snapshot;
    if (!stamp || !snapshot.Update(ReadText(path), stamp, size) || WriteTime(path) != stamp)
        return {};
    return snapshot.FindCoverUrl(title, artist);
}

namespace {

using Cover = std::shared_ptr<const IconImage>;

Cover FetchCover(const std::wstring& url)
{
    if (url.empty() || url != CanonicalCover(url))
        return {};
    const size_t slash = url.find(L'/', 8);
    const auto host = url.substr(8, slash - 8);
    using HttpHandle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
    HttpHandle session{WinHttpOpen(L"AtriumDeck/3.3", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), WinHttpCloseHandle};
    if (!session || !WinHttpSetTimeouts(session.get(), 1500, 2000, 2000, 2000))
        return {};
    HttpHandle connection{WinHttpConnect(session.get(), host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle};
    if (!connection)
        return {};
    const wchar_t* accept[] = {L"image/jpeg", nullptr};
    HttpHandle request{WinHttpOpenRequest(connection.get(), L"GET", url.c_str() + slash, nullptr, WINHTTP_NO_REFERER, accept, WINHTTP_FLAG_SECURE),
                       WinHttpCloseHandle};
    DWORD disable = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    const auto deadline = GetTickCount64() + 8000;
    if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable)) ||
        !WinHttpSetOption(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect)) ||
        !WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr))
        return {};
    DWORD status = 0, size = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr) || status != 200)
        return {};
    wchar_t mime[64]{};
    size = sizeof(mime);
    // The CDN sometimes labels PNG thumbnails image/jpg. Check the bytes and WIC decoder too.
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_CONTENT_TYPE, nullptr, mime, &size, nullptr) ||
        (_wcsicmp(mime, L"image/jpeg") && _wcsicmp(mime, L"image/jpg") && _wcsicmp(mime, L"image/png") && _wcsicmp(mime, L"image/webp")))
        return {};
    constexpr DWORD kLimit = 512u * 1024u;
    DWORD length = 0;
    size = sizeof(length);
    const bool hasLength = WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &length, &size, nullptr) != FALSE;
    if ((hasLength && (!length || length > kLimit)) || (!hasLength && GetLastError() != ERROR_WINHTTP_HEADER_NOT_FOUND))
        return {};
    std::vector<uint8_t> bytes;
    if (hasLength)
        bytes.reserve(length);
    for (;;) {
        uint8_t block[8192];
        DWORD read = 0;
        if (GetTickCount64() >= deadline || !WinHttpReadData(request.get(), block, sizeof(block), &read) || bytes.size() + read > kLimit)
            return {};
        if (!read)
            break;
        bytes.insert(bytes.end(), block, block + read);
    }
    const bool jpeg=bytes.size()>=5 && bytes[0]==0xff && bytes[1]==0xd8 && bytes[2]==0xff;
    const bool png=bytes.size()>=8 && !memcmp(bytes.data(),"\x89PNG\r\n\x1a\n",8);
    const bool webp=bytes.size()>=12 && !memcmp(bytes.data(),"RIFF",4) && !memcmp(bytes.data()+8,"WEBP",4);

    if ((hasLength && bytes.size()!=length) || !(jpeg||png||webp))
        return {};
    winrt::com_ptr<IWICImagingFactory> wic;
    IconImage image;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.put()))) ||
        !DecodeWicSquareImage(wic.get(), bytes, 160, image))
        return {};
    return std::make_shared<const IconImage>(std::move(image));
}

// One pool job, one pending selection and one URL-keyed image. A track change
// invalidates the visible image immediately. The worker owns its state through
// completion; teardown never joins a network thread or targets a window.
struct CoverState {
    std::mutex mutex;
    std::wstring title, artist, url;
    Cover image;
    bool ready = false, busy = false;
    ULONGLONG retryAt = 0;
};
using CoverOwner = std::shared_ptr<CoverState>;

void CALLBACK ReadCover(PTP_CALLBACK_INSTANCE, void* context) noexcept
{
    std::unique_ptr<CoverOwner> owner(static_cast<CoverOwner*>(context));
    auto& state = **owner;
    const HRESULT initialized = RoInitialize(RO_INIT_MULTITHREADED);
    try {
        std::wstring title, artist;
        {
            std::lock_guard lock(state.mutex);
            title = state.title;
            artist = state.artist;
        }
        auto url = SUCCEEDED(initialized) ? NeteaseCoverUrl(title, artist) : std::wstring{};
        Cover image;
        bool current = false;
        {
            std::lock_guard lock(state.mutex);
            current = title == state.title && artist == state.artist;
            if (!url.empty() && state.url == url)
                image = state.image;
        }
        if (current && !url.empty() && !image)
            image = FetchCover(url);
        {
            std::lock_guard lock(state.mutex);
            if (title == state.title && artist == state.artist) {
                state.url = std::move(url);
                state.image = std::move(image);
                state.ready = state.image != nullptr;
                state.retryAt = state.ready ? 0 : GetTickCount64() + (state.url.empty() ? 3000 : 15000);
            } else if (image && !state.title.empty() && !state.artist.empty()) {
                // A same-album skip can finish while the old request is in flight.
                // Reuse only after the new selection independently resolves this URL.
                state.url = std::move(url);
                state.image = std::move(image);
            }
            state.busy = false;
        }
    } catch (...) {
        std::lock_guard lock(state.mutex);
        state.busy = false;
        state.retryAt = GetTickCount64() + 5000;
    }
    if (SUCCEEDED(initialized))
        RoUninitialize();
}

} // namespace

std::shared_ptr<const IconImage> NeteaseCoverImage(const std::wstring& title, const std::wstring& artist)
{
    static const auto state = std::make_shared<CoverState>();
    std::lock_guard lock(state->mutex);
    if (state->title != title || state->artist != artist) {
        state->title = title;
        state->artist = artist;
        state->ready = false;
        state->retryAt = 0;
    }
    if (title.empty() || artist.empty()) {
        state->url.clear();
        state->image.reset();
        return {};
    }
    if (state->ready)
        return state->image;
    if (!state->busy && GetTickCount64() >= state->retryAt) {
        auto owner = std::make_unique<CoverOwner>(state);
        state->busy = true;
        if (TrySubmitThreadpoolCallback(ReadCover, owner.get(), nullptr))
            (void)owner.release();
        else {
            state->busy = false;
            state->retryAt = GetTickCount64() + 3000;
        }
    }
    return {};
}

void NeteaseTimeline::Fill(const std::wstring& title, const std::wstring& artist, bool playing, double nowMs, MediaTimeline& t)
{
    const std::wstring track = title + L'\n' + artist;
    // The queue may be written a moment after the track starts: asked again while it has no length.
    if (track != track_ || (lengthUs_ == 0 && nowMs - lookedUpMs_ > 2000)) {
        lengthUs_ = NeteaseTrackLengthUs(title, artist);
        lookedUpMs_ = nowMs;
    }
    track_ = track;
    estimate_.Update(track, playing, lengthUs_, nowMs, t);
}

} // namespace atrium
