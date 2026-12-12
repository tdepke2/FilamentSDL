#include <FileInputStream.h>
#include <InputStream.h>

#include <array>
#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <filesystem>
#include <iostream>
#include <stdexcept>

const std::filesystem::path sampleFilename = u8"../blender_mmd_tools/samples/pmx/初音ミク.pmx";
const std::filesystem::path nonExistentFilename = "./non-existent-file.txt";



// Simple version of FileInputStream without the buffering.
class UnbufferedFileInputStream : public InputStream {
public:
    UnbufferedFileInputStream() = default;
    UnbufferedFileInputStream(const std::filesystem::path& filename) {
        if (!open(filename)) {
            auto u8filename = filename.u8string();
            throw std::runtime_error("\"" + std::string(u8filename.begin(), u8filename.end()) + "\": unable to open file.");
        }
    }
    ~UnbufferedFileInputStream() override = default;
    UnbufferedFileInputStream(const UnbufferedFileInputStream& rhs) = delete;
    UnbufferedFileInputStream(UnbufferedFileInputStream&& rhs) noexcept = default;
    UnbufferedFileInputStream& operator=(const UnbufferedFileInputStream& rhs) = delete;
    UnbufferedFileInputStream& operator=(UnbufferedFileInputStream&& rhs) noexcept = default;

    bool open(const std::filesystem::path& filename) {
        file_.open(filename, std::ios::binary);
        return file_.is_open();
    }
    size_t read(void* data, size_t size) override {
        file_.read(reinterpret_cast<char*>(data), size);
        return file_.gcount();
    }
    void seek(size_t position) override {
        file_.seekg(position, std::ios::beg);
    }
    size_t tell() override {
        return file_.tellg();
    }
    size_t getSize() override {
        const auto position = file_.tellg();
        file_.seekg(0, std::ios::end);
        size_t size = file_.tellg();
        file_.seekg(position);
        return size;
    }

private:
    std::ifstream file_;
};



TEST_CASE("Test open/close file", "[FileInputStream]") {
    FileInputStream buffered;
    UnbufferedFileInputStream unbuffered;

    SECTION("Open in ctor") {
        buffered = FileInputStream(sampleFilename);
        unbuffered = UnbufferedFileInputStream(sampleFilename);
        // The file must be at least a number of times the size of the buffer for the following tests.
        REQUIRE(buffered.getSize() > FileInputStream::BUFFER_CAPACITY * 8);
        REQUIRE(buffered.getSize() == unbuffered.getSize());
        std::cout << "file size = " << buffered.getSize() << "\n";

        REQUIRE_THROWS_WITH([&buffered]() {
            buffered = FileInputStream(nonExistentFilename);
        }(), Catch::Matchers::ContainsSubstring("unable to open file"));
        REQUIRE_THROWS_WITH([&unbuffered]() {
            unbuffered = UnbufferedFileInputStream(nonExistentFilename);
        }(), Catch::Matchers::ContainsSubstring("unable to open file"));
    }

    SECTION("Open with function") {
        REQUIRE(buffered.open(sampleFilename));
        REQUIRE(unbuffered.open(sampleFilename));
        uint64_t payload1 = 0, payload2 = 0;
        REQUIRE(buffered.read(&payload1, sizeof(uint64_t)) == sizeof(uint64_t));
        REQUIRE(unbuffered.read(&payload2, sizeof(uint64_t)) == sizeof(uint64_t));
        REQUIRE(payload1 == payload2);
        std::cout << "payload1 = " << payload1 << "\n";

        // Assign to default object to close, calling open after a file is already open is not allowed.
        buffered = FileInputStream();
        unbuffered = UnbufferedFileInputStream();

        REQUIRE_FALSE(buffered.open(nonExistentFilename));
        REQUIRE_FALSE(unbuffered.open(nonExistentFilename));

        REQUIRE(buffered.open(sampleFilename));
        REQUIRE(unbuffered.open(sampleFilename));
        payload1 = 0;
        REQUIRE(buffered.read(&payload1, sizeof(uint64_t)) == sizeof(uint64_t));
        REQUIRE(payload1 == payload2);
    }

    SECTION("Move preserves state") {
        FileInputStream buffered2(sampleFilename);
        UnbufferedFileInputStream unbuffered2(sampleFilename);
        uint64_t payload1 = 0, payload2 = 0;
        REQUIRE(buffered2.read(&payload1, sizeof(uint64_t)) == sizeof(uint64_t));
        REQUIRE(unbuffered2.read(&payload2, sizeof(uint64_t)) == sizeof(uint64_t));
        REQUIRE(payload1 == payload2);

        buffered = std::move(buffered2);
        unbuffered = std::move(unbuffered2);

        uint64_t payload3 = 0, payload4 = 0;
        REQUIRE(buffered.read(&payload3, sizeof(uint64_t)) == sizeof(uint64_t));
        REQUIRE(unbuffered.read(&payload4, sizeof(uint64_t)) == sizeof(uint64_t));
        REQUIRE(payload3 == payload4);
        REQUIRE(payload1 != payload3);
    }
}

template<typename T>
std::ostream& writeToStream(std::ostream& out, const T& data) {
    out << "{ " << std::hex << std::uppercase << std::setfill('0');
    for (size_t i = 0; i < sizeof(T); ++i) {
        out << std::setw(2) << static_cast<unsigned int>(*(reinterpret_cast<const std::byte*>(&data) + i)) << " ";
    }
    out << std::dec << std::nouppercase << std::setfill(' ') << "}\n";
    return out;
}

template<typename T, size_t N>
inline size_t readBytes(FileInputStream& buffered, UnbufferedFileInputStream& unbuffered, size_t* index = nullptr) {
    static_assert(N <= sizeof(T));
    T bufPayload{}, unbufPayload{};
    size_t bufLastRead = buffered.read(&bufPayload, N);
    size_t unbufLastRead = unbuffered.read(&unbufPayload, N);
    if (bufLastRead != unbufLastRead) {
        std::string s = (index == nullptr ? "" : ", i = " + std::to_string(*index));
        FAIL("bufLastRead (" << bufLastRead << ") != unbufLastRead (" << unbufLastRead << ")" << s);
    }
    if (bufPayload != unbufPayload) {
        std::string s = (index == nullptr ? "" : ", i = " + std::to_string(*index));
        std::cout << "bufPayload   = ";
        writeToStream(std::cout, bufPayload);
        std::cout << "unbufPayload = ";
        writeToStream(std::cout, unbufPayload);
        if constexpr (N < sizeof(T)) {
            std::cout << "(note that only first " << N << " bytes in payload are populated).\n";
        }
        FAIL("bufPayload != unbufPayload" << s);
    }
    return unbufLastRead;
}

TEST_CASE("Test buffered reads", "[FileInputStream]") {
    FileInputStream buffered(sampleFilename);
    UnbufferedFileInputStream unbuffered(sampleFilename);

    SECTION("Small reads for entire file") {
        size_t fileSize = buffered.getSize();
        size_t lastRead;
        size_t i = 0;
        do {
            lastRead = readBytes<uint64_t, 4>(buffered, unbuffered, &i);
            ++i;
        } while (lastRead == 4);
        REQUIRE((i - 1) * 4 + lastRead == fileSize);
    }

    SECTION("Mixed size reads") {
        constexpr auto bufferCap = FileInputStream::BUFFER_CAPACITY;
        // Buffer starts empty.
        readBytes<uint64_t, 1>(buffered, unbuffered);
        // Data is fully within the buffer.
        readBytes<uint64_t, 8>(buffered, unbuffered);
        // Data is partially in buffer, buffer repopulates.
        readBytes<std::array<std::byte, bufferCap>, bufferCap - 1>(buffered, unbuffered);
        readBytes<uint64_t, 3>(buffered, unbuffered);
        // Data is fully within the buffer, buffer will become empty.
        readBytes<std::array<std::byte, bufferCap>, bufferCap - 11>(buffered, unbuffered);
        // Buffer started empty again.
        readBytes<uint64_t, 5>(buffered, unbuffered);

        // Data is partially in buffer, buffer does not repopulate (data size equals buffer size).
        readBytes<std::array<std::byte, bufferCap>, bufferCap>(buffered, unbuffered);
        // Data not in buffer, skip buffer again (data size greater than buffer size).
        readBytes<std::array<std::byte, bufferCap + 1>, bufferCap + 1>(buffered, unbuffered);
        // Buffer started empty again.
        readBytes<uint64_t, 7>(buffered, unbuffered);
    }

    SECTION("Buffer-sized reads for entire file") {
        constexpr auto bufferCap = FileInputStream::BUFFER_CAPACITY;
        size_t fileSize = buffered.getSize();
        size_t lastRead;
        size_t i = 0;
        do {
            lastRead = readBytes<std::array<std::byte, bufferCap>, bufferCap>(buffered, unbuffered, &i);
            ++i;
        } while (lastRead == bufferCap);
        REQUIRE((i - 1) * bufferCap + lastRead == fileSize);
    }
}

template<typename T>
T readPayload(FileInputStream& buffered, UnbufferedFileInputStream& unbuffered) {
    T payload1 = 0, payload2 = 0;
    REQUIRE(buffered.read(&payload1, sizeof(T)) == sizeof(T));
    REQUIRE(unbuffered.read(&payload2, sizeof(T)) == sizeof(T));
    REQUIRE(payload1 == payload2);
    return payload1;
}

TEST_CASE("Test seek/tell", "[FileInputStream]") {
    FileInputStream buffered(sampleFilename);
    UnbufferedFileInputStream unbuffered(sampleFilename);

    SECTION("Seek forward and back") {
        buffered.seek(5);
        unbuffered.seek(5);
        REQUIRE(buffered.tell() == 5);
        REQUIRE(unbuffered.tell() == 5);

        uint64_t payload1 = readPayload<uint64_t>(buffered, unbuffered);

        REQUIRE(buffered.tell() == 5 + sizeof(uint64_t));
        REQUIRE(unbuffered.tell() == 5 + sizeof(uint64_t));

        REQUIRE(payload1 != readPayload<uint64_t>(buffered, unbuffered));

        REQUIRE(buffered.tell() == 5 + 2 * sizeof(uint64_t));
        REQUIRE(unbuffered.tell() == 5 + 2 * sizeof(uint64_t));

        buffered.seek(0);
        unbuffered.seek(0);
        REQUIRE(buffered.tell() == 0);
        REQUIRE(unbuffered.tell() == 0);

        REQUIRE(payload1 != readPayload<uint64_t>(buffered, unbuffered));

        REQUIRE(buffered.tell() == sizeof(uint64_t));
        REQUIRE(unbuffered.tell() == sizeof(uint64_t));
    }

    SECTION("Seek is within buffer, and after buffer") {
        constexpr auto bufferCap = FileInputStream::BUFFER_CAPACITY;

        uint64_t payload1 = readPayload<uint64_t>(buffered, unbuffered);

        buffered.seek(7);
        unbuffered.seek(7);
        REQUIRE(buffered.tell() == 7);
        REQUIRE(unbuffered.tell() == 7);

        uint64_t payload2 = readPayload<uint64_t>(buffered, unbuffered);
        REQUIRE(payload1 != payload2);

        buffered.seek(bufferCap);
        unbuffered.seek(bufferCap);
        REQUIRE(buffered.tell() == bufferCap);
        REQUIRE(unbuffered.tell() == bufferCap);

        uint64_t payload3 = readPayload<uint64_t>(buffered, unbuffered);
        REQUIRE(payload1 != payload3);

        buffered.seek(bufferCap);
        unbuffered.seek(bufferCap);
        REQUIRE(buffered.tell() == bufferCap);
        REQUIRE(unbuffered.tell() == bufferCap);

        REQUIRE(payload3 == readPayload<uint64_t>(buffered, unbuffered));


        buffered.seek(7);
        unbuffered.seek(7);
        REQUIRE(buffered.tell() == 7);
        REQUIRE(unbuffered.tell() == 7);

        REQUIRE(payload2 == readPayload<uint64_t>(buffered, unbuffered));

        buffered.seek(8 + bufferCap);
        unbuffered.seek(8 + bufferCap);
        REQUIRE(buffered.tell() == 8 + bufferCap);
        REQUIRE(unbuffered.tell() == 8 + bufferCap);

        readPayload<uint64_t>(buffered, unbuffered);
    }
}

template<typename T, size_t N>
void testPerformance() {
    T fileStream(sampleFilename);
    size_t lastRead;
    do {
        std::array<std::byte, N> payload{};
        lastRead = fileStream.read(&payload, N);
    } while (lastRead == N);
}

TEST_CASE("Test performance", "[!benchmark][FileInputStream]") {
    BENCHMARK("FileInputStream with 4 byte reads") {
        return testPerformance<FileInputStream, 4>();
    };
    BENCHMARK("UnbufferedFileInputStream with 4 byte reads") {
        return testPerformance<UnbufferedFileInputStream, 4>();
    };

    BENCHMARK("FileInputStream with 32 byte reads") {
        return testPerformance<FileInputStream, 32>();
    };
    BENCHMARK("UnbufferedFileInputStream with 32 byte reads") {
        return testPerformance<UnbufferedFileInputStream, 32>();
    };
}
