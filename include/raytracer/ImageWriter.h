#ifndef IMAGE_WRITER_H
#define IMAGE_WRITER_H

// ---------------------------------------------------------------------------
// ImageWriter: save a rendered ARGB8888 buffer as PNG or binary PPM
// ---------------------------------------------------------------------------
// Dependency-free on purpose. The PNG uses "stored" (uncompressed) deflate
// blocks, which every PNG reader accepts, so there is no compressor to vendor.
// Files are therefore about width * height * 3 bytes; run them through any PNG
// optimizer if size matters.
// ---------------------------------------------------------------------------

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace rt_imageio {

namespace detail {

inline void put32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(uint8_t(v >> 24));
    out.push_back(uint8_t(v >> 16));
    out.push_back(uint8_t(v >> 8));
    out.push_back(uint8_t(v));
}

inline uint32_t crc32(const uint8_t* data, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) {
        c ^= data[i];
        for (int k = 0; k < 8; ++k)
            c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
    }
    return c ^ 0xFFFFFFFFu;
}

inline uint32_t adler32(const std::vector<uint8_t>& data) {
    uint32_t a = 1, b = 0;
    for (uint8_t v : data) {
        a = (a + v) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

inline void chunk(std::vector<uint8_t>& out, const char* type,
                  const std::vector<uint8_t>& body) {
    put32(out, uint32_t(body.size()));
    const size_t start = out.size();
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(type[i]));
    out.insert(out.end(), body.begin(), body.end());
    put32(out, crc32(out.data() + start, out.size() - start));
}

inline bool writeBytes(const std::string& path, const std::vector<uint8_t>& b) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    f.flush();
    return bool(f);
}

inline void putRGB(std::vector<uint8_t>& out, uint32_t argb) {
    out.push_back(uint8_t(argb >> 16));
    out.push_back(uint8_t(argb >> 8));
    out.push_back(uint8_t(argb));
}

} // namespace detail

inline bool writePPM(const std::string& path, const uint32_t* argb, int w, int h) {
    if (!argb || w <= 0 || h <= 0) return false;
    const std::string head = "P6\n" + std::to_string(w) + " " +
                             std::to_string(h) + "\n255\n";
    std::vector<uint8_t> out(head.begin(), head.end());
    const size_t count = size_t(w) * size_t(h);
    out.reserve(out.size() + count * 3);
    for (size_t i = 0; i < count; ++i) detail::putRGB(out, argb[i]);
    return detail::writeBytes(path, out);
}

inline bool writePNG(const std::string& path, const uint32_t* argb, int w, int h) {
    if (!argb || w <= 0 || h <= 0) return false;

    // Raw scanlines, each prefixed with filter type 0 (none).
    std::vector<uint8_t> raw;
    raw.reserve(size_t(h) * (size_t(w) * 3 + 1));
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);
        for (int x = 0; x < w; ++x)
            detail::putRGB(raw, argb[size_t(y) * size_t(w) + size_t(x)]);
    }

    // zlib stream made of stored blocks (at most 65535 bytes each).
    std::vector<uint8_t> z = {0x78, 0x01};
    for (size_t pos = 0; pos < raw.size();) {
        const size_t n = std::min<size_t>(65535, raw.size() - pos);
        z.push_back(pos + n == raw.size() ? 1 : 0);
        z.push_back(uint8_t(n));
        z.push_back(uint8_t(n >> 8));
        z.push_back(uint8_t(~n));
        z.push_back(uint8_t((~n) >> 8));
        z.insert(z.end(), raw.begin() + std::ptrdiff_t(pos),
                 raw.begin() + std::ptrdiff_t(pos + n));
        pos += n;
    }
    detail::put32(z, detail::adler32(raw));

    std::vector<uint8_t> ihdr;
    detail::put32(ihdr, uint32_t(w));
    detail::put32(ihdr, uint32_t(h));
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});   // 8-bit RGB, no interlace

    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    detail::chunk(out, "IHDR", ihdr);
    detail::chunk(out, "IDAT", z);
    detail::chunk(out, "IEND", {});
    return detail::writeBytes(path, out);
}

// Pick the format from the file extension (.ppm, anything else is PNG).
inline bool writeImage(const std::string& path, const uint32_t* argb, int w, int h) {
    const bool ppm = path.size() >= 4 &&
                     path.compare(path.size() - 4, 4, ".ppm") == 0;
    return ppm ? writePPM(path, argb, w, h) : writePNG(path, argb, w, h);
}

} // namespace rt_imageio

#endif // IMAGE_WRITER_H
