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

FilamentMmdLoader::FilamentMmdLoader(filament::Engine* engine) :
    engine_(engine) {
}

PmxAsset FilamentMmdLoader::createPmxAsset(const std::filesystem::path& filename) {
    auto model = std::make_unique<Model>(MmdLoader::loadPmx(filename));

    std::cout << "building tangents...\n";
    auto tangentSpaceMesh = geometry::TangentSpaceMesh::Builder()
        .algorithm(geometry::TangentSpaceMesh::Algorithm::LENGYEL)
        .vertexCount(model->vertexPosition.getElementCount())
        .positions(reinterpret_cast<const math::float3*>(model->vertexPosition.data().get()))
        .normals(reinterpret_cast<const math::float3*>(model->vertexNormal.data().get()))
        .uvs(reinterpret_cast<const math::float2*>(model->vertexUv.data().get()))
        .triangleCount(model->surfaceIndex.getElementCount() / 3)
        .triangles(reinterpret_cast<const math::ushort3*>(model->surfaceIndex.data().get()))    // FIXME: it's not always ushort3.
        .build();

    assert(!tangentSpaceMesh->remeshed());

    Buffer vertices(12 + 16 + 8, model->vertexPosition.getElementCount());
    {
        std::byte* vertexRaw = reinterpret_cast<std::byte*>(vertices.data().get());
        std::byte* positionRaw = reinterpret_cast<std::byte*>(model->vertexPosition.data().get());
        //std::byte* normalRaw = reinterpret_cast<std::byte*>(model->vertexNormal.data().get());
        std::byte* uvRaw = reinterpret_cast<std::byte*>(model->vertexUv.data().get());

        for (uint32_t i = 0; i < vertices.getElementCount(); ++i) {
            std::memcpy(vertexRaw, positionRaw, 12);
            vertexRaw += 12;
            positionRaw += 12;
            //std::memcpy(vertexRaw, normalRaw, 12);
            vertexRaw += 16;
            //normalRaw += 12;
            std::memcpy(vertexRaw, uvRaw, 8);
            vertexRaw += 8;
            uvRaw += 8;
        }
    }

    std::cout << "write tangents into buffer\n";
    tangentSpaceMesh->getQuats(reinterpret_cast<math::quatf*>(vertices.data().get() + 12 / sizeof(decltype(vertices)::value_type)), vertices.getElementSize());
    geometry::TangentSpaceMesh::destroy(tangentSpaceMesh);

    std::cout << "num vertices = " << vertices.getElementCount() << "\n";
    std::cout << "vertex size = " << vertices.getElementSize() << "\n";
    std::cout << "allocation size = " << vertices.getAllocationSize() << "\n";

    std::cout << "num indices = " << model->surfaceIndex.getElementCount() << "\n";
    std::cout << "index size = " << model->surfaceIndex.getElementSize() << "\n";
    std::cout << "allocation size = " << model->surfaceIndex.getAllocationSize() << "\n";

    std::byte* vert = new std::byte[vertices.getAllocationSize()];    // FIXME: just for testing, this memory leaks.
    std::memcpy(vert, vertices.data().get(), vertices.getAllocationSize());

    auto vb = filament::VertexBuffer::Builder()
        .vertexCount(vertices.getElementCount())
        .bufferCount(1)
        .attribute(filament::VertexAttribute::POSITION, 0, filament::VertexBuffer::AttributeType::FLOAT3, 0, vertices.getElementSize())
        .attribute(filament::VertexAttribute::TANGENTS, 0, filament::VertexBuffer::AttributeType::FLOAT4, 12, vertices.getElementSize())
        //.normalized(filament::VertexAttribute::COLOR)
        .attribute(filament::VertexAttribute::UV0, 0, filament::VertexBuffer::AttributeType::FLOAT2, 28, vertices.getElementSize())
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
        .indexCount(model->surfaceIndex.getElementCount())
        .bufferType(filament::IndexBuffer::IndexType::USHORT)// FIXME: yet another issue to solve...
        .build(*engine_);
    filament::IndexBuffer::BufferDescriptor ibd(
        model->surfaceIndex.data().release(),
        model->surfaceIndex.getElementSize() * model->surfaceIndex.getElementCount(),
        [](void* buffer, size_t /*size*/, void* /*user*/) {
            delete[] static_cast<decltype(model->surfaceIndex)::value_type*>(buffer);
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
        stbi_set_flip_vertically_on_load(true);    // FIXME: need to investigate why, are the uv's wrong or is the image format wrong?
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
        auto material = filament::Material::Builder()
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
        .geometry(0, filament::RenderableManager::PrimitiveType::TRIANGLES, vb, ib, 0, model->surfaceIndex.getElementCount())
        .culling(false)
        .receiveShadows(true)
        .castShadows(true)
        .build(*engine_, renderable);

    PmxAsset asset;
    asset.renderable = renderable;
    asset.vert = vert;
    asset.stride = vertices.getElementSize();
    asset.count = vertices.getElementCount();
    return asset;
}

PmxAsset FilamentMmdLoader::createPmxAsset(const std::byte* bytes, size_t numBytes) {
    return {};
}
