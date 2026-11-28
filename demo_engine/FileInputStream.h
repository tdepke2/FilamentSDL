#pragma once

#include <InputStream.h>

#include <filesystem>
#include <fstream>

class FileInputStream : public InputStream {
public:
    FileInputStream() = default;
    FileInputStream(const std::filesystem::path& filename);
    ~FileInputStream() override = default;

    bool open(const std::filesystem::path& filename);
    size_t read(void* data, size_t size) override;
    void seek(size_t position) override;
    size_t tell() override;
    size_t getSize() override;

private:
    std::ifstream file_;
};
