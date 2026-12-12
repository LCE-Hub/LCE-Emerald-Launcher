#pragma once
#include "Ui/View.hpp"
#include <Formats/Arc.hpp>
#include <Formats/Loc.hpp>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
namespace emerald::ui {
class ArcEditorView : public View {
public:
  struct PendingPick {
    enum class Kind {
      OpenArc,
      SaveArc,
      AddEntry,
      ReplaceEntry,
      ExportEntry,
      ExportAll
    };
    Kind kind = Kind::OpenArc;
    std::string path;
  };

  std::string_view id() const override { return "arc-editor"; }
  Json data(const UiServices &services) const override;
  bool action(std::string_view name, UiServices &services) override;
  bool on_escape(UiServices &services) override;
  void on_enter() override;
  bool consume_file_picks(UiServices &services);

private:
  void open_arc_dialog();
  void save_arc_dialog();
  void add_entry_dialog();
  void replace_entry_dialog();
  void export_entry_dialog();
  void export_all_dialog();
  bool load_arc(const std::filesystem::path &path, UiServices &services);
  bool save_arc(const std::filesystem::path &path, UiServices &services);
  void sync_loc_from_arc();
  formats::ArcEntry *selected_entry();
  const formats::ArcEntry *selected_entry() const;
  formats::LocLanguage *selected_language();
  const formats::LocLanguage *selected_language() const;
  void notify(UiServices &services, const std::string &key,
              const std::string &fallback, ToastVariant variant = ToastVariant::Steam);
  void notify_named(UiServices &services, const std::string &key,
                    const std::string &fallback, const std::string &name,
                    ToastVariant variant = ToastVariant::Steam);
  void close_modals(UiServices &services);

  std::optional<formats::ArcFile> arc_;
  std::optional<formats::LocFile> loc_;
  std::string opened_path_;
  std::string search_;
  std::string loc_search_;
  std::string active_tab_ = "archive";
  std::optional<std::size_t> selected_entry_;
  std::size_t selected_language_ = 0;
  bool rename_modal_ = false;
  std::string rename_value_;
  bool rename_compressed_ = false;
  bool language_modal_ = false;
  bool string_modal_ = false;
  bool string_is_new_ = false;
  std::size_t string_index_ = 0;
  std::string string_key_;
  std::string string_value_;
};
}
