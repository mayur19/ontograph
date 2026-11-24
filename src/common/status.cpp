#include "common/status.h"

namespace og {

const char* code_name(Code c) {
  switch (c) {
    case Code::Ok: return "OK";
    case Code::NotImplemented: return "NOT_IMPLEMENTED";
    case Code::InvalidArgument: return "INVALID_ARGUMENT";
    case Code::Syntax: return "SYNTAX";
    case Code::Schema: return "SCHEMA";
    case Code::Type: return "TYPE";
    case Code::Overflow: return "OVERFLOW";
    case Code::Corruption: return "CORRUPTION";
    case Code::IoError: return "IO";
    case Code::NotFound: return "NOT_FOUND";
    case Code::Full: return "FULL";
    case Code::Conflict: return "CONFLICT";
  }
  return "UNKNOWN";
}

std::string Status::to_string() const {
  if (is_ok()) return "OK";
  return std::string(code_name(code_)) + ": " + message_;
}

Status not_implemented(const char* task, const char* what) {
  return Status(Code::NotImplemented, std::string(what) + " is not implemented yet (" + task + ")");
}

}  // namespace og
