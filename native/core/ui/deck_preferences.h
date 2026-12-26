// One versioned record, independent of shortcuts, layout and zoom.
#pragma once
#include <array>
#include <string>
#include <string_view>

namespace atrium::deck {
struct Preferences {
    enum Group : size_t { Mode, Feel, Open, Close, Count };
    static constexpr std::array<unsigned, Count> sizes{3,3,4,4};
    std::array<unsigned, Count> choice{0,1,2,1};

    bool Enabled(bool dragging) const { return choice[Mode] == 0 || (choice[Mode] == 1 && dragging); }
    unsigned OpenMs() const
    {
        constexpr unsigned ms[]{0,300,500,1000}; // zero means click only
        return ms[choice[Open]];
    }
    int CloseMs() const
    {
        constexpr int ms[]{0,500,1000,-1}; // -1 disables pointer leave, not dismissal
        return ms[choice[Close]];
    }
    bool Choose(size_t index)
    {
        const size_t group = index / 4;
        if (group >= Count || index % 4 >= sizes[group])
            return false;
        choice[group] = unsigned(index % 4);
        return true;
    }
    std::wstring Text() const
    {
        std::wstring result = L"1:";
        for (auto i : choice)
            result += wchar_t(L'0' + i);
        return result;
    }
    bool Load(std::wstring_view text)
    {
        if (text.size() != Count+2 || !text.starts_with(L"1:"))
            return false;
        Preferences parsed;
        for (size_t i=0; i<Count; ++i) {
            const auto value = unsigned(text[2+i] - L'0');
            if (value >= sizes[i])
                return false;
            parsed.choice[i] = value;
        }
        *this = parsed;
        return true;
    }
};
} // namespace atrium::deck
