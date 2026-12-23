#include "Ui/Views/OverlayView.hpp"
#include "Audio/AudioEngine.hpp"
#include "Config/ConfigStore.hpp"
#include "Core/Fs.hpp"
#include "Instances/DownloadManager.hpp"
#include "Launch/LaunchService.hpp"
#include "Ui/EditionResolver.hpp"
#include "lazuli/I18n.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <optional>
#include <vector>
namespace emerald::ui {
namespace {
constexpr std::size_t kMaxDisplayLines = 5000;
std::mutex g_game_log_save_mutex;
std::optional<std::string> g_game_log_save_path;
void SDLCALL game_log_save_callback(void *, const char *const *filelist, int) {
  if (filelist == nullptr || filelist[0] == nullptr) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_game_log_save_mutex);
  g_game_log_save_path = std::string(filelist[0]);
}

const char *toast_icon_for(ToastVariant variant) {
  switch (variant) {
  case ToastVariant::Update:
    return "/images/Update_Icon.png";
  case ToastVariant::Steam:
    return "/images/steam.png";
  case ToastVariant::Error:
    break;
  }
  return "/images/Error_Cross_Icon.png";
}

std::string percent_string(double percent) {
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "%.1f", percent);
  return buffer;
}

std::vector<std::string> split_lines(std::string_view log) {
  std::vector<std::string> lines;
  std::size_t begin = 0;
  while (begin <= log.size()) {
    const std::size_t end = log.find('\n', begin);
    const std::size_t length =
        end == std::string_view::npos ? std::string_view::npos : end - begin;
    lines.emplace_back(log.substr(begin, length));
    if (end == std::string_view::npos) {
      break;
    }
    begin = end + 1;
  }
  return lines;
}

void replace_all(std::string &value, std::string_view from, std::string_view to) {
  std::size_t pos = value.find(from);
  while (pos != std::string::npos) {
    value.replace(pos, from.size(), to);
    pos = value.find(from, pos + to.size());
  }
}
} // namespace

bool OverlayView::is_remote_source(const std::string &source) {
  return source.rfind("http", 0) == 0 || source.rfind("data:", 0) == 0 ||
         source.rfind("blob:", 0) == 0;
}

std::string OverlayView::icon_for_edition(
    const std::optional<instances::Edition> &edition) {
  if (edition.has_value()) {
    if (!edition->logo.empty() && !is_remote_source(edition->logo)) {
      return edition->logo;
    }
    if (!edition->title_image.empty() &&
        !is_remote_source(edition->title_image)) {
      return edition->title_image;
    }
  }
  return "/images/Download_Icon.png";
}

std::string OverlayView::text(const UiServices &services, const char *key, const char *fallback) {
  return services.i18n != nullptr ? services.i18n->translate(key, fallback)
                                  : std::string(fallback);
}

std::string OverlayView::showing_last_text(const UiServices &services,
                                           std::size_t shown,
                                           std::size_t total) {
  std::string result = text(services, "modals.gameLog.showingLast", "Showing last {{shown}} lines of {{total}}.");
  replace_all(result, "{{shown}}", std::to_string(shown));
  replace_all(result, "{{total}}", std::to_string(total));
  return result;
}

std::string OverlayView::line_color(std::string_view line) {
  std::size_t pos = 0;
  while (pos < line.size() && std::isspace(static_cast<unsigned char>(line[pos])) != 0) {
    ++pos;
  }
  std::size_t hex_end = pos;
  while (hex_end < line.size() && hex_end - pos < 8 &&
         std::isxdigit(static_cast<unsigned char>(line[hex_end])) != 0) {
    ++hex_end;
  }
  if (hex_end > pos && hex_end < line.size() && line[hex_end] == ':') {
    pos = hex_end + 1;
  }
  struct Channel {
    std::string_view name;
    const char *color;
  };
  static constexpr Channel channels[] = {
      {"err:", "#FF5555"},       {"fixme:", "#FFFF55"},
      {"warn:", "#FFB347"},      {"trace:", "#7FFF7F"},
      {"debugstr:", "#55FFFF"},
  };
  const std::string_view remaining = line.substr(pos);
  for (const Channel &channel : channels) {
    if (remaining.starts_with(channel.name)) {
      return channel.color;
    }
  }
  return "#E0E0E0";
}

bool OverlayView::game_log_visible(const UiServices &services) const {
  return services.launch != nullptr && services.launch->show_log() &&
         !services.launch->last_log().empty();
}

Json OverlayView::data(const UiServices &services) const {
  Json data = Json::object();
  data["downloads"] = Json::array();
  data["toasts"] = Json::array();
  data["showDownloads"] = false;
  data["showToasts"] = false;
  data["showGameLog"] = false;
  data["overlayVisible"] = false;
  const auto translate = [&services](const char *key, const char *fallback) {
    return services.i18n != nullptr
               ? services.i18n->translate(key, fallback)
               : std::string(fallback);
  };

  if (services.downloads != nullptr) {
    for (const instances::DownloadInfo &info :
         services.downloads->snapshots()) {
      if (!info.snapshot.active()) {
        continue;
      }
      const std::string &id = info.instance_id;
      std::optional<instances::Edition> edition;
      if (services.config != nullptr) {
        edition = find_config_edition(services.config->data(), id);
      }
      const double percent = std::clamp(info.snapshot.percent, 0.0, 100.0);
      const int shown = static_cast<int>(std::floor(percent));
      const std::string name =
          edition.has_value()
              ? edition->name
              : id.rfind("runner_", 0) == 0
                    ? id.substr(7)
                    : translate("download.gameFiles", "Game Files");
      Json entry = Json::object();
      entry["id"] = id;
      entry["name"] = name;
      entry["icon"] = icon_for_edition(edition);
      entry["percent"] = percent_string(percent);
      entry["percentText"] = std::to_string(shown);
      data["downloads"].push_back(std::move(entry));
    }
    data["showDownloads"] = !data["downloads"].empty();
  }

  if (services.notifications != nullptr) {
    const std::string error_title =
        translate("common.error", "Error");
    for (const Toast &toast : services.notifications->toasts()) {
      Json entry = Json::object();
      entry["id"] = toast.id;
      entry["title"] =
          toast.title.empty() ? error_title : toast.title;
      entry["message"] = toast.message;
      entry["icon"] = toast_icon_for(toast.variant);
      data["toasts"].push_back(std::move(entry));
    }
    data["showToasts"] = !data["toasts"].empty();
  }

  const bool show_game_log = game_log_visible(services);
  data["showGameLog"] = show_game_log;
  if (show_game_log) {
    const std::string log = services.launch->last_log();
    if (cached_log_ != log) {
      cached_log_ = log;
      cached_lines_ = Json::array();
      const std::vector<std::string> lines = split_lines(log);
      cached_total_lines_ = lines.size();
      const std::size_t start =
          lines.size() > kMaxDisplayLines ? lines.size() - kMaxDisplayLines : 0;
      for (std::size_t i = start; i < lines.size(); ++i) {
        Json entry = Json::object();
        entry["text"] = lines[i];
        entry["color"] = line_color(lines[i]);
        cached_lines_.push_back(std::move(entry));
      }
    }
    data["logLines"] = cached_lines_;
    data["showLogTruncated"] = cached_total_lines_ > kMaxDisplayLines;
    data["showingLastText"] =
        showing_last_text(services, kMaxDisplayLines, cached_total_lines_);
    data["logFeedback"] = feedback_;
  } else {
    cached_log_.clear();
    cached_lines_ = Json::array();
    cached_total_lines_ = 0;
    feedback_.clear();
    data["logLines"] = Json::array();
    data["showLogTruncated"] = false;
    data["showingLastText"] = "";
    data["logFeedback"] = "";
  }

  data["overlayVisible"] =
      data["showDownloads"].get<bool>() || data["showToasts"].get<bool>() ||
      show_game_log;
  return data;
}

bool OverlayView::action(std::string_view name, UiServices &services) {
  return game_log_action(name, services);
}

bool OverlayView::game_log_action(std::string_view name, UiServices &services) {
  if (services.launch == nullptr || !services.launch->show_log()) {
    return false;
  }
  const std::string action(name);
  if (action == "gamelog.close") {
    if (services.audio != nullptr) {
      services.audio->play_back();
    }
    feedback_.clear();
    services.launch->dismiss_log();
    if (services.invalidate) {
      services.invalidate();
    }
    return true;
  }
  if (action == "gamelog.copy") {
    if (services.audio != nullptr) {
      services.audio->play_press();
    }
    const std::string log = services.launch->last_log();
    const bool ok = SDL_SetClipboardText(log.c_str());
    feedback_ =
        text(services,
             ok ? "modals.gameLog.copied" : "modals.gameLog.failedToCopy",
             ok ? "Copied to clipboard!" : "Failed to copy.");
    if (services.invalidate) {
      services.invalidate();
    }
    return true;
  }
  if (action == "gamelog.save") {
    if (services.audio != nullptr) {
      services.audio->play_press();
    }
    SDL_DialogFileFilter filters[] = {{"Files", "txt;log"}, {"All files", "*"}};
    int count = 0;
    SDL_Window **windows = SDL_GetWindows(&count);
    SDL_Window *window = count > 0 ? windows[0] : nullptr;
    SDL_free(windows);
    SDL_ShowSaveFileDialog(game_log_save_callback, nullptr, window, filters, 2, "game-log.txt");
    return true;
  }
  return false;
}

bool OverlayView::consume_game_log_save(UiServices &services) {
  std::optional<std::string> path;
  {
    std::lock_guard<std::mutex> lock(g_game_log_save_mutex);
    if (!g_game_log_save_path.has_value()) {
      return false;
    }
    path = std::move(*g_game_log_save_path);
    g_game_log_save_path.reset();
  }
  bool ok = false;
  if (services.launch != nullptr && !path->empty()) {
    ok = core::write_file(*path, services.launch->last_log());
  }
  feedback_ = text(services, ok ? "modals.gameLog.saved" : "modals.gameLog.failedToSave", ok ? "Saved!" : "Failed to save.");
  if (services.invalidate) {
    services.invalidate();
  }
  return true;
}
} // namespace emerald::ui
