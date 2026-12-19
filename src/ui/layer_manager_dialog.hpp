// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <functional>
#include <memory>

#include <QDialog>
#include <QString>
#include <QWidget>

#include "irrigation/contracts/cad_editing.hpp"
#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/project_service.hpp"
#include "irrigation/contracts/validation.hpp"
#include "irrigation/ui/theme_contract.hpp"

class QCheckBox;
class QComboBox;
class QEvent;
class QGroupBox;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QObject;
class QPushButton;
class QTabWidget;
class QTableWidget;

namespace irrigation::ui {

class LayerBarWidget : public QWidget {
    Q_OBJECT

public:
    explicit LayerBarWidget(irrigation::core::IProjectService* projectService,
                            QWidget* parent = nullptr);
    ~LayerBarWidget() override = default;

    void setProjectService(irrigation::core::IProjectService* projectService);
    void refreshFromProject();
    bool setLayerVisibility(const QString& layerName, bool show);
    bool setLayerPrintable(const QString& layerName, bool print);
    void setCurrentViewBounds(const irrigation::core::BoundingBox2D& bounds);
    void setThemeMode(irrigation::ui::style::ThemeMode mode);

signals:
    void layerChanged();
    void manageRequested();
    void statusMessage(const QString& msg);
    void selectEntitiesOnLayerRequested(const QString& layerName);
    void moveSelectionToLayerRequested(const QString& layerName);
    void savedViewApplied(const irrigation::core::SavedView& view);
    void updateViewRequested(const QString& viewName);
    void themeChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    // Layers tab
    void onLayerSelectionChanged();
    void onLayerNameItemChanged(int row, int col);
    void onHeaderSectionClicked(int logicalIndex);
    void onLayerTableContextMenu(const QPoint& pos);
    void onPropColorClicked();
    void onPropLineTypeChanged(int index);
    void onPropLineWidthChanged(int index);
    void onAddLayerClicked();
    void onDeleteLayerClicked();
    void onManageClicked();

    // Groups tab
    void onGroupSelectionChanged();
    void onGroupActivated(QListWidgetItem* item);
    void onAddGroupClicked();
    void onDeleteGroupClicked();
    void onSaveDefaultGroupsClicked();
    void onLoadDefaultGroupsClicked();
    void onAddLayerToGroupClicked();
    void onRemoveLayerFromGroupClicked();
    void onGroupsContextMenu(const QPoint& pos);

    // Views tab
    void onViewActivated(QListWidgetItem* item);
    void onAddViewClicked();
    void onDeleteViewClicked();
    void onViewsContextMenu(const QPoint& pos);

private:
    void buildLayersTab(QWidget* tab);
    void buildGroupsTab(QWidget* tab);
    void buildViewsTab(QWidget* tab);
    void applyTabIconsAndHeaders();
    void refreshLayersTab();
    void refreshLayerPropertiesPanel();
    void refreshGroupsTab();
    void refreshGroupMembersList();
    void refreshViewsTab();
    void populateLineTypeCombo();
    void populateLineWidthCombo();
    void updateColorSwatchButton(const irrigation::core::ColorRgba& color);
    bool updateLayerFlag(const QString& layerName, bool isShowFlag, bool value);
    void toggleAllLayerFlag(bool isShowFlag);
    void toggleSelectedLayersVisibility();
    void activateGroupByName(const QString& groupName);
    void activateViewByName(const QString& viewName);
    void deleteGroupByName(const QString& groupName);
    void deleteViewByName(const QString& viewName);
    void selectGroupInTab(const QString& groupName);
    void selectViewInTab(const QString& viewName);
    [[nodiscard]] QString selectedLayerName() const;
    [[nodiscard]] QString selectedGroupName() const;
    [[nodiscard]] QString selectedViewName() const;
    [[nodiscard]] bool hasLinkedViewForGroup(const QString& groupName) const;
    [[nodiscard]] bool hasLinkedGroupForView(const QString& viewName) const;

    irrigation::core::IProjectService* projectService_ = nullptr;
    std::unique_ptr<irrigation::core::IGeometryEditor> geometryEditor_;
    std::unique_ptr<irrigation::core::IProjectValidator> validator_;
    irrigation::core::BoundingBox2D currentViewBounds_;
    irrigation::ui::style::ThemeMode themeMode_ = irrigation::ui::style::ThemeMode::Light;

    QTabWidget* tabs_ = nullptr;

    // Layers tab
    QTableWidget* table_ = nullptr;
    QGroupBox* propertiesBox_ = nullptr;
    QPushButton* propColorButton_ = nullptr;
    QComboBox* propLineTypeCombo_ = nullptr;
    QComboBox* propLineWidthCombo_ = nullptr;
    QLineEdit* newLayerNameEdit_ = nullptr;
    QPushButton* addLayerButton_ = nullptr;
    QPushButton* deleteLayerButton_ = nullptr;

    // Groups tab
    QListWidget* groupsList_ = nullptr;
    QLineEdit* groupNameEdit_ = nullptr;
    QPushButton* addGroupButton_ = nullptr;
    QPushButton* deleteGroupButton_ = nullptr;
    QPushButton* saveDefaultGroupsButton_ = nullptr;
    QPushButton* loadDefaultGroupsButton_ = nullptr;
    QListWidget* groupMembersList_ = nullptr;
    QComboBox* groupLayerCombo_ = nullptr;
    QPushButton* addLayerToGroupButton_ = nullptr;
    QPushButton* removeLayerFromGroupButton_ = nullptr;

    // Views tab
    QListWidget* viewsList_ = nullptr;
    QCheckBox* autoSyncGroupsCheck_ = nullptr;
    QLineEdit* viewNameEdit_ = nullptr;
    QPushButton* addViewButton_ = nullptr;
    QPushButton* deleteViewButton_ = nullptr;

    bool refreshing_ = false;
};

class LayerManagerDialog : public QDialog {
    Q_OBJECT

public:
    explicit LayerManagerDialog(irrigation::core::IProjectService* projectService,
                                const irrigation::core::BoundingBox2D& currentViewBounds,
                                QWidget* parent = nullptr);
    ~LayerManagerDialog() override = default;

    void refreshAll();
    void setCurrentViewBounds(const irrigation::core::BoundingBox2D& bounds);
    // Live view source for "Save Current View" (the view can change while the
    // dialog is open, e.g. after "Restore View"). Takes precedence over the
    // bounds passed at construction / setCurrentViewBounds().
    void setCurrentViewBoundsProvider(std::function<irrigation::core::BoundingBox2D()> provider);

signals:
    void layersModified();
    void savedViewApplied(const irrigation::core::SavedView& view);

private slots:
    void onLayerSelectionChanged();
    void onAddLayer();
    void onRenameLayer();
    void onDeleteLayer();
    void onEditLayerColor();
    void onLayerItemChanged(int row, int col);
    void onSaveLayerGroup();
    void onApplyLayerGroup();
    void onSaveView();
    void onApplyView();

private:
    void buildLayersTab(QWidget* tab);
    void buildGroupsTab(QWidget* tab);
    void buildViewsTab(QWidget* tab);
    void refreshLayersTable();
    void refreshGroupsList();
    void refreshViewsList();
    [[nodiscard]] QString selectedLayerName() const;
    void showStatus(const QString& msg, bool isError = false);

    irrigation::core::IProjectService* projectService_ = nullptr;
    std::unique_ptr<irrigation::core::IGeometryEditor> geometryEditor_;
    std::unique_ptr<irrigation::core::IProjectValidator> validator_;
    irrigation::core::BoundingBox2D currentViewBounds_;
    std::function<irrigation::core::BoundingBox2D()> currentViewBoundsProvider_;

    QTabWidget* tabs_ = nullptr;

    // Layers tab
    QTableWidget* layersTable_ = nullptr;
    QPushButton* addLayerBtn_ = nullptr;
    QPushButton* renameLayerBtn_ = nullptr;
    QPushButton* deleteLayerBtn_ = nullptr;
    QPushButton* colorLayerBtn_ = nullptr;

    // Layer Groups tab
    QListWidget* groupsList_ = nullptr;
    QLineEdit* groupNameEdit_ = nullptr;
    QPushButton* saveGroupBtn_ = nullptr;
    QPushButton* applyGroupBtn_ = nullptr;

    // Saved Views tab
    QListWidget* viewsList_ = nullptr;
    QLineEdit* viewNameEdit_ = nullptr;
    QComboBox* viewGroupCombo_ = nullptr;
    QPushButton* saveViewBtn_ = nullptr;
    QPushButton* applyViewBtn_ = nullptr;

    QLineEdit* statusReadout_ = nullptr;
    bool refreshing_ = false;
};

// ============================================================================
// ShowLayerDialog (MENUS_AND_COMMANDS 3.3, DIALOGS_AND_CONTROLS 4.3)
// Lists hidden layers so the user can quickly unhide one or more.
// ============================================================================
class ShowLayerDialog : public QDialog {
    Q_OBJECT

public:
    explicit ShowLayerDialog(const std::vector<irrigation::core::Layer>& layers,
                             QWidget* parent = nullptr);
    ~ShowLayerDialog() override = default;

    [[nodiscard]] QStringList selectedLayerNames() const;

private:
    QListWidget* list_ = nullptr;
};

}  // namespace irrigation::ui
