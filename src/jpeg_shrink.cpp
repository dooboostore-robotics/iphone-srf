#include "iphone_srf/jpeg_shrink.hpp"

#include <csetjmp>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <memory>

#include <jpeglib.h>

namespace iphone_srf {

namespace {
struct Trouble {
  jpeg_error_mgr manager;
  std::jmp_buf jump;
};
void leave(j_common_ptr info) { std::longjmp(reinterpret_cast<Trouble*>(info->err)->jump, 1); }  // libjpeg would exit()
void quiet(j_common_ptr) {}
constexpr int kQuality = 80;
constexpr std::uint64_t kMaxPixels = 64U << 20;  // a broken header may claim 65535 x 65535

bool decode(const std::vector<std::uint8_t>& jpeg, int decimation, std::vector<std::uint8_t>& rgb, std::uint32_t& width, std::uint32_t& height) {
  jpeg_decompress_struct info{};
  Trouble trouble{};
  info.err = jpeg_std_error(&trouble.manager);
  trouble.manager.error_exit = leave;
  trouble.manager.output_message = quiet;
  if (setjmp(trouble.jump) != 0) {
    jpeg_destroy_decompress(&info);
    return false;
  }
  jpeg_create_decompress(&info);
  jpeg_mem_src(&info, jpeg.data(), static_cast<unsigned long>(jpeg.size()));
  jpeg_read_header(&info, TRUE);
  info.scale_num = 1;
  info.scale_denom = static_cast<unsigned int>(decimation);
  info.out_color_space = JCS_RGB;
  jpeg_calc_output_dimensions(&info);
  if (std::uint64_t{info.output_width} * info.output_height > kMaxPixels) {
    jpeg_destroy_decompress(&info);
    return false;
  }
  jpeg_start_decompress(&info);
  width = info.output_width, height = info.output_height;
  rgb.resize(static_cast<std::size_t>(width) * height * 3);
  while (info.output_scanline < info.output_height) {
    JSAMPROW row = rgb.data() + static_cast<std::size_t>(info.output_scanline) * width * 3;
    jpeg_read_scanlines(&info, &row, 1);
  }
  jpeg_finish_decompress(&info);
  jpeg_destroy_decompress(&info);
  return true;
}

bool encode(std::vector<std::uint8_t>& rgb, std::uint32_t width, std::uint32_t height, unsigned char*& to, unsigned long& size) {
  jpeg_compress_struct info{};
  Trouble trouble{};
  info.err = jpeg_std_error(&trouble.manager);
  trouble.manager.error_exit = leave;
  trouble.manager.output_message = quiet;
  if (setjmp(trouble.jump) != 0) {
    jpeg_destroy_compress(&info);
    return false;
  }
  jpeg_create_compress(&info);
  jpeg_mem_dest(&info, &to, &size);
  info.image_width = width, info.image_height = height, info.input_components = 3, info.in_color_space = JCS_RGB;
  jpeg_set_defaults(&info);
  jpeg_set_quality(&info, kQuality, TRUE);
  jpeg_start_compress(&info, TRUE);
  while (info.next_scanline < height) {
    JSAMPROW row = rgb.data() + static_cast<std::size_t>(info.next_scanline) * width * 3;
    jpeg_write_scanlines(&info, &row, 1);
  }
  jpeg_finish_compress(&info);
  jpeg_destroy_compress(&info);
  return true;
}
}  // namespace

std::vector<std::uint8_t> decode_jpeg(const std::vector<std::uint8_t>& jpeg, int decimation, std::uint32_t& width, std::uint32_t& height) {
  std::vector<std::uint8_t> rgb;
  if (!decode(jpeg, decimation, rgb, width, height)) rgb.clear();
  return rgb;
}

std::vector<std::uint8_t> shrink_jpeg(const std::vector<std::uint8_t>& jpeg, int decimation, std::uint32_t& width, std::uint32_t& height) {
  std::vector<std::uint8_t> rgb, small;
  if (!decode(jpeg, decimation, rgb, width, height)) return small;
  unsigned char* out = nullptr;
  unsigned long size = 0;
  if (encode(rgb, width, height, out, size)) small.assign(out, out + size);
  std::free(out);
  return small;
}

}  // namespace iphone_srf
