// Object record encoding (docs/STORAGE.md §3). A record holds the object id,
// type and the non-null properties keyed by their index in the type.
//
//   version u8 = 1 | id varint | type varint | count varint |
//   repeated: prop varint | tag u8 | payload
//
// Tags: 1 false, 2 true, 3 int (zigzag varint), 4 double (8 bytes LE),
// 5 string (varint length + bytes). NULL properties are omitted.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "common/status.h"
#include "model/value.h"

namespace og {

struct ObjectRecord {
  uint64_t id = 0;
  uint16_t type = 0;
  std::vector<std::pair<uint16_t, Value>> props;  // sorted by prop index
};

std::string encode_record(const ObjectRecord& rec);
Result<ObjectRecord> decode_record(std::string_view bytes);

void put_varint(std::string& out, uint64_t v);
bool get_varint(std::string_view& in, uint64_t& v);

}  // namespace og
