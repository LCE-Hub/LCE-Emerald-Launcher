#include "Converter/Java/Nbt.hpp"
#include <cstring>
#include <zlib.h>
namespace emerald::converter::java {
namespace {
std::uint16_t read_be_u16(const std::vector<std::uint8_t> &d, std::size_t o) {
  return static_cast<std::uint16_t>((static_cast<std::uint16_t>(d[o]) << 8) |
                                    static_cast<std::uint16_t>(d[o + 1]));
}
std::int16_t read_be_i16(const std::vector<std::uint8_t> &d, std::size_t o) {
  return static_cast<std::int16_t>(read_be_u16(d, o));
}
std::int32_t read_be_i32(const std::vector<std::uint8_t> &d, std::size_t o) {
  return static_cast<std::int32_t>((static_cast<std::uint32_t>(d[o]) << 24) |
                                    (static_cast<std::uint32_t>(d[o + 1]) << 16) |
                                    (static_cast<std::uint32_t>(d[o + 2]) << 8) |
                                    static_cast<std::uint32_t>(d[o + 3]));
}
std::int64_t read_be_i64(const std::vector<std::uint8_t> &d, std::size_t o) {
  std::uint64_t v = 0;
  for (int i = 0; i < 8; ++i) v = (v << 8) | d[o + i];
  return static_cast<std::int64_t>(v);
}
float read_be_f32(const std::vector<std::uint8_t> &d, std::size_t o) {
  std::uint32_t u = static_cast<std::uint32_t>(read_be_i32(d, o));
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
double read_be_f64(const std::vector<std::uint8_t> &d, std::size_t o) {
  std::uint64_t u = static_cast<std::uint64_t>(read_be_i64(d, o));
  double f;
  std::memcpy(&f, &u, 8);
  return f;
}

void append_be16(std::vector<std::uint8_t> &out, std::int16_t v) {
  auto u = static_cast<std::uint16_t>(v);
  out.push_back(static_cast<std::uint8_t>((u >> 8) & 0xFF));
  out.push_back(static_cast<std::uint8_t>(u & 0xFF));
}
void append_be32(std::vector<std::uint8_t> &out, std::int32_t v) {
  auto u = static_cast<std::uint32_t>(v);
  out.push_back(static_cast<std::uint8_t>((u >> 24) & 0xFF));
  out.push_back(static_cast<std::uint8_t>((u >> 16) & 0xFF));
  out.push_back(static_cast<std::uint8_t>((u >> 8) & 0xFF));
  out.push_back(static_cast<std::uint8_t>(u & 0xFF));
}
void append_be64(std::vector<std::uint8_t> &out, std::int64_t v) {
  auto u = static_cast<std::uint64_t>(v);
  for (int i = 7; i >= 0; --i)
    out.push_back(static_cast<std::uint8_t>((u >> (i * 8)) & 0xFF));
}
void append_bef32(std::vector<std::uint8_t> &out, float f) {
  std::uint32_t u;
  std::memcpy(&u, &f, 4);
  append_be32(out, static_cast<std::int32_t>(u));
}
void append_bef64(std::vector<std::uint8_t> &out, double f) {
  std::uint64_t u;
  std::memcpy(&u, &f, 8);
  append_be64(out, static_cast<std::int64_t>(u));
}

bool read_string(const std::vector<std::uint8_t> &data, std::size_t pos,
                 std::string &out, std::size_t &new_pos) {
  if (pos + 2 > data.size()) return false;
  std::size_t len = read_be_u16(data, pos);
  std::size_t start = pos + 2;
  if (start + len > data.size()) return false;
  out.assign(reinterpret_cast<const char *>(&data[start]), len);
  new_pos = start + len;
  return true;
}
void write_string(std::vector<std::uint8_t> &out, const std::string &s) {
  append_be16(out, static_cast<std::int16_t>(s.size()));
  out.insert(out.end(), s.begin(), s.end());
}

std::uint8_t tag_type_id(const NbtValue &v) {
  if (v.get<std::int8_t>()) return 1;
  if (v.get<std::int16_t>()) return 2;
  if (v.get<std::int32_t>()) return 3;
  if (v.get<std::int64_t>()) return 4;
  if (v.get<float>()) return 5;
  if (v.get<double>()) return 6;
  if (v.get<NbtValue::ByteArray>()) return 7;
  if (v.get<std::string>()) return 8;
  if (v.get<NbtValue::List>()) return 9;
  if (v.get<NbtValue::CompoundPtr>()) return 10;
  if (v.get<NbtValue::IntArray>()) return 11;
  if (v.get<NbtValue::LongArray>()) return 12;
  return 0;
}

bool read_value(const std::vector<std::uint8_t> &data, std::size_t pos,
                std::uint8_t type, NbtValue &out, std::size_t &new_pos);
bool read_compound_payload(const std::vector<std::uint8_t> &data,
                           std::size_t pos, NbtCompound &compound,
                           std::size_t &new_pos) {
  compound = NbtCompound{};
  for (;;) {
    if (pos >= data.size()) return false;
    std::uint8_t type = data[pos++];
    if (type == 0) break;
    std::string name;
    if (!read_string(data, pos, name, pos)) return false;
    NbtValue val;
    if (!read_value(data, pos, type, val, pos)) return false;
    compound.tags.emplace_back(std::move(name), std::move(val));
  }
  new_pos = pos;
  return true;
}

bool read_value(const std::vector<std::uint8_t> &data, std::size_t pos,
                std::uint8_t type, NbtValue &out, std::size_t &new_pos) {
  switch (type) {
  case 1:
    if (pos + 1 > data.size()) return false;
    out = NbtValue(static_cast<std::int8_t>(data[pos]));
    new_pos = pos + 1;
    return true;
  case 2:
    if (pos + 2 > data.size()) return false;
    out = NbtValue(read_be_i16(data, pos));
    new_pos = pos + 2;
    return true;
  case 3:
    if (pos + 4 > data.size()) return false;
    out = NbtValue(read_be_i32(data, pos));
    new_pos = pos + 4;
    return true;
  case 4:
    if (pos + 8 > data.size()) return false;
    out = NbtValue(read_be_i64(data, pos));
    new_pos = pos + 8;
    return true;
  case 5:
    if (pos + 4 > data.size()) return false;
    out = NbtValue(read_be_f32(data, pos));
    new_pos = pos + 4;
    return true;
  case 6:
    if (pos + 8 > data.size()) return false;
    out = NbtValue(read_be_f64(data, pos));
    new_pos = pos + 8;
    return true;
  case 7: {
    if (pos + 4 > data.size()) return false;
    std::size_t len = static_cast<std::uint32_t>(read_be_i32(data, pos));
    std::size_t start = pos + 4;
    if (start + len > data.size()) return false;
    out = NbtValue(NbtValue::ByteArray(data.begin() + start,
                                       data.begin() + start + len));
    new_pos = start + len;
    return true;
  }
  case 8: {
    std::string s;
    if (!read_string(data, pos, s, new_pos)) return false;
    out = NbtValue(std::move(s));
    return true;
  }
  case 9: {
    if (pos + 5 > data.size()) return false;
    std::uint8_t elem = data[pos];
    std::size_t count = static_cast<std::uint32_t>(read_be_i32(data, pos + 1));
    std::size_t p = pos + 5;
    NbtValue::List list;
    list.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
      NbtValue item;
      if (!read_value(data, p, elem, item, p)) return false;
      list.push_back(std::move(item));
    }
    out = NbtValue(std::move(list));
    new_pos = p;
    return true;
  }
  case 10: {
    NbtCompound c;
    if (!read_compound_payload(data, pos, c, new_pos)) return false;
    out = NbtValue(std::move(c));
    return true;
  }
  case 11: {
    if (pos + 4 > data.size()) return false;
    std::size_t len = static_cast<std::uint32_t>(read_be_i32(data, pos));
    std::size_t start = pos + 4;
    if (start + len * 4 > data.size()) return false;
    NbtValue::IntArray arr;
    arr.reserve(len);
    for (std::size_t i = 0; i < len; ++i)
      arr.push_back(read_be_i32(data, start + i * 4));
    out = NbtValue(std::move(arr));
    new_pos = start + len * 4;
    return true;
  }
  case 12: {
    if (pos + 4 > data.size()) return false;
    std::size_t len = static_cast<std::uint32_t>(read_be_i32(data, pos));
    std::size_t start = pos + 4;
    if (start + len * 8 > data.size()) return false;
    NbtValue::LongArray arr;
    arr.reserve(len);
    for (std::size_t i = 0; i < len; ++i)
      arr.push_back(read_be_i64(data, start + i * 8));
    out = NbtValue(std::move(arr));
    new_pos = start + len * 8;
    return true;
  }
  default:
    return false;
  }
}

void write_value(std::vector<std::uint8_t> &out, const NbtValue &value);
void write_compound_payload(std::vector<std::uint8_t> &out,
                            const NbtCompound &compound) {
  for (const auto &[name, value] : compound.tags) {
    out.push_back(tag_type_id(value));
    write_string(out, name);
    write_value(out, value);
  }
}

void write_value(std::vector<std::uint8_t> &out, const NbtValue &value) {
  if (auto *p = value.get<std::int8_t>()) {
    out.push_back(static_cast<std::uint8_t>(*p));
  } else if (auto *p = value.get<std::int16_t>()) {
    append_be16(out, *p);
  } else if (auto *p = value.get<std::int32_t>()) {
    append_be32(out, *p);
  } else if (auto *p = value.get<std::int64_t>()) {
    append_be64(out, *p);
  } else if (auto *p = value.get<float>()) {
    append_bef32(out, *p);
  } else if (auto *p = value.get<double>()) {
    append_bef64(out, *p);
  } else if (auto *p = value.get<NbtValue::ByteArray>()) {
    append_be32(out, static_cast<std::int32_t>(p->size()));
    out.insert(out.end(), p->begin(), p->end());
  } else if (auto *p = value.get<std::string>()) {
    write_string(out, *p);
  } else if (auto *p = value.get<NbtValue::List>()) {
    std::uint8_t elem = p->empty() ? 0 : tag_type_id((*p)[0]);
    out.push_back(elem);
    append_be32(out, static_cast<std::int32_t>(p->size()));
    for (const auto &item : *p) write_value(out, item);
  } else if (auto *p = value.get<NbtValue::CompoundPtr>()) {
    if (*p) write_compound_payload(out, **p);
    else { NbtCompound empty; write_compound_payload(out, empty); }
    out.push_back(0);
  } else if (auto *p = value.get<NbtValue::IntArray>()) {
    append_be32(out, static_cast<std::int32_t>(p->size()));
    for (auto i : *p) append_be32(out, i);
  } else if (auto *p = value.get<NbtValue::LongArray>()) {
    append_be32(out, static_cast<std::int32_t>(p->size()));
    for (auto i : *p) append_be64(out, i);
  }
}

bool zlib_inflate(const std::vector<std::uint8_t> &in,
                  std::vector<std::uint8_t> &out, int window_bits) {
  z_stream strm{};
  strm.next_in = const_cast<Bytef *>(in.data());
  strm.avail_in = static_cast<uInt>(in.size());
  if (inflateInit2(&strm, window_bits) != Z_OK) return false;
  int ret;
  do {
    std::size_t old = out.size();
    out.resize(old + 32768);
    strm.next_out = out.data() + old;
    strm.avail_out = 32768;
    ret = inflate(&strm, Z_NO_FLUSH);
    if (ret != Z_OK && ret != Z_STREAM_END && ret != Z_BUF_ERROR) {
      inflateEnd(&strm);
      return false;
    }
    out.resize(old + (32768 - strm.avail_out));
  } while (ret != Z_STREAM_END);
  inflateEnd(&strm);
  return true;
}

std::vector<std::uint8_t> zlib_deflate(const std::vector<std::uint8_t> &in,
                                       int level, int window_bits) {
  z_stream strm{};
  if (deflateInit2(&strm, level, Z_DEFLATED, window_bits, 8,
                   Z_DEFAULT_STRATEGY) != Z_OK) {
    return {};
  }
  strm.next_in = const_cast<Bytef *>(in.data());
  strm.avail_in = static_cast<uInt>(in.size());
  std::vector<std::uint8_t> out;
  int ret;
  do {
    std::size_t old = out.size();
    out.resize(old + 32768);
    strm.next_out = out.data() + old;
    strm.avail_out = 32768;
    ret = deflate(&strm, Z_FINISH);
    out.resize(old + (32768 - strm.avail_out));
  } while (ret == Z_OK);
  deflateEnd(&strm);
  if (ret != Z_STREAM_END) return {};
  return out;
}

} // namespace

void NbtCompound::insert(const std::string &key, NbtValue value) {
  for (auto &t : tags) {
    if (t.first == key) {
      t.second = std::move(value);
      return;
    }
  }
  tags.emplace_back(key, std::move(value));
}
const NbtValue *NbtCompound::get(const std::string &key) const {
  for (const auto &t : tags) if (t.first == key) return &t.second;
  return nullptr;
}
NbtValue *NbtCompound::get(const std::string &key) {
  for (auto &t : tags) if (t.first == key) return &t.second;
  return nullptr;
}
bool NbtCompound::contains(const std::string &key) const { return get(key) != nullptr; }
void NbtCompound::remove(const std::string &key) {
  std::vector<std::pair<std::string, NbtValue>> next;
  next.reserve(tags.size());
  for (auto &t : tags) if (t.first != key) next.push_back(std::move(t));
  tags.swap(next);
}
const NbtCompound *NbtCompound::compound(const std::string &key) const {
  auto *v = get(key);
  return v ? v->compound() : nullptr;
}
NbtCompound *NbtCompound::compound(const std::string &key) {
  auto *v = get(key);
  return v ? v->compound() : nullptr;
}
std::optional<std::int8_t> NbtCompound::byte(const std::string &key) const {
  auto *v = get(key); if (!v) return std::nullopt;
  if (auto *p = v->get<std::int8_t>()) return *p;
  return std::nullopt;
}
std::optional<std::int16_t> NbtCompound::i16(const std::string &key) const {
  auto *v = get(key); if (!v) return std::nullopt;
  if (auto *p = v->get<std::int16_t>()) return *p;
  return std::nullopt;
}
std::optional<std::int32_t> NbtCompound::i32(const std::string &key) const {
  auto *v = get(key); if (!v) return std::nullopt;
  if (auto *p = v->get<std::int32_t>()) return *p;
  return std::nullopt;
}
std::optional<std::int64_t> NbtCompound::i64(const std::string &key) const {
  auto *v = get(key); if (!v) return std::nullopt;
  if (auto *p = v->get<std::int64_t>()) return *p;
  return std::nullopt;
}
std::optional<std::string> NbtCompound::string(const std::string &key) const {
  auto *v = get(key); if (!v) return std::nullopt;
  if (auto *p = v->get<std::string>()) return *p;
  return std::nullopt;
}
const std::vector<std::uint8_t> *NbtCompound::byte_array(const std::string &key) const {
  auto *v = get(key); return v ? v->get<NbtValue::ByteArray>() : nullptr;
}
const std::vector<std::int32_t> *NbtCompound::int_array(const std::string &key) const {
  auto *v = get(key); return v ? v->get<NbtValue::IntArray>() : nullptr;
}
const std::vector<std::int64_t> *NbtCompound::long_array(const std::string &key) const {
  auto *v = get(key); return v ? v->get<NbtValue::LongArray>() : nullptr;
}
const NbtValue::List *NbtCompound::list(const std::string &key) const {
  auto *v = get(key); return v ? v->get<NbtValue::List>() : nullptr;
}

std::optional<NbtCompound> read_nbt(const std::vector<std::uint8_t> &data,
                                    std::string &error) {
  if (data.empty()) { error = "empty NBT data"; return std::nullopt; }
  std::size_t pos = 0;
  std::uint8_t type = data[pos++];
  if (type != 10) { error = "root tag is not compound"; return std::nullopt; }
  std::string name;
  if (!read_string(data, pos, name, pos)) { error = "bad root name"; return std::nullopt; }
  NbtCompound root;
  if (!read_compound_payload(data, pos, root, pos)) { error = "bad NBT payload"; return std::nullopt; }
  root.name = name;
  return root;
}

std::vector<std::uint8_t> write_nbt(const NbtCompound &compound) {
  std::vector<std::uint8_t> out;
  out.push_back(10);
  write_string(out, compound.name);
  write_compound_payload(out, compound);
  out.push_back(0);
  return out;
}

std::optional<NbtCompound> read_gzip_nbt(const std::vector<std::uint8_t> &data,
                                         std::string &error) {
  std::vector<std::uint8_t> raw;
  if (!zlib_inflate(data, raw, 15 + 16)) { error = "gzip decompress failed"; return std::nullopt; }
  return read_nbt(raw, error);
}

std::vector<std::uint8_t> write_gzip_nbt(const NbtCompound &compound) {
  return zlib_deflate(write_nbt(compound), Z_BEST_COMPRESSION, 15 + 16);
}

std::uint8_t get_nibble(const std::vector<std::uint8_t> &data, std::size_t index) {
  std::size_t byte_index = index >> 1;
  if (byte_index >= data.size()) return 0;
  std::uint8_t b = data[byte_index];
  return (index & 1) == 0 ? (b & 0x0F) : static_cast<std::uint8_t>((b >> 4) & 0x0F);
}

void set_nibble(std::vector<std::uint8_t> &data, std::size_t index,
                std::uint8_t value) {
  std::size_t byte_index = index >> 1;
  if (byte_index >= data.size()) return;
  std::uint8_t val = value & 0x0F;
  if ((index & 1) == 0) data[byte_index] = (data[byte_index] & 0xF0) | val;
  else data[byte_index] = (data[byte_index] & 0x0F) | static_cast<std::uint8_t>(val << 4);
}

} // namespace emerald::converter::java
