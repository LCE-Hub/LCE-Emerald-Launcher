#include "Ui/Views/PckEditorView.hpp"
#include "Core/Fs.hpp"
#include "Core/Log.hpp"
#include "Platform/AndroidBridge.hpp"
#include "Skins/SkinAssets.hpp"
#include "lazuli/Notifications.hpp"
#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <mutex>
namespace emerald::ui {
namespace {
std::optional<PckEditorView::PendingPick> g_pick;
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

std::string asset_type_name(formats::PckAssetType type) {
  switch (type) {
  case formats::PckAssetType::Skin: return "SKIN";
  case formats::PckAssetType::Cape: return "CAPE";
  case formats::PckAssetType::Texture: return "TEXTURE";
  case formats::PckAssetType::UiData: return "UI_DATA";
  case formats::PckAssetType::Info: return "INFO";
  case formats::PckAssetType::TexturePackInfo: return "TEXTURE_PACK_INFO";
  case formats::PckAssetType::Localisation: return "LOCALISATION";
  case formats::PckAssetType::GameRules: return "GAME_RULES";
  case formats::PckAssetType::AudioData: return "AUDIO_DATA";
  case formats::PckAssetType::ColourTable: return "COLOUR_TABLE";
  case formats::PckAssetType::GameRulesHeader: return "GAME_RULES_HEADER";
  case formats::PckAssetType::SkinData: return "SKIN_DATA";
  case formats::PckAssetType::Models: return "MODELS";
  case formats::PckAssetType::Behaviours: return "BEHAVIOURS";
  case formats::PckAssetType::Materials: return "MATERIALS";
  }
  return "INFO";
}

std::string asset_type_color(formats::PckAssetType type) {
  switch (type) {
  case formats::PckAssetType::Skin:
  case formats::PckAssetType::SkinData:
    return "#ffff55";
  case formats::PckAssetType::Cape:
    return "#d966ff";
  case formats::PckAssetType::Texture:
    return "#55ffff";
  case formats::PckAssetType::AudioData:
    return "#55ff55";
  case formats::PckAssetType::UiData:
    return "#ffaa00";
  case formats::PckAssetType::Localisation:
    return "#ff55ff";
  case formats::PckAssetType::Models:
    return "#7799ff";
  default:
    return "#cccccc";
  }
}

std::string file_name(const std::string &path) {
  const std::size_t slash = path.find_last_of("/\\");
  return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string format_size(std::uint32_t bytes) {
  if (bytes < 1024U) {
    return std::to_string(bytes) + " B";
  }
  const double kb = static_cast<double>(bytes) / 1024.0;
  char buffer[32];
  if (kb < 10.0) {
    std::snprintf(buffer, sizeof(buffer), "%.1f KiB", kb);
  } else {
    std::snprintf(buffer, sizeof(buffer), "%.0f KiB", kb);
  }
  return std::string(buffer);
}

bool is_png_bytes(const std::vector<std::uint8_t> &bytes) {
  static constexpr std::uint8_t kPngMagic[8] = {0x89, 0x50, 0x4E, 0x47,
                                                0x0D, 0x0A, 0x1A, 0x0A};
  if (bytes.size() < sizeof(kPngMagic)) {
    return false;
  }
  for (std::size_t i = 0; i < sizeof(kPngMagic); ++i) {
    if (bytes[i] != kPngMagic[i]) {
      return false;
    }
  }
  return true;
}

std::string data_url_png(const std::vector<std::uint8_t> &bytes) {
  if (bytes.empty()) {
    return {};
  }
  const std::optional<std::string> encoded = skins::base64_encode(bytes.data(), bytes.size());
  if (!encoded.has_value()) {
    return {};
  }
  return "data:image/png;base64," + *encoded;
}

bool is_preview_type(formats::PckAssetType type) {
  return type == formats::PckAssetType::Skin || type == formats::PckAssetType::Cape ||
         type == formats::PckAssetType::Texture || type == formats::PckAssetType::SkinData;
}

struct AnimFlagDef {
  const char *label;
  std::uint32_t flag;
};

constexpr AnimFlagDef kAnimFlags[32] = {
    {"01: Static arms", 0x1U},
    {"01: Zombie arms", 0x2U},
    {"01: Static legs", 0x4U},
    {"01: Idle sitting animation", 0x8U}, //neo: thanks MayNL for the actual name of it!
    {"02: Override Custom Skin Animation", 0x10U},
    {"02: Synced legs", 0x20U},
    {"02: Synced arms", 0x40U},
    {"02: Statue of Lib", 0x80U},
    {"03: No Armor", 0x100U},
    {"03: No Bobbing", 0x200U},
    {"03: No Head", 0x400U},
    {"03: No R. Arm", 0x800U},
    {"04: No L. Arm", 0x1000U},
    {"04: No Body", 0x2000U},
    {"04: No R. Leg", 0x4000U},
    {"04: No L. Leg", 0x8000U},
    {"05: No Head Overlay", 0x10000U},
    {"05: Back Crouch", 0x20000U},
    {"05: Modern Skin", 0x40000U},
    {"05: Slim Skin", 0x80000U},
    {"06: No L. Sleeve", 0x100000U},
    {"06: No R. Sleeve", 0x200000U},
    {"06: No L. Pant", 0x400000U},
    {"06: No R. Pant", 0x800000U},
    {"07: No Jacket", 0x1000000U},
    {"07: Rend Head Arm", 0x2000000U},
    {"07: Rend R.Arm Arm", 0x4000000U},
    {"07: Rend L.Arm Arm", 0x8000000U},
    {"08: Rend Body Arm", 0x10000000U},
    {"08: Rend R.Leg Arm", 0x20000000U},
    {"08: Rend L.Leg Arm", 0x40000000U},
    {"08: Dinnerbone", 0x80000000U},
};

std::uint32_t parse_anim_value(const std::string &value) {
  if (value.empty()) {
    return 0U;
  }
  return static_cast<std::uint32_t>(std::strtoull(value.c_str(), nullptr, 0));
}

std::string format_anim_value(std::uint32_t value) {
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "0x%08X", value);
  return std::string(buffer);
}

void SDLCALL pick_callback(void *userdata, const char *const *filelist, int) {
  auto kind = static_cast<PckEditorView::PendingPick::Kind>(
      reinterpret_cast<std::intptr_t>(userdata));
  if (filelist == nullptr || filelist[0] == nullptr) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_pick_mutex);
  g_pick = PckEditorView::PendingPick{kind, std::string(filelist[0])};
}

SDL_Window *active_window() {
  int count = 0;
  SDL_Window **windows = SDL_GetWindows(&count);
  SDL_Window *window = count > 0 ? windows[0] : nullptr;
  SDL_free(windows);
  return window;
}
}

void PckEditorView::on_enter() {
  status_pending_ = false;
  rename_modal_ = false;
  add_property_modal_ = false;
  change_type_modal_ = false;
  add_asset_modal_ = false;
  editing_prop_index_.reset();
}

formats::PckAsset *PckEditorView::selected_asset() {
  if (!pck_.has_value()) {
    return nullptr;
  }
  for (formats::PckAsset &asset : pck_->files) {
    if (asset.id == selected_asset_id_) {
      return &asset;
    }
  }
  return nullptr;
}

const formats::PckAsset *PckEditorView::selected_asset() const {
  if (!pck_.has_value()) {
    return nullptr;
  }
  for (const formats::PckAsset &asset : pck_->files) {
    if (asset.id == selected_asset_id_) {
      return &asset;
    }
  }
  return nullptr;
}

void PckEditorView::notify(UiServices &services, const std::string &key,
                           const std::string &fallback, ToastVariant variant) {
  status_key_ = key;
  status_fallback_ = fallback;
  status_variant_ = variant;
  status_pending_ = true;
  if (services.notify) {
    services.notify(text(services, "pckEditor.title", "PCK Editor"),
                    text(services, key, fallback), variant, "");
  }
}

bool PckEditorView::consume_file_picks(UiServices &services) {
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
  case PendingPick::Kind::OpenPck:
    return load_pck(pick->path, services);
  case PendingPick::Kind::SavePck:
    return save_pck(pick->path, services);
  case PendingPick::Kind::AddAsset: {
    const auto bytes = platform::read_uri_bytes(pick->path);
    if (!bytes.has_value() || bytes->empty()) {
      notify(services, "pckEditor.failedToRead", "Failed to read file", ToastVariant::Error);
      return true;
    }
    pending_add_data_ = *bytes;
    pending_add_name_ = std::filesystem::path(pick->path).filename().string();
    add_asset_modal_ = true;
    if (services.focus_scope) {
      services.focus_scope("pck-add-modal");
    }
    return true;
  }
  case PendingPick::Kind::ReplaceAsset: {
    formats::PckAsset *asset = selected_asset();
    if (asset == nullptr) {
      return true;
    }
    const auto bytes = platform::read_uri_bytes(pick->path);
    if (!bytes.has_value() || bytes->empty()) {
      notify(services, "pckEditor.failedToRead", "Failed to read file", ToastVariant::Error);
      return true;
    }
    asset->data = *bytes;
    asset->size = static_cast<std::uint32_t>(asset->data.size());
    notify(services, "pckEditor.assetReplaced", "Asset Replaced");
    return true;
  }
  case PendingPick::Kind::ExportAsset: {
    const formats::PckAsset *asset = selected_asset();
    if (asset == nullptr) {
      return true;
    }
    std::filesystem::path out = pick->path;
    std::ofstream output(out, std::ios::binary);
    if (output.is_open()) {
      output.write(reinterpret_cast<const char *>(asset->data.data()),
                   static_cast<std::streamsize>(asset->data.size()));
      notify(services, "pckEditor.exported", "Exported: " + file_name(asset->path));
    } else {
      notify(services, "pckEditor.exportFailed", "Export failed", ToastVariant::Error);
    }
    return true;
  }
  case PendingPick::Kind::ExportAll: {
    if (!pck_.has_value()) {
      return true;
    }
    std::filesystem::path root = pick->path;
    for (const formats::PckAsset &asset : pck_->files) {
      std::filesystem::path out = root / std::filesystem::path(asset.path).relative_path();
      std::error_code ec;
      std::filesystem::create_directories(out.parent_path(), ec);
      std::ofstream output(out, std::ios::binary);
      if (output.is_open()) {
        output.write(reinterpret_cast<const char *>(asset.data.data()),
                     static_cast<std::streamsize>(asset.data.size()));
      }
    }
    notify(services, "pckEditor.allAssetsExported", "All Assets Exported");
    return true;
  }
  }
  return false;
}

bool PckEditorView::load_pck(const std::filesystem::path &path, UiServices &services) {
  const auto bytes = platform::read_uri_bytes(path.string());
  if (!bytes.has_value()) {
    notify(services, "pckEditor.failedToRead", "Failed to read file", ToastVariant::Error);
    return true;
  }
  const std::optional<formats::PckFile> parsed = formats::parse_pck(*bytes);
  if (!parsed.has_value()) {
    notify(services, "pckEditor.failedToParse", "Failed to parse PCK", ToastVariant::Error);
    return true;
  }
  pck_ = parsed;
  opened_path_ = path.string();
  selected_asset_id_ = pck_->files.empty() ? std::string() : pck_->files.front().id;
  search_.clear();
  next_id_ = static_cast<std::uint32_t>(pck_->files.size() + 1);
  return true;
}

bool PckEditorView::save_pck(const std::filesystem::path &path, UiServices &services) {
  if (!pck_.has_value()) {
    return true;
  }
  const std::vector<std::uint8_t> bytes = formats::serialize_pck(*pck_);
  std::ofstream output(path, std::ios::binary);
  if (!output.is_open()) {
    notify(services, "pckEditor.exportFailed", "Export failed", ToastVariant::Error);
    return true;
  }
  output.write(reinterpret_cast<const char *>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
  opened_path_ = path.string();
  notify(services, "pckEditor.pckSaved", "PCK Saved Successfully");
  return true;
}

void PckEditorView::open_pck_dialog() {
  SDL_DialogFileFilter filters[] = {{"PCK file", "pck"}, {"All files", "*"}};
  SDL_ShowOpenFileDialog(pick_callback,
                         reinterpret_cast<void *>(static_cast<std::intptr_t>(PendingPick::Kind::OpenPck)),
                         active_window(), filters, 2, nullptr, false);
}

void PckEditorView::save_pck_dialog() {
  SDL_DialogFileFilter filters[] = {{"PCK file", "pck"}};
  const std::string name = opened_path_.empty()
                               ? std::string("new.pck")
                               : std::filesystem::path(opened_path_).filename().string();
  SDL_ShowSaveFileDialog(pick_callback,
                         reinterpret_cast<void *>(static_cast<std::intptr_t>(PendingPick::Kind::SavePck)),
                         active_window(), filters, 1, name.c_str());
}

void PckEditorView::add_asset_dialog() {
  SDL_DialogFileFilter filters[] = {{"All files", "*"}};
  SDL_ShowOpenFileDialog(pick_callback,
                         reinterpret_cast<void *>(static_cast<std::intptr_t>(PendingPick::Kind::AddAsset)),
                         active_window(), filters, 1, nullptr, false);
}

void PckEditorView::replace_asset_dialog() {
  SDL_DialogFileFilter filters[] = {{"All files", "*"}};
  SDL_ShowOpenFileDialog(pick_callback,
                         reinterpret_cast<void *>(static_cast<std::intptr_t>(PendingPick::Kind::ReplaceAsset)),
                         active_window(), filters, 1, nullptr, false);
}

void PckEditorView::export_asset_dialog() {
  const formats::PckAsset *asset = selected_asset();
  if (asset == nullptr) {
    return;
  }
  SDL_DialogFileFilter filters[] = {{"All files", "*"}};
  const std::string name = file_name(asset->path);
  SDL_ShowSaveFileDialog(pick_callback,
                         reinterpret_cast<void *>(static_cast<std::intptr_t>(PendingPick::Kind::ExportAsset)),
                         active_window(), filters, 1, name.c_str());
}

void PckEditorView::export_all_dialog() {
  SDL_ShowOpenFolderDialog(pick_callback,
                           reinterpret_cast<void *>(static_cast<std::intptr_t>(PendingPick::Kind::ExportAll)),
                           active_window(), nullptr, false);
}

Json PckEditorView::data(const UiServices &services) const {
  Json data = Json::object();
  data["title"] = text(services, "pckEditor.title", "PCK Editor");
  data["hasPck"] = pck_.has_value();
  data["noPck"] = !pck_.has_value();
  data["hasOpenedPath"] = !opened_path_.empty();
  data["openedName"] = opened_path_.empty()
                           ? text(services, "pckEditor.unsaved", "Unsaved PCK")
                           : file_name(opened_path_);
  data["search"] = search_;
  data["hasSearch"] = !search_.empty();
  data["openLabel"] = text(services, "pckEditor.openPck", "Open PCK");
  data["newLabel"] = text(services, "pckEditor.newPck", "New PCK");
  data["saveLabel"] = text(services, "pckEditor.savePck", "Save PCK");
  data["saveAsLabel"] = text(services, "pckEditor.saveAs", "Save As");
  data["exportAllLabel"] = text(services, "pckEditor.exportAll", "Export All");
  data["addAssetLabel"] = text(services, "pckEditor.addAsset", "Add Asset");
  data["searchLabel"] = text(services, "pckEditor.searchAssets", "Search assets...");
  data["searchHint"] = text(services, "pckEditor.filter", "Filter:");
  data["openToBegin"] = text(services, "pckEditor.openToBegin", "Open a PCK file to begin editing");
  data["selectAssetLabel"] = text(services, "pckEditor.selectAsset", "Select an asset to view details");
  data["metadataLabel"] = text(services, "pckEditor.metadataProperties", "Metadata Properties");
  data["addPropertyLabel"] = text(services, "pckEditor.addProperty", "+ Add Property");
  data["noPropertiesLabel"] = text(services, "pckEditor.noMetadataProperties", "No metadata properties");
  data["removeLabel"] = text(services, "pckEditor.remove", "Remove");
  data["exportLabel"] = text(services, "pckEditor.export", "Export");
  data["replaceLabel"] = text(services, "pckEditor.replace", "Replace");
  data["deleteLabel"] = text(services, "pckEditor.deleteAsset", "Delete This Asset");
  data["deleteShortLabel"] = text(services, "pckEditor.delete", "Delete");
  data["renameLabel"] = text(services, "pckEditor.renameAsset", "Rename Asset (Path)");
  data["renameTitle"] = text(services, "pckEditor.renameTitle", "Rename Asset");
  data["renameActionLabel"] = text(services, "pckEditor.rename", "Rename");
  data["cancelLabel"] = text(services, "common.cancel", "Cancel");
  data["pathLabel"] = text(services, "pckEditor.newAssetPath", "New Asset Path");
  data["typeLabel"] = text(services, "pckEditor.selectAssetType", "Select Asset Type");
  data["versionLabel"] = text(services, "pckEditor.version", "Version:");
  data["endiannessLabel"] = text(services, "pckEditor.endianness", "Endianness:");
  data["xmlLabel"] = text(services, "pckEditor.xmlSupport", "XML Support:");
  data["assetsLabel"] = text(services, "pckEditor.assetsCount", "Assets:");
  data["changeLabel"] = text(services, "pckEditor.change", "Change");
  data["upLabel"] = "Up";
  data["downLabel"] = "Down";
  data["editLabel"] = text(services, "modelEditor.edit", "Edit");
  data["enabledLabel"] = text(services, "common.enabled", "Enabled");
  data["disabledLabel"] = text(services, "common.disabled", "Disabled");
  data["backLabel"] = text(services, "common.back", "Back");
  data["previewUnavailableLabel"] = text(services, "pckEditor.noPreview", "Preview unavailable");
  data["propModalTitle"] = editing_prop_index_.has_value()
                               ? text(services, "pckEditor.editProperty", "Edit Property")
                               : text(services, "pckEditor.addPropertyTitle", "Add Property");

  const bool has_pck_files = pck_.has_value() && !pck_->files.empty();
  data["exportAllClass"] = has_pck_files ? "pck-toolbar-btn" : "pck-toolbar-btn pck-toolbar-btn-disabled";
  data["saveClass"] = pck_.has_value() ? "pck-toolbar-btn" : "pck-toolbar-btn pck-toolbar-btn-disabled";
  data["assetCount"] = pck_.has_value() ? std::to_string(pck_->files.size()) : "0";
  if (pck_.has_value()) {
    data["version"] = std::to_string(pck_->version);
    data["endianness"] = pck_->endianness;
    data["xmlSupport"] = pck_->xml_support ? text(services, "common.enabled", "Enabled")
                                           : text(services, "common.disabled", "Disabled");
    data["xmlOn"] = pck_->xml_support;
  } else {
    data["version"] = "";
    data["endianness"] = "";
    data["xmlSupport"] = "";
    data["xmlOn"] = false;
  }
  data["renameModal"] = rename_modal_;
  data["addPropertyModal"] = add_property_modal_;
  data["changeTypeModal"] = change_type_modal_;
  data["addAssetModal"] = add_asset_modal_;
  data["renameValue"] = rename_value_;
  data["propertyKey"] = property_key_;
  data["propertyValue"] = property_value_;
  data["pendingAddName"] = pending_add_name_;
  const bool is_anim_prop = property_key_ == "ANIM";
  data["isAnimProp"] = is_anim_prop;
  data["propModalWidth"] = is_anim_prop ? "640px" : "520px";
  data["propModalBodyWidth"] = is_anim_prop ? "580px" : "460px";
  Json anim_rows = Json::array();
  if (is_anim_prop) {
    const std::uint32_t anim_val = parse_anim_value(property_value_);
    for (std::size_t row_idx = 0; row_idx < 16; ++row_idx) {
      Json row = Json::object();
      for (std::size_t col_idx = 0; col_idx < 2; ++col_idx) {
        const std::size_t idx = row_idx * 2 + col_idx;
        const bool checked = (anim_val & kAnimFlags[idx].flag) != 0U;
        Json cell = Json::object();
        cell["label"] = kAnimFlags[idx].label;
        cell["checked"] = checked;
        cell["labelClass"] =
            checked ? "pck-anim-label pck-anim-label-active" : "pck-anim-label";
        cell["action"] = "pck.prop.anim.toggle:" + std::to_string(idx);
        row["c" + std::to_string(col_idx)] = std::move(cell);
      }
      anim_rows.push_back(std::move(row));
    }
  }
  data["animFlagRows"] = std::move(anim_rows);
  Json assets = Json::array();
  const std::string needle = lower(search_);
  if (pck_.has_value()) {
    for (const formats::PckAsset &asset : pck_->files) {
      if (!needle.empty() && lower(asset.path).find(needle) == std::string::npos) {
        continue;
      }
      Json item = Json::object();
      item["id"] = asset.id;
      item["path"] = asset.path;
      item["name"] = file_name(asset.path);
      item["type"] = asset_type_name(asset.type);
      item["typeColor"] = asset_type_color(asset.type);
      item["size"] = format_size(asset.size);
      item["selected"] = asset.id == selected_asset_id_;
      item["rowClass"] = asset.id == selected_asset_id_ ? "pck-row pck-row-active" : "pck-row";
      item["nameClass"] = asset.id == selected_asset_id_ ? "pck-row-name pck-row-name-active" : "pck-row-name";
      item["action"] = "pck.select:" + asset.id;
      assets.push_back(std::move(item));
    }
  }
  const bool no_filtered_assets = assets.empty();
  data["assets"] = std::move(assets);
  data["hasAssets"] = !no_filtered_assets;
  data["noAssets"] = no_filtered_assets;
  data["emptyAssetsLabel"] = (pck_.has_value() && pck_->files.empty())
                                 ? text(services, "pckEditor.emptyPck", "No assets yet. Click Add Asset to begin.")
                                 : text(services, "pckEditor.noMatchingAssets", "No matching assets");

  const formats::PckAsset *selected = selected_asset();
  data["hasSelection"] = selected != nullptr;
  data["noSelection"] = selected == nullptr;
  if (selected != nullptr) {
    const bool preview_type = is_preview_type(selected->type);
    const bool valid_png = preview_type && is_png_bytes(selected->data);
    data["selectedName"] = file_name(selected->path);
    data["selectedPath"] = selected->path;
    data["selectedType"] = asset_type_name(selected->type);
    data["selectedTypeColor"] = asset_type_color(selected->type);
    data["selectedSize"] = format_size(selected->size);
    data["canPreview"] = preview_type;
    data["previewIsImage"] = valid_png && selected->type == formats::PckAssetType::Texture;
    data["previewIsSkin"] = valid_png && (selected->type == formats::PckAssetType::Skin ||
                                          selected->type == formats::PckAssetType::SkinData);
    data["previewIsCape"] = valid_png && selected->type == formats::PckAssetType::Cape;
    data["previewUnavailable"] = preview_type && !valid_png;
    data["previewSrc"] = valid_png ? data_url_png(selected->data) : std::string();
    data["propsScrollHeight"] = preview_type ? "118px" : "252px";
    Json properties = Json::array();
    const std::string edit_label = text(services, "modelEditor.edit", "Edit");
    const std::string remove_label = text(services, "pckEditor.remove", "Remove");
    for (std::size_t i = 0; i < selected->properties.size(); ++i) {
      Json prop = Json::object();
      prop["index"] = std::to_string(i);
      prop["key"] = selected->properties[i].key;
      prop["value"] = selected->properties[i].value;
      prop["removeAction"] = "pck.prop.remove:" + std::to_string(i);
      prop["editAction"] = "pck.prop.edit:" + std::to_string(i);
      prop["editLabel"] = edit_label;
      prop["removeLabel"] = remove_label;
      properties.push_back(std::move(prop));
    }
    data["properties"] = std::move(properties);
    data["hasProperties"] = !selected->properties.empty();
    data["noProperties"] = selected->properties.empty();
  } else {
    data["selectedName"] = "";
    data["selectedPath"] = "";
    data["selectedType"] = "";
    data["selectedTypeColor"] = "#ffffff";
    data["selectedSize"] = "";
    data["canPreview"] = false;
    data["previewIsImage"] = false;
    data["previewIsSkin"] = false;
    data["previewIsCape"] = false;
    data["previewUnavailable"] = false;
    data["previewSrc"] = "";
    data["propsScrollHeight"] = "252px";
    data["properties"] = Json::array();
    data["hasProperties"] = false;
    data["noProperties"] = true;
  }

  Json type_options = Json::array();
  for (int t = 0; t <= 14; ++t) {
    Json opt = Json::object();
    const bool is_current = selected != nullptr && static_cast<int>(selected->type) == t;
    opt["value"] = std::to_string(t);
    opt["label"] = asset_type_name(static_cast<formats::PckAssetType>(t));
    opt["action"] = "pck.type.set:" + std::to_string(t);
    opt["rowClass"] = is_current ? "pck-action pck-action-active" : "pck-action";
    type_options.push_back(std::move(opt));
  }
  data["typeOptions"] = std::move(type_options);
  return data;
}

bool PckEditorView::action(std::string_view name, UiServices &services) {
  const std::string action_name(name);
  const std::size_t colon = action_name.find(':');
  const std::string verb =
      colon == std::string::npos ? action_name : action_name.substr(0, colon);
  const std::string argument =
      colon == std::string::npos ? std::string() : action_name.substr(colon + 1);

  if (verb == "pck.back") {
    if (services.navigate) {
      services.navigate("devtools");
    }
    return true;
  }
  if (verb == "pck.open") {
    open_pck_dialog();
    return true;
  }
  if (verb == "pck.new") {
    pck_ = formats::PckFile{};
    pck_->version = 3;
    pck_->endianness = "little";
    pck_->xml_support = false;
    pck_->properties = {"ANIM", "BOX"};
    opened_path_.clear();
    selected_asset_id_.clear();
    search_.clear();
    next_id_ = 1;
    notify(services, "pckEditor.newPckCreated", "New PCK Created", ToastVariant::Update);
    return true;
  }
  if (verb == "pck.save") {
    if (!pck_.has_value()) {
      return true;
    }
    if (opened_path_.empty()) {
      save_pck_dialog();
    } else {
      save_pck(opened_path_, services);
    }
    return true;
  }
  if (verb == "pck.saveas") {
    if (pck_.has_value()) {
      save_pck_dialog();
    }
    return true;
  }
  if (verb == "pck.exportAll") {
    if (pck_.has_value() && !pck_->files.empty()) {
      export_all_dialog();
    }
    return true;
  }
  if (verb == "pck.add") {
    if (pck_.has_value()) {
      add_asset_dialog();
    }
    return true;
  }
  if (verb == "pck.search") {
    search_ = services.read_text_input ? services.read_text_input() : search_;
    return true;
  }
  if (verb == "pck.search.clear") {
    search_.clear();
    return true;
  }
  if (verb == "pck.select") {
    selected_asset_id_ = argument;
    return true;
  }
  if (verb == "pck.export") {
    export_asset_dialog();
    return true;
  }
  if (verb == "pck.replace") {
    replace_asset_dialog();
    return true;
  }
  if (verb == "pck.delete") {
    if (pck_.has_value()) {
      const auto before = pck_->files.size();
      std::string removed_name;
      for (const formats::PckAsset &a : pck_->files) {
        if (a.id == selected_asset_id_) {
          removed_name = file_name(a.path);
          break;
        }
      }
      pck_->files.erase(std::remove_if(pck_->files.begin(), pck_->files.end(),
                                       [&](const formats::PckAsset &a) { return a.id == selected_asset_id_; }),
                        pck_->files.end());
      if (pck_->files.size() != before) {
        selected_asset_id_ = pck_->files.empty() ? std::string() : pck_->files.front().id;
        notify(services, "pckEditor.deleted", "Deleted: " + removed_name, ToastVariant::Error);
      }
    }
    return true;
  }
  if (verb == "pck.move") {
    if (!pck_.has_value()) {
      return true;
    }
    auto it = std::find_if(pck_->files.begin(), pck_->files.end(),
                           [&](const formats::PckAsset &a) { return a.id == selected_asset_id_; });
    if (it == pck_->files.end()) {
      return true;
    }
    if (argument == "up" && it != pck_->files.begin()) {
      std::iter_swap(it, it - 1);
    }
    if (argument == "down" && (it + 1) != pck_->files.end()) {
      std::iter_swap(it, it + 1);
    }
    return true;
  }
  if (verb == "pck.toggle.endianness") {
    if (pck_.has_value()) {
      pck_->endianness = pck_->endianness == "little" ? "big" : "little";
    }
    return true;
  }
  if (verb == "pck.toggle.xml") {
    if (pck_.has_value()) {
      pck_->xml_support = !pck_->xml_support;
    }
    return true;
  }
  if (verb == "pck.rename.open") {
    formats::PckAsset *asset = selected_asset();
    if (asset == nullptr) {
      return true;
    }
    rename_value_ = asset->path;
    rename_modal_ = true;
    if (services.focus_scope) {
      services.focus_scope("pck-rename-modal");
    }
    if (services.focus_element) {
      services.focus_element("pck-rename-input");
    }
    return true;
  }
  if (verb == "pck.rename.value") {
    rename_value_ = services.read_text_input ? services.read_text_input() : rename_value_;
    return true;
  }
  if (verb == "pck.rename.confirm") {
    formats::PckAsset *asset = selected_asset();
    if (asset != nullptr && !rename_value_.empty()) {
      asset->path = rename_value_;
      notify(services, "pckEditor.assetRenamed", "Asset Renamed");
    }
    rename_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (verb == "pck.rename.cancel") {
    rename_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (verb == "pck.prop.add.open") {
    property_key_.clear();
    property_value_.clear();
    editing_prop_index_.reset();
    add_property_modal_ = true;
    if (services.focus_scope) {
      services.focus_scope("pck-prop-modal");
    }
    if (services.focus_element) {
      services.focus_element("pck-prop-key");
    }
    return true;
  }
  if (verb == "pck.prop.key") {
    property_key_ = services.read_text_input ? services.read_text_input() : property_key_;
    return true;
  }
  if (verb == "pck.prop.value") {
    property_value_ = services.read_text_input ? services.read_text_input() : property_value_;
    return true;
  }
  if (verb == "pck.prop.anim.toggle") {
    const std::size_t idx = static_cast<std::size_t>(std::atoi(argument.c_str()));
    if (idx < 32) {
      const std::uint32_t current = parse_anim_value(property_value_);
      property_value_ = format_anim_value(current ^ kAnimFlags[idx].flag);
    }
    return true;
  }
  if (verb == "pck.prop.add.confirm") {
    formats::PckAsset *asset = selected_asset();
    if (asset != nullptr && !property_key_.empty()) {
      if (editing_prop_index_.has_value()) {
        if (*editing_prop_index_ < asset->properties.size()) {
          asset->properties[*editing_prop_index_].key = property_key_;
          asset->properties[*editing_prop_index_].value = property_value_;
        }
      } else {
        asset->properties.push_back({property_key_, property_value_});
      }
      if (pck_.has_value() &&
          std::find(pck_->properties.begin(), pck_->properties.end(), property_key_) ==
              pck_->properties.end()) {
        pck_->properties.push_back(property_key_);
      }
    }
    add_property_modal_ = false;
    editing_prop_index_.reset();
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (verb == "pck.prop.add.cancel") {
    add_property_modal_ = false;
    editing_prop_index_.reset();
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (verb == "pck.prop.remove") {
    formats::PckAsset *asset = selected_asset();
    if (asset == nullptr) {
      return true;
    }
    const std::size_t idx = static_cast<std::size_t>(std::atoi(argument.c_str()));
    if (idx < asset->properties.size()) {
      asset->properties.erase(asset->properties.begin() + static_cast<std::ptrdiff_t>(idx));
    }
    return true;
  }
  if (verb == "pck.prop.edit") {
    formats::PckAsset *asset = selected_asset();
    if (asset == nullptr) {
      return true;
    }
    const std::size_t idx = static_cast<std::size_t>(std::atoi(argument.c_str()));
    if (idx < asset->properties.size()) {
      property_key_ = asset->properties[idx].key;
      property_value_ = asset->properties[idx].value;
      editing_prop_index_ = idx;
      add_property_modal_ = true;
      if (services.focus_scope) {
        services.focus_scope("pck-prop-modal");
      }
      if (services.focus_element) {
        services.focus_element("pck-prop-key");
      }
    }
    return true;
  }
  if (verb == "pck.type.open") {
    change_type_modal_ = true;
    if (services.focus_scope) {
      services.focus_scope("pck-type-modal");
    }
    return true;
  }
  if (verb == "pck.type.cancel") {
    change_type_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (verb == "pck.type.set") {
    formats::PckAsset *asset = selected_asset();
    if (asset != nullptr) {
      asset->type = static_cast<formats::PckAssetType>(std::atoi(argument.c_str()));
    }
    change_type_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (verb == "pck.add.confirm") {
    if (pck_.has_value() && !pending_add_data_.empty()) {
      formats::PckAsset asset;
      asset.id = std::to_string(next_id_++);
      asset.path = pending_add_name_.empty() ? "new_asset" : pending_add_name_;
      asset.type = static_cast<formats::PckAssetType>(std::atoi(argument.c_str()));
      asset.size = static_cast<std::uint32_t>(pending_add_data_.size());
      asset.data = std::move(pending_add_data_);
      if (asset.type == formats::PckAssetType::Skin || asset.type == formats::PckAssetType::Cape) {
        asset.properties.push_back({"ANIM", "0"});
      }
      selected_asset_id_ = asset.id;
      pck_->files.push_back(std::move(asset));
    }
    pending_add_data_.clear();
    pending_add_name_.clear();
    add_asset_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (verb == "pck.add.cancel") {
    pending_add_data_.clear();
    pending_add_name_.clear();
    add_asset_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  return false;
}

bool PckEditorView::on_escape(UiServices &services) {
  if (rename_modal_) {
    rename_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (add_property_modal_) {
    add_property_modal_ = false;
    editing_prop_index_.reset();
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (change_type_modal_) {
    change_type_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (add_asset_modal_) {
    add_asset_modal_ = false;
    pending_add_data_.clear();
    pending_add_name_.clear();
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (services.navigate) {
    services.navigate("devtools");
  }
  return true;
}
}
