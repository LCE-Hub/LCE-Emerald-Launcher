#include "Ui/Views/GrfEditorView.hpp"
#include "Core/Fs.hpp"
#include "Platform/AndroidBridge.hpp"
#include "lazuli/Notifications.hpp"
#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>
namespace emerald::ui {
namespace {
std::optional<GrfEditorView::PendingPick> g_pick;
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
  const auto kind = static_cast<GrfEditorView::PendingPick::Kind>(
      reinterpret_cast<std::intptr_t>(userdata));
  if (filelist == nullptr || filelist[0] == nullptr) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_pick_mutex);
  g_pick = GrfEditorView::PendingPick{kind, std::string(filelist[0])};
}

SDL_Window *active_window() {
  int count = 0;
  SDL_Window **windows = SDL_GetWindows(&count);
  SDL_Window *window = count > 0 ? windows[0] : nullptr;
  SDL_free(windows);
  return window;
}
} // namespace

void GrfEditorView::on_enter() {
  param_modal_ = false;
  if (!grf_.has_value()) {
    selected_file_ = static_cast<std::size_t>(-1);
  }
}

void GrfEditorView::notify(UiServices &services, const std::string &key,
                           const std::string &fallback, ToastVariant variant) {
  if (services.notify) {
    services.notify(text(services, "grfEditor.title", "GRF Editor"),
                    text(services, key, fallback), variant, "");
  }
}

void GrfEditorView::notify_named(UiServices &services, const std::string &key,
                                 const std::string &fallback,
                                 const std::string &name,
                                 ToastVariant variant) {
  std::string message = text(services, key, fallback);
  replace_all(message, "{{name}}", name);
  if (services.notify) {
    services.notify(text(services, "grfEditor.title", "GRF Editor"), message,
                    variant, "");
  }
}

void GrfEditorView::close_modals(UiServices &services) {
  param_modal_ = false;
  if (services.focus_scope) {
    services.focus_scope("");
  }
}

std::string GrfEditorView::path_key(const std::vector<std::size_t> &path) const {
  std::string key;
  for (std::size_t index : path) {
    if (!key.empty()) {
      key += '.';
    }
    key += std::to_string(index);
  }
  return key;
}

bool GrfEditorView::is_expanded(const std::vector<std::size_t> &path) const {
  const std::string key = path_key(path);
  return std::find(expanded_.begin(), expanded_.end(), key) != expanded_.end();
}

void GrfEditorView::toggle_expanded(const std::vector<std::size_t> &path) {
  const std::string key = path_key(path);
  const auto it = std::find(expanded_.begin(), expanded_.end(), key);
  if (it == expanded_.end()) {
    expanded_.push_back(key);
  } else {
    expanded_.erase(it);
  }
}

formats::GrfNode *GrfEditorView::node_at(const std::vector<std::size_t> &path) {
  if (!grf_.has_value()) {
    return nullptr;
  }
  formats::GrfNode *node = &grf_->root;
  for (const std::size_t index : path) {
    if (index >= node->children.size()) {
      return nullptr;
    }
    node = &node->children[index];
  }
  return node;
}

const formats::GrfNode *GrfEditorView::node_at(
    const std::vector<std::size_t> &path) const {
  if (!grf_.has_value()) {
    return nullptr;
  }
  const formats::GrfNode *node = &grf_->root;
  for (const std::size_t index : path) {
    if (index >= node->children.size()) {
      return nullptr;
    }
    node = &node->children[index];
  }
  return node;
}

void GrfEditorView::flatten_nodes(const formats::GrfNode &node,
                                  const std::vector<std::size_t> &path,
                                  std::size_t depth,
                                  std::vector<NodeRow> &rows) const {
  for (std::size_t index = 0; index < node.children.size(); ++index) {
    const formats::GrfNode &child = node.children[index];
    std::vector<std::size_t> child_path = path;
    child_path.push_back(index);
    NodeRow row;
    row.path = child_path;
    row.name = child.name;
    row.depth = depth;
    row.has_children = !child.children.empty();
    row.expanded = is_expanded(child_path);
    row.selected = selected_node_ == child_path;
    row.param_count = child.parameters.size();
    rows.push_back(std::move(row));
    if (!child.children.empty() && is_expanded(child_path)) {
      flatten_nodes(child, child_path, depth + 1, rows);
    }
  }
}

bool GrfEditorView::consume_file_picks(UiServices &services) {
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
  case PendingPick::Kind::OpenGrf:
    return load_grf(pick->path, services);
  case PendingPick::Kind::SaveGrf:
    return save_grf(pick->path, services);
  case PendingPick::Kind::AddFile: {
    if (!grf_.has_value()) {
      return true;
    }
    const auto bytes = platform::read_uri_bytes(pick->path);
    if (!bytes.has_value()) {
      notify(services, "grfEditor.failedToParse", "Failed to parse GRF",
             ToastVariant::Error);
      return true;
    }
    formats::GrfFileEntry entry;
    entry.filename = std::filesystem::path(pick->path).filename().string();
    if (entry.filename.empty()) {
      entry.filename = "file.bin";
    }
    entry.data = *bytes;
    grf_->files.push_back(std::move(entry));
    selected_file_ = grf_->files.size() - 1;
    notify_named(services, "grfEditor.added", "Added: {{name}}",
                 grf_->files.back().filename, ToastVariant::Update);
    return true;
  }
  }
  return false;
}

bool GrfEditorView::load_grf(const std::filesystem::path &path,
                             UiServices &services) {
  const auto bytes = platform::read_uri_bytes(path.string());
  if (!bytes.has_value()) {
    notify(services, "grfEditor.failedToParse", "Failed to parse GRF",
           ToastVariant::Error);
    return true;
  }
  std::optional<formats::GrfFile> parsed = formats::parse_grf(*bytes);
  if (!parsed.has_value()) {
    notify(services, "grfEditor.failedToParse", "Failed to parse GRF",
           ToastVariant::Error);
    return true;
  }
  grf_ = std::move(parsed);
  opened_path_ = path.string();
  selected_node_.clear();
  selected_file_ = static_cast<std::size_t>(-1);
  expanded_.clear();
  for (std::size_t i = 0; i < grf_->root.children.size(); ++i) {
    expanded_.push_back(std::to_string(i));
  }
  notify_named(services, "grfEditor.loaded", "Loaded {{name}}",
               file_name(opened_path_), ToastVariant::Update);
  return true;
}

bool GrfEditorView::save_grf(const std::filesystem::path &path,
                             UiServices &services) {
  if (!grf_.has_value()) {
    return true;
  }
  const std::vector<std::uint8_t> bytes = formats::serialize_grf(*grf_);
  if (bytes.empty()) {
    notify(services, "grfEditor.failedToSave", "Failed to save GRF",
           ToastVariant::Error);
    return true;
  }
  const std::string payload(bytes.begin(), bytes.end());
  if (!core::write_file(path, payload)) {
    notify(services, "grfEditor.failedToSave", "Failed to save GRF",
           ToastVariant::Error);
    return true;
  }
  opened_path_ = path.string();
  notify(services, "grfEditor.savedSuccessfully", "GRF Saved Successfully",
         ToastVariant::Update);
  return true;
}

void GrfEditorView::open_grf_dialog() {
  SDL_DialogFileFilter filters[] = {{"GRF file", "grf"}, {"All files", "*"}};
  SDL_ShowOpenFileDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::OpenGrf)),
      active_window(), filters, 2, nullptr, false);
}

void GrfEditorView::save_grf_dialog() {
  SDL_DialogFileFilter filters[] = {{"GRF file", "grf"}};
  const std::string name =
      opened_path_.empty()
          ? std::string("game_rules.grf")
          : std::filesystem::path(opened_path_).filename().string();
  SDL_ShowSaveFileDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::SaveGrf)),
      active_window(), filters, 1, name.c_str());
}

void GrfEditorView::add_file_dialog() {
  SDL_DialogFileFilter filters[] = {{"All files", "*"}};
  SDL_ShowOpenFileDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::AddFile)),
      active_window(), filters, 1, nullptr, false);
}
Json GrfEditorView::data(const UiServices &services) const {
  Json data = Json::object();
  const bool has_grf = grf_.has_value();
  data["title"] = text(services, "grfEditor.title", "GRF Editor");
  data["hasGrf"] = has_grf;
  data["noGrf"] = !has_grf;
  data["openedName"] = opened_path_.empty()
                           ? text(services, "grfEditor.unsaved", "Unsaved GRF")
                           : file_name(opened_path_);
  data["openLabel"] = text(services, "grfEditor.openGrf", "Open GRF");
  data["newLabel"] = text(services, "grfEditor.newGrf", "New GRF");
  data["saveLabel"] = text(services, "grfEditor.saveGrf", "Save GRF");
  data["backLabel"] = text(services, "grfEditor.back", "Back");
  data["openToBegin"] =
      text(services, "grfEditor.openToBegin", "Open a GRF file to begin editing");
  data["rulesTabLabel"] = text(services, "grfEditor.gameRules", "Game Rules");
  data["filesTabLabel"] =
      count_label(services, "grfEditor.filesCount", "Files ({{count}})",
                  has_grf ? grf_->files.size() : 0);
  const bool rules_active = active_tab_ != "files";
  data["activeRules"] = rules_active;
  data["activeFiles"] = !rules_active;
  data["rulesTabClass"] = rules_active ? "grf-tab-active" : "";
  data["filesTabClass"] = rules_active ? "" : "grf-tab-active";
  data["saveClass"] =
      has_grf ? "grf-toolbar-btn" : "grf-toolbar-btn grf-toolbar-btn-disabled";

  std::vector<NodeRow> rows;
  if (has_grf) {
    flatten_nodes(grf_->root, {}, 0, rows);
  }
  Json nodes = Json::array();
  for (const NodeRow &row : rows) {
    Json item = Json::object();
    std::string indent;
    for (std::size_t i = 0; i < row.depth; ++i) {
      indent += "  ";
    }
    std::string marker;
    if (row.has_children) {
      marker = row.expanded ? "- " : "+ ";
    } else {
      marker = "  ";
    }
    item["label"] = indent + marker + row.name;
    item["name"] = row.name;
    item["paramCount"] =
        row.param_count > 0
            ? count_label(services, "grfEditor.propsCount", "{{count}} props",
                          row.param_count)
            : std::string();
    item["hasParams"] = row.param_count > 0;
    item["rowClass"] = row.selected ? "grf-row grf-row-active" : "grf-row";
    item["nameClass"] =
        row.selected ? "grf-row-name grf-row-name-active" : "grf-row-name";
    item["action"] = "grf.node:" + path_key(row.path);
    nodes.push_back(std::move(item));
  }
  data["hasNodes"] = !nodes.empty();
  data["noNodes"] = nodes.empty();
  data["nodes"] = std::move(nodes);
  data["noRulesLabel"] =
      text(services, "grfEditor.noRulesFound", "No rules found in this GRF");
  data["nodesCountLabel"] = count_label(services, "grfEditor.nodeCount",
                                        "{{count}} nodes", rows.size());
  const formats::GrfNode *selected =
      selected_node_.empty() ? nullptr : node_at(selected_node_);
  data["hasSelection"] = selected != nullptr;
  data["noSelection"] = selected == nullptr;
  data["selectedNodeName"] = selected != nullptr ? selected->name : std::string();
  data["selectedNodeMeta"] =
      selected != nullptr
          ? count_label(services, "grfEditor.childrenCount",
                        "{{count}} children", selected->children.size())
          : std::string();
  data["selectedParamCount"] =
      selected != nullptr ? std::to_string(selected->parameters.size()) : std::string("0");
  data["selectedChildCount"] =
      selected != nullptr ? std::to_string(selected->children.size()) : std::string("0");
  data["selectNodeLabel"] =
      text(services, "grfEditor.selectNode", "Select a rule node to view parameters");
  data["parametersLabel"] = text(services, "grfEditor.parameters", "Parameters");
  data["childrenLabel"] = text(services, "grfEditor.children", "Children");
  data["nameLabel"] = text(services, "grfEditor.name", "Name");
  data["valueLabel"] = text(services, "grfEditor.value", "Value");
  data["actionsLabel"] = text(services, "grfEditor.actions", "Actions");
  data["editLabel"] = text(services, "grfEditor.edit", "Edit");
  Json params = Json::array();
  if (selected != nullptr) {
    for (std::size_t index = 0; index < selected->parameters.size(); ++index) {
      const formats::GrfParameter &parameter = selected->parameters[index];
      Json item = Json::object();
      item["name"] = parameter.name;
      item["value"] = parameter.value;
      item["action"] = "grf.param.edit:" + std::to_string(index);
      params.push_back(std::move(item));
    }
  }
  data["hasParams"] = !params.empty();
  data["noParams"] = params.empty();
  data["params"] = std::move(params);
  data["noParamsLabel"] =
      text(services, "grfEditor.noParams", "This node has no parameters");
  data["addFileLabel"] = text(services, "grfEditor.addFile", "Add File");
  data["filenameLabel"] = text(services, "grfEditor.filename", "Filename");
  data["sizeLabel"] = text(services, "grfEditor.size", "Size");
  data["deleteLabel"] = text(services, "grfEditor.delete", "Delete");
  Json files = Json::array();
  if (has_grf) {
    for (std::size_t index = 0; index < grf_->files.size(); ++index) {
      const formats::GrfFileEntry &entry = grf_->files[index];
      Json item = Json::object();
      item["name"] = entry.filename;
      item["size"] = format_size(entry.data.size());
      item["action"] = "grf.file.delete:" + std::to_string(index);
      files.push_back(std::move(item));
    }
  }
  data["hasFiles"] = !files.empty();
  data["noFiles"] = files.empty();
  data["files"] = std::move(files);
  data["noFilesLabel"] =
      text(services, "grfEditor.noFilesInGrf", "No embedded files in this GRF");
  data["filesCountLabel"] = count_label(services, "grfEditor.filesCount",
                                        "Files ({{count}})",
                                        has_grf ? grf_->files.size() : 0);

  data["paramModal"] = param_modal_;
  data["paramName"] = param_name_;
  data["paramValue"] = param_value_;
  data["paramModalTitle"] =
      text(services, "grfEditor.editParameter", "Edit Parameter");
  data["paramNameLabel"] = text(services, "grfEditor.parameterName", "Parameter");
  data["paramValueLabel"] =
      text(services, "grfEditor.parameterValue", "Value");
  data["saveActionLabel"] = text(services, "common.save", "Save");
  data["cancelLabel"] = text(services, "common.cancel", "Cancel");
  return data;
}
bool GrfEditorView::action(std::string_view name, UiServices &services) {
  const std::string action_name(name);
  const std::size_t colon = action_name.find(':');
  const std::string verb =
      colon == std::string::npos ? action_name : action_name.substr(0, colon);
  const std::string argument =
      colon == std::string::npos ? std::string() : action_name.substr(colon + 1);
  if (verb == "grf.back") {
    if (services.navigate) {
      services.navigate("devtools");
    }
    return true;
  }
  if (verb == "grf.open") {
    open_grf_dialog();
    return true;
  }
  if (verb == "grf.new") {
    grf_ = formats::create_default_grf();
    opened_path_.clear();
    selected_node_.clear();
    selected_file_ = static_cast<std::size_t>(-1);
    expanded_.clear();
    active_tab_ = "rules";
    notify(services, "grfEditor.newGrfCreated", "New GRF Created",
           ToastVariant::Update);
    return true;
  }
  if (verb == "grf.save") {
    if (!grf_.has_value()) {
      return true;
    }
    if (opened_path_.empty()) {
      save_grf_dialog();
    } else {
      save_grf(opened_path_, services);
    }
    return true;
  }
  if (verb == "grf.tab") {
    active_tab_ = argument == "files" ? "files" : "rules";
    return true;
  }
  if (verb == "grf.node") {
    std::vector<std::size_t> path;
    std::size_t start = 0;
    while (start <= argument.size()) {
      const std::size_t dot = argument.find('.', start);
      const std::string part = argument.substr(
          start, dot == std::string::npos ? std::string::npos : dot - start);
      if (!part.empty()) {
        path.push_back(static_cast<std::size_t>(std::strtoull(part.c_str(), nullptr, 10)));
      }
      if (dot == std::string::npos) {
        break;
      }
      start = dot + 1;
    }
    if (node_at(path) != nullptr) {
      if (selected_node_ == path) {
        toggle_expanded(path);
      } else {
        selected_node_ = path;
        if (!is_expanded(path)) {
          const formats::GrfNode *node = node_at(path);
          if (node != nullptr && !node->children.empty()) {
            toggle_expanded(path);
          }
        }
      }
    }
    return true;
  }
  if (verb == "grf.param.edit") {
    formats::GrfNode *node =
        selected_node_.empty() ? nullptr : node_at(selected_node_);
    if (node == nullptr) {
      return true;
    }
    const std::size_t index =
        static_cast<std::size_t>(std::strtoull(argument.c_str(), nullptr, 10));
    if (index >= node->parameters.size()) {
      return true;
    }
    param_index_ = index;
    param_name_ = node->parameters[index].name;
    param_value_ = node->parameters[index].value;
    param_modal_ = true;
    if (services.focus_scope) {
      services.focus_scope("grf-param-modal");
    }
    if (services.focus_element) {
      services.focus_element("grf-param-value");
    }
    return true;
  }
  if (verb == "grf.param.value") {
    param_value_ = read_input(services, param_value_);
    return true;
  }
  if (verb == "grf.param.confirm") {
    formats::GrfNode *node =
        selected_node_.empty() ? nullptr : node_at(selected_node_);
    if (node != nullptr && param_index_ < node->parameters.size()) {
      node->parameters[param_index_].value = param_value_;
      notify(services, "grfEditor.parameterUpdated", "Parameter Updated",
             ToastVariant::Update);
    }
    param_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (verb == "grf.param.cancel") {
    param_modal_ = false;
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (verb == "grf.file.add") {
    if (grf_.has_value()) {
      add_file_dialog();
    }
    return true;
  }
  if (verb == "grf.file.delete") {
    if (grf_.has_value()) {
      const std::size_t index =
          static_cast<std::size_t>(std::strtoull(argument.c_str(), nullptr, 10));
      if (index < grf_->files.size()) {
        const std::string removed = grf_->files[index].filename;
        grf_->files.erase(grf_->files.begin() + static_cast<std::ptrdiff_t>(index));
        notify_named(services, "grfEditor.removed", "Removed: {{name}}", removed,
                     ToastVariant::Error);
      }
    }
    return true;
  }
  return false;
}

bool GrfEditorView::on_escape(UiServices &services) {
  if (param_modal_) {
    close_modals(services);
    return true;
  }
  if (services.navigate) {
    services.navigate("devtools");
  }
  return true;
}
} // namespace emerald::ui
