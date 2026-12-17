#pragma once

#include <utils/Entity.h>

#include <cstddef>
#include <filesystem>

namespace filament {
    class Engine;
    class Material;
    class MaterialInstance;
}

struct PmxAsset {
    utils::Entity renderable;
    std::byte* vert;
    size_t stride;
    size_t count;
    filament::Material* material;
    filament::MaterialInstance* materialInstance;

    void destroy(filament::Engine* engine);
};

class FilamentMmdLoader {
public:
    FilamentMmdLoader(filament::Engine* engine);

    PmxAsset createPmxAsset(const std::filesystem::path& filename);
    PmxAsset createPmxAsset(const std::byte* bytes, size_t numBytes);

private:
    filament::Engine* engine_ = nullptr;
};
