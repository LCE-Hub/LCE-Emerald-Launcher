#pragma once
#include "Ui/View.hpp"
#include <Formats/Options.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
namespace emerald::ui {
class OptionsEditorView : public View {
public:
  struct PendingPick {
    enum class Kind { OpenOptions, SaveOptions };
    Kind kind = Kind::OpenOptions;
    std::string path;
  };

  std::string_view id() const override { return "options-editor"; }
  Json data(const UiServices &services) const override;
  bool action(std::string_view name, UiServices &services) override;
  bool on_escape(UiServices &services) override;
  void on_enter() override;
  bool consume_file_picks(UiServices &services);

private:
  struct ActionDef {
    std::string key;
    std::string label_key;
    std::string fallback;
  };

  void open_options_dialog();
  void save_options_dialog();
  bool load_options(const std::filesystem::path &path, UiServices &services);
  bool save_options(const std::filesystem::path &path, UiServices &services);
  void notify(UiServices &services, const std::string &key,
              const std::string &fallback,
              ToastVariant variant = ToastVariant::Steam);
  void close_modals(UiServices &services);
  std::uint8_t action_value(const std::string &key) const;
  void set_action_value(const std::string &key, std::uint8_t value);
  static std::vector<ActionDef> action_defs();

  std::optional<formats::OptionsFile> options_;
  std::string opened_path_;
  std::string active_tab_ = "settings";
  bool action_modal_ = false;
  std::string action_key_;
  std::string action_label_;
  std::uint8_t action_current_ = 0;
};
}
