#pragma once
#include "Ui/View.hpp"
#include <Formats/Loc.hpp>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
namespace emerald::ui {
class LocEditorView : public View {
public:
  struct PendingPick {
    enum class Kind { OpenLoc, SaveLoc };
    Kind kind = Kind::OpenLoc;
    std::string path;
  };

  std::string_view id() const override { return "loc-editor"; }
  Json data(const UiServices &services) const override;
  bool action(std::string_view name, UiServices &services) override;
  bool on_escape(UiServices &services) override;
  void on_enter() override;
  bool consume_file_picks(UiServices &services);

private:
  void open_loc_dialog();
  void save_loc_dialog();
  bool load_loc(const std::filesystem::path &path, UiServices &services);
  bool save_loc(const std::filesystem::path &path, UiServices &services);
  formats::LocLanguage *selected_language();
  const formats::LocLanguage *selected_language() const;
  void notify(UiServices &services, const std::string &key,
              const std::string &fallback, ToastVariant variant = ToastVariant::Steam);
  void close_modals(UiServices &services);
  std::optional<formats::LocFile> loc_;
  std::string opened_path_;
  std::string search_;
  std::size_t selected_language_ = 0;
  bool language_modal_ = false;
  bool string_modal_ = false;
  bool string_is_new_ = false;
  std::size_t string_index_ = 0;
  std::string string_key_;
  std::string string_value_;
};
}
