#pragma once
#include "Instances/Editions.hpp"
#include "Ui/View.hpp"
#include <optional>
#include <string>
#include <string_view>
namespace emerald::ui {
class OverlayView : public View {
public:
  std::string_view id() const override { return "overlay"; }
  Json data(const UiServices &services) const override;
  bool action(std::string_view name, UiServices &services) override;
  bool game_log_action(std::string_view name, UiServices &services);
  bool game_log_visible(const UiServices &services) const;
  bool consume_game_log_save(UiServices &services);

private:
  static bool is_remote_source(const std::string &source);
  static std::string
  icon_for_edition(const std::optional<instances::Edition> &edition);
  static std::string line_color(std::string_view line);
  static std::string text(const UiServices &services, const char *key, const char *fallback);
  static std::string showing_last_text(const UiServices &services, std::size_t shown, std::size_t total);
  mutable std::string cached_log_;
  mutable Json cached_lines_ = Json::array();
  mutable std::size_t cached_total_lines_ = 0;
  mutable std::string feedback_;
};
} // namespace emerald::ui
