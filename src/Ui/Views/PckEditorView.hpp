#pragma once
#include "Ui/View.hpp"
#include <Formats/Pck.hpp>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
namespace emerald::ui {
class PckEditorView : public View {
public:
  std::string_view id() const override { return "pck-editor"; }
  Json data(const UiServices &services) const override;
  bool action(std::string_view name, UiServices &services) override;
  bool on_escape(UiServices &services) override;
  void on_enter() override;
  bool consume_file_picks(UiServices &services);

public:
  struct PendingPick {
    enum class Kind { OpenPck, AddAsset, ReplaceAsset, ExportAsset, ExportAll, SavePck };
    Kind kind = Kind::OpenPck;
    std::string path;
  };

private:
  void open_pck_dialog();
  void save_pck_dialog();
  void add_asset_dialog();
  void replace_asset_dialog();
  void export_asset_dialog();
  void export_all_dialog();
  bool load_pck(const std::filesystem::path &path, UiServices &services);
  bool save_pck(const std::filesystem::path &path, UiServices &services);
  formats::PckAsset *selected_asset();
  const formats::PckAsset *selected_asset() const;
  void notify(UiServices &services, const std::string &key,
              const std::string &fallback, ToastVariant variant = ToastVariant::Steam);

  std::optional<formats::PckFile> pck_;
  std::string opened_path_;
  std::string selected_asset_id_;
  std::string search_;
  std::string status_key_;
  std::string status_fallback_;
  ToastVariant status_variant_ = ToastVariant::Steam;
  bool status_pending_ = false;
  bool rename_modal_ = false;
  bool add_property_modal_ = false;
  bool change_type_modal_ = false;
  bool add_asset_modal_ = false;
  std::optional<std::size_t> editing_prop_index_;
  std::string rename_value_;
  std::string property_key_;
  std::string property_value_;
  std::string pending_add_name_;
  std::vector<std::uint8_t> pending_add_data_;
  std::uint32_t next_id_ = 1;
};
}
