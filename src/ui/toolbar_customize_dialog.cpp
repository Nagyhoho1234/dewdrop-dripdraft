// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "toolbar_customize_dialog.hpp"

#include <algorithm>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStringList>
#include <QTabWidget>
#include <QVBoxLayout>

namespace irrigation::ui {

namespace {

QStringList commandsForCategory(const QString& category) {
    if (category == QStringLiteral("File")) {
        return {
            QStringLiteral("New"), QStringLiteral("Open..."), QStringLiteral("Save"),
            QStringLiteral("Save As..."), QStringLiteral("Import..."),
            QStringLiteral("Import Contours"), QStringLiteral("Import Image"),
            QStringLiteral("Export..."), QStringLiteral("Export PDF File"),
            QStringLiteral("Export Image File"), QStringLiteral("Repair"),
            QStringLiteral("Compress"), QStringLiteral("Print..."),
            QStringLiteral("Reports Print Setup..."), QStringLiteral("Exit")
        };
    }
    if (category == QStringLiteral("Edit")) {
        return {
            QStringLiteral("Undo / Undelete"), QStringLiteral("Redo"),
            QStringLiteral("Cut"), QStringLiteral("Copy"), QStringLiteral("Paste")
        };
    }
    if (category == QStringLiteral("View")) {
        return {
            QStringLiteral("Redraw"), QStringLiteral("Zoom All"), QStringLiteral("Zoom In"),
            QStringLiteral("Zoom Out"), QStringLiteral("Zoom Previous"),
            QStringLiteral("Zoom Window"), QStringLiteral("Zoom Selected"),
            QStringLiteral("Pan"), QStringLiteral("Dynamic Pan"),
            QStringLiteral("Goto Coords"), QStringLiteral("Birds Eye View"),
            QStringLiteral("ToolBars"), QStringLiteral("Status Bar"),
            QStringLiteral("Tile Windows"), QStringLiteral("Layer Bar"),
            QStringLiteral("Wetted Radii")
        };
    }
    if (category == QStringLiteral("Draw")) {
        return {
            QStringLiteral("Point"), QStringLiteral("Single Line"),
            QStringLiteral("Double Line"), QStringLiteral("Continuous Line"),
            QStringLiteral("Polyline"), QStringLiteral("2 Point Rectangle"),
            QStringLiteral("3 Point Rectangle"), QStringLiteral("Center Polygon"),
            QStringLiteral("Side Polygon"), QStringLiteral("Irregular Polygon"),
            QStringLiteral("3 Point Circle"), QStringLiteral("Diameter Circle"),
            QStringLiteral("Center Radius Circle"), QStringLiteral("Ellipse"),
            QStringLiteral("Single Bezier"), QStringLiteral("Continuous Bezier"),
            QStringLiteral("Spline"), QStringLiteral("Start Mid End Arc"),
            QStringLiteral("Center Start End Arc"), QStringLiteral("Elliptical Arc"),
            QStringLiteral("Hatch Selection"), QStringLiteral("Hatch Boundary"),
            QStringLiteral("Hatch Seed"), QStringLiteral("Fill Selection"),
            QStringLiteral("Fill Boundary"), QStringLiteral("Fill Seed"),
            QStringLiteral("Dimension Settings"), QStringLiteral("Leader / Datum Settings"),
            QStringLiteral("Symbol"), QStringLiteral("Text"),
            QStringLiteral("Plot Layout"), QStringLiteral("Pipe Reductions"),
            QStringLiteral("Contour"), QStringLiteral("Spot Height")
        };
    }
    if (category == QStringLiteral("Hydraulic")) {
        return {
            QStringLiteral("Water Supply"), QStringLiteral("Pump"),
            QStringLiteral("Control Valve"), QStringLiteral("Pipe"),
            QStringLiteral("Sprayline"), QStringLiteral("Tape"),
            QStringLiteral("Area"), QStringLiteral("Autohead"),
            QStringLiteral("Junction"), QStringLiteral("Outlet"),
            QStringLiteral("Misc. Hydraulic")
        };
    }
    if (category == QStringLiteral("Electrical")) {
        return {
            QStringLiteral("Light"), QStringLiteral("Wire"),
            QStringLiteral("Controller"), QStringLiteral("Misc. Electrical"),
            QStringLiteral("Junction")
        };
    }
    if (category == QStringLiteral("Modify")) {
        return {
            QStringLiteral("Select Object"), QStringLiteral("Clear Selection"),
            QStringLiteral("Invert Selection"), QStringLiteral("Selection Filter"),
            QStringLiteral("Select Window"), QStringLiteral("Select Crossing"),
            QStringLiteral("Select Lasso"), QStringLiteral("Select Last Object"),
            QStringLiteral("Select Adjoining"), QStringLiteral("Select Connected"),
            QStringLiteral("Select Screen"), QStringLiteral("Select All"),
            QStringLiteral("Delete"), QStringLiteral("Delete Type"),
            QStringLiteral("Change"), QStringLiteral("Change Type"),
            QStringLiteral("Move"), QStringLiteral("Move Point"),
            QStringLiteral("Linear Copy"), QStringLiteral("Radial Copy"),
            QStringLiteral("Array Copy"), QStringLiteral("Multiple Copy"),
            QStringLiteral("Mirror Copy"), QStringLiteral("Offset Copy"),
            QStringLiteral("Rotate"), QStringLiteral("Explode"),
            QStringLiteral("Resize"), QStringLiteral("Scale Image"),
            QStringLiteral("Break"), QStringLiteral("Trim"),
            QStringLiteral("Extend"), QStringLiteral("Move To Front"),
            QStringLiteral("Move To Back")
        };
    }
    if (category == QStringLiteral("Tools")) {
        return {
            QStringLiteral("Create Wetted Radii"), QStringLiteral("Create Symbol"),
            QStringLiteral("Convert to Elevations"), QStringLiteral("Create Labels"),
            QStringLiteral("Update Labels"), QStringLiteral("Connect Outlets")
        };
    }
    if (category == QStringLiteral("Design")) {
        return {
            QStringLiteral("Design Parameters"), QStringLiteral("Design"),
            QStringLiteral("Clear Connectivity Marks"),
            QStringLiteral("Computer Selection of Fittings"),
            QStringLiteral("Pipe Fitting Matching Table")
        };
    }
    if (category == QStringLiteral("Reports")) {
        return {
            QStringLiteral("Report Settings"), QStringLiteral("Show Flow"),
            QStringLiteral("View Errors"), QStringLiteral("Design Summary"),
            QStringLiteral("System Duty Report"), QStringLiteral("Zone Flow Report"),
            QStringLiteral("Water Requirements"), QStringLiteral("B.O.M."),
            QStringLiteral("B.O.M. with Costs"), QStringLiteral("Show Zone Pressure Limits"),
            QStringLiteral("Supplier Code Multipliers"), QStringLiteral("Costing Reports Options")
        };
    }
    if (category == QStringLiteral("Settings")) {
        return {
            QStringLiteral("Client"), QStringLiteral("Company"), QStringLiteral("Cursor"),
            QStringLiteral("Design Details"), QStringLiteral("Drawing Items"),
            QStringLiteral("Grid / Origin"), QStringLiteral("Import/Export Settings"),
            QStringLiteral("Irrigation - Design Specific"), QStringLiteral("Irrigation Items"),
            QStringLiteral("Labels"), QStringLiteral("Layers"), QStringLiteral("Miscellaneous"),
            QStringLiteral("Mouse"), QStringLiteral("Names"), QStringLiteral("Snap"),
            QStringLiteral("Units")
        };
    }
    if (category == QStringLiteral("Help")) {
        return {
            QStringLiteral("Help Topics"), QStringLiteral("About...")
        };
    }
    return {};
}

}  // namespace

ToolbarCustomizeDialog::ToolbarCustomizeDialog(
    const std::vector<ToolbarEntryInfo>& entries,
    const ToolbarAppearanceOptions& options,
    QWidget* parent)
    : QDialog(parent),
      entries_(entries),
      options_(options) {
    setObjectName(QStringLiteral("toolbarCustomizeDialog"));
    setWindowTitle(tr("Customize Toolbars"));
    resize(540, 420);

    auto* root = new QVBoxLayout(this);

    tabWidget_ = new QTabWidget(this);
    tabWidget_->setObjectName(QStringLiteral("toolbarCustomizeTabs"));

    // --- Toolbars tab ---
    auto* tbTab = new QWidget(tabWidget_);
    auto* tbLayout = new QVBoxLayout(tbTab);

    auto* topSplit = new QHBoxLayout();
    toolbarsList_ = new QListWidget(tbTab);
    toolbarsList_->setObjectName(QStringLiteral("toolbarsCheckList"));
    for (const auto& entry : entries_) {
        auto* item = new QListWidgetItem(entry.title, toolbarsList_);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(entry.visible ? Qt::Checked : Qt::Unchecked);
        item->setData(Qt::UserRole, entry.objectName);
        item->setData(Qt::UserRole + 1, entry.isCustom);
    }
    connect(toolbarsList_, &QListWidget::itemChanged,
            this, &ToolbarCustomizeDialog::onToolbarItemChanged);
    connect(toolbarsList_, &QListWidget::itemSelectionChanged,
            this, &ToolbarCustomizeDialog::onToolbarSelectionChanged);
    topSplit->addWidget(toolbarsList_, 1);

    auto* sideButtons = new QVBoxLayout();
    newButton_ = new QPushButton(tr("New..."), tbTab);
    newButton_->setObjectName(QStringLiteral("tbNewButton"));
    connect(newButton_, &QPushButton::clicked,
            this, &ToolbarCustomizeDialog::onNewToolbarClicked);

    resetButton_ = new QPushButton(tr("Reset"), tbTab);
    resetButton_->setObjectName(QStringLiteral("tbResetButton"));
    connect(resetButton_, &QPushButton::clicked,
            this, &ToolbarCustomizeDialog::onResetClicked);

    deleteButton_ = new QPushButton(tr("Delete"), tbTab);
    deleteButton_->setObjectName(QStringLiteral("tbDeleteButton"));
    deleteButton_->setEnabled(false);
    connect(deleteButton_, &QPushButton::clicked,
            this, &ToolbarCustomizeDialog::onDeleteToolbarClicked);

    sideButtons->addWidget(newButton_);
    sideButtons->addWidget(resetButton_);
    sideButtons->addWidget(deleteButton_);
    sideButtons->addStretch();
    topSplit->addLayout(sideButtons);
    tbLayout->addLayout(topSplit, 1);

    auto* optsGroup = new QGroupBox(tr("Toolbar Options"), tbTab);
    auto* optsLayout = new QVBoxLayout(optsGroup);

    toolTipsCheck_ = new QCheckBox(tr("Show ToolTips"), optsGroup);
    toolTipsCheck_->setObjectName(QStringLiteral("tbOptToolTipsCheck"));
    toolTipsCheck_->setChecked(options_.showToolTips);
    connect(toolTipsCheck_, &QCheckBox::toggled,
            this, &ToolbarCustomizeDialog::onAppearanceCheckChanged);

    coolLookCheck_ = new QCheckBox(tr("Cool Look"), optsGroup);
    coolLookCheck_->setObjectName(QStringLiteral("tbOptCoolLookCheck"));
    coolLookCheck_->setChecked(options_.coolLook);
    connect(coolLookCheck_, &QCheckBox::toggled,
            this, &ToolbarCustomizeDialog::onAppearanceCheckChanged);

    largeButtonsCheck_ = new QCheckBox(tr("Large Buttons"), optsGroup);
    largeButtonsCheck_->setObjectName(QStringLiteral("tbOptLargeButtonsCheck"));
    largeButtonsCheck_->setChecked(options_.largeButtons);
    connect(largeButtonsCheck_, &QCheckBox::toggled,
            this, &ToolbarCustomizeDialog::onAppearanceCheckChanged);

    optsLayout->addWidget(toolTipsCheck_);
    optsLayout->addWidget(coolLookCheck_);
    optsLayout->addWidget(largeButtonsCheck_);
    tbLayout->addWidget(optsGroup);

    tabWidget_->addTab(tbTab, tr("Toolbars"));

    // --- Commands tab ---
    auto* cmdTab = new QWidget(tabWidget_);
    auto* cmdLayout = new QHBoxLayout(cmdTab);

    auto* catCol = new QVBoxLayout();
    catCol->addWidget(new QLabel(tr("Categories:"), cmdTab));
    categoriesList_ = new QListWidget(cmdTab);
    categoriesList_->setObjectName(QStringLiteral("tbCategoriesList"));
    const QStringList categories = {
        QStringLiteral("File"), QStringLiteral("Edit"), QStringLiteral("View"),
        QStringLiteral("Draw"), QStringLiteral("Hydraulic"), QStringLiteral("Electrical"),
        QStringLiteral("Modify"), QStringLiteral("Tools"), QStringLiteral("Design"),
        QStringLiteral("Reports"), QStringLiteral("Settings"), QStringLiteral("Help")
    };
    categoriesList_->addItems(categories);
    connect(categoriesList_, &QListWidget::currentRowChanged,
            this, &ToolbarCustomizeDialog::onCategoryChanged);
    catCol->addWidget(categoriesList_, 1);

    auto* cmdCol = new QVBoxLayout();
    cmdCol->addWidget(new QLabel(tr("Commands:"), cmdTab));
    commandsList_ = new QListWidget(cmdTab);
    commandsList_->setObjectName(QStringLiteral("tbCommandsList"));
    cmdCol->addWidget(commandsList_, 1);

    cmdLayout->addLayout(catCol, 1);
    cmdLayout->addLayout(cmdCol, 2);

    tabWidget_->addTab(cmdTab, tr("Commands"));
    root->addWidget(tabWidget_, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    root->addWidget(buttons);

    if (categoriesList_->count() > 0) {
        categoriesList_->setCurrentRow(0);
    }
    updateDeleteButtonState();
}

ToolbarAppearanceOptions ToolbarCustomizeDialog::appearanceOptions() const {
    return options_;
}

std::vector<ToolbarEntryInfo> ToolbarCustomizeDialog::entries() const {
    return entries_;
}

void ToolbarCustomizeDialog::onToolbarItemChanged(QListWidgetItem* item) {
    if (!item) {
        return;
    }
    const QString objName = item->data(Qt::UserRole).toString();
    const bool visible = (item->checkState() == Qt::Checked);
    for (auto& e : entries_) {
        if (e.objectName == objName) {
            e.visible = visible;
            break;
        }
    }
    emit toolbarVisibilityChanged(objName, visible);
}

void ToolbarCustomizeDialog::onToolbarSelectionChanged() {
    updateDeleteButtonState();
}

void ToolbarCustomizeDialog::onNewToolbarClicked() {
    bool ok = false;
    const QString name = QInputDialog::getText(
        this,
        tr("New Toolbar"),
        tr("Toolbar name:"),
        QLineEdit::Normal,
        QStringLiteral("Custom Toolbar"),
        &ok).trimmed();
    if (!ok || name.isEmpty()) {
        return;
    }
    // entries_.size()+1 collides with a surviving entry after a delete; pick a free id.
    QString objName;
    for (int n = 1;; ++n) {
        objName = QStringLiteral("customToolbar_%1").arg(n);
        const bool taken = std::any_of(entries_.begin(), entries_.end(),
                                       [&](const ToolbarEntryInfo& e) { return e.objectName == objName; });
        if (!taken) break;
    }
    ToolbarEntryInfo info;
    info.objectName = objName;
    info.title = name;
    info.visible = true;
    info.isCustom = true;
    entries_.push_back(info);

    QSignalBlocker b(toolbarsList_);
    auto* item = new QListWidgetItem(info.title, toolbarsList_);
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(Qt::Checked);
    item->setData(Qt::UserRole, info.objectName);
    item->setData(Qt::UserRole + 1, true);
    toolbarsList_->setCurrentItem(item);
    updateDeleteButtonState();
    emit toolbarVisibilityChanged(info.objectName, true);
}

void ToolbarCustomizeDialog::onDeleteToolbarClicked() {
    auto* item = toolbarsList_->currentItem();
    if (!item || !item->data(Qt::UserRole + 1).toBool()) {
        return;
    }
    const QString objName = item->data(Qt::UserRole).toString();
    const auto answer = QMessageBox::question(
        this,
        tr("Delete Toolbar"),
        tr("Delete custom toolbar \"%1\"?").arg(item->text()));
    if (answer != QMessageBox::Yes) {
        return;
    }
    entries_.erase(
        std::remove_if(entries_.begin(), entries_.end(),
                       [&](const ToolbarEntryInfo& e) { return e.objectName == objName; }),
        entries_.end());
    delete item;
    updateDeleteButtonState();
}

void ToolbarCustomizeDialog::onResetClicked() {
    emit resetRequested();
}

void ToolbarCustomizeDialog::onAppearanceCheckChanged() {
    options_.showToolTips = toolTipsCheck_->isChecked();
    options_.coolLook = coolLookCheck_->isChecked();
    options_.largeButtons = largeButtonsCheck_->isChecked();
    emit appearanceChanged(options_);
}

void ToolbarCustomizeDialog::onCategoryChanged(int row) {
    if (row < 0 || !categoriesList_) {
        return;
    }
    populateCommandsForCategory(categoriesList_->item(row)->text());
}

void ToolbarCustomizeDialog::populateCommandsForCategory(const QString& category) {
    commandsList_->clear();
    commandsList_->addItems(commandsForCategory(category));
}

void ToolbarCustomizeDialog::updateDeleteButtonState() {
    const auto* item = toolbarsList_ ? toolbarsList_->currentItem() : nullptr;
    const bool isCustom = item && item->data(Qt::UserRole + 1).toBool();
    if (deleteButton_) {
        deleteButton_->setEnabled(isCustom);
    }
}

}  // namespace irrigation::ui
