#include "Ui/Views/ColEditorView.hpp"
#include "Core/Fs.hpp"
#include "Platform/AndroidBridge.hpp"
#include "lazuli/Notifications.hpp"
#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <mutex>
namespace emerald::ui {
namespace {
std::optional<ColEditorView::PendingPick> g_pick;
std::mutex g_pick_mutex;
std::string text(const UiServices &services, const std::string &key,
                 const std::string &fallback) {
  return services.i18n != nullptr ? services.i18n->translate(key, fallback)
                                  : fallback;
}

std::string lower(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return value;
}

std::string file_name(const std::string &path) {
  const std::size_t slash = path.find_last_of("/\\");
  return slash == std::string::npos ? path : path.substr(slash + 1);
}

void replace_all(std::string &value, std::string_view needle,
                 std::string_view replacement) {
  if (needle.empty()) {
    return;
  }
  std::size_t position = 0;
  while ((position = value.find(needle, position)) != std::string::npos) {
    value.replace(position, needle.size(), replacement);
    position += replacement.size();
  }
}

std::string count_label(const UiServices &services, const std::string &key,
                        const std::string &fallback, std::size_t count) {
  std::string label = text(services, key, fallback);
  const std::string value = std::to_string(count);
  const std::size_t position = label.find("{{count}}");
  if (position != std::string::npos) {
    label.replace(position, 9, value);
  }
  return label;
}

std::string argb_hex(std::uint32_t value) {
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "%08X",
                static_cast<unsigned int>(value));
  return std::string(buffer);
}

std::optional<std::uint32_t> parse_argb(const std::string &value) {
  std::string cleaned;
  for (const char character : value) {
    if (std::isxdigit(static_cast<unsigned char>(character)) != 0) {
      cleaned.push_back(character);
    }
  }
  if (cleaned.empty() || cleaned.size() > 8) {
    return std::nullopt;
  }
  char *end = nullptr;
  const unsigned long long parsed = std::strtoull(cleaned.c_str(), &end, 16);
  if (end == cleaned.c_str() || *end != '\0') {
    return std::nullopt;
  }
  return static_cast<std::uint32_t>(parsed);
}

std::string read_input(UiServices &services, const std::string &fallback) {
  return services.read_text_input ? services.read_text_input() : fallback;
}

std::uint16_t read_u16_be(const std::vector<std::uint8_t> &bytes,
                          std::size_t offset) {
  return static_cast<std::uint16_t>(
      (static_cast<std::uint16_t>(bytes[offset]) << 8U) |
      static_cast<std::uint16_t>(bytes[offset + 1]));
}

std::uint32_t read_u32_be(const std::vector<std::uint8_t> &bytes,
                          std::size_t offset) {
  return (static_cast<std::uint32_t>(bytes[offset]) << 24U) |
         (static_cast<std::uint32_t>(bytes[offset + 1]) << 16U) |
         (static_cast<std::uint32_t>(bytes[offset + 2]) << 8U) |
         static_cast<std::uint32_t>(bytes[offset + 3]);
}

std::int32_t read_i32_be(const std::vector<std::uint8_t> &bytes,
                         std::size_t offset) {
  return static_cast<std::int32_t>(read_u32_be(bytes, offset));
}

void append_u16_be(std::vector<std::uint8_t> &bytes, std::uint16_t value) {
  bytes.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

void append_u32_be(std::vector<std::uint8_t> &bytes, std::uint32_t value) {
  bytes.push_back(static_cast<std::uint8_t>((value >> 24U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>((value >> 16U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

void append_name(std::vector<std::uint8_t> &bytes, const std::string &name) {
  const std::size_t length = std::min<std::size_t>(name.size(), 0xFFFFU);
  append_u16_be(bytes, static_cast<std::uint16_t>(length));
  bytes.insert(bytes.end(), name.begin(),
               name.begin() + static_cast<std::ptrdiff_t>(length));
}

std::optional<ColEditorView::ColFile>
parse_col(const std::vector<std::uint8_t> &bytes) {
  if (bytes.size() < 8) {
    return std::nullopt;
  }
  std::size_t offset = 0;
  ColEditorView::ColFile file;
  file.version = read_i32_be(bytes, offset);
  offset += 4;
  const std::int32_t color_count = read_i32_be(bytes, offset);
  offset += 4;
  if (color_count < 0) {
    return std::nullopt;
  }
  file.colors.reserve(static_cast<std::size_t>(color_count));
  for (std::int32_t index = 0; index < color_count; ++index) {
    if (offset + 2 > bytes.size()) {
      return std::nullopt;
    }
    const std::uint16_t name_length = read_u16_be(bytes, offset);
    offset += 2;
    if (name_length > bytes.size() - offset ||
        bytes.size() - offset - name_length < 4) {
      return std::nullopt;
    }
    std::string name(reinterpret_cast<const char *>(bytes.data() + offset),
                     name_length);
    offset += name_length;
    const std::uint32_t color = read_u32_be(bytes, offset);
    offset += 4;
    file.colors.push_back(
        ColEditorView::ColorEntry{std::move(name), color});
  }
  if (file.version > 0 && offset < bytes.size()) {
    if (offset + 4 > bytes.size()) {
      return std::nullopt;
    }
    const std::int32_t world_count = read_i32_be(bytes, offset);
    offset += 4;
    if (world_count < 0) {
      return std::nullopt;
    }
    file.world_colors.reserve(static_cast<std::size_t>(world_count));
    for (std::int32_t index = 0; index < world_count; ++index) {
      if (offset + 2 > bytes.size()) {
        return std::nullopt;
      }
      const std::uint16_t name_length = read_u16_be(bytes, offset);
      offset += 2;
      if (name_length > bytes.size() - offset ||
          bytes.size() - offset - name_length < 12) {
        return std::nullopt;
      }
      std::string name(reinterpret_cast<const char *>(bytes.data() + offset),
                       name_length);
      offset += name_length;
      const std::uint32_t water = read_u32_be(bytes, offset);
      offset += 4;
      const std::uint32_t underwater = read_u32_be(bytes, offset);
      offset += 4;
      const std::uint32_t fog = read_u32_be(bytes, offset);
      offset += 4;
      file.world_colors.push_back(ColEditorView::WorldColorEntry{
          std::move(name), water, underwater, fog});
    }
  }
  return file;
}

std::vector<std::uint8_t>
serialize_col(const ColEditorView::ColFile &file) {
  std::vector<std::uint8_t> bytes;
  append_u32_be(bytes, static_cast<std::uint32_t>(file.version));
  append_u32_be(bytes, static_cast<std::uint32_t>(file.colors.size()));
  for (const ColEditorView::ColorEntry &color : file.colors) {
    append_name(bytes, color.name);
    append_u32_be(bytes, color.color);
  }
  if (file.version > 0) {
    append_u32_be(bytes, static_cast<std::uint32_t>(file.world_colors.size()));
    for (const ColEditorView::WorldColorEntry &color : file.world_colors) {
      append_name(bytes, color.name);
      append_u32_be(bytes, color.water_color);
      append_u32_be(bytes, color.underwater_color);
      append_u32_be(bytes, color.fog_color);
    }
  }
  return bytes;
}

void SDLCALL pick_callback(void *userdata, const char *const *filelist, int) {
  const auto kind = static_cast<ColEditorView::PendingPick::Kind>(
      reinterpret_cast<std::intptr_t>(userdata));
  if (filelist == nullptr || filelist[0] == nullptr) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_pick_mutex);
  g_pick = ColEditorView::PendingPick{kind, std::string(filelist[0])};
}

SDL_Window *active_window() {
  int count = 0;
  SDL_Window **windows = SDL_GetWindows(&count);
  SDL_Window *window = count > 0 ? windows[0] : nullptr;
  SDL_free(windows);
  return window;
}
}

void ColEditorView::notify(UiServices &services, const std::string &key,
                           const std::string &fallback, ToastVariant variant) {
  if (services.notify) {
    services.notify(text(services, "colEditor.title", "COL Editor"),
                    text(services, key, fallback), variant, "");
  }
}

void ColEditorView::notify_named(UiServices &services, const std::string &key,
                                 const std::string &fallback,
                                 const std::string &name, ToastVariant variant) {
  std::string message = text(services, key, fallback);
  replace_all(message, "{{name}}", name);
  if (services.notify) {
    services.notify(text(services, "colEditor.title", "COL Editor"), message,
                    variant, "");
  }
}

bool ColEditorView::consume_file_picks(UiServices &services) {
  std::optional<PendingPick> pick;
  {
    std::lock_guard<std::mutex> lock(g_pick_mutex);
    pick = std::move(g_pick);
    g_pick.reset();
  }
  if (!pick.has_value() || pick->path.empty()) {
    return false;
  }
  switch (pick->kind) {
  case PendingPick::Kind::OpenCol:
    return load_col(pick->path, services);
  case PendingPick::Kind::SaveCol:
    return save_col(pick->path, services);
  }
  return false;
}

bool ColEditorView::load_col(const std::filesystem::path &path,
                             UiServices &services) {
  const auto bytes = platform::read_uri_bytes(path.string());
  if (!bytes.has_value()) {
    notify(services, "colEditor.failedToParse", "Failed to parse COL",
           ToastVariant::Error);
    return true;
  }
  const std::optional<ColFile> parsed = parse_col(*bytes);
  if (!parsed.has_value()) {
    notify(services, "colEditor.failedToParse", "Failed to parse COL",
           ToastVariant::Error);
    return true;
  }
  col_ = parsed;
  opened_path_ = path.string();
  search_.clear();
  active_tab_ = "colors";
  notify_named(services, "colEditor.loaded", "Loaded {{name}}",
               file_name(opened_path_), ToastVariant::Update);
  return true;
}

bool ColEditorView::save_col(const std::filesystem::path &path,
                             UiServices &services) {
  if (!col_.has_value()) {
    return true;
  }
  const std::vector<std::uint8_t> bytes = serialize_col(*col_);
  const std::string payload(bytes.begin(), bytes.end());
  if (!core::write_file(path, payload)) {
    notify(services, "colEditor.failedToSave", "Failed to save COL",
           ToastVariant::Error);
    return true;
  }
  opened_path_ = path.string();
  notify(services, "colEditor.savedSuccessfully", "COL Saved Successfully", ToastVariant::Update);
  return true;
}

void ColEditorView::open_col_dialog() {
  SDL_DialogFileFilter filters[] = {{"COL file", "col"}, {"All files", "*"}};
  SDL_ShowOpenFileDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::OpenCol)),
      active_window(), filters, 2, nullptr, false);
}

void ColEditorView::save_col_dialog() {
  SDL_DialogFileFilter filters[] = {{"COL file", "col"}};
  const std::string name =
      opened_path_.empty()
          ? std::string("colours.col")
          : std::filesystem::path(opened_path_).filename().string();
  SDL_ShowSaveFileDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::SaveCol)),
      active_window(), filters, 1, name.c_str());
}

Json ColEditorView::data(const UiServices &services) const {
  Json data = Json::object();
  const bool has_col = col_.has_value();
  data["title"] = text(services, "colEditor.title", "COL Editor");
  data["hasCol"] = has_col;
  data["noCol"] = !has_col;
  data["openedName"] =
      opened_path_.empty() ? text(services, "colEditor.unsaved", "Unsaved COL")
                           : file_name(opened_path_);
  data["versionLabel"] =
      has_col ? text(services, "colEditor.version", "Version:") + " " +
                    std::to_string(col_->version)
              : std::string();
  data["openLabel"] = text(services, "colEditor.openCol", "Open COL");
  data["saveLabel"] = text(services, "colEditor.saveCol", "Save COL");
  data["saveClass"] =
      has_col ? "col-toolbar-btn" : "col-toolbar-btn col-toolbar-btn-disabled";
  data["openToBegin"] = text(services, "colEditor.openToBegin",
                             "Open a COL file to begin editing");
  data["backLabel"] = text(services, "colEditor.back", "Back");
  const bool active_colors = active_tab_ != "world";
  const bool world_disabled = !has_col || col_->version <= 0;
  data["activeColors"] = active_colors;
  data["activeWorldColors"] = !active_colors;
  data["colorsTabLabel"] =
      count_label(services, "colEditor.colors", "Colors ({{count}})",
                  has_col ? col_->colors.size() : 0);
  data["worldColorsTabLabel"] =
      count_label(services, "colEditor.worldColors", "World Colors ({{count}})",
                  has_col ? col_->world_colors.size() : 0);
  data["colorsTabClass"] =
      active_colors ? "col-tab-active" : "";
  data["worldTabClass"] =
      world_disabled
          ? "col-tab-disabled"
          : (active_colors ? "" : "col-tab-active");

  data["search"] = search_;
  data["hasSearch"] = !search_.empty();
  data["searchLabel"] =
      text(services, "colEditor.searchColors", "Search colors...");
  data["addLabel"] = active_colors
                         ? text(services, "colEditor.addColor", "Add Color")
                         : text(services, "colEditor.addWorldColor",
                                "Add World Color");
  data["addAction"] = active_colors ? "col.add" : "col.add.world";
  data["nameLabel"] = text(services, "colEditor.name", "Name");
  data["colorLabel"] = text(services, "colEditor.color", "Color (ARGB)");
  data["waterLabel"] = text(services, "colEditor.water", "Water (ARGB)");
  data["underwaterLabel"] =
      text(services, "colEditor.underwater", "Underwater (ARGB)");
  data["fogLabel"] = text(services, "colEditor.fog", "Fog (ARGB)");
  data["removeLabel"] = text(services, "colEditor.remove", "Remove");
  const std::string needle = lower(search_);
  Json colors = Json::array();
  if (col_.has_value()) {
    for (std::size_t index = 0; index < col_->colors.size(); ++index) {
      const ColorEntry &color = col_->colors[index];
      if (!needle.empty() && lower(color.name).find(needle) == std::string::npos) {
        continue;
      }
      Json entry = Json::object();
      entry["name"] = color.name;
      entry["hex"] = argb_hex(color.color);
      entry["nameAction"] = "col.color.name:" + std::to_string(index);
      entry["colorAction"] = "col.color.value:" + std::to_string(index);
      entry["deleteAction"] = "col.color.delete:" + std::to_string(index);
      colors.push_back(std::move(entry));
    }
  }
  data["noColors"] = colors.empty();
  data["hasColors"] = !colors.empty();
  data["colors"] = std::move(colors);
  data["colorsEmptyLabel"] =
      (col_.has_value() && col_->colors.empty())
          ? text(services, "colEditor.noColors",
                 "No colors yet. Click Add Color to begin.")
          : text(services, "colEditor.noMatchingColors", "No matching colors");
  Json world_colors = Json::array();
  if (col_.has_value()) {
    for (std::size_t index = 0; index < col_->world_colors.size(); ++index) {
      const WorldColorEntry &color = col_->world_colors[index];
      if (!needle.empty() && lower(color.name).find(needle) == std::string::npos) {
        continue;
      }
      Json entry = Json::object();
      entry["name"] = color.name;
      entry["waterHex"] = argb_hex(color.water_color);
      entry["underwaterHex"] = argb_hex(color.underwater_color);
      entry["fogHex"] = argb_hex(color.fog_color);
      entry["nameAction"] = "col.world.name:" + std::to_string(index);
      entry["waterAction"] = "col.world.water:" + std::to_string(index);
      entry["underwaterAction"] =
          "col.world.underwater:" + std::to_string(index);
      entry["fogAction"] = "col.world.fog:" + std::to_string(index);
      entry["deleteAction"] = "col.world.delete:" + std::to_string(index);
      world_colors.push_back(std::move(entry));
    }
  }
  data["noWorldColors"] = world_colors.empty();
  data["hasWorldColors"] = !world_colors.empty();
  data["worldColors"] = std::move(world_colors);
  data["worldEmptyLabel"] =
      (col_.has_value() && col_->world_colors.empty())
          ? text(services, "colEditor.noWorldColors",
                 "No world colors yet. Click Add World Color to begin.")
          : text(services, "colEditor.noMatchingWorldColors",
                 "No matching world colors");
  return data;
}

bool ColEditorView::action(std::string_view name, UiServices &services) {
  const std::string action_name(name);
  const std::size_t colon = action_name.find(':');
  const std::string verb =
      colon == std::string::npos ? action_name : action_name.substr(0, colon);
  const std::string argument =
      colon == std::string::npos ? std::string() : action_name.substr(colon + 1);
  if (verb == "col.back") {
    if (services.navigate) {
      services.navigate("devtools");
    }
    return true;
  }
  if (verb == "col.open") {
    open_col_dialog();
    return true;
  }
  if (verb == "col.save") {
    if (!col_.has_value()) {
      return true;
    }
    if (opened_path_.empty()) {
      save_col_dialog();
    } else {
      save_col(opened_path_, services);
    }
    return true;
  }
  if (verb == "col.tab") {
    if (argument == "world") {
      if (col_.has_value() && col_->version > 0) {
        active_tab_ = "world";
      }
    } else {
      active_tab_ = "colors";
    }
    return true;
  }
  if (verb == "col.search") {
    search_ = read_input(services, search_);
    return true;
  }
  if (verb == "col.search.clear") {
    search_.clear();
    return true;
  }
  if (verb == "col.add") {
    if (col_.has_value()) {
      col_->colors.insert(col_->colors.begin(),
                          ColorEntry{"NewColor", 0xFFFFFFFFU});
      notify(services, "colEditor.colorAdded", "Color Added", ToastVariant::Update);
    }
    return true;
  }
  if (verb == "col.add.world") {
    if (col_.has_value() && col_->version > 0) {
      col_->world_colors.insert(
          col_->world_colors.begin(),
          WorldColorEntry{"NewWorldColor", 0xFFFFFFFFU, 0xFFFFFFFFU,
                          0xFFFFFFFFU});
      notify(services, "colEditor.worldColorAdded", "World Color Added", ToastVariant::Update);
    }
    return true;
  }

  const std::size_t index =
      static_cast<std::size_t>(std::atoi(argument.c_str()));
  if (verb == "col.color.name") {
    if (col_.has_value() && index < col_->colors.size()) {
      col_->colors[index].name = read_input(services, col_->colors[index].name);
    }
    return true;
  }
  if (verb == "col.color.value") {
    if (col_.has_value() && index < col_->colors.size()) {
      const std::optional<std::uint32_t> parsed =
          parse_argb(read_input(services, argb_hex(col_->colors[index].color)));
      if (parsed.has_value()) {
        col_->colors[index].color = *parsed;
      }
    }
    return true;
  }
  if (verb == "col.color.delete") {
    if (col_.has_value() && index < col_->colors.size()) {
      col_->colors.erase(col_->colors.begin() +
                         static_cast<std::ptrdiff_t>(index));
    }
    return true;
  }
  if (verb == "col.world.name") {
    if (col_.has_value() && index < col_->world_colors.size()) {
      col_->world_colors[index].name =
          read_input(services, col_->world_colors[index].name);
    }
    return true;
  }
  if (verb == "col.world.water") {
    if (col_.has_value() && index < col_->world_colors.size()) {
      const std::optional<std::uint32_t> parsed = parse_argb(
          read_input(services, argb_hex(col_->world_colors[index].water_color)));
      if (parsed.has_value()) {
        col_->world_colors[index].water_color = *parsed;
      }
    }
    return true;
  }
  if (verb == "col.world.underwater") {
    if (col_.has_value() && index < col_->world_colors.size()) {
      const std::optional<std::uint32_t> parsed = parse_argb(read_input(
          services, argb_hex(col_->world_colors[index].underwater_color)));
      if (parsed.has_value()) {
        col_->world_colors[index].underwater_color = *parsed;
      }
    }
    return true;
  }
  if (verb == "col.world.fog") {
    if (col_.has_value() && index < col_->world_colors.size()) {
      const std::optional<std::uint32_t> parsed = parse_argb(
          read_input(services, argb_hex(col_->world_colors[index].fog_color)));
      if (parsed.has_value()) {
        col_->world_colors[index].fog_color = *parsed;
      }
    }
    return true;
  }
  if (verb == "col.world.delete") {
    if (col_.has_value() && index < col_->world_colors.size()) {
      col_->world_colors.erase(col_->world_colors.begin() +
                               static_cast<std::ptrdiff_t>(index));
    }
    return true;
  }
  return false;
}

bool ColEditorView::on_escape(UiServices &services) {
  if (services.navigate) {
    services.navigate("devtools");
  }
  return true;
}
}
