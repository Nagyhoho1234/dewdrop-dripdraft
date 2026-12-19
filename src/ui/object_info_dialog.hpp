// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <QDialog>
#include <QString>

#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/hydraulic_engine.hpp"
#include "irrigation/contracts/project.hpp"

class QCheckBox;
class QPlainTextEdit;

namespace irrigation::ui {

// ============================================================================
// EntityObjectInfoDialog (DIALOGS_AND_CONTROLS.md §5.7, MENUS_AND_COMMANDS.md §3.3)
// Read-only inspector for entity attributes, connections, hydraulic results,
// and optional debug diagnostics. (Named EntityObjectInfoDialog to avoid
// colliding with legacy ObjectInfoDialog in hydraulic_dialogs.hpp.)
// ============================================================================
class EntityObjectInfoDialog : public QDialog {
    Q_OBJECT

public:
    explicit EntityObjectInfoDialog(
        const irrigation::core::Project& project,
        irrigation::core::EntityId entityId,
        const irrigation::core::HydraulicDesignReport* designReport = nullptr,
        bool showHydraulicInfo = true,
        bool showDebugInfo = false,
        QWidget* parent = nullptr);
    ~EntityObjectInfoDialog() override = default;

    [[nodiscard]] QString summaryText() const;
    [[nodiscard]] bool hydraulicInfoEnabled() const;
    [[nodiscard]] bool debugInfoEnabled() const;

private slots:
    void rebuildText();

private:
    const irrigation::core::Project& project_;
    irrigation::core::EntityId entityId_ = irrigation::core::kInvalidEntityId;
    const irrigation::core::HydraulicDesignReport* designReport_ = nullptr;

    QPlainTextEdit* textEdit_ = nullptr;
    QCheckBox* hydraulicCheck_ = nullptr;
    QCheckBox* debugCheck_ = nullptr;
};

}  // namespace irrigation::ui
