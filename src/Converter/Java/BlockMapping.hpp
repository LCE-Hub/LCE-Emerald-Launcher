#pragma once
#include "Converter/Java/Nbt.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace emerald::converter::java {
struct LegacyBlockState {
  std::uint8_t id = 0;
  std::uint8_t data = 0;
};

LegacyBlockState map_modern_block_state(const NbtCompound &compound);
LegacyBlockState map_legacy_numeric_block(std::uint8_t id, std::uint8_t data);
void remap_blocks(std::vector<std::uint8_t> &blocks, std::vector<std::uint8_t> &data);
} // namespace emerald::converter::java
