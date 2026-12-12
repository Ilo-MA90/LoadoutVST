#pragma once
#include <juce_graphics/juce_graphics.h>
#include <cmath>
#include <map>
#include "Cores.h"

// Procedural, weathered gemstone spheres - one stone per core family.
// Each is rendered once per pixel (sphere normal -> 3D noise -> mineral pattern
// -> soft, scuffed lighting) and cached as an image.
namespace loadout::gems
{
struct V3 { float x, y, z; };

inline float hash3 (int x, int y, int z)
{
    unsigned h = (unsigned) x * 374761393u + (unsigned) y * 668265263u + (unsigned) z * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float) ((h ^ (h >> 16)) & 0xffffff) / (float) 0xffffff;
}

inline float smooth (float t) { return t * t * (3.0f - 2.0f * t); }
inline float lerp (float a, float b, float t) { return a + (b - a) * t; }

inline float noise (V3 p)
{
    const int xi = (int) std::floor (p.x), yi = (int) std::floor (p.y), zi = (int) std::floor (p.z);
    const float xf = smooth (p.x - (float) xi), yf = smooth (p.y - (float) yi), zf = smooth (p.z - (float) zi);
    auto h = [&] (int a, int b, int c) { return hash3 (xi + a, yi + b, zi + c); };
    return lerp (lerp (lerp (h (0,0,0), h (1,0,0), xf), lerp (h (0,1,0), h (1,1,0), xf), yf),
                 lerp (lerp (h (0,0,1), h (1,0,1), xf), lerp (h (0,1,1), h (1,1,1), xf), yf), zf);
}

inline float fbm (V3 p, int octaves = 5)
{
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int i = 0; i < octaves; ++i)
    {
        sum += amp * noise (p);
        norm += amp;
        p = { p.x * 2.03f + 17.1f, p.y * 2.03f + 3.7f, p.z * 2.03f + 9.2f };
        amp *= 0.5f;
    }
    return sum / norm;
}

// Distance to nearest / second-nearest cell point: crystal facets.
inline void worley (V3 p, float& f1, float& f2, float& cellId)
{
    const int xi = (int) std::floor (p.x), yi = (int) std::floor (p.y), zi = (int) std::floor (p.z);
    f1 = f2 = 9.0f; cellId = 0.0f;
    for (int a = -1; a <= 1; ++a)
        for (int b = -1; b <= 1; ++b)
            for (int c = -1; c <= 1; ++c)
            {
                const int cx = xi + a, cy = yi + b, cz = zi + c;
                const float px = (float) cx + hash3 (cx, cy, cz);
                const float py = (float) cy + hash3 (cx + 31, cy, cz);
                const float pz = (float) cz + hash3 (cx, cy + 57, cz);
                const float d = std::sqrt ((px - p.x) * (px - p.x) + (py - p.y) * (py - p.y) + (pz - p.z) * (pz - p.z));
                if (d < f1) { f2 = f1; f1 = d; cellId = hash3 (cx, cy, cz + 11); }
                else if (d < f2) f2 = d;
            }
}

struct RGB { float r, g, b; };
inline RGB mix (RGB a, RGB b, float t) { return { lerp (a.r, b.r, t), lerp (a.g, b.g, t), lerp (a.b, b.b, t) }; }
inline RGB mul (RGB a, float s) { return { a.r * s, a.g * s, a.b * s }; }
inline RGB add (RGB a, RGB b) { return { a.r + b.r, a.g + b.g, a.b + b.b }; }
inline RGB rgb (juce::uint32 c) { return { ((c >> 16) & 255) / 255.0f, ((c >> 8) & 255) / 255.0f, (c & 255) / 255.0f }; }

// The colour of light glowing from inside each stone
inline RGB stoneLight (int type)
{
    switch (type)
    {
        case Ember:  return rgb (0xff8a4a);
        case Chrono: return rgb (0xffd36a);
        case Abyss:  return rgb (0x7ff5e0);
        case Veil:   return rgb (0xffb8cf);
        case Tide:   return rgb (0xa9c4ff);
        case Flux:   return rgb (0xd6a8ff);
        case Aura:   return rgb (0xb4ecff);
        case Ruin:   return rgb (0x9a8fc8);
        case Fury:   return rgb (0xe04848);
        case Prism:  return rgb (0xfff0ff);
        case Swarm:  return rgb (0x60e0e0);
        case Shard:  return rgb (0xffb0e8);
        case Mist:   return rgb (0xb0f0c8);
        case Bell:   return rgb (0xe4ff8a);
        case Ring:   return rgb (0xfff0b8);
        case Anchor: return rgb (0xe8e4dc);
        case Fate:   return rgb (0xffe090);
        case Possess:  return rgb (0xff5070);
        case Mirror: return rgb (0xffffff);
        case Frost:     return rgb (0xe8f6ff);
        case Transform: return rgb (0xffc860);
        case Growth:    return rgb (0x60e0a0);
        case Recall:    return rgb (0xe0d0b8);
        case Lens:      return rgb (0xfff0a0);
        case Teleport:  return rgb (0x9a8cff);
        case Morph:     return rgb (0x80f0d0);
        case Sense:     return rgb (0xfff8ee);
        default:     return rgb (0xffffff);
    }
}

inline juce::Image render (int type, int size)
{
    juce::Image img (juce::Image::ARGB, size, size, true);
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);

    const float seed = (float) type * 7.31f;
    const V3 L { -0.45f, -0.6f, 0.66f };          // key light, upper left
    const float half = (float) size * 0.5f;

    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
        {
            const float nx = ((float) x + 0.5f - half) / (half - 1.0f);
            const float ny = ((float) y + 0.5f - half) / (half - 1.0f);
            const float r2 = nx * nx + ny * ny;
            if (r2 > 1.0f + 2.0f / half) continue;

            const float edgeAlpha = juce::jlimit (0.0f, 1.0f, (1.0f - std::sqrt (r2)) * half + 0.5f);
            const float nz = std::sqrt (juce::jmax (0.0f, 1.0f - r2));
            const V3 p { nx * 1.6f + seed, ny * 1.6f + seed * 0.7f, nz * 1.6f + seed * 1.3f };

            const float f = fbm (p);
            RGB c {};

            switch (type)
            {
                case Ember: // banded carnelian
                {
                    const float band = 0.5f + 0.5f * std::sin (f * 16.0f + ny * 4.0f + nx * 1.5f);
                    c = mix (rgb (0x5e1408), rgb (0xd8562a), band);
                    c = mix (c, rgb (0xf0b48a), std::pow (band, 8.0f) * 0.5f);
                    break;
                }
                case Chrono: // amber with trapped inclusions
                {
                    c = mix (rgb (0x7a3c06), rgb (0xf2b13c), std::pow (f, 1.4f) * 1.3f);
                    const float inc = noise ({ p.x * 9.0f, p.y * 9.0f, p.z * 9.0f });
                    if (inc > 0.86f) c = mix (c, rgb (0x5a2a04), (inc - 0.86f) * 5.0f);
                    const float cloud = fbm ({ p.x * 3.0f + 5.0f, p.y * 3.0f, p.z * 3.0f });
                    c = mix (c, rgb (0xffd98a), juce::jmax (0.0f, cloud - 0.55f) * 1.2f);
                    break;
                }
                case Abyss: // turquoise with a dark spiderweb matrix
                {
                    c = mix (rgb (0x1e7f78), rgb (0x6fd6c4), f);
                    const float n = noise ({ p.x * 3.5f, p.y * 3.5f, p.z * 3.5f });
                    const float ridge = 1.0f - std::abs (n * 2.0f - 1.0f);
                    const float vein = std::pow (ridge, 14.0f);
                    c = mix (c, rgb (0x2a1f16), juce::jlimit (0.0f, 1.0f, vein * 1.6f));
                    break;
                }
                case Veil: // rose quartz: milky pink with soft cloud and hairline fractures
                {
                    c = mix (rgb (0xb4587a), rgb (0xf4bccd), f);
                    const float cloud = fbm ({ p.x * 2.5f + 3.0f, p.y * 2.5f, p.z * 2.5f });
                    c = mix (c, rgb (0xfbe4ec), juce::jmax (0.0f, cloud - 0.5f) * 1.3f);
                    const float n = noise ({ p.x * 2.2f + 9.0f, p.y * 2.2f, p.z * 2.2f });
                    const float crack = std::pow (1.0f - std::abs (n * 2.0f - 1.0f), 30.0f);
                    c = mix (c, rgb (0xfff2f6), crack * 0.45f);
                    break;
                }
                case Flux: // amethyst: faceted crystal clusters
                {
                    float f1, f2, id;
                    worley ({ p.x * 2.6f, p.y * 2.6f, p.z * 2.6f }, f1, f2, id);
                    const float edge = juce::jlimit (0.0f, 1.0f, (f2 - f1) * 4.0f);
                    c = mix (rgb (0x3a1660), rgb (0xb07ae8), 0.25f + 0.6f * id);
                    c = mix (c, rgb (0xd9c2f2), (1.0f - edge) * 0.45f);   // soft pale facet boundaries
                    c = mix (c, rgb (0x2a1040), (1.0f - f) * 0.4f);
                    break;
                }
                case Aura: // aquamarine: clear sea-blue with fine growth lines
                {
                    c = mix (rgb (0x3f8fb8), rgb (0xc4ecf9), std::pow (f, 0.9f));
                    const float lines = 0.5f + 0.5f * std::sin (ny * 34.0f + nx * 6.0f + f * 7.0f);
                    c = mix (c, rgb (0xe8f9ff), std::pow (lines, 14.0f) * 0.3f);
                    const float deep = fbm ({ p.x * 1.4f + 21.0f, p.y * 1.4f, p.z * 1.4f });
                    c = mix (c, rgb (0x2a6f96), juce::jmax (0.0f, 0.45f - deep) * 0.9f);
                    break;
                }
                case Tide: // moonstone: milky body with a blue shimmer
                {
                    c = mix (rgb (0x9aa0a8), rgb (0xe6e4dc), f);
                    const V3 L2 { 0.35f, -0.25f, 0.9f };
                    const float sheen = std::pow (juce::jmax (0.0f, nx * L2.x + ny * L2.y + nz * L2.z), 4.0f);
                    const float flow = fbm ({ p.x * 1.5f + 2.0f, p.y * 4.0f, p.z * 1.5f });
                    c = add (c, mul (rgb (0x6f9cff), sheen * flow * 0.9f));
                    break;
                }
                case Ruin: // obsidian: glossy black glass with a faint rainbow sheen
                {
                    c = mix (rgb (0x0e0c14), rgb (0x2a2535), f);
                    const float ripple = 0.5f + 0.5f * std::sin (f * 22.0f + ny * 6.0f);
                    c = add (c, mul (rgb (0x3a3450), std::pow (ripple, 6.0f) * 0.5f));
                    const float hue = std::fmod (0.6f + nx * 0.25f + ny * 0.2f + f * 0.3f, 1.0f);
                    const auto sheen = juce::Colour::fromHSV (hue, 0.6f, 1.0f, 1.0f);
                    c = add (c, mul ({ sheen.getFloatRed(), sheen.getFloatGreen(), sheen.getFloatBlue() }, std::pow (1.0f - nz, 2.0f) * 0.22f));
                    break;
                }
                case Fury: // bloodstone: dark green flecked with red
                {
                    c = mix (rgb (0x0f3020), rgb (0x2f6a48), f);
                    const float fleck = noise ({ p.x * 11.0f, p.y * 11.0f, p.z * 11.0f });
                    if (fleck > 0.74f) c = mix (c, rgb (0xb42222), juce::jmin (1.0f, (fleck - 0.74f) * 6.0f));
                    break;
                }
                case Prism: // opal: milky and translucent, with small soft flashes of colour
                {
                    c = mix (rgb (0xc9d3e2), rgb (0xf4f3f8), f);
                    const float mask = juce::jmax (0.0f, fbm ({ p.x * 2.6f + 11.0f, p.y * 2.6f, p.z * 2.6f }) - 0.5f) * 3.6f;
                    const float hue = std::fmod (fbm ({ p.x * 1.6f, p.y * 1.6f + 3.0f, p.z * 1.6f }) * 1.6f + nx * 0.15f, 1.0f);
                    const auto fire = juce::Colour::fromHSV (hue, 0.62f, 1.0f, 1.0f);
                    c = mix (c, { fire.getFloatRed(), fire.getFloatGreen(), fire.getFloatBlue() }, juce::jlimit (0.0f, 0.7f, mask));
                    break;
                }
                case Swarm: // labradorite: grey stone with a blue-green flash
                {
                    c = mix (rgb (0x262b33), rgb (0x4a5058), f);
                    const float flash = std::pow (juce::jmax (0.0f, std::sin (f * 9.0f + nx * 3.0f - ny * 2.0f)), 3.0f);
                    c = mix (c, mix (rgb (0x2f8ee0), rgb (0x3fe0b0), 0.5f + 0.5f * std::sin (f * 5.0f)), flash * 0.75f);
                    break;
                }
                case Shard: // bismuth, polished: dark metal under a thin-film rainbow that shifts with the angle
                {
                    const float flow = fbm ({ p.x * 0.9f + 5.0f, p.y * 0.9f, p.z * 0.9f });
                    const float film = flow * 1.8f + (1.0f - nz) * 1.4f;          // thickness changes towards the edges
                    const float hue = std::fmod (film, 1.0f);
                    const auto iri = juce::Colour::fromHSV (hue, 0.36f, 0.85f, 1.0f);
                    c = mix (rgb (0x3c3e48), { iri.getFloatRed(), iri.getFloatGreen(), iri.getFloatBlue() }, 0.55f);
                    break;
                }
                case Mist: // fluorite: banded violet and green, clear in the middle
                {
                    const float band = 0.5f + 0.5f * std::sin (ny * 10.0f + f * 4.0f);
                    c = mix (rgb (0x6a44a8), rgb (0x48b088), band);
                    c = mix (c, rgb (0xe8f2ee), juce::jmax (0.0f, nz - 0.75f) * 1.5f);
                    break;
                }
                case Bell: // peridot: clear olive-green with a bright heart and a few tiny inclusions
                {
                    c = mix (rgb (0x3e5a08), rgb (0xb4d448), std::pow (nz, 1.2f) * (0.75f + 0.35f * f));
                    const float pad = noise ({ p.x * 9.0f, p.y * 9.0f, p.z * 9.0f });
                    if (pad > 0.86f) c = mix (c, rgb (0xe8f4b0), (pad - 0.86f) * 3.0f);   // faint lily-pad inclusions
                    break;
                }
                case Ring: // pyrite, polished: brassy gold, softly shaded, with fine glitter
                {
                    c = mix (rgb (0x8a7230), rgb (0xe6d08a), f);
                    const float shade = fbm ({ p.x * 1.8f + 4.0f, p.y * 1.8f, p.z * 1.8f });
                    c = mul (c, 0.8f + 0.3f * shade);
                    const float glint = noise ({ p.x * 30.0f, p.y * 30.0f, p.z * 30.0f });
                    if (glint > 0.8f) c = add (c, mul (rgb (0xfff2c8), (glint - 0.8f) * 2.2f));
                    break;
                }
                case Anchor: // onyx: black banded with white
                {
                    c = mix (rgb (0x0c0c0e), rgb (0x24242a), f);
                    const float band = std::sin (ny * 14.0f + f * 6.0f);
                    c = mix (c, rgb (0xe8e4dc), juce::jlimit (0.0f, 1.0f, (band - 0.82f) * 6.0f));
                    break;
                }
                case Fate: // lapis lazuli: deep blue with gold flecks
                {
                    c = mix (rgb (0x15287a), rgb (0x3a5fd0), f);
                    const float fleck = noise ({ p.x * 14.0f, p.y * 14.0f, p.z * 14.0f });
                    if (fleck > 0.8f) c = mix (c, rgb (0xe8c860), juce::jmin (1.0f, (fleck - 0.8f) * 8.0f));
                    const float streak = std::pow (1.0f - std::abs (noise ({ p.x * 2.0f, p.y * 5.0f, p.z * 2.0f }) * 2.0f - 1.0f), 18.0f);
                    c = mix (c, rgb (0xdde4f2), streak * 0.4f);
                    break;
                }
                case Possess: // ruby: clear deep red with a glowing core
                {
                    c = mix (rgb (0x5a0614), rgb (0xe02848), std::pow (nz, 1.5f));
                    float f1, f2, id;
                    worley ({ p.x * 3.0f, p.y * 3.0f, p.z * 3.0f }, f1, f2, id);
                    c = mul (c, 0.85f + 0.3f * id);
                    break;
                }
                case Mirror: // hematite: mirror-polished dark silver
                {
                    const float sky = 0.5f + 0.5f * (-ny);
                    c = mix (rgb (0x2a2d34), rgb (0xb4bac4), sky * sky);
                    c = mix (c, rgb (0x15171c), juce::jmax (0.0f, -0.2f - ny) * 1.5f);
                    break;
                }
                case Frost: // clear quartz with frosty veils
                {
                    c = mix (rgb (0x9fb4c8), rgb (0xf4fbff), std::pow (nz, 0.8f));
                    const float veil = fbm ({ p.x * 4.0f, p.y * 4.0f, p.z * 4.0f });
                    c = mix (c, rgb (0xffffff), juce::jmax (0.0f, veil - 0.5f) * 1.4f);
                    break;
                }
                case Transform: // tiger's eye: golden bands that catch the light
                {
                    const float band = 0.5f + 0.5f * std::sin (ny * 18.0f + f * 5.0f);
                    c = mix (rgb (0x4a2a08), rgb (0xd49a3a), band);
                    c = mix (c, rgb (0xffe0a0), std::pow (band, 10.0f) * (0.4f + 0.6f * juce::jmax (0.0f, -nx)));
                    break;
                }
                case Growth: // malachite: rings of deep and bright green
                {
                    const float rings = 0.5f + 0.5f * std::sin (std::sqrt (nx * nx * 1.4f + (ny + 0.4f) * (ny + 0.4f)) * 26.0f + f * 4.0f);
                    c = mix (rgb (0x06402a), rgb (0x2cc080), rings);
                    break;
                }
                case Recall: // smoky quartz: warm grey-brown with soft clouds
                {
                    c = mix (rgb (0x2e241c), rgb (0x9a8670), std::pow (f, 1.2f) * 1.2f);
                    const float cloud = fbm ({ p.x * 2.5f + 3.0f, p.y * 2.5f, p.z * 2.5f });
                    c = mix (c, rgb (0xd8c8b0), juce::jmax (0.0f, cloud - 0.6f) * 1.3f);
                    break;
                }
                case Lens: // citrine: clear golden yellow, brighter in the middle
                {
                    c = mix (rgb (0x8a5a08), rgb (0xffd860), std::pow (nz, 1.3f));
                    float f1, f2, id;
                    worley ({ p.x * 2.5f, p.y * 2.5f, p.z * 2.5f }, f1, f2, id);
                    c = mul (c, 0.88f + 0.24f * id);
                    break;
                }
                case Teleport: // tanzanite: violet-blue with fine grooves
                {
                    c = mix (rgb (0x1c1450), rgb (0x6a58d8), std::pow (nz, 1.1f));
                    const float grooves = 0.5f + 0.5f * std::sin (std::sqrt (nx * nx + ny * ny) * 60.0f);
                    c = mul (c, 0.85f + 0.2f * grooves);
                    break;
                }
                case Morph: // alexandrite: teal that turns to plum across the stone
                {
                    c = mix (rgb (0x1a6a5c), rgb (0x7a2a6a), juce::jlimit (0.0f, 1.0f, 0.5f + 0.6f * nx + 0.3f * (f - 0.5f)));
                    c = mix (c, rgb (0x8af0d8), std::pow (nz, 3.0f) * 0.3f);
                    break;
                }
                case Sense: // pearl: soft cream with a gentle sheen
                {
                    c = mix (rgb (0xb8ae9e), rgb (0xfaf4ea), std::pow (nz, 0.7f));
                    const float sheen = 0.5f + 0.5f * std::sin (f * 10.0f + nx * 3.0f);
                    c = mix (c, rgb (0xf0d8e8), sheen * 0.15f);
                    break;
                }
                default:
                    c = rgb (0x555566);
            }

            // Weathering: grime in the low spots, pits, scuffs
            const float grime = fbm ({ p.x * 1.2f + 40.0f, p.y * 1.2f, p.z * 1.2f }, 4);
            c = mul (c, 0.78f + 0.3f * grime);
            const float pit = noise ({ p.x * 22.0f, p.y * 22.0f, p.z * 22.0f });
            if (pit > 0.88f) c = mul (c, 1.0f - (pit - 0.88f) * 2.5f);
            const float scratch = 1.0f - std::abs (noise ({ p.x * 1.0f, p.y * 14.0f, p.z * 1.0f }) * 2.0f - 1.0f);
            const float scratchMask = std::pow (scratch, 40.0f) * (noise ({ p.x * 3.0f, p.y, p.z * 3.0f }) > 0.6f ? 1.0f : 0.0f);
            c = mix (c, rgb (0xd8d4c8), scratchMask * 0.12f);

            // Lighting: soft diffuse, inner glow, darker rim, broad scuffed highlight
            const float ndl = juce::jmax (0.0f, nx * L.x + ny * L.y + nz * L.z);
            float light = 0.38f + 0.62f * ndl;
            light *= 0.5f + 0.5f * std::pow (nz, 0.6f);
            c = mul (c, light);
            c = add (c, mul (c, nz * nz * 0.25f));                 // subsurface warmth

            const float rz = 2.0f * ndl * nz - L.z;                 // reflection toward viewer
            const float specBreak = 0.35f + 0.65f * noise ({ p.x * 10.0f, p.y * 10.0f, p.z * 10.0f });
            const float spec = std::pow (juce::jmax (0.0f, rz), 14.0f) * 0.32f * specBreak
                             + std::pow (juce::jmax (0.0f, rz), 90.0f) * 0.25f * specBreak;
            c = add (c, { spec, spec * 0.98f, spec * 0.94f });

            // Light passing through the stone and pooling on the far side
            const RGB inner = stoneLight (type);
            const float tx = nx - 0.32f, ty = ny - 0.38f;
            const float through = std::exp (-(tx * tx + ty * ty) * 5.0f) * (0.55f + 0.45f * f);
            c = add (c, mul (inner, through * 0.32f));

            // Faint coloured halo right at the edge
            const float rim = std::pow (1.0f - nz, 3.0f);
            c = add (c, mul (inner, rim * 0.28f));

            bd.setPixelColour (x, y, juce::Colour::fromFloatRGBA (juce::jlimit (0.0f, 1.0f, c.r),
                                                                   juce::jlimit (0.0f, 1.0f, c.g),
                                                                   juce::jlimit (0.0f, 1.0f, c.b), edgeAlpha));
        }

    return img;
}

inline const juce::Image& image (int type)
{
    static std::map<int, juce::Image> cache;
    auto it = cache.find (type);
    if (it == cache.end())
        it = cache.emplace (type, render (type, 256)).first;
    return it->second;
}
// Very subtle, tileable stone grain for the menu windows. White and black
// specks at low alpha, so it keeps whatever colour sits underneath.
inline const juce::Image& stoneTexture()
{
    static juce::Image img = []
    {
        const int size = 256, period = 8;
        juce::Image im (juce::Image::ARGB, size, size, true);
        juce::Image::BitmapData bd (im, juce::Image::BitmapData::writeOnly);

        auto wrapNoise = [] (float x, float y, int per, float z)
        {
            const int xi = (int) std::floor (x), yi = (int) std::floor (y);
            const float xf = smooth (x - (float) xi), yf = smooth (y - (float) yi);
            auto h = [&] (int a, int b) { return hash3 (((xi + a) % per + per) % per, ((yi + b) % per + per) % per, (int) z); };
            return lerp (lerp (h (0, 0), h (1, 0), xf), lerp (h (0, 1), h (1, 1), xf), yf);
        };

        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
            {
                float v = 0.0f, amp = 0.5f, norm = 0.0f;
                int per = period;
                for (int o = 0; o < 5; ++o)
                {
                    const float sc = (float) per / (float) size;
                    v += amp * wrapNoise ((float) x * sc, (float) y * sc, per, (float) o * 13.0f);
                    norm += amp; amp *= 0.55f; per *= 2;
                }
                v = v / norm * 2.0f - 1.0f;                                   // -1..1 mottling
                const float grain = hash3 (x, y, 99) * 2.0f - 1.0f;           // fine grit
                const float t = v * 0.55f + grain * 0.45f;
                const float a = std::abs (t) * 0.055f;
                bd.setPixelColour (x, y, (t > 0.0f ? juce::Colours::white : juce::Colours::black).withAlpha (a));
            }
        return im;
    }();
    return img;
}
} // namespace loadout::gems
