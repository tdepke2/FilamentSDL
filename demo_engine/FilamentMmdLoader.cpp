#include <FilamentMmdLoader.h>
#include <MmdLoader.h>

#include <filament/IndexBuffer.h>
#include <filament/Material.h>
#include <filament/RenderableManager.h>
#include <filament/VertexBuffer.h>
#include <utils/EntityManager.h>

#include <generated/resources/resources.h>

FilamentMmdLoader::FilamentMmdLoader(filament::Engine* engine) :
    engine_(engine) {
}

PmxAsset FilamentMmdLoader::createPmxAsset(const std::filesystem::path& filename) {
    auto model = std::make_unique<Model>(MmdLoader::loadPmx(filename));

    std::byte* vert = new std::byte[model->numVertices * model->vertexSize];    // FIXME: just for testing, this memory leaks.
    std::memcpy(vert, model->vertices.get(), model->numVertices * model->vertexSize);

    // FIXME: we probably want separate buffers from mmd loader, then interleave here after getting tangents.
    // FIXME: check out TangentSpaceMesh, it is newer than surface orientation.

    auto vb = filament::VertexBuffer::Builder()
        .vertexCount(model->numVertices)
        .bufferCount(1)
        .attribute(filament::VertexAttribute::POSITION, 0, filament::VertexBuffer::AttributeType::FLOAT3, 0, model->vertexSize)
        .attribute(filament::VertexAttribute::COLOR, 0, filament::VertexBuffer::AttributeType::FLOAT3, 12, model->vertexSize)
        //.normalized(filament::VertexAttribute::COLOR)
        .attribute(filament::VertexAttribute::UV0, 0, filament::VertexBuffer::AttributeType::FLOAT2, 24, model->vertexSize)
        .build(*engine_);
    filament::VertexBuffer::BufferDescriptor vbd(
        model->vertices.release(),
        model->numVertices * model->vertexSize,    // FIXME: this is not the real size of the buffer.
        [](void* buffer, size_t /*size*/, void* /*user*/) {
            delete[] static_cast<ByteAligned4*>(buffer);
        }, nullptr
    );
    vb->setBufferAt(*engine_, 0, std::move(vbd));

    auto ib = filament::IndexBuffer::Builder()
        .indexCount(model->numSurfaces)
        .bufferType(filament::IndexBuffer::IndexType::USHORT)// FIXME: yet another issue to solve...
        .build(*engine_);
    filament::IndexBuffer::BufferDescriptor ibd(
        model->surfaces.release(),
        model->numSurfaces * model->surfaceSize,
        [](void* buffer, size_t /*size*/, void* /*user*/) {
            delete[] static_cast<ByteAligned4*>(buffer);
        }, nullptr
    );
    ib->setBuffer(*engine_, std::move(ibd));

    auto mat = filament::Material::Builder()
        .package(RESOURCES_BAKEDCOLOR_DATA, RESOURCES_BAKEDCOLOR_SIZE)
        .build(*engine_);

    auto renderable = utils::EntityManager::get().create();
    filament::RenderableManager::Builder(1)
        .boundingBox({{ -1, -1, -1 }, { 1, 1, 1 }})
        .material(0, mat->getDefaultInstance())
        .geometry(0, filament::RenderableManager::PrimitiveType::TRIANGLES, vb, ib, 0, model->numSurfaces)
        .culling(false)
        .receiveShadows(true)
        .castShadows(true)
        .build(*engine_, renderable);

    PmxAsset asset;
    asset.renderable = renderable;
    asset.vert = vert;
    asset.stride = model->vertexSize;
    asset.count = model->numVertices;
    return asset;
}

PmxAsset FilamentMmdLoader::createPmxAsset(const std::byte* bytes, size_t numBytes) {
    return {};
}
