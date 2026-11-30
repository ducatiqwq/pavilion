#include "core/image.h"
#include "core/spectrum.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>

namespace pt {

static Vec3 aces_filmic(const Vec3& x) {
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;
    auto f = [&](float v) {
        return clampf((v * (a * v + b)) / (v * (c * v + d) + e), 0.0f, 1.0f);
    };
    return {f(x.x), f(x.y), f(x.z)};
}

Vec3 tonemap_pixel(const Vec3& lin_rgb, float exposure, ToneMapMode mode) {
    Vec3 c = vmax(lin_rgb * exposure, Vec3(0.0f));
    if (!c.is_finite()) c = Vec3(0.0f);
    if (mode == ToneMapMode::ACES) {
        c = aces_filmic(c);
    } else if (mode == ToneMapMode::Reinhard) {
        c = Vec3(c.x / (1.0f + c.x), c.y / (1.0f + c.y), c.z / (1.0f + c.z));
    } else {
        c = vclamp(c, 0.0f, 1.0f);
    }
    return linear_to_srgb(c);
}

static bool read_pfm_header(std::ifstream& f, std::string& magic, int& w, int& h, float& scale) {
    if (!(f >> magic >> w >> h >> scale)) return false;
    // Consume single trailing newline/whitespace after scale
    int ch = f.get();
    if (ch == '\r') f.get();
    return (w > 0 && h > 0);
}

static float swap_endian_f32(float v) {
    uint32_t u;
    std::memcpy(&u, &v, 4);
    u = ((u & 0x000000FFu) << 24) | ((u & 0x0000FF00u) << 8) |
        ((u & 0x00FF0000u) >> 8)  | ((u & 0xFF000000u) >> 24);
    std::memcpy(&v, &u, 4);
    return v;
}

bool Image::load_pfm(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::string magic;
    int w = 0, h = 0;
    float scale = 0.0f;
    if (!read_pfm_header(f, magic, w, h, scale)) return false;
    bool big_endian = (scale > 0.0f);
    width = w;
    height = h;
    pixels.resize(static_cast<size_t>(w) * h);

    if (magic == "PF") {
        std::vector<float> row(static_cast<size_t>(w) * 3);
        for (int y = h - 1; y >= 0; --y) {
            f.read(reinterpret_cast<char*>(row.data()), static_cast<std::streamsize>(row.size() * sizeof(float)));
            if (!f) return false;
            if (big_endian) {
                for (float& v : row) v = swap_endian_f32(v);
            }
            for (int x = 0; x < w; ++x) {
                at(x, y) = Vec3(row[3 * x], row[3 * x + 1], row[3 * x + 2]);
            }
        }
        return true;
    } else if (magic == "Pf") {
        std::vector<float> row(static_cast<size_t>(w));
        for (int y = h - 1; y >= 0; --y) {
            f.read(reinterpret_cast<char*>(row.data()), static_cast<std::streamsize>(row.size() * sizeof(float)));
            if (!f) return false;
            if (big_endian) {
                for (float& v : row) v = swap_endian_f32(v);
            }
            for (int x = 0; x < w; ++x) {
                at(x, y) = Vec3(row[x]);
            }
        }
        return true;
    }
    return false;
}

bool GrayImage::load_pfm(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::string magic;
    int w = 0, h = 0;
    float scale = 0.0f;
    if (!read_pfm_header(f, magic, w, h, scale)) return false;
    bool big_endian = (scale > 0.0f);
    width = w;
    height = h;
    pixels.resize(static_cast<size_t>(w) * h);

    if (magic == "Pf") {
        std::vector<float> row(static_cast<size_t>(w));
        for (int y = h - 1; y >= 0; --y) {
            f.read(reinterpret_cast<char*>(row.data()), static_cast<std::streamsize>(row.size() * sizeof(float)));
            if (!f) return false;
            if (big_endian) {
                for (float& v : row) v = swap_endian_f32(v);
            }
            for (int x = 0; x < w; ++x) at(x, y) = row[x];
        }
        return true;
    } else if (magic == "PF") {
        std::vector<float> row(static_cast<size_t>(w) * 3);
        for (int y = h - 1; y >= 0; --y) {
            f.read(reinterpret_cast<char*>(row.data()), static_cast<std::streamsize>(row.size() * sizeof(float)));
            if (!f) return false;
            if (big_endian) {
                for (float& v : row) v = swap_endian_f32(v);
            }
            for (int x = 0; x < w; ++x) {
                at(x, y) = Vec3(row[3 * x], row[3 * x + 1], row[3 * x + 2]).luminance();
            }
        }
        return true;
    }
    return false;
}

// Radiance RGBE (.hdr) reader supporting both uncompressed and adaptive RLE scanlines
bool Image::load_hdr(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::string line;
    int w = 0, h = 0;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) break;
    }
    if (!std::getline(f, line)) return false;
    if (std::sscanf(line.c_str(), "-Y %d +X %d", &h, &w) != 2) return false;
    width = w;
    height = h;
    pixels.assign(static_cast<size_t>(w) * h, Vec3(0.0f));

    std::vector<uint8_t> scanline(static_cast<size_t>(w) * 4);
    for (int y = 0; y < h; ++y) {
        uint8_t hdr4[4];
        if (!f.read(reinterpret_cast<char*>(hdr4), 4)) return false;
        if (hdr4[0] == 2 && hdr4[1] == 2 && (hdr4[2] & 0x80) == 0 &&
            (((int)hdr4[2] << 8) | hdr4[3]) == w) {
            // New RLE format: 4 channels stored separately
            for (int ch = 0; ch < 4; ++ch) {
                int x = 0;
                while (x < w) {
                    uint8_t count = static_cast<uint8_t>(f.get());
                    if (count > 128) {
                        int run = count - 128;
                        uint8_t val = static_cast<uint8_t>(f.get());
                        for (int k = 0; k < run && x < w; ++k, ++x) scanline[4 * x + ch] = val;
                    } else {
                        for (int k = 0; k < count && x < w; ++k, ++x)
                            scanline[4 * x + ch] = static_cast<uint8_t>(f.get());
                    }
                }
            }
        } else {
            // Uncompressed scanline
            scanline[0] = hdr4[0]; scanline[1] = hdr4[1];
            scanline[2] = hdr4[2]; scanline[3] = hdr4[3];
            if (w > 1) {
                f.read(reinterpret_cast<char*>(scanline.data() + 4), static_cast<std::streamsize>((w - 1) * 4));
            }
        }
        for (int x = 0; x < w; ++x) {
            uint8_t r = scanline[4 * x + 0];
            uint8_t g = scanline[4 * x + 1];
            uint8_t b = scanline[4 * x + 2];
            uint8_t e = scanline[4 * x + 3];
            if (e == 0) {
                at(x, y) = Vec3(0.0f);
            } else {
                float sc = std::ldexp(1.0f, static_cast<int>(e) - 136);
                at(x, y) = Vec3((r + 0.5f) * sc, (g + 0.5f) * sc, (b + 0.5f) * sc);
            }
        }
    }
    return true;
}

bool Image::load_ppm(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::string magic;
    int w = 0, h = 0, maxv = 255;
    if (!(f >> magic) || magic != "P6") return false;
    auto skip_ws_comments = [&]() {
        f >> std::ws;
        while (f.peek() == '#') {
            std::string dummy;
            std::getline(f, dummy);
            f >> std::ws;
        }
    };
    skip_ws_comments(); f >> w;
    skip_ws_comments(); f >> h;
    skip_ws_comments(); f >> maxv;
    f.get();
    if (w <= 0 || h <= 0) return false;
    width = w; height = h;
    pixels.resize(static_cast<size_t>(w) * h);
    std::vector<uint8_t> buf(static_cast<size_t>(w) * h * 3);
    f.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    float inv = 1.0f / static_cast<float>(maxv);
    for (size_t i = 0; i < pixels.size(); ++i) {
        Vec3 srgb(buf[3 * i] * inv, buf[3 * i + 1] * inv, buf[3 * i + 2] * inv);
        pixels[i] = srgb_to_linear(srgb);
    }
    return true;
}

bool Image::load_auto(const std::string& path) {
    auto ends_with = [&](const char* suf) {
        size_t n = std::strlen(suf);
        return path.size() >= n && path.compare(path.size() - n, n, suf) == 0;
    };
    if (ends_with(".pfm") || ends_with(".PFM")) return load_pfm(path);
    if (ends_with(".hdr") || ends_with(".HDR")) return load_hdr(path);
    if (ends_with(".ppm") || ends_with(".PPM")) return load_ppm(path);
    return load_pfm(path);
}

bool Image::save_pfm(const std::string& path) const {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f << "PF\n" << width << " " << height << "\n-1.0\n";
    std::vector<float> row(static_cast<size_t>(width) * 3);
    for (int y = height - 1; y >= 0; --y) {
        for (int x = 0; x < width; ++x) {
            const Vec3& c = at(x, y);
            row[3 * x + 0] = std::isfinite(c.x) ? c.x : 0.0f;
            row[3 * x + 1] = std::isfinite(c.y) ? c.y : 0.0f;
            row[3 * x + 2] = std::isfinite(c.z) ? c.z : 0.0f;
        }
        f.write(reinterpret_cast<const char*>(row.data()), static_cast<std::streamsize>(row.size() * sizeof(float)));
    }
    return f.good();
}

bool Image::save_ppm(const std::string& path, float exposure, ToneMapMode tm) const {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f << "P6\n" << width << " " << height << "\n255\n";
    std::vector<uint8_t> buf(static_cast<size_t>(width) * height * 3);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            Vec3 c = tonemap_pixel(at(x, y), exposure, tm);
            size_t idx = (static_cast<size_t>(y) * width + x) * 3;
            buf[idx + 0] = static_cast<uint8_t>(clampf(c.x * 255.0f + 0.5f, 0.0f, 255.0f));
            buf[idx + 1] = static_cast<uint8_t>(clampf(c.y * 255.0f + 0.5f, 0.0f, 255.0f));
            buf[idx + 2] = static_cast<uint8_t>(clampf(c.z * 255.0f + 0.5f, 0.0f, 255.0f));
        }
    }
    f.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    return f.good();
}

// --- Zero-dependency standard PNG writer (RFC 1951 stored DEFLATE + CRC32 + Adler32) ---
static uint32_t crc32_compute(const uint8_t* data, size_t len) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t n = 0; n < 256; ++n) {
            uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
            table[n] = c;
        }
        init = true;
    }
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < len; ++i) c = table[(c ^ data[i]) & 0xffu] ^ (c >> 8);
    return c ^ 0xffffffffu;
}

static void push_be32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xff));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xff));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xff));
    out.push_back(static_cast<uint8_t>(v & 0xff));
}

static void write_png_chunk(std::vector<uint8_t>& out, const char type[4], const std::vector<uint8_t>& payload) {
    push_be32(out, static_cast<uint32_t>(payload.size()));
    size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), payload.begin(), payload.end());
    uint32_t crc = crc32_compute(out.data() + start, 4 + payload.size());
    push_be32(out, crc);
}

bool Image::save_png(const std::string& path, float exposure, ToneMapMode tm) const {
    if (empty()) return false;

    // Build raw filtered scanlines (filter type 0 = None)
    size_t row_bytes = 1 + static_cast<size_t>(width) * 3;
    std::vector<uint8_t> raw(row_bytes * height);
    for (int y = 0; y < height; ++y) {
        uint8_t* dst = raw.data() + static_cast<size_t>(y) * row_bytes;
        dst[0] = 0;
        for (int x = 0; x < width; ++x) {
            Vec3 c = tonemap_pixel(at(x, y), exposure, tm);
            dst[1 + 3 * x + 0] = static_cast<uint8_t>(clampf(c.x * 255.0f + 0.5f, 0.0f, 255.0f));
            dst[1 + 3 * x + 1] = static_cast<uint8_t>(clampf(c.y * 255.0f + 0.5f, 0.0f, 255.0f));
            dst[1 + 3 * x + 2] = static_cast<uint8_t>(clampf(c.z * 255.0f + 0.5f, 0.0f, 255.0f));
        }
    }

    // Wrap raw scanlines in valid zlib stream with stored DEFLATE blocks (max 65535 bytes/block)
    std::vector<uint8_t> zstream;
    zstream.reserve(raw.size() + (raw.size() / 65535 + 2) * 5 + 6);
    zstream.push_back(0x78); // CMF: DEFLATE, 32K window
    zstream.push_back(0x01); // FLG: no preset dict, FCHECK valid (0x7801 % 31 == 0)

    uint32_t s1 = 1, s2 = 0;
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t chunk = std::min<size_t>(65535, raw.size() - pos);
        bool is_last = (pos + chunk == raw.size());
        zstream.push_back(is_last ? 0x01 : 0x00); // BFINAL + BTYPE=00 (stored)
        uint16_t len16 = static_cast<uint16_t>(chunk);
        uint16_t nlen16 = static_cast<uint16_t>(~len16);
        zstream.push_back(static_cast<uint8_t>(len16 & 0xff));
        zstream.push_back(static_cast<uint8_t>((len16 >> 8) & 0xff));
        zstream.push_back(static_cast<uint8_t>(nlen16 & 0xff));
        zstream.push_back(static_cast<uint8_t>((nlen16 >> 8) & 0xff));
        zstream.insert(zstream.end(), raw.begin() + pos, raw.begin() + pos + chunk);
        for (size_t i = 0; i < chunk; ++i) {
            s1 += raw[pos + i];
            if (s1 >= 65521) s1 -= 65521;
            s2 += s1;
            if (s2 >= 65521) s2 -= 65521;
        }
        pos += chunk;
    }
    push_be32(zstream, (s2 << 16) | s1);

    // Assemble PNG file
    std::vector<uint8_t> png;
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    png.insert(png.end(), sig, sig + 8);

    std::vector<uint8_t> ihdr;
    push_be32(ihdr, static_cast<uint32_t>(width));
    push_be32(ihdr, static_cast<uint32_t>(height));
    ihdr.push_back(8); // bit depth
    ihdr.push_back(2); // color type: RGB
    ihdr.push_back(0); // compression
    ihdr.push_back(0); // filter
    ihdr.push_back(0); // interlace
    write_png_chunk(png, "IHDR", ihdr);
    write_png_chunk(png, "IDAT", zstream);
    write_png_chunk(png, "IEND", {});

    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    return f.good();
}

} // namespace pt
