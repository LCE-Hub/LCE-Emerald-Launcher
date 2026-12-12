#include "Ui/Views/SetupView.hpp"
#include "Audio/AudioEngine.hpp"
#include "Config/ConfigStore.hpp"
#include "Launch/LaunchService.hpp"
#include "Instances/Runners.hpp"
#include "Launch/MacosRuntime.hpp"
#include "Platform/Platform.hpp"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <optional>
namespace emerald::ui {
namespace {
std::string trimmed(std::string_view value) {
  std::size_t begin = 0;
  while (begin < value.size() &&
         std::isspace(static_cast<unsigned char>(value[begin])) != 0) {
    ++begin;
  }
  std::size_t end = value.size();
  while (end > begin &&
         std::isspace(static_cast<unsigned char>(value[end - 1])) != 0) {
    --end;
  }
  return std::string(value.substr(begin, end - begin));
}

const char *stage_name(launch::MacosSetupStage stage) {
  switch (stage) {
  case launch::MacosSetupStage::resolving:
    return "RESOLVING";
  case launch::MacosSetupStage::downloading:
    return "DOWNLOADING";
  case launch::MacosSetupStage::extracting:
    return "EXTRACTING";
  case launch::MacosSetupStage::initializing:
    return "INITIALIZING";
  case launch::MacosSetupStage::dxvk_downloading:
    return "DXVK DOWNLOAD";
  case launch::MacosSetupStage::dxvk_extracting:
    return "DXVK EXTRACT";
  case launch::MacosSetupStage::patching:
    return "PATCHING";
  case launch::MacosSetupStage::done:
    return "DONE";
  case launch::MacosSetupStage::failed:
    return "FAILED";
  case launch::MacosSetupStage::idle:
    break;
  }
  return "";
}

bool starts_with(std::string_view value, std::string_view prefix) {
  return value.size() >= prefix.size() &&
         value.substr(0, prefix.size()) == prefix;
}

std::string with_value(std::string text, int value) {
  const std::string placeholder = "{{value}}";
  const std::size_t marker = text.find(placeholder);
  if (marker != std::string::npos) {
    text.replace(marker, placeholder.size(), std::to_string(value));
  }
  return text;
}
}

std::string SetupView::translate(const UiServices &services,
                                 std::string_view key,
                                 std::string_view fallback) const {
  if (services.i18n == nullptr) {
    return std::string(fallback);
  }
  return services.i18n->translate(std::string(key), std::string(fallback));
}

void SetupView::ensure_initialized(const UiServices &services) const {
  if (initialized_) {
    return;
  }
  initialized_ = true;
  const platform::Os os = platform::current_os();
  is_linux_ = os == platform::Os::Linux;
  is_mac_ = os == platform::Os::Macos;
  is_android_ = os == platform::Os::Android;
  animations_enabled_ = true;
  enable_rpc_ = !is_android_;
  if (services.config == nullptr) {
    return;
  }
  const config::AppConfig &config = services.config->data();
  username_ = config.username;
  enable_rpc_ = config.rpc_enabled.value_or(!is_android_);
  animations_enabled_ = config.animations_enabled.value_or(true);
  vfx_enabled_ = config.vfx_enabled.value_or(true);
  music_vol_ = config.music_vol.value_or(50);
  sfx_vol_ = config.sfx_vol.value_or(100);
  selected_runner_ = config.linux_runner.value_or("");
  if (is_mac_) {
    runtime_installed_ = config.macos_runtime_installed.value_or(false) ||
                         platform::macos_runtime_installed();
  }
  if (is_linux_) {
    for (const instances::Runner &runner :
         instances::RunnerManager().available()) {
      runners_.push_back(RunnerOption{runner.id, runner.name});
    }
    if (!selected_runner_.empty()) {
      const bool found = std::any_of(
          runners_.begin(), runners_.end(),
          [this](const RunnerOption &option) {
            return option.id == selected_runner_;
          });
      if (!found) {
        selected_runner_.clear();
      }
    }
  }
}

void SetupView::refresh_progress(const UiServices &services) const {
  if (services.launch == nullptr) {
    return;
  }
  const launch::MacosSetupProgress progress =
      services.launch->macos_runtime().progress();
  if (progress.active()) {
    runtime_was_active_ = true;
    runtime_installing_ = true;
    runtime_stage_ = stage_name(progress.stage);
    runtime_message_ = progress.message;
    runtime_has_percent_ = progress.percent.has_value();
    runtime_percent_ = progress.percent.has_value()
                           ? std::clamp(static_cast<int>(*progress.percent), 0,
                                        100)
                           : 0;
    return;
  }
  if (!runtime_was_active_) {
    return;
  }
  runtime_was_active_ = false;
  runtime_installing_ = false;
  runtime_has_percent_ = false;
  runtime_error_.clear();
  if (progress.stage == launch::MacosSetupStage::done) {
    runtime_installed_ = true;
    runtime_message_ = translate(services, "setup.macosCompleted",
                                 "Setup completed successfully!");
    if (services.config != nullptr) {
      services.config->data().macos_runtime_installed = true;
      services.config->save();
    }
    return;
  }
  runtime_error_ = progress.message;
  std::string failed = translate(services, "setup.macosFailed",
                                 "Setup failed: {{error}}");
  const std::size_t marker = failed.find("{{error}}");
  if (marker != std::string::npos) {
    failed.replace(marker, 9, runtime_error_);
  }
  runtime_message_ = failed;
}

bool SetupView::can_proceed(const UiServices &services) const {
  (void)services;
  if (step_ == 0) {
    return !trimmed(username_).empty();
  }
  if (step_ == 1 && is_mac_) {
    return runtime_installed_ && !runtime_installing_;
  }
  return true;
}

bool SetupView::has_compat_step() const {
  return is_linux_ || is_mac_;
}

int SetupView::next_step() const {
  if (step_ == 0) {
    return has_compat_step() ? 1 : 2;
  }
  if (step_ == 1) {
    return 2;
  }
  return step_;
}

Json SetupView::data(const UiServices &services) const {
  ensure_initialized(services);
  if (is_mac_) {
    refresh_progress(services);
  }
  Json data = Json::object();
  const bool compat_step = has_compat_step();
  const int total_steps = compat_step ? 3 : 2;
  for (int index = 0; index < 3; ++index) {
    data["step" + std::to_string(index)] = step_ == index;
    const std::string key = "tab" + std::to_string(index) + "Class";
    data[key] = step_ == index
                    ? "lce-tab-active"
                    : index > step_ ? "lce-tab-locked" : "lce-tab";
  }
  data["stepIndex"] = step_;
  const int ordinal = !compat_step && step_ == 2 ? 2 : step_ + 1;
  data["stepCounter"] =
      std::to_string(ordinal) + " / " + std::to_string(total_steps);
  const char *const titles[] = {"setup.letsConfigure",
                                "setup.compatibilityRuntime",
                                "setup.finishHeading"};
  const char *const fallbacks[] = {"Let's configure your launcher",
                                   "Compatibility Runtime", "All set!"};
  data["stepTitle"] =
      translate(services, titles[static_cast<std::size_t>(step_)],
                fallbacks[static_cast<std::size_t>(step_)]);
  data["backVisible"] = step_ > 0;
  data["backHidden"] = step_ == 0;
  data["nextLabel"] =
      translate(services, step_ == 2 ? "common.finish" : "common.next",
                step_ == 2 ? "Finish" : "Next");
  data["nextEnabled"] = can_proceed(services);
  data["nextClass"] =
      can_proceed(services) ? "lce-action" : "lce-action lce-action-disabled";
  data["username"] = username_;
  data["usernameEmpty"] = trimmed(username_).empty();
  data["isLinux"] = is_linux_;
  data["isMac"] = is_mac_;
  data["isAndroid"] = is_android_;
  data["isWindows"] = !is_linux_ && !is_mac_ && !is_android_;
  const int music = static_cast<int>(std::min<std::uint32_t>(music_vol_, 100));
  const int sfx = static_cast<int>(std::min<std::uint32_t>(sfx_vol_, 100));
  const std::string on_label = translate(services, "common.on", "ON");
  const std::string off_label = translate(services, "common.off", "OFF");
  data["showRpc"] = !is_android_;
  data["enableRpc"] = enable_rpc_;
  data["animationsEnabled"] = animations_enabled_;
  data["vfxEnabled"] = vfx_enabled_;
  data["rpcValue"] = enable_rpc_ ? on_label : off_label;
  data["rpcButtonClass"] =
      enable_rpc_ ? "lce-option lce-option-on" : "lce-option";
  data["vfxValue"] = vfx_enabled_ ? on_label : off_label;
  data["vfxButtonClass"] =
      vfx_enabled_ ? "lce-option lce-option-on" : "lce-option";
  data["animationsValue"] = animations_enabled_ ? on_label : off_label;
  data["musicValue"] = std::to_string(music);
  data["soundValue"] = std::to_string(sfx);
  data["musicLabel"] = with_value(
      translate(services, "settings.music", "Music: {{value}}%"), music);
  data["soundLabel"] = with_value(
      translate(services, "settings.sound", "Sound: {{value}}%"), sfx);

  Json runners = Json::array();
  for (const RunnerOption &option : runners_) {
    Json row = Json::object();
    row["id"] = option.id;
    row["name"] = option.name;
    const bool selected = option.id == selected_runner_;
    row["selected"] = selected;
    row["rowClass"] = selected ? "lce-runner lce-runner-selected" : "lce-runner";
    row["selectedLabel"] =
        selected ? translate(services, "setup.selected", "Selected") : "";
    runners.push_back(std::move(row));
  }
  data["runners"] = runners;
  data["noRunners"] = runners_.empty();
  data["hasRunner"] = !selected_runner_.empty();
  data["readyBadge"] = translate(services, "setup.ready", "READY");
  data["runtimeInstalled"] = runtime_installed_;
  data["runtimeNotInstalled"] = !runtime_installed_;
  data["runtimeBusy"] = runtime_installing_;
  data["runtimeIdle"] = !runtime_installing_;
  data["runtimeMessage"] = runtime_message_;
  data["runtimeError"] = runtime_error_;
  data["runtimeStage"] = runtime_stage_;
  data["runtimeHasPercent"] = runtime_has_percent_;
  data["runtimePercent"] = runtime_percent_;
  data["runtimePercentText"] = std::to_string(runtime_percent_) + "%";
  data["runtimeStatus"] =
      translate(services, runtime_installed_ ? "setup.runtimeDetected"
                                            : "setup.runtimeNotDetected",
                runtime_installed_ ? "Runtime Detected"
                                   : "Runtime Not Detected");
  data["runtimeDetail"] =
      translate(services, runtime_installed_ ? "setup.gptInstalled"
                                            : "setup.mustInstallRuntime",
                runtime_installed_ ? "Game Porting Toolkit 3 and Wine installed"
                                   : "You must install the runtime before proceeding.");
  data["runtimeAction"] =
      translate(services,
                runtime_installing_
                    ? "setup.installing"
                    : runtime_installed_ ? "setup.reinstallRuntime"
                                         : "setup.installRuntime",
                runtime_installing_ ? "Installing..."
                                    : runtime_installed_ ? "Reinstall Runtime"
                                                         : "Install Runtime");
  return data;
}

void SetupView::go_back() {
  if (step_ == 2) {
    step_ = has_compat_step() ? 1 : 0;
    return;
  }
  if (step_ == 1) {
    step_ = 0;
  }
}

void SetupView::complete(UiServices &services) {
  if (services.config == nullptr) {
    return;
  }
  config::AppConfig &config = services.config->data();
  config.username = username_;
  config.setup_completed = true;
  config.animations_enabled = animations_enabled_;
  config.vfx_enabled = vfx_enabled_;
  config.music_vol = music_vol_;
  config.sfx_vol = sfx_vol_;
  if (is_linux_) {
    if (selected_runner_.empty()) {
      config.linux_runner.reset();
    } else {
      config.linux_runner = selected_runner_;
    }
  }
  if (is_mac_) {
    config.macos_runtime_installed = runtime_installed_;
  }
  if (!is_android_) {
    config.rpc_enabled = enable_rpc_;
  }
  services.config->save();
  if (services.audio != nullptr) {
    services.audio->play_sfx("levelup.ogg");
  }
  if (services.navigate != nullptr) {
    services.navigate("home");
  }
}

bool SetupView::action(std::string_view name, UiServices &services) {
  ensure_initialized(services);
  const std::string action(name);
  if (action == "setup.username") {
    username_ = services.read_text_input();
    return true;
  }
  if (starts_with(action, "setup.toggle:")) {
    const std::string which = std::string(action.substr(13));
    if (which == "rpc") {
      enable_rpc_ = !enable_rpc_;
      if (services.config != nullptr) {
        services.config->data().rpc_enabled = enable_rpc_;
        services.config->save();
      }
      return true;
    }
    if (which == "vfx") {
      vfx_enabled_ = !vfx_enabled_;
      if (services.config != nullptr) {
        services.config->data().vfx_enabled = vfx_enabled_;
        services.config->save();
      }
      return true;
    }
    return false;
  }
  if (starts_with(action, "setup.music:")) {
    const int value =
        std::clamp(std::atoi(action.c_str() + 12), 0, 100);
    music_vol_ = static_cast<std::uint32_t>(value);
    if (services.audio != nullptr) {
      services.audio->set_music_volume(music_vol_);
    }
    if (services.config != nullptr) {
      services.config->data().music_vol = music_vol_;
      services.config->save();
    }
    return true;
  }
  if (starts_with(action, "setup.sfx:")) {
    const int value = std::clamp(std::atoi(action.c_str() + 10), 0, 100);
    sfx_vol_ = static_cast<std::uint32_t>(value);
    if (services.audio != nullptr) {
      services.audio->set_sfx_volume(sfx_vol_);
      services.audio->play_press();
    }
    if (services.config != nullptr) {
      services.config->data().sfx_vol = sfx_vol_;
      services.config->save();
    }
    return true;
  }
  if (starts_with(action, "setup.step:")) {
    const int target = std::atoi(action.c_str() + 11);
    if (target >= 0 && target <= step_ &&
        (has_compat_step() || target != 1)) {
      step_ = target;
    }
    return true;
  }
  if (action == "setup.back") {
    go_back();
    return true;
  }
  if (action == "setup.next") {
    if (!can_proceed(services)) {
      return true;
    }
    if (step_ == 0) {
      if (services.config != nullptr) {
        services.config->data().username = username_;
        services.config->save();
      }
      step_ = next_step();
    } else if (step_ == 1) {
      if (is_linux_ && services.config != nullptr) {
        if (selected_runner_.empty()) {
          services.config->data().linux_runner.reset();
        } else {
          services.config->data().linux_runner = selected_runner_;
        }
        services.config->save();
      }
      step_ = next_step();
    } else {
      complete(services);
    }
    return true;
  }
  if (starts_with(action, "setup.runner:")) {
    const std::string id = action.substr(13);
    for (const RunnerOption &option : runners_) {
      if (option.id == id) {
        selected_runner_ = id;
        break;
      }
    }
    return true;
  }
  if (action == "setup.installRuntime") {
    if (!is_mac_ || services.launch == nullptr ||
        services.launch->macos_runtime().active()) {
      return true;
    }
    runtime_error_.clear();
    runtime_installing_ = true;
    runtime_was_active_ = true;
    runtime_message_ = translate(services, "setup.macosPreparing",
                                 "Preparing macOS runtime setup...");
    const std::optional<std::string> proxy =
        services.config != nullptr ? services.config->data().http_proxy
                                   : std::nullopt;
    services.launch->macos_runtime().start(proxy);
    return true;
  }
  return false;
}

void SetupView::on_enter() {
  initialized_ = false;
  step_ = 0;
  runners_.clear();
  selected_runner_.clear();
  runtime_installed_ = false;
  runtime_installing_ = false;
  runtime_was_active_ = false;
  runtime_has_percent_ = false;
  runtime_percent_ = 0;
  runtime_stage_.clear();
  runtime_message_.clear();
  runtime_error_.clear();
}

bool SetupView::on_escape(UiServices &services) {
  ensure_initialized(services);
  go_back();
  return true;
}
} // namespace emerald::ui
