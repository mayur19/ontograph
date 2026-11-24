#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>

#include "common/crc32c.h"
#include "storage/page_file.h"
#include "storage/record.h"
#include "storage/slotted_page.h"
#include "test.h"

using namespace og;

namespace {

std::string temp_path(const char* name) {
  std::string p = "/tmp/og-test-" + std::to_string(getpid()) + "-" + name;
  std::remove(p.c_str());
  return p;
}

// Status has no status() accessor; wrap it for CHECK_OK.
struct S {
  Status s;
  bool is_ok() const { return s.is_ok(); }
  Status status() const { return s; }
};

}  // namespace

TEST(crc32c_known_vector) { CHECK_EQ(crc32c("123456789", 9), 0xE3069283U); }

TEST(record_round_trip) {
  ObjectRecord r;
  r.id = 123456789;
  r.type = 7;
  r.props = {{0, Value::string("paid")}, {1, Value::null()}, {2, Value::integer(-42)}, {3, Value::real(2.5)},
             {5, Value::boolean(true)}};
  std::string bytes = encode_record(r);
  auto back = decode_record(bytes);
  CHECK_OK(back);
  CHECK_EQ(back.value().id, r.id);
  CHECK_EQ(back.value().props.size(), size_t{4});  // NULL is omitted
  CHECK(back.value().props[1].second.as_int() == -42);
  CHECK(back.value().props[2].second.as_double() == 2.5);
  CHECK(back.value().props[3].second.as_bool());
}

TEST(record_rejects_damage) {
  ObjectRecord r;
  r.id = 1;
  r.props = {{0, Value::string("hello")}};
  std::string bytes = encode_record(r);
  CHECK(!decode_record(bytes.substr(0, bytes.size() - 2)).is_ok());
  CHECK(!decode_record(bytes + "x").is_ok());
  bytes[0] = 9;
  CHECK(!decode_record(bytes).is_ok());
}

TEST(page_file_allocate_free_reopen) {
  std::string path = temp_path("pages");
  {
    auto f = PageFile::create(path);
    CHECK_OK(f);
    auto a = f.value()->allocate(PageType::Slotted);
    auto b = f.value()->allocate(PageType::Slotted);
    CHECK_OK(a);
    CHECK_OK(b);
    CHECK_EQ(a.value(), uint64_t{1});
    CHECK_EQ(b.value(), uint64_t{2});
    CHECK_OK(S{f.value()->free_page(1)});
    auto c = f.value()->allocate(PageType::Overflow);
    CHECK_EQ(c.value(), uint64_t{1});  // recycled
    Page p;
    CHECK_OK(S{f.value()->read(2, p)});
    std::memcpy(p.payload(), "ontograph", 9);
    CHECK_OK(S{f.value()->write(p)});
    CHECK_OK(S{f.value()->sync()});
  }
  auto f = PageFile::open(path);
  CHECK_OK(f);
  CHECK_EQ(f.value()->page_count(), uint64_t{3});
  Page p;
  CHECK_OK(S{f.value()->read(2, p)});
  CHECK(std::memcmp(p.payload(), "ontograph", 9) == 0);
  std::remove(path.c_str());
}

TEST(page_file_detects_corruption) {
  std::string path = temp_path("corrupt");
  {
    auto f = PageFile::create(path);
    CHECK_OK(f.value()->allocate(PageType::Slotted));
  }
  FILE* fp = std::fopen(path.c_str(), "r+b");
  std::fseek(fp, kPageSize + 100, SEEK_SET);
  std::fputc(0x5A, fp);
  std::fclose(fp);
  auto f = PageFile::open(path);
  CHECK_OK(f);
  Page p;
  Status s = f.value()->read(1, p);
  CHECK(s.code() == Code::Corruption);
  std::remove(path.c_str());
}

TEST(slotted_page_insert_erase_compact) {
  Page page;
  SlottedPage::init(page);
  SlottedPage sp(page);
  std::string big(1000, 'x');
  int inserted = 0;
  while (sp.insert(big).is_ok()) ++inserted;
  CHECK_EQ(inserted, 8);
  CHECK_OK(S{sp.erase(3)});
  CHECK_OK(S{sp.erase(5)});
  auto slot = sp.insert(std::string(1500, 'y'));
  CHECK_OK(slot);
  CHECK_EQ(slot.value(), uint16_t{3});
  CHECK(sp.get(5).status().code() == Code::NotFound);
  CHECK(sp.get(3).value().size() == 1500);
  CHECK(sp.get(7).value() == big);
}
