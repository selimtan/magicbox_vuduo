#include "scanlines.h"

#include <cassert>
#include <iostream>
#include <png.h>
#include <vector>

static void checkFrame(const mb_scanline_filter &filter, unsigned width, unsigned height,
                       unsigned left, unsigned top, unsigned right, unsigned bottom, bool white)
{
	const unsigned pitch = width + 3;
	std::vector<__u32> output(pitch * height, 0x7faabbcc);
	for (unsigned y = top; y < height - bottom; ++y)
		for (unsigned x = left; x < width - right; ++x)
			output[y * pitch + x] = white ? 0xffffffff : (x * 0x00030405u) ^ (y * 0x07080503u);
	const auto input = output;
	mb_apply_scanlines(&filter, output.data() + top * pitch + left, pitch,
	                   width - left - right, height - top - bottom, left, top);
	for (unsigned y = 0; y < height; ++y)
		for (unsigned x = 0; x < pitch; ++x)
		{
			const auto pixel = input[y * pitch + x];
			auto expected = pixel;
			if (y >= top && y < height - bottom && x >= left && x < width - right)
			{
				const auto &mask = filter.mask.rgb[y % 4][x % 15];
				expected = pixel & 0xff000000;
				for (unsigned rgb = 0; rgb < 3; ++rgb)
				{
					const unsigned shift = 16 - 8 * rgb;
					expected |= (((pixel >> shift) & 255) * mask[rgb] / 255) << shift;
				}
			}
			assert(output[y * pitch + x] == expected);
		}
}

int main(int argc, char **argv)
{
	assert(argc == 2);
	png_image image{};
	image.version = PNG_IMAGE_VERSION;
	assert(png_image_begin_read_from_file(&image, argv[1]));
	assert(image.width == 15 && image.height == 4);
	image.format = PNG_FORMAT_RGB;
	mb_scanline_filter filter{};
	assert(png_image_finish_read(&image, nullptr, filter.mask.rgb, 0, nullptr));
	png_image_free(&image);
	mb_scanline_prepare(&filter);
	checkFrame(filter, 1280, 720, 0, 0, 0, 0, true);
	checkFrame(filter, 997, 613, 0, 0, 0, 0, true);
	checkFrame(filter, 1280, 720, 160, 0, 160, 0, false);
	for (unsigned value = 0; value < 256; ++value)
	{
		const unsigned dark = value * 191 / 255;
		assert(mb_scanline_grey_191(0xa5000000 | value * 0x010101) == (0xa5000000 | dark * 0x010101));
		assert((value * MB_SCANLINE_MATRIX_GREY_191 >> MB_SCANLINE_MATRIX_SHIFT) == dark);
	}

	// The shipped tile is flat along X. A coloured tile also exercises horizontal
	// repeat, RGB channel order, clipping, output origin and the row pitch.
	for (unsigned y = 0; y < 4; ++y)
		for (unsigned x = 0; x < 15; ++x)
			for (unsigned rgb = 0; rgb < 3; ++rgb)
				filter.mask.rgb[y][x][rgb] = (x * 37 + y * 53 + rgb * 41) % 256;
	mb_scanline_prepare(&filter);
	checkFrame(filter, 1280, 720, 370, 0, 370, 0, true);
	checkFrame(filter, 997, 613, 28, 7, 21, 3, false);
	std::cout << "PASS native Scanlines RGB, output-pixel tiling, viewport boundaries and pitch\n";
}
