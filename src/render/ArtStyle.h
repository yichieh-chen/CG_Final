#pragma once

// How the whole picture is drawn. Values match the STYLE_* constants in assets/shaders/common.glsl.
enum class ArtStyle {
    Comic = 0,     // flat bands, halftone dots and ink lines
    Realistic = 1, // physically based light; the only one that wants to look like a photograph
    Pencil = 2,    // strokes of coloured pencils on paper
    Woodblock = 3  // a Japanese print of the 19th century
};
constexpr int kArtStyleCount = 4;

inline const char* artStyleName(ArtStyle style)
{
    constexpr const char* kNames[] = {"Comic", "Realistic", "Pencil", "Woodblock"};
    return kNames[static_cast<int>(style)];
}
