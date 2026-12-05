#pragma once
#include "Ui/View.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace emerald::ui {
class SetupView : public View {
public:
  std::string_view id() const override { return "setup"; }
  Json data(const UiServices &services) const override;
  bool action(std::string_view name, UiServices &services) override;
  void on_enter() override;
  bool on_escape(UiServices &services) override;

private:
  struct RunnerOption {
    std::string id;
    std::string name;
  };

  void ensure_initialized(const UiServices &services) const;
  void refresh_progress(const UiServices &services) const;
  bool can_proceed(const UiServices &services) const;
  bool has_compat_step() const;
  int next_step() const;
  void complete(UiServices &services);
  void go_back();
  std::string translate(const UiServices &services, std::string_view key,
                        std::string_view fallback) const;

  mutable bool initialized_ = false;
  mutable int step_ = 0;
  mutable std::string username_;
  mutable std::vector<RunnerOption> runners_;
  mutable std::string selected_runner_;
  mutable bool is_linux_ = false;
  mutable bool is_mac_ = false;
  mutable bool is_android_ = false;
  mutable bool runtime_installed_ = false;
  mutable bool runtime_installing_ = false;
  mutable bool runtime_was_active_ = false;
  mutable bool runtime_has_percent_ = false;
  mutable int runtime_percent_ = 0;
  mutable std::string runtime_stage_;
  mutable std::string runtime_message_;
  mutable std::string runtime_error_;
  mutable bool enable_rpc_ = true;
  mutable bool animations_enabled_ = true;
  mutable bool vfx_enabled_ = true;
  mutable std::uint32_t music_vol_ = 50;
  mutable std::uint32_t sfx_vol_ = 100;
};
} // namespace emerald::ui
