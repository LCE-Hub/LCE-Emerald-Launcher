#pragma once
#include "lazuli/UiSystem.hpp"
namespace emerald::ui {
class ArcEditorView;
class ColEditorView;
class GrfEditorView;
class LocEditorView;
class OptionsEditorView;
class OverlayView;
class PckEditorView;
class SettingsView;
class VersionsView;
class WorkshopView;
void register_views(lazuli::UiSystem &ui,
                    VersionsView **versions_view = nullptr,
                    WorkshopView **workshop_view = nullptr,
                    PckEditorView **pck_editor_view = nullptr,
                    ColEditorView **col_editor_view = nullptr,
                    ArcEditorView **arc_editor_view = nullptr,
                    GrfEditorView **grf_editor_view = nullptr,
                    LocEditorView **loc_editor_view = nullptr,
                    OptionsEditorView **options_editor_view = nullptr,
                    OverlayView **overlay_view = nullptr,
                    SettingsView **settings_view = nullptr);
} // namespace emerald::ui
