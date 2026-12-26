// The length of a track in NetEase Cloud Music's play queue. The player tells Windows the track but
// no timeline; it keeps its queue, each track with its length and id, in its own files
// (%LOCALAPPDATA%\NetEase\CloudMusic\webdata\file\playingList), read again only when that changes.
#pragma once

#include "icon_image.h"
#include "shell/media_timeline.h"
#include <unknwn.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace atrium {

struct NeteaseQueuedTrack {
    std::wstring title, artists; // artists: their names joined by "/", as the player tells Windows
    int64_t lengthUs = 0;
    std::wstring id; // the player's track id
    std::wstring coverUrl; // canonical NetEase JPEG thumbnail, or empty
};

class NeteaseQueueCache {
public:
    bool NeedsRead(uint64_t writeTime, uint64_t sizeBytes) const { return writeTime != writeTime_ || sizeBytes != sizeBytes_; }
    bool Update(const std::wstring& text, uint64_t writeTime, uint64_t sizeBytes);
    int64_t FindLengthUs(const std::wstring& title, const std::wstring& artist) const;
    std::wstring FindCoverUrl(const std::wstring& title, const std::wstring& artist) const;
    const NeteaseQueuedTrack* Find(const std::wstring& title, const std::wstring& artist) const;

private:
    uint64_t writeTime_ = 0;
    uint64_t sizeBytes_ = 0;
    std::vector<NeteaseQueuedTrack> tracks_;
};

// The queued track named `title` (by `artist`, when the queue has several of that name); 0: not found.
int64_t NeteaseTrackLengthUs(const std::wstring& title, const std::wstring& artist);

// URL lookup reads only the local queue. Image lookup never waits for disk or network;
// poll it on media updates. A non-match, pending request or error returns no image.
std::wstring NeteaseCoverUrl(const std::wstring& title, const std::wstring& artist);
std::shared_ptr<const IconImage> NeteaseCoverImage(const std::wstring& title, const std::wstring& artist);

// Optional estimate used only by the inherited bar, never by deck controls.
class NeteaseTimeline {
public:
    void Fill(const std::wstring& title, const std::wstring& artist, bool playing, double nowMs, MediaTimeline& t);
    std::optional<bool> Liked(const std::wstring&, const std::wstring&) const { return std::nullopt; }
private:
    TimelineEstimate estimate_;
    std::wstring track_;
    int64_t lengthUs_ = 0;
    double lookedUpMs_ = -1e9;
};
} // namespace atrium
