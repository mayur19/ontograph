// PageFile is the lowest storage layer: a file of fixed-size pages with a
// free list. It is not crash safe on its own; atomicity comes from the
// write-ahead log (OG-140) and is not implemented yet.
#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "common/status.h"
#include "storage/page.h"

namespace og {

class PageFile {
 public:
  static Result<std::unique_ptr<PageFile>> create(const std::string& path);
  static Result<std::unique_ptr<PageFile>> open(const std::string& path);
  ~PageFile();

  PageFile(const PageFile&) = delete;
  PageFile& operator=(const PageFile&) = delete;

  // allocate returns a fresh or recycled page id, already initialised on
  // disk as an empty page of the given type.
  Result<uint64_t> allocate(PageType type);
  Status free_page(uint64_t id);
  Status read(uint64_t id, Page& out) const;
  Status write(Page& page);
  Status sync();

  uint64_t page_count() const { return page_count_; }
  uint64_t free_head() const { return free_head_; }

 private:
  PageFile(int fd, std::string path) : fd_(fd), path_(std::move(path)) {}
  Status write_meta();
  Status load_meta();
  Status write_raw(uint64_t id, Page& page);

  int fd_;
  std::string path_;
  uint64_t page_count_ = 0;
  uint64_t free_head_ = 0;  // 0 means empty; page 0 is always the meta page
};

}  // namespace og
