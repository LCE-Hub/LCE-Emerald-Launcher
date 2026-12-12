#include "Ui/Views/OptionsEditorView.hpp"
#include "Core/Fs.hpp"
#include "Platform/AndroidBridge.hpp"
#include "lazuli/Notifications.hpp"
#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <mutex>
namespace emerald::ui {
namespace {
std::optional<OptionsEditorView::PendingPick> g_pick;
std::mutex g_pick_mutex;

std::string text(const UiServices &services, const std::string &key,
                 const std::string &fallback) {
  return services.i18n != nullptr ? services.i18n->translate(key, fallback)
                                  : fallback;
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

int read_int(const std::string &value, int fallback) {
  if (value.empty()) {
    return fallback;
  }
  char *end = nullptr;
  const long parsed = std::strtol(value.c_str(), &end, 10);
  if (end == value.c_str()) {
    return fallback;
  }
  return static_cast<int>(parsed);
}

void SDLCALL pick_callback(void *userdata, const char *const *filelist, int) {
  const auto kind = static_cast<OptionsEditorView::PendingPick::Kind>(
      reinterpret_cast<std::intptr_t>(userdata));
  if (filelist == nullptr || filelist[0] == nullptr) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_pick_mutex);
  g_pick = OptionsEditorView::PendingPick{kind, std::string(filelist[0])};
}

SDL_Window *active_window() {
  int count = 0;
  SDL_Window **windows = SDL_GetWindows(&count);
  SDL_Window *window = count > 0 ? windows[0] : nullptr;
  SDL_free(windows);
  return window;
}

std::string pretty_name(const std::string &key) {
  std::string out;
  out.reserve(key.size() + 8);
  for (std::size_t i = 0; i < key.size(); ++i) {
    const char c = key[i];
    if (i > 0 && c >= 'A' && c <= 'Z') {
      out.push_back(' ');
      out.push_back(static_cast<char>(c - 'A' + 'a'));
    } else if (c == '_') {
      out.push_back(' ');
    } else {
      out.push_back(c);
    }
  }
  if (!out.empty()) {
    out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
  }
  return out;
}
}

std::vector<OptionsEditorView::ActionDef> OptionsEditorView::action_defs() {
  return {
      {"jump", "optionsEditor.action.jump", "Jump"},
      {"use", "optionsEditor.action.use", "Use"},
      {"action", "optionsEditor.action.action", "Action"},
      {"cycleHeldItemLeft", "optionsEditor.action.cycleHeldItemLeft",
       "Cycle Held Item Left"},
      {"cycleHeldItemRight", "optionsEditor.action.cycleHeldItemRight",
       "Cycle Held Item Right"},
      {"inventory", "optionsEditor.action.inventory", "Inventory"},
      {"drop", "optionsEditor.action.drop", "Drop"},
      {"sneakDismount", "optionsEditor.action.sneakDismount",
       "Sneak / Dismount"},
      {"crafting", "optionsEditor.action.crafting", "Crafting"},
      {"changeCameraMode", "optionsEditor.action.changeCameraMode",
       "Change Camera Mode"},
      {"flyLeft", "optionsEditor.action.flyLeft", "Fly Left"},
      {"flyRight", "optionsEditor.action.flyRight", "Fly Right"},
      {"flyUp", "optionsEditor.action.flyUp", "Fly Up"},
      {"flyDown", "optionsEditor.action.flyDown", "Fly Down"},
      {"sprint", "optionsEditor.action.sprint", "Sprint"},
      {"pickBlock", "optionsEditor.action.pickBlock", "Pick Block"},
      {"previousPlayer", "optionsEditor.action.previousPlayer",
       "Previous Player"},
      {"nextPlayer", "optionsEditor.action.nextPlayer", "Next Player"},
      {"spectateNoise", "optionsEditor.action.spectateNoise",
       "Spectate Noise"},
      {"cancelSpectating", "optionsEditor.action.cancelSpectating",
       "Cancel Spectating"},
      {"confirmReady", "optionsEditor.action.confirmReady", "Confirm Ready"},
      {"vote", "optionsEditor.action.vote", "Vote"},
      {"restartSection", "optionsEditor.action.restartSection",
       "Restart Section"},
      {"restartRace", "optionsEditor.action.restartRace", "Restart Race"},
      {"lookBehind", "optionsEditor.action.lookBehind", "Look Behind"},
  };
}

void OptionsEditorView::on_enter() {
  action_modal_ = false;
  action_key_.clear();
  action_label_.clear();
}
void OptionsEditorView::notify(UiServices &services, const std::string &key,
                               const std::string &fallback,
                               ToastVariant variant) {
  if (services.notify) {
    services.notify(text(services, "optionsEditor.title", "Options Editor"),
                    text(services, key, fallback), variant, "");
  }
}

void OptionsEditorView::close_modals(UiServices &services) {
  action_modal_ = false;
  action_key_.clear();
  action_label_.clear();
  if (services.focus_scope) {
    services.focus_scope("");
  }
}

std::uint8_t OptionsEditorView::action_value(const std::string &key) const {
  if (!options_.has_value()) {
    return 0;
  }
  const formats::OptionsActions &a = options_->actions;
  if (key == "jump") return a.jump;
  if (key == "use") return a.use;
  if (key == "action") return a.action;
  if (key == "cycleHeldItemLeft") return a.cycle_held_item_left;
  if (key == "cycleHeldItemRight") return a.cycle_held_item_right;
  if (key == "inventory") return a.inventory;
  if (key == "drop") return a.drop;
  if (key == "sneakDismount") return a.sneak_dismount;
  if (key == "crafting") return a.crafting;
  if (key == "changeCameraMode") return a.change_camera_mode;
  if (key == "flyLeft") return a.fly_left;
  if (key == "flyRight") return a.fly_right;
  if (key == "flyUp") return a.fly_up;
  if (key == "flyDown") return a.fly_down;
  if (key == "sprint") return a.sprint;
  if (key == "pickBlock") return a.pick_block;
  if (key == "previousPlayer") return a.previous_player;
  if (key == "nextPlayer") return a.next_player;
  if (key == "spectateNoise") return a.spectate_noise;
  if (key == "cancelSpectating") return a.cancel_spectating;
  if (key == "confirmReady") return a.confirm_ready;
  if (key == "vote") return a.vote;
  if (key == "restartSection") return a.restart_section;
  if (key == "restartRace") return a.restart_race;
  if (key == "lookBehind") return a.look_behind;
  return 0;
}

void OptionsEditorView::set_action_value(const std::string &key,
                                         std::uint8_t value) {
  if (!options_.has_value()) {
    return;
  }
  formats::OptionsActions &a = options_->actions;
  if (key == "jump") a.jump = value;
  else if (key == "use") a.use = value;
  else if (key == "action") a.action = value;
  else if (key == "cycleHeldItemLeft") a.cycle_held_item_left = value;
  else if (key == "cycleHeldItemRight") a.cycle_held_item_right = value;
  else if (key == "inventory") a.inventory = value;
  else if (key == "drop") a.drop = value;
  else if (key == "sneakDismount") a.sneak_dismount = value;
  else if (key == "crafting") a.crafting = value;
  else if (key == "changeCameraMode") a.change_camera_mode = value;
  else if (key == "flyLeft") a.fly_left = value;
  else if (key == "flyRight") a.fly_right = value;
  else if (key == "flyUp") a.fly_up = value;
  else if (key == "flyDown") a.fly_down = value;
  else if (key == "sprint") a.sprint = value;
  else if (key == "pickBlock") a.pick_block = value;
  else if (key == "previousPlayer") a.previous_player = value;
  else if (key == "nextPlayer") a.next_player = value;
  else if (key == "spectateNoise") a.spectate_noise = value;
  else if (key == "cancelSpectating") a.cancel_spectating = value;
  else if (key == "confirmReady") a.confirm_ready = value;
  else if (key == "vote") a.vote = value;
  else if (key == "restartSection") a.restart_section = value;
  else if (key == "restartRace") a.restart_race = value;
  else if (key == "lookBehind") a.look_behind = value;
}

bool OptionsEditorView::consume_file_picks(UiServices &services) {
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
  case PendingPick::Kind::OpenOptions:
    return load_options(pick->path, services);
  case PendingPick::Kind::SaveOptions:
    return save_options(pick->path, services);
  }
  return false;
}

bool OptionsEditorView::load_options(const std::filesystem::path &path,
                                     UiServices &services) {
  const auto bytes = platform::read_uri_bytes(path.string());
  if (!bytes.has_value()) {
    notify(services, "optionsEditor.failedToParse", "Failed to parse options",
           ToastVariant::Error);
    return true;
  }
  std::optional<formats::OptionsFile> parsed = formats::parse_options(*bytes);
  if (!parsed.has_value()) {
    notify(services, "optionsEditor.failedToParse", "Failed to parse options",
           ToastVariant::Error);
    return true;
  }
  options_ = std::move(parsed);
  opened_path_ = path.string();
  if (services.notify) {
    std::string message = text(services, "optionsEditor.loaded", "Loaded {{name}}");
    replace_all(message, "{{name}}", file_name(opened_path_));
    services.notify(text(services, "optionsEditor.title", "Options Editor"),
                    message, ToastVariant::Update, "");
  }
  return true;
}

bool OptionsEditorView::save_options(const std::filesystem::path &path,
                                     UiServices &services) {
  if (!options_.has_value()) {
    return true;
  }
  const std::vector<std::uint8_t> bytes = formats::serialize_options(*options_);
  const std::string payload(bytes.begin(), bytes.end());
  if (!core::write_file(path, payload)) {
    notify(services, "optionsEditor.failedToSave", "Failed to save options",
           ToastVariant::Error);
    return true;
  }
  opened_path_ = path.string();
  notify(services, "optionsEditor.saved", "Options Saved Successfully",
         ToastVariant::Update);
  return true;
}

void OptionsEditorView::open_options_dialog() {
  SDL_DialogFileFilter filters[] = {{"Options file", "dat;bin"}, {"All files", "*"}};
  SDL_ShowOpenFileDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::OpenOptions)),
      active_window(), filters, 2, nullptr, false);
}

void OptionsEditorView::save_options_dialog() {
  SDL_DialogFileFilter filters[] = {{"Options file", "dat;bin"}};
  const std::string name =
      opened_path_.empty()
          ? std::string("options.dat")
          : std::filesystem::path(opened_path_).filename().string();
  SDL_ShowSaveFileDialog(
      pick_callback,
      reinterpret_cast<void *>(
          static_cast<std::intptr_t>(PendingPick::Kind::SaveOptions)),
      active_window(), filters, 1, name.c_str());
}
Json OptionsEditorView::data(const UiServices &services) const {
  Json data = Json::object();
  const bool has_options = options_.has_value();
  data["title"] = text(services, "optionsEditor.title", "Options Editor");
  data["hasOptions"] = has_options;
  data["noOptions"] = !has_options;
  data["openedName"] = opened_path_.empty()
                           ? text(services, "optionsEditor.unsaved", "Unsaved options")
                           : file_name(opened_path_);
  data["openLabel"] = text(services, "optionsEditor.openSettings", "Open");
  data["newLabel"] = text(services, "optionsEditor.newSettings", "New");
  data["saveLabel"] = text(services, "optionsEditor.saveSettings", "Save");
  data["backLabel"] = text(services, "optionsEditor.back", "Back");
  data["openToBegin"] = text(services, "optionsEditor.openToBegin",
                             "Open an options file to begin editing");
  data["settingsTabLabel"] = text(services, "optionsEditor.tabSettings", "Settings");
  data["controlsTabLabel"] = text(services, "optionsEditor.tabActions", "Controls");
  data["skinsTabLabel"] = text(services, "optionsEditor.tabSkins", "Skins");
  data["activeSettings"] = active_tab_ == "settings";
  data["activeControls"] = active_tab_ == "controls";
  data["activeSkins"] = active_tab_ == "skins";
  data["settingsTabClass"] = active_tab_ == "settings" ? "opt-tab-active" : "";
  data["controlsTabClass"] = active_tab_ == "controls" ? "opt-tab-active" : "";
  data["skinsTabClass"] = active_tab_ == "skins" ? "opt-tab-active" : "";
  data["saveClass"] =
      has_options ? "opt-toolbar-btn" : "opt-toolbar-btn opt-toolbar-btn-disabled";
  data["togglesLabel"] = text(services, "optionsEditor.toggles", "Toggles");
  data["valuesLabel"] = text(services, "optionsEditor.values", "Values");
  data["controlsLabel"] = text(services, "optionsEditor.controls", "Controls");
  data["skinsLabel"] = text(services, "optionsEditor.skins", "Skins");
  data["chosenSkinLabel"] = text(services, "optionsEditor.chosenSkinId", "Chosen Skin ID");
  data["playerCapeLabel"] = text(services, "optionsEditor.playerCapeId", "Player Cape ID");
  data["favoriteSkinsLabel"] = text(services, "optionsEditor.favoriteSkins", "Favorite Skins");
  data["bindingLabel"] = text(services, "optionsEditor.binding", "Binding");
  data["actionLabel"] = text(services, "optionsEditor.action", "Action");
  data["selectBindingLabel"] =
      text(services, "optionsEditor.selectBinding", "Select Binding");
  data["cancelLabel"] = text(services, "common.cancel", "Cancel");

  Json toggles = Json::array();
  Json sliders = Json::array();
  Json actions = Json::array();
  Json favorites = Json::array();

  if (has_options) {
    const auto add_toggle = [&](const std::string &name, bool value,
                                const std::string &key) {
      Json item = Json::object();
      item["label"] = name;
      item["checked"] = value;
      item["checkSrc"] = value ? "/images/check.png" : "";
      item["hasCheck"] = value;
      item["onclick"] = "opt.toggle:" + key;
      toggles.push_back(std::move(item));
    };
    const auto add_slider = [&](const std::string &name, int value, int min_value,
                                int max_value, const std::string &key) {
      Json item = Json::object();
      item["label"] = name + ": " + std::to_string(value);
      item["value"] = std::to_string(value);
      item["min"] = std::to_string(min_value);
      item["max"] = std::to_string(max_value);
      item["onchange"] = "opt.range:" + key;
      sliders.push_back(std::move(item));
    };

    add_toggle(text(services, "optionsEditor.viewBobbing", "View Bobbing"),
               options_->view_bobbing, "viewBobbing");
    add_toggle(text(services, "optionsEditor.inGameGamertags", "In-Game Gamertags"),
               options_->in_game_gamertags, "inGameGamertags");
    add_toggle(text(services, "optionsEditor.invertLook", "Invert Look"),
               options_->invert_look, "invertLook");
    add_toggle(text(services, "optionsEditor.southpaw", "Southpaw"),
               options_->southpaw, "southpaw");
    add_toggle(text(services, "optionsEditor.verticalSplitscreen", "Vertical Splitscreen"),
               options_->vertical_splitscreen, "verticalSplitscreen");
    add_toggle(text(services, "optionsEditor.splitscreenGamertags", "Splitscreen Gamertags"),
               options_->splitscreen_gamertags, "splitscreenGamertags");
    add_toggle(text(services, "optionsEditor.hints", "Hints"),
               options_->hints, "hints");
    add_toggle(text(services, "optionsEditor.inGameTooltips", "In-Game Tooltips"),
               options_->in_game_tooltips, "inGameTooltips");
    add_toggle(text(services, "optionsEditor.renderClouds", "Render Clouds"),
               options_->render_clouds, "renderClouds");
    add_toggle(text(services, "optionsEditor.displayHud", "Display HUD"),
               options_->display_hud, "displayHud");
    add_toggle(text(services, "optionsEditor.displayHand", "Display Hand"),
               options_->display_hand, "displayHand");
    add_toggle(text(services, "optionsEditor.customSkinAnimation", "Custom Skin Animation"),
               options_->custom_skin_animation, "customSkinAnimation");
    add_toggle(text(services, "optionsEditor.deathMessages", "Death Messages"),
               options_->death_messages, "deathMessages");
    add_toggle(text(services, "optionsEditor.animatedCharacter", "Animated Character"),
               options_->animated_character, "animatedCharacter");
    add_toggle(text(services, "optionsEditor.classicCrafting", "Classic Crafting"),
               options_->classic_crafting, "classicCrafting");
    add_toggle(text(services, "optionsEditor.caveSounds", "Cave Sounds"),
               options_->cave_sounds, "caveSounds");
    add_toggle(text(services, "optionsEditor.gameChat", "Game Chat"),
               options_->game_chat, "gameChat");
    add_toggle(text(services, "optionsEditor.minecartSounds", "Minecart Sounds"),
               options_->minecart_sounds, "minecartSounds");
    add_toggle(text(services, "optionsEditor.showGlideGhost", "Show Glide Ghost"),
               options_->show_glide_ghost, "showGlideGhost");
    add_toggle(text(services, "optionsEditor.showGlideGhostPath", "Show Glide Ghost Path"),
               options_->show_glide_ghost_path, "showGlideGhostPath");
    add_toggle(text(services, "optionsEditor.autoJump", "Auto Jump"),
               options_->auto_jump, "autoJump");
    add_toggle(text(services, "optionsEditor.displayGameMessages", "Display Game Messages"),
               options_->display_game_messages, "displayGameMessages");
    add_toggle(text(services, "optionsEditor.displaySaveIcon", "Display Save Icon"),
               options_->display_save_icon, "displaySaveIcon");
    add_toggle(text(services, "optionsEditor.flyingViewRolling", "Flying View Rolling"),
               options_->flying_view_rolling, "flyingViewRolling");

    add_slider(text(services, "optionsEditor.musicVolume", "Music Volume"),
               options_->music_volume, 0, 100, "musicVolume");
    add_slider(text(services, "optionsEditor.soundVolume", "Sound Volume"),
               options_->sound_volume, 0, 100, "soundVolume");
    add_slider(text(services, "optionsEditor.gameSensitivity", "Game Sensitivity"),
               options_->game_sensitivity, 0, 100, "gameSensitivity");
    add_slider(text(services, "optionsEditor.gamma", "Gamma"),
               options_->gamma, 0, 100, "gamma");
    add_slider(text(services, "optionsEditor.interfaceSensitivity", "Interface Sensitivity"),
               options_->interface_sensitivity, 0, 100, "interfaceSensitivity");
    add_slider(text(services, "optionsEditor.interfaceOpacity", "Interface Opacity"),
               options_->interface_opacity, 0, 100, "interfaceOpacity");
    add_slider(text(services, "optionsEditor.difficulty", "Difficulty"),
               options_->difficulty, 0, 3, "difficulty");
    add_slider(text(services, "optionsEditor.autosaveTimer", "Autosave Timer"),
               options_->autosave_timer, 0, 15, "autosaveTimer");
    add_slider(text(services, "optionsEditor.hudSize", "HUD Size"),
               options_->hud_size, 0, 3, "hudSize");
    add_slider(text(services, "optionsEditor.hudSizeSplitscreen", "HUD Size Splitscreen"),
               options_->hud_size_splitscreen, 0, 3, "hudSizeSplitscreen");

    for (const ActionDef &def : action_defs()) {
      Json item = Json::object();
      item["name"] = text(services, def.label_key, def.fallback);
      const std::uint8_t value = action_value(def.key);
      item["binding"] = formats::options_button_name(value);
      item["action"] = "opt.action.open:" + def.key;
      actions.push_back(std::move(item));
    }

    data["chosenSkin"] = std::to_string(options_->chosen_skin);
    data["playerCape"] = std::to_string(options_->player_cape);
    for (std::size_t i = 0; i < options_->favorite_skins.size(); ++i) {
      Json item = Json::object();
      item["index"] = std::to_string(i + 1);
      item["value"] = std::to_string(options_->favorite_skins[i]);
      item["action"] = "opt.skin.favorite:" + std::to_string(i);
      favorites.push_back(std::move(item));
    }
  } else {
    data["chosenSkin"] = "0";
    data["playerCape"] = "0";
  }

  data["toggles"] = std::move(toggles);
  data["sliders"] = std::move(sliders);
  data["actions"] = std::move(actions);
  data["favorites"] = std::move(favorites);

  data["actionModal"] = action_modal_;
  data["actionModalTitle"] = action_label_.empty()
                                 ? text(services, "optionsEditor.selectBinding", "Select Binding")
                                 : action_label_;
  Json button_options = Json::array();
  for (const auto &entry : formats::options_button_options()) {
    Json item = Json::object();
    item["label"] = entry.second;
    item["action"] = "opt.action.set:" + std::to_string(entry.first);
    const bool selected = action_modal_ && entry.first == action_current_;
    item["rowClass"] = selected ? "opt-choice opt-choice-active" : "opt-choice";
    button_options.push_back(std::move(item));
  }
  data["buttonOptions"] = std::move(button_options);
  return data;
}
bool OptionsEditorView::action(std::string_view name, UiServices &services) {
  const std::string action_name(name);
  const std::size_t colon = action_name.find(':');
  const std::string verb =
      colon == std::string::npos ? action_name : action_name.substr(0, colon);
  const std::string argument =
      colon == std::string::npos ? std::string() : action_name.substr(colon + 1);

  if (verb == "opt.back") {
    if (services.navigate) {
      services.navigate("devtools");
    }
    return true;
  }
  if (verb == "opt.open") {
    open_options_dialog();
    return true;
  }
  if (verb == "opt.new") {
    options_ = formats::create_default_options();
    opened_path_.clear();
    active_tab_ = "settings";
    notify(services, "optionsEditor.newCreated", "New options created",
           ToastVariant::Update);
    return true;
  }
  if (verb == "opt.save") {
    if (!options_.has_value()) {
      return true;
    }
    if (opened_path_.empty()) {
      save_options_dialog();
    } else {
      save_options(opened_path_, services);
    }
    return true;
  }
  if (verb == "opt.tab") {
    if (argument == "controls" || argument == "skins" || argument == "settings") {
      active_tab_ = argument;
    }
    return true;
  }
  if (verb == "opt.toggle") {
    if (!options_.has_value()) {
      return true;
    }
    formats::OptionsFile &o = *options_;
    if (argument == "viewBobbing") o.view_bobbing = !o.view_bobbing;
    else if (argument == "inGameGamertags") o.in_game_gamertags = !o.in_game_gamertags;
    else if (argument == "invertLook") o.invert_look = !o.invert_look;
    else if (argument == "southpaw") o.southpaw = !o.southpaw;
    else if (argument == "verticalSplitscreen") o.vertical_splitscreen = !o.vertical_splitscreen;
    else if (argument == "splitscreenGamertags") o.splitscreen_gamertags = !o.splitscreen_gamertags;
    else if (argument == "hints") o.hints = !o.hints;
    else if (argument == "inGameTooltips") o.in_game_tooltips = !o.in_game_tooltips;
    else if (argument == "renderClouds") o.render_clouds = !o.render_clouds;
    else if (argument == "displayHud") o.display_hud = !o.display_hud;
    else if (argument == "displayHand") o.display_hand = !o.display_hand;
    else if (argument == "customSkinAnimation") o.custom_skin_animation = !o.custom_skin_animation;
    else if (argument == "deathMessages") o.death_messages = !o.death_messages;
    else if (argument == "animatedCharacter") o.animated_character = !o.animated_character;
    else if (argument == "classicCrafting") o.classic_crafting = !o.classic_crafting;
    else if (argument == "caveSounds") o.cave_sounds = !o.cave_sounds;
    else if (argument == "gameChat") o.game_chat = !o.game_chat;
    else if (argument == "minecartSounds") o.minecart_sounds = !o.minecart_sounds;
    else if (argument == "showGlideGhost") o.show_glide_ghost = !o.show_glide_ghost;
    else if (argument == "showGlideGhostPath") o.show_glide_ghost_path = !o.show_glide_ghost_path;
    else if (argument == "autoJump") o.auto_jump = !o.auto_jump;
    else if (argument == "displayGameMessages") o.display_game_messages = !o.display_game_messages;
    else if (argument == "displaySaveIcon") o.display_save_icon = !o.display_save_icon;
    else if (argument == "flyingViewRolling") o.flying_view_rolling = !o.flying_view_rolling;
    return true;
  }
  if (verb == "opt.range") {
    if (!options_.has_value()) {
      return true;
    }
    const std::size_t sep = argument.rfind(':');
    if (sep == std::string::npos) {
      return true;
    }
    const std::string key = argument.substr(0, sep);
    const int value = read_int(argument.substr(sep + 1), 0);
    formats::OptionsFile &o = *options_;
    if (key == "musicVolume") o.music_volume = static_cast<std::uint8_t>(std::clamp(value, 0, 100));
    else if (key == "soundVolume") o.sound_volume = static_cast<std::uint8_t>(std::clamp(value, 0, 100));
    else if (key == "gameSensitivity") o.game_sensitivity = static_cast<std::uint8_t>(std::clamp(value, 0, 100));
    else if (key == "gamma") o.gamma = static_cast<std::uint8_t>(std::clamp(value, 0, 100));
    else if (key == "interfaceSensitivity") o.interface_sensitivity = static_cast<std::uint8_t>(std::clamp(value, 0, 100));
    else if (key == "interfaceOpacity") o.interface_opacity = static_cast<std::uint8_t>(std::clamp(value, 0, 100));
    else if (key == "difficulty") o.difficulty = static_cast<std::uint8_t>(std::clamp(value, 0, 3));
    else if (key == "autosaveTimer") o.autosave_timer = static_cast<std::uint8_t>(std::clamp(value, 0, 15));
    else if (key == "hudSize") o.hud_size = static_cast<std::uint8_t>(std::clamp(value, 0, 3));
    else if (key == "hudSizeSplitscreen") o.hud_size_splitscreen = static_cast<std::uint8_t>(std::clamp(value, 0, 3));
    return true;
  }
  if (verb == "opt.action.open") {
    if (!options_.has_value()) {
      return true;
    }
    action_key_ = argument;
    action_current_ = action_value(action_key_);
    action_label_ = pretty_name(action_key_);
    for (const ActionDef &def : action_defs()) {
      if (def.key == action_key_) {
        action_label_ = text(services, def.label_key, def.fallback);
        break;
      }
    }
    action_modal_ = true;
    if (services.focus_scope) {
      services.focus_scope("opt-action-modal");
    }
    return true;
  }
  if (verb == "opt.action.set") {
    if (!options_.has_value()) {
      return true;
    }
    const int value = read_int(argument, 0);
    set_action_value(action_key_, static_cast<std::uint8_t>(std::clamp(value, 0, 255)));
    action_modal_ = false;
    action_key_.clear();
    action_label_.clear();
    if (services.focus_scope) {
      services.focus_scope("");
    }
    return true;
  }
  if (verb == "opt.action.cancel") {
    close_modals(services);
    return true;
  }
  if (verb == "opt.skin.chosen") {
    if (!options_.has_value()) {
      return true;
    }
    const std::string value = read_input(services, std::to_string(options_->chosen_skin));
    options_->chosen_skin = static_cast<std::uint32_t>(std::strtoul(value.c_str(), nullptr, 10));
    return true;
  }
  if (verb == "opt.skin.cape") {
    if (!options_.has_value()) {
      return true;
    }
    const std::string value = read_input(services, std::to_string(options_->player_cape));
    options_->player_cape = static_cast<std::uint32_t>(std::strtoul(value.c_str(), nullptr, 10));
    return true;
  }
  if (verb == "opt.skin.favorite") {
    if (!options_.has_value()) {
      return true;
    }
    const std::size_t index = static_cast<std::size_t>(std::strtoull(argument.c_str(), nullptr, 10));
    if (index >= options_->favorite_skins.size()) {
      return true;
    }
    const std::string value = read_input(services, std::to_string(options_->favorite_skins[index]));
    options_->favorite_skins[index] = static_cast<std::uint32_t>(std::strtoul(value.c_str(), nullptr, 10));
    return true;
  }
  return false;
}

bool OptionsEditorView::on_escape(UiServices &services) {
  if (action_modal_) {
    close_modals(services);
    return true;
  }
  if (services.navigate) {
    services.navigate("devtools");
  }
  return true;
}
}
