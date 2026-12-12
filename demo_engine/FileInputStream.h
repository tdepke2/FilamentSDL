#pragma once

#include <InputStream.h>

#include <filesystem>
#include <fstream>

// Buffered file stream, optimized for small reads.
class FileInputStream : public InputStream {
public:
    static constexpr size_t BUFFER_CAPACITY = 4096;

    FileInputStream() = default;
    FileInputStream(const std::filesystem::path& filename);
    ~FileInputStream() override = default;
    FileInputStream(const FileInputStream& rhs) = delete;
    FileInputStream(FileInputStream&& rhs) noexcept = default;
    FileInputStream& operator=(const FileInputStream& rhs) = delete;
    FileInputStream& operator=(FileInputStream&& rhs) noexcept = default;

    bool open(const std::filesystem::path& filename);
    size_t read(void* data, size_t size) override;
    void seek(size_t position) override;
    size_t tell() override;
    size_t getSize() override;

private:
    std::ifstream file_;
    size_t bufferSize_ = 0;
    size_t bufferOffset_ = 0;
    char buffer_[BUFFER_CAPACITY];
};
