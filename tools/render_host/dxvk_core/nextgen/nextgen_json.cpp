#include "nextgen_json.h"
#include <charconv>
#include <cmath>
#include <fstream>

namespace warvk::cinema {
namespace {
class Parser {
  std::string_view s;
  size_t at = 0;
  char peek() const { return at < s.size() ? s[at] : '\0'; }
  bool take(char c) { if (peek() != c) return false; ++at; return true; }
  void space() { while (peek() == ' ' || peek() == '\t' || peek() == '\r' || peek() == '\n') ++at; }
  [[noreturn]] void fail(const char* what) const {
    size_t line = 1, column = 1;
    for (size_t i = 0; i < at; ++i) {
      if (s[i] == '\n') { ++line; column = 1; } else ++column;
    }
    throw std::runtime_error("JSON " + std::to_string(line) + ":" + std::to_string(column) + " " + what);
  }
  void expect(char c) { if (!take(c)) fail("unexpected character"); }
  uint32_t hex() {
    uint32_t code = 0;
    for (int i = 0; i < 4; ++i) {
      char c = peek();
      if (c >= '0' && c <= '9') code = code * 16 + c - '0';
      else if ((c | 32) >= 'a' && (c | 32) <= 'f') code = code * 16 + (c | 32) - 'a' + 10;
      else fail("invalid unicode escape");
      ++at;
    }
    return code;
  }
  void appendUtf8(std::string& out, uint32_t v) {
    if (v < 128) { out += char(v); return; }
    unsigned n = v < 0x800 ? 2 : v < 0x10000 ? 3 : 4;
    out += char((0xffu << (8 - n)) | (v >> (6 * (n-1))));
    while (--n) out += char(0x80 | ((v >> (6 * (n-1))) & 63));
  }
  std::string string() {
    expect('"');
    std::string out;
    while (!take('"')) {
      unsigned char c = peek();
      if (c < 32) fail("unterminated string or control byte");
      ++at;
      if (c >= 128) {
        unsigned count = c < 224 ? 1 : c < 240 ? 2 : 3;
        uint32_t v = c & (0x3f >> count);
        if (c < 194 || c > 244) fail("invalid UTF-8");
        for (unsigned i = 0; i < count; ++i) {
          unsigned char b = peek(); if ((b & 192) != 128) fail("invalid UTF-8 continuation");
          ++at; v = (v << 6) | (b & 63);
        }
        if ((count == 2 && v < 2048) || (count == 3 && v < 65536) ||
            v > 0x10ffff || (v >= 0xd800 && v <= 0xdfff)) fail("invalid UTF-8 scalar");
        appendUtf8(out, v); continue;
      }
      if (c != '\\') { out += char(c); continue; }
      c = peek(); if (!c) fail("unfinished escape"); ++at;
      switch (c) {
        case '"': case '\\': case '/': out += char(c); break;
        case 'b': out += '\b'; break; case 'f': out += '\f'; break;
        case 'n': out += '\n'; break; case 'r': out += '\r'; break; case 't': out += '\t'; break;
        case 'u': {
          auto v = hex();
          if (v >= 0xd800 && v <= 0xdbff) {
            expect('\\'); expect('u'); auto low = hex();
            if (low < 0xdc00 || low > 0xdfff) fail("invalid surrogate pair");
            v = 0x10000 + ((v - 0xd800) << 10) + low - 0xdc00;
          } else if (v >= 0xdc00 && v <= 0xdfff) fail("unexpected low surrogate");
          appendUtf8(out, v); break;
        }
        default: fail("invalid string escape");
      }
    }
    return out;
  }
  void digits() {
    if (peek() < '0' || peek() > '9') fail("expected digit");
    do { ++at; } while (peek() >= '0' && peek() <= '9');
  }
  Json item(unsigned depth) {
    if (depth > 96) fail("nesting limit");
    space();
    if (take('{')) {
      Json::Object object; space();
      if (!take('}')) do {
        space(); auto key = string(); space(); expect(':');
        if (!object.emplace(key, item(depth+1)).second) fail("duplicate object key");
        space(); if (take('}')) break; expect(',');
      } while (true);
      return {std::move(object)};
    }
    if (take('[')) {
      Json::Array array; space();
      if (!take(']')) do {
        array.push_back(item(depth+1)); space(); if (take(']')) break; expect(',');
      } while (true);
      return {std::move(array)};
    }
    if (peek() == '"') return {string()};
    for (auto literal : {"null","true","false"}) {
      std::string_view word(literal);
      if (s.substr(at,word.size()) == word) {
        at += word.size(); return word == "null" ? Json{} : Json{word == "true"};
      }
    }
    size_t begin = at;
    take('-'); if (!take('0')) digits();
    if (take('.')) digits();
    if (take('E') || take('e')) { if (!take('+')) take('-'); digits(); }
    auto token = std::string(s.substr(begin, at-begin));
    char* end = nullptr;
    double v = std::strtod(token.c_str(), &end);
    if (*end || !std::isfinite(v)) fail("number out of range");
    return {v};
  }
public:
  explicit Parser(std::string_view source) : s(source) {}
  Json run() { auto root = item(0); space(); if (at != s.size()) fail("trailing data"); return root; }
};
}
Json parseJson(std::string_view source) { return Parser(source).run(); }
std::vector<uint8_t> readBytes(const std::filesystem::path& path, size_t limit) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  auto n = in.tellg();
  if (n < 0 || uint64_t(n) > limit) throw std::runtime_error("unreadable or oversized file " + path.u8string());
  std::vector<uint8_t> bytes(static_cast<size_t>(n)); in.seekg(0);
  if (!in.read(reinterpret_cast<char*>(bytes.data()), n)) throw std::runtime_error("short read " + path.u8string());
  return bytes;
}
Json readJson(const std::filesystem::path& path) {
  auto b = readBytes(path, 32u << 20);
  try { return parseJson({reinterpret_cast<const char*>(b.data()), b.size()}); }
  catch (const std::exception& e) { throw std::runtime_error(path.u8string() + " " + e.what()); }
}
bool Json::has(std::string_view k) const {
  auto p = std::get_if<Object>(&value); return p && p->find(k) != p->end();
}
const Json& Json::operator[](std::string_view k) const {
  static const Json missing;
  if (!has(k)) return missing;
  return as<Object>().find(k)->second;
}
double Json::number(std::string_view k,double d) const { return has(k) ? (*this)[k].as<double>() : d; }
bool Json::flag(std::string_view k,bool d) const { return has(k) ? (*this)[k].as<bool>() : d; }
std::string Json::str(std::string_view k,std::string d) const { return has(k) ? (*this)[k].as<std::string>() : d; }
const Json::Array& Json::list(std::string_view k) const { static const Array empty; return has(k) ? (*this)[k].as<Array>() : empty; }
}
