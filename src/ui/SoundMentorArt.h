#pragma once

// Reskin Pass 3 (intro + lobby): the approved SoundMentor brand art, embedded as BinaryData by the
// SoundMentorAssets CMake target (resources/soundmentor/, converted from the approved views by
// scripts/make_soundmentor_assets.py: JUCE loads PNG/JPEG natively, not WebP). Decoded here, once per
// call site, mirroring how ui/WindowOwner.h serves the old logo (logoImage / decodeLogoImage): the
// ImageCache form for the message thread, the plain decode for the splash's own thread.

#include <juce_gui_basics/juce_gui_basics.h>

#include "SoundMentorAssets.h"

namespace lynx::soundmentor
{
// The approved mark (vistas/assets/sm-mark.png, 512 px, with alpha): the splash's card and the lobby's header.
// (BinaryData symbol names drop dashes and turn the extension dot into an underscore — juceaide's rule, as
// the fork's own LynxFontData shows: OpenSans-Regular.ttf -> OpenSansRegular_ttf. Hence smmark_png.)
inline juce::Image markImage()
{
    return juce::ImageCache::getFromMemory (soundmentorassets::smmark_png, soundmentorassets::smmark_pngSize);
}

// The same mark decoded off the cache (the splash card on its own thread, as decodeLogoImage does).
inline juce::Image markImageDecoded()
{
    return juce::ImageFileFormat::loadFrom (soundmentorassets::smmark_png, (std::size_t) soundmentorassets::smmark_pngSize);
}

// The lobby's world plate (vistas/assets/lobby-world.webp as a high-quality JPEG, 2048 x 1152).
inline juce::Image worldImage()
{
    return juce::ImageFileFormat::loadFrom (soundmentorassets::lobbyworld_jpg, (std::size_t) soundmentorassets::lobbyworld_jpgSize);
}

// The lobby's eight portal renders (vistas/assets/portales/*.webp as JPEGs, 2048 x 768), in the approved
// view's order: The Studio, Vocal Booth, Artwork Lab, Branding Booth, Photoshoot, Unreleased Weapons,
// The Filter, Marketing.
inline juce::Image portalImage (int index)
{
    const char* data = nullptr;
    int size = 0;
    switch (index)
    {
        case 0: data = soundmentorassets::studio_jpg;    size = soundmentorassets::studio_jpgSize;    break;
        case 1: data = soundmentorassets::vocal_jpg;     size = soundmentorassets::vocal_jpgSize;     break;
        case 2: data = soundmentorassets::artwork_jpg;   size = soundmentorassets::artwork_jpgSize;   break;
        case 3: data = soundmentorassets::branding_jpg;  size = soundmentorassets::branding_jpgSize;  break;
        case 4: data = soundmentorassets::photoshoot_jpg; size = soundmentorassets::photoshoot_jpgSize; break;
        case 5: data = soundmentorassets::weapons_jpg;   size = soundmentorassets::weapons_jpgSize;   break;
        case 6: data = soundmentorassets::filter_jpg;    size = soundmentorassets::filter_jpgSize;    break;
        case 7: data = soundmentorassets::marketing_jpg; size = soundmentorassets::marketing_jpgSize; break;
        default: break;
    }
    return data != nullptr ? juce::ImageFileFormat::loadFrom (data, (std::size_t) size) : juce::Image();
}
} // namespace lynx::soundmentor
