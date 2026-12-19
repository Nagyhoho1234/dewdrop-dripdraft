// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <vector>

#include <QDialog>
#include <QString>

class QCheckBox;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QTabWidget;

namespace irrigation::ui {

struct ToolbarAppearanceOptions {
    bool showToolTips = true;
    bool coolLook = true;
    bool largeButtons = false;
};

struct ToolbarEntryInfo {
    QString objectName;
    QString title;
    bool visible = true;
    bool isCustom = false;
};

// ============================================================================
// ToolbarCustomizeDialog (GUI_LAYOUT_AND_TOOLBARS.md §2.1, MENUS_AND_COMMANDS.md §2.3)
// ============================================================================
class ToolbarCustomizeDialog : public QDialog {
    Q_OBJECT

public:
    explicit ToolbarCustomizeDialog(
        const std::vector<ToolbarEntryInfo>& entries,
        const ToolbarAppearanceOptions& options = {},
        QWidget* parent = nullptr);
    ~ToolbarCustomizeDialog() override = default;

    [[nodiscard]] ToolbarAppearanceOptions appearanceOptions() const;
    [[nodiscard]] std::vector<ToolbarEntryInfo> entries() const;

signals:
    void toolbarVisibilityChanged(QString objectName, bool visible);
    void appearanceChanged(ToolbarAppearanceOptions options);
    void resetRequested();

private slots:
    void onToolbarItemChanged(QListWidgetItem* item);
    void onToolbarSelectionChanged();
    void onNewToolbarClicked();
    void onDeleteToolbarClicked();
    void onResetClicked();
    void onAppearanceCheckChanged();
    void onCategoryChanged(int row);

private:
    void populateCommandsForCategory(const QString& category);
    void updateDeleteButtonState();

    std::vector<ToolbarEntryInfo> entries_;
    ToolbarAppearanceOptions options_;

    QTabWidget* tabWidget_ = nullptr;
    QListWidget* toolbarsList_ = nullptr;
    QPushButton* newButton_ = nullptr;
    QPushButton* resetButton_ = nullptr;
    QPushButton* deleteButton_ = nullptr;
    QCheckBox* toolTipsCheck_ = nullptr;
    QCheckBox* coolLookCheck_ = nullptr;
    QCheckBox* largeButtonsCheck_ = nullptr;

    QListWidget* categoriesList_ = nullptr;
    QListWidget* commandsList_ = nullptr;
};

}  // namespace irrigation::ui
