#include "core/Assets.h"

#include <filesystem>
#include <stdexcept>

namespace {
std::filesystem::path g_root;
}

void initAssets(const char* argv0)
{
    namespace fs = std::filesystem;
    std::error_code ignored;
    const fs::path candidates[] = {
        fs::path(SEATRAIN_SOURCE_DIR) / "assets",
        fs::absolute(argv0, ignored).parent_path() / "assets",
        fs::current_path(ignored) / "assets",
    };
    for (const fs::path& path : candidates) {
        if (fs::is_directory(path, ignored)) {
            g_root = path;
            return;
        }
    }
    throw std::runtime_error("cannot find the assets folder; keep it next to the executable");
}

std::string assetPath(const std::string& relative)
{
    return (g_root / relative).string();
}
