#include "Converter/Java/Region.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <fstream>
#include <zlib.h>
namespace emerald::converter::java {
namespace {
constexpr std::size_t kSectorBytes = 4096;
std::vector<std::uint8_t> read_file_bytes(const std::filesystem::path &path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  in.seekg(0, std::ios::end);
  auto size = in.tellg();
  if (size <= 0) return {};
  std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
  in.seekg(0, std::ios::beg);
  in.read(reinterpret_cast<char *>(data.data()), size);
  return data;
}

bool zlib_inflate_buf(const std::uint8_t *in, std::size_t in_size, std::vector<std::uint8_t> &out, int window_bits) {
  z_stream strm{};
  strm.next_in = const_cast<Bytef *>(in);
  strm.avail_in = static_cast<uInt>(in_size);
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

std::vector<std::uint8_t> zlib_deflate_buf(const std::uint8_t *in,
                                           std::size_t in_size, int level) {
  z_stream strm{};
  if (deflateInit2(&strm, level, Z_DEFLATED, 15, 8, Z_DEFAULT_STRATEGY) != Z_OK)
    return {};
  strm.next_in = const_cast<Bytef *>(in);
  strm.avail_in = static_cast<uInt>(in_size);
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

std::int32_t parse_i32(const std::string &s) {
  try { return std::stoi(s); } catch (...) { return 0; }
}

std::pair<std::int32_t, std::int32_t> parse_region_coordinates(const std::string &filename) {
  std::filesystem::path p(filename);
  std::string name = p.stem().string();
  std::vector<std::string> parts;
  std::string cur;
  for (char c : name) {
    if (c == '.') { parts.push_back(cur); cur.clear(); }
    else cur.push_back(c);
  }
  parts.push_back(cur);
  if (parts.size() < 3) return {0, 0};
  return {parse_i32(parts[parts.size() - 2]), parse_i32(parts[parts.size() - 1])};
}

std::int64_t now_millis() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}
std::int32_t now_seconds() {
  using namespace std::chrono;
  return static_cast<std::int32_t>(duration_cast<seconds>(system_clock::now().time_since_epoch()).count());
}

} // namespace

std::int32_t floor_div(std::int32_t a, std::int32_t b) {
  std::int32_t q = a / b;
  std::int32_t r = a % b;
  if (r != 0 && ((r < 0) != (b < 0))) return q - 1;
  return q;
}

std::optional<JavaRegionReader> JavaRegionReader::open(const std::filesystem::path &path,
                                                       std::string &error) {
  JavaRegionReader r;
  r.data = read_file_bytes(path);
  if (r.data.empty()) { error = "Failed to read region file"; return std::nullopt; }
  for (int i = 0; i < 1024; ++i) {
    std::size_t off = static_cast<std::size_t>(i) * 4;
    if (off + 4 > r.data.size()) break;
    r.offsets[i] = (static_cast<std::uint32_t>(r.data[off]) << 24) |
                   (static_cast<std::uint32_t>(r.data[off + 1]) << 16) |
                   (static_cast<std::uint32_t>(r.data[off + 2]) << 8) |
                   static_cast<std::uint32_t>(r.data[off + 3]);
  }
  return r;
}

std::optional<std::vector<std::uint8_t>> JavaRegionReader::read_chunk(
    std::int32_t local_x, std::int32_t local_z, std::string &error) {
  std::int32_t index = (local_x & 31) + (local_z & 31) * 32;
  std::uint32_t offset_entry = offsets[index];
  if (offset_entry == 0) return std::vector<std::uint8_t>{};
  std::size_t sector_offset = static_cast<std::size_t>(offset_entry >> 8);
  std::size_t chunk_pos = sector_offset * kSectorBytes;
  if (chunk_pos + 5 > data.size()) return std::vector<std::uint8_t>{};
  std::uint32_t length = (static_cast<std::uint32_t>(data[chunk_pos]) << 24) |
                         (static_cast<std::uint32_t>(data[chunk_pos + 1]) << 16) |
                         (static_cast<std::uint32_t>(data[chunk_pos + 2]) << 8) |
                         static_cast<std::uint32_t>(data[chunk_pos + 3]);
  std::uint8_t compression = data[chunk_pos + 4];
  if (length <= 1) return std::vector<std::uint8_t>{};
  std::size_t compressed_len = static_cast<std::size_t>(length - 1);
  if (chunk_pos + 5 + compressed_len > data.size()) return std::vector<std::uint8_t>{};
  const std::uint8_t *compressed = data.data() + chunk_pos + 5;
  std::vector<std::uint8_t> out;
  if (compression == 1) {
    if (!zlib_inflate_buf(compressed, compressed_len, out, 15 + 16)) { error = "gzip decompress failed"; return std::nullopt; }
  } else if (compression == 2) {
    if (!zlib_inflate_buf(compressed, compressed_len, out, 15)) { error = "zlib decompress failed"; return std::nullopt; }
  } else {
    return std::vector<std::uint8_t>{};
  }
  return out;
}

JavaWorldReader::JavaWorldReader(std::filesystem::path world_path) : world_path_(std::move(world_path)) {}
std::optional<NbtCompound> JavaWorldReader::read_level_dat(std::string &error) const {
  auto bytes = read_file_bytes(world_path_ / "level.dat");
  if (bytes.empty()) { error = "Failed to read level.dat"; return std::nullopt; }
  return read_gzip_nbt(bytes, error);
}

std::vector<std::tuple<std::int32_t, std::int32_t, std::filesystem::path>>
JavaWorldReader::get_region_files(const std::string &dimension) const {
  std::vector<std::tuple<std::int32_t, std::int32_t, std::filesystem::path>> out;
  std::filesystem::path dir = dimension.empty()
      ? (world_path_ / "region")
      : (world_path_ / dimension / "region");
  std::error_code ec;
  if (!std::filesystem::is_directory(dir, ec)) return out;
  for (const auto &entry : std::filesystem::directory_iterator(dir, ec)) {
    if (!entry.is_regular_file()) continue;
    std::string name = entry.path().filename().string();
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (!(lower.size() > 4 && (lower.ends_with(".mcr") || lower.ends_with(".mca")))) continue;
    std::vector<std::string> parts;
    std::string cur;
    for (char c : name) { if (c == '.') { parts.push_back(cur); cur.clear(); } else cur.push_back(c); }
    parts.push_back(cur);
    if (parts.size() == 4 && parts[0] == "r") {
      try {
        out.emplace_back(std::stoi(parts[1]), std::stoi(parts[2]), entry.path());
      } catch (...) {}
    }
  }
  return out;
}

JavaRegionReader *JavaWorldReader::get_reader(const std::filesystem::path &region_path, std::string &error) {
  std::string key = region_path.string();
  auto it = readers_.find(key);
  if (it != readers_.end()) return &it->second;
  auto r = JavaRegionReader::open(region_path, error);
  if (!r.has_value()) return nullptr;
  auto [ins, _] = readers_.emplace(key, std::move(*r));
  return &ins->second;
}

JavaWorldReader::ChunkReadStatus JavaWorldReader::read_chunk_nbt(
    const std::filesystem::path &region_path, std::int32_t local_x,
    std::int32_t local_z, NbtCompound &out, std::string &error) {
  error.clear();
  JavaRegionReader *reader = get_reader(region_path, error);
  if (!reader) return ChunkReadStatus::Error;
  auto raw = reader->read_chunk(local_x, local_z, error);
  if (!raw.has_value()) return ChunkReadStatus::Error;
  if (raw->empty()) return ChunkReadStatus::Missing;
  auto n = read_nbt(*raw, error);
  if (!n.has_value()) return ChunkReadStatus::Error;
  out = std::move(*n);
  error.clear();
  return ChunkReadStatus::Ok;
}

SaveDataContainer::SaveDataContainer(std::int16_t original_version, std::int16_t current_version)
    : original_save_version_(original_version),
      current_save_version_(current_version),
      blob_(2 * 1024 * 1024, 0), data_end_(12) {}

std::size_t SaveDataContainer::create_file(const std::string &name) {
  for (std::size_t i = 0; i < entries_.size(); ++i) {
    if (entries_[i].name == name) return i;
  }
  SaveFileEntry e;
  e.name = name;
  e.length = 0;
  e.start_offset = static_cast<std::uint32_t>(data_end_);
  e.last_mod = 0;
  e.current_pointer = static_cast<std::uint32_t>(data_end_);
  entries_.push_back(std::move(e));
  return entries_.size() - 1;
}

void SaveDataContainer::ensure_capacity(std::size_t required) {
  if (required <= blob_.size()) return;
  std::size_t ns = blob_.size();
  while (ns < required) ns *= 2;
  blob_.resize(ns, 0);
}

void SaveDataContainer::write_to_file(std::size_t index,
                                      const std::vector<std::uint8_t> &data) {
  if (data.empty() || index >= entries_.size()) return;
  auto &e = entries_[index];
  if (e.length == 0) {
    e.start_offset = static_cast<std::uint32_t>(data_end_);
    e.current_pointer = static_cast<std::uint32_t>(data_end_);
  }
  std::size_t write_pos = e.current_pointer;
  ensure_capacity(write_pos + data.size());
  std::memcpy(blob_.data() + write_pos, data.data(), data.size());
  e.current_pointer += static_cast<std::uint32_t>(data.size());
  std::uint32_t written = e.current_pointer - e.start_offset;
  if (written > e.length) e.length = written;
  std::size_t entry_end = static_cast<std::size_t>(e.start_offset + e.length);
  if (entry_end > data_end_) data_end_ = entry_end;
  e.last_mod = now_millis();
}

void SaveDataContainer::write_header() {
  auto le32 = [&](std::size_t off, std::uint32_t v) {
    blob_[off] = static_cast<std::uint8_t>(v & 0xFF);
    blob_[off + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
    blob_[off + 2] = static_cast<std::uint8_t>((v >> 16) & 0xFF);
    blob_[off + 3] = static_cast<std::uint8_t>((v >> 24) & 0xFF);
  };
  auto le16 = [&](std::size_t off, std::int16_t v) {
    auto u = static_cast<std::uint16_t>(v);
    blob_[off] = static_cast<std::uint8_t>(u & 0xFF);
    blob_[off + 1] = static_cast<std::uint8_t>((u >> 8) & 0xFF);
  };
  le32(0, static_cast<std::uint32_t>(data_end_));
  le32(4, static_cast<std::uint32_t>(entries_.size()));
  le16(8, original_save_version_);
  le16(10, current_save_version_);
}

void SaveDataContainer::write_footer() {
  std::vector<std::size_t> sorted(entries_.size());
  for (std::size_t i = 0; i < entries_.size(); ++i) sorted[i] = i;
  std::sort(sorted.begin(), sorted.end(), [&](std::size_t a, std::size_t b) {
    return entries_[a].start_offset < entries_[b].start_offset;
  });
  std::size_t pos = data_end_;
  for (std::size_t i : sorted) {
    const auto &e = entries_[i];
    std::vector<std::uint8_t> name_bytes(128, 0);
    std::size_t out = 0;
    std::size_t src = 0;
    while (src < e.name.size() && out < 126) {
      std::uint32_t cp = static_cast<unsigned char>(e.name[src++]);
      if (cp >= 0xF0 && src + 2 < e.name.size()) {
        std::uint32_t b2 = static_cast<unsigned char>(e.name[src++]) & 0x3F;
        std::uint32_t b3 = static_cast<unsigned char>(e.name[src++]) & 0x3F;
        std::uint32_t b4 = static_cast<unsigned char>(e.name[src++]) & 0x3F;
        cp = ((cp & 0x07) << 18) | (b2 << 12) | (b3 << 6) | b4;
      } else if (cp >= 0xE0 && src + 1 < e.name.size()) {
        std::uint32_t b2 = static_cast<unsigned char>(e.name[src++]) & 0x3F;
        std::uint32_t b3 = static_cast<unsigned char>(e.name[src++]) & 0x3F;
        cp = ((cp & 0x0F) << 12) | (b2 << 6) | b3;
      } else if (cp >= 0xC0 && src < e.name.size()) {
        std::uint32_t b2 = static_cast<unsigned char>(e.name[src++]) & 0x3F;
        cp = ((cp & 0x1F) << 6) | b2;
      }
      if (cp > 0xFFFF) {
        if (out + 4 > 126) break;
        cp -= 0x10000;
        std::uint16_t high = static_cast<std::uint16_t>(0xD800 + (cp >> 10));
        std::uint16_t low = static_cast<std::uint16_t>(0xDC00 + (cp & 0x3FF));
        name_bytes[out++] = static_cast<std::uint8_t>(high & 0xFF);
        name_bytes[out++] = static_cast<std::uint8_t>(high >> 8);
        name_bytes[out++] = static_cast<std::uint8_t>(low & 0xFF);
        name_bytes[out++] = static_cast<std::uint8_t>(low >> 8);
      } else {
        std::uint16_t unit = static_cast<std::uint16_t>(cp);
        name_bytes[out++] = static_cast<std::uint8_t>(unit & 0xFF);
        name_bytes[out++] = static_cast<std::uint8_t>(unit >> 8);
      }
    }
    ensure_capacity(pos + 144);
    std::memcpy(blob_.data() + pos, name_bytes.data(), 128);
    pos += 128;
    auto le32 = [&](std::uint32_t v) {
      blob_[pos] = static_cast<std::uint8_t>(v & 0xFF);
      blob_[pos + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
      blob_[pos + 2] = static_cast<std::uint8_t>((v >> 16) & 0xFF);
      blob_[pos + 3] = static_cast<std::uint8_t>((v >> 24) & 0xFF);
      pos += 4;
    };
    auto le64 = [&](std::int64_t v) {
      auto u = static_cast<std::uint64_t>(v);
      for (int b = 0; b < 8; ++b) blob_[pos + b] = static_cast<std::uint8_t>((u >> (8 * b)) & 0xFF);
      pos += 8;
    };
    le32(e.length);
    le32(e.start_offset);
    le64(e.last_mod);
  }
}

bool SaveDataContainer::save(const std::filesystem::path &output_path, std::string &error) {
  write_header();
  std::size_t total_size = data_end_ + entries_.size() * kFileEntrySize;
  ensure_capacity(total_size);
  write_footer();
  std::vector<std::uint8_t> raw(blob_.begin(), blob_.begin() + static_cast<std::ptrdiff_t>(total_size));
  auto compressed = zlib_deflate_buf(raw.data(), raw.size(), Z_BEST_COMPRESSION);
  if (compressed.empty() && !raw.empty()) { error = "zlib compress failed"; return false; }
  std::error_code ec;
  std::filesystem::create_directories(output_path.parent_path(), ec);
  std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
  if (!out) { error = "Failed to create output file"; return false; }
  std::uint32_t zero = 0;
  std::uint32_t total_le = static_cast<std::uint32_t>(total_size);
  auto write_u32 = [&](std::uint32_t v) {
    std::uint8_t b[4] = { static_cast<std::uint8_t>(v & 0xFF),
                          static_cast<std::uint8_t>((v >> 8) & 0xFF),
                          static_cast<std::uint8_t>((v >> 16) & 0xFF),
                          static_cast<std::uint8_t>((v >> 24) & 0xFF) };
    out.write(reinterpret_cast<const char *>(b), 4);
  };
  write_u32(zero);
  write_u32(total_le);
  out.write(reinterpret_cast<const char *>(compressed.data()),
            static_cast<std::streamsize>(compressed.size()));
  return static_cast<bool>(out);
}

LceRegionFile::LceRegionFile(std::string filename)
    : filename_(std::move(filename)), data_(kSectorBytes * 2, 0) {
  auto [rx, rz] = parse_region_coordinates(filename_);
  region_x_ = rx;
  region_z_ = rz;
}

void LceRegionFile::write_chunk(std::int32_t x, std::int32_t z,
                                std::vector<std::uint8_t> uncompressed_data) {
  if (x < 0 || x >= 32 || z < 0 || z >= 32) return;
  if (uncompressed_data.empty()) return;
  uncompressed_data = force_chunk_coordinates(uncompressed_data, region_x_ * 32 + x, region_z_ * 32 + z);
  if (uncompressed_data.empty()) return;
  auto compressed = zlib_deflate_buf(uncompressed_data.data(), uncompressed_data.size(), Z_BEST_COMPRESSION);
  std::size_t total_size = 8 + compressed.size();
  std::size_t sectors_needed = (total_size + kSectorBytes - 1) / kSectorBytes;
  if (sectors_needed >= 256) return;
  std::size_t sector_number = sector_count_;
  sector_count_ += sectors_needed;
  std::size_t need = (sector_number + sectors_needed) * kSectorBytes;
  if (data_.size() < need) data_.resize(need, 0);
  std::size_t write_pos = sector_number * kSectorBytes;
  std::uint32_t stored_length = static_cast<std::uint32_t>(compressed.size());
  std::uint32_t uncomp_len = static_cast<std::uint32_t>(uncompressed_data.size());
  auto le32w = [&](std::size_t off, std::uint32_t v) {
    data_[off] = static_cast<std::uint8_t>(v & 0xFF);
    data_[off + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
    data_[off + 2] = static_cast<std::uint8_t>((v >> 16) & 0xFF);
    data_[off + 3] = static_cast<std::uint8_t>((v >> 24) & 0xFF);
  };
  le32w(write_pos, stored_length);
  le32w(write_pos + 4, uncomp_len);
  std::memcpy(data_.data() + write_pos + 8, compressed.data(), compressed.size());
  std::size_t padding = sectors_needed * kSectorBytes - total_size;
  for (std::size_t i = 0; i < padding; ++i) data_[write_pos + total_size + i] = 0;
  std::size_t offset_index = static_cast<std::size_t>(x + z * 32);
  offsets_[offset_index] = static_cast<std::int32_t>((static_cast<std::int32_t>(sector_number) << 8) |
                                                       static_cast<std::int32_t>(sectors_needed));
  timestamps_[offset_index] = now_seconds();
}

void LceRegionFile::write_to_container(SaveDataContainer &container) {
  for (int i = 0; i < 1024; ++i) {
    std::size_t pos = static_cast<std::size_t>(i) * 4;
    std::uint32_t v = static_cast<std::uint32_t>(offsets_[i]);
    data_[pos] = static_cast<std::uint8_t>(v & 0xFF);
    data_[pos + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
    data_[pos + 2] = static_cast<std::uint8_t>((v >> 16) & 0xFF);
    data_[pos + 3] = static_cast<std::uint8_t>((v >> 24) & 0xFF);
  }
  for (int i = 0; i < 1024; ++i) {
    std::size_t pos = kSectorBytes + static_cast<std::size_t>(i) * 4;
    std::uint32_t v = static_cast<std::uint32_t>(timestamps_[i]);
    data_[pos] = static_cast<std::uint8_t>(v & 0xFF);
    data_[pos + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
    data_[pos + 2] = static_cast<std::uint8_t>((v >> 16) & 0xFF);
    data_[pos + 3] = static_cast<std::uint8_t>((v >> 24) & 0xFF);
  }
  std::size_t total = sector_count_ * kSectorBytes;
  std::vector<std::uint8_t> region_bytes(data_.begin(), data_.begin() + static_cast<std::ptrdiff_t>(total));
  std::size_t entry = container.create_file(filename_);
  container.write_to_file(entry, region_bytes);
}

std::vector<std::uint8_t> force_chunk_coordinates(const std::vector<std::uint8_t> &data,
                                                  std::int32_t expected_x,
                                                  std::int32_t expected_z) {
  if (data.empty()) return {};
  std::string err;
  auto compound = read_nbt(data, err);
  if (compound.has_value()) {
    if (compound->get("Level")) {
      auto *mut = compound->get("Level");
      if (mut) {
        if (auto *c = mut->compound()) {
          c->insert("xPos", NbtValue(static_cast<std::int32_t>(expected_x)));
          c->insert("zPos", NbtValue(static_cast<std::int32_t>(expected_z)));
        }
      }
      return write_nbt(*compound);
    }
    compound->insert("xPos", NbtValue(static_cast<std::int32_t>(expected_x)));
    compound->insert("zPos", NbtValue(static_cast<std::int32_t>(expected_z)));
    NbtCompound root("");
    root.insert("Level", NbtValue(std::move(*compound)));
    return write_nbt(root);
  }
  if (data.size() >= 10) {
    std::int16_t version = static_cast<std::int16_t>((static_cast<std::uint16_t>(data[0]) << 8) | data[1]);
    if (version == 8 || version == 9) {
      std::vector<std::uint8_t> patched = data;
      auto be32 = [&](std::size_t off, std::int32_t v) {
        auto u = static_cast<std::uint32_t>(v);
        patched[off] = static_cast<std::uint8_t>((u >> 24) & 0xFF);
        patched[off + 1] = static_cast<std::uint8_t>((u >> 16) & 0xFF);
        patched[off + 2] = static_cast<std::uint8_t>((u >> 8) & 0xFF);
        patched[off + 3] = static_cast<std::uint8_t>(u & 0xFF);
      };
      be32(2, expected_x);
      be32(6, expected_z);
      return patched;
    }
  }
  return {};
}
} // namespace emerald::converter::java
