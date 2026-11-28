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
    //std::span<uint8_t> a(reinterpret_cast<uint8_t*>(name.data()), name.length() * 2);

    const char x[] = "初音ミク";
    std::string name2 = x;
    //std::span<uint8_t> b(reinterpret_cast<uint8_t*>(nameEn.data()), nameEn.length() * 2);

    // FIXME: need to set locale?
    /*std::locale currentLocale;
    fmt::print("current locale is: {}\n", currentLocale.name());
    std::locale::global(std::locale("en_US.UTF-8"));
    fmt::print("current locale is: {}\n", std::locale().name());
    fmt::print("MB_CUR_MAX = {}\n", MB_CUR_MAX);
    std::string out(MB_CUR_MAX, '\0');
    std::mbstate_t mbstate{};
    auto ret = std::c16rtomb(out.data(), std::get<std::wstring>(name)[0], &mbstate);    // FIXME: we need to use char16_t now, no more wstring!
    fmt::print("chars written: {}\n", ret);

    std::locale::global(currentLocale);*/

    //fmt::print("name2 = \"{}\"\n", name2);
    //fmt::print("sizeof(x) = {}, name2.length() = {}\n", sizeof(x), name2.length());
    fmt::println("name = \"{}\"", name);
    fmt::println("nameEn = \"{}\"", nameEn);
    fmt::println("comment = \"{}\"", comment);
    fmt::println("commentEn = \"{}\"", commentEn);

    numVertices = stream.read<uint32_t>();
    const uint32_t positionNormalUvsSize = 12 + 12 + 8 + (16 * header->additionalUvs);
    const uint32_t boneIndicesSize = 4 * header->boneIndexSize;
    const uint32_t boneWeightsSize = 16;
    vertexSize = positionNormalUvsSize + boneIndicesSize + boneWeightsSize;

    // Allocate the minimum ByteAligned4 blocks to store the vertices.
    vertices = std::make_unique<ByteAligned4[]>((static_cast<size_t>(vertexSize) * numVertices + 3) / 4);
    std::byte* vertexRaw = reinterpret_cast<std::byte*>(vertices.get());
    for (uint32_t i = 0; i < numVertices; ++i) {
        // Read the position, normal, uv, and additional uvs.
        stream.read(vertexRaw, positionNormalUvsSize);
        vertexRaw += positionNormalUvsSize;

        // Read the weight deform (bone weights) and convert to BDEF4.
        auto deformType = static_cast<BoneDeform>(stream.read<uint8_t>());
        if (deformType == BoneDeform::BDEF1) {
            uint32_t index[4] = {0, 0, 0, 0};
            float weight[4] = {1, 0, 0, 0};
            stream.read(vertexRaw, header->boneIndexSize);
            std::memcpy(vertexRaw + header->boneIndexSize, index, 3 * header->boneIndexSize);
            vertexRaw += boneIndicesSize;

            std::memcpy(vertexRaw, weight, boneWeightsSize);
            vertexRaw += boneWeightsSize;
        } else if (deformType == BoneDeform::BDEF2 || deformType == BoneDeform::SDEF) {
            uint32_t index[4] = {0, 0, 0, 0};
            float weight[4] = {0, 0, 0, 0};
            stream.read(vertexRaw, header->boneIndexSize);
            stream.read(vertexRaw + header->boneIndexSize, header->boneIndexSize);
            std::memcpy(vertexRaw + 2 * header->boneIndexSize, index, 2 * header->boneIndexSize);
            vertexRaw += boneIndicesSize;

            weight[0] = stream.read<float>();
            weight[1] = 1.0f - weight[0];
            std::memcpy(vertexRaw, weight, boneWeightsSize);
            vertexRaw += boneWeightsSize;

            // Treat SDEF the same as BDEF2, just ignore the spherical deform info since we won't use it in the shaders.
            if (deformType == BoneDeform::SDEF) {
                float cR0R1[9] = {};
                stream.read(cR0R1, sizeof(cR0R1));
            }
        } else if (deformType == BoneDeform::BDEF4) {
            stream.read(vertexRaw, boneIndicesSize + boneWeightsSize);
            vertexRaw += boneIndicesSize + boneWeightsSize;
        } else {
            throw MmdLoadError(fmt::format("vertex {} has invalid deform type {}.", i, static_cast<unsigned int>(deformType)));
        }

        float edgeScale = stream.read<float>();
    }
    fmt::println("loaded all {} vertices!", numVertices);

    // FIXME: please test the various bone deform types above


    numSurfaces = stream.read<uint32_t>();
    surfaceSize = header->vertexIndexSize;
    surfaces = std::make_unique<ByteAligned4[]>((static_cast<size_t>(surfaceSize) * numSurfaces + 3) / 4);
    std::byte* surfaceRaw = reinterpret_cast<std::byte*>(surfaces.get());
    stream.read(surfaceRaw, static_cast<size_t>(surfaceSize) * numSurfaces);
    fmt::println("loaded all {} surfaces!", numSurfaces);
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
