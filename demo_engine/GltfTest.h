#pragma once

#include <filesystem>
#include <memory>
#include <vector>

namespace filament {
    class Engine;
    class Scene;

    namespace gltfio {
        class MaterialProvider;
        class AssetLoader;
        class FilamentAsset;
        class FilamentInstance;
        class ResourceLoader;
        class TextureProvider;
    }
}
namespace utils {
    class NameComponentManager;
}

class GltfTest {
private:
    struct Private {
        explicit Private() = default;
    };

public:
    static std::vector<uint8_t> loadFileBytes(const std::filesystem::path& filename);

    static std::unique_ptr<GltfTest> create(filament::Engine* engine, const std::filesystem::path& filename);
    GltfTest(Private, filament::Engine* engine, const std::filesystem::path& filename);
    ~GltfTest();

    void addToScene(filament::Scene* scene);

    void update(filament::Scene* scene, double t);

    filament::Engine* engine_ = nullptr;
    utils::NameComponentManager* names_ = nullptr;
    filament::gltfio::MaterialProvider* matProvider_ = nullptr;
    filament::gltfio::AssetLoader* assetLoader_ = nullptr;
    filament::gltfio::FilamentAsset* asset_ = nullptr;
    filament::gltfio::FilamentInstance* instance_ = nullptr;
    filament::gltfio::ResourceLoader* resourceLoader_ = nullptr;
    filament::gltfio::TextureProvider* stbDecoder_ = nullptr;
    filament::gltfio::TextureProvider* ktxDecoder_ = nullptr;
    filament::gltfio::TextureProvider* webpDecoder_ = nullptr;
};
