#pragma once
#include "Ui/View.hpp"
#include <cstddef>
namespace emerald::ui {
class HomeView : public View {
public:
  std::string_view id() const override { return "home"; }
  Json data(const UiServices &services) const override;
  bool action(std::string_view name, UiServices &services) override;
  void on_enter() override;
  bool on_escape(UiServices &services) override;

private:
  std::string status_;
  mutable std::size_t splash_index_ = 0;
  mutable bool splash_initialized_ = false;
};
} // namespace emerald::ui