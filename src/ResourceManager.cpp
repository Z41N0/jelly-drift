#include "ResourceManager.hpp"
#include <filesystem>
#include <iostream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace fs = std::filesystem;

namespace {
    bool hasAssets(const fs::path& dir) {
        std::error_code ec;
        return fs::exists(dir / "assets" / "sprites" / "jellyfish.png", ec);
    }
}

void ResourceManager::ensureWorkingDirectory() {
    if (hasAssets(".")) return;
#ifdef _WIN32
    char modulePath[MAX_PATH] = {};
    if (GetModuleFileNameA(nullptr, modulePath, MAX_PATH) == 0) return;
    fs::path dir = fs::path(modulePath).parent_path();
    for (int depth = 0; depth < 4 && !dir.empty(); ++depth) {
        if (hasAssets(dir)) {
            std::error_code ec;
            fs::current_path(dir, ec);
            return;
        }
        dir = dir.parent_path();
    }
#endif
}

bool ResourceManager::loadTexture(sf::Texture& texture, const std::string& path) {
    if (!texture.loadFromFile(path)) {
        std::cerr << "Could not load " << path << std::endl;
        return false;
    }
    texture.setSmooth(false);
    return true;
}
