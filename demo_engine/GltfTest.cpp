#include <GltfTest.h>

#include <filament/Engine.h>
#include <filament/RenderableManager.h>
#include <filament/Scene.h>
#include <filament/TransformManager.h>
#include <gltfio/Animator.h>
#include <gltfio/AssetLoader.h>
#include <gltfio/MaterialProvider.h>
#include <gltfio/ResourceLoader.h>
#include <gltfio/TextureProvider.h>
#include <utils/EntityManager.h>
#include <utils/NameComponentManager.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>

namespace fs = std::filesystem;
namespace gltfio = filament::gltfio;
namespace math = filament::math;

enum MaterialSource {
    JITSHADER,
    UBERSHADER,
};
static constexpr MaterialSource materialSource = JITSHADER;


// FIXME: put in resources
#define UBERARCHIVE_DEFAULT_DATA nullptr
#define UBERARCHIVE_DEFAULT_SIZE 0

std::vector<uint8_t> GltfTest::loadFileBytes(const fs::path& filename) {
    std::ifstream in(filename, std::ifstream::binary | std::ifstream::ate);
    if (!in.is_open()) {
        return {};
    }

    auto size = in.tellg();
    if (size <= 0) {
        return {};
    }

    in.seekg(0, std::ios::beg);
    std::vector<uint8_t> buffer(static_cast<size_t>(size));
    if (!in.read(reinterpret_cast<char*>(buffer.data()), size)) {
        return {};
    }

    return buffer;
}

namespace {

math::mat4f fitIntoUnitCube(const filament::Aabb& bounds, float zoffset) {
    math::float3 minpt = bounds.min;
    math::float3 maxpt = bounds.max;
    float maxExtent;
    maxExtent = std::max(maxpt.x - minpt.x, maxpt.y - minpt.y);
    maxExtent = std::max(maxExtent, maxpt.z - minpt.z);
    float scaleFactor = 2.0f / maxExtent;
    math::float3 center = (minpt + maxpt) / 2.0f;
    center.z += zoffset / scaleFactor;
    return math::mat4f::scaling(math::float3(scaleFactor)) * math::mat4f::translation(-center);
}

}

std::unique_ptr<GltfTest> GltfTest::create(filament::Engine* engine, const fs::path& filename) {
    return std::make_unique<GltfTest>(Private(), engine, filename);
}

GltfTest::GltfTest(Private, filament::Engine* engine, const fs::path& filename) :
    engine_(engine) {

    names_ = new utils::NameComponentManager(utils::EntityManager::get());

    if constexpr (materialSource == JITSHADER) {
        matProvider_ = gltfio::createJitShaderProvider(engine, false, {});  // FIXME: see FILAMENT_DISABLE_MATOPT in cmakelists, we will need something similar.
    } else {
        matProvider_ = gltfio::createUbershaderProvider(engine, UBERARCHIVE_DEFAULT_DATA, UBERARCHIVE_DEFAULT_SIZE);
    }

    // Load asset.
    auto filenameStr = filename.string();
    assetLoader_ = gltfio::AssetLoader::create({ engine, matProvider_, names_ });
    {
        std::vector<uint8_t> buffer = loadFileBytes(filename);
        if (buffer.empty()) {
            std::cerr << "Unable to open " << filename << "\n";
            exit(1);
        }

        // Parse the glTF file and create Filament entities.
        asset_ = assetLoader_->createAsset(buffer.data(), static_cast<uint32_t>(buffer.size()));
        if (!asset_) {
            std::cerr << "Unable to parse " << filename << "\n";
            exit(1);
        }

        // pre-compile all material variants
        std::set<filament::Material*> materials;
        const filament::RenderableManager& rcm = engine->getRenderableManager();
        const utils::Slice<const utils::Entity> renderables{ asset_->getRenderableEntities(),
            asset_->getRenderableEntityCount() };
        for (const utils::Entity e : renderables) {
            auto ri = rcm.getInstance(e);
            const size_t c = rcm.getPrimitiveCount(ri);
            for (size_t i = 0; i < c; ++i) {
                const filament::MaterialInstance* mi = rcm.getMaterialInstanceAt(ri, i);
                filament::Material* ma = const_cast<filament::Material*>(mi->getMaterial());  // FIXME: is there a safer way to do this?
                materials.insert(ma);
            }
        }
        for (filament::Material* ma : materials) {
            // First compile high priority variants
            ma->compile(filament::Material::CompilerPriorityQueue::HIGH,
                filament::UserVariantFilterBit::DIRECTIONAL_LIGHTING |
                filament::UserVariantFilterBit::DYNAMIC_LIGHTING |
                filament::UserVariantFilterBit::SHADOW_RECEIVER);

            // and then, everything else at low priority, except STE, which is very uncommon.
            ma->compile(filament::Material::CompilerPriorityQueue::LOW,
                filament::UserVariantFilterBit::FOG |
                filament::UserVariantFilterBit::SKINNING |
                filament::UserVariantFilterBit::SSR |
                filament::UserVariantFilterBit::VSM);
        }

        instance_ = asset_->getInstance();
    }

    // Load resources.
    {
        gltfio::ResourceConfiguration configuration = {};
        configuration.engine = engine;
        configuration.gltfPath = filenameStr.c_str();
        configuration.normalizeSkinningWeights = true;

        if (!resourceLoader_) {
            resourceLoader_ = new gltfio::ResourceLoader(configuration);
            stbDecoder_ = gltfio::createStbProvider(engine);
            ktxDecoder_ = gltfio::createKtx2Provider(engine);
            resourceLoader_->addTextureProvider("image/png", stbDecoder_);
            resourceLoader_->addTextureProvider("image/jpeg", stbDecoder_);
            resourceLoader_->addTextureProvider("image/ktx2", ktxDecoder_);
            if (gltfio::isWebpSupported()) {
                webpDecoder_ = gltfio::createWebpProvider(engine);
                resourceLoader_->addTextureProvider("image/webp", webpDecoder_);
            }
        } else {
            resourceLoader_->setConfiguration(configuration);
        }

        // Fetch the raw bytes and push them into ResourceLoader via
        // addResourceData(). This pre-populates the cache and bypasses
        // ResourceLoader's internal disk I/O.
        for (size_t i = 0, c = asset_->getResourceUriCount(); i < c; ++i) {
            const char* uri = asset_->getResourceUris()[i];
            fs::path uriPath = filename.parent_path() / fs::path(uri).make_preferred();
            std::vector<uint8_t> buffer = loadFileBytes(uriPath);
            if (!buffer.empty()) {
                auto* b = new std::vector<uint8_t>(std::move(buffer));
                gltfio::ResourceLoader::BufferDescriptor desc(
                    b->data(), b->size(),
                    [](void* /*buffer*/, size_t /*size*/, void* user) {
                        delete static_cast<std::vector<uint8_t>*>(user);
                    },
                    b
                );
                resourceLoader_->addResourceData(uri, std::move(desc));
            }
        }

        if (!resourceLoader_->asyncBeginLoad(asset_)) {
            std::cerr << "Unable to start loading resources for " << filename << "\n";
            exit(1);
        }

        if (/*app->recomputeAabb*/false) {    // FIXME
            asset_->getInstance()->recomputeBoundingBoxes();
        }

        asset_->releaseSourceData();

        // Enable stencil writes on all material instances.
        const size_t matInstanceCount = instance_->getMaterialInstanceCount();
        auto instances = instance_->getMaterialInstances();
        for (size_t mi = 0; mi < matInstanceCount; ++mi) {
            instances[mi]->setStencilWrite(true);
            instances[mi]->setStencilOpDepthStencilPass(filament::MaterialInstance::StencilOperation::INCR);
        }
    }
}

GltfTest::~GltfTest() {
    resourceLoader_->asyncCancelLoad();
    assetLoader_->destroyAsset(asset_);
    matProvider_->destroyMaterials();
    delete matProvider_;
    delete names_;
    delete resourceLoader_;
    delete stbDecoder_;
    delete ktxDecoder_;
    delete webpDecoder_;
    gltfio::AssetLoader::destroy(&assetLoader_);
}

void GltfTest::addToScene(filament::Scene* scene) {
    auto& tcm = engine_->getTransformManager();
    tcm.setTransform(tcm.getInstance(asset_->getRoot()), fitIntoUnitCube(instance_->getBoundingBox(), 4.0f));

    scene->addEntities(asset_->getLightEntities(), asset_->getLightEntityCount());
    auto& rcm = engine_->getRenderableManager();
    for (size_t i = 0, n = asset_->getRenderableEntityCount(); i < n; ++i) {
        auto ri = rcm.getInstance(asset_->getRenderableEntities()[i]);
        rcm.setScreenSpaceContactShadows(ri, true);
    }
}

void GltfTest::update(filament::Scene* scene, double t) {
    resourceLoader_->asyncUpdateLoad();
    names_->gc();
    assetLoader_->gc();

    static constexpr int kNumAvailable = 128;
    utils::Entity renderables[kNumAvailable];
    while (size_t numWritten = asset_->popRenderables(renderables, kNumAvailable)) {
        gltfio::FilamentAsset::SceneMask mask;
        mask.reset();
        mask.set(0);
        asset_->addEntitiesToScene(*scene, renderables, numWritten, mask);
    }

    if (true) { // animSettings.enabled
        gltfio::Animator& animator = *instance_->getAnimator();
        const size_t animationCount = animator.getAnimationCount();
        static double startTime = t;
        float elapsedSeconds = static_cast<float>(t - startTime);  // NOTE: the animation must start from t 0 to interpolate correctly (bug?)
        if (animationCount > 0) {
            animator.applyAnimation(0, elapsedSeconds);
        }
        animator.updateBoneMatrices();
    }
}
