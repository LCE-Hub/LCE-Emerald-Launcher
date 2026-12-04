#pragma once
#include "lazuli/UiSystem.hpp"
namespace emerald::ui {
class ColEditorView;
class PckEditorView;
class VersionsView;
class WorkshopView;
void register_views(lazuli::UiSystem &ui,
                    VersionsView **versions_view = nullptr,
                    WorkshopView **workshop_view = nullptr,
                    PckEditorView **pck_editor_view = nullptr,
                    ColEditorView **col_editor_view = nullptr);
} // namespace emerald::ui
