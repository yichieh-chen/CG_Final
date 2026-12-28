#pragma once

#include <cstdint>
#include <string>
#include <vector>

// The stickers that come with the program. Like all models they are computed: each one is a few signed
// distances, with a white border around it as if it had been cut out of a sheet.
namespace stickerart {

struct Image {
    int size = 0;                    // width and height
    std::vector<std::uint8_t> rgba;  // the lowest row first, sRGB; what is transparent is white
};

const std::vector<std::string>& names();
Image draw(const std::string& name, int size); // an empty image for an unknown name

// Any picture as a sticker: in the middle of a transparent square, and no larger than mostPixels.
// rgba: the lowest row first.
Image fit(const std::uint8_t* rgba, int width, int height, int mostPixels);

} // namespace stickerart
