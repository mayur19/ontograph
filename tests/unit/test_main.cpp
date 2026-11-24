#include <stdexcept>

#include "test.h"

namespace og::test {

namespace {
struct Failure : std::runtime_error {
  using std::runtime_error::runtime_error;
};
}  // namespace

std::vector<Case>& registry() {
  static std::vector<Case> cases;
  return cases;
}

void fail(const char* file, int line, const std::string& msg) {
  throw Failure(std::string(file) + ":" + std::to_string(line) + ": " + msg);
}

}  // namespace og::test

int main(int argc, char** argv) {
  std::string filter = argc > 1 ? argv[1] : "";
  int passed = 0, failed = 0;
  for (const auto& c : og::test::registry()) {
    if (!filter.empty() && std::string(c.name).find(filter) == std::string::npos) continue;
    try {
      c.fn();
      ++passed;
    } catch (const std::exception& e) {
      ++failed;
      std::printf("FAIL %s\n  %s\n", c.name, e.what());
    }
  }
  std::printf("%d passed, %d failed\n", passed, failed);
  return failed == 0 ? 0 : 1;
}
