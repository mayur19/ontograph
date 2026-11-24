#include "storage/record.h"

#include <cstring>

namespace og {
namespace {

constexpr uint8_t kVersion = 1;
enum Tag : uint8_t { kFalse = 1, kTrue = 2, kInt = 3, kDouble = 4, kString = 5 };

uint64_t zigzag(int64_t v) { return (static_cast<uint64_t>(v) << 1) ^ static_cast<uint64_t>(v >> 63); }
int64_t unzigzag(uint64_t v) { return static_cast<int64_t>(v >> 1) ^ -static_cast<int64_t>(v & 1); }

Status bad(const char* what) { return Status(Code::Corruption, std::string("record: ") + what); }

}  // namespace

void put_varint(std::string& out, uint64_t v) {
  while (v >= 0x80) {
    out.push_back(static_cast<char>((v & 0x7F) | 0x80));
    v >>= 7;
  }
  out.push_back(static_cast<char>(v));
}

bool get_varint(std::string_view& in, uint64_t& v) {
  v = 0;
  for (int shift = 0; shift < 64; shift += 7) {
    if (in.empty()) return false;
    uint8_t b = static_cast<uint8_t>(in.front());
    in.remove_prefix(1);
    v |= static_cast<uint64_t>(b & 0x7F) << shift;
    if (!(b & 0x80)) return true;
  }
  return false;
}

std::string encode_record(const ObjectRecord& rec) {
  std::string out;
  out.push_back(static_cast<char>(kVersion));
  put_varint(out, rec.id);
  put_varint(out, rec.type);
  size_t count = 0;
  for (const auto& p : rec.props) count += p.second.is_null() ? 0 : 1;
  put_varint(out, count);
  for (const auto& [idx, v] : rec.props) {
    if (v.is_null()) continue;
    put_varint(out, idx);
    switch (v.kind()) {
      case ValueKind::Bool: out.push_back(static_cast<char>(v.as_bool() ? kTrue : kFalse)); break;
      case ValueKind::Int:
        out.push_back(static_cast<char>(kInt));
        put_varint(out, zigzag(v.as_int()));
        break;
      case ValueKind::Double: {
        out.push_back(static_cast<char>(kDouble));
        double d = v.as_double();
        char buf[8];
        std::memcpy(buf, &d, 8);
        out.append(buf, 8);
        break;
      }
      case ValueKind::String:
        out.push_back(static_cast<char>(kString));
        put_varint(out, v.as_string().size());
        out += v.as_string();
        break;
      case ValueKind::Null: break;
    }
  }
  return out;
}

Result<ObjectRecord> decode_record(std::string_view in) {
  if (in.empty() || static_cast<uint8_t>(in.front()) != kVersion) return bad("unknown version");
  in.remove_prefix(1);
  ObjectRecord rec;
  uint64_t type = 0, count = 0;
  if (!get_varint(in, rec.id) || !get_varint(in, type) || !get_varint(in, count)) return bad("truncated header");
  if (type > 0xFFFF) return bad("type out of range");
  rec.type = static_cast<uint16_t>(type);
  int64_t last = -1;
  for (uint64_t i = 0; i < count; ++i) {
    uint64_t idx = 0;
    if (!get_varint(in, idx) || in.empty()) return bad("truncated property");
    if (idx > 0xFFFF || static_cast<int64_t>(idx) <= last) return bad("property index out of order");
    last = static_cast<int64_t>(idx);
    uint8_t tag = static_cast<uint8_t>(in.front());
    in.remove_prefix(1);
    Value v;
    switch (tag) {
      case kFalse: v = Value::boolean(false); break;
      case kTrue: v = Value::boolean(true); break;
      case kInt: {
        uint64_t z = 0;
        if (!get_varint(in, z)) return bad("truncated int");
        v = Value::integer(unzigzag(z));
        break;
      }
      case kDouble: {
        if (in.size() < 8) return bad("truncated double");
        double d;
        std::memcpy(&d, in.data(), 8);
        in.remove_prefix(8);
        v = Value::real(d);
        break;
      }
      case kString: {
        uint64_t len = 0;
        if (!get_varint(in, len) || in.size() < len) return bad("truncated string");
        v = Value::string(std::string(in.substr(0, len)));
        in.remove_prefix(len);
        break;
      }
      default: return bad("unknown tag");
    }
    rec.props.emplace_back(static_cast<uint16_t>(idx), std::move(v));
  }
  if (!in.empty()) return bad("trailing bytes");
  return rec;
}

}  // namespace og
