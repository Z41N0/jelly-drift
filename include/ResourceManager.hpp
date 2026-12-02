#pragma once

#include <SFML/Graphics/Texture.hpp>
#include <string>

namespace ResourceManager {
    // Moves into the folder that holds assets/, so the game runs from Visual Studio,
    // from bin/<Configuration>/ or from an unzipped release.
    void ensureWorkingDirectory();

    // Loads a texture for pixel art (no smoothing).
    bool loadTexture(sf::Texture& texture, const std::string& path);
}
