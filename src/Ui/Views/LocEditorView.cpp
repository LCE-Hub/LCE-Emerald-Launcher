#include "Ui/Views/LocEditorView.hpp"
#include "Core/Fs.hpp"
#include "Platform/AndroidBridge.hpp"
#include "lazuli/Notifications.hpp"
#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <mutex>
namespace emerald::ui {
namespace {
std::optional<LocEditorView::PendingPick> g_pick;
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

std::string read_input(UiServices &services, const std::string &fallback) {
  return services.read_text_input ? services.read_text_input() : fallback;
}

void SDLCALL pick_callback(void *userdata, const char *const *filelist, int) {
  const auto kind = static_cast<LocEditorView::PendingPick::Kind>(
      reinterpret_cast<std::intptr_t>(userdata));
  if (filelist == nullptr || filelist[0] == nullptr) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_pick_mutex);
  g_pick = LocEditorView::PendingPick{kind, std::string(filelist[0])};
}

SDL_Window *active_window() {
  int count = 0;
  SDL_Window **windows = SDL_GetWindows(&count);
  SDL_Window *window = count > 0 ? windows[0] : nullptr;
  SDL_free(windows);
  return window;
}
}

void LocEditorView::on_enter() {
  language_modal_ = false;
  string_modal_ = false;
}

void LocEditorView::notify(UiServices &services, const std::string &key,
                           const std::string &fallback, ToastVariant variant) {
  if (services.notify) {
    services.notify(text(services, "locEditor.title", "LOC Editor"),
                    text(services, key, fallback), variant, "");
  }
}

void LocEditorView::close_modals(UiServices &services) {
  language_modal_ = false;
  string_modal_ = false;
  if (services.focus_scope) {
    services.focus_scope("");
  }
}

formats::LocLanguage *LocEditorView::selected_language() {
  if (!loc_.has_value() || selected_language_ >= loc_->languages.size()) {
    return nullptr;
  }
  return &loc_->languages[selected_language_];
}

const formats::LocLanguage *LocEditorView::selected_language() const {
  if (!loc_.has_value() || selected_language_ >= loc_->languages.size()) {
    return nullptr;
  }
  return &loc_->languages[selected_language_];
}

bool LocEditorView::consume_file_picks(UiServices &services) {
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
  case PendingPick::Kind::OpenLoc:
    return load_loc(pick->path, services);
  case PendingPick::Kind::SaveLoc:
    return save_loc(pick->path, services);
  }
  return false;
}

bool LocEditorView::load_loc(const std::filesystem::path &path,
                             UiServices &services) {
  const auto bytes = platform::read_uri_bytes(path.string());
  if (!bytes.has_value()) {
    notify(services, "locEditor.failedToParse", "Failed to parse LOC",
           ToastVariant::Error);
    return true;
  }
  std::optional<formats::LocFile> parsed = formats::parse_loc(*bytes);
  if (!parsed.has_value()) {
    notify(services, "locEditor.failedToParse", "Failed to parse LOC",
           ToastVariant::Error);
    return true;
  }
  loc_ = std::move(parsed);
  opened_path_ = path.string();
  search_.clear();
  selected_language_ = 0;
  if (services.notify) {
    std::string message = text(services, "locEditor.loaded", "Loaded {{name}}");
    replace_all(message, "{{name}}", file_name(opened_path_));
    services.notify(text(services, "locEditor.title", "LOC Editor"), message,
                    ToastVariant::Update, "");
  }
  return true;
}

bool LocEditorView::save_loc(const std::filesystem::path &path,
                             UiServices &services) {
  if (!loc_.has_value()) {
    return true;
  }
  const std::vector<std::uint8_t> bytes = formats::serialize_loc(*loc_);
  const std::string payload(bytes.begin(), bytes.end());
  if (!core::write_file(path, payload)) {
    notify(services, "locEditor.failedToSave", "Failed to save LOC",
           ToastVariant::Error);
    return true;
  }
  opened_path_ = path.string();
  notify(services, "locEditor.savedSuccessfully", "LOC Saved Successfully",
         ToastVariant::Update);
  return true;
}

void LocEditorView::open_loc_dialog() {
  SDL_DialogFileFilter filters[] = {{"LOC file", "loc"}, {"All files", "*"}};
  SDL_ShowOpenFileDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::OpenLoc)),
      active_window(), filters, 2, nullptr, false);
}

void LocEditorView::save_loc_dialog() {
  SDL_DialogFileFilter filters[] = {{"LOC file", "loc"}};
  const std::string name =
      opened_path_.empty()
          ? std::string("languages.loc")
          : std::filesystem::path(opened_path_).filename().string();
  SDL_ShowSaveFileDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::SaveLoc)),
      active_window(), filters, 1, name.c_str());
}

Json LocEditorView::data(const UiServices &services) const {
  Json data = Json::object();
  const bool has_loc = loc_.has_value();
  const formats::LocLanguage *language = selected_language();
  const std::string cancel_label = text(services, "common.cancel", "Cancel");
  const std::string edit_label = text(services, "locEditor.edit", "Edit");
  data["title"] = text(services, "locEditor.title", "LOC Editor");
  data["hasLoc"] = has_loc;
  data["noLoc"] = !has_loc;
  data["openedName"] = opened_path_.empty()
                           ? text(services, "locEditor.unsaved", "Unsaved LOC")
                           : file_name(opened_path_);
  data["versionLabel"] =
      has_loc ? text(services, "locEditor.version", "Version:") + " " +
                    std::to_string(loc_->version)
              : std::string();
  data["openLabel"] = text(services, "locEditor.openLoc", "Open LOC");
  data["newLabel"] = text(services, "locEditor.newLoc", "New LOC");
  data["saveLabel"] = text(services, "locEditor.saveLoc", "Save LOC");
  data["openToBegin"] = text(services, "locEditor.openToBegin",
                             "Open a LOC file to begin editing");
  data["backLabel"] = text(services, "locEditor.back", "Back");
  data["saveClass"] =
      has_loc ? "loc-toolbar-btn" : "loc-toolbar-btn loc-toolbar-btn-disabled";
  data["searchStringsLabel"] =
      text(services, "locEditor.searchStrings", "Search strings...");
  data["addStringLabel"] = text(services, "locEditor.addString", "Add String");
  data["keyOrIndexLabel"] =
      text(services, "locEditor.keyOrIndex", "Key / Index");
  data["valueLabel"] = text(services, "locEditor.value", "Value");
  data["actionsLabel"] = text(services, "locEditor.actions", "Actions");
  data["editLabel"] = edit_label;
  data["cancelLabel"] = cancel_label;
  data["search"] = search_;
  data["hasSearch"] = !search_.empty();
  data["hasLanguage"] = language != nullptr;
  data["selectLanguageLabel"] =
      text(services, "locEditor.selectLanguage", "Select language");
  data["languageLabel"] =
      language == nullptr
          ? text(services, "locEditor.selectLanguage", "Select language")
          : language->id +
                (language->is_static
                     ? " [" + text(services, "locEditor.static", "Static") + "]"
                     : " [" + text(services, "locEditor.keyed", "Keyed") + "]");
  data["stringsCountLabel"] =
      language == nullptr ? std::string()
                          : std::to_string(language->strings.size()) + " " +
                                text(services, "locEditor.strings", "strings");
  data["addStringClass"] =
      language != nullptr
          ? "loc-toolbar-btn"
          : "loc-toolbar-btn loc-toolbar-btn-disabled";
  data["languageModal"] = language_modal_;
  Json language_options = Json::array();
  if (loc_.has_value()) {
    for (std::size_t index = 0; index < loc_->languages.size(); ++index) {
      const formats::LocLanguage &entry = loc_->languages[index];
      Json option = Json::object();
      option["label"] =
          entry.id +
          (entry.is_static
               ? " [" + text(services, "locEditor.static", "Static") + "]"
               : " [" + text(services, "locEditor.keyed", "Keyed") + "]");
      option["action"] = "loc.lang.set:" + std::to_string(index);
      option["rowClass"] = index == selected_language_
                               ? "loc-action loc-action-active"
                               : "loc-action";
      language_options.push_back(std::move(option));
    }
  }
  data["languageOptions"] = std::move(language_options);
  const std::string needle = lower(search_);
  Json strings = Json::array();
  if (language != nullptr) {
    for (std::size_t index = 0; index < language->strings.size(); ++index) {
      const formats::LocString &entry = language->strings[index];
      const std::string key =
          language->is_static ? std::to_string(index) : entry.key;
      if (!needle.empty() &&
          lower(key).find(needle) == std::string::npos &&
          lower(entry.value).find(needle) == std::string::npos) {
        continue;
      }
      Json item = Json::object();
      item["key"] = key;
      item["value"] = entry.value;
      item["editAction"] = "loc.edit:" + std::to_string(index);
      item["deleteAction"] = "loc.delete:" + std::to_string(index);
      item["editLabel"] = edit_label;
      strings.push_back(std::move(item));
    }
  }
  data["hasStrings"] = !strings.empty();
  data["noStrings"] = strings.empty();
  data["strings"] = std::move(strings);
  data["emptyStringsLabel"] =
      (language != nullptr && language->strings.empty())
          ? text(services, "locEditor.noStrings",
                 "No strings yet. Click Add String to begin.")
          : text(services, "locEditor.noMatchingStrings", "No matching strings");

  data["stringModal"] = string_modal_;
  data["stringIsStatic"] = language != nullptr && language->is_static;
  data["stringIsKeyed"] = language != nullptr && !language->is_static;
  data["stringKey"] = string_key_;
  data["stringValue"] = string_value_;
  data["stringKeyLabel"] =
      text(services, "locEditor.stringKey", "String Key");
  data["stringValueLabel"] =
      text(services, "locEditor.stringValue", "String Value");
  data["stringModalTitle"] =
      std::string(string_is_new_ ? text(services, "locEditor.add", "Add")
                                 : text(services, "locEditor.edit", "Edit")) +
      " " + text(services, "locEditor.stringTitle", "String");
  data["stringConfirmLabel"] =
      string_is_new_ ? text(services, "locEditor.add", "Add")
                     : text(services, "locEditor.save", "Save");
  std::string static_entry =
      text(services, "locEditor.staticEntry", "Static entry - Index: {{index}}");
  replace_all(static_entry, "{{index}}", std::to_string(string_index_));
  data["stringStaticLabel"] = static_entry;
  return data;
}

bool LocEditorView::action(std::string_view name, UiServices &services) {
  const std::string action_name(name);
  const std::size_t colon = action_name.find(':');
  const std::string verb =
      colon == std::string::npos ? action_name : action_name.substr(0, colon);
  const std::string argument =
      colon == std::string::npos ? std::string() : action_name.substr(colon + 1);
  if (verb == "loc.back") {
    if (services.navigate) {
      services.navigate("devtools");
    }
    return true;
  }
  if (verb == "loc.open") {
    open_loc_dialog();
    return true;
  }
  if (verb == "loc.new") {
    loc_ = formats::LocFile{};
    formats::LocLanguage language;
    language.id = "en_US";
    language.version = 1;
    language.is_static = false;
    language.lang_id = "en_US";
    loc_->languages.push_back(std::move(language));
    opened_path_.clear();
    search_.clear();
    selected_language_ = 0;
    notify(services, "locEditor.newLocCreated", "New LOC Created",
           ToastVariant::Update);
    return true;
  }
  if (verb == "loc.save") {
    if (!loc_.has_value()) {
      return true;
    }
    if (opened_path_.empty()) {
      save_loc_dialog();
    } else {
      save_loc(opened_path_, services);
    }
    return true;
  }
  if (verb == "loc.saveas") {
    if (loc_.has_value()) {
      save_loc_dialog();
    }
    return true;
  }
  if (verb == "loc.search") {
    search_ = read_input(services, search_);
    return true;
  }
  if (verb == "loc.search.clear") {
    search_.clear();
    return true;
  }
  if (verb == "loc.lang.open") {
    language_modal_ = true;
    return true;
  }
  if (verb == "loc.lang.set") {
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
  if (verb == "loc.lang.cancel") {
    language_modal_ = false;
    return true;
  }
  if (verb == "loc.add") {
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
      services.focus_scope("loc-string-modal");
    }
    if (services.focus_element) {
      services.focus_element(language->is_static ? "loc-string-value"
                                                 : "loc-string-key");
    }
    return true;
  }
  if (verb == "loc.edit") {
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
        services.focus_scope("loc-string-modal");
      }
      if (services.focus_element) {
        services.focus_element(language->is_static ? "loc-string-value"
                                                   : "loc-string-key");
      }
    }
    return true;
  }
  if (verb == "loc.delete") {
    formats::LocLanguage *language = selected_language();
    if (language == nullptr) {
      return true;
    }
    const std::size_t index =
        static_cast<std::size_t>(std::strtoull(argument.c_str(), nullptr, 10));
    if (index < language->strings.size()) {
      language->strings.erase(language->strings.begin() +
                              static_cast<std::ptrdiff_t>(index));
      notify(services, "locEditor.stringDeleted", "String Deleted",
             ToastVariant::Error);
    }
    return true;
  }
  if (verb == "loc.key") {
    string_key_ = read_input(services, string_key_);
    return true;
  }
  if (verb == "loc.value") {
    string_value_ = read_input(services, string_value_);
    return true;
  }
  if (verb == "loc.string.confirm") {
    formats::LocLanguage *language = selected_language();
    if (language != nullptr) {
      if (string_is_new_) {
        formats::LocString entry;
        if (!language->is_static) {
          entry.key = string_key_;
        }
        entry.value = string_value_;
        language->strings.push_back(std::move(entry));
        notify(services, "locEditor.stringAdded", "String Added",
               ToastVariant::Update);
      } else if (string_index_ < language->strings.size()) {
        if (!language->is_static) {
          language->strings[string_index_].key = string_key_;
        }
        language->strings[string_index_].value = string_value_;
        notify(services, "locEditor.stringUpdated", "String Updated",
               ToastVariant::Update);
      }
    }
    string_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (verb == "loc.string.cancel") {
    string_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  return false;
}

bool LocEditorView::on_escape(UiServices &services) {
  if (language_modal_ || string_modal_) {
    close_modals(services);
    return true;
  }
  if (services.navigate) {
    services.navigate("devtools");
  }
  return true;
}
}
