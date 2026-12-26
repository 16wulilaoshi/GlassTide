#pragma once

#include "icon_image.h"
#include "ui/deck_grid.h"

#include <cstddef>
#include <string>
#include <unordered_set>
#include <vector>

namespace atrium {

struct DeckItem {
    std::wstring id;
    std::wstring label;
    bool app = false;
};

// UI-thread model. Only IDs and display labels are persisted, never launch commands.
class DeckItems {
public:
    static constexpr size_t kMax = 48;
    void Load();
    const deck::Grid& Layout() const { return layout_; }
    bool SaveLayout(deck::Grid next);
    const std::vector<DeckItem>& Items() const { return items_; }
    bool Add(const DeckItem& item);
    bool Remove(size_t index);
    bool Move(size_t from, size_t to);
    bool Launch(const DeckItem& item);
    IconImage Icon(const DeckItem& item, int px);
    std::vector<DeckItem> Choices(const std::wstring& query);
    bool Has(const DeckItem& item) const;

private:
    bool Save(std::vector<DeckItem> next, deck::Grid layout);
    deck::Grid layout_;
    std::vector<DeckItem> items_;
    std::wstring path_, original_;
    bool writable_ = false, needsBackup_ = false, existed_ = false, iconsReady_ = false;
    std::unordered_set<std::wstring> iconIds_;
};

} // namespace atrium
