// On-disk page layout (docs/STORAGE.md §2). Every page is 8 KiB and starts
// with a 32-byte header. The checksum covers the whole page with the
// checksum field itself treated as zero.
#pragma once

#include <array>
#include <cstdint>
#include <cstring>

namespace og {

constexpr uint32_t kPageSize = 8192;
constexpr uint32_t kPageHeaderSize = 32;
constexpr uint32_t kPagePayload = kPageSize - kPageHeaderSize;
constexpr uint32_t kPageMagic = 0x4F475047;  // "OGPG"

enum class PageType : uint16_t {
  Free = 0,
  Meta = 1,
  Slotted = 2,
  BTreeLeaf = 3,
  BTreeInner = 4,
  Overflow = 5,
  Adjacency = 6,
  VersionChain = 7,
};

struct Page {
  std::array<uint8_t, kPageSize> bytes{};

  template <class T>
  T get(uint32_t off) const {
    T v;
    std::memcpy(&v, bytes.data() + off, sizeof(T));
    return v;
  }
  template <class T>
  void put(uint32_t off, T v) {
    std::memcpy(bytes.data() + off, &v, sizeof(T));
  }

  uint32_t magic() const { return get<uint32_t>(0); }
  uint32_t checksum() const { return get<uint32_t>(4); }
  uint64_t page_id() const { return get<uint64_t>(8); }
  uint64_t lsn() const { return get<uint64_t>(16); }
  PageType type() const { return static_cast<PageType>(get<uint16_t>(24)); }

  void set_page_id(uint64_t id) { put<uint64_t>(8, id); }
  void set_lsn(uint64_t lsn) { put<uint64_t>(16, lsn); }
  void set_type(PageType t) { put<uint16_t>(24, static_cast<uint16_t>(t)); }

  uint8_t* payload() { return bytes.data() + kPageHeaderSize; }
  const uint8_t* payload() const { return bytes.data() + kPageHeaderSize; }

  // seal stamps the magic and checksum; verify checks them.
  void seal();
  bool verify() const;
};

}  // namespace og
