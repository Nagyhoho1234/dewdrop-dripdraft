// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <set>

#include <QDialog>
#include <QString>
#include <QStringList>

#include "irrigation/contracts/entities.hpp"

class QDoubleSpinBox;
class QTableWidget;

namespace irrigation::ui {

// ============================================================================
// MatchChangeDialog (DIALOGS_AND_CONTROLS.md §5.2)
// Supports both Modify -> Change Type (Match | Change) and Delete Type (Match).
// ============================================================================
class MatchChangeDialog : public QDialog {
    Q_OBJECT

public:
    enum class Mode {
        ChangeType,
        DeleteType
    };

    explicit MatchChangeDialog(
        Mode mode,
        irrigation::core::EntityType entityType,
        QWidget* parent = nullptr);
    ~MatchChangeDialog() override = default;

    [[nodiscard]] Mode mode() const noexcept;
    [[nodiscard]] std::set<QString> matchedFields() const;
    [[nodiscard]] std::set<QString> changedFields() const;
    [[nodiscard]] QStringList matchedFieldList() const;
    [[nodiscard]] QStringList changedFieldList() const;
    [[nodiscard]] double bendAngleMinDeg() const;
    [[nodiscard]] double bendAngleMaxDeg() const;

private slots:
    void onAcceptClicked();

private:
    static QStringList fieldsForEntityType(irrigation::core::EntityType entityType);
    static QString entityTypeLabel(irrigation::core::EntityType entityType);

    Mode mode_ = Mode::ChangeType;
    QTableWidget* table_ = nullptr;
    QDoubleSpinBox* bendMinSpin_ = nullptr;
    QDoubleSpinBox* bendMaxSpin_ = nullptr;

    std::set<QString> matchedFields_;
    std::set<QString> changedFields_;
};

}  // namespace irrigation::ui
