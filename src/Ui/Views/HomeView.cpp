#include "Ui/Views/HomeView.hpp"
#include "Config/ConfigStore.hpp"
#include "Launch/LaunchService.hpp"
#include "Core/Log.hpp"
#include "Instances/InstanceManager.hpp"
#include "Launch/Servers.hpp"
#include "Platform/Platform.hpp"
#include "Ui/EditionResolver.hpp"
#include "Ui/Splashes.hpp"
#include <algorithm>
#include <cctype>
#include <random>
namespace emerald::ui {
namespace {
std::size_t random_splash_index() {
  const auto &items = splashes();
  if (items.empty()) {
    return 0;
  }
  static std::mt19937 rng{std::random_device{}()};
  std::uniform_int_distribution<std::size_t> dist(0, items.size() - 1);
  return dist(rng);
}
} // namespace

Json HomeView::data(const UiServices &services) const {
  if (!splash_initialized_) {
    splash_index_ = random_splash_index();
    splash_initialized_ = true;
  }
  bool installed = false;
  std::string profile = "legacy_evolved";
  Json data = Json::object();
  data["titleImage"] = "/images/MenuTitle.png";
  data["splashText"] = splashes().empty() ? "" : splashes()[splash_index_ % splashes().size()];
  data["username"] = "";
  data["usernameWidth"] = "65px";
  data["profile"] = "legacy_evolved";
  data["language"] = "en";
  data["isDesktop"] = platform::current_os() != platform::Os::Android;
  if (services.config != nullptr) {
    const config::AppConfig &config = services.config->data();
    const instances::InstanceManager instance_manager(config);
    profile = config.profile.value_or("legacy_evolved");
    installed = instance_manager.is_installed(profile);
    data["username"] = config.username;
    data["profile"] = profile;
    data["language"] = config.language.value_or("en");
    const std::optional<instances::Edition> edition =
        find_config_edition(config, profile);
    if (edition.has_value() && !edition->title_image.empty()) {
      data["titleImage"] = edition->title_image;
    }
    if (config.bedrock_enabled.value() == true) data["titleImage"] = "/images/marketplacetitle.png";
  }
  std::string running_id;
  if (services.launch != nullptr) {
    const launch::LaunchSnapshot snapshot = services.launch->snapshot();
    data["gameRunning"] = snapshot.running;
    data["runningId"] = snapshot.instance_id;
    data["gameError"] = snapshot.message;
    data["showLog"] = services.launch->show_log();
    data["hasLog"] = services.launch->has_log();
    data["gameLog"] = services.launch->last_log();
    if (snapshot.running) {
      running_id = snapshot.instance_id;
    }
  }
  data["showPlay"] = installed && !(running_id == profile);
  data["showStop"] = (running_id == profile);
  data["showIdle"] = !installed && !(running_id == profile);
  if (services.config != nullptr) {
    const config::AppConfig &config = services.config->data();
    std::string skin_url;
    if (config.skin_base64.has_value() && !config.skin_base64->empty()) {
      skin_url = "data:image/png;base64," + *config.skin_base64;
    } else {
      skin_url = config.skin_source.value_or("/images/Default.png");
    }
    data["skinSource"] = skin_url;
    data["skinSlim"] = config.skin_slim.value_or(false);
    std::string cape_url;
    if (config.cape_base64.has_value() && !config.cape_base64->empty()) {
      cape_url = "data:image/png;base64," + *config.cape_base64;
    } else {
      cape_url = config.cape_source.value_or("");
    }
    data["capeSource"] = cape_url;
    std::string lowered;
    lowered.reserve(config.username.size());
    for (const char character : config.username) {
      lowered.push_back(
          static_cast<char>(std::tolower(static_cast<unsigned char>(character))));
    }
    data["ears"] = lowered == "deadmau5";
    data["flip"] = lowered == "dinnerbone" || lowered == "grumm";
    const int username_width = static_cast<int>(
        (std::max(config.username.size(), std::size_t{3}) + 2) * 13);
    data["usernameWidth"] = std::to_string(username_width) + "px";
    data["usernameLeft"] = std::to_string((220 - username_width) / 2.0) + "px";
  }
  return data;
}

bool HomeView::action(std::string_view name, UiServices &services) {
  if (name == "home.splash") {
    splash_index_ = random_splash_index();
    return true;
  }
  if (services.config == nullptr) {
    return false;
  }

  const std::string action(name);
  const std::size_t colon = action.find(':');
  const std::string verb =
      colon == std::string::npos ? action : action.substr(0, colon);
  const std::string argument =
      colon == std::string::npos ? std::string() : action.substr(colon + 1);
  if (name == "quit") {
    if (services.quit) {
      services.quit();
    }
    return true;
  }
  if (verb == "versions.launch") {
    if (services.launch == nullptr) {
      return false;
    }
    if (services.launch->start(argument, launch::partnership_servers())) {
      status_.clear();
    } else {
      status_ = services.launch->snapshot().message;
    }
    return true;
  }
  if (verb == "versions.stop") {
    if (services.launch != nullptr) {
      services.launch->stop();
    }
    return true;
  }
  if (verb == "home.username") {
    const std::string entered = services.read_text_input();
    if (!entered.empty()) {
      services.config->data().username = entered.substr(0, 16);
      services.config->save();
    }
    return true;
  }
  return false;
}

void HomeView::on_enter() {
  splash_index_ = random_splash_index();
  splash_initialized_ = true;
}

bool HomeView::on_escape(UiServices &) {
  return true;
}
} // namespace emerald::ui
