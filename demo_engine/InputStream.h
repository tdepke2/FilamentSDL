#pragma once

// Simpler version of std::istream, based off of SFML InputStream.
class InputStream {
public:
    virtual ~InputStream() = default;

    virtual size_t read(void* data, size_t size) = 0;
    virtual void seek(size_t position) = 0;
    virtual size_t tell() = 0;
    virtual size_t getSize() = 0;

    template<typename T>
    inline T read();
};

template<typename T>
inline T InputStream::read() {
    T v;
    read(&v, sizeof(v));
    return v;
}
