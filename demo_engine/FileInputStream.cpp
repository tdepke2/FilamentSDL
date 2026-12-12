#include <FileInputStream.h>

#include <stdexcept>

FileInputStream::FileInputStream(const std::filesystem::path& filename) {
    if (!open(filename)) {
        auto u8filename = filename.u8string();
        throw std::runtime_error("\"" + std::string(u8filename.begin(), u8filename.end()) + "\": unable to open file.");
    }
}

bool FileInputStream::open(const std::filesystem::path& filename) {
    file_.open(filename, std::ios::binary);
    bufferSize_ = 0;
    bufferOffset_ = 0;
    return file_.is_open();
}

size_t FileInputStream::read(void* data, size_t size) {
    size_t initialRemaining = bufferSize_ - bufferOffset_;
    if (size <= initialRemaining) {
        // Data is completely within the buffer.
        std::memcpy(data, buffer_ + bufferOffset_, size);
        bufferOffset_ += size;
        return size;
    } else if (initialRemaining > 0) {
        // Only part of data is within the buffer.
        std::memcpy(data, buffer_ + bufferOffset_, initialRemaining);
        bufferSize_ = 0;
        bufferOffset_ = 0;
    }

    if (size < BUFFER_CAPACITY) {
        // Update buffer with fresh read, then copy portion to data.
        file_.read(buffer_, BUFFER_CAPACITY);
        bufferSize_ = file_.gcount();
        bufferOffset_ = std::min(size - initialRemaining, bufferSize_);
        std::memcpy(static_cast<char*>(data) + initialRemaining, buffer_, bufferOffset_);
        return bufferOffset_ + initialRemaining;
    } else {
        // Data is at least the size of the buffer, skip the buffer and read directly.
        file_.read(static_cast<char*>(data) + initialRemaining, size - initialRemaining);
        return file_.gcount() + initialRemaining;
    }
}

void FileInputStream::seek(size_t position) {
    size_t current = file_.tellg();
    if (current - position <= bufferSize_) {
        // Seek is within the buffer (we expect a size_t underflow to be much greater than the buffer size).
        bufferOffset_ = bufferSize_ - (current - position);
    } else {
        // Seek is either before or after the buffer.
        file_.seekg(position, std::ios::beg);
        bufferSize_ = 0;
        bufferOffset_ = 0;
    }
}

size_t FileInputStream::tell() {
    return static_cast<size_t>(file_.tellg()) - bufferSize_ + bufferOffset_;
}

size_t FileInputStream::getSize() {
    const auto position = file_.tellg();
    file_.seekg(0, std::ios::end);
    size_t size = file_.tellg();
    file_.seekg(position);
    return size;
}
