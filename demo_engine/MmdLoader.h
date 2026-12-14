#pragma once

#include <cstddef>
#include <filesystem>
#include <stdexcept>

// Based on:
// https://gist.github.com/felixjones/f8a06bd48f9da9a4539f
// https://github.com/MMD-Blender/blender_mmd_tools

class MmdLoadError : public std::runtime_error {
public:
    MmdLoadError(const std::string& what) :
        std::runtime_error(what) {
    }
    MmdLoadError(const std::string& what, const std::filesystem::path& path) :
        // Convert path to u8string as path.string() will fail on MSVC if the path contains unicode chars.
        // https://github.com/microsoft/STL/issues/5093
        std::runtime_error("\"" + u8ToString(path.u8string()) + "\": " + what) {
    }
    ~MmdLoadError() override = default;
    MmdLoadError(const MmdLoadError& rhs) noexcept = default;
    MmdLoadError& operator=(const MmdLoadError& rhs) noexcept = default;

private:
    static std::string u8ToString(std::u8string&& str) {
        return {str.begin(), str.end()};
    }
};



struct Header;
struct TextReader;
class InputStream;

struct alignas(4) ByteAligned4 {
    std::byte b[4];
};

template<typename T = ByteAligned4>
class Buffer {
public:
    using value_type = T;

    Buffer() = default;
    Buffer(uint32_t elementSize, uint32_t elementCount) :
        elementSize_(elementSize), elementCount_(elementCount) {

        blockCount_ = (static_cast<size_t>(elementSize) * elementCount + sizeof(T) - 1) / sizeof(T);
        data_ = std::make_unique<T[]>(blockCount_);
    }

    std::unique_ptr<T[]>& data() {
        return data_;
    }
    size_t getAllocationSize() const {
        return blockCount_ * sizeof(T);
    }
    uint32_t getElementSize() const {
        return elementSize_;
    }
    uint32_t getElementCount() const {
        return elementCount_;
    }

private:
    std::unique_ptr<T[]> data_ = nullptr;
    size_t blockCount_ = 0;
    uint32_t elementSize_ = 0;
    uint32_t elementCount_ = 0;
};

struct Model {
    enum class BoneDeform : uint8_t {
        BDEF1 = 0,
        BDEF2 = 1,
        BDEF4 = 2,
        SDEF = 3,
    };

    Model(const Header& header, TextReader& textReader);

    void load(InputStream& stream);

    const Header* header;
    TextReader* textReader;
    std::string name, nameEn;
    std::string comment, commentEn;

    Buffer<> vertexPosition;
    Buffer<> vertexNormal;
    Buffer<> vertexUv;
    Buffer<> vertexAdditionalUvs;
    Buffer<> vertexBoneDeform;
    Buffer<> vertexEdgeScale;

    Buffer<> surfaceIndex;

    /*uint32_t numVertices;
    uint32_t numSurfaces;
    std::unique_ptr<ByteAligned4[]> vertices;
    uint32_t vertexSize;
    std::unique_ptr<ByteAligned4[]> surfaces;
    uint32_t surfaceSize;*/
};



class MmdLoader {
public:
    static Model loadPmx(const std::filesystem::path& filename);
    static void loadPmx(const std::byte* bytes, size_t numBytes);
    static void loadVmd();
};
