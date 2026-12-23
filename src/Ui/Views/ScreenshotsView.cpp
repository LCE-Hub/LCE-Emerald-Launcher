#include "Ui/Views/ScreenshotsView.hpp"
#include "Audio/AudioEngine.hpp"
#include "Config/ConfigStore.hpp"
#include "Core/Paths.hpp"
#include "Instances/InstanceManager.hpp"
#include "Platform/Platform.hpp"
#include "Ui/EditionResolver.hpp"
#include "lazuli/I18n.hpp"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
namespace emerald::ui {
namespace {
std::string format_date(std::uint64_t timestamp) {
  if (timestamp == 0) {
    return "";
  }
  const std::time_t time = static_cast<std::time_t>(timestamp);
  std::tm local{};
#if defined(_WIN32)
  localtime_s(&local, &time);
#else
  localtime_r(&time, &local);
#endif
  char buffer[64];
  if (std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M", &local) == 0) {
    return "";
  }
  return std::string(buffer);
}

void append_screenshots(const std::filesystem::path &dir,
                        const std::string &instance_id,
                        std::vector<ScreenshotsView::ScreenshotEntry> &out) {
  std::error_code error;
  if (!std::filesystem::exists(dir, error) ||
      !std::filesystem::is_directory(dir, error)) {
    return;
  }
  for (const std::filesystem::directory_entry &entry :
       std::filesystem::directory_iterator(dir, error)) {
    if (error) {
      break;
    }
    std::error_code file_error;
    if (!entry.is_regular_file(file_error)) {
      continue;
    }
    const std::filesystem::path path = entry.path();
    if (path.extension() != ".png") {
      continue;
    }
    std::uint64_t date = 0;
    const std::filesystem::file_time_type modified =
        std::filesystem::last_write_time(path, file_error);
    if (!file_error) {
      const auto system_time =
          std::chrono::time_point_cast<std::chrono::system_clock::duration>(
              modified - std::filesystem::file_time_type::clock::now() +
              std::chrono::system_clock::now());
      date = static_cast<std::uint64_t>(
          std::chrono::duration_cast<std::chrono::seconds>(
              system_time.time_since_epoch())
              .count());
    }
    ScreenshotsView::ScreenshotEntry screenshot;
    screenshot.path = path.string();
    screenshot.instance_id = instance_id;
    screenshot.name = path.filename().string();
    screenshot.date = date;
    out.push_back(std::move(screenshot));
  }
}
} // namespace

void ScreenshotsView::on_enter() {
  loaded_ = false;
  selected_path_.clear();
  delete_confirm_ = false;
}

bool ScreenshotsView::on_escape(UiServices &services) {
  if (delete_confirm_) {
    delete_confirm_ = false;
    if (services.audio != nullptr) {
      services.audio->play_back();
    }
    return true;
  }
  if (!selected_path_.empty()) {
    selected_path_.clear();
    if (services.audio != nullptr) {
      services.audio->play_back();
    }
    return true;
  }
  if (services.audio != nullptr) {
    services.audio->play_back();
  }
  if (services.navigate != nullptr) {
    services.navigate("home");
  }
  return true;
}

void ScreenshotsView::refresh(const UiServices &services) const {
  screenshots_.clear();
  if (services.config == nullptr) {
    return;
  }

  const std::filesystem::path instances_root = core::instances_dir();
  std::error_code error;
  if (std::filesystem::exists(instances_root, error)) {
    for (const std::filesystem::directory_entry &entry :
         std::filesystem::directory_iterator(instances_root, error)) {
      if (error) {
        break;
      }
      std::error_code dir_error;
      if (!entry.is_directory(dir_error)) {
        continue;
      }
      const std::string instance_id = entry.path().filename().string();
      append_screenshots(entry.path() / "screenshots", instance_id, screenshots_); //neo: the standard path for screenshots
      append_screenshots(entry.path() / "Windows64" / "GameHDD", instance_id, screenshots_); //neo: the fuckass smartcmd path
    }
  }

  const config::AppConfig &config = services.config->data();
  if (config.custom_editions.has_value()) {
    for (const config::CustomEdition &edition : *config.custom_editions) {
      if (!edition.path.has_value() || edition.path->empty()) {
        continue;
      }
      const std::filesystem::path base(*edition.path);
      append_screenshots(base / "screenshots", edition.id, screenshots_);
      append_screenshots(base / "Windows64" / "GameHDD", edition.id, screenshots_);
    }
  }

  if (config.custom_paths.has_value()) {
    for (const auto &[id, path] : *config.custom_paths) {
      if (path.empty()) {
        continue;
      }
      const std::filesystem::path base(path);
      append_screenshots(base / "screenshots", id, screenshots_);
      append_screenshots(base / "Windows64" / "GameHDD", id, screenshots_);
    }
  }

  std::sort(screenshots_.begin(), screenshots_.end(),
            [](const ScreenshotEntry &a, const ScreenshotEntry &b) {
              if (a.date != b.date) {
                return a.date > b.date;
              }
              return a.name < b.name;
            });

  std::unordered_set<std::string> seen_paths;
  seen_paths.reserve(screenshots_.size());
  std::vector<ScreenshotEntry> deduped;
  deduped.reserve(screenshots_.size());
  for (ScreenshotEntry &entry : screenshots_) {
    if (!seen_paths.insert(entry.path).second) {
      continue;
    }
    deduped.push_back(std::move(entry));
  }
  screenshots_ = std::move(deduped);
  if (!selected_path_.empty() &&
      !seen_paths.contains(selected_path_)) {
    selected_path_.clear();
    delete_confirm_ = false;
  }
  loaded_ = true;
}

std::string ScreenshotsView::edition_logo(const std::string &instance_id,
                                          const UiServices &services) const {
  if (services.config == nullptr) {
    return "";
  }
  const std::optional<instances::Edition> edition =
      find_config_edition(services.config->data(), instance_id);
  if (!edition.has_value()) {
    return "";
  }
  if (!edition->logo.empty()) {
    return edition->logo;
  }
  return edition->title_image;
}

Json ScreenshotsView::data(const UiServices &services) const {
  Json data = Json::object();
  if (!loaded_) {
    refresh(services);
  }

  data["loading"] = false;
  data["empty"] = screenshots_.empty();
  data["hasScreenshots"] = !screenshots_.empty();
  data["hasSelection"] = !selected_path_.empty();
  data["deleteConfirm"] = delete_confirm_;
  data["showSelectionModal"] = !selected_path_.empty() && !delete_confirm_;
  std::vector<Json> rows;
  Json current_row = Json::object();
  int column = 0;
  auto flush_row = [&]() {
    for (int i = column; i < 4; ++i) {
      const std::string key = "c" + std::to_string(i);
      current_row["has" + std::to_string(i)] = false;
      current_row[key] = Json::object();
    }
    rows.push_back(current_row);
    current_row = Json::object();
    column = 0;
  };

  std::unordered_map<std::string, std::string> logo_cache;
  const auto logo_for = [&](const std::string &instance_id)
      -> const std::string & {
    const auto found = logo_cache.find(instance_id);
    if (found != logo_cache.end()) {
      return found->second;
    }
    return logo_cache.emplace(instance_id,
                              edition_logo(instance_id, services))
        .first->second;
  };

  for (const ScreenshotEntry &entry : screenshots_) {
    Json item = Json::object();
    item["path"] = entry.path;
    item["name"] = entry.name;
    item["date"] = format_date(entry.date);
    item["action"] = "screenshots.select:" + entry.path;
    const std::string &logo = logo_for(entry.instance_id);
    item["hasLogo"] = !logo.empty();
    item["logo"] = logo;
    const std::string key = "c" + std::to_string(column);
    current_row["has" + std::to_string(column)] = true;
    current_row[key] = item;
    ++column;
    if (column == 4) {
      flush_row();
    }
  }
  if (column != 0) {
    flush_row();
  }
  data["rows"] = rows;
  Json selected = Json::object();
  selected["path"] = "";
  selected["name"] = "";
  selected["date"] = "";
  selected["logo"] = "";
  selected["hasLogo"] = false;
  for (const ScreenshotEntry &entry : screenshots_) {
    if (entry.path == selected_path_) {
      const std::string date = format_date(entry.date);
      std::string date_label = date;
      if (services.i18n != nullptr && !date.empty()) {
        std::string tmpl = services.i18n->translate("screenshots.capturedOn");
        const std::size_t pos = tmpl.find("{{date}}");
        if (pos != std::string::npos) {
          tmpl.replace(pos, 8, date);
        }
        date_label = tmpl;
      }
      selected["path"] = entry.path;
      selected["name"] = entry.name;
      selected["date"] = date_label;
      const std::string &logo = logo_for(entry.instance_id);
      selected["logo"] = logo;
      selected["hasLogo"] = !logo.empty();
      break;
    }
  }
  data["selected"] = selected;
  return data;
}

bool ScreenshotsView::action(std::string_view name, UiServices &services) {
  const std::string action_name(name);
  const std::size_t colon = action_name.find(':');
  const std::string verb =
      colon == std::string::npos ? action_name : action_name.substr(0, colon);
  const std::string argument =
      colon == std::string::npos ? std::string() : action_name.substr(colon + 1);
  if (verb == "screenshots.refresh") {
    refresh(services);
    return true;
  }
  if (verb == "screenshots.select") {
    selected_path_ = argument;
    delete_confirm_ = false;
    if (services.audio != nullptr) {
      services.audio->play_press();
    }
    return true;
  }
  if (verb == "screenshots.close") {
    selected_path_.clear();
    delete_confirm_ = false;
    if (services.audio != nullptr) {
      services.audio->play_back();
    }
    return true;
  }
  if (verb == "screenshots.open_folder") {
    const std::string target =
        argument.empty() ? selected_path_ : argument;
    if (!target.empty()) {
      const std::filesystem::path path(target);
      const std::filesystem::path parent = path.parent_path();
      if (!parent.empty()) {
        platform::open_path(parent);
      }
    }
    if (services.audio != nullptr) {
      services.audio->play_press();
    }
    return true;
  }
  if (verb == "screenshots.delete") {
    delete_confirm_ = true;
    if (services.audio != nullptr) {
      services.audio->play_press();
    }
    return true;
  }
  if (verb == "screenshots.delete.cancel") {
    delete_confirm_ = false;
    if (services.audio != nullptr) {
      services.audio->play_back();
    }
    return true;
  }
  if (verb == "screenshots.delete.confirm") {
    if (!selected_path_.empty()) {
      std::error_code error;
      std::filesystem::remove(selected_path_, error);
      selected_path_.clear();
      delete_confirm_ = false;
      refresh(services);
    }
    if (services.audio != nullptr) {
      services.audio->play_press();
    }
    return true;
  }
  return false;
}
} // namespace emerald::ui
