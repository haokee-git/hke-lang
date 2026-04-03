#include "hlsp/json.hpp"
#include <cctype>
#include <sstream>
#include <stdexcept>

namespace hke::json {

// ── Parser ─────────────────────────────────────────────────────────────────

class JsonParser {
 public:
  explicit JsonParser(const std::string& s) : s_(s) {}

  ValuePtr parse() {
    skip_ws();
    auto v = parse_value();
    skip_ws();
    return v;
  }

 private:
  const std::string& s_;
  size_t pos_ = 0;

  char peek() const { return pos_ < s_.size() ? s_[pos_] : '\0'; }
  char advance() { return pos_ < s_.size() ? s_[pos_++] : '\0'; }
  bool at_end() const { return pos_ >= s_.size(); }

  void skip_ws() {
    while (!at_end() && std::isspace(peek())) advance();
  }

  void expect_char(char c) {
    if (peek() != c)
      throw std::runtime_error(std::string("JSON parse error: expected '") +
                               c + "' at pos " + std::to_string(pos_));
    advance();
  }

  ValuePtr parse_value() {
    skip_ws();
    char c = peek();
    if (c == '"') return parse_string_val();
    if (c == '{') return parse_object();
    if (c == '[') return parse_array();
    if (c == 't' || c == 'f') return parse_bool();
    if (c == 'n') return parse_null();
    if (c == '-' || std::isdigit(c)) return parse_number();
    throw std::runtime_error(std::string("JSON: unexpected char '") + c + "'");
  }

  ValuePtr parse_string_val() {
    return str_val(parse_string());
  }

  std::string parse_string() {
    expect_char('"');
    std::string result;
    while (!at_end() && peek() != '"') {
      char c = advance();
      if (c == '\\') {
        char e = advance();
        switch (e) {
          case '"':  result += '"';  break;
          case '\\': result += '\\'; break;
          case '/':  result += '/';  break;
          case 'n':  result += '\n'; break;
          case 'r':  result += '\r'; break;
          case 't':  result += '\t'; break;
          case 'b':  result += '\b'; break;
          case 'f':  result += '\f'; break;
          case 'u': {
            // Skip unicode escape (simplified)
            for (int i = 0; i < 4; ++i) advance();
            result += '?';
            break;
          }
          default: result += e; break;
        }
      } else {
        result += c;
      }
    }
    expect_char('"');
    return result;
  }

  ValuePtr parse_object() {
    advance();  // '{'
    Object obj;
    skip_ws();
    while (!at_end() && peek() != '}') {
      skip_ws();
      std::string key = parse_string();
      skip_ws();
      expect_char(':');
      skip_ws();
      auto val = parse_value();
      obj[key] = val;
      skip_ws();
      if (peek() == ',') advance();
      skip_ws();
    }
    expect_char('}');
    return obj_val(std::move(obj));
  }

  ValuePtr parse_array() {
    advance();  // '['
    Array arr;
    skip_ws();
    while (!at_end() && peek() != ']') {
      arr.push_back(parse_value());
      skip_ws();
      if (peek() == ',') advance();
      skip_ws();
    }
    expect_char(']');
    return arr_val(std::move(arr));
  }

  ValuePtr parse_bool() {
    if (s_.substr(pos_, 4) == "true") { pos_ += 4; return bool_val(true); }
    if (s_.substr(pos_, 5) == "false") { pos_ += 5; return bool_val(false); }
    throw std::runtime_error("JSON: invalid boolean");
  }

  ValuePtr parse_null() {
    if (s_.substr(pos_, 4) == "null") { pos_ += 4; return null_val(); }
    throw std::runtime_error("JSON: invalid null");
  }

  ValuePtr parse_number() {
    size_t start = pos_;
    bool is_float = false;
    if (peek() == '-') advance();
    while (!at_end() && std::isdigit(peek())) advance();
    if (!at_end() && peek() == '.') { is_float = true; advance(); }
    while (!at_end() && std::isdigit(peek())) advance();
    if (!at_end() && (peek() == 'e' || peek() == 'E')) {
      is_float = true; advance();
      if (!at_end() && (peek() == '+' || peek() == '-')) advance();
      while (!at_end() && std::isdigit(peek())) advance();
    }
    std::string num = s_.substr(start, pos_ - start);
    if (is_float) return std::make_shared<Value>(std::stod(num));
    return int_val(std::stoll(num));
  }
};

ValuePtr parse(const std::string& s) {
  JsonParser p(s);
  return p.parse();
}

// ── Serializer ─────────────────────────────────────────────────────────────

static std::string escape_string(const std::string& s) {
  std::string r = "\"";
  for (char c : s) {
    switch (c) {
      case '"':  r += "\\\""; break;
      case '\\': r += "\\\\"; break;
      case '\n': r += "\\n";  break;
      case '\r': r += "\\r";  break;
      case '\t': r += "\\t";  break;
      default:   r += c;      break;
    }
  }
  r += "\"";
  return r;
}

std::string serialize(const ValuePtr& v, bool pretty, int indent) {
  if (!v) return "null";
  std::string ind(indent * 2, ' ');
  std::string ind1((indent + 1) * 2, ' ');
  switch (v->kind) {
    case ValueKind::kNull:   return "null";
    case ValueKind::kBool:   return v->b ? "true" : "false";
    case ValueKind::kInt:    return std::to_string(v->i);
    case ValueKind::kDouble: {
      std::ostringstream ss;
      ss << v->d;
      return ss.str();
    }
    case ValueKind::kString: return escape_string(v->s);
    case ValueKind::kArray: {
      if (v->arr.empty()) return "[]";
      std::string s = "[";
      if (pretty) s += "\n";
      for (size_t i = 0; i < v->arr.size(); ++i) {
        if (pretty) s += ind1;
        s += serialize(v->arr[i], pretty, indent + 1);
        if (i + 1 < v->arr.size()) s += ",";
        if (pretty) s += "\n";
      }
      if (pretty) s += ind;
      s += "]";
      return s;
    }
    case ValueKind::kObject: {
      if (v->obj.empty()) return "{}";
      std::string s = "{";
      if (pretty) s += "\n";
      size_t i = 0;
      for (auto& [k, val] : v->obj) {
        if (pretty) s += ind1;
        s += escape_string(k) + ":";
        if (pretty) s += " ";
        s += serialize(val, pretty, indent + 1);
        if (i + 1 < v->obj.size()) s += ",";
        if (pretty) s += "\n";
        ++i;
      }
      if (pretty) s += ind;
      s += "}";
      return s;
    }
  }
  return "null";
}

}  // namespace hke::json
