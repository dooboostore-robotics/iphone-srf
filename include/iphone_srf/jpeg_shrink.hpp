#pragma once

#include <cstdint>
#include <vector>

namespace iphone_srf {

// The JPEG at 1/2, 1/4 or 1/8 of its size (libjpeg decodes at that size, which costs less than decoding it all). Empty if it cannot be read.
[[nodiscard]] std::vector<std::uint8_t> shrink_jpeg(const std::vector<std::uint8_t>& jpeg, int decimation, std::uint32_t& width, std::uint32_t& height);

// The same as rgb8 pixels
[[nodiscard]] std::vector<std::uint8_t> decode_jpeg(const std::vector<std::uint8_t>& jpeg, int decimation, std::uint32_t& width, std::uint32_t& height);

}  // namespace iphone_srf
