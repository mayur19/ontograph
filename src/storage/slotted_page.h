// SlottedPage stores variable-length records inside one page payload.
// Layout: [slot_count u16][free_end u16][slots: offset u16, len u16 ...]
// with record bytes packed from the end of the payload downwards. A slot
// with offset 0 is a hole left by a deleted record.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "common/status.h"
#include "storage/page.h"

namespace og {

class SlottedPage {
 public:
  explicit SlottedPage(Page& page) : page_(page) {}

  static void init(Page& page);

  uint16_t slot_count() const;
  uint32_t free_space() const;
  Result<uint16_t> insert(std::string_view record);
  Result<std::string_view> get(uint16_t slot) const;
  Status erase(uint16_t slot);
  // compact moves live records together so free space is contiguous. Slot
  // numbers do not change.
  void compact();

 private:
  uint16_t read16(uint32_t off) const;
  void write16(uint32_t off, uint16_t v);
  Page& page_;
};

}  // namespace og
