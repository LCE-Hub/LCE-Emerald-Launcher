#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>
namespace emerald::converter::java {
struct NbtCompound;
struct NbtValue {
  using List = std::vector<NbtValue>;
  using ByteArray = std::vector<std::uint8_t>;
  using IntArray = std::vector<std::int32_t>;
  using LongArray = std::vector<std::int64_t>;
  using CompoundPtr = std::shared_ptr<NbtCompound>;
  using Variant = std::variant<std::int8_t, std::int16_t, std::int32_t,
                               std::int64_t, float, double, ByteArray,
                               std::string, List, CompoundPtr, IntArray,
                               LongArray>;
  Variant v;
  NbtValue() : v(std::int8_t{0}) {}
  NbtValue(std::int8_t x) : v(x) {}
  NbtValue(std::int16_t x) : v(x) {}
  NbtValue(std::int32_t x) : v(x) {}
  NbtValue(std::int64_t x) : v(x) {}
  NbtValue(float x) : v(x) {}
  NbtValue(double x) : v(x) {}
  NbtValue(ByteArray x) : v(std::move(x)) {}
  NbtValue(std::string x) : v(std::move(x)) {}
  NbtValue(const char *x) : v(std::string(x)) {}
  NbtValue(List x) : v(std::move(x)) {}
  NbtValue(NbtCompound x);
  NbtValue(CompoundPtr x) : v(std::move(x)) {}
  NbtValue(IntArray x) : v(std::move(x)) {}
  NbtValue(LongArray x) : v(std::move(x)) {}
  template <typename T> const T *get() const { return std::get_if<T>(&v); }
  template <typename T> T *get() { return std::get_if<T>(&v); }
  const NbtCompound *compound() const;
  NbtCompound *compound();
};

struct NbtCompound {
  std::string name;
  std::vector<std::pair<std::string, NbtValue>> tags;
  NbtCompound() = default;
  explicit NbtCompound(std::string n) : name(std::move(n)) {}
  void insert(const std::string &key, NbtValue value);
  const NbtValue *get(const std::string &key) const;
  NbtValue *get(const std::string &key);
  bool contains(const std::string &key) const;
  void remove(const std::string &key);
  const NbtCompound *compound(const std::string &key) const;
  NbtCompound *compound(const std::string &key);
  std::optional<std::int8_t> byte(const std::string &key) const;
  std::optional<std::int16_t> i16(const std::string &key) const;
  std::optional<std::int32_t> i32(const std::string &key) const;
  std::optional<std::int64_t> i64(const std::string &key) const;
  std::optional<std::string> string(const std::string &key) const;
  const std::vector<std::uint8_t> *byte_array(const std::string &key) const;
  const std::vector<std::int32_t> *int_array(const std::string &key) const;
  const std::vector<std::int64_t> *long_array(const std::string &key) const;
  const NbtValue::List *list(const std::string &key) const;
};

inline NbtValue::NbtValue(NbtCompound x): v(std::make_shared<NbtCompound>(std::move(x))) {}
inline const NbtCompound *NbtValue::compound() const {
  if (auto *p = get<CompoundPtr>()) return p->get();
  return nullptr;
}
inline NbtCompound *NbtValue::compound() {
  if (auto *p = get<CompoundPtr>()) return p->get();
  return nullptr;
}

std::optional<NbtCompound> read_nbt(const std::vector<std::uint8_t> &data, std::string &error);
std::vector<std::uint8_t> write_nbt(const NbtCompound &compound);
std::optional<NbtCompound> read_gzip_nbt(const std::vector<std::uint8_t> &data, std::string &error);
std::vector<std::uint8_t> write_gzip_nbt(const NbtCompound &compound);
std::uint8_t get_nibble(const std::vector<std::uint8_t> &data, std::size_t index);
void set_nibble(std::vector<std::uint8_t> &data, std::size_t index,
                std::uint8_t value);

} // namespace emerald::converter::java
