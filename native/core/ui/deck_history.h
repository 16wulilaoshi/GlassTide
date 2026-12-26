// Draft history belongs to a single editing session. Record both endpoints
// because a swap can move multiple tiles, compact pages and change the page
// being viewed. A later manual page turn is not itself an edit.
#pragma once

#include "ui/deck_grid.h"
#include <cstddef>
#include <vector>

namespace atrium::deck
{
class History
{
public:
    static constexpr std::size_t kLimit = 32;

    bool CanUndo() const { return cursor_ > 0; }
    bool CanRedo() const { return cursor_ < edits_.size(); }

    bool Record(const Grid& before, std::size_t source, const Grid& after, std::size_t destination)
    {
        if (before == after || before.size() != after.size() || !ValidGrid(before) || !ValidGrid(after) ||
            source >= std::size_t(GridPages(before)) || destination >= std::size_t(GridPages(after)))
            return false;

        // Do not discard a redo branch for a click, a failed placement or a
        // drag that returned to its starting position.
        edits_.resize(cursor_);
        if (edits_.size() == kLimit)
            edits_.erase(edits_.begin());
        edits_.push_back({{before, source}, {after, destination}});
        cursor_ = edits_.size();
        return true;
    }

    bool Restore(bool redo, Grid& draft, std::size_t& page)
    {
        if (redo ? !CanRedo() : !CanUndo())
            return false;
        const auto& edit = edits_[redo ? cursor_ : cursor_ - 1];
        const auto& from = redo ? edit.before : edit.after;
        const auto& to = redo ? edit.after : edit.before;
        if (draft != from.grid)
            return false;
        draft = to.grid;
        page = to.page;
        cursor_ = redo ? cursor_ + 1 : cursor_ - 1;
        return true;
    }

private:
    struct State
    {
        Grid grid;
        std::size_t page = 0;
    };
    struct Edit
    {
        State before, after;
    };
    std::vector<Edit> edits_;
    std::size_t cursor_ = 0;
};
} // namespace atrium::deck
