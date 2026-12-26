// Logical grid only. The first six indices identify the built-ins even after
// moving them. Remaining indices are in the same order as DeckItems::Items().
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace atrium::deck
{
struct Cell
{
    int x = 0, y = 0, w = 1, h = 1, page = 0;
    bool operator==(const Cell&) const = default;
};
using Grid = std::vector<Cell>;

namespace grid_detail
{
inline constexpr int columns = 4, rows = 7, fixed = 6, shortcuts = 48, limit = fixed + shortcuts;
// A non-empty page needs at least one tile. One 28-bit mask per possible page.
using Board = std::array<std::uint32_t, limit>;

// Only call after checking the cell's bounds.
inline std::uint32_t Mask(Cell c)
{
    const auto row = (1u << c.w) - 1u;
    std::uint32_t mask = 0;
    for (int y = c.y; y < c.y + c.h; ++y)
        mask |= row << (columns * y + c.x);
    return mask;
}

// For a displaced tile prefer a near vacancy on the original page. New tiles
// and page overflow always use the first free rectangle in reading order.
inline bool Fit(Board& used, Cell& c, bool displaced = false)
{
    for (int pass = displaced ? -1 : 0; pass < limit; ++pass)
    {
        const int page = pass < 0 ? c.page : pass;
        if (displaced && pass == c.page)
            continue;
        int best = columns + rows;
        Cell found = c;
        for (int y = 0; y <= rows - c.h && best; ++y)
        {
            for (int x = 0; x <= columns - c.w && best; ++x)
            {
                const int distance = pass < 0 ? std::abs(y - c.y) + std::abs(x - c.x) : 0;
                const Cell candidate{x, y, c.w, c.h, page};
                if (distance < best && !(used[page] & Mask(candidate)))
                {
                    found = candidate;
                    best = distance;
                }
            }
        }
        if (best < columns + rows)
        {
            c = found;
            used[page] |= Mask(c);
            return true;
        }
    }
    return false;
}

// Renumber only whole empty pages. Free slots within a page are intentional.
inline void CompactPages(Grid& grid)
{
    std::array<int, limit> map{};
    for (const auto& c : grid)
        map[c.page] = 1;
    int next = 0;
    for (int& page : map)
        if (page)
            page = next++;
    for (auto& c : grid)
        c.page = map[c.page];
}
} // namespace grid_detail

inline Cell ClampCell(std::size_t index, Cell desired)
{
    using namespace grid_detail;
    const bool slider = index == 4 || index == 5;
    desired.w = std::clamp(desired.w, index == 0 ? 2 : 1, slider ? 2 : columns);
    desired.h = std::clamp(desired.h, 1, index <= 1 || slider ? 3 : 2);
    desired.x = std::clamp(desired.x, 0, columns - desired.w);
    desired.y = std::clamp(desired.y, 0, rows - desired.h);
    desired.page = std::clamp(desired.page, 0, limit - 1);
    return desired;
}

inline int GridPages(const Grid& grid)
{
    int pages = 0;
    for (const auto& c : grid)
        pages = (std::max)(pages, std::clamp(c.page, -1, grid_detail::limit - 1) + 1);
    return pages;
}

inline bool ValidGrid(const Grid& grid)
{
    using namespace grid_detail;
    if (grid.size() < fixed || grid.size() > limit)
        return false;
    Board used{};
    for (std::size_t i = 0; i < grid.size(); ++i)
    {
        const auto& c = grid[i];
        if (c != ClampCell(i, c) || (used[c.page] & Mask(c)))
            return false;
        used[c.page] |= Mask(c);
    }
    const int pages = GridPages(grid);
    for (int page = 0; page < pages; ++page)
        if (!used[page])
            return false;
    return true;
}

inline Grid DefaultGrid(std::size_t itemCount)
{
    using namespace grid_detail;
    Grid grid{{0, 0, 4, 2}, {0, 2, 2, 2}, {2, 2, 2, 1}, {2, 3, 2, 1}, {0, 4, 1, 2}, {1, 4, 1, 2}};
    itemCount = (std::min)(itemCount, std::size_t{shortcuts});
    grid.reserve(fixed + itemCount);
    Board used{};
    for (const auto& c : grid)
        used[0] |= Mask(c);
    for (std::size_t i = 0; i < itemCount; ++i)
    {
        Cell c;
        if (!Fit(used, c))
            return {};
        grid.push_back(c);
    }
    return grid;
}

inline void AppendTile(Grid& grid)
{
    using namespace grid_detail;
    if (grid.size() >= limit || !ValidGrid(grid))
        return;
    Board used{};
    for (const auto& c : grid)
        used[c.page] |= Mask(c);
    Cell c;
    if (Fit(used, c))
        grid.push_back(c);
}

inline void RemoveTile(Grid& grid, std::size_t index)
{
    if (index < grid_detail::fixed || index >= grid.size() || !ValidGrid(grid))
        return;
    grid.erase(grid.begin() + static_cast<std::ptrdiff_t>(index));
    grid_detail::CompactPages(grid);
}

inline bool PlaceTile(Grid& grid, std::size_t index, Cell desired)
{
    using namespace grid_detail;
    if (index >= grid.size() || !ValidGrid(grid))
        return false;
    desired = ClampCell(index, desired);
    desired.page = (std::min)(desired.page, GridPages(grid));
    const Cell origin = grid[index];
    if (desired == origin)
        return true;

    Grid next = grid;
    next[index] = desired;
    Board used{};
    used[desired.page] = Mask(desired);
    std::vector<std::size_t> displaced;
    for (std::size_t i = 0; i < grid.size(); ++i)
    {
        if (i == index)
            continue;
        const Cell c = grid[i];
        if (c == desired && c.w == origin.w && c.h == origin.h)
        {
            // An exact same-size drop is an exchange, including across pages.
            next[i] = origin;
            grid.swap(next);
            return true;
        }
        if (c.page == desired.page && (Mask(c) & Mask(desired)))
            displaced.push_back(i);
        else
            used[c.page] |= Mask(c);
    }
    // Only relocate actual collisions. Reserve larger footprints before the
    // smaller ones so a 1x1 shortcut won't fragment a vacant large rectangle.
    std::stable_sort(displaced.begin(), displaced.end(), [&](std::size_t a, std::size_t b) {
        return grid[a].w * grid[a].h > grid[b].w * grid[b].h;
    });
    for (const auto i : displaced)
        if (!Fit(used, next[i], true))
            return false;
    CompactPages(next);
    if (!ValidGrid(next))
        return false;
    grid.swap(next);
    return true;
}
} // namespace atrium::deck
