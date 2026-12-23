#pragma once
#include "Converter/Java/Nbt.hpp"
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>
namespace emerald::converter::java {
struct JavaRegionReader {
  std::vector<std::uint8_t> data;
  std::uint32_t offsets[1024]{};
  static std::optional<JavaRegionReader> open(const std::filesystem::path &path, std::string &error);
  std::optional<std::vector<std::uint8_t>> read_chunk(std::int32_t local_x, std::int32_t local_z,
                                                      std::string &error);
};

class JavaWorldReader {
public:
  explicit JavaWorldReader(std::filesystem::path world_path);
  std::optional<NbtCompound> read_level_dat(std::string &error) const;
  std::vector<std::tuple<std::int32_t, std::int32_t, std::filesystem::path>>
  get_region_files(const std::string &dimension) const;
  enum class ChunkReadStatus { Missing, Ok, Error };
  ChunkReadStatus read_chunk_nbt(const std::filesystem::path &region_path,
                                 std::int32_t local_x, std::int32_t local_z,
                                 NbtCompound &out, std::string &error);

private:
  std::filesystem::path world_path_;
  std::map<std::string, JavaRegionReader> readers_;
  JavaRegionReader *get_reader(const std::filesystem::path &region_path,
                               std::string &error);
};

struct SaveFileEntry {
  std::string name;
  std::uint32_t length = 0;
  std::uint32_t start_offset = 0;
  std::int64_t last_mod = 0;
  std::uint32_t current_pointer = 0;
};

class SaveDataContainer {
public:
  static constexpr std::size_t kFileEntrySize = 144;
  SaveDataContainer(std::int16_t original_version, std::int16_t current_version);
  std::size_t create_file(const std::string &name);
  void write_to_file(std::size_t index, const std::vector<std::uint8_t> &data);
  bool save(const std::filesystem::path &output_path, std::string &error);

private:
  std::int16_t original_save_version_;
  std::int16_t current_save_version_;
  std::vector<SaveFileEntry> entries_;
  std::vector<std::uint8_t> blob_;
  std::size_t data_end_ = 12;
  void ensure_capacity(std::size_t required);
  void write_header();
  void write_footer();
};

class LceRegionFile {
public:
  explicit LceRegionFile(std::string filename);
  void write_chunk(std::int32_t x, std::int32_t z,
                   std::vector<std::uint8_t> uncompressed_data);
  void write_to_container(SaveDataContainer &container);

private:
  std::string filename_;
  std::vector<std::uint8_t> data_;
  std::int32_t offsets_[1024]{};
  std::int32_t timestamps_[1024]{};
  std::int32_t region_x_ = 0;
  std::int32_t region_z_ = 0;
  std::size_t sector_count_ = 2;
};

std::vector<std::uint8_t> force_chunk_coordinates(const std::vector<std::uint8_t> &data,
                                                  std::int32_t expected_x,
                                                  std::int32_t expected_z);
std::int32_t floor_div(std::int32_t a, std::int32_t b);

} // namespace emerald::converter::java
