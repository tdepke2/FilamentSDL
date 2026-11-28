#include <FileInputStream.h>

#include <stdexcept>

FileInputStream::FileInputStream(const std::filesystem::path& filename) {
    if (!open(filename)) {
        auto u8filename = filename.u8string();
        throw std::runtime_error("\"" + std::string(u8filename.begin(), u8filename.end()) + "\": unable to open file.");
    }
}

// FIXME: do we want non-copy, move only?

bool FileInputStream::open(const std::filesystem::path& filename) {
    file_.open(filename, std::ios::binary);
    return file_.is_open();
}

size_t FileInputStream::read(void* data, size_t size) {
    file_.read(reinterpret_cast<char*>(data), size);
    return file_.gcount();
}

void FileInputStream::seek(size_t position) {
    file_.seekg(position, std::ios::beg);
}

size_t FileInputStream::tell() {
    return file_.tellg();
}

size_t FileInputStream::getSize() {
    const auto position = file_.tellg();
    file_.seekg(0, std::ios::end);
    size_t size = file_.tellg();
    file_.seekg(position);
    return size;
}
