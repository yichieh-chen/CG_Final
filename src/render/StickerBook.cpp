#include "render/StickerBook.h"

#include "core/StickerArt.h"

#include <stb_image.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <utility>

namespace fs = std::filesystem;

namespace {

constexpr int kDrawnSize = 256;
constexpr int kMostPixels = 1024; // of a side
constexpr int kLargestPicture = 12000;
constexpr std::uintmax_t kLargestFile = 40u << 20;

bool isPicture(const fs::path& path)
{
    std::string end = path.extension().u8string();
    std::transform(end.begin(), end.end(), end.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return end == ".png" || end == ".jpg" || end == ".jpeg";
}

std::optional<stickerart::Image> readPicture(const fs::path& path)
{
    std::error_code ignored;
    const std::uintmax_t bytes = fs::file_size(path, ignored);
    if (ignored || bytes == 0 || bytes > kLargestFile)
        return std::nullopt;
    std::ifstream file(path, std::ios::binary);
    const std::vector<unsigned char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    int width = 0, height = 0, channels = 0;
    const int length = static_cast<int>(data.size());
    if (!stbi_info_from_memory(data.data(), length, &width, &height, &channels) || width > kLargestPicture || height > kLargestPicture)
        return std::nullopt;
    stbi_set_flip_vertically_on_load_thread(1);
    unsigned char* pixels = stbi_load_from_memory(data.data(), length, &width, &height, &channels, 4);
    stbi_set_flip_vertically_on_load_thread(0); // this thread also loads some of the height maps
    if (!pixels)
        return std::nullopt;
    stickerart::Image image = stickerart::fit(pixels, width, height, kMostPixels);
    stbi_image_free(pixels);
    return image;
}

Texture upload(const stickerart::Image& image)
{
    return Texture::fromPixels(image.rgba.data(), image.size, image.size);
}

} // namespace

StickerBook::StickerBook(std::string folder) : m_folder(std::move(folder))
{
    for (const std::string& name : stickerart::names()) {
        m_textures.emplace(name, upload(stickerart::draw(name, kDrawnSize)));
        m_names.push_back(name);
    }
    refresh();
}

const Texture* StickerBook::find(const std::string& name) const
{
    const auto found = m_textures.find(name);
    return found == m_textures.end() ? nullptr : &found->second;
}

bool StickerBook::loadFile(const std::string& name)
{
    const std::optional<stickerart::Image> image = readPicture(fs::u8path(m_folder) / fs::u8path(name));
    if (!image)
        return false;
    m_textures.emplace(name, upload(*image));
    m_names.push_back(name);
    return true;
}

void StickerBook::refresh()
{
    if (m_folder.empty())
        return;
    std::vector<std::string> files;
    std::error_code ignored;
    for (const auto& entry : fs::directory_iterator(fs::u8path(m_folder), ignored)) {
        if (isPicture(entry.path()) && !find(entry.path().filename().u8string()))
            files.push_back(entry.path().filename().u8string());
    }
    std::sort(files.begin(), files.end());
    for (const std::string& name : files)
        loadFile(name);
}

std::string StickerBook::add(const std::string& path)
{
    const fs::path source = fs::u8path(path);
    if (m_folder.empty() || !isPicture(source) || !readPicture(source)) {
        m_message = "Only PNG and JPG pictures can be stickers";
        return {};
    }
    std::error_code error;
    const fs::path folder = fs::u8path(m_folder);
    fs::create_directories(folder, error);
    // Never over a file that is there already.
    fs::path name = source.filename();
    for (int number = 2; fs::exists(folder / name, error); ++number)
        name = fs::u8path(source.stem().u8string() + "_" + std::to_string(number) + source.extension().u8string());
    fs::copy_file(source, folder / name, error);
    if (error || !loadFile(name.u8string())) {
        m_message = "Cannot copy the picture into " + m_folder;
        return {};
    }
    m_message = "Added " + name.u8string();
    return name.u8string();
}
