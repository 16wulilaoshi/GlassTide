// The control centre's album light. No device, I/O, timers or media state.
#pragma once

#include "icon_image.h"

#include <d2d1.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace atrium::deck
{

struct AlbumPalette
{
    D2D1_COLOR_F primary{}, secondary{};
    float strength = 0.f;
};

// Sample only on artwork replacement, at most 64 x 64 points from premultiplied
// BGRA. Two distinct hue clusters keep a blue/orange cover from turning grey.
inline AlbumPalette SampleAlbum(const IconImage &image)
{
    if (image.Empty() || image.width <= 0 || image.height <= 0)
        return {};
    struct Bin
    {
        float r = 0, g = 0, b = 0, weight = 0;
        D2D1_COLOR_F Color() const { return {r / weight, g / weight, b / weight, 1.f}; }
    };
    constexpr int count = 18;
    std::array<Bin, count> bins{};
    const int dx = 1 + (image.width - 1) / 64, dy = 1 + (image.height - 1) / 64;
    float visible = 0, colour = 0, neutral = 0;
    for (int y = dy / 2; y < image.height; y += dy)
        for (int x = dx / 2; x < image.width; x += dx)
        {
            const auto *p = image.Data() + (size_t(y) * image.width + x) * 4;
            if (p[3] < 64)
                continue;
            const float a = p[3] / 255.f;
            const float r = float(p[2]) / p[3], g = float(p[1]) / p[3], b = float(p[0]) / p[3];
            visible += a;
            neutral += a * (r + g + b) / 3.f;
            const float hi = std::max({r, g, b}), chroma = hi - std::min({r, g, b});
            if (chroma < .05f)
                continue;
            const float hue = hi == r ? (g - b) / chroma : hi == g ? 2.f + (b - r) / chroma : 4.f + (r - g) / chroma;
            auto &bin = bins[int((hue + 6.f) * (count / 6.f) + .5f) % count];
            const float weight = a * chroma;
            bin.r += r * weight;
            bin.g += g * weight;
            bin.b += b * weight;
            bin.weight += weight;
            colour += weight;
        }
    if (visible == 0)
        return {};
    if (colour < .012f * visible)
    {
        // A monochrome sleeve gets a quiet silver/graphite reflection, not an
        // invented hue taken from a few JPEG speckles.
        const float g = neutral / visible;
        return {{g, g, g, 1.f}, {g, g, g, 1.f}, .38f};
    }
    int main = 0, accent = -1;
    for (int i = 1; i < count; ++i)
        if (bins[i].weight > bins[main].weight)
            main = i;
    for (int i = 0; i < count; ++i)
    {
        const int distance = std::abs(i - main);
        if (std::min(distance, count - distance) >= 3 && bins[i].weight > bins[main].weight * .14f &&
            (accent < 0 || bins[i].weight > bins[accent].weight))
            accent = i;
    }
    return {bins[main].Color(), bins[accent >= 0 ? accent : main].Color(), std::min(1.f, .55f + 1.75f * colour / visible)};
}

// The text engine samples the glass underneath this layer. Keep the light on
// the same side of that contrast decision, with less tint on mixed glass.
inline D2D1_COLOR_F AlbumLight(D2D1_COLOR_F hue, float darkInk, float opacity)
{
    darkInk = std::clamp(darkInk, 0.f, 1.f);
    const float luma = .2126f * hue.r + .7152f * hue.g + .0722f * hue.b;
    const float dark = std::min(1.f, .32f / std::max(.001f, luma));
    const float light = std::min(1.f, .30f / std::max(.001f, 1.f - luma));
    auto tone = [&](float channel) { return std::lerp(channel * dark, 1.f - (1.f - channel) * light, darkInk); };
    return {tone(hue.r), tone(hue.g), tone(hue.b), opacity * (.64f + .36f * std::abs(2.f * darkInk - 1.f))};
}

class AlbumTransition
{
  public:
    void Set(AlbumPalette next, double now)
    {
        from_ = At(now);
        to_ = next;
        start_ = now;
    }
    bool Running(double now) const { return (from_.strength > 0 || to_.strength > 0) && now < start_ + duration; }
    AlbumPalette At(double now) const
    {
        if (!Running(now))
            return to_;
        const float t = std::clamp(float((now - start_) / duration), 0.f, 1.f);
        const float f = t * t * (3.f - 2.f * t);
        const float strength = std::lerp(from_.strength, to_.strength, f);
        if (strength <= 0)
            return {};
        // Blend by visible contribution so fading to/from no art does not go through black.
        const float mix = f * to_.strength / strength;
        auto blend = [mix](D2D1_COLOR_F a, D2D1_COLOR_F b) {
            return D2D1_COLOR_F{std::lerp(a.r, b.r, mix), std::lerp(a.g, b.g, mix), std::lerp(a.b, b.b, mix), 1.f};
        };
        return {blend(from_.primary, to_.primary), blend(from_.secondary, to_.secondary), strength};
    }

  private:
    static constexpr double duration = 420.;
    double start_ = 0;
    AlbumPalette from_{}, to_{};
};

} // namespace atrium::deck
