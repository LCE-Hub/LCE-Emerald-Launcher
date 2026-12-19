#pragma once
#include "Ui/View.hpp"
#include <cstdint>
#include <string>
#include <vector>
namespace emerald::ui {
class ScreenshotsView : public View {
public:
  struct ScreenshotEntry {
    std::string path;
    std::string instance_id;
    std::string name;
    std::uint64_t date = 0;
  };

  std::string_view id() const override { return "screenshots"; }
  Json data(const UiServices &services) const override;
  bool action(std::string_view name, UiServices &services) override;
  void on_enter() override;
  bool on_escape(UiServices &services) override;

private:

  void refresh(const UiServices &services) const;
  std::string edition_logo(const std::string &instance_id,
                           const UiServices &services) const;
  mutable std::vector<ScreenshotEntry> screenshots_;
  mutable std::string selected_path_;
  mutable bool delete_confirm_ = false;
  mutable bool loaded_ = false;
};
} // namespace emerald::ui
