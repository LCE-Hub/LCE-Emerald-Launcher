#include "Ui/Views/ArcEditorView.hpp"
#include "Core/Fs.hpp"
#include "Platform/AndroidBridge.hpp"
#include "lazuli/Notifications.hpp"
#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <mutex>
namespace emerald::ui {
namespace {
std::optional<ArcEditorView::PendingPick> g_pick;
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
  replace_all(label, "{{count}}", std::to_string(count));
  return label;
}

std::string format_size(std::uint64_t bytes) {
  if (bytes < 1024U) {
    return std::to_string(bytes) + " B";
  }
  const double kb = static_cast<double>(bytes) / 1024.0;
  char buffer[32];
  if (kb < 1024.0) {
    if (kb < 10.0) {
      std::snprintf(buffer, sizeof(buffer), "%.1f KiB", kb);
    } else {
      std::snprintf(buffer, sizeof(buffer), "%.0f KiB", kb);
    }
    return std::string(buffer);
  }
  const double mb = kb / 1024.0;
  if (mb < 10.0) {
    std::snprintf(buffer, sizeof(buffer), "%.1f MiB", mb);
  } else {
    std::snprintf(buffer, sizeof(buffer), "%.0f MiB", mb);
  }
  return std::string(buffer);
}

std::string read_input(UiServices &services, const std::string &fallback) {
  return services.read_text_input ? services.read_text_input() : fallback;
}

void SDLCALL pick_callback(void *userdata, const char *const *filelist, int) {
  const auto kind = static_cast<ArcEditorView::PendingPick::Kind>(
      reinterpret_cast<std::intptr_t>(userdata));
  if (filelist == nullptr || filelist[0] == nullptr) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_pick_mutex);
  g_pick = ArcEditorView::PendingPick{kind, std::string(filelist[0])};
}

SDL_Window *active_window() {
  int count = 0;
  SDL_Window **windows = SDL_GetWindows(&count);
  SDL_Window *window = count > 0 ? windows[0] : nullptr;
  SDL_free(windows);
  return window;
}
}

void ArcEditorView::on_enter() {
  rename_modal_ = false;
  language_modal_ = false;
  string_modal_ = false;
}

void ArcEditorView::notify(UiServices &services, const std::string &key,
                           const std::string &fallback, ToastVariant variant) {
  if (services.notify) {
    services.notify(text(services, "arcEditor.title", "ARC Editor"),
                    text(services, key, fallback), variant, "");
  }
}

void ArcEditorView::notify_named(UiServices &services, const std::string &key,
                                 const std::string &fallback,
                                 const std::string &name, ToastVariant variant) {
  std::string message = text(services, key, fallback);
  replace_all(message, "{{name}}", name);
  if (services.notify) {
    services.notify(text(services, "arcEditor.title", "ARC Editor"), message,
                    variant, "");
  }
}

void ArcEditorView::close_modals(UiServices &services) {
  rename_modal_ = false;
  language_modal_ = false;
  string_modal_ = false;
  if (services.focus_scope) {
    services.focus_scope("");
  }
}

formats::ArcEntry *ArcEditorView::selected_entry() {
  if (!arc_.has_value() || !selected_entry_.has_value() ||
      *selected_entry_ >= arc_->entries.size()) {
    return nullptr;
  }
  return &arc_->entries[*selected_entry_];
}

const formats::ArcEntry *ArcEditorView::selected_entry() const {
  if (!arc_.has_value() || !selected_entry_.has_value() ||
      *selected_entry_ >= arc_->entries.size()) {
    return nullptr;
  }
  return &arc_->entries[*selected_entry_];
}

formats::LocLanguage *ArcEditorView::selected_language() {
  if (!loc_.has_value() || selected_language_ >= loc_->languages.size()) {
    return nullptr;
  }
  return &loc_->languages[selected_language_];
}

const formats::LocLanguage *ArcEditorView::selected_language() const {
  if (!loc_.has_value() || selected_language_ >= loc_->languages.size()) {
    return nullptr;
  }
  return &loc_->languages[selected_language_];
}

void ArcEditorView::sync_loc_from_arc() {
  loc_.reset();
  selected_language_ = 0;
  if (!arc_.has_value()) {
    return;
  }
  for (const formats::ArcEntry &entry : arc_->entries) {
    if (lower(entry.filename) != "languages.loc") {
      continue;
    }
    std::optional<formats::LocFile> parsed = formats::parse_loc(entry.data);
    if (parsed.has_value()) {
      loc_ = std::move(parsed);
    }
    return;
  }
}

bool ArcEditorView::consume_file_picks(UiServices &services) {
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
  case PendingPick::Kind::OpenArc:
    return load_arc(pick->path, services);
  case PendingPick::Kind::SaveArc:
    return save_arc(pick->path, services);
  case PendingPick::Kind::AddEntry: {
    if (!arc_.has_value()) {
      return true;
    }
    const auto bytes = platform::read_uri_bytes(pick->path);
    if (!bytes.has_value()) {
      notify(services, "arcEditor.failedToParse", "Failed to parse ARC",
             ToastVariant::Error);
      return true;
    }
    formats::ArcEntry entry;
    entry.filename = std::filesystem::path(pick->path).filename().string();
    if (entry.filename.empty()) {
      entry.filename = "entry.bin";
    }
    entry.data = *bytes;
    const bool is_loc = lower(entry.filename) == "languages.loc";
    arc_->entries.push_back(std::move(entry));
    selected_entry_ = arc_->entries.size() - 1;
    if (is_loc) {
      sync_loc_from_arc();
    }
    notify(services, "arcEditor.entryAdded", "Entry Added", ToastVariant::Update);
    return true;
  }
  case PendingPick::Kind::ReplaceEntry: {
    formats::ArcEntry *entry = selected_entry();
    if (entry == nullptr) {
      return true;
    }
    const auto bytes = platform::read_uri_bytes(pick->path);
    if (!bytes.has_value()) {
      notify(services, "arcEditor.failedToParse", "Failed to parse ARC",
             ToastVariant::Error);
      return true;
    }
    const bool is_loc = lower(entry->filename) == "languages.loc";
    entry->data = *bytes;
    if (is_loc) {
      sync_loc_from_arc();
    }
    notify(services, "arcEditor.entryReplaced", "Entry Replaced", ToastVariant::Update);
    return true;
  }
  case PendingPick::Kind::ExportEntry: {
    const formats::ArcEntry *entry = selected_entry();
    if (entry == nullptr) {
      return true;
    }
    const std::string payload(entry->data.begin(), entry->data.end());
    if (!core::write_file(pick->path, payload)) {
      notify(services, "arcEditor.extractionFailed", "Extraction failed",
             ToastVariant::Error);
      return true;
    }
    notify_named(services, "arcEditor.extracted", "Extracted: {{name}}",
                 entry->filename, ToastVariant::Update);
    return true;
  }
  case PendingPick::Kind::ExportAll: {
    if (!arc_.has_value()) {
      return true;
    }
    for (const formats::ArcEntry &entry : arc_->entries) {
      std::string name = entry.filename;
      std::replace(name.begin(), name.end(), '/', '_');
      std::replace(name.begin(), name.end(), '\\', '_');
      if (name.empty()) {
        name = "entry.bin";
      }
      const std::filesystem::path output =
          std::filesystem::path(pick->path) / name;
      const std::string payload(entry.data.begin(), entry.data.end());
      core::write_file(output, payload);
    }
    notify(services, "arcEditor.allEntriesExported", "All Entries Exported",
           ToastVariant::Update);
    return true;
  }
  }
  return false;
}

bool ArcEditorView::load_arc(const std::filesystem::path &path,
                             UiServices &services) {
  const auto bytes = platform::read_uri_bytes(path.string());
  if (!bytes.has_value()) {
    notify(services, "arcEditor.failedToParse", "Failed to parse ARC",
           ToastVariant::Error);
    return true;
  }
  std::optional<formats::ArcFile> parsed = formats::parse_arc(*bytes);
  if (!parsed.has_value()) {
    notify(services, "arcEditor.failedToParse", "Failed to parse ARC",
           ToastVariant::Error);
    return true;
  }
  arc_ = std::move(parsed);
  opened_path_ = path.string();
  selected_entry_.reset();
  search_.clear();
  loc_search_.clear();
  active_tab_ = "archive";
  sync_loc_from_arc();
  notify_named(services, "arcEditor.loaded", "Loaded {{name}}",
               file_name(opened_path_), ToastVariant::Update);
  return true;
}

bool ArcEditorView::save_arc(const std::filesystem::path &path,
                             UiServices &services) {
  if (!arc_.has_value()) {
    return true;
  }
  const std::vector<std::uint8_t> bytes = formats::serialize_arc(*arc_);
  const std::string payload(bytes.begin(), bytes.end());
  if (!core::write_file(path, payload)) {
    notify(services, "arcEditor.saveFailed", "Save failed", ToastVariant::Error);
    return true;
  }
  opened_path_ = path.string();
  notify(services, "arcEditor.arcSaved", "ARC Saved Successfully",
         ToastVariant::Update);
  return true;
}

void ArcEditorView::open_arc_dialog() {
  SDL_DialogFileFilter filters[] = {{"ARC file", "arc"}, {"All files", "*"}};
  SDL_ShowOpenFileDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::OpenArc)),
      active_window(), filters, 2, nullptr, false);
}

void ArcEditorView::save_arc_dialog() {
  SDL_DialogFileFilter filters[] = {{"ARC file", "arc"}};
  const std::string name =
      opened_path_.empty()
          ? std::string("archive.arc")
          : std::filesystem::path(opened_path_).filename().string();
  SDL_ShowSaveFileDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::SaveArc)),
      active_window(), filters, 1, name.c_str());
}

void ArcEditorView::add_entry_dialog() {
  SDL_DialogFileFilter filters[] = {{"All files", "*"}};
  SDL_ShowOpenFileDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::AddEntry)),
      active_window(), filters, 1, nullptr, false);
}

void ArcEditorView::replace_entry_dialog() {
  SDL_DialogFileFilter filters[] = {{"All files", "*"}};
  SDL_ShowOpenFileDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::ReplaceEntry)),
      active_window(), filters, 1, nullptr, false);
}

void ArcEditorView::export_entry_dialog() {
  const formats::ArcEntry *entry = selected_entry();
  if (entry == nullptr) {
    return;
  }
  SDL_DialogFileFilter filters[] = {{"All files", "*"}};
  const std::string name = file_name(entry->filename);
  SDL_ShowSaveFileDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::ExportEntry)),
      active_window(), filters, 1, name.c_str());
}

void ArcEditorView::export_all_dialog() {
  SDL_ShowOpenFolderDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::ExportAll)),
      active_window(), nullptr, false);
}

Json ArcEditorView::data(const UiServices &services) const {
  Json data = Json::object();
  const bool has_arc = arc_.has_value();
  const std::string cancel_label = text(services, "common.cancel", "Cancel");
  const std::string edit_label = text(services, "arcEditor.edit", "Edit");
  data["title"] = text(services, "arcEditor.title", "ARC Editor");
  data["hasArc"] = has_arc;
  data["noArc"] = !has_arc;
  data["openedName"] = opened_path_.empty()
                           ? text(services, "arcEditor.unsaved", "Unsaved ARC")
                           : file_name(opened_path_);
  data["openLabel"] = text(services, "arcEditor.openArc", "Open ARC");
  data["newLabel"] = text(services, "arcEditor.newArc", "New ARC");
  data["saveLabel"] = text(services, "arcEditor.saveArc", "Save ARC");
  data["saveAsLabel"] = text(services, "arcEditor.saveAs", "Save As");
  data["exportAllLabel"] = text(services, "arcEditor.exportAll", "Export All");
  data["openToBegin"] = text(services, "arcEditor.openArcFile",
                             "Open an ARC file to begin editing");
  data["backLabel"] = text(services, "arcEditor.back", "Back");
  data["searchHint"] = text(services, "arcEditor.filter", "Filter:");
  data["addEntryLabel"] = text(services, "arcEditor.addEntry", "Add Entry");
  data["searchEntriesLabel"] =
      text(services, "arcEditor.searchEntries", "Search entries...");
  data["cancelLabel"] = cancel_label;
  data["archiveTabLabel"] =
      count_label(services, "arcEditor.archiveCount", "Archive ({{count}})",
                  has_arc ? arc_->entries.size() : 0);
  data["languagesTabLabel"] = count_label(
      services, "arcEditor.languagesCount", "Languages ({{count}})",
      loc_.has_value() ? loc_->languages.size() : 0);
  const bool archive_active = active_tab_ != "loc";
  data["activeArchive"] = archive_active;
  data["activeLoc"] = !archive_active;
  data["archiveTabClass"] = archive_active ? "arc-tab-active" : "";
  data["languagesTabClass"] = archive_active ? "" : "arc-tab-active";
  data["exportAllClass"] =
      has_arc && !arc_->entries.empty()
          ? "arc-toolbar-btn"
          : "arc-toolbar-btn arc-toolbar-btn-disabled";
  data["saveClass"] =
      has_arc ? "arc-toolbar-btn" : "arc-toolbar-btn arc-toolbar-btn-disabled";

  data["search"] = search_;
  data["hasSearch"] = !search_.empty();
  const std::string needle = lower(search_);
  Json entries = Json::array();
  if (has_arc) {
    for (std::size_t index = 0; index < arc_->entries.size(); ++index) {
      const formats::ArcEntry &entry = arc_->entries[index];
      if (!needle.empty() &&
          lower(entry.filename).find(needle) == std::string::npos) {
        continue;
      }
      const bool selected =
          selected_entry_.has_value() && *selected_entry_ == index;
      Json item = Json::object();
      item["name"] = file_name(entry.filename);
      item["path"] = entry.filename;
      item["size"] = format_size(entry.data.size());
      item["compressed"] = entry.compressed;
      item["badgeVisible"] = entry.compressed;
      item["badgeLabel"] = text(services, "arcEditor.zlib", "ZLIB");
      item["rowClass"] = selected ? "arc-row arc-row-active" : "arc-row";
      item["nameClass"] =
          selected ? "arc-row-name arc-row-name-active" : "arc-row-name";
      item["action"] = "arc.select:" + std::to_string(index);
      entries.push_back(std::move(item));
    }
  }
  data["hasEntries"] = !entries.empty();
  data["noEntries"] = entries.empty();
  data["entries"] = std::move(entries);
  data["emptyEntriesLabel"] =
      (has_arc && arc_->entries.empty())
          ? text(services, "arcEditor.noEntries",
                 "No entries yet. Click Add Entry to begin.")
          : text(services, "arcEditor.noMatchingEntries", "No matching entries");

  const formats::ArcEntry *selected = selected_entry();
  data["hasSelection"] = selected != nullptr;
  data["noSelection"] = selected == nullptr;
  if (selected != nullptr) {
    data["selectedName"] = file_name(selected->filename);
    data["selectedPath"] = selected->filename;
    data["selectedSize"] = format_size(selected->data.size());
    data["selectedFormat"] =
        selected->compressed ? text(services, "arcEditor.compressed", "Compressed")
                             : text(services, "arcEditor.raw", "Raw");
    data["selectedCompressed"] = selected->compressed;
    data["compressedLabel"] =
        selected->compressed
            ? text(services, "arcEditor.zlibCompressed", "ZLIB Compressed")
            : text(services, "arcEditor.uncompressed", "Uncompressed");
    data["compressClass"] =
        selected->compressed ? "arc-compress-btn arc-compress-btn-on"
                             : "arc-compress-btn";
  } else {
    data["selectedName"] = "";
    data["selectedPath"] = "";
    data["selectedSize"] = "";
    data["selectedFormat"] = "";
    data["selectedCompressed"] = false;
    data["compressedLabel"] = "";
    data["compressClass"] = "";
  }
  data["selectEntryLabel"] =
      text(services, "arcEditor.selectEntry", "Select an entry to view details");
  data["entryDetailsLabel"] =
      text(services, "arcEditor.entryDetails", "Entry Details");
  data["sizeLabel"] = text(services, "arcEditor.size", "Size");
  data["formatLabel"] = text(services, "arcEditor.format", "Format");
  data["exportFileLabel"] =
      text(services, "arcEditor.exportFile", "Export File");
  data["replaceDataLabel"] =
      text(services, "arcEditor.replaceData", "Replace Data");
  data["renamePathLabel"] =
      text(services, "arcEditor.renamePath", "Rename / Path");
  data["deleteEntryLabel"] =
      text(services, "arcEditor.deleteEntry", "Delete Entry");
  data["renameModal"] = rename_modal_;
  data["renameValue"] = rename_value_;
  data["renameCompressed"] = rename_compressed_;
  data["renameCompressedLabel"] =
      rename_compressed_ ? text(services, "common.on", "ON")
                         : text(services, "common.off", "OFF");
  data["renameTitle"] =
      text(services, "arcEditor.renameEntry", "Rename Entry");
  data["newArchivePathLabel"] =
      text(services, "arcEditor.newArchivePath", "New Archive Path");
  data["markAsCompressedLabel"] =
      text(services, "arcEditor.markAsCompressed", "Mark as compressed (zlib)");
  data["renameActionLabel"] = text(services, "arcEditor.rename", "Rename");

  const bool has_loc = loc_.has_value();
  const formats::LocLanguage *language = selected_language();
  data["hasLoc"] = has_loc;
  data["noLoc"] = !has_loc;
  data["hasLanguage"] = language != nullptr;
  data["locSearch"] = loc_search_;
  data["hasLocSearch"] = !loc_search_.empty();
  data["searchStringsLabel"] =
      text(services, "arcEditor.searchStrings", "Search strings...");
  data["addStringLabel"] = text(services, "arcEditor.addString", "Add String");
  data["writeToArcLabel"] =
      text(services, "arcEditor.writeToArc", "Write to ARC");
  data["createLocLabel"] =
      text(services, "arcEditor.createLoc", "Create languages.loc");
  data["noLocFoundLabel"] = text(services, "arcEditor.noLocFound",
                                 "No languages.loc found in archive");
  data["keyOrIndexLabel"] =
      text(services, "arcEditor.keyOrIndex", "Key / Index");
  data["valueLabel"] = text(services, "arcEditor.value", "Value");
  data["actionsLabel"] = text(services, "arcEditor.actions", "Actions");
  data["editLabel"] = edit_label;
  data["selectLanguageLabel"] =
      text(services, "arcEditor.selectLanguage", "Select language");
  data["languageLabel"] =
      language == nullptr
          ? text(services, "arcEditor.selectLanguage", "Select language")
          : language->id +
                (language->is_static
                     ? " [" + text(services, "arcEditor.static", "Static") + "]"
                     : " [" + text(services, "arcEditor.keyed", "Keyed") + "]");
  data["stringsCountLabel"] =
      language == nullptr ? std::string()
                          : std::to_string(language->strings.size()) + " " +
                                text(services, "arcEditor.strings", "strings");
  data["canWriteToArc"] = has_arc && has_loc;
  data["writeToArcClass"] =
      has_arc && has_loc
          ? "arc-toolbar-btn"
          : "arc-toolbar-btn arc-toolbar-btn-disabled";
  data["addStringClass"] =
      language != nullptr
          ? "arc-toolbar-btn"
          : "arc-toolbar-btn arc-toolbar-btn-disabled";

  data["languageModal"] = language_modal_;
  Json language_options = Json::array();
  if (loc_.has_value()) {
    for (std::size_t index = 0; index < loc_->languages.size(); ++index) {
      const formats::LocLanguage &entry = loc_->languages[index];
      Json option = Json::object();
      option["label"] =
          entry.id +
          (entry.is_static
               ? " [" + text(services, "arcEditor.static", "Static") + "]"
               : " [" + text(services, "arcEditor.keyed", "Keyed") + "]");
      option["action"] = "arc.loc.lang.set:" + std::to_string(index);
      option["rowClass"] = index == selected_language_
                               ? "arc-action arc-action-active"
                               : "arc-action";
      language_options.push_back(std::move(option));
    }
  }
  data["languageOptions"] = std::move(language_options);
  const std::string loc_needle = lower(loc_search_);
  Json strings = Json::array();
  if (language != nullptr) {
    for (std::size_t index = 0; index < language->strings.size(); ++index) {
      const formats::LocString &entry = language->strings[index];
      const std::string key =
          language->is_static ? std::to_string(index) : entry.key;
      if (!loc_needle.empty() &&
          lower(key).find(loc_needle) == std::string::npos &&
          lower(entry.value).find(loc_needle) == std::string::npos) {
        continue;
      }
      Json item = Json::object();
      item["key"] = key;
      item["value"] = entry.value;
      item["editAction"] = "arc.loc.edit:" + std::to_string(index);
      item["deleteAction"] = "arc.loc.delete:" + std::to_string(index);
      item["editLabel"] = edit_label;
      strings.push_back(std::move(item));
    }
  }
  data["hasStrings"] = !strings.empty();
  data["noStrings"] = strings.empty();
  data["strings"] = std::move(strings);
  data["emptyStringsLabel"] =
      (language != nullptr && language->strings.empty())
          ? text(services, "arcEditor.noStrings",
                 "No strings yet. Click Add String to begin.")
          : text(services, "arcEditor.noMatchingStrings", "No matching strings");

  data["stringModal"] = string_modal_;
  data["stringIsStatic"] = language != nullptr && language->is_static;
  data["stringIsKeyed"] = language != nullptr && !language->is_static;
  data["stringKey"] = string_key_;
  data["stringValue"] = string_value_;
  data["stringKeyLabel"] =
      text(services, "arcEditor.stringKey", "String Key");
  data["stringValueLabel"] =
      text(services, "arcEditor.stringValue", "String Value");
  std::string string_title =
      std::string(string_is_new_
                      ? text(services, "arcEditor.add", "Add")
                      : text(services, "arcEditor.edit", "Edit")) +
      " " + text(services, "arcEditor.stringTitle", "String");
  data["stringModalTitle"] = string_title;
  data["stringConfirmLabel"] =
      string_is_new_ ? text(services, "arcEditor.add", "Add")
                     : text(services, "arcEditor.save", "Save");
  std::string static_entry =
      text(services, "arcEditor.staticEntry", "Static entry - Index: {{index}}");
  replace_all(static_entry, "{{index}}", std::to_string(string_index_));
  data["stringStaticLabel"] = static_entry;
  return data;
}

bool ArcEditorView::action(std::string_view name, UiServices &services) {
  const std::string action_name(name);
  const std::size_t colon = action_name.find(':');
  const std::string verb =
      colon == std::string::npos ? action_name : action_name.substr(0, colon);
  const std::string argument =
      colon == std::string::npos ? std::string() : action_name.substr(colon + 1);
  if (verb == "arc.back") {
    if (services.navigate) {
      services.navigate("devtools");
    }
    return true;
  }
  if (verb == "arc.open") {
    open_arc_dialog();
    return true;
  }

  if (verb == "arc.new") {
    arc_ = formats::ArcFile{};
    loc_.reset();
    opened_path_.clear();
    search_.clear();
    loc_search_.clear();
    selected_entry_.reset();
    selected_language_ = 0;
    active_tab_ = "archive";
    notify(services, "arcEditor.newArcCreated", "New ARC Created",
           ToastVariant::Update);
    return true;
  }
  if (verb == "arc.save") {
    if (!arc_.has_value()) {
      return true;
    }
    if (opened_path_.empty()) {
      save_arc_dialog();
    } else {
      save_arc(opened_path_, services);
    }
    return true;
  }
  if (verb == "arc.saveas") {
    if (arc_.has_value()) {
      save_arc_dialog();
    }
    return true;
  }
  if (verb == "arc.exportAll") {
    if (arc_.has_value() && !arc_->entries.empty()) {
      export_all_dialog();
    }
    return true;
  }
  if (verb == "arc.tab") {
    active_tab_ = argument == "loc" ? "loc" : "archive";
    return true;
  }
  if (verb == "arc.search") {
    search_ = read_input(services, search_);
    return true;
  }
  if (verb == "arc.search.clear") {
    search_.clear();
    return true;
  }
  if (verb == "arc.add") {
    if (arc_.has_value()) {
      add_entry_dialog();
    }
    return true;
  }
  if (verb == "arc.select") {
    if (arc_.has_value()) {
      const std::size_t index =
          static_cast<std::size_t>(std::strtoull(argument.c_str(), nullptr, 10));
      if (index < arc_->entries.size()) {
        selected_entry_ = index;
      }
    }
    return true;
  }
  if (verb == "arc.export") {
    if (selected_entry() != nullptr) {
      export_entry_dialog();
    }
    return true;
  }
  if (verb == "arc.replace") {
    if (selected_entry() != nullptr) {
      replace_entry_dialog();
    }
    return true;
  }
  if (verb == "arc.delete") {
    formats::ArcEntry *entry = selected_entry();
    if (entry == nullptr) {
      return true;
    }
    const std::string name = entry->filename;
    arc_->entries.erase(arc_->entries.begin() +
                        static_cast<std::ptrdiff_t>(*selected_entry_));
    selected_entry_.reset();
    if (lower(name) == "languages.loc") {
      sync_loc_from_arc();
    }
    notify_named(services, "arcEditor.deleted", "Deleted: {{name}}", name,
                 ToastVariant::Error);
    return true;
  }
  if (verb == "arc.toggle.compressed") {
    formats::ArcEntry *entry = selected_entry();
    if (entry == nullptr) {
      return true;
    }
    entry->compressed = !entry->compressed;
    notify(services,
           entry->compressed ? "arcEditor.compressionEnabled"
                             : "arcEditor.compressionDisabled",
           entry->compressed ? "Compression Enabled" : "Compression Disabled",
           ToastVariant::Update);
    return true;
  }
  if (verb == "arc.rename.open") {
    formats::ArcEntry *entry = selected_entry();
    if (entry == nullptr) {
      return true;
    }
    rename_value_ = entry->filename;
    rename_compressed_ = entry->compressed;
    rename_modal_ = true;
    if (services.focus_scope) {
      services.focus_scope("arc-rename-modal");
    }
    if (services.focus_element) {
      services.focus_element("arc-rename-input");
    }
    return true;
  }
  if (verb == "arc.rename.value") {
    rename_value_ = read_input(services, rename_value_);
    return true;
  }
  if (verb == "arc.rename.compressed") {
    rename_compressed_ = !rename_compressed_;
    return true;
  }
  if (verb == "arc.rename.confirm") {
    formats::ArcEntry *entry = selected_entry();
    if (entry != nullptr && !rename_value_.empty()) {
      const std::string old_name = entry->filename;
      entry->filename = rename_value_;
      entry->compressed = rename_compressed_;
      if (lower(old_name) == "languages.loc" ||
          lower(entry->filename) == "languages.loc") {
        sync_loc_from_arc();
      }
      notify(services, "arcEditor.entryRenamed", "Entry Renamed",
             ToastVariant::Update);
    }
    rename_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (verb == "arc.rename.cancel") {
    rename_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (verb == "arc.loc.search") {
    loc_search_ = read_input(services, loc_search_);
    return true;
  }
  if (verb == "arc.loc.search.clear") {
    loc_search_.clear();
    return true;
  }
  if (verb == "arc.loc.lang.open") {
    language_modal_ = true;
    return true;
  }
  if (verb == "arc.loc.lang.set") {
    if (loc_.has_value()) {
      const std::size_t index =
          static_cast<std::size_t>(std::strtoull(argument.c_str(), nullptr, 10));
      if (index < loc_->languages.size()) {
        selected_language_ = index;
      }
    }
    language_modal_ = false;
    return true;
  }
  if (verb == "arc.loc.lang.cancel") {
    language_modal_ = false;
    return true;
  }
  if (verb == "arc.loc.create") {
    if (!arc_.has_value()) {
      return true;
    }
    loc_ = formats::LocFile{};
    formats::LocLanguage language;
    language.id = "en_US";
    language.version = 1;
    language.is_static = false;
    language.lang_id = "en_US";
    loc_->languages.push_back(std::move(language));
    selected_language_ = 0;
    active_tab_ = "loc";
    notify(services, "arcEditor.createdNewLocaleStructure",
           "Created new locale structure", ToastVariant::Update);
    return true;
  }
  if (verb == "arc.loc.write") {
    if (!arc_.has_value() || !loc_.has_value()) {
      return true;
    }
    const std::vector<std::uint8_t> bytes = formats::serialize_loc(*loc_);
    bool updated = false;
    for (formats::ArcEntry &entry : arc_->entries) {
      if (lower(entry.filename) == "languages.loc") {
        entry.data = bytes;
        updated = true;
        break;
      }
    }
    if (!updated) {
      formats::ArcEntry entry;
      entry.filename = "languages.loc";
      entry.data = bytes;
      arc_->entries.push_back(std::move(entry));
    }
    notify(services,
           updated ? "arcEditor.locUpdatedInArchive"
                   : "arcEditor.locAddedToArchive",
           updated ? "languages.loc updated in archive"
                   : "languages.loc added to archive",
           ToastVariant::Update);
    return true;
  }
  if (verb == "arc.loc.add") {
    formats::LocLanguage *language = selected_language();
    if (language == nullptr) {
      return true;
    }
    string_is_new_ = true;
    string_index_ = language->strings.size();
    string_key_.clear();
    string_value_.clear();
    string_modal_ = true;
    if (services.focus_scope) {
      services.focus_scope("arc-string-modal");
    }
    if (services.focus_element) {
      services.focus_element(language->is_static ? "arc-string-value"
                                                 : "arc-string-key");
    }
    return true;
  }
  if (verb == "arc.loc.edit") {
    formats::LocLanguage *language = selected_language();
    if (language == nullptr) {
      return true;
    }
    const std::size_t index =
        static_cast<std::size_t>(std::strtoull(argument.c_str(), nullptr, 10));
    if (index < language->strings.size()) {
      string_is_new_ = false;
      string_index_ = index;
      string_key_ = language->strings[index].key;
      string_value_ = language->strings[index].value;
      string_modal_ = true;
      if (services.focus_scope) {
        services.focus_scope("arc-string-modal");
      }
      if (services.focus_element) {
        services.focus_element(language->is_static ? "arc-string-value"
                                                   : "arc-string-key");
      }
    }
    return true;
  }
  if (verb == "arc.loc.delete") {
    formats::LocLanguage *language = selected_language();
    if (language == nullptr) {
      return true;
    }
    const std::size_t index =
        static_cast<std::size_t>(std::strtoull(argument.c_str(), nullptr, 10));
    if (index < language->strings.size()) {
      language->strings.erase(language->strings.begin() +
                              static_cast<std::ptrdiff_t>(index));
      notify(services, "arcEditor.stringDeleted", "String Deleted",
             ToastVariant::Error);
    }
    return true;
  }
  if (verb == "arc.loc.key") {
    string_key_ = read_input(services, string_key_);
    return true;
  }
  if (verb == "arc.loc.value") {
    string_value_ = read_input(services, string_value_);
    return true;
  }
  if (verb == "arc.loc.string.confirm") {
    formats::LocLanguage *language = selected_language();
    if (language != nullptr) {
      if (string_is_new_) {
        formats::LocString entry;
        if (!language->is_static) {
          entry.key = string_key_;
        }
        entry.value = string_value_;
        language->strings.push_back(std::move(entry));
        notify(services, "arcEditor.stringAdded", "String Added",
               ToastVariant::Update);
      } else if (string_index_ < language->strings.size()) {
        if (!language->is_static) {
          language->strings[string_index_].key = string_key_;
        }
        language->strings[string_index_].value = string_value_;
        notify(services, "arcEditor.stringUpdated", "String Updated",
               ToastVariant::Update);
      }
    }
    string_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (verb == "arc.loc.string.cancel") {
    string_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  return false;
}

bool ArcEditorView::on_escape(UiServices &services) {
  if (rename_modal_ || language_modal_ || string_modal_) {
    close_modals(services);
    return true;
  }
  if (services.navigate) {
    services.navigate("devtools");
  }
  return true;
}
}
