#include "shrink.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

namespace window_pictures
{
const int BYTES_PER_PIXEL = 4;
const int OPACITY_BYTE = 3;
const int FULL = 255;

picture_t shrink_part(const picture_t& source, int left, int top, int part_width, int part_height, int largest_side)
{
    picture_t result;
    const int longer_side = std::max(part_width, part_height);
    if ((longer_side <= 0) || (largest_side <= 0))
    {
        return result;
    }

    // Never enlarged: a window smaller than the square keeps its size.
    const int divisor = std::max(longer_side, largest_side);
    result.width = std::max(1, part_width * largest_side / divisor);
    result.height = std::max(1, part_height * largest_side / divisor);
    result.pixels.resize(size_t(result.width) * result.height * BYTES_PER_PIXEL);

    // Fast path: 1:1 crop, no downscaling needed.
    if ((result.width == part_width) && (result.height == part_height))
    {
        for (int row = 0; row < result.height; row++)
        {
            const uint8_t* src = &source.pixels[(size_t(top + row) * source.width + left) * BYTES_PER_PIXEL];
            uint8_t* dst = &result.pixels[size_t(row) * result.width * BYTES_PER_PIXEL];
            for (int col = 0; col < result.width; col++)
            {
                const uint8_t a = src[3];
                if (a == FULL)
                {
                    std::memcpy(dst, src, BYTES_PER_PIXEL);
                }
                else if (a == 0)
                {
                    dst[0] = dst[1] = dst[2] = dst[3] = 0;
                }
                else
                {
                    dst[0] = uint8_t(std::min<uint32_t>(uint32_t(src[0]) * FULL / a, FULL));
                    dst[1] = uint8_t(std::min<uint32_t>(uint32_t(src[1]) * FULL / a, FULL));
                    dst[2] = uint8_t(std::min<uint32_t>(uint32_t(src[2]) * FULL / a, FULL));
                    dst[3] = a;
                }
                src += BYTES_PER_PIXEL;
                dst += BYTES_PER_PIXEL;
            }
        }
        return result;
    }

    // Precompute column bounds once outside the row loop.
    std::vector<int> first_cols(result.width);
    std::vector<int> end_cols(result.width);
    for (int column = 0; column < result.width; column++)
    {
        const int fc = left + column * part_width / result.width;
        first_cols[column] = fc;
        end_cols[column] = std::max(fc + 1, left + (column + 1) * part_width / result.width);
    }

    for (int row = 0; row < result.height; row++)
    {
        // The block of source rows this row stands for; at least one row.
        const int first_row = top + row * part_height / result.height;
        const int end_row = std::max(first_row + 1, top + (row + 1) * part_height / result.height);
        const uint32_t row_count = uint32_t(end_row - first_row);
        uint8_t* out = &result.pixels[size_t(row) * result.width * BYTES_PER_PIXEL];

        for (int column = 0; column < result.width; column++)
        {
            const int first_column = first_cols[column];
            const int end_column = end_cols[column];

            uint32_t s0 = 0;
            uint32_t s1 = 0;
            uint32_t s2 = 0;
            uint32_t s3 = 0;
            for (int y = first_row; y < end_row; y++)
            {
                const uint8_t* pixel = &source.pixels[(size_t(y) * source.width + first_column) * BYTES_PER_PIXEL];
                for (int x = first_column; x < end_column; x++)
                {
                    s0 += pixel[0];
                    s1 += pixel[1];
                    s2 += pixel[2];
                    s3 += pixel[3];
                    pixel += BYTES_PER_PIXEL;
                }
            }

            const uint32_t count = row_count * uint32_t(end_column - first_column);
            if (s3 == count * FULL)
            {
                // All pixels in this block are opaque: no un-premultiplication needed.
                out[0] = uint8_t(s0 / count);
                out[1] = uint8_t(s1 / count);
                out[2] = uint8_t(s2 / count);
                out[3] = FULL;
            }
            else if (s3 == 0)
            {
                out[0] = out[1] = out[2] = out[3] = 0;
            }
            else
            {
                out[0] = uint8_t(std::min<uint32_t>(s0 * FULL / s3, FULL));
                out[1] = uint8_t(std::min<uint32_t>(s1 * FULL / s3, FULL));
                out[2] = uint8_t(std::min<uint32_t>(s2 * FULL / s3, FULL));
                out[3] = uint8_t(s3 / count);
            }
            out += BYTES_PER_PIXEL;
        }
    }

    return result;
}
} // namespace window_pictures
