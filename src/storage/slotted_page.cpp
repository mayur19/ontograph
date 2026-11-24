#include "storage/slotted_page.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace og {
namespace {
constexpr uint32_t kHeader = 4;
constexpr uint32_t kSlot = 4;
}  // namespace

uint16_t SlottedPage::read16(uint32_t off) const {
  uint16_t v;
  std::memcpy(&v, page_.payload() + off, 2);
  return v;
}

void SlottedPage::write16(uint32_t off, uint16_t v) { std::memcpy(page_.payload() + off, &v, 2); }

void SlottedPage::init(Page& page) {
  page.set_type(PageType::Slotted);
  std::memset(page.payload(), 0, kPagePayload);
  uint16_t end = static_cast<uint16_t>(kPagePayload);
  std::memcpy(page.payload() + 2, &end, 2);
}

uint16_t SlottedPage::slot_count() const { return read16(0); }

uint32_t SlottedPage::free_space() const {
  uint32_t used_front = kHeader + kSlot * slot_count();
  uint32_t end = read16(2);
  return end > used_front ? end - used_front : 0;
}

Result<uint16_t> SlottedPage::insert(std::string_view record) {
  if (record.empty()) return Status(Code::InvalidArgument, "empty record");
  uint16_t n = slot_count();
  int reuse = -1;
  for (uint16_t i = 0; i < n; ++i) {
    if (read16(kHeader + kSlot * i) == 0) {
      reuse = i;
      break;
    }
  }
  uint32_t need = static_cast<uint32_t>(record.size()) + (reuse < 0 ? kSlot : 0);
  if (free_space() < need) {
    compact();
    if (free_space() < need) return Status(Code::Full, "record does not fit in page");
  }
  uint16_t end = read16(2);
  uint16_t off = static_cast<uint16_t>(end - record.size());
  std::memcpy(page_.payload() + off, record.data(), record.size());
  write16(2, off);
  uint16_t slot = reuse < 0 ? n : static_cast<uint16_t>(reuse);
  if (reuse < 0) write16(0, static_cast<uint16_t>(n + 1));
  write16(kHeader + kSlot * slot, off);
  write16(kHeader + kSlot * slot + 2, static_cast<uint16_t>(record.size()));
  return slot;
}

Result<std::string_view> SlottedPage::get(uint16_t slot) const {
  if (slot >= slot_count()) return Status(Code::NotFound, "slot out of range");
  uint16_t off = read16(kHeader + kSlot * slot);
  uint16_t len = read16(kHeader + kSlot * slot + 2);
  if (off == 0) return Status(Code::NotFound, "slot is empty");
  if (static_cast<uint32_t>(off) + len > kPagePayload) return Status(Code::Corruption, "slot points past page end");
  return std::string_view(reinterpret_cast<const char*>(page_.payload() + off), len);
}

Status SlottedPage::erase(uint16_t slot) {
  if (slot >= slot_count() || read16(kHeader + kSlot * slot) == 0) return Status(Code::NotFound, "no record in slot");
  write16(kHeader + kSlot * slot, 0);
  write16(kHeader + kSlot * slot + 2, 0);
  return Status::ok();
}

void SlottedPage::compact() {
  struct Live { uint16_t slot; std::string data; };
  std::vector<Live> live;
  uint16_t n = slot_count();
  for (uint16_t i = 0; i < n; ++i) {
    uint16_t off = read16(kHeader + kSlot * i);
    if (off == 0) continue;
    uint16_t len = read16(kHeader + kSlot * i + 2);
    live.push_back({i, std::string(reinterpret_cast<const char*>(page_.payload() + off), len)});
  }
  uint32_t end = kPagePayload;
  for (const auto& l : live) {
    end -= static_cast<uint32_t>(l.data.size());
    std::memcpy(page_.payload() + end, l.data.data(), l.data.size());
    write16(kHeader + kSlot * l.slot, static_cast<uint16_t>(end));
  }
  write16(2, static_cast<uint16_t>(end));
}

}  // namespace og
