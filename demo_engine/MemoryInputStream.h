#pragma once

#include <InputStream.h>

#include <cstddef>

class MemoryInputStream : public InputStream {
public:
    MemoryInputStream(const void* data, size_t size);
    ~MemoryInputStream() override = default;

    size_t read(void* data, size_t size) override;
    void seek(size_t position) override;
    size_t tell() override;
    size_t getSize() override;

private:
    const std::byte* data_ = nullptr;
    size_t size_ = 0;
    size_t offset_ = 0;
};
