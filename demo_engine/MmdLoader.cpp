#include <FileInputStream.h>
#include <MemoryInputStream.h>
#include <MmdLoader.h>

#include <cuchar>
#include <locale>
#include <spdlog/spdlog.h>

//namespace {

struct Header {
    enum class Encoding : uint8_t {
        UTF16LE = 0,
        UTF8 = 1,
    };

    void load(InputStream& stream);

    float version;

    Encoding encoding;
    uint8_t additionalUvs;
    uint8_t vertexIndexSize;
    uint8_t textureIndexSize;
    uint8_t materialIndexSize;
    uint8_t boneIndexSize;
    uint8_t morphIndexSize;
    uint8_t rigidIndexSize;
};

void Header::load(InputStream& stream) {
    // FIXME: assert size of header...

    char sig[4];
    stream.read(&sig, sizeof(sig));
    std::string_view sigString(sig, sizeof(sig));
    if (sigString != "PMX ") {
        throw MmdLoadError(fmt::format("file signature \"{}\" is invalid.", sigString));
    }

    version = stream.read<float>();
    if (version != 2.0f) {
        throw MmdLoadError(fmt::format("PMX version {} is not supported.", version));
        // FIXME: support version 2.1? it seems doable.
    }

    uint8_t numGlobals = stream.read<uint8_t>();
    if (numGlobals != 8) {
        throw MmdLoadError(fmt::format("expected global count of 8, got {}.", static_cast<unsigned int>(numGlobals)));
    }

    encoding = static_cast<Encoding>(stream.read<uint8_t>());
    additionalUvs = stream.read<uint8_t>();
    if (additionalUvs > 4) {
        throw MmdLoadError(fmt::format("expected additional UV count no more than 4, got {}.", static_cast<unsigned int>(additionalUvs)));
    }

    // Remaining code will assume a max of 4 byte index types, so confirm this here.
    auto ensureIndexSize = [&stream](uint8_t* indexType, std::string_view indexName) {
        *indexType = stream.read<uint8_t>();
        if (*indexType != 1 && *indexType != 2 && *indexType != 4) {
            throw MmdLoadError(fmt::format("expected {} index size either 1, 2, or 4, got {}.", indexName, static_cast<unsigned int>(*indexType)));
        }
    };

    ensureIndexSize(&vertexIndexSize, "vertex");
    ensureIndexSize(&textureIndexSize, "texture");
    ensureIndexSize(&materialIndexSize, "material");
    ensureIndexSize(&boneIndexSize, "bone");
    ensureIndexSize(&morphIndexSize, "morph");
    ensureIndexSize(&rigidIndexSize, "rigid body");
}

struct TextReader {
    TextReader(Header::Encoding encoding);
    ~TextReader();

    std::string read(InputStream& stream);

    std::locale originalLocale;
    Header::Encoding encoding;
};

TextReader::TextReader(Header::Encoding encoding) :
    originalLocale(),
    encoding(encoding) {

    if (encoding == Header::Encoding::UTF16LE) {
        std::locale::global(std::locale("en_US.UTF-8"));
        fmt::println("set locale to {}", std::locale().name());
    }
}

TextReader::~TextReader() {
    std::locale::global(originalLocale);
    fmt::println("set locale to {}", std::locale().name());
}

std::string TextReader::read(InputStream& stream) {
    // If the encoding is UTF-16, we convert the text into UTF-8 to return it.
    // UTF-16 is rather problematic to work with but unfortunately it is the
    // current standard for Windows encoding of filenames. For filenames that
    // contain non-ASCII chars this issue can be resolved with std::u8string:
    //
    // auto filename = std::filesystem::path(u8"pmx/初音ミク.pmx").make_preferred();
    // std::ifstream in(filename, std::ifstream::binary);
    //
    // You could do this with std::wstring (string literal L"") but again,
    // UTF-16 is a mess and the size of wchar_t is platform dependent.
    //
    // Note that there are other methods to do this UTF-16 to UTF-8 conversion,
    // like Windows API (gross!) or std::codecvt (deprecated in c++17). I also
    // found: https://github.com/nemtrif/utfcpp

    auto numBytes = stream.read<int>();
    if (numBytes < 0) {
        throw MmdLoadError(fmt::format("found text with a length of {} bytes.", numBytes));
    }

    if (encoding == Header::Encoding::UTF16LE) {
        if (numBytes % 2 != 0) {
            throw MmdLoadError(fmt::format("found text with {} bytes, but encoding is UTF-16 LE.", numBytes));
        }

        std::basic_string<char16_t> strUtf16(numBytes / 2, ' ');
        stream.read(strUtf16.data(), numBytes);
        std::string strUtf8;

        char multibyteChar[MB_LEN_MAX]{};
        std::mbstate_t mbstate{};
        for (char16_t c : strUtf16) {
            size_t count = std::c16rtomb(multibyteChar, c, &mbstate);
            if (count != static_cast<size_t>(-1)) {
                for (size_t i = 0; i < count; ++i) {
                    strUtf8.push_back(multibyteChar[i]);
                }
            } else {
                strUtf8.push_back('?');
                mbstate = std::mbstate_t{};
            }
        }

        return strUtf8;
    } else {
        std::string strUtf8(numBytes, ' ');
        stream.read(strUtf8.data(), numBytes);
        return strUtf8;
    }
}

struct Vertex {
    float position[3];
    float normal[3];
    float uv[2];
    //float additionalUvs[4 * header.additionalUvs];
    // header.boneIndexSize boneIndices[4];
    float boneWeights[4];

    // FIXME: delete this struct but we need to make a note about how to interpret the vertices.
};



// FIXME ByteAligned4 and Model def were moved from here into header.



Model::Model(const Header& header, TextReader& textReader) :
    header(&header),
    textReader(&textReader) {
}

void Model::load(InputStream& stream) {
    name = textReader->read(stream);
    nameEn = textReader->read(stream);
    comment = textReader->read(stream);
    commentEn = textReader->read(stream);

    fmt::println("name = \"{}\"", name);
    fmt::println("nameEn = \"{}\"", nameEn);
    fmt::println("comment = \"{}\"", comment);
    fmt::println("commentEn = \"{}\"", commentEn);

    uint32_t numVertices = stream.read<uint32_t>();
    vertexPosition = Buffer(12, numVertices);
    vertexNormal = Buffer(12, numVertices);
    vertexUv = Buffer(8, numVertices);
    if (header->additionalUvs > 0) {
        vertexAdditionalUvs = Buffer(16 * header->additionalUvs, numVertices);
    }
    const uint32_t boneIndicesSize = 4 * header->boneIndexSize;
    const uint32_t boneWeightsSize = 16;
    vertexBoneDeform = Buffer(boneIndicesSize + boneWeightsSize, numVertices);
    vertexEdgeScale = Buffer(4, numVertices);

    std::byte* positionRaw = reinterpret_cast<std::byte*>(vertexPosition.data().get());
    std::byte* normalRaw = reinterpret_cast<std::byte*>(vertexNormal.data().get());
    std::byte* uvRaw = reinterpret_cast<std::byte*>(vertexUv.data().get());
    std::byte* additionalUvsRaw = reinterpret_cast<std::byte*>(vertexAdditionalUvs.data().get());
    std::byte* boneDeformRaw = reinterpret_cast<std::byte*>(vertexBoneDeform.data().get());
    std::byte* edgeScaleRaw = reinterpret_cast<std::byte*>(vertexEdgeScale.data().get());
    for (uint32_t i = 0; i < numVertices; ++i) {
        // Read the position, normal, uv, and additional uvs.
        stream.read(positionRaw, vertexPosition.getElementSize());
        positionRaw += vertexPosition.getElementSize();

        stream.read(normalRaw, vertexNormal.getElementSize());
        normalRaw += vertexNormal.getElementSize();

        stream.read(uvRaw, vertexUv.getElementSize());
        uvRaw += vertexUv.getElementSize();

        /*float pos[3];
        std::memcpy(pos, positionRaw - 12, 12);
        float norm[3];
        std::memcpy(norm, normalRaw - 12, 12);
        float uv[2];
        std::memcpy(uv, uvRaw - 8, 8);
        fmt::println("p {}, {}, {}\t\tn {}, {}, {}\t\tuv {}, {}", pos[0], pos[1], pos[2], norm[0], norm[1], norm[2], uv[0], uv[1]);*/

        stream.read(additionalUvsRaw, vertexAdditionalUvs.getElementSize());
        additionalUvsRaw += vertexAdditionalUvs.getElementSize();

        // Read the weight deform (bone weights) and convert to BDEF4.
        auto deformType = static_cast<BoneDeform>(stream.read<uint8_t>());
        if (deformType == BoneDeform::BDEF1) {
            uint32_t index[4] = {0, 0, 0, 0};
            float weight[4] = {1, 0, 0, 0};
            stream.read(boneDeformRaw, header->boneIndexSize);
            std::memcpy(boneDeformRaw + header->boneIndexSize, index, 3 * header->boneIndexSize);
            std::memcpy(boneDeformRaw + boneIndicesSize, weight, boneWeightsSize);
        } else if (deformType == BoneDeform::BDEF2 || deformType == BoneDeform::SDEF) {
            uint32_t index[4] = {0, 0, 0, 0};
            float weight[4] = {0, 0, 0, 0};
            stream.read(boneDeformRaw, header->boneIndexSize);
            stream.read(boneDeformRaw + header->boneIndexSize, header->boneIndexSize);
            std::memcpy(boneDeformRaw + 2 * header->boneIndexSize, index, 2 * header->boneIndexSize);

            weight[0] = stream.read<float>();
            weight[1] = 1.0f - weight[0];
            std::memcpy(boneDeformRaw + boneIndicesSize, weight, boneWeightsSize);

            // Treat SDEF the same as BDEF2, just ignore the spherical deform info since we won't use it in the shaders.
            if (deformType == BoneDeform::SDEF) {
                float cR0R1[9] = {};
                stream.read(cR0R1, sizeof(cR0R1));
            }
        } else if (deformType == BoneDeform::BDEF4) {
            stream.read(boneDeformRaw, vertexBoneDeform.getElementSize());
        } else {
            throw MmdLoadError(fmt::format("vertex {} has invalid deform type {}.", i, static_cast<unsigned int>(deformType)));
        }
        boneDeformRaw += vertexBoneDeform.getElementSize();

        stream.read(edgeScaleRaw, vertexEdgeScale.getElementSize());
        edgeScaleRaw += vertexEdgeScale.getElementSize();
    }
    fmt::println("loaded all {} vertices!", numVertices);

    // FIXME: please test the various bone deform types above


    uint32_t numSurfaceIndices = stream.read<uint32_t>();
    if (header->vertexIndexSize == 2) {
        surfaceIndex = Buffer(header->vertexIndexSize, numSurfaceIndices);
        std::byte* surfaceRaw = reinterpret_cast<std::byte*>(surfaceIndex.data().get());
        stream.read(surfaceRaw, surfaceIndex.getElementSize() * numSurfaceIndices);
    } else if (header->vertexIndexSize == 1) {
        fmt::println("header->vertexIndexSize is {}, resizing...", header->vertexIndexSize);
        surfaceIndex = Buffer(2, numSurfaceIndices);
        std::byte* surfaceRaw = reinterpret_cast<std::byte*>(surfaceIndex.data().get());
        for (uint32_t i = 0; i < numSurfaceIndices; ++i) {
            stream.read(surfaceRaw, 1);
            surfaceRaw += 2;
        }
    } else {
        assert(false); // FIXME
    }


    /*surfaceSize = header->vertexIndexSize;
    surfaces = std::make_unique<ByteAligned4[]>((static_cast<size_t>(surfaceSize) * numSurfaces + 3) / 4);
    std::byte* surfaceRaw = reinterpret_cast<std::byte*>(surfaces.get());
    stream.read(surfaceRaw, static_cast<size_t>(surfaceSize) * numSurfaces);*/
    fmt::println("loaded all {} surface indices!", numSurfaceIndices);
}

Model loadPmx(InputStream& stream) {
    spdlog::info("MmdLoader::loadPmx() with {} bytes.", stream.getSize());

    Header header;
    header.load(stream);
    auto textReader = std::make_unique<TextReader>(header.encoding);
    Model model(header, *textReader);
    model.load(stream);
    textReader.reset();

    spdlog::info("mmd load done.");
    return model;    // FIXME: this probably isn't the right interface, just for testing.
}

//}

Model MmdLoader::loadPmx(const std::filesystem::path& filename) {
    try {
        FileInputStream stream(filename);
        return ::loadPmx(stream);
    } catch (MmdLoadError& ex) {
        throw MmdLoadError(ex.what(), filename);
    }
}

void MmdLoader::loadPmx(const std::byte* bytes, size_t numBytes) {
    MemoryInputStream stream(bytes, numBytes);
    ::loadPmx(stream);
}
