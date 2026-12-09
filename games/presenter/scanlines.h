/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MAGICBOX_SCANLINES_H
#define MAGICBOX_SCANLINES_H

#include "present_protocol.h"

/* floor(767*c/1024) == floor(191*c/255) for every 8-bit channel c. */
#define MB_SCANLINE_MATRIX_SHIFT 10
#define MB_SCANLINE_MATRIX_GREY_191 767

enum mb_scanline_row {
 MB_SCANLINE_RGB,
 MB_SCANLINE_WHITE,
 MB_SCANLINE_GREY_191,
};

struct mb_scanline_filter {
 struct mb_present_scanlines mask;
 enum mb_scanline_row rows[MB_PRESENT_SCANLINE_HEIGHT];
};

static inline void mb_scanline_prepare(struct mb_scanline_filter *filter)
{
 unsigned y, x, channel;
 for (y = 0; y < MB_PRESENT_SCANLINE_HEIGHT; ++y) {
  unsigned value = filter->mask.rgb[y][0][0];
  bool uniform = true;
  for (x = 0; x < MB_PRESENT_SCANLINE_WIDTH; ++x)
   for (channel = 0; channel < 3; ++channel)
    if (filter->mask.rgb[y][x][channel] != value)
     uniform = false;
  filter->rows[y] = MB_SCANLINE_RGB;
  if (uniform && value == 255)
   filter->rows[y] = MB_SCANLINE_WHITE;
  else if (uniform && value == 191)
   filter->rows[y] = MB_SCANLINE_GREY_191;
 }
}

static inline __u32 mb_scanline_grey_191(__u32 pixel)
{
 /* For each nonzero byte c, floor(c*191/255) = c - (c>>2) - 1.
  * Set each nonzero RGB byte's high bit without carry into its neighbor. */
 __u32 nonzero = ((pixel & 0x007f7f7f) + 0x007f7f7f) | pixel;
 return pixel - ((pixel >> 2) & 0x003f3f3f) - ((nonzero & 0x00808080) >> 7);
}

static inline void mb_apply_scanlines(const struct mb_scanline_filter *filter,
 __u32 *pixels, unsigned pitch, unsigned width, unsigned height,
 unsigned output_x, unsigned output_y)
{
 unsigned y;
 for (y = 0; y < height; ++y) {
  const unsigned mask_y = (output_y + y) % MB_PRESENT_SCANLINE_HEIGHT;
  __u32 *row = pixels + y * pitch;
  unsigned x;
  if (filter->rows[mask_y] == MB_SCANLINE_WHITE)
   continue;
  if (filter->rows[mask_y] == MB_SCANLINE_GREY_191) {
   for (x = 0; x < width; ++x)
    row[x] = mb_scanline_grey_191(row[x]);
  } else {
   unsigned mask_x = output_x % MB_PRESENT_SCANLINE_WIDTH;
   for (x = 0; x < width; ++x) {
    const __u8 *rgb = filter->mask.rgb[mask_y][mask_x];
    __u32 pixel = row[x];
    unsigned red = ((pixel >> 16) & 255) * rgb[0] / 255;
    unsigned green = ((pixel >> 8) & 255) * rgb[1] / 255;
    unsigned blue = (pixel & 255) * rgb[2] / 255;
    row[x] = (pixel & 0xff000000) | (red << 16) | (green << 8) | blue;
    if (++mask_x == MB_PRESENT_SCANLINE_WIDTH)
     mask_x = 0;
   }
  }
 }
}

#endif
