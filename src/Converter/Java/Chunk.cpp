#include "Converter/Java/Chunk.hpp"
#include "Converter/Java/BlockMapping.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
namespace emerald::converter::java {
namespace {
constexpr std::size_t kChunkBlocks = 32768;
constexpr std::size_t kChunkNibbles = 16384;
constexpr std::size_t kHeightmapSize = 256;
constexpr std::size_t kBiomesSize = 256;
enum class JavaChunkFormat {
  Unknown,
  LegacyBlockArray,
  LegacyAnvil,
  ModernPalette,
  ModernExtendedHeight
};

struct FormatInfo {
  JavaChunkFormat format = JavaChunkFormat::Unknown;
  bool has_level_wrapper = false;
  bool has_modern_entity_tags = false;
  std::int32_t min_section_y = 0;
  std::int32_t max_section_y = 0;
  bool has_min = false;
  bool has_max = false;
};

std::optional<std::int32_t> read_section_y(const NbtCompound &section) {
  if (auto v = section.byte("Y")) return static_cast<std::int8_t>(*v);
  if (auto v = section.i32("Y")) return *v;
  if (auto v = section.i16("Y")) return *v;
  return std::nullopt;
}

bool section_uses_palette_storage(const NbtCompound &section) {
  return section.contains("block_states") || section.contains("Palette") || section.contains("BlockStates");
}

FormatInfo inspect_chunk(const NbtCompound &root) {
  FormatInfo info;
  info.has_level_wrapper = root.contains("Level");
  const NbtCompound *level = root.compound("Level");
  if (!level) level = &root;
  info.has_modern_entity_tags = level->contains("block_entities") || level->contains("entities");
  const NbtValue::List *sections = level->list("Sections");
  if (!sections) sections = level->list("sections");
  bool has_sections = sections && !sections->empty();
  bool has_palette = false;
  if (sections) {
    for (const auto &tag : *sections) {
      const auto *sec = tag.compound();
      if (!sec) continue;
      auto sy = read_section_y(*sec);
      if (sy.has_value()) {
        if (!info.has_min || *sy < info.min_section_y) { info.min_section_y = *sy; info.has_min = true; }
        if (!info.has_max || *sy > info.max_section_y) { info.max_section_y = *sy; info.has_max = true; }
      }
      if (section_uses_palette_storage(*sec)) has_palette = true;
    }
  }
  bool has_legacy_arrays = level->contains("Blocks");
  if (has_palette) {
    bool extended = (info.has_min && info.min_section_y < 0) || (info.has_max && info.max_section_y > 15);
    info.format = extended ? JavaChunkFormat::ModernExtendedHeight : JavaChunkFormat::ModernPalette;
  } else if (has_sections) {
    info.format = JavaChunkFormat::LegacyAnvil;
  } else if (has_legacy_arrays) {
    info.format = JavaChunkFormat::LegacyBlockArray;
  } else {
    info.format = JavaChunkFormat::Unknown;
  }
  return info;
}

std::vector<std::uint8_t> get_byte_array_or_default(const NbtCompound &c, const std::string &name, std::size_t def_size) {
  if (const auto *b = c.byte_array(name)) {
    std::vector<std::uint8_t> v = *b;
    if (v.size() < def_size) v.resize(def_size, 0);
    else if (v.size() > def_size) v.resize(def_size);
    return v;
  }
  if (const auto *ints = c.int_array(name)) {
    std::vector<std::uint8_t> v(def_size, 0);
    std::size_t n = std::min(ints->size(), def_size);
    for (std::size_t i = 0; i < n; ++i) v[i] = static_cast<std::uint8_t>(std::clamp((*ints)[i], 0, 255));
    return v;
  }
  return std::vector<std::uint8_t>(def_size, 0);
}

std::size_t get_bits_required(std::size_t value) {
  std::size_t bits = 0;
  while (value > 0) {
    ++bits;
    value >>= 1;
  }
  return std::max<std::size_t>(bits, 1);
}

std::size_t read_padded_block_state(const NbtValue::LongArray &states,
                                    std::size_t bits_per_block,
                                    std::size_t index) {
  std::size_t values_per_long = std::max<std::size_t>(64 / bits_per_block, 1);
  std::size_t long_index = index / values_per_long;
  std::size_t bit_offset = (index % values_per_long) * bits_per_block;
  std::uint64_t mask = (std::uint64_t{1} << bits_per_block) - 1;
  return static_cast<std::size_t>((static_cast<std::uint64_t>(states[long_index]) >> bit_offset) & mask);
}

std::size_t read_compact_block_state(const NbtValue::LongArray &states, std::size_t bits_per_block, std::size_t index) {
  std::size_t start_bit = index * bits_per_block;
  std::size_t long_index = start_bit >> 6;
  std::size_t bit_offset = start_bit & 63;
  std::uint64_t mask = (std::uint64_t{1} << bits_per_block) - 1;
  std::uint64_t value = static_cast<std::uint64_t>(states[long_index]) >> bit_offset;
  std::size_t bits_read = 64 - bit_offset;
  if (bits_read < bits_per_block && long_index + 1 < states.size()) {
    value |= static_cast<std::uint64_t>(states[long_index + 1]) << bits_read;
  }
  return static_cast<std::size_t>(value & mask);
}

bool try_decode_palette_section(const NbtCompound &section, std::vector<std::uint8_t> &blocks, std::vector<std::uint8_t> &data) {
  blocks.assign(4096, 0);
  data.assign(2048, 0);
  const NbtCompound *block_states = section.compound("block_states");
  const NbtValue::List *palette = section.list("Palette");
  if (!palette && block_states) palette = block_states->list("palette");
  if (!palette || palette->empty()) return false;
  if (palette->size() == 1) {
    const auto *entry = (*palette)[0].compound();
    if (!entry) return false;
    LegacyBlockState legacy = map_modern_block_state(*entry);
    std::fill(blocks.begin(), blocks.end(), legacy.id);
    if (legacy.data != 0) {
      for (std::size_t i = 0; i < 4096; ++i) set_nibble(data, i, legacy.data);
    }
    return true;
  }

  const NbtValue::LongArray *states = section.long_array("BlockStates");
  if (!states && block_states) states = block_states->long_array("data");
  if (!states || states->empty()) return false;
  std::size_t bits_per_block = std::max(get_bits_required(palette->size() - 1), std::size_t{4});
  std::size_t values_per_long = std::max<std::size_t>(64 / bits_per_block, 1);
  std::size_t expected_long_count = (4096 + values_per_long - 1) / values_per_long;
  bool use_padded = states->size() == expected_long_count;
  for (std::size_t i = 0; i < 4096; ++i) {
    std::size_t palette_index = use_padded
        ? read_padded_block_state(*states, bits_per_block, i)
        : read_compact_block_state(*states, bits_per_block, i);
    if (palette_index >= palette->size()) continue;
    const auto *entry = (*palette)[palette_index].compound();
    if (!entry) continue;
    LegacyBlockState legacy = map_modern_block_state(*entry);
    blocks[i] = legacy.id;
    if (legacy.data != 0) set_nibble(data, i, legacy.data);
  }
  return true;
}

bool try_decode_section_blocks(const NbtCompound &section, std::vector<std::uint8_t> &blocks, std::vector<std::uint8_t> &data) {
  if (const auto *old_blocks = section.byte_array("Blocks")) {
    if (old_blocks->size() >= 4096) {
      blocks.assign(old_blocks->begin(), old_blocks->begin() + 4096);
      if (const auto *old_data = section.byte_array("Data")) data = *old_data;
      else data.assign(kChunkNibbles, 0);
      return true;
    }
  }
  return try_decode_palette_section(section, blocks, data);
}

struct DecodedSection {
  std::int32_t section_y = 0;
  std::vector<std::uint8_t> blocks;
  std::vector<std::uint8_t> data;
  std::optional<std::vector<std::uint8_t>> sky_light;
  std::optional<std::vector<std::uint8_t>> block_light;
  std::uint32_t non_air_count = 0;
};

struct Flattened {
  std::vector<std::uint8_t> blocks;
  std::vector<std::uint8_t> data;
  std::vector<std::uint8_t> sky_light;
  std::vector<std::uint8_t> block_light;
};

Flattened flatten_anvil_sections(const NbtCompound &level, const FormatInfo &format_info,
                                 std::optional<std::int32_t> &global_section_shift) {
  Flattened result;
  result.blocks.assign(kChunkBlocks, 0);
  result.data.assign(kChunkNibbles, 0);
  result.sky_light.assign(kChunkNibbles, 0xFF);
  result.block_light.assign(kChunkNibbles, 0);
  const NbtValue::List *sections = level.list("Sections");
  if (!sections) sections = level.list("sections");
  if (!sections) return result;
  std::vector<DecodedSection> decoded;
  for (const auto &tag : *sections) {
    const auto *section = tag.compound();
    if (!section) continue;
    auto section_y = read_section_y(*section);
    if (!section_y.has_value()) continue;
    std::vector<std::uint8_t> section_blocks;
    std::vector<std::uint8_t> section_data;
    if (!try_decode_section_blocks(*section, section_blocks, section_data)) continue;
    DecodedSection item;
    item.section_y = *section_y;
    item.blocks = std::move(section_blocks);
    item.data = std::move(section_data);
    if (const auto *sky = section->byte_array("SkyLight")) item.sky_light = *sky;
    else if (const auto *sky = section->byte_array("sky_light")) item.sky_light = *sky;
    if (const auto *block_light = section->byte_array("BlockLight")) item.block_light = *block_light;
    else if (const auto *block_light = section->byte_array("block_light")) item.block_light = *block_light;
    item.non_air_count = static_cast<std::uint32_t>(std::count_if(item.blocks.begin(), item.blocks.end(), [](std::uint8_t b) { return b != 0; }));
    decoded.push_back(std::move(item));
  }
  if (decoded.empty()) return result;
  std::int32_t section_shift = 0;
  if (format_info.format == JavaChunkFormat::ModernExtendedHeight) {
    if (!global_section_shift.has_value()) {
      std::size_t best = 0;
      auto score = [](const DecodedSection &s) {
        return std::make_pair(s.non_air_count, static_cast<std::int32_t>(-std::abs(s.section_y - 4)));
      };
      for (std::size_t i = 1; i < decoded.size(); ++i) {
        if (score(decoded[i]) >= score(decoded[best])) best = i;
      }
      global_section_shift = decoded[best].section_y - 4;
    }
    section_shift = *global_section_shift;
  }

  for (const auto &section : decoded) {
    std::int32_t remapped_y = section.section_y - section_shift;
    if (remapped_y < 0 || remapped_y > 7) continue;
    std::int32_t base_y = remapped_y * 16;
    for (std::size_t i = 0; i < 4096; ++i) {
      std::int32_t x = static_cast<std::int32_t>(i & 0x0F);
      std::int32_t z = static_cast<std::int32_t>((i >> 4) & 0x0F);
      std::int32_t y = static_cast<std::int32_t>((i >> 8) & 0x0F);
      std::int32_t global_y = base_y + y;
      if (global_y < 0 || global_y >= 128) continue;
      std::size_t flat_index = static_cast<std::size_t>((x * 16) + z) * 128 + static_cast<std::size_t>(global_y);
      if (flat_index >= kChunkBlocks) continue;
      result.blocks[flat_index] = section.blocks[i];
      if (section.data.size() > i) set_nibble(result.data, flat_index, get_nibble(section.data, i));
      if (section.sky_light.has_value() && section.sky_light->size() > i) {
        set_nibble(result.sky_light, flat_index, get_nibble(*section.sky_light, i));
      }
      if (section.block_light.has_value() && section.block_light->size() > i) {
        set_nibble(result.block_light, flat_index, get_nibble(*section.block_light, i));
      }
    }
  }
  return result;
}

std::int32_t read_tile_entity_coord(const NbtCompound &c, const std::string &name) {
  if (auto v = c.i32(name)) return *v;
  if (auto v = c.i16(name)) return *v;
  if (auto v = c.byte(name)) return static_cast<std::int8_t>(*v);
  return 0;
}

void remap_entity_positions(NbtValue::List &entities, std::int32_t block_offset_x, std::int32_t block_offset_z) {
  if (block_offset_x == 0 && block_offset_z == 0) return;
  for (auto &tag : entities) {
    auto *entity = tag.compound();
    if (!entity) continue;
    if (auto *pos_val = entity->get("Pos")) {
      if (auto *pos = pos_val->get<NbtValue::List>()) {
        if (pos->size() >= 3) {
          if (auto *x = (*pos)[0].get<double>()) (*pos)[0] = NbtValue(*x - static_cast<double>(block_offset_x));
          if (auto *z = (*pos)[2].get<double>()) (*pos)[2] = NbtValue(*z - static_cast<double>(block_offset_z));
        }
      }
    }
    if (auto *riding_val = entity->get("Riding")) {
      if (auto *riding = riding_val->compound()) {
        NbtValue::List inner;
        inner.push_back(NbtValue(*riding));
        remap_entity_positions(inner, block_offset_x, block_offset_z);
        if (!inner.empty()) {
          if (auto *updated = inner[0].compound()) {
            *riding = *updated;
          }
        }
      }
    }
  }
}

void remap_tile_entity_positions(NbtValue::List &tile_entities, std::int32_t block_offset_x, std::int32_t block_offset_z) {
  if (block_offset_x == 0 && block_offset_z == 0) return;
  for (auto &tag : tile_entities) {
    auto *te = tag.compound();
    if (!te) continue;
    if (auto v = te->i32("x")) te->insert("x", NbtValue(static_cast<std::int32_t>(*v - block_offset_x)));
    if (auto v = te->i32("z")) te->insert("z", NbtValue(static_cast<std::int32_t>(*v - block_offset_z)));
  }
}

NbtValue::List remap_tile_tick_positions(const NbtValue::List &ticks, std::int32_t block_offset_x, std::int32_t block_offset_z) {
  if (block_offset_x == 0 && block_offset_z == 0) return ticks;
  NbtValue::List out;
  out.reserve(ticks.size());
  for (const auto &tag : ticks) {
    const auto *tc = tag.compound();
    if (!tc) continue;
    NbtCompound tick = *tc;
    if (auto v = tick.i32("x")) tick.insert("x", NbtValue(static_cast<std::int32_t>(*v - block_offset_x)));
    if (auto v = tick.i32("z")) tick.insert("z", NbtValue(static_cast<std::int32_t>(*v - block_offset_z)));
    out.push_back(NbtValue(std::move(tick)));
  }
  return out;
}

void remove_unsupported_tile_entities(NbtValue::List &tile_entities) {
  NbtValue::List out;
  out.reserve(tile_entities.size());
  for (auto &tag : tile_entities) {
    auto *te = tag.compound();
    if (!te) continue;
    std::string id = te->string("id").value_or(std::string());
    if (id == "Control" || id == "minecraft:command_block" || id == "CommandBlock") continue;
    out.push_back(std::move(tag));
  }
  tile_entities.swap(out);
}

bool is_modern_sign_tile_entity(const std::string &id) {
  std::string stripped = id;
  const std::string prefix = "minecraft:";
  if (stripped.rfind(prefix, 0) == 0) stripped = stripped.substr(prefix.size());
  return stripped == "sign" || stripped == "hanging_sign" ||
         stripped == "oak_sign" || stripped == "spruce_sign" || stripped == "birch_sign" ||
         stripped == "jungle_sign" || stripped == "acacia_sign" || stripped == "dark_oak_sign" ||
         stripped == "mangrove_sign" || stripped == "cherry_sign" || stripped == "bamboo_sign" ||
         stripped == "crimson_sign" || stripped == "warped_sign" ||
         stripped == "oak_hanging_sign" || stripped == "spruce_hanging_sign" ||
         stripped == "birch_hanging_sign" || stripped == "jungle_hanging_sign" ||
         stripped == "acacia_hanging_sign" || stripped == "dark_oak_hanging_sign" ||
         stripped == "mangrove_hanging_sign" || stripped == "cherry_hanging_sign" ||
         stripped == "bamboo_hanging_sign" || stripped == "crimson_hanging_sign" ||
         stripped == "warped_hanging_sign"; //neo: neo_hanging_sign :3
}

std::string sanitize_legacy_sign_line(const std::string &raw) {
  std::string out;
  for (std::size_t i = 0; i < raw.size(); ++i) {
    unsigned char ch = static_cast<unsigned char>(raw[i]);
    if (ch == '\r' || ch == '\n' || ch == '\t' || ch == '\0') continue;
    if (ch < 0x20 || ch == 0x7F) continue;
    if (ch == 0xC2 && i + 1 < raw.size()) {
      unsigned char next = static_cast<unsigned char>(raw[i + 1]);
      if (next >= 0x80 && next <= 0x9F) {
        ++i;
        continue;
      }
    }
    out.push_back(raw[i]);
    if (out.size() >= 15) break;
  }
  return out;
}

void append_json_text(const nlohmann::json &element, std::string &out) {
  if (element.is_string()) {
    out += element.get<std::string>();
  } else if (element.is_array()) {
    for (const auto &item : element) append_json_text(item, out);
  } else if (element.is_object()) {
    auto text = element.find("text");
    if (text != element.end() && text->is_string()) out += text->get<std::string>();
    auto extra = element.find("extra");
    if (extra != element.end()) append_json_text(*extra, out);
  }
}

std::string simplify_sign_text(const std::string &raw) {
  std::size_t first = 0;
  std::size_t last = raw.size();
  while (first < last && std::isspace(static_cast<unsigned char>(raw[first]))) ++first;
  while (last > first && std::isspace(static_cast<unsigned char>(raw[last - 1]))) --last;
  std::string s = raw.substr(first, last - first);
  if (s.empty() || !(s.front() == '{' || s.front() == '[' || s.front() == '"')) return s;
  auto parsed = nlohmann::json::parse(s, nullptr, false);
  if (!parsed.is_discarded()) {
    std::string out;
    append_json_text(parsed, out);
    return out;
  }

  std::size_t begin = 0;
  std::size_t end = s.size();
  while (begin < end && s[begin] == '"') ++begin;
  while (end > begin && s[end - 1] == '"') --end;
  return s.substr(begin, end - begin);
}

std::vector<std::string> extract_modern_sign_lines(const NbtCompound &block_entity) {
  std::vector<std::string> lines(4);
  if (const auto *front_text = block_entity.compound("front_text")) {
    if (const auto *messages = front_text->list("messages")) {
      for (std::size_t i = 0; i < 4 && i < messages->size(); ++i) {
        if (const auto *s = (*messages)[i].get<std::string>()) {
          lines[i] = sanitize_legacy_sign_line(simplify_sign_text(*s));
        }
      }
      return lines;
    }
  }
  for (std::size_t i = 0; i < 4; ++i) {
    std::string key = "Text" + std::to_string(i + 1);
    std::string value = block_entity.string(key).value_or(std::string());
    lines[i] = sanitize_legacy_sign_line(simplify_sign_text(value));
  }
  return lines;
}

std::vector<std::string> extract_legacy_sign_lines(const NbtCompound &block_entity) {
  std::vector<std::string> lines(4);
  for (std::size_t i = 0; i < 4; ++i) {
    std::string key = "Text" + std::to_string(i + 1);
    std::string value = block_entity.string(key).value_or(std::string());
    lines[i] = sanitize_legacy_sign_line(simplify_sign_text(value));
  }
  return lines;
}

NbtCompound build_safe_legacy_sign_tile_entity(const NbtCompound &block_entity, bool is_modern) {
  std::int32_t x = read_tile_entity_coord(block_entity, "x");
  std::int32_t y = read_tile_entity_coord(block_entity, "y");
  std::int32_t z = read_tile_entity_coord(block_entity, "z");
  auto lines = is_modern ? extract_modern_sign_lines(block_entity) : extract_legacy_sign_lines(block_entity);
  NbtCompound sign("");
  sign.insert("id", NbtValue(std::string("Sign")));
  sign.insert("x", NbtValue(static_cast<std::int32_t>(x)));
  sign.insert("y", NbtValue(static_cast<std::int32_t>(y)));
  sign.insert("z", NbtValue(static_cast<std::int32_t>(z)));
  sign.insert("Text1", NbtValue(lines[0]));
  sign.insert("Text2", NbtValue(lines[1]));
  sign.insert("Text3", NbtValue(lines[2]));
  sign.insert("Text4", NbtValue(lines[3]));
  return sign;
}

NbtValue::List build_safe_sign_tile_entities(const NbtCompound &source_level, bool is_modern) {
  NbtValue::List result;
  const NbtValue::List *source = nullptr;
  if (is_modern) {
    source = source_level.list("block_entities");
    if (!source) source = source_level.list("TileEntities");
  } else {
    source = source_level.list("TileEntities");
    if (!source) source = source_level.list("block_entities");
  }
  if (!source) return result;
  for (const auto &tag : *source) {
    const auto *be = tag.compound();
    if (!be) continue;
    std::string id = be->string("id").value_or(std::string());
    bool is_sign = is_modern ? is_modern_sign_tile_entity(id) : (id == "Sign" || id == "minecraft:sign");
    if (!is_sign) continue;
    result.push_back(NbtValue(build_safe_legacy_sign_tile_entity(*be, is_modern)));
  }
  return result;
}

NbtValue::List build_compatible_tile_entities(const NbtCompound &source_level, bool is_modern) {
  if (!is_modern) {
    if (const auto *tiles = source_level.list("TileEntities")) return *tiles;
    if (const auto *tiles = source_level.list("block_entities")) return *tiles;
    return {};
  }
  return build_safe_sign_tile_entities(source_level, true);
}

std::vector<std::uint8_t> build_legacy_chunk_nbt(const NbtCompound &source_level,
                                                 std::int32_t chunk_x,
                                                 std::int32_t chunk_z,
                                                 std::vector<std::uint8_t> blocks,
                                                 std::vector<std::uint8_t> data,
                                                 std::vector<std::uint8_t> sky_light,
                                                 std::vector<std::uint8_t> block_light,
                                                 std::vector<std::uint8_t> height_map,
                                                 std::vector<std::uint8_t> biomes,
                                                 bool is_modern,
                                                 bool preserve_dynamic) {
  remap_blocks(blocks, data);
  std::int64_t last_update = source_level.i64("LastUpdate").value_or(0);
  std::int64_t inhabited_time = source_level.i64("InhabitedTime").value_or(0);
  if (std::all_of(sky_light.begin(), sky_light.end(), [](std::uint8_t b) { return b == 0; })) {
    std::fill(sky_light.begin(), sky_light.end(), static_cast<std::uint8_t>(0xFF));
  }
  if (is_modern) {
    std::fill(biomes.begin(), biomes.end(), static_cast<std::uint8_t>(1));
  }

  NbtCompound level("Level");
  level.insert("xPos", NbtValue(static_cast<std::int32_t>(chunk_x)));
  level.insert("zPos", NbtValue(static_cast<std::int32_t>(chunk_z)));
  level.insert("LastUpdate", NbtValue(static_cast<std::int64_t>(last_update)));
  level.insert("InhabitedTime", NbtValue(static_cast<std::int64_t>(inhabited_time)));
  level.insert("Blocks", NbtValue(NbtValue::ByteArray(std::move(blocks))));
  level.insert("Data", NbtValue(NbtValue::ByteArray(std::move(data))));
  level.insert("SkyLight", NbtValue(NbtValue::ByteArray(std::move(sky_light))));
  level.insert("BlockLight", NbtValue(NbtValue::ByteArray(std::move(block_light))));
  level.insert("HeightMap", NbtValue(NbtValue::ByteArray(std::move(height_map))));
  level.insert("TerrainPopulatedFlags", NbtValue(static_cast<std::int16_t>(0)));
  level.insert("Biomes", NbtValue(NbtValue::ByteArray(std::move(biomes))));
  std::int32_t source_chunk_x = source_level.i32("xPos").value_or(chunk_x);
  std::int32_t source_chunk_z = source_level.i32("zPos").value_or(chunk_z);
  std::int32_t block_offset_x = (source_chunk_x - chunk_x) * 16;
  std::int32_t block_offset_z = (source_chunk_z - chunk_z) * 16;
  if (preserve_dynamic && !is_modern) {
    NbtValue::List entities;
    if (const auto *e = source_level.list("Entities")) entities = *e;
    remap_entity_positions(entities, block_offset_x, block_offset_z);
    level.insert("Entities", NbtValue(std::move(entities)));
  } else {
    level.insert("Entities", NbtValue(NbtValue::List{}));
  }

  NbtValue::List tile_entities;
  if (preserve_dynamic && !is_modern) {
    tile_entities = build_compatible_tile_entities(source_level, false);
  } else {
    tile_entities = build_safe_sign_tile_entities(source_level, is_modern);
  }
  remove_unsupported_tile_entities(tile_entities);
  remap_tile_entity_positions(tile_entities, block_offset_x, block_offset_z);
  level.insert("TileEntities", NbtValue(std::move(tile_entities)));
  if (preserve_dynamic && !is_modern) {
    if (const auto *ticks = source_level.list("TileTicks")) {
      level.insert("TileTicks", NbtValue(remap_tile_tick_positions(*ticks, block_offset_x, block_offset_z)));
    } else if (const auto *ticks = source_level.list("block_ticks")) {
      level.insert("TileTicks", NbtValue(remap_tile_tick_positions(*ticks, block_offset_x, block_offset_z)));
    }
  }

  NbtCompound root("");
  root.insert("Level", NbtValue(std::move(level)));
  return write_nbt(root);
}
} // namespace

std::vector<std::uint8_t> convert_chunk(const NbtCompound &root,
                                        std::int32_t target_chunk_x,
                                        std::int32_t target_chunk_z,
                                        bool preserve_dynamic,
                                        std::optional<std::int32_t> &global_section_shift) {
  const NbtCompound *level = root.compound("Level");
  if (!level) level = &root;
  FormatInfo info = inspect_chunk(root);
  bool is_modern = (info.format == JavaChunkFormat::ModernPalette ||
                    info.format == JavaChunkFormat::ModernExtendedHeight ||
                    info.has_modern_entity_tags);
  std::vector<std::uint8_t> blocks;
  std::vector<std::uint8_t> data;
  std::vector<std::uint8_t> sky_light;
  std::vector<std::uint8_t> block_light;
  bool section_based = info.format == JavaChunkFormat::LegacyAnvil ||
                       info.format == JavaChunkFormat::ModernPalette ||
                       info.format == JavaChunkFormat::ModernExtendedHeight;
  if (section_based) {
    Flattened flattened = flatten_anvil_sections(*level, info, global_section_shift);
    blocks = std::move(flattened.blocks);
    data = std::move(flattened.data);
    sky_light = std::move(flattened.sky_light);
    block_light = std::move(flattened.block_light);
  } else {
    blocks = get_byte_array_or_default(*level, "Blocks", kChunkBlocks);
    data = get_byte_array_or_default(*level, "Data", kChunkNibbles);
    sky_light = get_byte_array_or_default(*level, "SkyLight", kChunkNibbles);
    block_light = get_byte_array_or_default(*level, "BlockLight", kChunkNibbles);
  }

  std::vector<std::uint8_t> height_map = get_byte_array_or_default(*level, "HeightMap", kHeightmapSize);
  std::vector<std::uint8_t> biomes = get_byte_array_or_default(*level, "Biomes", kBiomesSize);
  return build_legacy_chunk_nbt(*level, target_chunk_x, target_chunk_z,
                                std::move(blocks), std::move(data),
                                std::move(sky_light), std::move(block_light),
                                std::move(height_map), std::move(biomes),
                                is_modern, preserve_dynamic);
}
} // namespace emerald::converter::java
