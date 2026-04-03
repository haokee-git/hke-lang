#pragma once
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace hke::json {

struct Value;
using ValuePtr = std::shared_ptr<Value>;
using Array  = std::vector<ValuePtr>;
using Object = std::map<std::string, ValuePtr>;

enum class ValueKind { kNull, kBool, kInt, kDouble, kString, kArray, kObject };

struct Value {
  ValueKind kind = ValueKind::kNull;
  bool       b   = false;
  long long  i   = 0;
  double     d   = 0.0;
  std::string s;
  Array  arr;
  Object obj;

  // Constructors
  Value() = default;
  explicit Value(bool v)              : kind(ValueKind::kBool),   b(v) {}
  explicit Value(long long v)         : kind(ValueKind::kInt),    i(v) {}
  explicit Value(double v)            : kind(ValueKind::kDouble), d(v) {}
  explicit Value(std::string v)       : kind(ValueKind::kString), s(std::move(v)) {}
  explicit Value(Array v)             : kind(ValueKind::kArray),  arr(std::move(v)) {}
  explicit Value(Object v)            : kind(ValueKind::kObject), obj(std::move(v)) {}

  // Accessors
  bool        as_bool()   const { return b; }
  long long   as_int()    const { return i; }
  double      as_double() const { return d; }
  const std::string& as_string() const { return s; }
  const Array&  as_array()  const { return arr; }
  const Object& as_object() const { return obj; }

  bool is_null()   const { return kind == ValueKind::kNull; }
  bool is_bool()   const { return kind == ValueKind::kBool; }
  bool is_int()    const { return kind == ValueKind::kInt; }
  bool is_double() const { return kind == ValueKind::kDouble; }
  bool is_string() const { return kind == ValueKind::kString; }
  bool is_array()  const { return kind == ValueKind::kArray; }
  bool is_object() const { return kind == ValueKind::kObject; }

  // Object field access (returns null if missing)
  ValuePtr get(const std::string& key) const {
    if (kind != ValueKind::kObject) return std::make_shared<Value>();
    auto it = obj.find(key);
    if (it == obj.end()) return std::make_shared<Value>();
    return it->second;
  }

  // Number (int or double)
  double as_number() const {
    if (kind == ValueKind::kInt)    return static_cast<double>(i);
    if (kind == ValueKind::kDouble) return d;
    return 0.0;
  }
};

// Parse a JSON string. Throws on error.
ValuePtr parse(const std::string& s);

// Serialize a JSON value to a string.
std::string serialize(const ValuePtr& v, bool pretty = false, int indent = 0);

// Convenience builders
inline ValuePtr null_val() { return std::make_shared<Value>(); }
inline ValuePtr bool_val(bool v) { return std::make_shared<Value>(v); }
inline ValuePtr int_val(long long v) { return std::make_shared<Value>(v); }
inline ValuePtr str_val(const std::string& v) { return std::make_shared<Value>(v); }
inline ValuePtr arr_val(Array v = {}) { return std::make_shared<Value>(std::move(v)); }
inline ValuePtr obj_val(Object v = {}) { return std::make_shared<Value>(std::move(v)); }

}  // namespace hke::json
