#include <MemoryInputStream.h>

#include <algorithm>
#include <cstring>
#include <stdexcept>

MemoryInputStream::MemoryInputStream(const void* data, size_t size) :
    data_(static_cast<const std::byte*>(data)),
    size_(size) {

    if (data == nullptr) {
        throw std::runtime_error("memory input stream is null.");
    }
}

size_t MemoryInputStream::read(void* data, size_t size) {
    const size_t count = std::min(size, size_ - offset_);
    if (count > 0) {
        std::memcpy(data, data_ + offset_, count);
        offset_ += count;
    }
    return count;
}

void MemoryInputStream::seek(size_t position) {
    offset_ = std::min(position, size_);
}

size_t MemoryInputStream::tell() {
    return offset_;
}

size_t MemoryInputStream::getSize() {
    return size_;
}
