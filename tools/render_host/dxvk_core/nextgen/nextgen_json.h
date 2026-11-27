#pragma once
#include <filesystem>
#include <map>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace warvk::cinema {
struct Json {
  using Array = std::vector<Json>;
  using Object = std::map<std::string, Json, std::less<>>;
  std::variant<std::nullptr_t, bool, double, std::string, Array, Object> value = nullptr;
  bool has(std::string_view key) const;
  const Json& operator[](std::string_view key) const;
  template<class T> const T& as() const {
    if (auto p = std::get_if<T>(&value)) return *p;
    throw std::runtime_error("cinematic JSON type mismatch");
  }
  double number(std::string_view key, double fallback) const;
  bool flag(std::string_view key, bool fallback = false) const;
  std::string str(std::string_view key, std::string fallback = {}) const;
  const Array& list(std::string_view key) const;
};
Json parseJson(std::string_view source);
Json readJson(const std::filesystem::path& path);
std::vector<uint8_t> readBytes(const std::filesystem::path& path, size_t limit);
}
