#include "Converter/Java/LevelDat.hpp"
#include <algorithm>
#include <chrono>
namespace emerald::converter::java {
namespace {
std::int64_t get_long(const NbtCompound &c, const std::string &name) {
  return c.i64(name).value_or(0);
}
std::int32_t get_int(const NbtCompound &c, const std::string &name) {
  return c.i32(name).value_or(0);
}
std::string get_string(const NbtCompound &c, const std::string &name, const std::string &def) {
  return c.string(name).value_or(def);
}
std::int8_t get_bool(const NbtCompound &c, const std::string &name, bool def) {
  return c.byte(name).value_or(def ? 1 : 0);
}
std::int64_t unix_timestamp_millis() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

} // namespace

SpawnPoint read_spawn(const NbtCompound &root) {
  const NbtCompound *data = root.compound("Data");
  if (!data) return {};
  if (data->i32("SpawnX").has_value() && data->i32("SpawnZ").has_value()) {
    return {data->i32("SpawnX").value_or(0), data->i32("SpawnY").value_or(64),
            data->i32("SpawnZ").value_or(0)};
  }
  const NbtCompound *spawn_comp = data->compound("spawn");
  if (spawn_comp) {
    const auto *pos = spawn_comp->int_array("pos");
    if (pos && pos->size() >= 3) {
      return {(*pos)[0], (*pos)[1], (*pos)[2]};
    }
  }
  return {};
}

std::vector<std::uint8_t> convert_java_to_lce(const NbtCompound &java_root,
                                              std::int32_t spawn_chunk_x,
                                              std::int32_t spawn_chunk_z,
                                              std::int32_t xz_size,
                                              bool flat_world,
                                              std::optional<std::int32_t> override_spawn_y) {
  const NbtCompound *java_data = java_root.compound("Data");
  NbtCompound empty("Data");
  if (!java_data) java_data = &empty;
  std::int32_t data_version = java_data->i32("DataVersion").value_or(java_root.i32("DataVersion").value_or(0));
  bool is_modern_world = data_version >= 1519;
  std::int32_t hell_scale = 3;
  SpawnPoint spawn = read_spawn(java_root);
  std::int32_t spawn_x = spawn.x;
  std::int32_t spawn_y;
  if (override_spawn_y.has_value()) spawn_y = std::clamp(*override_spawn_y, 1, 127);
  else if (is_modern_world) spawn_y = 64;
  else spawn_y = std::clamp(spawn.y, 1, 127);
  std::int32_t spawn_z = spawn.z;
  std::int32_t new_spawn_x = spawn_x - (spawn_chunk_x * 16); //neo: chunks are 16x16
  std::int32_t new_spawn_z = spawn_z - (spawn_chunk_z * 16);
  std::string safe_generator_name;
  std::int32_t safe_generator_version = 0;
  std::string safe_generator_options;
  if (flat_world) {
    safe_generator_name = "flat";
    safe_generator_version = 0;
    safe_generator_options = get_string(*java_data, "generatorOptions", "2;7,2x3,2;1;");
  } else if (is_modern_world) {
    safe_generator_name = "default";
    safe_generator_version = 1;
    safe_generator_options = "";
  } else {
    std::string name = get_string(*java_data, "generatorName", "default");
    if (name == "flat" || name == "superflat") safe_generator_name = "flat";
    else if (name == "largeBiomes") safe_generator_name = "largeBiomes";
    else safe_generator_name = "default";
    std::int32_t version = get_int(*java_data, "generatorVersion");
    safe_generator_version = (safe_generator_name == "default") ? 1 : version;
    safe_generator_options = get_string(*java_data, "generatorOptions", "");
  }

  NbtCompound lce_data("Data");
  lce_data.insert("RandomSeed", NbtValue(static_cast<std::int64_t>(get_long(*java_data, "RandomSeed"))));
  lce_data.insert("generatorName", NbtValue(safe_generator_name));
  lce_data.insert("generatorVersion", NbtValue(static_cast<std::int32_t>(safe_generator_version)));
  lce_data.insert("generatorOptions", NbtValue(safe_generator_options));
  lce_data.insert("GameType", NbtValue(static_cast<std::int32_t>(get_int(*java_data, "GameType"))));
  lce_data.insert("MapFeatures", NbtValue(static_cast<std::int8_t>(get_bool(*java_data, "MapFeatures", true))));
  lce_data.insert("SpawnX", NbtValue(static_cast<std::int32_t>(new_spawn_x)));
  lce_data.insert("SpawnY", NbtValue(static_cast<std::int32_t>(spawn_y)));
  lce_data.insert("SpawnZ", NbtValue(static_cast<std::int32_t>(new_spawn_z)));
  lce_data.insert("Time", NbtValue(static_cast<std::int64_t>(get_long(*java_data, "Time"))));
  lce_data.insert("DayTime", NbtValue(static_cast<std::int64_t>(get_long(*java_data, "DayTime"))));
  lce_data.insert("SizeOnDisk", NbtValue(static_cast<std::int64_t>(0)));
  lce_data.insert("LastPlayed", NbtValue(static_cast<std::int64_t>(unix_timestamp_millis())));
  lce_data.insert("LevelName", NbtValue(get_string(*java_data, "LevelName", "Converted World")));
  lce_data.insert("version", NbtValue(static_cast<std::int32_t>(19133)));
  lce_data.insert("rainTime", NbtValue(static_cast<std::int32_t>(get_int(*java_data, "rainTime"))));
  lce_data.insert("raining", NbtValue(static_cast<std::int8_t>(get_bool(*java_data, "raining", false))));
  lce_data.insert("thunderTime", NbtValue(static_cast<std::int32_t>(get_int(*java_data, "thunderTime"))));
  lce_data.insert("thundering", NbtValue(static_cast<std::int8_t>(get_bool(*java_data, "thundering", false))));
  lce_data.insert("hardcore", NbtValue(static_cast<std::int8_t>(get_bool(*java_data, "hardcore", false))));
  lce_data.insert("allowCommands", NbtValue(static_cast<std::int8_t>(get_bool(*java_data, "allowCommands", false))));
  lce_data.insert("initialized", NbtValue(static_cast<std::int8_t>(get_bool(*java_data, "initialized", true))));
  lce_data.insert("newSeaLevel", NbtValue(static_cast<std::int8_t>(1)));
  lce_data.insert("hasBeenInCreative", NbtValue(static_cast<std::int8_t>(get_bool(*java_data, "hasBeenInCreative", false))));
  lce_data.insert("spawnBonusChest", NbtValue(static_cast<std::int8_t>(get_bool(*java_data, "spawnBonusChest", false))));
  lce_data.insert("hasStronghold", NbtValue(static_cast<std::int8_t>(0)));
  lce_data.insert("StrongholdX", NbtValue(static_cast<std::int32_t>(0)));
  lce_data.insert("StrongholdY", NbtValue(static_cast<std::int32_t>(0)));
  lce_data.insert("StrongholdZ", NbtValue(static_cast<std::int32_t>(0)));
  lce_data.insert("hasStrongholdEndPortal", NbtValue(static_cast<std::int8_t>(0)));
  lce_data.insert("StrongholdEndPortalX", NbtValue(static_cast<std::int32_t>(0)));
  lce_data.insert("StrongholdEndPortalZ", NbtValue(static_cast<std::int32_t>(0)));
  lce_data.insert("XZSize", NbtValue(static_cast<std::int32_t>(xz_size)));
  lce_data.insert("HellScale", NbtValue(static_cast<std::int32_t>(hell_scale)));
  if (!is_modern_world) {
    if (const NbtValue *gr = java_data->get("GameRules")) {
      lce_data.insert("GameRules", *gr);
    }
  }

  NbtCompound root("");
  root.insert("Data", NbtValue(std::move(lce_data)));
  return write_nbt(root);
}

} // namespace emerald::converter::java
