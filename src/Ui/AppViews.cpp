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
void register_views(lazuli::UiSystem &ui, VersionsView **versions_view,
                    WorkshopView **workshop_view, PckEditorView **pck_editor_view,
                    ColEditorView **col_editor_view, ArcEditorView **arc_editor_view,
                    GrfEditorView **grf_editor_view,
                    LocEditorView **loc_editor_view,
                    OptionsEditorView **options_editor_view) {
  ui.register_screen(std::make_unique<HomeView>());
  ui.register_screen(std::make_unique<SettingsView>());
  ui.register_screen(std::make_unique<SetupView>());
  auto versions = std::make_unique<VersionsView>();
  if (versions_view != nullptr) {
    *versions_view = versions.get();
  }
  ui.register_screen(std::move(versions));
  ui.register_screen(std::make_unique<CreditsView>());
  ui.register_screen(std::make_unique<SkinsView>());
  ui.register_screen(std::make_unique<SkinEditorView>());
  ui.register_screen(std::make_unique<ScreenshotsView>());
  ui.register_screen(std::make_unique<GoldMapperView>());
  ui.register_screen(std::make_unique<LceOnlineView>());
  auto workshop = std::make_unique<WorkshopView>();
  if (workshop_view != nullptr) {
    *workshop_view = workshop.get();
  }
  ui.register_screen(std::move(workshop));
  ui.register_screen(std::make_unique<DevToolsView>());
  auto pck_editor = std::make_unique<PckEditorView>();
  if (pck_editor_view != nullptr) {
    *pck_editor_view = pck_editor.get();
  }
  ui.register_screen(std::move(pck_editor));
  auto col_editor = std::make_unique<ColEditorView>();
  if (col_editor_view != nullptr) {
    *col_editor_view = col_editor.get();
  }
  ui.register_screen(std::move(col_editor));
  auto arc_editor = std::make_unique<ArcEditorView>();
  if (arc_editor_view != nullptr) {
    *arc_editor_view = arc_editor.get();
  }
  ui.register_screen(std::move(arc_editor));
  auto grf_editor = std::make_unique<GrfEditorView>();
  if (grf_editor_view != nullptr) {
    *grf_editor_view = grf_editor.get();
  }
  ui.register_screen(std::move(grf_editor));
  auto loc_editor = std::make_unique<LocEditorView>();
  if (loc_editor_view != nullptr) {
    *loc_editor_view = loc_editor.get();
  }
  ui.register_screen(std::move(loc_editor));
  auto options_editor = std::make_unique<OptionsEditorView>();
  if (options_editor_view != nullptr) {
    *options_editor_view = options_editor.get();
  }
  ui.register_screen(std::move(options_editor));
  ui.register_screen(std::make_unique<OverlayView>());
}
} // namespace emerald::ui
