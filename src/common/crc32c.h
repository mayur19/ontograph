#pragma once

#include <cstddef>
#include <cstdint>

namespace og {

// crc32c computes the Castagnoli CRC used for page and log checksums.
uint32_t crc32c(const void* data, size_t len, uint32_t seed = 0);

}  // namespace og
