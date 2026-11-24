// Status and Result types used across the code base. Errors carry a code
// that the conformance runner compares between engine and reference, so the
// set of codes is part of the query contract (docs/SPEC.md §9).
#pragma once

#include <string>
#include <utility>
#include <variant>

namespace og {

enum class Code {
  Ok,
  NotImplemented,
  InvalidArgument,
  Syntax,
  Schema,
  Type,
  Overflow,
  Corruption,
  IoError,
  NotFound,
  Full,
  Conflict,
};

const char* code_name(Code c);

class Status {
 public:
  Status() = default;
  Status(Code code, std::string message) : code_(code), message_(std::move(message)) {}

  static Status ok() { return Status(); }

  bool is_ok() const { return code_ == Code::Ok; }
  Code code() const { return code_; }
  const std::string& message() const { return message_; }
  std::string to_string() const;

 private:
  Code code_ = Code::Ok;
  std::string message_;
};

// not_implemented builds the error returned by every stub. The task id points
// at docs/TASKS.md so a failing run says exactly which ticket is missing.
Status not_implemented(const char* task, const char* what);

template <class T>
class Result {
 public:
  Result(T value) : v_(std::move(value)) {}
  Result(Status status) : v_(std::move(status)) {}

  bool is_ok() const { return std::holds_alternative<T>(v_); }
  T& value() { return std::get<T>(v_); }
  const T& value() const { return std::get<T>(v_); }
  Status status() const { return is_ok() ? Status::ok() : std::get<Status>(v_); }

 private:
  std::variant<T, Status> v_;
};

}  // namespace og
