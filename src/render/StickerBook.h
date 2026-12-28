#pragma once

#include "gfx/Texture.h"

#include <map>
#include <string>
#include <vector>

// The pictures of all stickers as textures: those of core/StickerArt and the PNG and JPG files of the user.
class StickerBook {
public:
    // folder: where the files of the user are; empty = none. It need not exist.
    explicit StickerBook(std::string folder);

    const std::vector<std::string>& names() const { return m_names; } // in the order of the sheet
    const Texture* find(const std::string& name) const;               // null for one that is not there
    const std::string& folder() const { return m_folder; }

    // Copies a picture into the folder. Returns its name, or nothing with the reason in message().
    std::string add(const std::string& path);
    void refresh(); // looks for new files
    const std::string& message() const { return m_message; }

private:
    bool loadFile(const std::string& name);

    std::string m_folder;
    std::vector<std::string> m_names;
    std::map<std::string, Texture> m_textures;
    std::string m_message;
};
