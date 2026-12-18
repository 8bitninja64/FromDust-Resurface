// labelbox: bounding box of near-white pixels in a region of a PNG (finds the map-name label on
// the map screen). Usage: labelbox <png> x y w h
#define _CRT_SECURE_NO_WARNINGS
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include <cstdio>
#include <cstdlib>
int main(int argc, char** argv) {
  if (argc < 6) return 2;
  int w, h, n;
  unsigned char* p = stbi_load(argv[1], &w, &h, &n, 3);
  if (!p) return 1;
  int x0 = atoi(argv[2]), y0 = atoi(argv[3]), x1 = x0 + atoi(argv[4]), y1 = y0 + atoi(argv[5]);
  int bx0 = 1 << 30, by0 = 1 << 30, bx1 = -1, by1 = -1, count = 0;
  for (int y = y0; y < y1 && y < h; ++y)
    for (int x = x0; x < x1 && x < w; ++x) {
      unsigned char* c = p + 3 * (y * w + x);
      if (c[0] > 215 && c[1] > 215 && c[2] > 215) {
        ++count;
        if (x < bx0) bx0 = x; if (x > bx1) bx1 = x; if (y < by0) by0 = y; if (y > by1) by1 = y;
      }
    }
  if (count) std::printf("%s: label centre %d,%d (%d px)\n", argv[1], (bx0 + bx1) / 2, (by0 + by1) / 2, count);
  else std::printf("%s: none\n", argv[1]);
  return 0;
}
