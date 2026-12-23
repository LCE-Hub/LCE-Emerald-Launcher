#pragma once
#include "Converter/Java/Nbt.hpp"
#include <cstdint>
#include <optional>
#include <vector>
namespace emerald::converter::java {
std::vector<std::uint8_t> convert_chunk(const NbtCompound &root,
                                        std::int32_t target_chunk_x,
                                        std::int32_t target_chunk_z,
                                        bool preserve_dynamic,
                                        std::optional<std::int32_t> &global_section_shift);

} // namespace emerald::converter::java
