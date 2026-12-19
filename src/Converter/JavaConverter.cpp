#include "Converter/JavaConverter.hpp"
#include "Converter/Java/Chunk.hpp"
#include "Converter/Java/LevelDat.hpp"
#include "Converter/Java/Nbt.hpp"
#include "Converter/Java/Region.hpp"
#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
namespace emerald::converter {
namespace {
constexpr std::int32_t kDefaultXzSize = 54;
std::optional<std::int32_t> estimate_safe_spawn_y(java::JavaWorldReader &reader, std::int32_t spawn_x, std::int32_t source_spawn_y, std::int32_t spawn_z, std::int32_t spawn_chunk_x, std::int32_t spawn_chunk_z) {
  std::int32_t region_x = java::floor_div(spawn_chunk_x, 32);
  std::int32_t region_z = java::floor_div(spawn_chunk_z, 32);
  auto files = reader.get_region_files("");
  std::filesystem::path region_path;
  bool found = false;
  for (const auto &[rx, rz, path] : files) {
    if (rx == region_x && rz == region_z) {
      region_path = path;
      found = true;
      break;
    }
  }
  if (!found) return std::nullopt;
  std::int32_t local_chunk_x = ((spawn_chunk_x % 32) + 32) % 32;
  std::int32_t local_chunk_z = ((spawn_chunk_z % 32) + 32) % 32;
  java::NbtCompound root;
  std::string err;
  auto status = reader.read_chunk_nbt(region_path, local_chunk_x, local_chunk_z, root, err);
  if (status != java::JavaWorldReader::ChunkReadStatus::Ok) return std::nullopt;
  const java::NbtCompound *level = root.compound("Level");
  if (!level) level = &root;
  std::int32_t lx = ((spawn_x % 16) + 16) % 16;
  std::int32_t lz = ((spawn_z % 16) + 16) % 16;
  std::size_t idx2d = static_cast<std::size_t>(lx + lz * 16);
  if (const auto *hm = level->byte_array("HeightMap")) {
    if (hm->size() >= 256) {
      std::uint8_t height = (*hm)[idx2d];
      if (height > 0) return std::clamp(static_cast<std::int32_t>(height) + 1, 1, 127);
    }
  }
  if (const auto *hm = level->int_array("HeightMap")) {
    if (hm->size() >= 256) {
      std::int32_t height = (*hm)[idx2d];
      if (height > 0) return std::clamp(height + 1, 1, 127);
    }
  }
  if (const auto *blocks = level->byte_array("Blocks")) {
    if (blocks->size() >= 32768) {
      for (std::int32_t y = 127; y >= 1; --y) {
        std::size_t flat_index = static_cast<std::size_t>(y * 256 + lz * 16 + lx);
        if ((*blocks)[flat_index] != 0) {
          return std::clamp(y + 1, 1, 127);
        }
      }
    }
  }

  std::int32_t max_y = -1;
  const java::NbtValue::List *sections = level->list("Sections");
  if (!sections) sections = level->list("sections");
  if (sections) {
    for (const auto &tag : *sections) {
      const auto *section = tag.compound();
      if (!section) continue;
      std::int32_t section_y = 0;
      if (auto v = section->byte("Y")) section_y = static_cast<std::int8_t>(*v);
      else if (auto v = section->i32("Y")) section_y = *v;
      else if (auto v = section->i16("Y")) section_y = *v;
      else continue;
      if (section_y < 0 || section_y > 7) continue;
      const auto *section_blocks = section->byte_array("Blocks");
      if (!section_blocks || section_blocks->size() < 4096) continue;
      for (std::int32_t y = 15; y >= 0; --y) {
        std::size_t index = static_cast<std::size_t>(lx + lz * 16 + y * 256);
        if ((*section_blocks)[index] != 0) {
          std::int32_t global_y = section_y * 16 + y;
          if (global_y > max_y) max_y = global_y;
          break;
        }
      }
    }
    if (max_y >= 0) return std::clamp(max_y + 1, 1, 127);
  }

  return std::clamp(source_spawn_y, 1, 127);
}

std::size_t convert_dimension(java::JavaWorldReader &reader, java::SaveDataContainer &container, const std::string &dimension, std::int32_t half_size, std::int32_t offset_chunk_x, std::int32_t offset_chunk_z, std::optional<std::int32_t> &global_section_shift, std::vector<std::string> &errors, ConversionProgress *progress, std::size_t &processed, std::size_t total) {
  auto region_files = reader.get_region_files(dimension);
  std::unordered_map<std::int64_t, std::filesystem::path> region_lookup;
  region_lookup.reserve(region_files.size());
  auto key = [](std::int32_t x, std::int32_t z) -> std::int64_t {
    return (static_cast<std::int64_t>(x) << 32) ^ static_cast<std::uint32_t>(z);
  };
  for (const auto &[rx, rz, path] : region_files) {
    region_lookup[key(rx, rz)] = path;
  }

  std::string lce_prefix;
  if (dimension == "DIM-1") lce_prefix = "DIM-1";
  else if (dimension == "DIM1") lce_prefix = "DIM1/";
  std::map<std::pair<std::int32_t, std::int32_t>, java::LceRegionFile> lce_regions;
  std::size_t converted = 0;
  for (std::int32_t lcx = -half_size; lcx < half_size; ++lcx) {
    for (std::int32_t lcz = -half_size; lcz < half_size; ++lcz) {
      ++processed;
      if (progress && total > 0) {
        progress->report(static_cast<double>(processed) / static_cast<double>(total));
      }
      std::int32_t jx = lcx + offset_chunk_x;
      std::int32_t jz = lcz + offset_chunk_z;
      std::int32_t jrx = java::floor_div(jx, 32);
      std::int32_t jrz = java::floor_div(jz, 32);
      auto it = region_lookup.find(key(jrx, jrz));
      if (it == region_lookup.end()) continue;
      std::int32_t local_x = ((jx % 32) + 32) % 32;
      std::int32_t local_z = ((jz % 32) + 32) % 32;
      java::NbtCompound root;
      std::string err;
      auto status = reader.read_chunk_nbt(it->second, local_x, local_z, root, err);
      if (status == java::JavaWorldReader::ChunkReadStatus::Missing) continue;
      if (status == java::JavaWorldReader::ChunkReadStatus::Error) {
        errors.push_back(dimension + " (" + std::to_string(lcx) + "," + std::to_string(lcz) + "): " + err);
        continue;
      }

      auto payload = java::convert_chunk(root, lcx, lcz, false, global_section_shift);
      if (payload.empty()) continue;
      std::int32_t lrx = java::floor_div(lcx, 32);
      std::int32_t lrz = java::floor_div(lcz, 32);
      std::int32_t lce_local_x = ((lcx % 32) + 32) % 32;
      std::int32_t lce_local_z = ((lcz % 32) + 32) % 32;
      auto reg_key = std::make_pair(lrx, lrz);
      if (lce_regions.find(reg_key) == lce_regions.end()) {
        std::string name = lce_prefix + "r." + std::to_string(lrx) + "." + std::to_string(lrz) + ".mcr";
        lce_regions.emplace(reg_key, java::LceRegionFile(name));
      }
      lce_regions.at(reg_key).write_chunk(lce_local_x, lce_local_z, std::move(payload));
      ++converted;
    }
  }

  for (auto &[_, region] : lce_regions) {
    region.write_to_container(container);
  }
  return converted;
}
} // namespace

ConvertResult JavaConverter::convert(
    const std::filesystem::path &source,
    const std::filesystem::path &destination) const {
  return convert(source, destination, nullptr);
}

ConvertResult JavaConverter::convert(
    const std::filesystem::path &source,
    const std::filesystem::path &destination,
    ConversionProgress *progress) const {
  if (source.empty()) {
    return {.ok = false, .error = "No source path provided"};
  }
  if (destination.empty()) {
    return {.ok = false, .error = "No destination path provided"};
  }
  if (progress) {
    progress->report(0.0);
  }

  java::JavaWorldReader reader(source);
  std::string error;
  auto java_root = reader.read_level_dat(error);
  if (!java_root.has_value()) {
    return {.ok = false, .error = error.empty() ? "Failed to read level.dat" : error};
  }

  java::SpawnPoint spawn = java::read_spawn(*java_root);
  std::int32_t spawn_chunk_x = spawn.x >> 4;
  std::int32_t spawn_chunk_z = spawn.z >> 4;
  std::int32_t xz_size = kDefaultXzSize;
  std::int32_t half_size = xz_size / 2;
  std::int32_t hell_scale = 3;
  std::int32_t hell_half_size = (xz_size / hell_scale) / 2;
  std::int32_t end_half_size = 9;
  java::SaveDataContainer container(7, 9);
  const char *default_region_order[] = {
      "DIM-1r.-1.-1.mcr", "DIM-1r.0.-1.mcr", "DIM-1r.0.0.mcr", "DIM-1r.-1.0.mcr",
      "DIM1/r.-1.-1.mcr", "DIM1/r.0.-1.mcr", "DIM1/r.0.0.mcr", "DIM1/r.-1.0.mcr",
      "r.-1.-1.mcr", "r.0.-1.mcr", "r.0.0.mcr", "r.-1.0.mcr"};
  for (const char *name : default_region_order) {
    container.create_file(name);
  }

  auto estimated_spawn_y = estimate_safe_spawn_y(reader, spawn.x, spawn.y, spawn.z, spawn_chunk_x, spawn_chunk_z);
  std::optional<std::int32_t> global_section_shift;
  std::vector<std::string> errors;
  const auto square = [](std::int32_t value) {
    const std::size_t size = static_cast<std::size_t>(value) * 2;
    return size * size;
  };
  const std::size_t total=square(half_size) + square(hell_half_size) + square(end_half_size);
  std::size_t processed = 0;
  convert_dimension(reader, container, "", half_size, spawn_chunk_x, spawn_chunk_z, global_section_shift, errors, progress, processed, total);
  convert_dimension(reader, container, "DIM-1", hell_half_size, java::floor_div(spawn_chunk_x, 8), java::floor_div(spawn_chunk_z, 8), global_section_shift, errors, progress, processed, total);
  convert_dimension(reader, container, "DIM1", end_half_size, 0, 0, global_section_shift, errors, progress, processed, total);
  auto level_dat_bytes = java::convert_java_to_lce(*java_root, spawn_chunk_x, spawn_chunk_z, xz_size, false, estimated_spawn_y);
  std::size_t ld_idx = container.create_file("level.dat");
  container.write_to_file(ld_idx, level_dat_bytes);
  std::error_code ec;
  std::filesystem::create_directories(destination.parent_path(), ec);
  std::string save_error;
  if (!container.save(destination, save_error)) {
    return {.ok = false, .error = save_error.empty() ? "Failed to save output" : save_error};
  }
  if (progress) {
    progress->report(1.0);
  }

  return {.ok = true, .error = {}};
}

const char *JavaConverter::name() const { return "Java"; }
} // namespace emerald::converter
