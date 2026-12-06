#pragma once

#include <filament/Engine.h>
#include <filament/Material.h>
#include <filament/RenderableManager.h>
#include <filament/VertexBuffer.h>
#include <math/vec3.h>
#include <utils/EntityManager.h>

#include <generated/resources/resources.h>

namespace math = filament::math;

class DebugNormals {
private:
    struct Private {
        explicit Private() = default;
    };

public:
    struct Normal {
        math::float3 position;
        math::float3 color;
    };
    static_assert(sizeof(Normal) == 24, "expected struct to be packed.");

    static std::unique_ptr<DebugNormals> create(filament::Engine* engine, const std::byte* vertices, const std::byte* normals, size_t stride, size_t count) {
        return std::make_unique<DebugNormals>(Private(), engine, vertices, normals, stride, count);
    }
    DebugNormals(Private, filament::Engine* engine, const std::byte* vertices, const std::byte* normals, size_t stride, size_t count) :
        engine_(engine) {

        auto normalBuf = std::make_unique<Normal[]>(count * 2);
        for (size_t i = 0; i < count; ++i) {
            math::float3 pos, norm;
            std::memcpy(&pos.x, vertices, sizeof(math::float3));
            std::memcpy(&norm.x, normals, sizeof(math::float3));
            vertices += stride;
            normals += stride;

            normalBuf[i * 2].position = pos;
            normalBuf[i * 2].color = math::float3(1.0f, 1.0f, 0.0f);
            normalBuf[i * 2 + 1].position = pos + norm * 0.2;
            normalBuf[i * 2 + 1].color = math::float3(1.0f, 1.0f, 0.0f);
        }

        vb_ = filament::VertexBuffer::Builder()
            .vertexCount(count * 2)
            .bufferCount(1)
            .attribute(filament::VertexAttribute::POSITION, 0, filament::VertexBuffer::AttributeType::FLOAT3, 0, sizeof(Normal))
            .attribute(filament::VertexAttribute::COLOR, 0, filament::VertexBuffer::AttributeType::FLOAT3, 12, sizeof(Normal))
            .build(*engine_);
        filament::VertexBuffer::BufferDescriptor vbd(
            normalBuf.release(),
            count * 2 * sizeof(Normal),
            [](void* buffer, size_t /*size*/, void* /*user*/) {
                delete[] static_cast<Normal*>(buffer);
            }, nullptr
        );
        vb_->setBufferAt(*engine_, 0, std::move(vbd));

        mat_ = filament::Material::Builder()
            .package(RESOURCES_BAKEDCOLOR_DATA, RESOURCES_BAKEDCOLOR_SIZE)
            .build(*engine_);

        renderable_ = utils::EntityManager::get().create();
        filament::RenderableManager::Builder(1)
            .boundingBox({{ -1, -1, -1 }, { 1, 1, 1 }})
            .material(0, mat_->getDefaultInstance())
            .geometry(0, filament::RenderableManager::PrimitiveType::LINES, vb_, 0, count * 2)
            .culling(false)
            .receiveShadows(false)
            .castShadows(false)
            .build(*engine_, renderable_);
    }
    ~DebugNormals() {
        engine_->destroy(renderable_);
        engine_->destroy(mat_);
        engine_->destroy(vb_);
    }

    utils::Entity getRenderable() const {
        return renderable_;
    }

private:
    filament::Engine* engine_;
    filament::VertexBuffer* vb_;
    filament::Material* mat_;
    utils::Entity renderable_;
};
