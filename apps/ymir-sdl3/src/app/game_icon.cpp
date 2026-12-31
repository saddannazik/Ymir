#include "game_icon.hpp"

#include <app/i18n.hpp>

#include <cmrc/cmrc.hpp>
#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <system_error>
#include <vector>

CMRC_DECLARE(Ymir_sdl3_rc);

namespace app {

namespace {

    struct Image {
        int w = 0;
        int h = 0;
        std::vector<float> px; // RGBA, premultiplied, 0..1
    };

    Image FromRGBA8(const unsigned char *data, int w, int h) {
        Image img{w, h, std::vector<float>(size_t(w) * h * 4)};
        for (size_t i = 0; i < size_t(w) * h; ++i) {
            const float a = data[i * 4 + 3] / 255.0f;
            img.px[i * 4 + 0] = data[i * 4 + 0] / 255.0f * a;
            img.px[i * 4 + 1] = data[i * 4 + 1] / 255.0f * a;
            img.px[i * 4 + 2] = data[i * 4 + 2] / 255.0f * a;
            img.px[i * 4 + 3] = a;
        }
        return img;
    }

    std::vector<unsigned char> ToRGBA8(const Image &img) {
        std::vector<unsigned char> out(size_t(img.w) * img.h * 4);
        for (size_t i = 0; i < size_t(img.w) * img.h; ++i) {
            const float a = img.px[i * 4 + 3];
            for (int c = 0; c < 3; ++c) {
                const float v = a > 0.0f ? img.px[i * 4 + c] / a : 0.0f;
                out[i * 4 + c] = static_cast<unsigned char>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
            }
            out[i * 4 + 3] = static_cast<unsigned char>(std::clamp(a, 0.0f, 1.0f) * 255.0f + 0.5f);
        }
        return out;
    }

    // Area-average resampling of the region (sx, sy, sw, sh) of src into a dw x dh image (good for shrinking)
    Image Resample(const Image &src, float sx, float sy, float sw, float sh, int dw, int dh) {
        Image dst{dw, dh, std::vector<float>(size_t(dw) * dh * 4, 0.0f)};
        const float fx = sw / dw;
        const float fy = sh / dh;
        for (int y = 0; y < dh; ++y) {
            const float y0 = sy + y * fy;
            const float y1 = y0 + fy;
            for (int x = 0; x < dw; ++x) {
                const float x0 = sx + x * fx;
                const float x1 = x0 + fx;
                std::array<float, 4> acc{};
                float total = 0.0f;
                for (int yy = std::max(0, int(std::floor(y0))); yy < std::min(src.h, int(std::ceil(y1))); ++yy) {
                    const float wy = std::min(y1, yy + 1.0f) - std::max(y0, float(yy));
                    for (int xx = std::max(0, int(std::floor(x0))); xx < std::min(src.w, int(std::ceil(x1))); ++xx) {
                        const float wx = std::min(x1, xx + 1.0f) - std::max(x0, float(xx));
                        const float wgt = wx * wy;
                        if (wgt <= 0.0f) {
                            continue;
                        }
                        const float *p = &src.px[(size_t(yy) * src.w + xx) * 4];
                        for (int c = 0; c < 4; ++c) {
                            acc[c] += p[c] * wgt;
                        }
                        total += wgt;
                    }
                }
                float *d = &dst.px[(size_t(y) * dw + x) * 4];
                for (int c = 0; c < 4; ++c) {
                    d[c] = total > 0.0f ? acc[c] / total : 0.0f;
                }
            }
        }
        return dst;
    }

    // Coverage (0..1) of a rounded rectangle at pixel (x, y), antialiased
    float RoundedRectCoverage(float x, float y, float rx0, float ry0, float rx1, float ry1, float radius) {
        const float px = x + 0.5f;
        const float py = y + 0.5f;
        const float cx = std::clamp(px, rx0 + radius, rx1 - radius);
        const float cy = std::clamp(py, ry0 + radius, ry1 - radius);
        const float dist = std::hypot(px - cx, py - cy) - radius;
        return std::clamp(0.5f - dist, 0.0f, 1.0f);
    }

    // Draws src over dst at (ox, oy)
    void Over(Image &dst, const Image &src, int ox, int oy) {
        for (int y = 0; y < src.h; ++y) {
            for (int x = 0; x < src.w; ++x) {
                const int dx = ox + x;
                const int dy = oy + y;
                if (dx < 0 || dy < 0 || dx >= dst.w || dy >= dst.h) {
                    continue;
                }
                const float *s = &src.px[(size_t(y) * src.w + x) * 4];
                float *d = &dst.px[(size_t(dy) * dst.w + dx) * 4];
                const float inv = 1.0f - s[3];
                for (int c = 0; c < 4; ++c) {
                    d[c] = s[c] + d[c] * inv;
                }
            }
        }
    }

    bool LoadFile(const std::filesystem::path &path, std::vector<unsigned char> &out) {
        std::ifstream in{path, std::ios::binary};
        if (!in) {
            return false;
        }
        out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        return !out.empty();
    }

    void AppendPNG(void *context, void *data, int size) {
        auto *out = static_cast<std::vector<unsigned char> *>(context);
        const auto *bytes = static_cast<const unsigned char *>(data);
        out->insert(out->end(), bytes, bytes + size);
    }

} // namespace

bool MakeGameIcon(const std::filesystem::path &coverPath, const std::filesystem::path &icoPath, std::string &error) {
    // ---- Cover: cut to a square from the middle, 256x256 with slightly rounded corners ----
    std::vector<unsigned char> file;
    if (!LoadFile(coverPath, file)) {
        error = TR("não foi possível ler a capa");
        return false;
    }
    int w = 0, h = 0, channels = 0;
    stbi_uc *pixels = stbi_load_from_memory(file.data(), static_cast<int>(file.size()), &w, &h, &channels, 4);
    if (!pixels || w <= 0 || h <= 0) {
        if (pixels) {
            stbi_image_free(pixels);
        }
        error = TR("a capa não é uma imagem válida");
        return false;
    }
    const Image cover = FromRGBA8(pixels, w, h);
    stbi_image_free(pixels);

    constexpr int kSize = 256;
    const float side = static_cast<float>(std::min(w, h));
    // Tall covers (US/European) are cut closer to the top, where the title usually is
    Image icon = Resample(cover, (w - side) * 0.5f, (h - side) * 0.15f, side, side, kSize, kSize);
    {
        const float radius = kSize * 0.08f;
        for (int y = 0; y < kSize; ++y) {
            for (int x = 0; x < kSize; ++x) {
                const float k = RoundedRectCoverage(float(x), float(y), 0.0f, 0.0f, float(kSize), float(kSize), radius);
                float *p = &icon.px[(size_t(y) * kSize + x) * 4];
                for (int c = 0; c < 4; ++c) {
                    p[c] *= k;
                }
            }
        }
    }

    // ---- Visionmir seal in the bottom right corner, on a white rounded square ----
    {
        auto embedfs = cmrc::Ymir_sdl3_rc::get_filesystem();
        if (embedfs.exists("images/visionmir.png")) {
            const cmrc::file seal = embedfs.open("images/visionmir.png");
            int sw = 0, sh = 0, sc = 0;
            stbi_uc *sp = stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(seal.begin()),
                                                static_cast<int>(seal.size()), &sw, &sh, &sc, 4);
            if (sp && sw > 0 && sh > 0) {
                const Image sealImg = FromRGBA8(sp, sw, sh);
                const int sealSize = static_cast<int>(kSize * 0.32f);
                const int border = std::max(3, kSize / 64);
                const int margin = kSize / 40;
                const int boxSize = sealSize + border * 2;
                const int bx = kSize - margin - boxSize;
                const int by = kSize - margin - boxSize;

                Image box{boxSize, boxSize, std::vector<float>(size_t(boxSize) * boxSize * 4, 0.0f)};
                const float boxRadius = boxSize * 0.24f;
                for (int y = 0; y < boxSize; ++y) {
                    for (int x = 0; x < boxSize; ++x) {
                        const float k = RoundedRectCoverage(float(x), float(y), 0.0f, 0.0f, float(boxSize),
                                                            float(boxSize), boxRadius);
                        float *p = &box.px[(size_t(y) * boxSize + x) * 4];
                        p[0] = p[1] = p[2] = p[3] = k; // white
                    }
                }
                Over(icon, box, bx, by);
                Image small = Resample(sealImg, 0.0f, 0.0f, float(sw), float(sh), sealSize, sealSize);
                // the seal with rounded corners too, inside the white border
                const float sealRadius = sealSize * 0.2f;
                for (int y = 0; y < sealSize; ++y) {
                    for (int x = 0; x < sealSize; ++x) {
                        const float k = RoundedRectCoverage(float(x), float(y), 0.0f, 0.0f, float(sealSize),
                                                            float(sealSize), sealRadius);
                        float *p = &small.px[(size_t(y) * sealSize + x) * 4];
                        for (int c = 0; c < 4; ++c) {
                            p[c] *= k;
                        }
                    }
                }
                Over(icon, small, bx + border, by + border);
            }
            if (sp) {
                stbi_image_free(sp);
            }
        }
    }

    // ---- .ico with PNG images (256, 48, 32, 16) ----
    static constexpr int kSizes[] = {256, 48, 32, 16};
    std::vector<std::vector<unsigned char>> pngs;
    for (int size : kSizes) {
        const Image img = size == kSize ? icon : Resample(icon, 0.0f, 0.0f, float(kSize), float(kSize), size, size);
        const auto rgba = ToRGBA8(img);
        std::vector<unsigned char> png;
        if (!stbi_write_png_to_func(AppendPNG, &png, size, size, 4, rgba.data(), size * 4) || png.empty()) {
            error = TR("não foi possível montar o ícone");
            return false;
        }
        pngs.push_back(std::move(png));
    }

    std::vector<unsigned char> ico;
    auto put16 = [&](uint16_t v) {
        ico.push_back(static_cast<unsigned char>(v & 0xFF));
        ico.push_back(static_cast<unsigned char>(v >> 8));
    };
    auto put32 = [&](uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            ico.push_back(static_cast<unsigned char>((v >> (i * 8)) & 0xFF));
        }
    };
    const uint16_t count = static_cast<uint16_t>(std::size(kSizes));
    put16(0);
    put16(1);
    put16(count);
    uint32_t offset = 6 + 16u * count;
    for (size_t i = 0; i < pngs.size(); ++i) {
        const int size = kSizes[i];
        ico.push_back(static_cast<unsigned char>(size >= 256 ? 0 : size));
        ico.push_back(static_cast<unsigned char>(size >= 256 ? 0 : size));
        ico.push_back(0); // colors
        ico.push_back(0); // reserved
        put16(1);         // planes
        put16(32);        // bits per pixel
        put32(static_cast<uint32_t>(pngs[i].size()));
        put32(offset);
        offset += static_cast<uint32_t>(pngs[i].size());
    }
    for (const auto &png : pngs) {
        ico.insert(ico.end(), png.begin(), png.end());
    }

    std::error_code ec{};
    std::filesystem::create_directories(icoPath.parent_path(), ec);
    std::ofstream out{icoPath, std::ios::binary | std::ios::trunc};
    if (!out) {
        error = TR("não foi possível salvar o ícone");
        return false;
    }
    out.write(reinterpret_cast<const char *>(ico.data()), static_cast<std::streamsize>(ico.size()));
    return static_cast<bool>(out);
}

} // namespace app
