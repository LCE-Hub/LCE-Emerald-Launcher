#pragma once
#include "Converter/Java/Nbt.hpp"
#include <cstdint>
#include <optional>
#include <vector>
namespace emerald::converter::java {
struct SpawnPoint {
  std::int32_t x = 0;
  std::int32_t y = 64;
  std::int32_t z = 0;
};

SpawnPoint read_spawn(const NbtCompound &root);
std::vector<std::uint8_t> convert_java_to_lce(const NbtCompound &java_root,
                                              std::int32_t spawn_chunk_x,
                                              std::int32_t spawn_chunk_z,
                                              std::int32_t xz_size,
                                              bool flat_world,
                                              std::optional<std::int32_t> override_spawn_y);

} // namespace emerald::converter::java
