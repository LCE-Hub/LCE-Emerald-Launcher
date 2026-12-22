#include "Config/ConfigStore.hpp"
#include "Core/Fs.hpp"
#include "Core/Log.hpp"
#include "Core/Paths.hpp"
#include <filesystem>
namespace emerald::config {
namespace {
std::filesystem::path legacy_username_path() {
  return core::app_data_dir() / "emerald_legacy_config.txt";
}

Json merge_known_fields(const Json &document, const AppConfig &config) {
  Json merged = document.is_object() ? document : Json::object();
  Json known = to_json(config);
  for (auto &[key, value] : known.items()) {
    merged[key] = value;
  }
  return merged;
}

template <typename T, typename Key>
void merge_array(std::optional<std::vector<T>> &target,
                 const std::optional<std::vector<T>> &source, Key key) {
  if (!source.has_value() || source->empty()) {
    return;
  }
  if (!target.has_value()) {
    target = source;
    return;
  }
  for (const T &item : *source) {
    const auto k = key(item);
    bool found = false;
    for (const T &existing : *target) {
      if (key(existing) == k) {
        found = true;
        break;
      }
    }
    if (!found) {
      target->push_back(item);
    }
  }
}

void merge_missing(AppConfig &target, const AppConfig &source) {
  if (target.username == "Player" && source.username != "Player" &&
      !source.username.empty()) {
    target.username = source.username;
  }
  if (!target.linux_runner.has_value()) target.linux_runner = source.linux_runner;
  if (!target.skin_base64.has_value()) target.skin_base64 = source.skin_base64;
  merge_array(target.skin_library, source.skin_library,
              [](const SkinLibraryItem &item) {
                return item.id.empty() ? item.name + "\n" + item.skin_base64
                                       : item.id;
              });
  if (!target.theme_style_id.has_value()) target.theme_style_id = source.theme_style_id;
  if (!target.theme_palette_id.has_value()) target.theme_palette_id = source.theme_palette_id;
  if (!target.apple_silicon_performance_boost.has_value())
    target.apple_silicon_performance_boost = source.apple_silicon_performance_boost;
  merge_array(target.custom_editions, source.custom_editions,
              [](const CustomEdition &item) {
                return item.id.empty() ? item.name + "\n" + item.url : item.id;
              });
  if (!target.customizations.has_value()) target.customizations = source.customizations;
  if (!target.custom_paths.has_value()) target.custom_paths = source.custom_paths;
  if (!target.channel_selections.has_value()) target.channel_selections = source.channel_selections;
  if (!target.profile.has_value()) target.profile = source.profile;
  if (!target.animations_enabled.has_value()) target.animations_enabled = source.animations_enabled;
  if (!target.vfx_enabled.has_value()) target.vfx_enabled = source.vfx_enabled;
  if (!target.rpc_enabled.has_value()) target.rpc_enabled = source.rpc_enabled;
  if (!target.start_fullscreen.has_value()) target.start_fullscreen = source.start_fullscreen;
  if (!target.bedrock_enabled.has_value()) target.bedrock_enabled = source.bedrock_enabled;
  if (!target.music_vol.has_value()) target.music_vol = source.music_vol;
  if (!target.sfx_vol.has_value()) target.sfx_vol = source.sfx_vol;
  if (!target.legacy_mode.has_value()) target.legacy_mode = source.legacy_mode;
  if (!target.skip_intro.has_value()) target.skip_intro = source.skip_intro;
  if (!target.mangohud_enabled.has_value()) target.mangohud_enabled = source.mangohud_enabled;
  merge_array(target.saved_servers, source.saved_servers,
              [](const McServer &item) {
                return item.name + "\n" + item.ip + "\n" +
                       std::to_string(item.port);
              });
  merge_array(target.extra_launch_args, source.extra_launch_args,
              [](const std::string &item) { return item; });
  if (!target.launch_prefix.has_value()) target.launch_prefix = source.launch_prefix;
  if (!target.launch_env_vars.has_value()) target.launch_env_vars = source.launch_env_vars;
  if (!target.instance_launch_args.has_value()) target.instance_launch_args = source.instance_launch_args;
  if (!target.android_runner.has_value()) target.android_runner = source.android_runner;
  if (!target.android_audio_backend.has_value()) target.android_audio_backend = source.android_audio_backend;
  if (!target.goldmapper_enabled.has_value()) target.goldmapper_enabled = source.goldmapper_enabled;
  merge_array(target.goldmapper_mappings, source.goldmapper_mappings,
              [](const GoldMapperMapping &item) {
                return item.from + "\n" + item.to;
              });
  if (!target.http_proxy.has_value()) target.http_proxy = source.http_proxy;
  merge_array(target.custom_capes, source.custom_capes,
              [](const SavedCape &item) {
                return item.id.empty() ? item.name + "\n" + item.url : item.id;
              });
  merge_array(target.custom_skins, source.custom_skins,
              [](const SavedSkin &item) {
                return item.id.empty() ? item.name + "\n" + item.url : item.id;
              });
  if (!target.skin_slim.has_value()) target.skin_slim = source.skin_slim;
  if (!target.skin_source.has_value()) target.skin_source = source.skin_source;
  if (!target.cape_base64.has_value()) target.cape_base64 = source.cape_base64;
  if (!target.cape_source.has_value()) target.cape_source = source.cape_source;
  if (!target.language.has_value()) target.language = source.language;
  if (!target.setup_completed.has_value()) target.setup_completed = source.setup_completed;
  if (!target.layout.has_value()) target.layout = source.layout;
  if (!target.daytime.has_value()) target.daytime = source.daytime;
  if (!target.keep_open.has_value()) target.keep_open = source.keep_open;
  if (!target.tray_icon.has_value()) target.tray_icon = source.tray_icon;
  if (!target.show_layers.has_value()) target.show_layers = source.show_layers;
  if (!target.macos_runtime_installed.has_value())
    target.macos_runtime_installed = source.macos_runtime_installed;
  if (!target.lceonline_token.has_value()) target.lceonline_token = source.lceonline_token;
  if (!target.lceonline_username.has_value()) target.lceonline_username = source.lceonline_username;
  if (!target.lceonline_display_name.has_value())
    target.lceonline_display_name = source.lceonline_display_name;
}

std::optional<Json> read_json_object(const std::filesystem::path &path) {
  auto contents = core::read_file(path);
  if (!contents.has_value()) {
    return std::nullopt;
  }
  Json parsed = Json::parse(*contents, nullptr, false);
  if (parsed.is_discarded() || !parsed.is_object()) {
    return std::nullopt;
  }
  return parsed;
}

std::optional<std::string> data_url_base64(const std::string &value) {
  const std::string marker = "base64,";
  const std::size_t position = value.find(marker);
  if (value.rfind("data:", 0) != 0 || position == std::string::npos) {
    return std::nullopt;
  }
  return value.substr(position + marker.size());
}

AppConfig config_from_legacy_local_storage(const Json &storage) {
  AppConfig config;
  if (!storage.is_object()) {
    return config;
  }
  auto as_string = [&](const char *key) -> std::optional<std::string> {
    auto it = storage.find(key);
    if (it == storage.end()) return std::nullopt;
    if (it->is_string()) return it->get<std::string>();
    return std::nullopt;
  };
  auto as_bool = [&](const char *key) -> std::optional<bool> {
    auto it = storage.find(key);
    if (it == storage.end() || !it->is_boolean()) return std::nullopt;
    return it->get<bool>();
  };
  auto as_uint = [&](const char *key) -> std::optional<std::uint32_t> {
    auto it = storage.find(key);
    if (it == storage.end() || !it->is_number()) return std::nullopt;
    const double n = it->get<double>();
    if (n < 0) return std::nullopt;
    return static_cast<std::uint32_t>(n);
  };

  if (auto v = as_string("lce-username")) config.username = *v;
  if (auto v = as_string("lce-theme")) config.theme_style_id = *v;
  if (auto v = as_string("lce-layout")) config.layout = *v;
  if (auto v = as_bool("lce-vfx")) config.vfx_enabled = *v;
  if (auto v = as_bool("lce-animations")) config.animations_enabled = *v;
  if (auto v = as_bool("discord-rpc")) config.rpc_enabled = *v;
  if (auto v = as_bool("lce-fullscreen")) config.start_fullscreen = *v;
  if (auto v = as_uint("lce-music")) config.music_vol = *v;
  if (auto v = as_uint("lce-sfx")) config.sfx_vol = *v;
  if (auto v = as_bool("lce-daytime")) config.daytime = *v;
  if (auto v = as_string("lce-profile")) config.profile = *v;
  if (auto v = as_bool("lce-legacy-mode")) config.legacy_mode = *v;
  if (auto v = as_bool("lce-setup-completed")) config.setup_completed = *v;
  if (auto v = as_bool("lce-skip-intro")) config.skip_intro = *v;
  if (auto v = as_string("lce-android-runner")) config.android_runner = *v;
  if (auto v = as_string("lce-android-audio")) config.android_audio_backend = *v;
  if (auto v = as_bool("lce-goldmapper")) config.goldmapper_enabled = *v;
  if (auto v = as_string("lce-skin")) {
    if (auto b64 = data_url_base64(*v)) config.skin_base64 = *b64;
    else config.skin_source = *v;
  }
  if (auto v = as_bool("lce-skin-slim")) config.skin_slim = *v;
  if (auto v = as_string("lce-cape")) {
    if (auto b64 = data_url_base64(*v)) config.cape_base64 = *b64;
    else config.cape_source = *v;
  }
  if (storage.contains("lce-custom-skins") && storage["lce-custom-skins"].is_array()) {
    Json tmp = Json::object();
    tmp["customSkins"] = storage["lce-custom-skins"];
    config.custom_skins = from_json(tmp).custom_skins;
  }
  if (storage.contains("lce-custom-capes") && storage["lce-custom-capes"].is_array()) {
    Json tmp = Json::object();
    tmp["customCapes"] = storage["lce-custom-capes"];
    config.custom_capes = from_json(tmp).custom_capes;
  }
  if (auto v = as_bool("lce-show-layers")) config.show_layers = *v;
  if (auto v = as_bool("lce-keep-open")) config.keep_open = *v;
  if (auto v = as_bool("lce-tray-icon")) config.tray_icon = *v;
  if (auto v = as_bool("lce-macos-runtime-installed")) config.macos_runtime_installed = *v;
  if (auto v = as_string("i18nextLng")) config.language = *v;
  return config;
}
} // namespace

void ConfigStore::load() {
  document_ = Json::object();
  const std::filesystem::path path = core::config_file_path();
  const std::filesystem::path state_path = core::state_file_path();
  const std::optional<Json> state_json = read_json_object(state_path);
  auto merge_state = [&](AppConfig &target) {
    if (!state_json.has_value()) {
      return;
    }
    merge_missing(target, from_json(*state_json));
    const auto storage = state_json->find("legacyLocalStorage");
    if (storage != state_json->end() && storage->is_object()) {
      merge_missing(target, config_from_legacy_local_storage(*storage));
    }
  };

  if (auto contents = core::read_file(path)) {
    Json parsed = Json::parse(*contents, nullptr, false);
    if (!parsed.is_discarded() && parsed.is_object()) {
      config_ = from_json(parsed);
      merge_state(config_);
      apply_legacy_defaults(config_);
      document_ = parsed;
      return;
    }
    core::warn("config file is not valid JSON, falling back to legacy");
  }

  if (state_json.has_value()) {
    bool has_state_config = false;
    for (auto it = state_json->begin(); it != state_json->end(); ++it) {
      if (it.key() != "migration" && it.key() != "legacyLocalStorage") {
        has_state_config = true;
        break;
      }
    }
    const bool has_legacy_storage =
        state_json->contains("legacyLocalStorage") &&
        (*state_json)["legacyLocalStorage"].is_object() &&
        !(*state_json)["legacyLocalStorage"].empty();
    if (has_state_config || has_legacy_storage) {
      config_ = AppConfig{};
      merge_state(config_);
      apply_legacy_defaults(config_);
      document_ = *state_json;
      return;
    }
  }

  config_ = AppConfig{};
  if (auto legacy = core::read_file(legacy_username_path())) {
    std::string username = *legacy;
    while (!username.empty() &&
           (username.back() == '\n' || username.back() == '\r')) {
      username.pop_back();
    }
    if (!username.empty()) {
      config_.username = username;
    }
  }

  apply_legacy_defaults(config_);
}

bool ConfigStore::save() const {
  const Json merged = merge_known_fields(document_, config_);
  return core::write_file_atomic(core::config_file_path(), merged.dump());
}

std::string ConfigStore::export_pretty() const {
  return to_json(config_).dump(2);
}

bool ConfigStore::import_from_string(std::string_view contents,
                                     std::string &error) {
  Json parsed = Json::parse(contents, nullptr, false);
  if (parsed.is_discarded() || !parsed.is_object()) {
    error = "settings file is not a valid JSON object";
    return false;
  }

  config_ = from_json(parsed);
  apply_legacy_defaults(config_);
  document_ = parsed;
  save();
  return true;
}
} // namespace emerald::config
