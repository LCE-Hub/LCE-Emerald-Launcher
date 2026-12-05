#pragma once
#include "Ui/View.hpp"
#include <Formats/Grf.hpp>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
namespace emerald::ui {
class GrfEditorView : public View {
public:
  struct PendingPick {
    enum class Kind { OpenGrf, SaveGrf, AddFile };
    Kind kind = Kind::OpenGrf;
    std::string path;
  };

  std::string_view id() const override { return "grf-editor"; }
  Json data(const UiServices &services) const override;
  bool action(std::string_view name, UiServices &services) override;
  bool on_escape(UiServices &services) override;
  void on_enter() override;
  bool consume_file_picks(UiServices &services);

private:
  struct NodeRow {
    std::vector<std::size_t> path;
    std::string name;
    std::size_t depth = 0;
    bool has_children = false;
    bool expanded = false;
    bool selected = false;
    std::size_t param_count = 0;
  };

  void open_grf_dialog();
  void save_grf_dialog();
  void add_file_dialog();
  bool load_grf(const std::filesystem::path &path, UiServices &services);
  bool save_grf(const std::filesystem::path &path, UiServices &services);
  void notify(UiServices &services, const std::string &key,
              const std::string &fallback,
              ToastVariant variant = ToastVariant::Steam);
  void notify_named(UiServices &services, const std::string &key,
                    const std::string &fallback, const std::string &name,
                    ToastVariant variant = ToastVariant::Steam);
  void close_modals(UiServices &services);
  formats::GrfNode *node_at(const std::vector<std::size_t> &path);
  const formats::GrfNode *node_at(const std::vector<std::size_t> &path) const;
  void flatten_nodes(const formats::GrfNode &node,
                     const std::vector<std::size_t> &path, std::size_t depth,
                     std::vector<NodeRow> &rows) const;
  std::string path_key(const std::vector<std::size_t> &path) const;
  bool is_expanded(const std::vector<std::size_t> &path) const;
  void toggle_expanded(const std::vector<std::size_t> &path);
  std::optional<formats::GrfFile> grf_;
  std::string opened_path_;
  std::string active_tab_ = "rules";
  std::vector<std::size_t> selected_node_;
  std::vector<std::string> expanded_;
  std::size_t selected_file_ = static_cast<std::size_t>(-1);
  bool param_modal_ = false;
  std::size_t param_index_ = 0;
  std::string param_name_;
  std::string param_value_;
};
} // namespace emerald::ui
