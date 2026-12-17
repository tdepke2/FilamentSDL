#include <FilamentMmdLoader.h>
#include <MmdLoader.h>

#include <filament/IndexBuffer.h>
#include <filament/Material.h>
#include <filament/RenderableManager.h>
#include <filament/Texture.h>
#include <filament/TextureSampler.h>
#include <filament/VertexBuffer.h>
#include <geometry/TangentSpaceMesh.h>
#include <utils/EntityManager.h>

#include <generated/resources/resources.h>
#include <stb_image.h>

#include <iostream>

namespace fs = std::filesystem;
namespace geometry = filament::geometry;
namespace math = filament::math;

void PmxAsset::destroy(filament::Engine* engine) {
    engine->destroy(renderable);
    engine->destroy(materialInstance);
    engine->destroy(material);
}

FilamentMmdLoader::FilamentMmdLoader(filament::Engine* engine) :
    engine_(engine) {
}

PmxAsset FilamentMmdLoader::createPmxAsset(const std::filesystem::path& filename) {
    auto model = std::make_unique<Model>(MmdLoader::loadPmx(filename));

    Buffer normals2(12, model->vertexPosition.getElementCount());
    {
        std::byte* normals2Raw = reinterpret_cast<std::byte*>(normals2.data().get());
        const std::byte* normalRaw = reinterpret_cast<std::byte*>(model->vertexNormal.data().get());

        for (uint32_t i = 0; i < normals2.getElementCount(); ++i) {
            float norm[3];
            std::memcpy(norm, normalRaw, 12);
            norm[2] = -norm[2];
            std::memcpy(normals2Raw, norm, 12);
            normals2Raw += 12;
            normalRaw += 12;
        }
    }

    Buffer vertices(12 + 16 + 8, model->vertexPosition.getElementCount());
    {
        std::byte* vertexRaw = reinterpret_cast<std::byte*>(vertices.data().get());
        const std::byte* positionRaw = reinterpret_cast<std::byte*>(model->vertexPosition.data().get());
        const std::byte* uvRaw = reinterpret_cast<std::byte*>(model->vertexUv.data().get());

        for (uint32_t i = 0; i < vertices.getElementCount(); ++i) {
            float positionFlipped[3];
            std::memcpy(positionFlipped, positionRaw, 12);
            positionFlipped[2] = -positionFlipped[2];
            std::memcpy(vertexRaw, positionFlipped, 12);
            vertexRaw += 12;
            positionRaw += 12;
            //std::memcpy(vertexRaw, normalRaw, 12);
            vertexRaw += 16;
            //normalRaw += 12;
            float uvFlipped[2];
            std::memcpy(uvFlipped, uvRaw, 8);
            uvFlipped[1] = 1.0f - uvFlipped[1];  // FIXME: need to flip additional uvs too, but not vertex colors?
            std::memcpy(vertexRaw, uvFlipped, 8);
            vertexRaw += 8;
            uvRaw += 8;
        }
    }

    Buffer indices(2, model->surfaceIndex.getElementCount());
    {
        // FIXME: lets move iteration of indices out of MmdLoader, so we just iterate once (and resize to shorts/ints if needed).
        std::byte* indexRaw = reinterpret_cast<std::byte*>(indices.data().get());
        const std::byte* surfaceIndexRaw = reinterpret_cast<std::byte*>(model->surfaceIndex.data().get());
        uint32_t trianglesCount = model->surfaceIndex.getElementCount() / 3;
        uint32_t surfaceIndexSize = model->surfaceIndex.getElementSize();
        for (uint32_t i = 0; i < trianglesCount; ++i) {
            std::memcpy(indexRaw, surfaceIndexRaw, surfaceIndexSize);
            indexRaw += 2;
            std::memcpy(indexRaw, surfaceIndexRaw + 2 * surfaceIndexSize, surfaceIndexSize);
            indexRaw += 2;
            std::memcpy(indexRaw, surfaceIndexRaw + surfaceIndexSize, surfaceIndexSize);
            indexRaw += 2;
            surfaceIndexRaw += 3 * surfaceIndexSize;
        }
    }

    std::cout << "building tangents...\n";
    auto tangentSpaceMesh = geometry::TangentSpaceMesh::Builder()
        .algorithm(geometry::TangentSpaceMesh::Algorithm::LENGYEL)
        .vertexCount(vertices.getElementCount())
        .positions(reinterpret_cast<const math::float3*>(vertices.data().get()), vertices.getElementSize())
        .normals(reinterpret_cast<const math::float3*>(normals2.data().get()))
        .uvs(reinterpret_cast<const math::float2*>(vertices.data().get() + 28 / sizeof(decltype(vertices)::value_type)), vertices.getElementSize())
        .triangleCount(indices.getElementCount() / 3)
        .triangles(reinterpret_cast<const math::ushort3*>(indices.data().get()))    // FIXME: it's not always ushort3.
        .build();

    assert(!tangentSpaceMesh->remeshed());

    std::cout << "write tangents into buffer\n";
    tangentSpaceMesh->getQuats(reinterpret_cast<math::quatf*>(vertices.data().get() + 12 / sizeof(decltype(vertices)::value_type)), vertices.getElementSize());
    geometry::TangentSpaceMesh::destroy(tangentSpaceMesh);

    std::cout << "num vertices = " << vertices.getElementCount() << "\n";
    std::cout << "vertex size = " << vertices.getElementSize() << "\n";
    std::cout << "allocation size = " << vertices.getAllocationSize() << "\n";

    std::cout << "num indices = " << indices.getElementCount() << "\n";
    std::cout << "index size = " << indices.getElementSize() << "\n";
    std::cout << "allocation size = " << indices.getAllocationSize() << "\n";

    std::byte* vert = new std::byte[vertices.getAllocationSize()];    // FIXME: just for testing, this memory leaks.
    std::memcpy(vert, vertices.data().get(), vertices.getAllocationSize());

    auto vb = filament::VertexBuffer::Builder()
        .vertexCount(vertices.getElementCount())
        .bufferCount(1)
        .attribute(filament::VertexAttribute::POSITION, 0, filament::VertexBuffer::AttributeType::FLOAT3, 0, vertices.getElementSize())
        .attribute(filament::VertexAttribute::TANGENTS, 0, filament::VertexBuffer::AttributeType::FLOAT4, 12, vertices.getElementSize())
        //.normalized(filament::VertexAttribute::COLOR)
        .attribute(filament::VertexAttribute::UV0, 0, filament::VertexBuffer::AttributeType::FLOAT2, 28, vertices.getElementSize())
        //.normalized(filament::VertexAttribute::UV0)    // FIXME: we want normalized tangents and colors as well? we need int types to normalize though, see filamesh::MeshReader
        .build(*engine_);
    filament::VertexBuffer::BufferDescriptor vbd(
        vertices.data().release(),
        vertices.getElementSize() * vertices.getElementCount(),
        [](void* buffer, size_t /*size*/, void* /*user*/) {
            delete[] static_cast<decltype(vertices)::value_type*>(buffer);
        }, nullptr
    );
    vb->setBufferAt(*engine_, 0, std::move(vbd));

    auto ib = filament::IndexBuffer::Builder()
        .indexCount(indices.getElementCount())
        .bufferType(filament::IndexBuffer::IndexType::USHORT)// FIXME: yet another issue to solve...
        .build(*engine_);
    filament::IndexBuffer::BufferDescriptor ibd(
        indices.data().release(),
        indices.getElementSize() * indices.getElementCount(),
        [](void* buffer, size_t /*size*/, void* /*user*/) {
            delete[] static_cast<decltype(indices)::value_type*>(buffer);
        }, nullptr
    );
    ib->setBuffer(*engine_, std::move(ibd));

    //auto mat = filament::Material::Builder()
    //    .package(RESOURCES_TEXTUREDLIT_DATA, RESOURCES_TEXTUREDLIT_SIZE)
    //    .build(*engine_);

    auto loadTexture = [](filament::Engine* engine, filament::backend::TextureFormat format, const fs::path& filename) {
        auto filenameStr = filename.string();
        int w = 0, h = 0, n = 0;
        std::cout << "stbi load texture: " << filenameStr.c_str() << "\n";
        unsigned char* data = stbi_load(filenameStr.c_str(), &w, &h, &n, 3);
        std::cout << "dimensions are " << w << " x " << h << ", channels " << n << "\n";
        filament::Texture* textureMap = filament::Texture::Builder()
                .width(uint32_t(w))
                .height(uint32_t(h))
                .levels(0xff)
                .format(format)
                .usage(filament::Texture::Usage::DEFAULT | filament::Texture::Usage::GEN_MIPMAPPABLE)
                .build(*engine);
        filament::Texture::PixelBufferDescriptor buffer(data, size_t(w * h * 3),
                filament::Texture::Format::RGB, filament::Texture::Type::UBYTE,
                (filament::Texture::PixelBufferDescriptor::Callback) &stbi_image_free);
        textureMap->setImage(*engine, 0, std::move(buffer));
        textureMap->generateMipmaps(*engine);
        return textureMap;
    };

    filament::Material* material;
    filament::MaterialInstance* materialInstance;
    {
        auto albedo     = loadTexture(engine_, filament::Texture::InternalFormat::SRGB8, "cube_albedo.png");//"src/models/monkey/albedo.png");
        auto ao         = loadTexture(engine_, filament::Texture::InternalFormat::RGB8, "src/models/monkey/ao.png");
        auto metallic   = loadTexture(engine_, filament::Texture::InternalFormat::RGB8, "src/models/monkey/metallic.png");
        auto roughness  = loadTexture(engine_, filament::Texture::InternalFormat::RGB8, "src/models/monkey/roughness.png");
        auto normal     = loadTexture(engine_, filament::Texture::InternalFormat::RGB8, "src/models/monkey/normal.png");
        filament::TextureSampler sampler(filament::TextureSampler::MinFilter::LINEAR_MIPMAP_LINEAR,
                filament::TextureSampler::MagFilter::LINEAR);

        // Instantiate material.
        material = filament::Material::Builder()
                .package(RESOURCES_TEXTUREDLIT_DATA, RESOURCES_TEXTUREDLIT_SIZE).build(*engine_);
        materialInstance = material->createInstance();
        materialInstance->setParameter("albedo", albedo, sampler);
        materialInstance->setParameter("ao", ao, sampler);
        materialInstance->setParameter("metallic", metallic, sampler);
        materialInstance->setParameter("normal", normal, sampler);
        materialInstance->setParameter("roughness", roughness, sampler);
    }

    auto renderable = utils::EntityManager::get().create();
    filament::RenderableManager::Builder(1)
        .boundingBox({{ -1, -1, -1 }, { 1, 1, 1 }})
        .material(0, materialInstance)
        .geometry(0, filament::RenderableManager::PrimitiveType::TRIANGLES, vb, ib, 0, indices.getElementCount())
        .culling(false)
        .receiveShadows(true)
        .castShadows(true)
        .build(*engine_, renderable);

    PmxAsset asset;
    asset.renderable = renderable;
    asset.vert = vert;
    asset.stride = vertices.getElementSize();
    asset.count = vertices.getElementCount();
    asset.material = material;
    asset.materialInstance = materialInstance;
    return asset;
}

PmxAsset FilamentMmdLoader::createPmxAsset(const std::byte* bytes, size_t numBytes) {
    return {};
}
