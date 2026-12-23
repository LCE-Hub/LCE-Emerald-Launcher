#include "Ui/AppViews.hpp"
#include "Ui/View.hpp"
#include "Ui/Views/ArcEditorView.hpp"
#include "Ui/Views/ColEditorView.hpp"
#include "Ui/Views/GrfEditorView.hpp"
#include "Ui/Views/CreditsView.hpp"
#include "Ui/Views/DevToolsView.hpp"
#include "Ui/Views/GoldMapperView.hpp"
#include "Ui/Views/HomeView.hpp"
#include "Ui/Views/LceOnlineView.hpp"
#include "Ui/Views/LocEditorView.hpp"
#include "Ui/Views/OptionsEditorView.hpp"
#include "Ui/Views/OverlayView.hpp"
#include "Ui/Views/PckEditorView.hpp"
#include "Ui/Views/ScreenshotsView.hpp"
#include "Ui/Views/SettingsView.hpp"
#include "Ui/Views/SetupView.hpp"
#include "Ui/Views/SkinEditorView.hpp"
#include "Ui/Views/SkinsView.hpp"
#include "Ui/Views/VersionsView.hpp"
#include "Ui/Views/WorkshopView.hpp"
namespace emerald::ui {
namespace {
class GlobalOverlayScreen final : public lazuli::Screen {
public:
  GlobalOverlayScreen(lazuli::ScreenPtr inner, OverlayView *overlay)
      : inner_(std::move(inner)), overlay_(overlay) {}
  std::string_view id() const override { return inner_->id(); }
  Json data(const void *services) const override {
    return inner_->data(services);
  }
  bool action(std::string_view name, void *services) override {
    if (overlay_ != nullptr &&
        overlay_->game_log_action(name, *static_cast<UiServices *>(services))) {
      return true;
    }
    return inner_->action(name, services);
  }
  void on_enter() override { inner_->on_enter(); }
  bool on_escape(void *services) override {
    UiServices &ui_services = *static_cast<UiServices *>(services);
    if (overlay_ != nullptr && overlay_->game_log_visible(ui_services)) {
      return overlay_->game_log_action("gamelog.close", ui_services);
    }
    return inner_->on_escape(services);
  }

private:
  lazuli::ScreenPtr inner_;
  OverlayView *overlay_;
};

void register_view(lazuli::UiSystem &ui, lazuli::ScreenPtr screen,
                   OverlayView *overlay) {
  ui.register_screen(
      std::make_unique<GlobalOverlayScreen>(std::move(screen), overlay));
}
} // namespace

void register_views(lazuli::UiSystem &ui, VersionsView **versions_view,
                    WorkshopView **workshop_view, PckEditorView **pck_editor_view,
                    ColEditorView **col_editor_view, ArcEditorView **arc_editor_view,
                    GrfEditorView **grf_editor_view,
                    LocEditorView **loc_editor_view,
                    OptionsEditorView **options_editor_view,
                    OverlayView **overlay_view,
                    SettingsView **settings_view) {
  auto overlay = std::make_unique<OverlayView>();
  OverlayView *overlay_ptr = overlay.get();
  ui.register_screen(std::move(overlay));
  if (overlay_view != nullptr) {
    *overlay_view = overlay_ptr;
  }
  register_view(ui, std::make_unique<HomeView>(), overlay_ptr);
  auto settings = std::make_unique<SettingsView>();
  if (settings_view != nullptr) {
    *settings_view = settings.get();
  }
  register_view(ui, std::move(settings), overlay_ptr);
  register_view(ui, std::make_unique<SetupView>(), overlay_ptr);
  auto versions = std::make_unique<VersionsView>();
  if (versions_view != nullptr) {
    *versions_view = versions.get();
  }
  register_view(ui, std::move(versions), overlay_ptr);
  register_view(ui, std::make_unique<CreditsView>(), overlay_ptr);
  register_view(ui, std::make_unique<SkinsView>(), overlay_ptr);
  register_view(ui, std::make_unique<SkinEditorView>(), overlay_ptr);
  register_view(ui, std::make_unique<ScreenshotsView>(), overlay_ptr);
  register_view(ui, std::make_unique<GoldMapperView>(), overlay_ptr);
  register_view(ui, std::make_unique<LceOnlineView>(), overlay_ptr);
  auto workshop = std::make_unique<WorkshopView>();
  if (workshop_view != nullptr) {
    *workshop_view = workshop.get();
  }
  register_view(ui, std::move(workshop), overlay_ptr);
  register_view(ui, std::make_unique<DevToolsView>(), overlay_ptr);
  auto pck_editor = std::make_unique<PckEditorView>();
  if (pck_editor_view != nullptr) {
    *pck_editor_view = pck_editor.get();
  }
  register_view(ui, std::move(pck_editor), overlay_ptr);
  auto col_editor = std::make_unique<ColEditorView>();
  if (col_editor_view != nullptr) {
    *col_editor_view = col_editor.get();
  }
  register_view(ui, std::move(col_editor), overlay_ptr);
  auto arc_editor = std::make_unique<ArcEditorView>();
  if (arc_editor_view != nullptr) {
    *arc_editor_view = arc_editor.get();
  }
  register_view(ui, std::move(arc_editor), overlay_ptr);
  auto grf_editor = std::make_unique<GrfEditorView>();
  if (grf_editor_view != nullptr) {
    *grf_editor_view = grf_editor.get();
  }
  register_view(ui, std::move(grf_editor), overlay_ptr);
  auto loc_editor = std::make_unique<LocEditorView>();
  if (loc_editor_view != nullptr) {
    *loc_editor_view = loc_editor.get();
  }
  register_view(ui, std::move(loc_editor), overlay_ptr);
  auto options_editor = std::make_unique<OptionsEditorView>();
  if (options_editor_view != nullptr) {
    *options_editor_view = options_editor.get();
  }
  register_view(ui, std::move(options_editor), overlay_ptr);
}
} // namespace emerald::ui
