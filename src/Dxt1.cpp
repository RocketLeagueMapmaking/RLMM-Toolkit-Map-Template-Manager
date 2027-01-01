#include "Dxt1.hpp"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>

namespace {

const int BLOCK_SIZE = 4;    // Pixels on each side

using Color = std::array<int, 3>;    // Red, green and blue
using Block = std::array<Color, BLOCK_SIZE * BLOCK_SIZE>;

quint16 pack(const Color& color) {
    return quint16((color[0] * 31 + 127) / 255 << 11 | (color[1] * 63 + 127) / 255 << 5 | (color[2] * 31 + 127) / 255);
}

Color unpack(quint16 packed) {
    const int red = packed >> 11;
    const int green = packed >> 5 & 63;
    const int blue = packed & 31;
    return { red << 3 | red >> 2, green << 2 | green >> 4, blue << 3 | blue >> 2 };
}

// The direction in which the colors of a block vary most
std::array<float, 3> mainAxis(const Block& block) {
    std::array<float, 3> mean{};
    for (const Color& color : block) {
        for (int i = 0; i < 3; ++i) {
            mean[i] += float(color[i]) / block.size();
        }
    }
    float spread[3][3]{};
    for (const Color& color : block) {
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                spread[i][j] += (color[i] - mean[i]) * (color[j] - mean[j]);
            }
        }
    }
    std::array<float, 3> axis{ 0.6f, 0.7f, 0.4f };
    for (int pass = 0; pass < 8; ++pass) {
        std::array<float, 3> next{};
        float longest = 0;
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                next[i] += spread[i][j] * axis[j];
            }
            longest = std::max(longest, std::abs(next[i]));
        }
        if (longest < 1e-6f) {
            break;
        }
        for (int i = 0; i < 3; ++i) {
            axis[i] = next[i] / longest;
        }
    }
    return axis;
}

// Two colors, and for each pixel whether it has one of them or one of the two in between.
void compressBlock(const Block& block, QByteArray& out) {
    const std::array<float, 3> axis = mainAxis(block);
    const auto position = [&axis](const Color& color) {
        return color[0] * axis[0] + color[1] * axis[1] + color[2] * axis[2];
    };
    const auto [first, last] = std::minmax_element(block.begin(), block.end(), [&position](const Color& a, const Color& b) {
        return position(a) < position(b);
        });
    // The first one has to be higher. Otherwise, the block would have a transparent color
    quint16 high = pack(*last);
    quint16 low = pack(*first);
    if (high < low) {
        std::swap(high, low);
    }

    std::array<Color, 4> palette{ unpack(high), unpack(low), {}, {} };
    for (int i = 0; i < 3; ++i) {
        palette[2][i] = (2 * palette[0][i] + palette[1][i]) / 3;
        palette[3][i] = (palette[0][i] + 2 * palette[1][i]) / 3;
    }
    const int count = high == low ? 1 : int(palette.size());
    quint32 indices = 0;
    for (int pixel = 0; pixel < int(block.size()); ++pixel) {
        int nearest = 0;
        int smallest = INT_MAX;
        for (int i = 0; i < count; ++i) {
            int difference = 0;
            for (int channel = 0; channel < 3; ++channel) {
                const int distance = palette[i][channel] - block[pixel][channel];
                difference += distance * distance;
            }
            if (difference < smallest) {
                smallest = difference;
                nearest = i;
            }
        }
        indices |= quint32(nearest) << 2 * pixel;
    }
    for (const quint32 value : { quint32(high) | quint32(low) << 16, indices }) {
        for (int shift = 0; shift < 32; shift += 8) {
            out.append(char(value >> shift & 255));
        }
    }
}

}

QByteArray compressDxt1(const QImage& image) {
    const QImage pixels = image.convertToFormat(QImage::Format_RGB32);
    QByteArray out;
    out.reserve(pixels.width() * pixels.height() / 2);
    for (int y = 0; y < pixels.height(); y += BLOCK_SIZE) {
        for (int x = 0; x < pixels.width(); x += BLOCK_SIZE) {
            Block block;
            for (int i = 0; i < int(block.size()); ++i) {
                const QRgb pixel = pixels.pixel(x + i % BLOCK_SIZE, y + i / BLOCK_SIZE);
                block[i] = { qRed(pixel), qGreen(pixel), qBlue(pixel) };
            }
            compressBlock(block, out);
        }
    }
    return out;
}
