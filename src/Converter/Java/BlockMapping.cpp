#include "Converter/Java/BlockMapping.hpp"
#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
namespace emerald::converter::java {
namespace {
std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

std::string prop(const NbtCompound *properties, const std::string &name) {
  if (!properties) return {};
  return properties->string(name).value_or(std::string());
}

bool prop_bool(const NbtCompound *properties, const std::string &name) {
  return lower(prop(properties, name)) == "true";
}

std::int32_t prop_int(const NbtCompound *properties, const std::string &name, std::int32_t def) {
  std::string v = prop(properties, name);
  if (v.empty()) return def;
  try { return std::stoi(v); } catch (...) { return def; }
}

bool ends_with(const std::string &s, const std::string &suf) {
  return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0;
}

bool is_wood_family(const std::string &name) {
  return name.find("oak") != std::string::npos || name.find("spruce") != std::string::npos ||
         name.find("birch") != std::string::npos || name.find("jungle") != std::string::npos ||
         name.find("acacia") != std::string::npos || name.find("dark_oak") != std::string::npos ||
         name.find("mangrove") != std::string::npos || name.find("cherry") != std::string::npos ||
         name.find("bamboo") != std::string::npos || name.find("crimson") != std::string::npos ||
         name.find("warped") != std::string::npos;
}

std::string get_prefix_before_underscore(const std::string &value) {
  auto idx = value.find('_');
  if (idx != std::string::npos && idx > 0) return value.substr(0, idx);
  return value;
}

std::uint8_t map_stairs_facing(const std::string &facing) {
  if (facing == "east") return 0;
  if (facing == "west") return 1;
  if (facing == "south") return 2;
  if (facing == "north") return 3;
  return 0;
}
std::uint8_t map_ladder_facing(const std::string &facing) {
  if (facing == "north") return 2;
  if (facing == "south") return 3;
  if (facing == "west") return 4;
  if (facing == "east") return 5;
  return 2;
}
std::uint8_t map_button_facing(const std::string &facing) {
  if (facing == "east") return 1;
  if (facing == "west") return 2;
  if (facing == "south") return 3;
  if (facing == "north") return 4;
  return 1;
}
std::uint8_t map_fence_gate_facing(const std::string &facing) {
  if (facing == "south") return 0;
  if (facing == "west") return 1;
  if (facing == "north") return 2;
  if (facing == "east") return 3;
  return 0;
}
std::uint8_t map_door_facing(const std::string &facing) {
  if (facing == "east") return 0;
  if (facing == "south") return 1;
  if (facing == "west") return 2;
  if (facing == "north") return 3;
  return 0;
}
std::uint8_t map_trapdoor_facing(const std::string &facing) {
  if (facing == "north") return 0;
  if (facing == "south") return 1;
  if (facing == "west") return 2;
  if (facing == "east") return 3;
  return 0;
}
std::uint8_t map_facing_data(const std::string &facing) {
  if (facing == "down") return 0;
  if (facing == "up") return 1;
  if (facing == "north") return 2;
  if (facing == "south") return 3;
  if (facing == "west") return 4;
  if (facing == "east") return 5;
  return 3;
}
std::uint8_t map_repeater_direction(const std::string &facing) {
  if (facing == "south") return 0;
  if (facing == "west") return 1;
  if (facing == "north") return 2;
  if (facing == "east") return 3;
  return 0;
}
std::uint8_t map_wall_torch_facing(const std::string &facing) {
  if (facing == "east") return 1;
  if (facing == "west") return 2;
  if (facing == "south") return 3;
  if (facing == "north") return 4;
  return 1;
}
std::uint8_t map_bed_facing(const std::string &facing) {
  if (facing == "south") return 0;
  if (facing == "west") return 1;
  if (facing == "north") return 2;
  if (facing == "east") return 3;
  return 0;
}
std::uint8_t map_wall_sign_facing(const std::string &facing) {
  if (facing == "north") return 2;
  if (facing == "south") return 3;
  if (facing == "west") return 4;
  if (facing == "east") return 5;
  return 2;
}
std::uint8_t map_vine_faces(const NbtCompound *properties) {
  std::uint8_t data = 0;
  if (prop_bool(properties, "south")) data |= 1;
  if (prop_bool(properties, "west")) data |= 2;
  if (prop_bool(properties, "north")) data |= 4;
  if (prop_bool(properties, "east")) data |= 8;
  return data;
}
std::uint8_t map_lever_data(const std::string &face, const std::string &facing) {
  if (face == "floor") return (facing == "east" || facing == "west") ? 6 : 5;
  if (face == "ceiling") return (facing == "east" || facing == "west") ? 7 : 0;
  return map_button_facing(facing);
}
std::uint8_t get_color_data(const std::string &color) {
  if (color == "white") return 0;
  if (color == "orange") return 1;
  if (color == "magenta") return 2;
  if (color == "light_blue") return 3;
  if (color == "yellow") return 4;
  if (color == "lime") return 5;
  if (color == "pink") return 6;
  if (color == "gray") return 7;
  if (color == "light_gray") return 8;
  if (color == "cyan") return 9;
  if (color == "purple") return 10;
  if (color == "blue") return 11;
  if (color == "brown") return 12;
  if (color == "green") return 13;
  if (color == "red") return 14;
  if (color == "black") return 15;
  return 0;
}
std::optional<std::pair<std::uint8_t, std::string>> split_color_prefix(const std::string &name) {
  static const char *kColors[] = {
      "white","orange","magenta","light_blue","yellow","lime","pink","gray","silver",
      "light_gray","cyan","purple","blue","brown","green","red","black"
  };
  for (const char *c : kColors) {
    std::string prefix = std::string(c) + "_";
    if (name.rfind(prefix, 0) == 0) return std::make_pair(get_color_data(c), name.substr(prefix.size()));
  }
  return std::nullopt;
}

std::optional<LegacyBlockState> try_map_fluid(const std::string &name, const NbtCompound *properties) {
  if (name != "water" && name != "lava") return std::nullopt;
  std::int32_t level = std::clamp(prop_int(properties, "level", 0), 0, 15);
  bool is_source = level == 0;
  std::uint8_t data = static_cast<std::uint8_t>(level);
  if (name == "water") return LegacyBlockState{static_cast<std::uint8_t>(is_source ? 9 : 8), data};
  return LegacyBlockState{static_cast<std::uint8_t>(is_source ? 11 : 10), data};
}
std::optional<std::uint8_t> get_wood_slab_variant(const std::string &name) {
  if (name == "oak_slab") return static_cast<std::uint8_t>(0);
  if (name == "spruce_slab") return static_cast<std::uint8_t>(1);
  if (name == "birch_slab") return static_cast<std::uint8_t>(2);
  if (name == "jungle_slab") return static_cast<std::uint8_t>(3);
  if (name == "acacia_slab") return static_cast<std::uint8_t>(4);
  if (name == "dark_oak_slab") return static_cast<std::uint8_t>(5);
  return std::nullopt;
}

std::optional<std::uint8_t> get_stone_slab_variant(const std::string &name) {
  if (name == "stone_slab" || name == "smooth_stone_slab" || name == "andesite_slab" || name == "polished_andesite_slab" || name == "diorite_slab" || name == "polished_diorite_slab" || name == "granite_slab" || name == "polished_granite_slab") return static_cast<std::uint8_t>(0);
  if (name == "sandstone_slab" || name == "smooth_sandstone_slab" || name == "cut_sandstone_slab" || name == "red_sandstone_slab" || name == "smooth_red_sandstone_slab" || name == "cut_red_sandstone_slab") return static_cast<std::uint8_t>(1);
  if (name == "cobblestone_slab" || name == "mossy_cobblestone_slab" || name == "cobbled_deepslate_slab" || name == "deepslate_brick_slab" || name == "deepslate_tile_slab") return static_cast<std::uint8_t>(3);
  if (name == "brick_slab") return static_cast<std::uint8_t>(4);
  if (name == "stone_brick_slab" || name == "mossy_stone_brick_slab") return static_cast<std::uint8_t>(5);
  if (name == "nether_brick_slab" || name == "red_nether_brick_slab") return static_cast<std::uint8_t>(6);
  if (name == "quartz_slab" || name == "smooth_quartz_slab" || name == "purpur_slab" || name == "prismarine_slab" || name == "prismarine_brick_slab" || name == "dark_prismarine_slab") return static_cast<std::uint8_t>(7);
  return std::nullopt;
}

std::optional<std::uint8_t> try_get_stairs_id(const std::string &name) {
  if (name == "oak_stairs" || name == "spruce_stairs" || name == "birch_stairs" || name == "jungle_stairs" || name == "acacia_stairs" || name == "dark_oak_stairs") return static_cast<std::uint8_t>(53);
  if (name == "cobblestone_stairs" || name == "stone_stairs" || name == "mossy_cobblestone_stairs" || name == "cobbled_deepslate_stairs" || name == "blackstone_stairs") return static_cast<std::uint8_t>(67);
  if (name == "brick_stairs") return static_cast<std::uint8_t>(108);
  if (name == "stone_brick_stairs" || name == "dark_prismarine_stairs" || name == "prismarine_stairs" ||
      name == "prismarine_brick_stairs" || name == "polished_blackstone_brick_stairs" ||
      name == "mossy_stone_brick_stairs" || name == "deepslate_brick_stairs" || name == "deepslate_tile_stairs") return static_cast<std::uint8_t>(109);
  if (name == "nether_brick_stairs" || name == "crimson_stairs" || name == "warped_stairs") return static_cast<std::uint8_t>(114);
  if (name == "sandstone_stairs" || name == "red_sandstone_stairs") return static_cast<std::uint8_t>(128);
  if (name == "quartz_stairs" || name == "purpur_stairs") return static_cast<std::uint8_t>(156);
  if (name == "spruce_stairs") return static_cast<std::uint8_t>(134);
  if (name == "birch_stairs") return static_cast<std::uint8_t>(135);
  if (name == "jungle_stairs") return static_cast<std::uint8_t>(136);
  if (name == "acacia_stairs") return static_cast<std::uint8_t>(163);
  if (name == "dark_oak_stairs") return static_cast<std::uint8_t>(164);
  return std::nullopt;
}

std::optional<LegacyBlockState> try_map_slab(const std::string &name, const NbtCompound *properties) {
  if (!ends_with(name, "_slab")) return std::nullopt;
  std::string slab_type = prop(properties, "type");
  bool is_top = slab_type == "top";
  bool is_double = slab_type == "double";
  auto wood_variant = get_wood_slab_variant(name);
  if (wood_variant.has_value()) {
    if (is_double) return LegacyBlockState{125, *wood_variant};
    return LegacyBlockState{126, static_cast<std::uint8_t>(*wood_variant | (is_top ? 8 : 0))};
  }
  auto stone_variant = get_stone_slab_variant(name);
  if (stone_variant.has_value()) {
    if (is_double) return LegacyBlockState{43, *stone_variant};
    return LegacyBlockState{44, static_cast<std::uint8_t>(*stone_variant | (is_top ? 8 : 0))};
  }
  if (is_double) return LegacyBlockState{43, 0};
  return LegacyBlockState{44, static_cast<std::uint8_t>(is_top ? 8 : 0)};
}

std::optional<LegacyBlockState> try_map_common_fallback(const std::string &name, const NbtCompound *properties) {
  if (ends_with(name, "_button")) {
    return LegacyBlockState{static_cast<std::uint8_t>(is_wood_family(name) ? 143 : 77), 0};
  }
  if (ends_with(name, "_wall_sign")) {
    return LegacyBlockState{68, map_wall_sign_facing(prop(properties, "facing"))};
  }
  if (ends_with(name, "_sign")) {
    return LegacyBlockState{63, static_cast<std::uint8_t>(prop_int(properties, "rotation", 0) & 0x0F)};
  }
  if (ends_with(name, "_wall")) {
    return LegacyBlockState{139, 0};
  }
  if (ends_with(name, "_bed")) {
    std::uint8_t data = map_bed_facing(prop(properties, "facing"));
    if (prop(properties, "part") == "head") data |= 8;
    return LegacyBlockState{26, data};
  }
  if (ends_with(name, "_banner")) {
    return LegacyBlockState{0, 0};
  }
  if (name == "barrier" || name == "structure_void") return LegacyBlockState{0, 0};
  if (name == "bamboo") return LegacyBlockState{83, 0};
  if (name == "cake") return LegacyBlockState{92, 0};
  if (name == "brewing_stand") return LegacyBlockState{117, 0};
  if (name == "barrel") return LegacyBlockState{54, 0};
  if (name == "blast_furnace") return LegacyBlockState{61, 0};
  if (name == "campfire") return LegacyBlockState{50, 0};
  if (name == "azure_bluet" || name == "blue_orchid") return LegacyBlockState{38, 0};
  if (name == "attached_melon_stem") return LegacyBlockState{105, 7};
  if (name == "attached_pumpkin_stem") return LegacyBlockState{104, 7};
  if (name == "andesite" || name == "diorite" || name == "granite" || name == "polished_andesite" || name == "polished_diorite" || name == "polished_granite") return LegacyBlockState{1, 0};
  if (name == "andesite_stairs" || name == "diorite_stairs" || name == "granite_stairs" || name == "polished_andesite_stairs" || name == "polished_diorite_stairs" || name == "polished_granite_stairs") return LegacyBlockState{109, 0};
  if (name == "bubble_column") return LegacyBlockState{9, 0};
  if (name == "amethyst_block" || name == "budding_amethyst" || name == "amethyst_cluster") return LegacyBlockState{20, 0};
  return std::nullopt;
}
std::optional<LegacyBlockState> try_map_directional(const std::string &name, const NbtCompound *properties) {
  if (name == "ladder") return LegacyBlockState{65, map_ladder_facing(prop(properties, "facing"))};
  if (name == "vine") return LegacyBlockState{106, map_vine_faces(properties)};
  if (name == "lever") {
    std::uint8_t data = map_lever_data(prop(properties, "face"), prop(properties, "facing"));
    if (prop_bool(properties, "powered")) data |= 8;
    return LegacyBlockState{69, data};
  }
  if (ends_with(name, "_button")) {
    std::uint8_t id = is_wood_family(name) ? 143 : 77;
    std::uint8_t data = map_button_facing(prop(properties, "facing"));
    if (prop_bool(properties, "powered")) data |= 8;
    return LegacyBlockState{id, data};
  }
  if (ends_with(name, "_fence_gate")) {
    std::uint8_t data = map_fence_gate_facing(prop(properties, "facing"));
    if (prop_bool(properties, "open")) data |= 4;
    return LegacyBlockState{107, data};
  }
  if (ends_with(name, "_pressure_plate")) {
    std::uint8_t id = 70;
    if (name == "light_weighted_pressure_plate") id = 147;
    else if (name == "heavy_weighted_pressure_plate") id = 148;
    else if (is_wood_family(name)) id = 72;
    bool powered = prop_bool(properties, "powered") || prop_int(properties, "power", 0) > 0;
    return LegacyBlockState{id, static_cast<std::uint8_t>(powered ? 1 : 0)};
  }
  if (ends_with(name, "_door") || name == "iron_door") {
    std::uint8_t id = (name == "iron_door") ? 71 : 64;
    std::string half = prop(properties, "half");
    if (half == "upper") {
      std::uint8_t data = 8;
      if (prop(properties, "hinge") == "right") data |= 1;
      if (prop_bool(properties, "powered")) data |= 2;
      return LegacyBlockState{id, data};
    }
    std::uint8_t data = map_door_facing(prop(properties, "facing"));
    if (prop_bool(properties, "open")) data |= 4;
    return LegacyBlockState{id, data};
  }
  auto stairs_id = try_get_stairs_id(name);
  if (stairs_id.has_value()) {
    std::uint8_t data = map_stairs_facing(prop(properties, "facing"));
    if (prop(properties, "half") == "top") data |= 4;
    return LegacyBlockState{*stairs_id, data};
  }
  if (ends_with(name, "trapdoor")) {
    std::uint8_t data = map_trapdoor_facing(prop(properties, "facing"));
    if (prop_bool(properties, "open")) data |= 4;
    if (prop(properties, "half") == "top") data |= 8;
    return LegacyBlockState{96, data};
  }
  if (name == "dispenser" || name == "dropper") {
    std::uint8_t id = (name == "dropper") ? 158 : 23;
    std::uint8_t data = map_facing_data(prop(properties, "facing"));
    if (prop_bool(properties, "triggered")) data |= 8;
    return LegacyBlockState{id, data};
  }
  if (name == "piston" || name == "sticky_piston") {
    std::uint8_t id = (name == "sticky_piston") ? 29 : 33;
    std::uint8_t data = map_facing_data(prop(properties, "facing"));
    if (prop_bool(properties, "extended")) data |= 8;
    return LegacyBlockState{id, data};
  }
  if (name == "piston_head") {
    std::uint8_t data = map_facing_data(prop(properties, "facing"));
    if (prop(properties, "type") == "sticky") data |= 8;
    return LegacyBlockState{34, data};
  }
  if (name == "redstone_wire") {
    std::uint8_t data = static_cast<std::uint8_t>(std::clamp(prop_int(properties, "power", 0), 0, 15));
    return LegacyBlockState{55, data};
  }
  if (name == "repeater") {
    std::uint8_t id = prop_bool(properties, "powered") ? 94 : 93;
    std::uint8_t dir = map_repeater_direction(prop(properties, "facing"));
    std::int32_t delay = std::clamp(prop_int(properties, "delay", 1), 1, 4);
    return LegacyBlockState{id, static_cast<std::uint8_t>(dir | (static_cast<std::uint8_t>(delay - 1) << 2))};
  }
  if (name == "comparator") {
    std::uint8_t id = prop_bool(properties, "powered") ? 150 : 149;
    std::uint8_t dir = map_repeater_direction(prop(properties, "facing"));
    std::uint8_t mode = (prop(properties, "mode") == "subtract") ? 4 : 0;
    return LegacyBlockState{id, static_cast<std::uint8_t>(dir | mode)};
  }
  if (name == "wall_torch") {
    return LegacyBlockState{50, map_wall_torch_facing(prop(properties, "facing"))};
  }
  if (name == "redstone_wall_torch") {
    std::uint8_t id = prop_bool(properties, "lit") ? 76 : 75;
    return LegacyBlockState{id, map_wall_torch_facing(prop(properties, "facing"))};
  }
  if (name == "nether_wart") return LegacyBlockState{115, static_cast<std::uint8_t>(std::clamp(prop_int(properties, "age", 0), 0, 3))};
  if (name == "wheat") return LegacyBlockState{59, static_cast<std::uint8_t>(std::clamp(prop_int(properties, "age", 0), 0, 7))};
  if (name == "pumpkin_stem" || name == "attached_pumpkin_stem") {
    return LegacyBlockState{104, static_cast<std::uint8_t>(name == "attached_pumpkin_stem" ? 7 : std::clamp(prop_int(properties, "age", 0), 0, 7))};
  }
  if (name == "melon_stem" || name == "attached_melon_stem") {
    return LegacyBlockState{105, static_cast<std::uint8_t>(name == "attached_melon_stem" ? 7 : std::clamp(prop_int(properties, "age", 0), 0, 7))};
  }
  if (name == "cocoa") {
    std::uint8_t age = static_cast<std::uint8_t>(std::clamp(prop_int(properties, "age", 0), 0, 2));
    std::uint8_t dir = map_repeater_direction(prop(properties, "facing"));
    return LegacyBlockState{127, static_cast<std::uint8_t>((age << 2) | dir)};
  }
  if (name == "hay_block") {
    std::string axis = prop(properties, "axis");
    std::uint8_t data = 0;
    if (axis == "x") data = 4;
    else if (axis == "z") data = 8;
    return LegacyBlockState{170, data};
  }
  if (name == "quartz_pillar") {
    std::string axis = prop(properties, "axis");
    std::uint8_t data = 2;
    if (axis == "x") data = 3;
    else if (axis == "z") data = 4;
    return LegacyBlockState{155, data};
  }
  if (name == "nether_portal") {
    return LegacyBlockState{90, static_cast<std::uint8_t>(prop(properties, "axis") == "z" ? 2 : 1)};
  }
  return std::nullopt;
}
std::optional<LegacyBlockState> try_map_colored(const std::string &name, const NbtCompound *properties) {
  std::uint8_t color = get_color_data(prop(properties, "color"));
  if (name == "wool") return LegacyBlockState{35, color};
  if (name == "stained_glass") return LegacyBlockState{95, color};
  if (name == "stained_glass_pane") return LegacyBlockState{160, color};
  if (name == "stained_hardened_clay" || name == "terracotta") return LegacyBlockState{159, color};
  if (name == "concrete") return LegacyBlockState{172, color};
  if (name == "concrete_powder") return LegacyBlockState{12, color};
  if (name == "glazed_terracotta") return LegacyBlockState{159, color};
  return std::nullopt;
}

std::optional<LegacyBlockState> try_map_flattened_colored(const std::string &name) {
  auto sc = split_color_prefix(name);
  if (!sc.has_value()) return std::nullopt;
  std::uint8_t data = sc->first;
  const std::string &suffix = sc->second;
  if (suffix == "wool") return LegacyBlockState{35, data};
  if (suffix == "stained_glass" || suffix == "glass") return LegacyBlockState{95, data};
  if (suffix == "stained_glass_pane" || suffix == "glass_pane") return LegacyBlockState{160, data};
  if (suffix == "stained_hardened_clay" || suffix == "terracotta") return LegacyBlockState{159, data};
  if (suffix == "concrete") return LegacyBlockState{172, data};
  if (suffix == "concrete_powder") return LegacyBlockState{12, data};
  if (suffix == "glazed_terracotta") return LegacyBlockState{159, data};
  if (suffix == "carpet") return LegacyBlockState{171, data};
  return std::nullopt;
}

std::optional<LegacyBlockState> try_map_wood(const std::string &name, const NbtCompound *properties) {
  std::string wood_type = prop(properties, "variant");
  if (wood_type.empty()) wood_type = get_prefix_before_underscore(name);
  std::uint8_t data_value = 0;
  if (wood_type == "spruce") data_value = 1;
  else if (wood_type == "birch") data_value = 2;
  else if (wood_type == "jungle") data_value = 3;
  else if (wood_type == "acacia") data_value = 0;
  else if (wood_type == "dark_oak") data_value = 1;
  else data_value = 0;
  if (ends_with(name, "_planks") || name == "planks") return LegacyBlockState{5, data_value};
  if (ends_with(name, "_sapling") || name == "sapling") return LegacyBlockState{6, data_value};
  if (ends_with(name, "_log") || name == "log") return LegacyBlockState{17, static_cast<std::uint8_t>(std::min<std::uint8_t>(data_value, 3))};
  if (ends_with(name, "_leaves") || name == "leaves") return LegacyBlockState{18, static_cast<std::uint8_t>(std::min<std::uint8_t>(data_value, 3))};
  if (ends_with(name, "_stairs") && name.find("wood") != std::string::npos) return LegacyBlockState{53, 0};
  if (ends_with(name, "_door")) return LegacyBlockState{64, 0};
  if (ends_with(name, "_fence")) return LegacyBlockState{85, 0};
  if (ends_with(name, "_fence_gate")) return LegacyBlockState{107, 0};
  if (ends_with(name, "_pressure_plate") && is_wood_family(name)) return LegacyBlockState{72, 0};
  return std::nullopt;
}
std::optional<LegacyBlockState> try_map_variant(const std::string &name, const NbtCompound *properties) {
  if (auto fb = try_map_common_fallback(name, properties)) return fb;

  if (name == "redstone_lamp") {
    bool lit = prop_bool(properties, "lit");
    return LegacyBlockState{static_cast<std::uint8_t>(lit ? 124 : 123), 0};
  }

  if (name == "deepslate" || name == "polished_deepslate" || name == "tuff" || name == "calcite" || name == "dripstone_block") return LegacyBlockState{1, 0};
  if (name == "cobbled_deepslate") return LegacyBlockState{4, 0};
  if (name == "deepslate_bricks" || name == "deepslate_tiles") return LegacyBlockState{98, 0};
  if (name == "cracked_deepslate_bricks" || name == "cracked_deepslate_tiles") return LegacyBlockState{98, 2};
  if (name == "chiseled_deepslate") return LegacyBlockState{98, 3};
  if (name == "deepslate_coal_ore") return LegacyBlockState{16, 0};
  if (name == "deepslate_iron_ore" || name == "deepslate_copper_ore") return LegacyBlockState{15, 0};
  if (name == "deepslate_gold_ore") return LegacyBlockState{14, 0};
  if (name == "deepslate_redstone_ore") return LegacyBlockState{73, 0};
  if (name == "deepslate_lapis_ore") return LegacyBlockState{21, 0};
  if (name == "deepslate_diamond_ore") return LegacyBlockState{56, 0};
  if (name == "deepslate_emerald_ore") return LegacyBlockState{129, 0};
  if (name == "deepslate_tile_stairs" || name == "deepslate_brick_stairs" || name == "cobbled_deepslate_stairs") return LegacyBlockState{67, 0};
  if (name == "deepslate_tile_slab" || name == "deepslate_brick_slab" || name == "cobbled_deepslate_slab") return LegacyBlockState{44, 3};
  if (name == "deepslate_tile_wall" || name == "deepslate_brick_wall" || name == "cobbled_deepslate_wall") return LegacyBlockState{139, 0};
  if (name == "grass_block") return LegacyBlockState{2, 0};
  if (name == "coarse_dirt" || name == "podzol") return LegacyBlockState{3, 0};
  if (name == "grass_path" || name == "dirt_path" || name == "moss_carpet") return LegacyBlockState{2, 0};
  if (name == "cobblestone_wall") return LegacyBlockState{139, 0};
  if (name == "mossy_cobblestone_wall") return LegacyBlockState{139, 1};
  if (name == "smooth_stone_slab") return LegacyBlockState{44, 0};
  if (name == "stone_brick_stairs") return LegacyBlockState{109, 0};
  if (name == "mossy_stone_bricks") return LegacyBlockState{98, 1};
  if (name == "cracked_stone_bricks") return LegacyBlockState{98, 2};
  if (name == "chiseled_stone_bricks") return LegacyBlockState{98, 3};
  if (name == "red_sand") return LegacyBlockState{12, 1};
  if (name == "red_sandstone") return LegacyBlockState{24, 0};
  if (name == "smooth_sandstone") return LegacyBlockState{24, 2};
  if (name == "chiseled_sandstone" || name == "cut_sandstone") return LegacyBlockState{24, 1};
  if (name == "smooth_red_sandstone" || name == "chiseled_red_sandstone" || name == "cut_red_sandstone") return LegacyBlockState{24, 0};
  if (name == "red_sandstone_stairs") return LegacyBlockState{128, 0};
  if (name == "red_sandstone_slab") return LegacyBlockState{44, 1};
  if (name == "prismarine" || name == "prismarine_bricks" || name == "dark_prismarine") return LegacyBlockState{1, 0};
  if (name == "sea_lantern") return LegacyBlockState{89, 0};
  if (name == "purpur_block" || name == "purpur_pillar") return LegacyBlockState{155, 0};
  if (name == "purpur_stairs") return LegacyBlockState{156, 0};
  if (name == "purpur_slab") return LegacyBlockState{44, 0};
  if (name == "end_stone_bricks") return LegacyBlockState{121, 0};
  if (name == "magma_block") return LegacyBlockState{87, 0};
  if (name == "nether_wart_block" || name == "red_nether_bricks") return LegacyBlockState{112, 0};
  if (name == "bone_block") return LegacyBlockState{1, 0};
  if (name == "packed_ice" || name == "blue_ice") return LegacyBlockState{79, 0};
  if (name == "observer" || name == "beetroots" || name == "kelp" || name == "kelp_plant" || name == "seagrass" || name == "tall_seagrass" ||
      name == "coral_block" || name == "tube_coral_block" || name == "brain_coral_block" || name == "bubble_coral_block" ||
      name == "fire_coral_block" || name == "horn_coral_block" || name == "end_rod" || name == "chorus_plant" ||
      name == "chorus_flower" || name == "end_gateway" || name == "structure_void") return LegacyBlockState{0, 0};
  if (name == "sunflower" || name == "lilac" || name == "rose_bush" || name == "peony") {
    if (prop(properties, "half") == "upper") return LegacyBlockState{0, 0};
    return LegacyBlockState{38, 0};
  }
  if (name == "tall_grass") {
    if (prop(properties, "half") == "upper") return LegacyBlockState{0, 0};
    std::string grass_type = prop(properties, "type");
    return LegacyBlockState{31, static_cast<std::uint8_t>(grass_type == "fern" ? 2 : 1)};
  }
  if (name == "large_fern") {
    if (prop(properties, "half") == "upper") return LegacyBlockState{0, 0};
    return LegacyBlockState{31, 2};
  }
  if (name == "stone") {
    (void)prop(properties, "type");
    return LegacyBlockState{1, 0};
  }
  if (name == "sandstone") {
    std::string stype = prop(properties, "type");
    std::uint8_t data = 0;
    if (stype == "chiseled") data = 1;
    else if (stype == "smooth") data = 2;
    return LegacyBlockState{24, data};
  }
  if (name == "stone_bricks") {
    std::string stype = prop(properties, "type");
    std::uint8_t data = 0;
    if (stype == "mossy") data = 1;
    else if (stype == "cracked") data = 2;
    else if (stype == "chiseled") data = 3;
    return LegacyBlockState{98, data};
  }
  return std::nullopt;
}

const std::unordered_map<std::string, LegacyBlockState> &direct_map() {
  static const std::unordered_map<std::string, LegacyBlockState> m = [] {
    std::unordered_map<std::string, LegacyBlockState> m;
    m["air"] = LegacyBlockState{0, 0};
    m["cave_air"] = LegacyBlockState{0, 0};
    m["void_air"] = LegacyBlockState{0, 0};
    m["stone"] = LegacyBlockState{1, 0};
    m["grass"] = LegacyBlockState{31, 1};
    m["short_grass"] = LegacyBlockState{31, 1};
    m["short_dry_grass"] = LegacyBlockState{31, 1};
    m["dirt"] = LegacyBlockState{3, 0};
    m["cobblestone"] = LegacyBlockState{4, 0};
    m["bedrock"] = LegacyBlockState{7, 0};
    m["water"] = LegacyBlockState{8, 0};
    m["lava"] = LegacyBlockState{10, 0};
    m["sand"] = LegacyBlockState{12, 0};
    m["gravel"] = LegacyBlockState{13, 0};
    m["gold_ore"] = LegacyBlockState{14, 0};
    m["iron_ore"] = LegacyBlockState{15, 0};
    m["coal_ore"] = LegacyBlockState{16, 0};
    m["oak_log"] = LegacyBlockState{17, 0};
    m["oak_leaves"] = LegacyBlockState{18, 0};
    m["glass"] = LegacyBlockState{20, 0};
    m["lapis_ore"] = LegacyBlockState{21, 0};
    m["lapis_block"] = LegacyBlockState{22, 0};
    m["dispenser"] = LegacyBlockState{23, 0};
    m["sandstone"] = LegacyBlockState{24, 0};
    m["note_block"] = LegacyBlockState{25, 0};
    m["powered_rail"] = LegacyBlockState{27, 0};
    m["detector_rail"] = LegacyBlockState{28, 0};
    m["sticky_piston"] = LegacyBlockState{29, 0};
    m["cobweb"] = LegacyBlockState{30, 0};
    m["dead_bush"] = LegacyBlockState{32, 0};
    m["piston"] = LegacyBlockState{33, 0};
    m["wool"] = LegacyBlockState{35, 0};
    m["dandelion"] = LegacyBlockState{37, 0};
    m["poppy"] = LegacyBlockState{38, 0};
    m["brown_mushroom"] = LegacyBlockState{39, 0};
    m["red_mushroom"] = LegacyBlockState{40, 0};
    m["gold_block"] = LegacyBlockState{41, 0};
    m["iron_block"] = LegacyBlockState{42, 0};
    m["stone_slab"] = LegacyBlockState{44, 0};
    m["bricks"] = LegacyBlockState{45, 0};
    m["tnt"] = LegacyBlockState{46, 0};
    m["bookshelf"] = LegacyBlockState{47, 0};
    m["mossy_cobblestone"] = LegacyBlockState{48, 0};
    m["obsidian"] = LegacyBlockState{49, 0};
    m["torch"] = LegacyBlockState{50, 0};
    m["fire"] = LegacyBlockState{51, 0};
    m["mob_spawner"] = LegacyBlockState{52, 0};
    m["oak_stairs"] = LegacyBlockState{53, 0};
    m["chest"] = LegacyBlockState{54, 0};
    m["diamond_ore"] = LegacyBlockState{56, 0};
    m["diamond_block"] = LegacyBlockState{57, 0};
    m["crafting_table"] = LegacyBlockState{58, 0};
    m["farmland"] = LegacyBlockState{60, 0};
    m["furnace"] = LegacyBlockState{61, 0};
    m["ladder"] = LegacyBlockState{65, 0};
    m["rail"] = LegacyBlockState{66, 0};
    m["lever"] = LegacyBlockState{69, 0};
    m["stone_pressure_plate"] = LegacyBlockState{70, 0};
    m["oak_pressure_plate"] = LegacyBlockState{72, 0};
    m["redstone_ore"] = LegacyBlockState{73, 0};
    m["redstone_torch"] = LegacyBlockState{76, 0};
    m["stone_button"] = LegacyBlockState{77, 0};
    m["snow"] = LegacyBlockState{78, 0};
    m["ice"] = LegacyBlockState{79, 0};
    m["snow_block"] = LegacyBlockState{80, 0};
    m["cactus"] = LegacyBlockState{81, 0};
    m["clay"] = LegacyBlockState{82, 0};
    m["jukebox"] = LegacyBlockState{84, 0};
    m["oak_fence"] = LegacyBlockState{85, 0};
    m["netherrack"] = LegacyBlockState{87, 0};
    m["soul_sand"] = LegacyBlockState{88, 0};
    m["glowstone"] = LegacyBlockState{89, 0};
    m["jack_o_lantern"] = LegacyBlockState{91, 0};
    m["stone_bricks"] = LegacyBlockState{98, 0};
    m["brown_mushroom_block"] = LegacyBlockState{99, 0};
    m["red_mushroom_block"] = LegacyBlockState{100, 0};
    m["iron_bars"] = LegacyBlockState{101, 0};
    m["glass_pane"] = LegacyBlockState{102, 0};
    m["melon"] = LegacyBlockState{103, 0};
    m["vine"] = LegacyBlockState{106, 0};
    m["oak_fence_gate"] = LegacyBlockState{107, 0};
    m["brick_stairs"] = LegacyBlockState{108, 0};
    m["stone_brick_stairs"] = LegacyBlockState{109, 0};
    m["mycelium"] = LegacyBlockState{110, 0};
    m["lily_pad"] = LegacyBlockState{111, 0};
    m["nether_bricks"] = LegacyBlockState{112, 0};
    m["nether_brick_fence"] = LegacyBlockState{113, 0};
    m["nether_brick_stairs"] = LegacyBlockState{114, 0};
    m["enchanting_table"] = LegacyBlockState{116, 0};
    m["end_stone"] = LegacyBlockState{121, 0};
    m["sandstone_stairs"] = LegacyBlockState{128, 0};
    m["emerald_ore"] = LegacyBlockState{129, 0};
    m["ender_chest"] = LegacyBlockState{130, 0};
    m["tripwire_hook"] = LegacyBlockState{131, 0};
    m["emerald_block"] = LegacyBlockState{133, 0};
    m["spruce_stairs"] = LegacyBlockState{134, 0};
    m["birch_stairs"] = LegacyBlockState{135, 0};
    m["jungle_stairs"] = LegacyBlockState{136, 0};
    m["command_block"] = LegacyBlockState{1, 0};
    m["beacon"] = LegacyBlockState{138, 0};
    m["cobblestone_wall"] = LegacyBlockState{139, 0};
    m["flower_pot"] = LegacyBlockState{140, 0};
    m["carrots"] = LegacyBlockState{141, 0};
    m["potatoes"] = LegacyBlockState{142, 0};
    m["oak_button"] = LegacyBlockState{143, 0};
    m["anvil"] = LegacyBlockState{145, 0};
    m["trapped_chest"] = LegacyBlockState{146, 0};
    m["light_weighted_pressure_plate"] = LegacyBlockState{147, 0};
    m["heavy_weighted_pressure_plate"] = LegacyBlockState{148, 0};
    m["daylight_detector"] = LegacyBlockState{151, 0};
    m["redstone_block"] = LegacyBlockState{152, 0};
    m["quartz_ore"] = LegacyBlockState{153, 0};
    m["hopper"] = LegacyBlockState{154, 0};
    m["quartz_block"] = LegacyBlockState{155, 0};
    m["quartz_stairs"] = LegacyBlockState{156, 0};
    m["activator_rail"] = LegacyBlockState{157, 0};
    m["dropper"] = LegacyBlockState{158, 0};
    m["stained_hardened_clay"] = LegacyBlockState{159, 0};
    m["stained_glass"] = LegacyBlockState{95, 0};
    m["stained_glass_pane"] = LegacyBlockState{160, 0};
    m["leaves2"] = LegacyBlockState{161, 0};
    m["log2"] = LegacyBlockState{162, 0};
    m["acacia_stairs"] = LegacyBlockState{163, 0};
    m["dark_oak_stairs"] = LegacyBlockState{164, 0};
    m["fern"] = LegacyBlockState{31, 2};
    m["sugar_cane"] = LegacyBlockState{83, 0};
    m["pumpkin"] = LegacyBlockState{86, 0};
    m["carved_pumpkin"] = LegacyBlockState{86, 0};
    m["nether_quartz_ore"] = LegacyBlockState{153, 0};
    m["dragon_egg"] = LegacyBlockState{122, 0};
    m["spawner"] = LegacyBlockState{52, 0};
    m["tripwire"] = LegacyBlockState{132, 0};
    m["sponge"] = LegacyBlockState{19, 0};
    m["wet_sponge"] = LegacyBlockState{19, 0};
    m["cauldron"] = LegacyBlockState{118, 0};
    m["water_cauldron"] = LegacyBlockState{118, 3};
    m["coal_block"] = LegacyBlockState{173, 0};
    m["mushroom_stem"] = LegacyBlockState{99, 10};
    m["smooth_stone"] = LegacyBlockState{1, 0};
    m["infested_stone"] = LegacyBlockState{1, 0};
    m["infested_stone_bricks"] = LegacyBlockState{98, 0};
    m["infested_deepslate"] = LegacyBlockState{1, 0};
    m["blackstone"] = LegacyBlockState{4, 0};
    m["quartz_bricks"] = LegacyBlockState{155, 0};
    m["smooth_basalt"] = LegacyBlockState{1, 0};
    m["pointed_dripstone"] = LegacyBlockState{1, 0};
    m["lodestone"] = LegacyBlockState{1, 0};
    m["structure_block"] = LegacyBlockState{1, 0};
    m["stonecutter"] = LegacyBlockState{4, 0};
    m["rooted_dirt"] = LegacyBlockState{3, 0};
    m["moss_block"] = LegacyBlockState{48, 0};
    m["crimson_stem"] = LegacyBlockState{17, 0};
    m["warped_stem"] = LegacyBlockState{17, 0};
    m["azalea"] = LegacyBlockState{18, 0};
    m["flowering_azalea"] = LegacyBlockState{18, 0};
    m["small_dripleaf"] = LegacyBlockState{0, 0};
    m["hanging_roots"] = LegacyBlockState{0, 0};
    m["spore_blossom"] = LegacyBlockState{38, 0};
    m["cave_vines"] = LegacyBlockState{0, 0};
    m["glow_lichen"] = LegacyBlockState{0, 0};
    m["cornflower"] = LegacyBlockState{38, 0};
    m["oxeye_daisy"] = LegacyBlockState{38, 0};
    m["pink_tulip"] = LegacyBlockState{38, 0};
    m["brain_coral"] = LegacyBlockState{38, 0};
    m["bubble_coral"] = LegacyBlockState{38, 0};
    m["fire_coral"] = LegacyBlockState{38, 0};
    m["horn_coral"] = LegacyBlockState{38, 0};
    m["tube_coral"] = LegacyBlockState{38, 0};
    m["smoker"] = LegacyBlockState{61, 0};
    m["bell"] = LegacyBlockState{145, 0};
    m["loom"] = LegacyBlockState{58, 0};
    m["chain"] = LegacyBlockState{101, 0};
    m["lantern"] = LegacyBlockState{50, 0};
    m["light"] = LegacyBlockState{0, 0};
    return m;
  }();
  return m;
}

const std::unordered_map<std::uint8_t, std::uint8_t> &block_remap_table() {
  static const std::unordered_map<std::uint8_t, std::uint8_t> m = {
    {174,79},{175,0},{165,0},{166,0},{167,96},{168,1},{169,89},{176,0},{177,0},
    {178,151},{179,24},{180,128},{181,43},{182,44},{183,107},{184,107},{185,107},
    {186,107},{187,107},{188,85},{189,85},{190,85},{191,85},{192,85},{193,64},
    {194,64},{195,64},{196,64},{197,64},{198,0},{199,0},{200,0},{201,155},{202,155},
    {203,156},{204,43},{205,44},{206,121},{207,0},{208,2},{209,0},{210,1},{211,1},
    {212,79},{213,87},{214,112},{215,112},{216,1},{217,0},{218,0},
    {219,0},{220,0},{221,0},{222,0},{223,0},{224,0},{225,0},{226,0},{227,0},{228,0},{229,0},{230,0},{231,0},{232,0},{233,0},{234,0},
    {235,159},{236,159},{237,159},{238,159},{239,159},{240,159},{241,159},{242,159},{243,159},{244,159},{245,159},{246,159},{247,159},{248,159},{249,159},{250,159},
    {251,172},{252,12}
  };
  return m;
}

} // namespace

void remap_blocks(std::vector<std::uint8_t> &blocks, std::vector<std::uint8_t> &) {
  const auto &tbl = block_remap_table();
  for (auto &id : blocks) {
    std::uint8_t bid = id;
    if (bid == 137) bid = 1;
    if (bid >= 165) {
      auto it = tbl.find(bid);
      if (it != tbl.end()) bid = it->second;
    }
    if (!(bid <= 160 || (bid >= 170 && bid <= 173))) {
      bid = 0;
    }
    id = bid;
  }
}

LegacyBlockState map_modern_block_state(const NbtCompound &compound) {
  std::string name_raw = compound.string("Name").value_or(std::string("minecraft:air"));
  std::string name = name_raw;
  const std::string prefix = "minecraft:";
  if (name.rfind(prefix, 0) == 0) name = name.substr(prefix.size());
  const NbtCompound *properties = compound.compound("Properties");
  if (auto v = try_map_fluid(name, properties)) return *v;
  if (auto v = try_map_slab(name, properties)) return *v;
  if (auto v = try_map_directional(name, properties)) return *v;
  if (auto v = try_map_flattened_colored(name)) return *v;
  auto it = direct_map().find(name);
  if (it != direct_map().end()) return it->second;
  if (auto v = try_map_colored(name, properties)) return *v;
  if (auto v = try_map_wood(name, properties)) return *v;
  if (auto v = try_map_variant(name, properties)) return *v;
  return LegacyBlockState{0, 0};
}

LegacyBlockState map_legacy_numeric_block(std::uint8_t id, std::uint8_t data) {
  std::uint8_t bid = id;
  if (bid == 137) bid = 1;
  if (bid > 160 && !(bid >= 170 && bid <= 173)) bid = 0;
  return LegacyBlockState{bid, data};
}
} // namespace emerald::converter::java
