#include "storage/page_file.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

#include "common/crc32c.h"

namespace og {
namespace {

constexpr uint32_t kMetaMagic = 0x4F474D54;  // "OGMT"
constexpr uint32_t kFormatVersion = 1;

Status io_error(const std::string& what) { return Status(Code::IoError, what + ": " + std::strerror(errno)); }

}  // namespace

void Page::seal() {
  put<uint32_t>(0, kPageMagic);
  put<uint32_t>(4, 0);
  put<uint32_t>(4, crc32c(bytes.data(), kPageSize));
}

bool Page::verify() const {
  if (magic() != kPageMagic) return false;
  Page copy = *this;
  copy.put<uint32_t>(4, 0);
  return crc32c(copy.bytes.data(), kPageSize) == checksum();
}

Result<std::unique_ptr<PageFile>> PageFile::create(const std::string& path) {
  int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_EXCL, 0644);
  if (fd < 0) return io_error("create " + path);
  std::unique_ptr<PageFile> f(new PageFile(fd, path));
  f->page_count_ = 1;
  if (Status s = f->write_meta(); !s.is_ok()) return s;
  if (Status s = f->sync(); !s.is_ok()) return s;
  return f;
}

Result<std::unique_ptr<PageFile>> PageFile::open(const std::string& path) {
  int fd = ::open(path.c_str(), O_RDWR);
  if (fd < 0) return io_error("open " + path);
  std::unique_ptr<PageFile> f(new PageFile(fd, path));
  if (Status s = f->load_meta(); !s.is_ok()) return s;
  return f;
}

PageFile::~PageFile() {
  if (fd_ >= 0) ::close(fd_);
}

Status PageFile::write_meta() {
  Page meta;
  meta.set_page_id(0);
  meta.set_type(PageType::Meta);
  uint8_t* p = meta.payload();
  std::memcpy(p, &kMetaMagic, 4);
  std::memcpy(p + 4, &kFormatVersion, 4);
  std::memcpy(p + 8, &page_count_, 8);
  std::memcpy(p + 16, &free_head_, 8);
  return write_raw(0, meta);
}

Status PageFile::load_meta() {
  Page meta;
  if (Status s = read(0, meta); !s.is_ok()) return s;
  if (meta.type() != PageType::Meta) return Status(Code::Corruption, "page 0 is not a meta page");
  uint32_t magic = 0, version = 0;
  const uint8_t* p = meta.payload();
  std::memcpy(&magic, p, 4);
  std::memcpy(&version, p + 4, 4);
  if (magic != kMetaMagic) return Status(Code::Corruption, "bad meta magic");
  if (version != kFormatVersion) return Status(Code::Corruption, "unsupported format version " + std::to_string(version));
  std::memcpy(&page_count_, p + 8, 8);
  std::memcpy(&free_head_, p + 16, 8);
  if (page_count_ == 0 || free_head_ >= page_count_) return Status(Code::Corruption, "meta page counters out of range");
  return Status::ok();
}

Status PageFile::write_raw(uint64_t id, Page& page) {
  page.set_page_id(id);
  page.seal();
  ssize_t n = ::pwrite(fd_, page.bytes.data(), kPageSize, static_cast<off_t>(id * kPageSize));
  if (n != static_cast<ssize_t>(kPageSize)) return io_error("write page " + std::to_string(id));
  return Status::ok();
}

Status PageFile::read(uint64_t id, Page& out) const {
  if (id >= page_count_ && id != 0) return Status(Code::NotFound, "page " + std::to_string(id) + " beyond end of file");
  ssize_t n = ::pread(fd_, out.bytes.data(), kPageSize, static_cast<off_t>(id * kPageSize));
  if (n < 0) return io_error("read page " + std::to_string(id));
  if (n != static_cast<ssize_t>(kPageSize)) return Status(Code::Corruption, "short read on page " + std::to_string(id));
  if (!out.verify()) return Status(Code::Corruption, "checksum mismatch on page " + std::to_string(id));
  if (out.page_id() != id) return Status(Code::Corruption, "page " + std::to_string(id) + " carries id " + std::to_string(out.page_id()));
  return Status::ok();
}

Status PageFile::write(Page& page) {
  uint64_t id = page.page_id();
  if (id == 0 || id >= page_count_) return Status(Code::InvalidArgument, "write to unallocated page " + std::to_string(id));
  return write_raw(id, page);
}

Result<uint64_t> PageFile::allocate(PageType type) {
  uint64_t id;
  if (free_head_ != 0) {
    Page freed;
    if (Status s = read(free_head_, freed); !s.is_ok()) return s;
    if (freed.type() != PageType::Free) return Status(Code::Corruption, "free list points at a live page");
    id = free_head_;
    std::memcpy(&free_head_, freed.payload(), 8);
  } else {
    id = page_count_++;
  }
  Page fresh;
  fresh.set_type(type);
  if (Status s = write_raw(id, fresh); !s.is_ok()) return s;
  if (Status s = write_meta(); !s.is_ok()) return s;
  return id;
}

Status PageFile::free_page(uint64_t id) {
  if (id == 0 || id >= page_count_) return Status(Code::InvalidArgument, "cannot free page " + std::to_string(id));
  Page freed;
  freed.set_type(PageType::Free);
  std::memcpy(freed.payload(), &free_head_, 8);
  if (Status s = write_raw(id, freed); !s.is_ok()) return s;
  free_head_ = id;
  return write_meta();
}

Status PageFile::sync() {
  if (::fsync(fd_) != 0) return io_error("fsync " + path_);
  return Status::ok();
}

}  // namespace og
