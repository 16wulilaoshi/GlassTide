// Offline regression check. No host, settings server, tray or input. Optional live catalog.
// Run with --development --data-dir "<absolute path>\deck-check-<unique suffix>".
#include "app_runtime.h"
#include "settings.h"
#include "shell/app_catalog.h"
#include "shell/shell_icon.h"
#include "ui/deck_board.h"
#include "ui/deck_droplet.h"
#include "ui/deck_preferences.h"
#include "ui/deck_grid.h"
#include "ui/deck_items.h"
#include "ui/deck_layout.h"

#include <shlobj.h>
#include <shobjidl.h>
#include <winrt/base.h>

#include <algorithm>
#include <climits>
#include <cstdio>
#include <filesystem>
#include <string_view>

namespace
{
using namespace atrium;
namespace fs = std::filesystem;

struct Failure
{
    int line;
};
#define DECK_CHECK(expr)                                                                                                                             \
    do                                                                                                                                               \
    {                                                                                                                                                \
        if (!(expr))                                                                                                                                 \
            throw Failure{__LINE__};                                                                                                                 \
    } while (false)

// Probe one fixed inbox app rather than collecting the user's shortcuts. No launch,
// actual app labels or IDs in logs, or catalog refresh/export side effects.
bool ProbeInboxIcon()
{
    const std::wstring id = L"Microsoft.WindowsCalculator_8wekyb3d8bbwe!App";
    const std::wstring path = L"shell:AppsFolder\\" + id;
    winrt::com_ptr<IShellItem> shellItem;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(shellItem.put()))))
        return false; // The inbox package is optional.
    PWSTR label = nullptr;
    if (FAILED(shellItem->GetDisplayName(SIGDN_NORMALDISPLAY, &label)) || !label)
        return false;
    CatalogApp app;
    app.id = id;
    app.name = label;
    CoTaskMemFree(label);
    DECK_CHECK(!app.name.empty() && AppCatalog::IsLaunchable(app) && AppCatalog::Matches(app, app.name));
    IconImage icon;
    return LoadShellImage(path, 32, icon) && !icon.Empty();
}

static_assert(deck::PageSize(deck::kShort) == 4 && deck::PageSize(deck::kTall) == 8);
static_assert(deck::Pages(0, 8) == 1 && deck::Pages(9, 8) == 2 && deck::Pages(48, 4) == 12);
static_assert(deck::Fraction(200, 200, 300) == 1 && deck::Fraction(250, 200, 300) == .5f && deck::Fraction(310, 200, 300) == 0);
static_assert(deck::Slot(3).bottom == deck::kShort && deck::Slot(7).bottom == deck::kTall);

void CheckLayout()
{
    for (size_t i = 0; i < 8; ++i)
    {
        const auto a = deck::Slot(i);
        DECK_CHECK(a.left >= 0 && a.right <= deck::kWidth && a.top >= deck::kGridTop && a.bottom <= deck::kTall);
        DECK_CHECK(a.left > deck::kSound.right || a.top > deck::kShort);
        for (size_t j = 0; j < i; ++j)
        {
            const auto b = deck::Slot(j);
            DECK_CHECK(a.right < b.left || a.left > b.right || a.top > b.bottom || a.bottom < b.top);
        }
    }
}

void CheckGrid()
{
    using namespace atrium::deck;
    const Grid first{{0, 0, 4, 2}, {0, 2, 2, 2}, {2, 2, 2, 1}, {2, 3, 2, 1}, {0, 4, 1, 2}, {1, 4, 1, 2},
                     {2, 4}, {3, 4}, {2, 5}, {3, 5}, {0, 6}, {1, 6}, {2, 6}, {3, 6}};
    DECK_CHECK(DefaultGrid(8) == first && !ValidGrid({}) && !ValidGrid(Grid(5)));
    auto growing = DefaultGrid(0);
    for (size_t count = 0; count <= DeckItems::kMax; ++count)
    {
        DECK_CHECK(ValidGrid(growing) && growing == DefaultGrid(count) && growing.size() == count + 6);
        DECK_CHECK(GridPages(growing) == (count <= 8 ? 1 : count <= 36 ? 2 : 3));
        AppendTile(growing);
    }
    const auto full = DefaultGrid(48);
    DECK_CHECK(growing == full && DefaultGrid(49) == full);
    DECK_CHECK((full[14] == Cell{0, 0, 1, 1, 1} && full[41] == Cell{3, 6, 1, 1, 1} && full[42] == Cell{0, 0, 1, 1, 2}));
    growing.push_back({0, 3, 1, 1, 2});
    DECK_CHECK(!ValidGrid(growing));

    const Cell huge{INT_MAX, INT_MAX, INT_MAX, INT_MAX, INT_MIN};
    DECK_CHECK((ClampCell(0, {}) == Cell{0, 0, 2, 1}));
    DECK_CHECK((ClampCell(0, huge) == Cell{0, 4, 4, 3} && ClampCell(1, huge) == Cell{0, 4, 4, 3}));
    DECK_CHECK((ClampCell(2, huge) == Cell{0, 5, 4, 2} && ClampCell(3, huge) == Cell{0, 5, 4, 2}));
    DECK_CHECK((ClampCell(4, huge) == Cell{2, 4, 2, 3} && ClampCell(5, huge) == Cell{2, 4, 2, 3}));
    DECK_CHECK((ClampCell(6, huge) == Cell{0, 5, 4, 2} && ClampCell(53, {-9, 8, -5, 0, -1}) == Cell{0, 6}));

    // Reject corrupted data, including a page gap. A failed edit is atomic.
    for (const Cell bad : Grid{{0, 0}, {-1, 4}, {4, 5}, {3, 6, 2, 1}, {2, 4, 1, 3}, {2, 4, 1, 1, -1}, {2, 4, 1, 1, 2},
                               {2, 4, 1, 1, INT_MAX}, huge})
    {
        auto invalid = first;
        invalid[6] = bad;
        const auto before = invalid;
        DECK_CHECK(!ValidGrid(invalid) && !PlaceTile(invalid, 6, first[6]));
        RemoveTile(invalid, 6);
        AppendTile(invalid);
        DECK_CHECK(before == invalid);
    }
    auto g = first;
    RemoveTile(g, 5);
    RemoveTile(g, g.size());
    DECK_CHECK(!PlaceTile(g, g.size(), {}) && g == first);
    DECK_CHECK(PlaceTile(g, 2, first[3]) && g[3] == first[2] && g[2] == first[3]);
    DECK_CHECK(PlaceTile(g, 2, first[2]) && g == first);
    RemoveTile(g, 7);
    DECK_CHECK(g[7] == first[8] && g.back() == first.back()); // No unrelated reflow.
    AppendTile(g);
    DECK_CHECK(g.back() == first[7] && ValidGrid(g));

    // Enlarging a tile on a full page moves only the covered neighbors.
    g = first;
    const Cell enlarged{2, 4, 2, 2};
    DECK_CHECK(PlaceTile(g, 6, enlarged) && g[6] == enlarged && ValidGrid(g) && GridPages(g) == 2);
    for (size_t i = 0; i < g.size(); ++i)
        if (i != 6)
            DECK_CHECK(i >= 7 && i <= 9 ? g[i].page == 1 : g[i] == first[i]);
    auto swapped = g;
    std::swap(swapped[7], swapped[13]);
    DECK_CHECK(PlaceTile(g, 7, g[13]) && g == swapped);
    DECK_CHECK(PlaceTile(g, 0, huge) && g[0] == ClampCell(0, huge) && ValidGrid(g));

    // A distant page request adds only one page. Empty intermediate and
    // trailing pages disappear without destroying intentional gaps in rows.
    g = DefaultGrid(2);
    DECK_CHECK(PlaceTile(g, 6, {3, 6, 1, 1, INT_MAX}) && g[6].page == 1);
    DECK_CHECK(PlaceTile(g, 7, {2, 5, 2, 2, 2}) && GridPages(g) == 3);
    RemoveTile(g, 6);
    DECK_CHECK((g[6] == Cell{2, 5, 2, 2, 1} && GridPages(g) == 2 && ValidGrid(g)));
    DECK_CHECK(PlaceTile(g, 6, {2, 4, 2, 2}) && GridPages(g) == 1 && ValidGrid(g));

    // Repeated drags/resizes with every supported index; no stale masks,
    // dropped items or silent resizing of the displaced tiles.
    g = full;
    for (int step = 0; step < 540; ++step)
    {
        const size_t index = static_cast<size_t>(step) % g.size();
        const Cell target{step % 7 - 1, step % 11 - 2, step % 5, (step / 3) % 4, 0};
        const auto before = g;
        DECK_CHECK(PlaceTile(g, index, target) && g[index] == ClampCell(index, target) && ValidGrid(g) && g.size() == before.size());
        for (size_t i = 0; i < g.size(); ++i)
            DECK_CHECK(i == index || (g[i].w == before[i].w && g[i].h == before[i].h));
    }
    std::puts("PASS: free grid placement, bounds, swaps, page overflow and removal");
}

void CheckHistory()
{
    using namespace atrium::deck;
    DECK_CHECK(kCancel.right < kReset.left && kResetButton.right < kUndo.left && kUndo.right == kRedo.left);
    DECK_CHECK(kRedo.right == kReset.right && kReset.right < kStatus.left && kStatus.right < kDone.left);
    DECK_CHECK(!Contains(kUndo, {kRedo.left, 21}) && Contains(kRedo, {kRedo.left, 21}));
    const Grid original = DefaultGrid(2);
    Editor editor;
    editor.draft = original;
    size_t page = 0;
    DECK_CHECK(!editor.Restore(false, page) && !editor.Restore(true, page));
    auto drag = [&](Cell target, bool resize, bool accept) {
        editor.before = editor.draft;
        editor.moving = 6;
        editor.resize = resize;
        DECK_CHECK(PlaceTile(editor.draft, 6, target));
        DECK_CHECK(!editor.Restore(false, page) && !editor.Restore(true, page));
        editor.FinishDrag(accept, page);
        DECK_CHECK(!editor.Dragging() && editor.before.empty() && ValidGrid(editor.draft));
    };
    drag({0, 0, 1, 1, 1}, false, true);
    const Grid crossed = editor.draft;
    DECK_CHECK(page == 1 && GridPages(crossed) == 2);
    drag({0, 0, 2, 2, 1}, true, true);
    const Grid resized = editor.draft;
    DECK_CHECK(resized != crossed && page == 1);
    DECK_CHECK(editor.history.Record(resized, page, original, 0));
    editor.draft = original;
    page = 0;
    editor.Animate(0, 1000);
    DECK_CHECK(editor.Restore(false, page) && page == 1 && editor.draft == resized && editor.motion.empty());
    page = 0; // Browsing elsewhere must not change the recorded endpoints.
    DECK_CHECK(editor.Restore(false, page) && page == 1 && editor.draft == crossed);
    DECK_CHECK(editor.Restore(false, page) && page == 0 && editor.draft == original && !editor.history.CanUndo());
    DECK_CHECK(editor.Restore(true, page) && page == 1 && editor.draft == crossed);
    DECK_CHECK(editor.Restore(true, page) && page == 1 && editor.draft == resized);
    DECK_CHECK(editor.Restore(true, page) && page == 0 && editor.draft == original && !editor.history.CanRedo());
    DECK_CHECK(editor.Restore(false, page));
    drag(resized[6], true, true);
    drag({2, 2, 2, 2, 1}, false, false);
    DECK_CHECK(editor.history.CanRedo() && editor.draft == resized);
    drag({2, 2, 2, 2, 1}, false, true);
    DECK_CHECK(!editor.history.CanRedo() && editor.Restore(false, page) && editor.draft == resized);
    editor = {};
    DECK_CHECK(!editor.history.CanUndo() && !editor.history.CanRedo());

    deck::History history;
    Grid state = original;
    for (size_t i = 0; i < deck::History::kLimit + 7; ++i)
    {
        auto next = state;
        DECK_CHECK(PlaceTile(next, 6, state[7]) && history.Record(state, 0, next, 0));
        state.swap(next);
    }
    for (size_t i = 0; i < deck::History::kLimit; ++i)
        DECK_CHECK(history.Restore(false, state, page) && page == 0);
    DECK_CHECK(!history.CanUndo() && history.CanRedo());
    std::puts("PASS: edit undo/redo, cross-page resize, reset, cancelled gestures, branching and bounded history");
}

void CheckBoard()
{
    using namespace atrium::deck;
    const auto single = TileRect({3, 6});
    DECK_CHECK(single.right == kWidth && single.bottom == kBoardHeight);
    DECK_CHECK(single.right - single.left == kDiameter && single.bottom - single.top == kDiameter);
    const auto media = TileRect({0, 0, 4, 2});
    DECK_CHECK(media.left == 0 && media.top == kMediaTop && media.right == kWidth);
    DECK_CHECK(TileRect({0, 2, 2, 2}).top - media.bottom == 10);
    const auto grip = Handle(single);
    DECK_CHECK(grip.left >= single.left && grip.top >= single.top && grip.right == single.right && grip.bottom == single.bottom);
    DECK_CHECK(Contains(grip, {grip.left, grip.top}) && !Contains(grip, {single.left, single.top}));
    DECK_CHECK(!Contains(grip, {grip.right, grip.top}) && !Contains(grip, {grip.left, grip.bottom}));

    // Empty board / clock presses edit without grabbing a tile; actual
    // buttons keep their short-click behavior and exclusive drag gestures.
    DECK_CHECK(LayoutHold::Eligible(-1, L"") && LayoutHold::Eligible(-1, L"deck:arrange"));
    DECK_CHECK(LayoutHold::Eligible(0, L"") && LayoutHold::Eligible(6, L"deck:run:0") && LayoutHold::Eligible(1, L"wifi"));
    for (const auto* id : {L"slider", L"bright", L"mute", L"media:seek", L"deck:resize", L"deck:prev", L"deck:next", L"deck:edit", L"battery"})
        DECK_CHECK(!LayoutHold::Eligible(0, id) && !LayoutHold::Eligible(-1, id));
    LayoutHold hold{true, -1, {50, 60}, 1000.};
    DECK_CHECK(!hold.Due(1499.) && hold.Due(1500.));
    DECK_CHECK(hold.Progress(1100.) == 0 && hold.Progress(1320.) == .5f && hold.Progress(1500.) == 1);
    DECK_CHECK(hold.Within({56, 68}, 1.f) && !hold.Within({57, 68}, 1.f));
    DECK_CHECK(hold.Within({65, 60}, 1.5f) && !hold.Within({66, 60}, 1.5f));
    hold = {};
    DECK_CHECK(!hold.Due(2000.) && !hold.Within({0, 0}, 1.f) && hold.Progress(2000.) == 0);

    const Cell start{2, 4};
    DECK_CHECK(DragTarget(6, start, .49f * kStep, -.49f * kStep, false, 0) == start);
    DECK_CHECK((DragTarget(6, start, .5f * kStep, -.5f * kStep, false, 1) == Cell{3, 3, 1, 1, 1}));
    DECK_CHECK((DragTarget(6, start, -5000, 5000, false, 0) == Cell{0, 6}));
    DECK_CHECK((DragTarget(6, start, kStep, kStep, true, 0) == Cell{2, 4, 2, 2}));
    DECK_CHECK((DragTarget(0, {0, 0, 4, 2}, -5000, -5000, true, 0) == Cell{0, 0, 2, 1}));
    Editor editor;
    DECK_CHECK(!editor.Active() && !editor.Dragging());
    editor.before = editor.draft = DefaultGrid(1);
    editor.moving = 6;
    DECK_CHECK(editor.Active() && editor.Dragging());
    editor.rise = kStep;
    DECK_CHECK(editor.Bounds(6, start).top == TileRect(start).top + kStep && editor.TargetDy() == 0);
    editor.dx = kStep;
    DECK_CHECK(editor.TargetDy() == kStep);
    editor.rise = 0;
    editor.dx = -53.25f;
    editor.dy = 17.5f;
    const auto target = DragTarget(6, start, editor.dx, editor.dy, false, 0);
    const auto origin = TileRect(start);
    const auto preview = editor.Bounds(6, target);
    DECK_CHECK(preview.left == origin.left + editor.dx && preview.top == origin.top + editor.dy);
    DECK_CHECK(preview.left != TileRect(target).left && editor.Bounds(0, editor.before[0]).left == 0);
    editor.dx = editor.dy = -5000;
    auto edge = editor.Bounds(6, target);
    DECK_CHECK(edge.left == 0 && edge.top == kMediaTop && edge.right == kDiameter);
    editor.dx = editor.dy = 5000;
    edge = editor.Bounds(6, target);
    DECK_CHECK(edge.right == kWidth && edge.bottom == kBoardHeight && edge.left == single.left);
    editor.resize = true;
    const auto maxSize = editor.Bounds(6, DragTarget(6, start, editor.dx, editor.dy, true, 0));
    DECK_CHECK(maxSize.left == 0 && maxSize.right == kWidth && maxSize.bottom == origin.bottom + kStep);
    editor.dx = editor.dy = kStep;
    const auto resized = editor.Bounds(6, {2, 4, 2, 2});
    DECK_CHECK(resized.left == origin.left && resized.top == origin.top && resized.right == kWidth && resized.bottom == origin.bottom + kStep);
    std::puts("PASS: tile bounds, resize handles, drag snapping and clipped live preview");
}

void CheckDroplet()
{
    using atrium::deck::Droplet;
    using Shapes = std::vector<ShapeDip>;
    auto tile = [](int id, float x, float y, float w, float h, float r) {
        ShapeDip out{{x,y,x+w,y+h},r};
        out.deckIndex = id;
        return out;
    };
    const Shapes row{tile(-1,0,0,42,42,21), tile(6,0,52,78,78,39), tile(7,88,52,78,78,39), tile(8,176,52,78,78,39)};
    Shapes frame;
    Droplet wet;
    double now = 0;
    auto step = [&](const Shapes& source, D2D1_POINT_2F pt, int moving=-1, bool inside=true, size_t page=0) {
        frame = source; // originals remain the D2D and hit targets
        now += 10;
        return wet.Advance(frame, pt, inside, moving, page, now);
    };
    DECK_CHECK(!step(row, {39,91}) && frame.size() == row.size());
    DECK_CHECK(!step(row, {28,47}) && wet.Blend() == 0); // toolbar excluded
    float previous = 0;
    for (int i=0; i<15; ++i) {
        step(row, {83,91});
        DECK_CHECK(wet.Blend() >= previous && wet.Blend() <= 1);
        previous = wet.Blend();
    }
    for (int i=0; i<24; ++i)
        step(row,{83,91});
    DECK_CHECK(!step(row, {83,91}) && wet.Blend() == 1 && frame.size() == row.size()-1);
    DECK_CHECK(wet.Influence(6) == 1 && wet.Influence(7) == 1 && wet.Influence(8) == 0 && wet.Influence(-1) == 0);
    DECK_CHECK(frame[1].parts.size()==2 && frame[1].rect.left==0 && frame[1].rect.right==166 &&
               frame[1].neckX==83 && frame[1].neckY==91 && frame[1].melt>20 && frame[1].neckRadius>0);
    DECK_CHECK(row[1].parts.empty() && row[2].rect.left == 88);
    for (int i=0; i<52; ++i) {
        step(row, {171,91});
        DECK_CHECK(wet.Influence(6) == 0 || wet.Influence(8) == 0); // no three-way chain
    }
    DECK_CHECK(wet.Influence(8) == 1 && wet.Influence(7) == 1 && wet.Center().x==171);
    DECK_CHECK(step(row, {171,91}, -1, false) && wet.Blend()>0 && wet.Blend()<1);
    for (int i=0; i<20; ++i)
        step(row, {}, -1, false);
    DECK_CHECK(!step(row, {}, -1, false) && wet.Blend()==0 && frame.size()==row.size());

    // Contact point travels along a long seam, it never becomes a wide band.
    const Shapes wide{tile(0,0,52,340,90,32),tile(1,0,152,340,110,32)};
    for (int i=0; i<16; ++i)
        step(wide, {62,147});
    DECK_CHECK(wet.Center().x == 62 && wet.Center().y == 147 && wet.Melt() > 20 && wet.Radius() < 100);
    DECK_CHECK(step(wide, {210,147}) && wet.Center().x>62 && wet.Center().x<210);
    for (int i=0; i<30; ++i)
        step(wide, {210,147});
    DECK_CHECK(!step(wide, {210,147}) && wet.Center().x==210);
    DECK_CHECK(!step(wide, {210,90}, -1, true, 1) && wet.Blend()==0 && frame.size()==2);

    // A held tile can approach its neighbour even when the pointer is in
    // the middle of the tile. A diagonal corner alone is not contact.
    Shapes drag{tile(7,112,52,78,78,39),tile(6,0,52,78,78,39)};
    DECK_CHECK(!step(drag,{42,90},6) && wet.Blend()==0);
    drag[1] = tile(6,20,52,78,78,39);
    for (int i=0; i<20; ++i)
        step(drag, {56,91},6);
    DECK_CHECK(frame.size()==1 && frame[0].parts.size()==2 && wet.Melt()>28 && wet.Influence(6)==1);
    drag[1]=tile(6,20,144,78,78,39);
    DECK_CHECK(!step(drag, {58,186},6) && wet.Blend()==0 && frame.size()==2);
    std::puts("PASS: two-tile neck, edge tracking, handoff, retreat, drag, page change, toolbar and diagonal exclusion");

    // Hysteresis: a fresh pair cannot span 24 DIP, but a drawn-out neck
    // has a narrow connected waist there. It should relax, not oscillate.
    const auto gap = [&](float d) { return Shapes{tile(0,0,0,78,78,39),tile(1,78+d,0,78,78,39)}; };
    const auto nearPair = gap(10);
    DECK_CHECK(!step(gap(24),{40,39},0) && wet.Blend()==0);
    for (int i=0; i<45; ++i)
        step(nearPair,{40,39},0);
    const float rest = wet.Radius();
    for (int i=1; i<=7; ++i)
        step(gap(10.f+2.f*i),{40,39},0);
    DECK_CHECK(wet.Melt()>48 && wet.Radius()<rest-4 && frame.size()==1);
    const float pulled = wet.Radius();
    step(nearPair,{40,39},0);
    DECK_CHECK(wet.Radius()<rest && wet.Radius()>pulled-4); // no teleport
    float rebound = 0;
    for (int i=0; i<45; ++i) {
        step(nearPair,{40,39},0);
        rebound = std::max(rebound,wet.Radius());
    }
    DECK_CHECK(rebound>rest && !step(nearPair,{40,39},0) && wet.Radius()==rest);
    for (int i=0; i<40; ++i)
        step(gap(30),{40,39},0);
    DECK_CHECK(!step(gap(30),{40,39},0) && wet.Blend()==0 && frame.size()==2);
    // Same contact and elapsed time at 60/120/240 Hz.
    auto response = [&](int hz, int feel) {
        Droplet d;
        for (int i=0; i<=hz/20; ++i) {
            Shapes s=nearPair;
            d.Advance(s,{83,39},true,-1,0,i*1000./hz,feel);
        }
        return d.Melt();
    };
    DECK_CHECK(std::abs(response(60,1)-response(120,1))<.01f && std::abs(response(60,1)-response(240,1))<.01f);
    DECK_CHECK(response(60,0)>response(60,1) && response(60,1)>response(60,2));
    std::puts("PASS: physical stretch, hysteresis, rebound, pinch-off, viscosity and 60/120/240 Hz");
}

void CheckPreferences()
{
    using atrium::deck::Preferences;
    Preferences p;
    DECK_CHECK(p.Text()==L"1:0121" && p.OpenMs()==500 && p.CloseMs()==500 && p.Enabled(false));
    DECK_CHECK(p.Choose(1) && !p.Enabled(false) && p.Enabled(true));
    DECK_CHECK(p.Choose(2) && !p.Enabled(true) && !p.Choose(3) && !p.Choose(16));
    for (size_t i=0; i<16; ++i) {
        if (!p.Choose(i))
            continue;
        Preferences q;
        DECK_CHECK(q.Load(p.Text()) && q.choice==p.choice);
    }
    DECK_CHECK(p.Load(L"1:1203") && p.OpenMs()==0 && p.CloseMs()==-1);
    for (auto bad : {L"", L"1:", L"2:0000", L"1:0300", L"1:0004", L"1:0000 ", L"1:00/0"})
        DECK_CHECK(!p.Load(bad) && p.Text()==L"1:1203");
    std::puts("PASS: defaults, independent switches, round-trip and malformed preferences");
}
void CheckTileMotion()
{
    using namespace atrium::deck;
    Editor board;
    board.draft = DefaultGrid(2);
    DECK_CHECK(!board.Animate(0, 1000));
    const Rect a = board.Frame(6), b = board.Frame(7);
    DECK_CHECK(a.left < b.left);
    board.before = board.draft;
    board.grabbed = a;
    board.moving = 6;
    board.dx = 65;
    DECK_CHECK(PlaceTile(board.draft, 6, board.before[7]));
    // A long idle gap must not skip the transition. The dragged tile alone
    // follows the pointer directly while its neighbour slides out of the way.
    DECK_CHECK(board.Animate(0, 3000));
    DECK_CHECK(board.Frame(6).left == a.left + 65 && board.Frame(7).left == b.left);
    DECK_CHECK(board.Animate(0, 3032));
    const float mid = board.Frame(7).left, speed = board.motion[7].velocity.left;
    DECK_CHECK(a.left < mid && mid < b.left && speed < 0);
    board.draft = board.before;
    board.dx = 24;
    DECK_CHECK(board.Animate(0, 3032));
    DECK_CHECK(std::abs(board.Frame(7).left - mid) < .001f && board.motion[7].velocity.left == speed);

    board.moving = -1;
    DECK_CHECK(board.Animate(0, 3032) && board.Foreground() == 6);
    DECK_CHECK(board.Animate(0, 3072));
    const Rect returning = board.Frame(6);
    DECK_CHECK(returning.left > a.left && returning.left < a.left + 24);
    board.grabbed = returning;
    board.moving = 6;
    board.dx = 0;
    board.Animate(0, 3080);
    DECK_CHECK(board.Frame(6).left == returning.left && board.GrabDelta().x == 0);
    board.moving = -1;
    DECK_CHECK(board.Animate(0, 3080));
    DECK_CHECK(!board.Animate(0, 3500) && !board.Animate(0, 3516));
    DECK_CHECK(board.Frame(6).left == a.left && board.Frame(7).left == b.left && board.Foreground() < 0);
    DECK_CHECK(board.before == board.draft);

    board.grabbed = a;
    board.moving = 6;
    board.resize = true;
    board.dx = board.dy = 56;
    DECK_CHECK(PlaceTile(board.draft, 6, {2, 4, 2, 2}));
    board.Animate(0, 3550);
    const Rect preview = board.Frame(6);
    DECK_CHECK(preview.right == a.right + 56 && preview.bottom == a.bottom + 56);
    DECK_CHECK(TileRadius(preview) > 32 && TileRadius(preview) < kDiameter / 2);
    board.moving = -1;
    DECK_CHECK(board.Animate(0, 3550) && board.Animate(0, 3590));
    DECK_CHECK(board.Frame(6).right > preview.right && board.Frame(6).right < kWidth);
    DECK_CHECK(!board.Animate(0, 4000) && board.Frame(6).right == kWidth);
    DECK_CHECK(PlaceTile(board.draft, 6, {0, 0, 2, 2, 1}));
    DECK_CHECK(!board.Animate(1, 4016) && board.Frame(6).left == 0 && !board.motion[7].visible);
    std::puts("PASS: tile reflow, continuous reversal, drop snapping, re-grab, resize, paging and idle");
}

void CheckSavedLayout(DeckItems& model, const std::wstring& path)
{
    using namespace atrium::deck;
    auto edited = model.Layout();
    DECK_CHECK(ValidGrid(edited) && edited.size() == 6 + model.Items().size());
    DECK_CHECK(PlaceTile(edited, 4, edited[5]) && PlaceTile(edited, 0, {1, 0, 3, 2}));
    DECK_CHECK(PlaceTile(edited, 6, {2, 5, 2, 2, 1}) && model.SaveLayout(edited));
    const auto saved = ReadTextFile(path);
    DeckItems restored;
    restored.Load();
    DECK_CHECK(!saved.empty() && model.Layout() == edited && restored.Layout() == edited);
    auto invalid = edited;
    invalid[5] = invalid[4];
    DECK_CHECK(!model.SaveLayout(invalid) && !model.SaveLayout(DefaultGrid(3)));
    DECK_CHECK(model.Layout() == edited && ReadTextFile(path) == saved);
}

// Explicit opt-in. Use the same asynchronous Windows catalog as the panel; never launch.
// No user app names or paths are dumped. Only add the fixed Windows Calculator in this test profile.
void CheckCatalog()
{
    wchar_t enabled[4]{};
    if (GetEnvironmentVariableW(L"ATRIUM_DECK_CHECK_CATALOG", enabled, 4) != 1 || enabled[0] != L'1')
        return;
    DECK_CHECK(!g_app.catalog);
    struct Reset
    {
        ~Reset() { g_app.catalog.reset(); }
    } reset;
    g_app.catalog = std::make_unique<AppCatalog>(nullptr, WM_APP + 43);
    for (int i = 0; i < 240 && !g_app.catalog->Loaded(); ++i)
        Sleep(50);
    DECK_CHECK(g_app.catalog->Loaded());
    DeckItems deck;
    deck.Load();
    const auto all = deck.Choices(L"");
    const auto count = std::ranges::count_if(all, [](const auto &item) { return item.app; });
    DECK_CHECK(count > 0);
    std::printf("PASS: catalog, %lld launchable entries\n", static_cast<long long>(count));
    const auto it =
        std::ranges::find_if(all, [](const auto &item) { return item.app && item.id == L"Microsoft.WindowsCalculator_8wekyb3d8bbwe!App"; });
    if (it == all.end())
    {
        std::puts("SKIP: optional Calculator missing from Windows catalog");
        return;
    }
    DECK_CHECK(std::ranges::any_of(deck.Choices(it->label), [&](const auto &item) { return item.app && item.id == it->id; }));
    DECK_CHECK(deck.Add(*it) && !deck.Add(*it) && deck.Move(4, 0));
    DeckItems other;
    other.Load();
    DECK_CHECK(other.Has(*it) && other.Items().size() == 5 && other.Items().front().id == it->id);
    DECK_CHECK(other.Remove(0));
    deck.Load();
    DECK_CHECK(deck.Items().size() == 4 && !deck.Has(*it));
    std::puts("PASS: live Windows app search, add, dedup, move, reload, remove");
}

void Check(const fs::path &dir)
{
    DECK_CHECK(g_app.host == nullptr && !g_app.catalog && !g_app.tray && !g_app.server);
    const auto path = (dir / L"deck-items.json").wstring();
    DeckItems deck;
    deck.Load();
    // A prior opt-in catalog pass may already have restored the four defaults here.
    DECK_CHECK(deck.Items().size() == 4 && deck.Items()[0].id == L"calculator" && deck.Items()[1].id == L"settings" &&
               deck.Items()[2].id == L"screenshot" && deck.Items()[3].id == L"darkmode");
    const auto choices = deck.Choices(L"");
    DECK_CHECK(choices.size() == 10 && std::ranges::none_of(choices, [](const DeckItem &item) { return item.app; }));
    const auto found = deck.Choices(L"CALCULATOR");
    DECK_CHECK(found.size() == 1 && found.front().id == L"calculator");
    CatalogApp sample;
    sample.name = L"微信";
    sample.id = L"deck-test-only";
    DECK_CHECK(AppCatalog::Matches(sample, L"wx") && AppCatalog::Matches(sample, L"微信"));

    const DeckItem extra{L"record", L"ignored", false};
    const DeckItem fake{L"deck-test-unavailable-30e26488", L"测试应用", true};
    DECK_CHECK(!deck.Add(fake) && !deck.Launch(fake) && deck.Icon(fake, 32).Empty());
    DECK_CHECK(!deck.Add({L"not-a-module", L"", false}) && !deck.Launch(extra));
    CheckSavedLayout(deck, path);
    auto expected = deck.Layout();
    deck::AppendTile(expected);
    DECK_CHECK(deck.Add(extra) && deck.Has(extra) && !deck.Add(extra));
    DECK_CHECK(deck.Layout() == expected);
    DECK_CHECK(deck.Items().size() == 5 && deck.Items().back().label != L"ignored");
    DECK_CHECK(deck.Move(4, 0) && deck.Items().front().id == extra.id);
    DECK_CHECK(deck.Move(0, 2) && deck.Items()[2].id == extra.id && deck.Move(2, 2));
    DECK_CHECK(!deck.Remove(5) && !deck.Move(5, 0) && !deck.Move(0, 5));
    DeckItems other;
    other.Load();
    DECK_CHECK(other.Items().size() == 5 && other.Items()[2].id == extra.id);
    DECK_CHECK(other.Layout() == expected && deck.Layout() == expected);
    DECK_CHECK(deck.Remove(2) && !deck.Has(extra));
    deck::RemoveTile(expected, 6 + 2);
    DECK_CHECK(deck.Layout() == expected);
    const auto saved = ReadTextFile(path);
    DECK_CHECK(!other.SaveLayout(deck::DefaultGrid(5)) && !other.Remove(0) && other.Items().size() == 5 && ReadTextFile(path) == saved);
    other.Load();
    DECK_CHECK(other.Layout() == expected);

    // A reader denies replace/delete: the atomic write must fail without a UI mutation.
    {
        winrt::handle lock{CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)};
        DECK_CHECK(lock.get() != INVALID_HANDLE_VALUE && lock.get() != nullptr);
        DECK_CHECK(!deck.SaveLayout(deck::DefaultGrid(4)) && deck.Layout() == expected);
        DECK_CHECK(!deck.Add(extra) && !deck.Has(extra));
    }
    DECK_CHECK(ReadTextFile(path) == saved);
    while (!deck.Items().empty())
        DECK_CHECK(deck.Remove(0));
    other.Load();
    DECK_CHECK(other.Items().empty());
    expected.resize(6);
    DECK_CHECK(other.Layout() == expected && deck.Layout() == expected);

    // An invalid optional layout cannot discard valid shortcuts or cause
    // an automatic write to the user's original document.
    const std::wstring overlap =
        LR"({"version":1,"items":[{"id":"settings","app":false}],"layout":[[0,0,4,2,0],[0,2,2,2,0],[2,2,2,1,0],[2,3,2,1,0],[0,4,1,2,0],[1,4,1,2,0],[1,4,1,1,0]]})";
    DECK_CHECK(WriteTextFile(path, overlap));
    deck.Load();
    DECK_CHECK(deck.Items().size() == 1 && deck.Items().front().id == L"settings" && deck.Layout() == deck::DefaultGrid(1));
    DECK_CHECK(ReadTextFile(path) == overlap);

    const std::wstring dedup =
        LR"({"version":1,"items":[{"id":"settings","app":false},{"id":"settings","app":false},{"id":"deck-test-unavailable-30e26488","app":true,"label":"测试应用"}]})";
    DECK_CHECK(WriteTextFile(path, dedup));
    deck.Load();
    DECK_CHECK(deck.Items().size() == 2 && deck.Has(fake) && deck.Items()[1].label == fake.label);
    DECK_CHECK(deck.Layout() == deck::DefaultGrid(2)); // Older v1 file without layout.
    DECK_CHECK(!deck.Launch(deck.Items()[1]) && deck.Icon(deck.Items()[1], 32).Empty());
    DECK_CHECK(deck.Move(1, 0));
    other.Load();
    DECK_CHECK(other.Items().size() == 2 && other.Items().front().label == fake.label);

    const std::wstring future = LR"({"version":2,"items":[]})";
    DECK_CHECK(WriteTextFile(path, future));
    deck.Load();
    DECK_CHECK(!deck.Add(extra) && ReadTextFile(path) == future);
    const std::wstring broken = LR"({"version":1,"items":[)";
    DECK_CHECK(WriteTextFile(path, broken));
    deck.Load();
    DECK_CHECK(deck.Items().size() == 4 && ReadTextFile(path) == broken);
    DECK_CHECK(deck.Add(extra));
    bool preserved = false;
    for (const auto &file : fs::directory_iterator(dir))
        if (file.path().filename().wstring().starts_with(L"deck-items.corrupt.") && ReadTextFile(file.path().wstring()) == broken)
            preserved = true;
    DECK_CHECK(preserved);
    other.Load();
    DECK_CHECK(other.Has(extra) && other.Items().size() == 5);

    std::wstring full = LR"({"version":1,"items":[)";
    for (size_t i = 0; i < DeckItems::kMax; ++i)
    {
        if (i)
            full += L",";
        full += LR"({"id":"fixture-)" + std::to_wstring(i) + LR"(","app":true,"label":"测试"})";
    }
    full += L"]}";
    DECK_CHECK(WriteTextFile(path, full));
    deck.Load();
    DECK_CHECK(deck.Items().size() == DeckItems::kMax && !deck.Add(extra) && ReadTextFile(path) == full);
    DECK_CHECK(deck.Layout() == deck::DefaultGrid(DeckItems::kMax) && deck::ValidGrid(deck.Layout()));
    std::puts("PASS: grid save, reload, legacy fallback, add/remove, locking and rejected writes");
}
} // namespace

int wmain(int argc, wchar_t **argv)
{
    try
    {
        if (argc != 4 || std::wstring_view(argv[1]) != L"--development" || std::wstring_view(argv[2]) != L"--data-dir")
            return 2;
        const fs::path dir = fs::path(argv[3]).lexically_normal();
        if (!dir.is_absolute() || !dir.filename().wstring().starts_with(L"deck-check-") || dir.root_name().wstring().starts_with(L"\\\\") ||
            !CreateDirectoryW(dir.c_str(), nullptr))
            return 2; // Never re-use, clear or overwrite an existing directory.
        DECK_CHECK(atrium::IsDevelopmentBuild() && fs::path(atrium::DataDirectory()) == dir);
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        CheckLayout();
        CheckGrid();
        CheckHistory();
        CheckBoard();
        CheckTileMotion();
        CheckDroplet();
        CheckPreferences();
        CheckCatalog();
        Check(dir);
        const bool icon = ProbeInboxIcon();
        winrt::uninit_apartment();
        std::printf("PASS: deck storage, limits, search, rejection, rollback, corrupt backup; optional inbox icon: %s\n", icon ? "PASS" : "SKIP");
        return 0;
    }
    catch (const Failure &failure)
    {
        std::fprintf(stderr, "FAIL: deck check line %d\n", failure.line);
    }
    catch (...)
    {
        std::fputs("FAIL: deck check exception\n", stderr);
    }
    return 1;
}
