// montage: tile screenshots into one PNG, each shrunk by an integer factor (box filter).
// Usage: montage <out.png> <columns> <shrink> <in.png>...   (a missing input leaves a black tile)
#define _CRT_SECURE_NO_WARNINGS
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_image_write.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
int main(int argc, char** argv) {
  if (argc < 5) { std::fprintf(stderr, "usage: montage <out.png> <columns> <shrink> <in.png>...\n"); return 2; }
  const int cols = std::atoi(argv[2]), k = std::atoi(argv[3]), count = argc - 4;
  int tw = 0, th = 0;
  std::vector<unsigned char*> images(count);
  std::vector<int> widths(count), heights(count);
  for (int i = 0; i < count; ++i) {
    int n;
    images[i] = stbi_load(argv[4 + i], &widths[i], &heights[i], &n, 3);
    if (images[i] && !tw) { tw = widths[i] / k; th = heights[i] / k; }
  }
  if (!tw) return 1;
  const int rows = (count + cols - 1) / cols, W = tw * cols, H = th * rows;
  std::vector<unsigned char> out(size_t(W) * H * 3, 0);
  for (int i = 0; i < count; ++i) {
    if (!images[i]) continue;
    const int ox = (i % cols) * tw, oy = (i / cols) * th;
    for (int y = 0; y < th && (y + 1) * k <= heights[i]; ++y)
      for (int x = 0; x < tw && (x + 1) * k <= widths[i]; ++x)
        for (int c = 0; c < 3; ++c) {
          int sum = 0;
          for (int dy = 0; dy < k; ++dy)
            for (int dx = 0; dx < k; ++dx) sum += images[i][3 * ((y * k + dy) * widths[i] + x * k + dx) + c];
          out[3 * (size_t(oy + y) * W + ox + x) + c] = (unsigned char)(sum / (k * k));
        }
    stbi_image_free(images[i]);
  }
  return stbi_write_png(argv[1], W, H, 3, out.data(), W * 3) ? 0 : 1;
}
