#pragma once
#include "Ui/View.hpp"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
namespace emerald::ui {
class ColEditorView : public View {
public:
  struct ColorEntry {
    std::string name;
    std::uint32_t color = 0xFFFFFFFFU;
  };

  struct WorldColorEntry {
    std::string name;
    std::uint32_t water_color = 0xFFFFFFFFU;
    std::uint32_t underwater_color = 0xFFFFFFFFU;
    std::uint32_t fog_color = 0xFFFFFFFFU;
  };

  struct ColFile {
    std::int32_t version = 0;
    std::vector<ColorEntry> colors;
    std::vector<WorldColorEntry> world_colors;
  };

  struct PendingPick {
    enum class Kind { OpenCol, SaveCol };
    Kind kind = Kind::OpenCol;
    std::string path;
  };

  std::string_view id() const override { return "col-editor"; }
  Json data(const UiServices &services) const override;
  bool action(std::string_view name, UiServices &services) override;
  bool on_escape(UiServices &services) override;
  bool consume_file_picks(UiServices &services);

private:
  void open_col_dialog();
  void save_col_dialog();
  bool load_col(const std::filesystem::path &path, UiServices &services);
  bool save_col(const std::filesystem::path &path, UiServices &services);
  void notify(UiServices &services, const std::string &key,
              const std::string &fallback, ToastVariant variant = ToastVariant::Steam);
  void notify_named(UiServices &services, const std::string &key,
                    const std::string &fallback, const std::string &name,
                    ToastVariant variant = ToastVariant::Steam);

  std::optional<ColFile> col_;
  std::string opened_path_;
  std::string search_;
  std::string active_tab_ = "colors";
};
}
