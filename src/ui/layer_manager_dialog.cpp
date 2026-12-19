// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "line_types.hpp"
#include "number_locale.hpp"
#include "layer_manager_dialog.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>
#include <vector>

#include <QAbstractItemView>
#include <QAction>
#include <QCheckBox>
#include <QColor>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QPolygonF>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace irrigation::ui {

namespace {

constexpr const char* kSettingsOrg = "IrrigationApp";
constexpr const char* kSettingsApp = "IrrigationApp";
constexpr const char* kDefaultGroupsKey = "LayerBar/DefaultGroups";

QColor toQColor(const irrigation::core::ColorRgba& c) {
    return QColor(c.r, c.g, c.b, c.a);
}

irrigation::core::ColorRgba toColorRgba(const QColor& c) {
    return irrigation::core::ColorRgba{
        static_cast<std::uint8_t>(c.red()),
        static_cast<std::uint8_t>(c.green()),
        static_cast<std::uint8_t>(c.blue()),
        static_cast<std::uint8_t>(c.alpha())
    };
}

const irrigation::core::Layer* findLayerByName(const irrigation::core::Project& project,
                                               const std::string& name) {
    for (const auto& layer : project.layers) {
        if (layer.name == name) {
            return &layer;
        }
    }
    return nullptr;
}

const irrigation::core::LayerGroup* findGroupByName(const irrigation::core::Project& project,
                                                    const std::string& name) {
    for (const auto& group : project.layerGroups) {
        if (group.name == name) {
            return &group;
        }
    }
    return nullptr;
}

std::unordered_map<std::string, int> countEntitiesByLayer(
    const irrigation::core::Project& project) {
    std::unordered_map<std::string, int> counts;
    counts.reserve(project.layers.size());
    for (const auto& [uid, ent] : project.entities) {
        Q_UNUSED(uid);
        const auto& base = irrigation::core::getEntityBase(ent);
        ++counts[base.layer];
    }
    return counts;
}

// Programmatic crisp stacked-sheets icon for layer data-presence / action badges.
enum class IconBadge {
    None,
    Plus,
    DeleteX,
    LinkMagnifier,
    SaveDisk,
    LoadArrow
};

QPixmap drawStackedSheetsPixmap(const QColor& fill,
                                const QColor& stroke,
                                IconBadge badge,
                                bool dark) {
    QPixmap pm(16, 16);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const auto drawSheet = [&](double dy, const QColor& sheetFill) {
        QPolygonF poly;
        poly << QPointF(2.0, 5.5 + dy)
             << QPointF(8.0, 2.5 + dy)
             << QPointF(14.0, 5.5 + dy)
             << QPointF(8.0, 8.5 + dy);
        p.setPen(QPen(stroke, 1.0));
        p.setBrush(sheetFill);
        p.drawPolygon(poly);
    };

    drawSheet(4.0, fill.darker(dark ? 130 : 112));
    drawSheet(2.0, fill);
    drawSheet(0.0, fill.lighter(dark ? 118 : 114));

    if (badge == IconBadge::Plus) {
        p.setPen(QPen(QColor(QStringLiteral("#FFFFFF")), 1.0));
        p.setBrush(QColor(QStringLiteral("#F59E0B")));
        p.drawEllipse(QRectF(8.5, 8.5, 7.0, 7.0));
        p.setPen(QPen(QColor(QStringLiteral("#FFFFFF")), 1.6));
        p.drawLine(QPointF(12.0, 10.2), QPointF(12.0, 13.8));
        p.drawLine(QPointF(10.2, 12.0), QPointF(13.8, 12.0));
    } else if (badge == IconBadge::DeleteX) {
        p.setPen(QPen(QColor(QStringLiteral("#DC2626")), 2.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(8.5, 8.5), QPointF(14.5, 14.5));
        p.drawLine(QPointF(14.5, 8.5), QPointF(8.5, 14.5));
    } else if (badge == IconBadge::LinkMagnifier) {
        p.setPen(QPen(dark ? QColor(QStringLiteral("#E2E8F0")) : QColor(QStringLiteral("#1E293B")), 1.3));
        p.setBrush(dark ? QColor(QStringLiteral("#0F172A")) : QColor(QStringLiteral("#E0F2FE")));
        p.drawEllipse(QRectF(8.0, 7.5, 5.2, 5.2));
        p.drawLine(QPointF(12.4, 11.9), QPointF(15.0, 14.5));
    } else if (badge == IconBadge::SaveDisk) {
        p.setPen(QPen(QColor(QStringLiteral("#1E3A8A")), 1.0));
        p.setBrush(QColor(QStringLiteral("#2563EB")));
        p.drawRect(QRectF(8.0, 8.0, 7.0, 7.0));
        p.setBrush(QColor(QStringLiteral("#F8FAFC")));
        p.drawRect(QRectF(9.5, 8.4, 4.0, 2.6));
    } else if (badge == IconBadge::LoadArrow) {
        p.setPen(QPen(QColor(QStringLiteral("#15803D")), 1.0));
        p.setBrush(QColor(QStringLiteral("#FACC15")));
        p.drawRect(QRectF(7.5, 9.5, 7.5, 5.5));
        p.setPen(QPen(QColor(QStringLiteral("#16A34A")), 1.6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(11.2, 6.2), QPointF(11.2, 11.2));
        p.drawLine(QPointF(9.2, 9.4), QPointF(11.2, 11.4));
        p.drawLine(QPointF(13.2, 9.4), QPointF(11.2, 11.4));
    }

    return pm;
}

QIcon makeLayerDataIcon(bool hasData, bool dark) {
    if (hasData) {
        return QIcon(drawStackedSheetsPixmap(
            dark ? QColor(QStringLiteral("#38A169")) : QColor(QStringLiteral("#2F855A")),
            dark ? QColor(QStringLiteral("#9AE6B4")) : QColor(QStringLiteral("#1C4532")),
            IconBadge::None, dark));
    }
    return QIcon(drawStackedSheetsPixmap(
        dark ? QColor(QStringLiteral("#5C6773")) : QColor(QStringLiteral("#CBD5E1")),
        dark ? QColor(QStringLiteral("#8A96A3")) : QColor(QStringLiteral("#64748B")),
        IconBadge::None, dark));
}

QIcon makeGroupIcon(bool linked, bool dark) {
    return QIcon(drawStackedSheetsPixmap(
        dark ? QColor(QStringLiteral("#3B82F6")) : QColor(QStringLiteral("#2563EB")),
        dark ? QColor(QStringLiteral("#BFDBFE")) : QColor(QStringLiteral("#1E3A8A")),
        linked ? IconBadge::LinkMagnifier : IconBadge::None, dark));
}

QIcon makeLayerActionIcon(IconBadge badge, bool isGroup, bool dark) {
    const QColor fill = isGroup
                            ? (dark ? QColor(QStringLiteral("#3B82F6")) : QColor(QStringLiteral("#2563EB")))
                            : (dark ? QColor(QStringLiteral("#38A169")) : QColor(QStringLiteral("#2F855A")));
    const QColor stroke = isGroup
                              ? (dark ? QColor(QStringLiteral("#BFDBFE")) : QColor(QStringLiteral("#1E3A8A")))
                              : (dark ? QColor(QStringLiteral("#9AE6B4")) : QColor(QStringLiteral("#1C4532")));
    return QIcon(drawStackedSheetsPixmap(fill, stroke, badge, dark));
}

QIcon makeViewIcon(IconBadge badge, bool dark, bool linked = false) {
    QPixmap pm(16, 16);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    if (linked) {
        const QColor sheetFill = dark ? QColor(QStringLiteral("#3B82F6")) : QColor(QStringLiteral("#2563EB"));
        const QColor sheetStroke = dark ? QColor(QStringLiteral("#BFDBFE")) : QColor(QStringLiteral("#1E3A8A"));
        p.setPen(QPen(sheetStroke, 1.0));
        p.setBrush(sheetFill);
        p.drawRect(QRectF(6.5, 5.5, 8.0, 5.0));
        p.drawRect(QRectF(5.5, 8.0, 8.0, 5.0));
    }

    const QColor rim = dark ? QColor(QStringLiteral("#93C5FD")) : QColor(QStringLiteral("#1D4ED8"));
    const QColor lens = dark ? QColor(QStringLiteral("#1E293B")) : QColor(QStringLiteral("#DBEAFE"));
    p.setPen(QPen(rim, 1.6));
    p.setBrush(lens);
    p.drawEllipse(QRectF(2.0, 2.0, 8.0, 8.0));
    p.setPen(QPen(rim, 2.0, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(8.6, 8.6), QPointF(13.2, 13.2));

    if (badge == IconBadge::Plus) {
        p.setPen(QPen(QColor(QStringLiteral("#FFFFFF")), 1.0));
        p.setBrush(QColor(QStringLiteral("#F59E0B")));
        p.drawEllipse(QRectF(8.5, 8.5, 7.0, 7.0));
        p.setPen(QPen(QColor(QStringLiteral("#FFFFFF")), 1.5));
        p.drawLine(QPointF(12.0, 10.2), QPointF(12.0, 13.8));
        p.drawLine(QPointF(10.2, 12.0), QPointF(13.8, 12.0));
    } else if (badge == IconBadge::DeleteX) {
        p.setPen(QPen(QColor(QStringLiteral("#DC2626")), 2.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(8.5, 8.5), QPointF(14.5, 14.5));
        p.drawLine(QPointF(14.5, 8.5), QPointF(8.5, 14.5));
    }
    return QIcon(pm);
}

QIcon makeFallbackHeaderIcon(bool isEye, bool dark) {
    QPixmap pm(16, 16);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor fg = dark ? QColor(QStringLiteral("#E4EAF1")) : QColor(QStringLiteral("#1A1F26"));
    p.setPen(QPen(fg, 1.4));
    p.setBrush(Qt::NoBrush);
    if (isEye) {
        p.drawEllipse(QRectF(1.5, 4.0, 13.0, 8.0));
        p.setBrush(fg);
        p.drawEllipse(QRectF(6.2, 6.2, 3.6, 3.6));
    } else {
        p.drawRect(QRectF(4.0, 2.0, 8.0, 4.0));
        p.drawRect(QRectF(2.0, 6.0, 12.0, 5.5));
        p.setBrush(dark ? QColor(QStringLiteral("#1E242C")) : QColor(QStringLiteral("#FFFFFF")));
        p.drawRect(QRectF(4.5, 9.5, 7.0, 4.5));
    }
    return QIcon(pm);
}

QIcon makeLineTypePreviewIcon(int lineTypeId, bool dark) {
    QPixmap pm(48, 12);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    const QColor fg = dark ? QColor(QStringLiteral("#E4EAF1")) : QColor(QStringLiteral("#1A1F26"));
    QPen pen(fg, 1.8);
    switch (lineTypeId) {
        case 1: pen.setStyle(Qt::SolidLine); break;
        case 2: pen.setStyle(Qt::DashLine); break;
        case 3: pen.setStyle(Qt::DotLine); break;
        case 4: pen.setStyle(Qt::DashDotLine); break;
        case 5: pen.setStyle(Qt::DashDotDotLine); break;
        case 6: pen.setDashPattern({8.0, 3.0}); break;
        case 7: pen.setDashPattern({9.0, 2.5, 2.0, 2.5}); break;
        case 8: pen.setDashPattern({3.0, 2.5}); break;
        case 9: pen.setDashPattern({8.0, 2.0, 2.0, 2.0, 2.0, 2.0}); break;
        case 10: pen.setDashPattern({1.0, 2.0}); break;
        default: {
            // Built-in CAD-style names (id = index + 1): derive a representative pattern.
            const QStringList& names = irrigation::ui::builtInLineTypeNames();
            const QString n = (lineTypeId >= 1 && lineTypeId <= names.size()) ? names.at(lineTypeId - 1) : QString();
            if (n.startsWith(QStringLiteral("DASH")) || n.startsWith(QStringLiteral("HIDDEN")) || n.startsWith(QStringLiteral("BORD"))) pen.setDashPattern({6.0, 3.0});
            else if (n.startsWith(QStringLiteral("CENTER")) || n.startsWith(QStringLiteral("CL_"))) pen.setDashPattern({9.0, 2.5, 2.0, 2.5});
            else if (n.startsWith(QStringLiteral("DOT")) || n.startsWith(QStringLiteral("DITS"))) pen.setDashPattern({1.0, 2.0});
            else if (n.startsWith(QStringLiteral("PHANTOM")) || n.startsWith(QStringLiteral("DIVIDE"))) pen.setDashPattern({8.0, 2.0, 2.0, 2.0, 2.0, 2.0});
            else if (n.startsWith(QStringLiteral("TYPE")) || n.startsWith(QStringLiteral("TIE")) || n.endsWith(QStringLiteral("_RD")) || n.endsWith(QStringLiteral("RD"))) pen.setDashPattern({4.0, 2.0, 1.0, 2.0});
            else if (n.startsWith(QStringLiteral("FL")) || n.startsWith(QStringLiteral("PL")) || n.startsWith(QStringLiteral("GAS")) || n.startsWith(QStringLiteral("SAN")) || n.startsWith(QStringLiteral("VENT")) || n.endsWith(QStringLiteral("_W"))|| n.startsWith(QStringLiteral("WATER"))) pen.setDashPattern({10.0, 3.0, 2.0, 3.0});
            else pen.setStyle(Qt::SolidLine);
            break;
        }
    }
    p.setPen(pen);
    p.drawLine(2, 6, 46, 6);
    return QIcon(pm);
}

QIcon makeLineWidthPreviewIcon(int widthVal, bool dark) {
    QPixmap pm(48, 18);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    const QColor fg = dark ? QColor(QStringLiteral("#E4EAF1")) : QColor(QStringLiteral("#1A1F26"));
    const int thickness = std::clamp(widthVal == 0 ? 1 : widthVal, 1, 14);
    const int y = (18 - thickness) / 2;
    p.fillRect(2, y, 44, thickness, fg);
    return QIcon(pm);
}

QIcon makeColorSwatchIcon(const QColor& c) {
    QPixmap pm(36, 12);
    pm.fill(c);
    QPainter p(&pm);
    p.setPen(QColor(0, 0, 0, 120));
    p.drawRect(0, 0, 35, 11);
    return QIcon(pm);
}

}  // namespace

// ============================================================================
// LayerBarWidget
// ============================================================================

LayerBarWidget::LayerBarWidget(irrigation::core::IProjectService* projectService,
                               QWidget* parent)
    : QWidget(parent),
      projectService_(projectService),
      geometryEditor_(irrigation::core::createGeometryEditor()),
      validator_(irrigation::core::createProjectValidator()),
      themeMode_(irrigation::ui::style::currentTheme()) {
    setObjectName(QStringLiteral("layerBarWidget"));
    setMinimumWidth(240);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(2, 2, 2, 2);
    rootLayout->setSpacing(2);

    tabs_ = new QTabWidget(this);
    tabs_->setObjectName(QStringLiteral("layerBarTabs"));
    tabs_->setTabPosition(QTabWidget::South);

    auto* layersTab = new QWidget(tabs_);
    layersTab->setObjectName(QStringLiteral("layerBarLayersTab"));
    buildLayersTab(layersTab);
    tabs_->addTab(layersTab, tr("Layers"));

    auto* groupsTab = new QWidget(tabs_);
    groupsTab->setObjectName(QStringLiteral("layerBarGroupsTab"));
    buildGroupsTab(groupsTab);
    tabs_->addTab(groupsTab, tr("Groups"));

    auto* viewsTab = new QWidget(tabs_);
    viewsTab->setObjectName(QStringLiteral("layerBarViewsTab"));
    buildViewsTab(viewsTab);
    tabs_->addTab(viewsTab, tr("Views"));

    rootLayout->addWidget(tabs_, 1);

    applyTabIconsAndHeaders();
    refreshFromProject();
}

void LayerBarWidget::buildLayersTab(QWidget* tab) {
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(6);

    table_ = new QTableWidget(0, 4, tab);
    table_->setObjectName(QStringLiteral("layerBarTable"));
    table_->verticalHeader()->setVisible(false);
    table_->verticalHeader()->setDefaultSectionSize(22);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    table_->setAlternatingRowColors(true);
    table_->setContextMenuPolicy(Qt::CustomContextMenu);
    table_->installEventFilter(this);

    auto* header = table_->horizontalHeader();
    header->setSectionsClickable(true);
    header->setStretchLastSection(false);
    header->setSectionResizeMode(0, QHeaderView::Fixed);
    header->setSectionResizeMode(1, QHeaderView::Stretch);
    header->setSectionResizeMode(2, QHeaderView::Fixed);
    header->setSectionResizeMode(3, QHeaderView::Fixed);
    table_->setColumnWidth(0, 26);
    table_->setColumnWidth(2, 32);
    table_->setColumnWidth(3, 32);

    connect(header, &QHeaderView::sectionClicked,
            this, &LayerBarWidget::onHeaderSectionClicked);
    connect(table_, &QTableWidget::itemSelectionChanged,
            this, &LayerBarWidget::onLayerSelectionChanged);
    connect(table_, &QTableWidget::cellChanged,
            this, &LayerBarWidget::onLayerNameItemChanged);
    connect(table_, &QTableWidget::customContextMenuRequested,
            this, &LayerBarWidget::onLayerTableContextMenu);

    // Middle Layer Properties box (titled dynamically with selected layer name).
    propertiesBox_ = new QGroupBox(tr("Layer Properties"), tab);
    propertiesBox_->setObjectName(QStringLiteral("layerBarPropertiesBox"));
    auto* propForm = new QFormLayout(propertiesBox_);
    propForm->setContentsMargins(6, 8, 6, 6);
    propForm->setSpacing(4);

    propColorButton_ = new QPushButton(propertiesBox_);
    propColorButton_->setObjectName(QStringLiteral("layerPropColorButton"));
    propColorButton_->setMinimumHeight(24);
    propColorButton_->setToolTip(tr("Click to choose layer color"));
    connect(propColorButton_, &QPushButton::clicked,
            this, &LayerBarWidget::onPropColorClicked);

    propLineTypeCombo_ = new QComboBox(propertiesBox_);
    propLineTypeCombo_->setObjectName(QStringLiteral("layerPropLineTypeCombo"));
    propLineTypeCombo_->setIconSize(QSize(48, 12));
    connect(propLineTypeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &LayerBarWidget::onPropLineTypeChanged);

    propLineWidthCombo_ = new QComboBox(propertiesBox_);
    propLineWidthCombo_->setObjectName(QStringLiteral("layerPropLineWidthCombo"));
    propLineWidthCombo_->setIconSize(QSize(48, 18));
    connect(propLineWidthCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &LayerBarWidget::onPropLineWidthChanged);

    propForm->addRow(tr("Color:"), propColorButton_);
    propForm->addRow(tr("Line type:"), propLineTypeCombo_);
    propForm->addRow(tr("Line width:"), propLineWidthCombo_);

    // Bottom Add / Delete strip.
    auto* addRow = new QHBoxLayout();
    addRow->setSpacing(4);

    newLayerNameEdit_ = new QLineEdit(tab);
    newLayerNameEdit_->setObjectName(QStringLiteral("layerBarNewNameEdit"));
    newLayerNameEdit_->setPlaceholderText(tr("New layer name"));
    connect(newLayerNameEdit_, &QLineEdit::returnPressed,
            this, &LayerBarWidget::onAddLayerClicked);

    addLayerButton_ = new QPushButton(tab);
    addLayerButton_->setObjectName(QStringLiteral("layerBarAddButton"));
    addLayerButton_->setToolTip(tr("Add Layer"));
    addLayerButton_->setFixedSize(28, 26);
    connect(addLayerButton_, &QPushButton::clicked,
            this, &LayerBarWidget::onAddLayerClicked);

    deleteLayerButton_ = new QPushButton(tab);
    deleteLayerButton_->setObjectName(QStringLiteral("layerBarDeleteButton"));
    deleteLayerButton_->setToolTip(tr("Delete Layer"));
    deleteLayerButton_->setFixedSize(28, 26);
    connect(deleteLayerButton_, &QPushButton::clicked,
            this, &LayerBarWidget::onDeleteLayerClicked);

    addRow->addWidget(newLayerNameEdit_, 1);
    addRow->addWidget(addLayerButton_);
    addRow->addWidget(deleteLayerButton_);

    layout->addWidget(table_, 1);
    layout->addWidget(propertiesBox_);
    layout->addLayout(addRow);
}

void LayerBarWidget::buildGroupsTab(QWidget* tab) {
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    layout->addWidget(new QLabel(tr("Layer Group Name"), tab));

    groupsList_ = new QListWidget(tab);
    groupsList_->setObjectName(QStringLiteral("layerBarGroupsList"));
    groupsList_->setContextMenuPolicy(Qt::CustomContextMenu);
    groupsList_->installEventFilter(this);
    connect(groupsList_, &QListWidget::currentItemChanged,
            this, [this](QListWidgetItem*, QListWidgetItem*) { onGroupSelectionChanged(); });
    connect(groupsList_, &QListWidget::itemDoubleClicked,
            this, &LayerBarWidget::onGroupActivated);
    connect(groupsList_, &QListWidget::customContextMenuRequested,
            this, &LayerBarWidget::onGroupsContextMenu);
    layout->addWidget(groupsList_, 1);

    // Middle Group Action Bar: text edit + 4 icon buttons.
    auto* actionRow = new QHBoxLayout();
    actionRow->setSpacing(3);

    groupNameEdit_ = new QLineEdit(tab);
    groupNameEdit_->setObjectName(QStringLiteral("layerBarGroupNameEdit"));
    groupNameEdit_->setPlaceholderText(tr("Group name"));
    connect(groupNameEdit_, &QLineEdit::returnPressed,
            this, &LayerBarWidget::onAddGroupClicked);

    addGroupButton_ = new QPushButton(tab);
    addGroupButton_->setObjectName(QStringLiteral("layerBarAddGroupButton"));
    addGroupButton_->setToolTip(tr("Add Group"));
    addGroupButton_->setFixedSize(26, 26);
    connect(addGroupButton_, &QPushButton::clicked,
            this, &LayerBarWidget::onAddGroupClicked);

    deleteGroupButton_ = new QPushButton(tab);
    deleteGroupButton_->setObjectName(QStringLiteral("layerBarDeleteGroupButton"));
    deleteGroupButton_->setToolTip(tr("Delete Group"));
    deleteGroupButton_->setFixedSize(26, 26);
    connect(deleteGroupButton_, &QPushButton::clicked,
            this, &LayerBarWidget::onDeleteGroupClicked);

    saveDefaultGroupsButton_ = new QPushButton(tab);
    saveDefaultGroupsButton_->setObjectName(QStringLiteral("layerBarSaveDefaultGroupsButton"));
    saveDefaultGroupsButton_->setToolTip(tr("Save Default Groups"));
    saveDefaultGroupsButton_->setFixedSize(26, 26);
    connect(saveDefaultGroupsButton_, &QPushButton::clicked,
            this, &LayerBarWidget::onSaveDefaultGroupsClicked);

    loadDefaultGroupsButton_ = new QPushButton(tab);
    loadDefaultGroupsButton_->setObjectName(QStringLiteral("layerBarLoadDefaultGroupsButton"));
    loadDefaultGroupsButton_->setToolTip(tr("Load Default Groups"));
    loadDefaultGroupsButton_->setFixedSize(26, 26);
    connect(loadDefaultGroupsButton_, &QPushButton::clicked,
            this, &LayerBarWidget::onLoadDefaultGroupsClicked);

    actionRow->addWidget(groupNameEdit_, 1);
    actionRow->addWidget(addGroupButton_);
    actionRow->addWidget(deleteGroupButton_);
    actionRow->addWidget(saveDefaultGroupsButton_);
    actionRow->addWidget(loadDefaultGroupsButton_);
    layout->addLayout(actionRow);

    layout->addWidget(new QLabel(tr("Visible Layers In Group"), tab));

    groupMembersList_ = new QListWidget(tab);
    groupMembersList_->setObjectName(QStringLiteral("layerBarGroupMembersList"));
    groupMembersList_->installEventFilter(this);
    layout->addWidget(groupMembersList_, 1);

    // Bottom membership bar.
    auto* memberRow = new QHBoxLayout();
    memberRow->setSpacing(3);

    groupLayerCombo_ = new QComboBox(tab);
    groupLayerCombo_->setObjectName(QStringLiteral("layerBarGroupLayerCombo"));

    addLayerToGroupButton_ = new QPushButton(tab);
    addLayerToGroupButton_->setObjectName(QStringLiteral("layerBarAddLayerToGroupButton"));
    addLayerToGroupButton_->setToolTip(tr("Add Layer to Group"));
    addLayerToGroupButton_->setFixedSize(26, 26);
    connect(addLayerToGroupButton_, &QPushButton::clicked,
            this, &LayerBarWidget::onAddLayerToGroupClicked);

    removeLayerFromGroupButton_ = new QPushButton(tab);
    removeLayerFromGroupButton_->setObjectName(QStringLiteral("layerBarRemoveLayerFromGroupButton"));
    removeLayerFromGroupButton_->setToolTip(tr("Remove Layer from Group"));
    removeLayerFromGroupButton_->setFixedSize(26, 26);
    connect(removeLayerFromGroupButton_, &QPushButton::clicked,
            this, &LayerBarWidget::onRemoveLayerFromGroupClicked);

    memberRow->addWidget(groupLayerCombo_, 1);
    memberRow->addWidget(addLayerToGroupButton_);
    memberRow->addWidget(removeLayerFromGroupButton_);
    layout->addLayout(memberRow);
}

void LayerBarWidget::buildViewsTab(QWidget* tab) {
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    layout->addWidget(new QLabel(tr("View Name"), tab));

    viewsList_ = new QListWidget(tab);
    viewsList_->setObjectName(QStringLiteral("layerBarViewsList"));
    viewsList_->setContextMenuPolicy(Qt::CustomContextMenu);
    viewsList_->installEventFilter(this);
    connect(viewsList_, &QListWidget::itemDoubleClicked,
            this, &LayerBarWidget::onViewActivated);
    connect(viewsList_, &QListWidget::customContextMenuRequested,
            this, &LayerBarWidget::onViewsContextMenu);
    layout->addWidget(viewsList_, 1);

    autoSyncGroupsCheck_ = new QCheckBox(tr("Auto sync layer groups"), tab);
    autoSyncGroupsCheck_->setObjectName(QStringLiteral("layerBarAutoSyncGroupsCheck"));
    layout->addWidget(autoSyncGroupsCheck_);

    auto* viewRow = new QHBoxLayout();
    viewRow->setSpacing(4);

    viewNameEdit_ = new QLineEdit(tab);
    viewNameEdit_->setObjectName(QStringLiteral("layerBarViewNameEdit"));
    viewNameEdit_->setPlaceholderText(tr("View name"));
    connect(viewNameEdit_, &QLineEdit::returnPressed,
            this, &LayerBarWidget::onAddViewClicked);

    addViewButton_ = new QPushButton(tab);
    addViewButton_->setObjectName(QStringLiteral("layerBarAddViewButton"));
    addViewButton_->setToolTip(tr("Add View"));
    addViewButton_->setFixedSize(28, 26);
    connect(addViewButton_, &QPushButton::clicked,
            this, &LayerBarWidget::onAddViewClicked);

    deleteViewButton_ = new QPushButton(tab);
    deleteViewButton_->setObjectName(QStringLiteral("layerBarDeleteViewButton"));
    deleteViewButton_->setToolTip(tr("Delete View"));
    deleteViewButton_->setFixedSize(28, 26);
    connect(deleteViewButton_, &QPushButton::clicked,
            this, &LayerBarWidget::onDeleteViewClicked);

    viewRow->addWidget(viewNameEdit_, 1);
    viewRow->addWidget(addViewButton_);
    viewRow->addWidget(deleteViewButton_);
    layout->addLayout(viewRow);
}

void LayerBarWidget::applyTabIconsAndHeaders() {
    using irrigation::ui::style::IconId;
    const bool dark = (themeMode_ == irrigation::ui::style::ThemeMode::Dark);

    if (tabs_) {
        QIcon layersTabIcon = makeLayerDataIcon(true, dark);
        QIcon groupsTabIcon = irrigation::ui::style::loadIcon(IconId::LayerGroup, themeMode_);
        if (groupsTabIcon.isNull()) {
            groupsTabIcon = makeGroupIcon(false, dark);
        }
        QIcon viewsTabIcon = irrigation::ui::style::loadIcon(IconId::SavedView, themeMode_);
        if (viewsTabIcon.isNull()) {
            viewsTabIcon = makeViewIcon(IconBadge::None, dark);
        }
        tabs_->setTabIcon(0, layersTabIcon);
        tabs_->setTabIcon(1, groupsTabIcon);
        tabs_->setTabIcon(2, viewsTabIcon);
    }

    if (table_) {
        auto* h0 = new QTableWidgetItem(QString());
        h0->setToolTip(tr("Data indicator (green = has entities, grey = empty)"));
        table_->setHorizontalHeaderItem(0, h0);

        auto* h1 = new QTableWidgetItem(tr("Name"));
        table_->setHorizontalHeaderItem(1, h1);

        QIcon eyeIcon = irrigation::ui::style::loadIcon(IconId::LayerShow, themeMode_);
        if (eyeIcon.isNull()) {
            eyeIcon = makeFallbackHeaderIcon(true, dark);
        }
        auto* h2 = new QTableWidgetItem(eyeIcon, QString());
        h2->setToolTip(tr("Show (click header to toggle all)"));
        table_->setHorizontalHeaderItem(2, h2);

        QIcon printIcon = irrigation::ui::style::loadIcon(IconId::LayerPrint, themeMode_);
        if (printIcon.isNull()) {
            printIcon = makeFallbackHeaderIcon(false, dark);
        }
        auto* h3 = new QTableWidgetItem(printIcon, QString());
        h3->setToolTip(tr("Print (click header to toggle all)"));
        table_->setHorizontalHeaderItem(3, h3);
    }

    if (addLayerButton_) {
        addLayerButton_->setIcon(makeLayerActionIcon(IconBadge::Plus, false, dark));
    }
    if (deleteLayerButton_) {
        deleteLayerButton_->setIcon(makeLayerActionIcon(IconBadge::DeleteX, false, dark));
    }
    if (addGroupButton_) {
        addGroupButton_->setIcon(makeLayerActionIcon(IconBadge::Plus, true, dark));
    }
    if (deleteGroupButton_) {
        deleteGroupButton_->setIcon(makeLayerActionIcon(IconBadge::DeleteX, true, dark));
    }
    if (saveDefaultGroupsButton_) {
        saveDefaultGroupsButton_->setIcon(makeLayerActionIcon(IconBadge::SaveDisk, true, dark));
    }
    if (loadDefaultGroupsButton_) {
        loadDefaultGroupsButton_->setIcon(makeLayerActionIcon(IconBadge::LoadArrow, true, dark));
    }
    if (addLayerToGroupButton_) {
        addLayerToGroupButton_->setIcon(makeLayerActionIcon(IconBadge::Plus, false, dark));
    }
    if (removeLayerFromGroupButton_) {
        removeLayerFromGroupButton_->setIcon(makeLayerActionIcon(IconBadge::DeleteX, false, dark));
    }
    if (addViewButton_) {
        addViewButton_->setIcon(makeViewIcon(IconBadge::Plus, dark));
    }
    if (deleteViewButton_) {
        deleteViewButton_->setIcon(makeViewIcon(IconBadge::DeleteX, dark));
    }

    populateLineTypeCombo();
    populateLineWidthCombo();
}

void LayerBarWidget::populateLineTypeCombo() {
    if (!propLineTypeCombo_) {
        return;
    }
    const QSignalBlocker blocker(propLineTypeCombo_);
    const QVariant prevData = propLineTypeCombo_->currentData();
    const bool dark = (themeMode_ == irrigation::ui::style::ThemeMode::Dark);
    propLineTypeCombo_->clear();
    const QStringList& lineTypeNames = irrigation::ui::builtInLineTypeNames();
    for (int i = 0; i < lineTypeNames.size(); ++i) {
        propLineTypeCombo_->addItem(makeLineTypePreviewIcon(i + 1, dark), lineTypeNames.at(i), i + 1);
    }
    if (prevData.isValid()) {
        const int idx = propLineTypeCombo_->findData(prevData);
        if (idx >= 0) {
            propLineTypeCombo_->setCurrentIndex(idx);
        }
    }
}

void LayerBarWidget::populateLineWidthCombo() {
    if (!propLineWidthCombo_) {
        return;
    }
    const QSignalBlocker blocker(propLineWidthCombo_);
    const QVariant prevData = propLineWidthCombo_->currentData();
    const bool dark = (themeMode_ == irrigation::ui::style::ThemeMode::Dark);
    propLineWidthCombo_->clear();
    for (int w = 0; w <= 15; ++w) {
        propLineWidthCombo_->addItem(
            makeLineWidthPreviewIcon(w, dark),
            QString::number(w),
            w);
    }
    if (prevData.isValid()) {
        const int idx = propLineWidthCombo_->findData(prevData);
        if (idx >= 0) {
            propLineWidthCombo_->setCurrentIndex(idx);
        }
    }
}

void LayerBarWidget::updateColorSwatchButton(const irrigation::core::ColorRgba& color) {
    if (!propColorButton_) {
        return;
    }
    const QColor qc = toQColor(color);
    propColorButton_->setIcon(makeColorSwatchIcon(qc));
    propColorButton_->setText(qc.name().toUpper());
    const int lum = (qc.red() * 299 + qc.green() * 587 + qc.blue() * 114) / 1000;
    const QString textHex = (lum < 128) ? QStringLiteral("#FFFFFF") : QStringLiteral("#111827");
    propColorButton_->setStyleSheet(
        QStringLiteral("QPushButton#layerPropColorButton { background-color: %1; color: %2; border: 1px solid #64748B; text-align: left; padding-left: 6px; }")
            .arg(qc.name(), textHex));
}

void LayerBarWidget::setProjectService(irrigation::core::IProjectService* projectService) {
    projectService_ = projectService;
    refreshFromProject();
}

void LayerBarWidget::setCurrentViewBounds(const irrigation::core::BoundingBox2D& bounds) {
    currentViewBounds_ = bounds;
}

void LayerBarWidget::setThemeMode(irrigation::ui::style::ThemeMode mode) {
    if (themeMode_ == mode) {
        return;
    }
    themeMode_ = mode;
    applyTabIconsAndHeaders();
    refreshFromProject();
    emit themeChanged();
}

void LayerBarWidget::refreshFromProject() {
    refreshLayersTab();
    refreshGroupsTab();
    refreshViewsTab();
}

void LayerBarWidget::refreshLayersTab() {
    const QString prevSelected = selectedLayerName();
    refreshing_ = true;
    table_->setRowCount(0);

    if (!projectService_) {
        refreshing_ = false;
        refreshLayerPropertiesPanel();
        return;
    }

    const bool dark = (themeMode_ == irrigation::ui::style::ThemeMode::Dark);
    const QColor builtInFg = dark ? QColor(QStringLiteral("#68A8FF"))
                                  : QColor(QStringLiteral("#1D63B8"));
    const QColor userFg = dark ? QColor(QStringLiteral("#E4EAF1"))
                               : QColor(QStringLiteral("#1A1F26"));

    const auto& project = projectService_->currentProject();
    const auto counts = countEntitiesByLayer(project);
    const auto& layers = project.layers;
    table_->setRowCount(static_cast<int>(layers.size()));

    int rowToSelect = -1;
    for (std::size_t i = 0; i < layers.size(); ++i) {
        const auto& layer = layers[i];
        const int row = static_cast<int>(i);
        const QString qName = QString::fromStdString(layer.name);
        if (!prevSelected.isEmpty() && qName == prevSelected) {
            rowToSelect = row;
        }

        const auto countIt = counts.find(layer.name);
        const int entityCount = (countIt != counts.end()) ? countIt->second : 0;

        // Col 0: data-presence icon
        auto* iconItem = new QTableWidgetItem();
        iconItem->setFlags(iconItem->flags() & ~Qt::ItemIsEditable);
        iconItem->setIcon(makeLayerDataIcon(entityCount > 0, dark));
        iconItem->setData(Qt::UserRole, entityCount);
        iconItem->setToolTip(entityCount > 0
                                 ? tr("%1 entity(ies) on layer").arg(entityCount)
                                 : tr("Empty layer (0 entities)"));
        table_->setItem(row, 0, iconItem);

        // Col 1: Name (built-in blue & read-only, user normal & renameable)
        auto* nameItem = new QTableWidgetItem(qName);
        nameItem->setData(Qt::UserRole, qName);
        nameItem->setForeground(layer.isBuiltIn ? builtInFg : userFg);
        if (layer.isBuiltIn) {
            nameItem->setFlags(nameItem->flags() & ~Qt::ItemIsEditable);
            nameItem->setToolTip(tr("Built-in system layer"));
        } else {
            nameItem->setFlags(nameItem->flags() | Qt::ItemIsEditable);
            nameItem->setToolTip(tr("User layer (double-click to rename)"));
        }
        table_->setItem(row, 1, nameItem);

        // Col 2: Show checkbox
        auto* showBox = new QCheckBox(table_);
        showBox->setObjectName(QStringLiteral("layerShowCheck_") + qName);
        showBox->setProperty("layerName", qName);
        showBox->setChecked(layer.show);
        auto* showContainer = new QWidget(table_);
        auto* showLayout = new QHBoxLayout(showContainer);
        showLayout->setContentsMargins(0, 0, 0, 0);
        showLayout->setAlignment(Qt::AlignCenter);
        showLayout->addWidget(showBox);
        table_->setCellWidget(row, 2, showContainer);
        connect(showBox, &QCheckBox::toggled, this, [this, qName](bool checked) {
            if (!refreshing_) {
                (void)setLayerVisibility(qName, checked);
            }
        });

        // Col 3: Print checkbox
        auto* printBox = new QCheckBox(table_);
        printBox->setObjectName(QStringLiteral("layerPrintCheck_") + qName);
        printBox->setProperty("layerName", qName);
        printBox->setChecked(layer.print);
        auto* printContainer = new QWidget(table_);
        auto* printLayout = new QHBoxLayout(printContainer);
        printLayout->setContentsMargins(0, 0, 0, 0);
        printLayout->setAlignment(Qt::AlignCenter);
        printLayout->addWidget(printBox);
        table_->setCellWidget(row, 3, printContainer);
        connect(printBox, &QCheckBox::toggled, this, [this, qName](bool checked) {
            if (!refreshing_) {
                (void)setLayerPrintable(qName, checked);
            }
        });
    }

    if (rowToSelect >= 0) {
        table_->selectRow(rowToSelect);
    }

    refreshing_ = false;
    refreshLayerPropertiesPanel();
}

void LayerBarWidget::refreshLayerPropertiesPanel() {
    if (!propertiesBox_ || !propColorButton_ || !propLineTypeCombo_ || !propLineWidthCombo_) {
        return;
    }
    const QString name = selectedLayerName();
    const irrigation::core::Layer* layer = nullptr;
    if (!name.isEmpty() && projectService_) {
        layer = findLayerByName(projectService_->currentProject(), name.toStdString());
    }

    if (!layer) {
        propertiesBox_->setTitle(tr("Layer Properties"));
        propColorButton_->setEnabled(false);
        propColorButton_->setIcon(QIcon());
        propColorButton_->setText(tr("(None)"));
        propColorButton_->setStyleSheet(QString());
        propLineTypeCombo_->setEnabled(false);
        propLineWidthCombo_->setEnabled(false);
        if (deleteLayerButton_) {
            deleteLayerButton_->setEnabled(false);
        }
        return;
    }

    const bool prevRefresh = refreshing_;
    refreshing_ = true;

    propertiesBox_->setTitle(QString::fromStdString(layer->name));
    propColorButton_->setEnabled(true);
    propLineTypeCombo_->setEnabled(true);
    propLineWidthCombo_->setEnabled(true);
    if (deleteLayerButton_) {
        deleteLayerButton_->setEnabled(true);
    }

    updateColorSwatchButton(layer->color);

    {
        const QSignalBlocker b(propLineTypeCombo_);
        int ltIdx = propLineTypeCombo_->findData(layer->lineType);
        if (ltIdx < 0) {
            const bool dark = (themeMode_ == irrigation::ui::style::ThemeMode::Dark);
            propLineTypeCombo_->addItem(
                makeLineTypePreviewIcon(layer->lineType, dark),
                tr("Custom (%1)").arg(layer->lineType),
                layer->lineType);
            ltIdx = propLineTypeCombo_->count() - 1;
        }
        propLineTypeCombo_->setCurrentIndex(ltIdx);
    }

    {
        const QSignalBlocker b(propLineWidthCombo_);
        const int lw = std::clamp(static_cast<int>(std::lround(layer->lineWidth)), 0, 15);
        const int lwIdx = propLineWidthCombo_->findData(lw);
        if (lwIdx >= 0) {
            propLineWidthCombo_->setCurrentIndex(lwIdx);
        }
    }

    refreshing_ = prevRefresh;
}

void LayerBarWidget::refreshGroupsTab() {
    if (!groupsList_ || !groupLayerCombo_) {
        return;
    }
    const QString prevGroup = selectedGroupName();
    const QString prevComboLayer = groupLayerCombo_->currentData().toString();
    const bool dark = (themeMode_ == irrigation::ui::style::ThemeMode::Dark);

    {
        const QSignalBlocker b(groupsList_);
        groupsList_->clear();
        if (projectService_) {
            int rowToSelect = -1;
            const auto& groups = projectService_->currentProject().layerGroups;
            for (std::size_t i = 0; i < groups.size(); ++i) {
                const QString gName = QString::fromStdString(groups[i].name);
                const bool linked = hasLinkedViewForGroup(gName);
                auto* item = new QListWidgetItem(makeGroupIcon(linked, dark), gName, groupsList_);
                item->setData(Qt::UserRole, gName);
                item->setToolTip(linked ? tr("Linked to Saved View '%1'").arg(gName)
                                        : tr("Layer Group (double-click to activate)"));
                if (!prevGroup.isEmpty() && gName == prevGroup) {
                    rowToSelect = static_cast<int>(i);
                }
            }
            if (rowToSelect >= 0) {
                groupsList_->setCurrentRow(rowToSelect);
            }
        }
    }

    {
        const QSignalBlocker b(groupLayerCombo_);
        groupLayerCombo_->clear();
        if (projectService_) {
            for (const auto& layer : projectService_->currentProject().layers) {
                const QString lName = QString::fromStdString(layer.name);
                groupLayerCombo_->addItem(lName, lName);
            }
            if (!prevComboLayer.isEmpty()) {
                const int idx = groupLayerCombo_->findData(prevComboLayer);
                if (idx >= 0) {
                    groupLayerCombo_->setCurrentIndex(idx);
                }
            }
        }
    }

    refreshGroupMembersList();
}

void LayerBarWidget::refreshGroupMembersList() {
    if (!groupMembersList_) {
        return;
    }
    groupMembersList_->clear();
    if (!projectService_) {
        return;
    }
    const QString gName = selectedGroupName();
    if (gName.isEmpty()) {
        return;
    }
    const auto& project = projectService_->currentProject();
    const auto* group = findGroupByName(project, gName.toStdString());
    if (!group) {
        return;
    }
    const bool dark = (themeMode_ == irrigation::ui::style::ThemeMode::Dark);
    const auto counts = countEntitiesByLayer(project);
    for (const auto& member : group->visibleLayers) {
        const auto it = counts.find(member);
        const bool hasData = (it != counts.end() && it->second > 0);
        const QString mName = QString::fromStdString(member);
        auto* item = new QListWidgetItem(
            makeLayerDataIcon(hasData, dark), mName, groupMembersList_);
        item->setData(Qt::UserRole, mName);
    }
}

void LayerBarWidget::refreshViewsTab() {
    if (!viewsList_) {
        return;
    }
    const QString prevView = selectedViewName();
    const bool dark = (themeMode_ == irrigation::ui::style::ThemeMode::Dark);
    QIcon viewIcon = irrigation::ui::style::loadIcon(
        irrigation::ui::style::IconId::SavedView, themeMode_);
    if (viewIcon.isNull()) {
        viewIcon = makeViewIcon(IconBadge::None, dark);
    }

    const QSignalBlocker b(viewsList_);
    viewsList_->clear();
    if (!projectService_) {
        return;
    }
    const auto& views = projectService_->currentProject().savedViews;
    const auto& groups = projectService_->currentProject().layerGroups;
    int rowToSelect = -1;
    for (std::size_t i = 0; i < views.size(); ++i) {
        const QString vName = QString::fromStdString(views[i].name);
        const bool isLinked = std::any_of(
            groups.begin(), groups.end(),
            [&](const irrigation::core::LayerGroup& g) { return g.name == views[i].name; });
        const QIcon itemIcon = isLinked ? makeViewIcon(IconBadge::None, dark, true) : viewIcon;
        auto* item = new QListWidgetItem(itemIcon, vName, viewsList_);
        item->setData(Qt::UserRole, vName);
        item->setData(Qt::UserRole + 1, isLinked);
        item->setToolTip(isLinked
                             ? tr("Double-click to activate view '%1' (linked to group)").arg(vName)
                             : tr("Double-click to activate view '%1'").arg(vName));
        if (!prevView.isEmpty() && vName == prevView) {
            rowToSelect = static_cast<int>(i);
        }
    }
    if (rowToSelect >= 0) {
        viewsList_->setCurrentRow(rowToSelect);
    }
}

bool LayerBarWidget::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        const int key = keyEvent->key();

        if (watched == table_) {
            const bool isEditing = (table_->viewport() != nullptr &&
                                    table_->viewport()->findChild<QLineEdit*>() != nullptr);
            if (!isEditing) {
                if (key == Qt::Key_Space) {
                    toggleSelectedLayersVisibility();
                    return true;
                }
                if (key == Qt::Key_Delete || key == Qt::Key_Backspace) {
                    onDeleteLayerClicked();
                    return true;
                }
            }
        } else if (watched == groupsList_) {
            if (key == Qt::Key_Return || key == Qt::Key_Enter) {
                activateGroupByName(selectedGroupName());
                return true;
            }
            if (key == Qt::Key_Delete || key == Qt::Key_Backspace) {
                onDeleteGroupClicked();
                return true;
            }
        } else if (watched == groupMembersList_) {
            if (key == Qt::Key_Delete || key == Qt::Key_Backspace) {
                onRemoveLayerFromGroupClicked();
                return true;
            }
        } else if (watched == viewsList_) {
            if (key == Qt::Key_Return || key == Qt::Key_Enter) {
                activateViewByName(selectedViewName());
                return true;
            }
            if (key == Qt::Key_Delete || key == Qt::Key_Backspace) {
                onDeleteViewClicked();
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

QString LayerBarWidget::selectedLayerName() const {
    if (!table_ || !table_->selectionModel()) {
        return {};
    }
    const auto rows = table_->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        return {};
    }
    const auto* item = table_->item(rows.front().row(), 1);
    return item ? item->data(Qt::UserRole).toString() : QString();
}

QString LayerBarWidget::selectedGroupName() const {
    if (!groupsList_ || !groupsList_->currentItem()) {
        return {};
    }
    return groupsList_->currentItem()->data(Qt::UserRole).toString();
}

QString LayerBarWidget::selectedViewName() const {
    if (!viewsList_ || !viewsList_->currentItem()) {
        return {};
    }
    return viewsList_->currentItem()->data(Qt::UserRole).toString();
}

bool LayerBarWidget::hasLinkedViewForGroup(const QString& groupName) const {
    if (!projectService_ || groupName.isEmpty()) {
        return false;
    }
    const std::string target = groupName.toStdString();
    for (const auto& v : projectService_->currentProject().savedViews) {
        if (v.name == target || (v.syncedLayerGroup.has_value() && *v.syncedLayerGroup == target)) {
            return true;
        }
    }
    return false;
}

bool LayerBarWidget::hasLinkedGroupForView(const QString& viewName) const {
    if (!projectService_ || viewName.isEmpty()) {
        return false;
    }
    const std::string target = viewName.toStdString();
    const auto& proj = projectService_->currentProject();
    if (findGroupByName(proj, target) != nullptr) {
        return true;
    }
    for (const auto& v : proj.savedViews) {
        if (v.name == target && v.syncedLayerGroup.has_value() &&
            !v.syncedLayerGroup->empty() &&
            findGroupByName(proj, *v.syncedLayerGroup) != nullptr) {
            return true;
        }
    }
    return false;
}

bool LayerBarWidget::updateLayerFlag(const QString& layerName, bool isShowFlag, bool value) {
    if (!projectService_ || !geometryEditor_) {
        return false;
    }
    const std::string targetName = layerName.toStdString();
    const auto* existing = findLayerByName(projectService_->currentProject(), targetName);
    if (!existing) {
        return false;
    }
    irrigation::core::Layer updated = *existing;
    if (isShowFlag) {
        updated.show = value;
    } else {
        updated.print = value;
    }

    const auto status = projectService_->applyMutation(
        "Update Layer Properties",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->setLayerProperties(proj, updated);
        });
    if (!status.ok()) {
        emit statusMessage(status.message.empty()
                               ? tr("Failed to update layer.")
                               : QString::fromStdString(status.message));
        refreshFromProject();
        return false;
    }
    emit layerChanged();
    return true;
}

bool LayerBarWidget::setLayerVisibility(const QString& layerName, bool show) {
    return updateLayerFlag(layerName, true, show);
}

bool LayerBarWidget::setLayerPrintable(const QString& layerName, bool print) {
    return updateLayerFlag(layerName, false, print);
}

void LayerBarWidget::toggleAllLayerFlag(bool isShowFlag) {
    if (!projectService_ || !geometryEditor_) {
        return;
    }
    const auto& layers = projectService_->currentProject().layers;
    if (layers.empty()) {
        return;
    }
    bool allOn = true;
    for (const auto& l : layers) {
        if (!(isShowFlag ? l.show : l.print)) {
            allOn = false;
            break;
        }
    }
    const bool newVal = !allOn;
    const auto status = projectService_->applyMutation(
        isShowFlag ? "Toggle All Layers Visibility" : "Toggle All Layers Print",
        [&](irrigation::core::Project& proj) {
            for (const auto& l : proj.layers) {
                irrigation::core::Layer updated = l;
                if (isShowFlag) {
                    updated.show = newVal;
                } else {
                    updated.print = newVal;
                }
                auto st = geometryEditor_->setLayerProperties(proj, updated);
                if (!st.ok()) {
                    return st;
                }
            }
            return irrigation::core::Status::success();
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        return;
    }
    refreshLayersTab();
    emit layerChanged();
}

void LayerBarWidget::toggleSelectedLayersVisibility() {
    if (!projectService_ || !geometryEditor_ || !table_ || !table_->selectionModel()) {
        return;
    }
    const auto rows = table_->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        return;
    }
    std::vector<std::string> names;
    names.reserve(static_cast<std::size_t>(rows.size()));
    bool allOn = true;
    const auto& proj = projectService_->currentProject();
    for (const auto& idx : rows) {
        const auto* item = table_->item(idx.row(), 1);
        if (!item) {
            continue;
        }
        const std::string name = item->data(Qt::UserRole).toString().toStdString();
        const auto* existing = findLayerByName(proj, name);
        if (!existing) {
            continue;
        }
        if (!existing->show) {
            allOn = false;
        }
        names.push_back(name);
    }
    if (names.empty()) {
        return;
    }
    const bool newVal = !allOn;
    const auto status = projectService_->applyMutation(
        "Toggle Selected Layers Visibility",
        [&](irrigation::core::Project& p) {
            for (const auto& name : names) {
                const auto* existing = findLayerByName(p, name);
                if (!existing) {
                    continue;
                }
                irrigation::core::Layer updated = *existing;
                updated.show = newVal;
                auto st = geometryEditor_->setLayerProperties(p, updated);
                if (!st.ok()) {
                    return st;
                }
            }
            return irrigation::core::Status::success();
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        return;
    }
    refreshLayersTab();
    emit layerChanged();
}

void LayerBarWidget::onLayerSelectionChanged() {
    refreshLayerPropertiesPanel();
}

void LayerBarWidget::onLayerNameItemChanged(int row, int col) {
    if (refreshing_ || col != 1 || !projectService_ || !geometryEditor_ || !table_) {
        return;
    }
    auto* item = table_->item(row, col);
    if (!item) {
        return;
    }
    const QString oldName = item->data(Qt::UserRole).toString();
    const QString newName = item->text().trimmed();
    if (newName.isEmpty() || newName == oldName) {
        refreshing_ = true;
        item->setText(oldName);
        refreshing_ = false;
        return;
    }

    const auto* existing = findLayerByName(projectService_->currentProject(), oldName.toStdString());
    if (!existing || existing->isBuiltIn) {
        refreshing_ = true;
        item->setText(oldName);
        refreshing_ = false;
        emit statusMessage(tr("Built-in system layers cannot be renamed."));
        return;
    }

    const auto status = projectService_->applyMutation(
        "Rename User Layer",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->renameUserLayer(proj, oldName.toStdString(), newName.toStdString());
        });
    if (!status.ok()) {
        refreshing_ = true;
        item->setText(oldName);
        refreshing_ = false;
        emit statusMessage(status.message.empty()
                               ? tr("Failed to rename layer.")
                               : QString::fromStdString(status.message));
        return;
    }

    refreshLayersTab();
    refreshGroupsTab();
    for (int r = 0; r < table_->rowCount(); ++r) {
        if (auto* ni = table_->item(r, 1); ni && ni->data(Qt::UserRole).toString() == newName) {
            table_->selectRow(r);
            break;
        }
    }
    emit statusMessage(tr("Renamed layer '%1' to '%2'.").arg(oldName, newName));
    emit layerChanged();
}

void LayerBarWidget::onHeaderSectionClicked(int logicalIndex) {
    if (logicalIndex == 2) {
        toggleAllLayerFlag(true);
    } else if (logicalIndex == 3) {
        toggleAllLayerFlag(false);
    }
}

void LayerBarWidget::onLayerTableContextMenu(const QPoint& pos) {
    if (!table_) {
        return;
    }
    const QModelIndex idx = table_->indexAt(pos);
    if (idx.isValid() && !table_->selectionModel()->isRowSelected(idx.row(), QModelIndex())) {
        table_->selectRow(idx.row());
    }
    const QString layerName = selectedLayerName();
    if (layerName.isEmpty()) {
        return;
    }

    QMenu menu(this);
    menu.setObjectName(QStringLiteral("layerBarLayersContextMenu"));
    QAction* deleteAct = menu.addAction(tr("Delete Layers"));
    menu.addSeparator();
    QAction* selectAct = menu.addAction(tr("Select Layer Entities"));
    QAction* moveAct = menu.addAction(tr("Move Selection To Layer"));

    connect(deleteAct, &QAction::triggered, this, &LayerBarWidget::onDeleteLayerClicked);
    connect(selectAct, &QAction::triggered, this, [this, layerName]() {
        emit selectEntitiesOnLayerRequested(layerName);
    });
    connect(moveAct, &QAction::triggered, this, [this, layerName]() {
        emit moveSelectionToLayerRequested(layerName);
    });

    menu.exec(table_->viewport()->mapToGlobal(pos));
}

void LayerBarWidget::onPropColorClicked() {
    if (!projectService_ || !geometryEditor_) {
        return;
    }
    const QString name = selectedLayerName();
    if (name.isEmpty()) {
        return;
    }
    const auto* existing = findLayerByName(projectService_->currentProject(), name.toStdString());
    if (!existing) {
        return;
    }
    const QColor chosen = QColorDialog::getColor(toQColor(existing->color), this, tr("Layer Color"));
    if (!chosen.isValid()) {
        return;
    }
    irrigation::core::Layer updated = *existing;
    updated.color = toColorRgba(chosen);
    const auto status = projectService_->applyMutation(
        "Change Layer Color",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->setLayerProperties(proj, updated);
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        return;
    }
    updateColorSwatchButton(updated.color);
    emit layerChanged();
}

void LayerBarWidget::onPropLineTypeChanged(int index) {
    if (refreshing_ || index < 0 || !projectService_ || !geometryEditor_ || !propLineTypeCombo_) {
        return;
    }
    const QString name = selectedLayerName();
    if (name.isEmpty()) {
        return;
    }
    const auto* existing = findLayerByName(projectService_->currentProject(), name.toStdString());
    if (!existing) {
        return;
    }
    const int lt = propLineTypeCombo_->itemData(index).toInt();
    if (lt == existing->lineType) {
        return;
    }
    irrigation::core::Layer updated = *existing;
    updated.lineType = lt;
    const auto status = projectService_->applyMutation(
        "Change Layer Line Type",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->setLayerProperties(proj, updated);
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        refreshLayerPropertiesPanel();
        return;
    }
    emit layerChanged();
}

void LayerBarWidget::onPropLineWidthChanged(int index) {
    if (refreshing_ || index < 0 || !projectService_ || !geometryEditor_ || !propLineWidthCombo_) {
        return;
    }
    const QString name = selectedLayerName();
    if (name.isEmpty()) {
        return;
    }
    const auto* existing = findLayerByName(projectService_->currentProject(), name.toStdString());
    if (!existing) {
        return;
    }
    const double lw = static_cast<double>(propLineWidthCombo_->itemData(index).toInt());
    if (std::abs(lw - existing->lineWidth) < 1e-9) {
        return;
    }
    irrigation::core::Layer updated = *existing;
    updated.lineWidth = lw;
    const auto status = projectService_->applyMutation(
        "Change Layer Line Width",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->setLayerProperties(proj, updated);
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        refreshLayerPropertiesPanel();
        return;
    }
    emit layerChanged();
}

void LayerBarWidget::onAddLayerClicked() {
    if (!projectService_ || !geometryEditor_) {
        return;
    }
    const QString name = newLayerNameEdit_ ? newLayerNameEdit_->text().trimmed() : QString();
    if (name.isEmpty()) {
        if (newLayerNameEdit_) {
            newLayerNameEdit_->setFocus();
        }
        emit statusMessage(tr("Enter a layer name to add."));
        return;
    }

    irrigation::core::Layer layer;
    layer.name = name.toStdString();
    layer.isBuiltIn = false;
    layer.show = true;
    layer.print = true;
    layer.color = {31, 111, 139, 255};
    layer.lineType = 1;
    layer.lineWidth = 1.0;

    const auto status = projectService_->applyMutation(
        "Add User Layer",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->addUserLayer(proj, layer);
        });
    if (!status.ok()) {
        emit statusMessage(status.message.empty()
                               ? tr("Failed to add layer.")
                               : QString::fromStdString(status.message));
        return;
    }
    if (newLayerNameEdit_) {
        newLayerNameEdit_->clear();
    }
    refreshLayersTab();
    refreshGroupsTab();
    emit statusMessage(tr("Added layer '%1'.").arg(name));
    emit layerChanged();
}

void LayerBarWidget::onDeleteLayerClicked() {
    if (!projectService_ || !geometryEditor_ || !validator_) {
        return;
    }
    const QString name = selectedLayerName();
    if (name.isEmpty()) {
        return;
    }
    const auto guard = validator_->canDeleteLayer(
        projectService_->currentProject(), name.toStdString());
    if (!guard.ok()) {
        emit statusMessage(guard.message.empty()
                               ? tr("Cannot delete layer '%1'.").arg(name)
                               : QString::fromStdString(guard.message));
        return;
    }
    const auto status = projectService_->applyMutation(
        "Delete User Layer",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->deleteUserLayer(proj, name.toStdString());
        });
    if (!status.ok()) {
        emit statusMessage(status.message.empty()
                               ? tr("Failed to delete layer.")
                               : QString::fromStdString(status.message));
        return;
    }
    refreshLayersTab();
    refreshGroupsTab();
    emit statusMessage(tr("Deleted layer '%1'.").arg(name));
    emit layerChanged();
}

void LayerBarWidget::onManageClicked() {
    emit manageRequested();
}

// --- Groups tab slots ---

void LayerBarWidget::onGroupSelectionChanged() {
    refreshGroupMembersList();
}

void LayerBarWidget::onGroupActivated(QListWidgetItem* item) {
    if (!item) {
        return;
    }
    activateGroupByName(item->data(Qt::UserRole).toString());
}

void LayerBarWidget::activateGroupByName(const QString& groupName) {
    if (groupName.isEmpty() || !projectService_ || !geometryEditor_) {
        return;
    }
    const auto status = projectService_->applyMutation(
        "Apply Layer Group",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->applyLayerGroup(proj, groupName.toStdString());
        });
    if (!status.ok()) {
        emit statusMessage(status.message.empty()
                               ? tr("Failed to activate layer group.")
                               : QString::fromStdString(status.message));
        return;
    }
    refreshLayersTab();
    emit statusMessage(tr("Activated layer group '%1'.").arg(groupName));
    emit layerChanged();
}

void LayerBarWidget::onAddGroupClicked() {
    if (!projectService_ || !geometryEditor_) {
        return;
    }
    const QString name = groupNameEdit_ ? groupNameEdit_->text().trimmed() : QString();
    if (name.isEmpty()) {
        if (groupNameEdit_) {
            groupNameEdit_->setFocus();
        }
        emit statusMessage(tr("Enter a layer group name."));
        return;
    }
    irrigation::core::LayerGroup group;
    group.name = name.toStdString();
    for (const auto& l : projectService_->currentProject().layers) {
        if (l.show) {
            group.visibleLayers.push_back(l.name);
        }
    }
    const auto status = projectService_->applyMutation(
        "Save Layer Group",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->saveLayerGroup(proj, group);
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        return;
    }
    if (groupNameEdit_) {
        groupNameEdit_->clear();
    }
    refreshGroupsTab();
    selectGroupInTab(name);
    emit statusMessage(tr("Saved layer group '%1'.").arg(name));
    emit layerChanged();
}

void LayerBarWidget::onDeleteGroupClicked() {
    deleteGroupByName(selectedGroupName());
}

void LayerBarWidget::deleteGroupByName(const QString& groupName) {
    if (groupName.isEmpty() || !projectService_) {
        return;
    }
    const std::string target = groupName.toStdString();
    const auto status = projectService_->applyMutation(
        "Delete Layer Group",
        [&](irrigation::core::Project& proj) {
            auto it = std::find_if(proj.layerGroups.begin(), proj.layerGroups.end(),
                                   [&](const irrigation::core::LayerGroup& g) {
                                       return g.name == target;
                                   });
            if (it == proj.layerGroups.end()) {
                return irrigation::core::Status::failure(
                    irrigation::core::ErrorCode::NotFound,
                    "Layer group not found: " + target);
            }
            proj.layerGroups.erase(it);
            return irrigation::core::Status::success();
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        return;
    }
    refreshGroupsTab();
    emit statusMessage(tr("Deleted layer group '%1'.").arg(groupName));
    emit layerChanged();
}

void LayerBarWidget::onSaveDefaultGroupsClicked() {
    if (!projectService_) {
        return;
    }
    QJsonArray arr;
    for (const auto& g : projectService_->currentProject().layerGroups) {
        QJsonObject obj;
        obj.insert(QStringLiteral("name"), QString::fromStdString(g.name));
        obj.insert(QStringLiteral("isGlobalDefault"), g.isGlobalDefault);
        QJsonArray layersArr;
        for (const auto& l : g.visibleLayers) {
            layersArr.append(QString::fromStdString(l));
        }
        obj.insert(QStringLiteral("visibleLayers"), layersArr);
        arr.append(obj);
    }
    const QString json = QString::fromUtf8(
        QJsonDocument(arr).toJson(QJsonDocument::Compact));
    QSettings settings(QString::fromLatin1(kSettingsOrg), QString::fromLatin1(kSettingsApp));
    settings.setValue(QString::fromLatin1(kDefaultGroupsKey), json);
    settings.sync();
    emit statusMessage(tr("Saved %1 default layer group(s).").arg(arr.size()));
}

void LayerBarWidget::onLoadDefaultGroupsClicked() {
    if (!projectService_ || !geometryEditor_) {
        return;
    }
    QSettings settings(QString::fromLatin1(kSettingsOrg), QString::fromLatin1(kSettingsApp));
    const QString json = settings.value(QString::fromLatin1(kDefaultGroupsKey)).toString();
    if (json.isEmpty()) {
        emit statusMessage(tr("No saved default layer groups found."));
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
        emit statusMessage(tr("Saved default layer groups data is invalid."));
        return;
    }
    std::vector<irrigation::core::LayerGroup> loaded;
    for (const auto& val : doc.array()) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
        if (name.isEmpty()) {
            continue;
        }
        irrigation::core::LayerGroup g;
        g.name = name.toStdString();
        g.isGlobalDefault = obj.value(QStringLiteral("isGlobalDefault")).toBool(false);
        const QJsonArray vis = obj.value(QStringLiteral("visibleLayers")).toArray();
        for (const auto& lv : vis) {
            const QString ln = lv.toString();
            if (!ln.isEmpty()) {
                g.visibleLayers.push_back(ln.toStdString());
            }
        }
        loaded.push_back(std::move(g));
    }
    if (loaded.empty()) {
        emit statusMessage(tr("No valid default layer groups to load."));
        return;
    }
    const auto status = projectService_->applyMutation(
        "Load Default Layer Groups",
        [&](irrigation::core::Project& proj) {
            for (const auto& g : loaded) {
                auto st = geometryEditor_->saveLayerGroup(proj, g);
                if (!st.ok()) {
                    return st;
                }
            }
            return irrigation::core::Status::success();
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        return;
    }
    refreshGroupsTab();
    emit statusMessage(tr("Loaded %1 default layer group(s).")
                           .arg(static_cast<int>(loaded.size())));
    emit layerChanged();
}

void LayerBarWidget::onAddLayerToGroupClicked() {
    if (!projectService_ || !geometryEditor_ || !groupLayerCombo_) {
        return;
    }
    const QString gName = selectedGroupName();
    const QString lName = groupLayerCombo_->currentData().toString();
    if (gName.isEmpty() || lName.isEmpty()) {
        return;
    }
    const auto* existing = findGroupByName(
        projectService_->currentProject(), gName.toStdString());
    if (!existing) {
        return;
    }
    irrigation::core::LayerGroup updated = *existing;
    const std::string lStd = lName.toStdString();
    if (std::find(updated.visibleLayers.begin(), updated.visibleLayers.end(), lStd) !=
        updated.visibleLayers.end()) {
        return;
    }
    updated.visibleLayers.push_back(lStd);
    const auto status = projectService_->applyMutation(
        "Add Layer to Group",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->saveLayerGroup(proj, updated);
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        return;
    }
    refreshGroupMembersList();
    emit layerChanged();
}

void LayerBarWidget::onRemoveLayerFromGroupClicked() {
    if (!projectService_ || !geometryEditor_ || !groupMembersList_) {
        return;
    }
    const QString gName = selectedGroupName();
    auto* memberItem = groupMembersList_->currentItem();
    if (gName.isEmpty() || !memberItem) {
        return;
    }
    const auto* existing = findGroupByName(
        projectService_->currentProject(), gName.toStdString());
    if (!existing) {
        return;
    }
    const std::string lStd = memberItem->data(Qt::UserRole).toString().toStdString();
    irrigation::core::LayerGroup updated = *existing;
    updated.visibleLayers.erase(
        std::remove(updated.visibleLayers.begin(), updated.visibleLayers.end(), lStd),
        updated.visibleLayers.end());
    const auto status = projectService_->applyMutation(
        "Remove Layer from Group",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->saveLayerGroup(proj, updated);
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        return;
    }
    refreshGroupMembersList();
    emit layerChanged();
}

void LayerBarWidget::onGroupsContextMenu(const QPoint& pos) {
    if (!groupsList_) {
        return;
    }
    auto* item = groupsList_->itemAt(pos);
    if (item) {
        groupsList_->setCurrentItem(item);
    }
    const QString gName = selectedGroupName();
    const bool hasGroup = !gName.isEmpty();
    const bool hasView = hasGroup && hasLinkedViewForGroup(gName);

    QMenu menu(this);
    menu.setObjectName(QStringLiteral("layerBarGroupsContextMenu"));
    QAction* activateAct = menu.addAction(tr("Activate Group"));
    QAction* deleteAct = menu.addAction(tr("Delete Group"));
    menu.addSeparator();
    QAction* gotoViewAct = menu.addAction(tr("Goto View"));
    menu.addSeparator();
    QAction* saveDefaultsAct = menu.addAction(tr("Save Groups"));
    QAction* loadDefaultsAct = menu.addAction(tr("Restore Defaults"));

    activateAct->setEnabled(hasGroup);
    deleteAct->setEnabled(hasGroup);
    gotoViewAct->setEnabled(hasView);

    connect(activateAct, &QAction::triggered, this, [this, gName]() {
        activateGroupByName(gName);
    });
    connect(deleteAct, &QAction::triggered, this, [this, gName]() {
        deleteGroupByName(gName);
    });
    connect(gotoViewAct, &QAction::triggered, this, [this, gName]() {
        selectViewInTab(gName);
    });
    connect(saveDefaultsAct, &QAction::triggered,
            this, &LayerBarWidget::onSaveDefaultGroupsClicked);
    connect(loadDefaultsAct, &QAction::triggered,
            this, &LayerBarWidget::onLoadDefaultGroupsClicked);

    menu.exec(groupsList_->viewport()->mapToGlobal(pos));
}

// --- Views tab slots ---

void LayerBarWidget::onViewActivated(QListWidgetItem* item) {
    if (!item) {
        return;
    }
    activateViewByName(item->data(Qt::UserRole).toString());
}

void LayerBarWidget::activateViewByName(const QString& viewName) {
    if (viewName.isEmpty() || !projectService_ || !geometryEditor_) {
        return;
    }
    irrigation::core::Result<irrigation::core::SavedView> result;
    const auto status = projectService_->applyMutation(
        "Apply Saved View",
        [&](irrigation::core::Project& proj) {
            result = geometryEditor_->applySavedView(proj, viewName.toStdString());
            return result.ok()
                       ? irrigation::core::Status::success(result.diagnostics)
                       : irrigation::core::Status::failure(result.error, result.message, result.diagnostics);
        });
    if (!status.ok() || !result.value.has_value()) {
        emit statusMessage(status.message.empty()
                               ? tr("Failed to apply saved view.")
                               : QString::fromStdString(status.message));
        return;
    }
    refreshLayersTab();
    emit statusMessage(tr("Applied view '%1'.").arg(viewName));
    emit savedViewApplied(*result.value);
    emit layerChanged();
}

void LayerBarWidget::onAddViewClicked() {
    if (!projectService_ || !geometryEditor_) {
        return;
    }
    const QString name = viewNameEdit_ ? viewNameEdit_->text().trimmed() : QString();
    if (name.isEmpty()) {
        if (viewNameEdit_) {
            viewNameEdit_->setFocus();
        }
        emit statusMessage(tr("Enter a view name."));
        return;
    }

    irrigation::core::SavedView view;
    view.name = name.toStdString();
    if (currentViewBounds_.valid) {
        view.minCorner = currentViewBounds_.min;
        view.maxCorner = currentViewBounds_.max;
    } else {
        const auto pb = irrigation::core::computeProjectBounds(
            projectService_->currentProject(), true);
        if (pb.valid) {
            view.minCorner = pb.min;
            view.maxCorner = pb.max;
        }
    }

    const bool autoSync = autoSyncGroupsCheck_ && autoSyncGroupsCheck_->isChecked();
    if (autoSync) {
        view.syncedLayerGroup = name.toStdString();
    }

    const auto status = projectService_->applyMutation(
        "Save View",
        [&](irrigation::core::Project& proj) {
            if (autoSync) {
                irrigation::core::LayerGroup grp;
                grp.name = name.toStdString();
                for (const auto& l : proj.layers) {
                    if (l.show) {
                        grp.visibleLayers.push_back(l.name);
                    }
                }
                auto gst = geometryEditor_->saveLayerGroup(proj, grp);
                if (!gst.ok()) {
                    return gst;
                }
            }
            return geometryEditor_->saveView(proj, view);
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        return;
    }
    if (viewNameEdit_) {
        viewNameEdit_->clear();
    }
    refreshViewsTab();
    refreshGroupsTab();
    selectViewInTab(name);
    emit statusMessage(tr("Saved view '%1'.").arg(name));
    emit layerChanged();
}

void LayerBarWidget::onDeleteViewClicked() {
    deleteViewByName(selectedViewName());
}

void LayerBarWidget::deleteViewByName(const QString& viewName) {
    if (viewName.isEmpty() || !projectService_) {
        return;
    }
    const std::string target = viewName.toStdString();
    const auto status = projectService_->applyMutation(
        "Delete View",
        [&](irrigation::core::Project& proj) {
            auto it = std::find_if(proj.savedViews.begin(), proj.savedViews.end(),
                                   [&](const irrigation::core::SavedView& v) {
                                       return v.name == target;
                                   });
            if (it == proj.savedViews.end()) {
                return irrigation::core::Status::failure(
                    irrigation::core::ErrorCode::NotFound,
                    "Saved view not found: " + target);
            }
            proj.savedViews.erase(it);
            return irrigation::core::Status::success();
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        return;
    }
    refreshViewsTab();
    refreshGroupsTab();
    emit statusMessage(tr("Deleted view '%1'.").arg(viewName));
    emit layerChanged();
}

void LayerBarWidget::onViewsContextMenu(const QPoint& pos) {
    if (!viewsList_) {
        return;
    }
    auto* item = viewsList_->itemAt(pos);
    if (item) {
        viewsList_->setCurrentItem(item);
    }
    const QString vName = selectedViewName();
    const bool hasView = !vName.isEmpty();
    const bool hasGroup = hasView && hasLinkedGroupForView(vName);

    QMenu menu(this);
    menu.setObjectName(QStringLiteral("layerBarViewsContextMenu"));
    QAction* activateAct = menu.addAction(tr("Activate View"));
    QAction* updateAct = menu.addAction(tr("Update View"));
    QAction* deleteAct = menu.addAction(tr("Delete View"));
    QAction* gotoGroupAct = menu.addAction(tr("Goto Group"));

    activateAct->setEnabled(hasView);
    updateAct->setEnabled(hasView);
    deleteAct->setEnabled(hasView);
    gotoGroupAct->setEnabled(hasGroup);

    connect(activateAct, &QAction::triggered, this, [this, vName]() {
        activateViewByName(vName);
    });
    connect(updateAct, &QAction::triggered, this, [this, vName]() {
        emit updateViewRequested(vName);
    });
    connect(deleteAct, &QAction::triggered, this, [this, vName]() {
        deleteViewByName(vName);
    });
    connect(gotoGroupAct, &QAction::triggered, this, [this, vName]() {
        selectGroupInTab(vName);
    });

    menu.exec(viewsList_->viewport()->mapToGlobal(pos));
}

void LayerBarWidget::selectGroupInTab(const QString& groupName) {
    if (!tabs_ || !groupsList_) {
        return;
    }
    tabs_->setCurrentIndex(1);
    QString targetName = groupName;
    if (projectService_ && findGroupByName(projectService_->currentProject(),
                                           targetName.toStdString()) == nullptr) {
        for (const auto& v : projectService_->currentProject().savedViews) {
            if (v.name == targetName.toStdString() && v.syncedLayerGroup.has_value()) {
                targetName = QString::fromStdString(*v.syncedLayerGroup);
                break;
            }
        }
    }
    for (int i = 0; i < groupsList_->count(); ++i) {
        if (groupsList_->item(i)->data(Qt::UserRole).toString() == targetName) {
            groupsList_->setCurrentRow(i);
            break;
        }
    }
}

void LayerBarWidget::selectViewInTab(const QString& viewName) {
    if (!tabs_ || !viewsList_) {
        return;
    }
    tabs_->setCurrentIndex(2);
    for (int i = 0; i < viewsList_->count(); ++i) {
        if (viewsList_->item(i)->data(Qt::UserRole).toString() == viewName) {
            viewsList_->setCurrentRow(i);
            return;
        }
    }
    if (projectService_) {
        const std::string target = viewName.toStdString();
        for (const auto& v : projectService_->currentProject().savedViews) {
            if (v.syncedLayerGroup.has_value() && *v.syncedLayerGroup == target) {
                const QString matched = QString::fromStdString(v.name);
                for (int i = 0; i < viewsList_->count(); ++i) {
                    if (viewsList_->item(i)->data(Qt::UserRole).toString() == matched) {
                        viewsList_->setCurrentRow(i);
                        break;
                    }
                }
                break;
            }
        }
    }
}

// ============================================================================
// LayerManagerDialog
// ============================================================================

LayerManagerDialog::LayerManagerDialog(irrigation::core::IProjectService* projectService,
                                       const irrigation::core::BoundingBox2D& currentViewBounds,
                                       QWidget* parent)
    : QDialog(parent),
      projectService_(projectService),
      geometryEditor_(irrigation::core::createGeometryEditor()),
      validator_(irrigation::core::createProjectValidator()),
      currentViewBounds_(currentViewBounds) {
    setObjectName(QStringLiteral("layerManagerDialog"));
    setWindowTitle(tr("Layer Manager"));
    resize(680, 460);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(12, 12, 12, 12);
    rootLayout->setSpacing(8);

    tabs_ = new QTabWidget(this);
    tabs_->setObjectName(QStringLiteral("layerManagerTabs"));

    auto* layersTab = new QWidget(tabs_);
    buildLayersTab(layersTab);
    tabs_->addTab(layersTab, tr("Layers"));

    auto* groupsTab = new QWidget(tabs_);
    buildGroupsTab(groupsTab);
    tabs_->addTab(groupsTab, tr("Layer Groups"));

    auto* viewsTab = new QWidget(tabs_);
    buildViewsTab(viewsTab);
    tabs_->addTab(viewsTab, tr("Saved Views"));

    statusReadout_ = new QLineEdit(this);
    statusReadout_->setReadOnly(true);
    statusReadout_->setPlaceholderText(tr("Ready"));

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);

    rootLayout->addWidget(tabs_, 1);
    rootLayout->addWidget(statusReadout_);
    rootLayout->addWidget(buttons);

    refreshAll();
}

void LayerManagerDialog::setCurrentViewBounds(const irrigation::core::BoundingBox2D& bounds) {
    currentViewBounds_ = bounds;
}

void LayerManagerDialog::setCurrentViewBoundsProvider(
    std::function<irrigation::core::BoundingBox2D()> provider) {
    currentViewBoundsProvider_ = std::move(provider);
}

void LayerManagerDialog::buildLayersTab(QWidget* tab) {
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    layersTable_ = new QTableWidget(0, 7, tab);
    layersTable_->setObjectName(QStringLiteral("layerManagerTable"));
    layersTable_->setHorizontalHeaderLabels(
        {tr("Name"), tr("Type"), tr("Show"), tr("Print"), tr("Color"), tr("Line Type"), tr("Width")});
    layersTable_->verticalHeader()->setVisible(false);
    layersTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    layersTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    layersTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    layersTable_->setAlternatingRowColors(true);

    connect(layersTable_, &QTableWidget::itemSelectionChanged,
            this, &LayerManagerDialog::onLayerSelectionChanged);
    connect(layersTable_, &QTableWidget::cellChanged,
            this, &LayerManagerDialog::onLayerItemChanged);

    auto* btnRow = new QHBoxLayout();
    addLayerBtn_ = new QPushButton(tr("Add Layer..."), tab);
    renameLayerBtn_ = new QPushButton(tr("Rename..."), tab);
    deleteLayerBtn_ = new QPushButton(tr("Delete"), tab);
    colorLayerBtn_ = new QPushButton(tr("Color..."), tab);

    connect(addLayerBtn_, &QPushButton::clicked, this, &LayerManagerDialog::onAddLayer);
    connect(renameLayerBtn_, &QPushButton::clicked, this, &LayerManagerDialog::onRenameLayer);
    connect(deleteLayerBtn_, &QPushButton::clicked, this, &LayerManagerDialog::onDeleteLayer);
    connect(colorLayerBtn_, &QPushButton::clicked, this, &LayerManagerDialog::onEditLayerColor);

    btnRow->addWidget(addLayerBtn_);
    btnRow->addWidget(renameLayerBtn_);
    btnRow->addWidget(deleteLayerBtn_);
    btnRow->addWidget(colorLayerBtn_);
    btnRow->addStretch(1);

    layout->addWidget(layersTable_, 1);
    layout->addLayout(btnRow);
}

void LayerManagerDialog::buildGroupsTab(QWidget* tab) {
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    groupsList_ = new QListWidget(tab);
    groupsList_->setObjectName(QStringLiteral("layerGroupsList"));

    auto* formRow = new QHBoxLayout();
    groupNameEdit_ = new QLineEdit(tab);
    groupNameEdit_->setPlaceholderText(tr("Layer group name"));
    saveGroupBtn_ = new QPushButton(tr("Save Current Visibility"), tab);
    applyGroupBtn_ = new QPushButton(tr("Apply Group"), tab);

    connect(saveGroupBtn_, &QPushButton::clicked, this, &LayerManagerDialog::onSaveLayerGroup);
    connect(applyGroupBtn_, &QPushButton::clicked, this, &LayerManagerDialog::onApplyLayerGroup);

    formRow->addWidget(groupNameEdit_, 1);
    formRow->addWidget(saveGroupBtn_);
    formRow->addWidget(applyGroupBtn_);

    layout->addWidget(groupsList_, 1);
    layout->addLayout(formRow);
}

void LayerManagerDialog::buildViewsTab(QWidget* tab) {
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    viewsList_ = new QListWidget(tab);
    viewsList_->setObjectName(QStringLiteral("savedViewsList"));

    auto* form = new QFormLayout();
    viewNameEdit_ = new QLineEdit(tab);
    viewNameEdit_->setPlaceholderText(tr("Saved view name"));
    viewGroupCombo_ = new QComboBox(tab);
    form->addRow(tr("View Name:"), viewNameEdit_);
    form->addRow(tr("Synced Layer Group:"), viewGroupCombo_);

    auto* btnRow = new QHBoxLayout();
    saveViewBtn_ = new QPushButton(tr("Save Current View"), tab);
    applyViewBtn_ = new QPushButton(tr("Apply View"), tab);
    connect(saveViewBtn_, &QPushButton::clicked, this, &LayerManagerDialog::onSaveView);
    connect(applyViewBtn_, &QPushButton::clicked, this, &LayerManagerDialog::onApplyView);
    btnRow->addWidget(saveViewBtn_);
    btnRow->addWidget(applyViewBtn_);
    btnRow->addStretch(1);

    layout->addWidget(viewsList_, 1);
    layout->addLayout(form);
    layout->addLayout(btnRow);
}

void LayerManagerDialog::refreshAll() {
    refreshLayersTable();
    refreshGroupsList();
    refreshViewsList();
    onLayerSelectionChanged();
}

void LayerManagerDialog::refreshLayersTable() {
    refreshing_ = true;
    layersTable_->setRowCount(0);
    if (!projectService_) {
        refreshing_ = false;
        return;
    }

    const auto& layers = projectService_->currentProject().layers;
    layersTable_->setRowCount(static_cast<int>(layers.size()));

    for (std::size_t i = 0; i < layers.size(); ++i) {
        const auto& l = layers[i];
        const int row = static_cast<int>(i);

        auto* nameItem = new QTableWidgetItem(QString::fromStdString(l.name));
        nameItem->setFlags(nameItem->flags() & ~Qt::ItemIsEditable);
        layersTable_->setItem(row, 0, nameItem);

        auto* typeItem = new QTableWidgetItem(l.isBuiltIn ? tr("Built-in") : tr("User"));
        typeItem->setFlags(typeItem->flags() & ~Qt::ItemIsEditable);
        layersTable_->setItem(row, 1, typeItem);

        auto* showItem = new QTableWidgetItem();
        showItem->setFlags((showItem->flags() & ~Qt::ItemIsEditable) | Qt::ItemIsUserCheckable);
        showItem->setCheckState(l.show ? Qt::Checked : Qt::Unchecked);
        layersTable_->setItem(row, 2, showItem);

        auto* printItem = new QTableWidgetItem();
        printItem->setFlags((printItem->flags() & ~Qt::ItemIsEditable) | Qt::ItemIsUserCheckable);
        printItem->setCheckState(l.print ? Qt::Checked : Qt::Unchecked);
        layersTable_->setItem(row, 3, printItem);

        auto* colorItem = new QTableWidgetItem(toQColor(l.color).name().toUpper());
        colorItem->setFlags(colorItem->flags() & ~Qt::ItemIsEditable);
        colorItem->setBackground(toQColor(l.color));
        const QColor qc = toQColor(l.color);
        const int lum = (qc.red() * 299 + qc.green() * 587 + qc.blue() * 114) / 1000;
        colorItem->setForeground(lum < 128 ? Qt::white : Qt::black);
        layersTable_->setItem(row, 4, colorItem);

        auto* lineTypeItem = new QTableWidgetItem(QString::number(l.lineType));
        layersTable_->setItem(row, 5, lineTypeItem);

        auto* widthItem = new QTableWidgetItem(formatNumber(l.lineWidth, 2));
        layersTable_->setItem(row, 6, widthItem);
    }

    refreshing_ = false;
}

void LayerManagerDialog::refreshGroupsList() {
    groupsList_->clear();
    viewGroupCombo_->clear();
    viewGroupCombo_->addItem(tr("(None)"), QString());

    if (!projectService_) {
        return;
    }
    for (const auto& g : projectService_->currentProject().layerGroups) {
        const QString name = QString::fromStdString(g.name);
        groupsList_->addItem(tr("%1 (%2 visible)")
                                 .arg(name)
                                 .arg(static_cast<int>(g.visibleLayers.size())));
        groupsList_->item(groupsList_->count() - 1)->setData(Qt::UserRole, name);
        viewGroupCombo_->addItem(name, name);
    }
}

void LayerManagerDialog::refreshViewsList() {
    viewsList_->clear();
    if (!projectService_) {
        return;
    }
    for (const auto& v : projectService_->currentProject().savedViews) {
        const QString name = QString::fromStdString(v.name);
        const QString groupSuffix = v.syncedLayerGroup.has_value() && !v.syncedLayerGroup->empty()
                                        ? tr(" [Group: %1]").arg(QString::fromStdString(*v.syncedLayerGroup))
                                        : QString();
        auto* item = new QListWidgetItem(
            tr("%1  (%2) - (%3)%4")
                .arg(name,
                     formatPair(v.minCorner.x, v.minCorner.y, 1),
                     formatPair(v.maxCorner.x, v.maxCorner.y, 1),
                     groupSuffix),
            viewsList_);
        item->setData(Qt::UserRole, name);
    }
}

QString LayerManagerDialog::selectedLayerName() const {
    const auto rows = layersTable_->selectionModel()
                          ? layersTable_->selectionModel()->selectedRows()
                          : QModelIndexList{};
    if (rows.isEmpty()) {
        return {};
    }
    const auto* item = layersTable_->item(rows.front().row(), 0);
    return item ? item->text() : QString();
}

void LayerManagerDialog::showStatus(const QString& msg, bool /*isError*/) {
    statusReadout_->setText(msg);
}

void LayerManagerDialog::onLayerSelectionChanged() {
    const QString name = selectedLayerName();
    bool hasSelection = !name.isEmpty();
    bool isBuiltIn = true;
    if (hasSelection && projectService_) {
        if (const auto* l = findLayerByName(projectService_->currentProject(), name.toStdString())) {
            isBuiltIn = l->isBuiltIn;
        }
    }
    colorLayerBtn_->setEnabled(hasSelection);
    renameLayerBtn_->setEnabled(hasSelection && !isBuiltIn);
    deleteLayerBtn_->setEnabled(hasSelection && !isBuiltIn);
}

void LayerManagerDialog::onAddLayer() {
    if (!projectService_ || !geometryEditor_) {
        return;
    }
    bool ok = false;
    const QString name = QInputDialog::getText(
        this, tr("Add Layer"), tr("New user layer name:"), QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty()) {
        return;
    }

    irrigation::core::Layer layer;
    layer.name = name.toStdString();
    layer.isBuiltIn = false;
    layer.show = true;
    layer.print = true;
    layer.color = {31, 111, 139, 255};
    layer.lineType = 1;
    layer.lineWidth = 1.0;

    const auto status = projectService_->applyMutation(
        "Add User Layer",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->addUserLayer(proj, layer);
        });
    if (!status.ok()) {
        showStatus(QString::fromStdString(status.message), true);
        return;
    }
    refreshLayersTable();
    showStatus(tr("Added layer '%1'.").arg(name));
    emit layersModified();
}

void LayerManagerDialog::onRenameLayer() {
    if (!projectService_ || !geometryEditor_) {
        return;
    }
    const QString oldName = selectedLayerName();
    if (oldName.isEmpty()) {
        return;
    }
    bool ok = false;
    const QString newName = QInputDialog::getText(
        this, tr("Rename Layer"), tr("New name:"), QLineEdit::Normal, oldName, &ok).trimmed();
    if (!ok || newName.isEmpty() || newName == oldName) {
        return;
    }
    const auto status = projectService_->applyMutation(
        "Rename User Layer",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->renameUserLayer(proj, oldName.toStdString(), newName.toStdString());
        });
    if (!status.ok()) {
        showStatus(QString::fromStdString(status.message), true);
        return;
    }
    refreshLayersTable();
    showStatus(tr("Renamed layer to '%1'.").arg(newName));
    emit layersModified();
}

void LayerManagerDialog::onDeleteLayer() {
    if (!projectService_ || !geometryEditor_ || !validator_) {
        return;
    }
    const QString name = selectedLayerName();
    if (name.isEmpty()) {
        return;
    }
    const auto guard = validator_->canDeleteLayer(projectService_->currentProject(), name.toStdString());
    if (!guard.ok()) {
        showStatus(QString::fromStdString(guard.message), true);
        QMessageBox::warning(this, tr("Cannot Delete Layer"), QString::fromStdString(guard.message));
        return;
    }
    const auto status = projectService_->applyMutation(
        "Delete User Layer",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->deleteUserLayer(proj, name.toStdString());
        });
    if (!status.ok()) {
        showStatus(QString::fromStdString(status.message), true);
        return;
    }
    refreshLayersTable();
    showStatus(tr("Deleted layer '%1'.").arg(name));
    emit layersModified();
}

void LayerManagerDialog::onEditLayerColor() {
    if (!projectService_ || !geometryEditor_) {
        return;
    }
    const QString name = selectedLayerName();
    if (name.isEmpty()) {
        return;
    }
    const auto* existing = findLayerByName(projectService_->currentProject(), name.toStdString());
    if (!existing) {
        return;
    }
    const QColor chosen = QColorDialog::getColor(toQColor(existing->color), this, tr("Layer Color"));
    if (!chosen.isValid()) {
        return;
    }
    irrigation::core::Layer updated = *existing;
    updated.color = toColorRgba(chosen);
    const auto status = projectService_->applyMutation(
        "Change Layer Color",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->setLayerProperties(proj, updated);
        });
    if (!status.ok()) {
        showStatus(QString::fromStdString(status.message), true);
        return;
    }
    refreshLayersTable();
    showStatus(tr("Updated color for '%1'.").arg(name));
    emit layersModified();
}

void LayerManagerDialog::onLayerItemChanged(int row, int col) {
    if (refreshing_ || !projectService_ || !geometryEditor_) {
        return;
    }
    if (col != 2 && col != 3 && col != 5 && col != 6) {
        return;
    }
    const auto* nameItem = layersTable_->item(row, 0);
    if (!nameItem) {
        return;
    }
    const std::string name = nameItem->text().toStdString();
    const auto* existing = findLayerByName(projectService_->currentProject(), name);
    if (!existing) {
        return;
    }
    irrigation::core::Layer updated = *existing;

    if (col == 2) {
        updated.show = (layersTable_->item(row, col)->checkState() == Qt::Checked);
    } else if (col == 3) {
        updated.print = (layersTable_->item(row, col)->checkState() == Qt::Checked);
    } else if (col == 5) {
        bool ok = false;
        const int lt = layersTable_->item(row, col)->text().toInt(&ok);
        if (!ok || lt < 0) {
            refreshLayersTable();
            return;
        }
        updated.lineType = lt;
    } else if (col == 6) {
        const auto parsedW = parseNumber(layersTable_->item(row, col)->text());
        const bool ok = parsedW.has_value();
        const double w = parsedW.value_or(0.0);
        if (!ok || w <= 0.0) {
            refreshLayersTable();
            return;
        }
        updated.lineWidth = w;
    }

    const auto status = projectService_->applyMutation(
        "Update Layer Properties",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->setLayerProperties(proj, updated);
        });
    if (!status.ok()) {
        showStatus(QString::fromStdString(status.message), true);
        refreshLayersTable();
        return;
    }
    showStatus(tr("Updated layer '%1'.").arg(nameItem->text()));
    emit layersModified();
}

void LayerManagerDialog::onSaveLayerGroup() {
    if (!projectService_ || !geometryEditor_) {
        return;
    }
    const QString name = groupNameEdit_->text().trimmed();
    if (name.isEmpty()) {
        showStatus(tr("Enter a layer group name."), true);
        return;
    }
    irrigation::core::LayerGroup group;
    group.name = name.toStdString();
    for (const auto& l : projectService_->currentProject().layers) {
        if (l.show) {
            group.visibleLayers.push_back(l.name);
        }
    }
    const auto status = projectService_->applyMutation(
        "Save Layer Group",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->saveLayerGroup(proj, group);
        });
    if (!status.ok()) {
        showStatus(QString::fromStdString(status.message), true);
        return;
    }
    refreshGroupsList();
    showStatus(tr("Saved layer group '%1'.").arg(name));
    emit layersModified();
}

void LayerManagerDialog::onApplyLayerGroup() {
    if (!projectService_ || !geometryEditor_) {
        return;
    }
    QString name;
    if (auto* item = groupsList_->currentItem()) {
        name = item->data(Qt::UserRole).toString();
    }
    if (name.isEmpty()) {
        name = groupNameEdit_->text().trimmed();
    }
    if (name.isEmpty()) {
        return;
    }
    const auto status = projectService_->applyMutation(
        "Apply Layer Group",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->applyLayerGroup(proj, name.toStdString());
        });
    if (!status.ok()) {
        showStatus(QString::fromStdString(status.message), true);
        return;
    }
    refreshLayersTable();
    showStatus(tr("Applied layer group '%1'.").arg(name));
    emit layersModified();
}

void LayerManagerDialog::onSaveView() {
    if (!projectService_ || !geometryEditor_) {
        return;
    }
    const QString name = viewNameEdit_->text().trimmed();
    if (name.isEmpty()) {
        showStatus(tr("Enter a saved view name."), true);
        return;
    }
    irrigation::core::SavedView view;
    view.name = name.toStdString();
    if (currentViewBoundsProvider_) {
        currentViewBounds_ = currentViewBoundsProvider_();
    }
    if (currentViewBounds_.valid) {
        view.minCorner = currentViewBounds_.min;
        view.maxCorner = currentViewBounds_.max;
    }
    const QString groupName = viewGroupCombo_->currentData().toString();
    if (!groupName.isEmpty()) {
        view.syncedLayerGroup = groupName.toStdString();
    }
    const auto status = projectService_->applyMutation(
        "Save View",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->saveView(proj, view);
        });
    if (!status.ok()) {
        showStatus(QString::fromStdString(status.message), true);
        return;
    }
    refreshViewsList();
    showStatus(tr("Saved view '%1'.").arg(name));
    emit layersModified();
}

void LayerManagerDialog::onApplyView() {
    if (!projectService_ || !geometryEditor_) {
        return;
    }
    QString name;
    if (auto* item = viewsList_->currentItem()) {
        name = item->data(Qt::UserRole).toString();
    }
    if (name.isEmpty()) {
        name = viewNameEdit_->text().trimmed();
    }
    if (name.isEmpty()) {
        return;
    }
    irrigation::core::Result<irrigation::core::SavedView> result;
    const auto status = projectService_->applyMutation(
        "Apply Saved View",
        [&](irrigation::core::Project& proj) {
            result = geometryEditor_->applySavedView(proj, name.toStdString());
            return result.ok()
                       ? irrigation::core::Status::success(result.diagnostics)
                       : irrigation::core::Status::failure(result.error, result.message, result.diagnostics);
        });
    if (!status.ok() || !result.value.has_value()) {
        showStatus(status.message.empty()
                       ? tr("Failed to apply saved view.")
                       : QString::fromStdString(status.message),
                   true);
        return;
    }
    refreshLayersTable();
    showStatus(tr("Applied view '%1'.").arg(name));
    emit savedViewApplied(*result.value);
    emit layersModified();
}

// ============================================================================
// ShowLayerDialog
// ============================================================================

ShowLayerDialog::ShowLayerDialog(const std::vector<irrigation::core::Layer>& layers,
                                 QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("showLayerDialog"));
    setWindowTitle(tr("Show Layer"));
    resize(300, 260);

    auto* layout = new QVBoxLayout(this);
    list_ = new QListWidget(this);
    list_->setObjectName(QStringLiteral("showLayerHiddenList"));

    int hiddenCount = 0;
    for (const auto& layer : layers) {
        if (!layer.show) {
            auto* item = new QListWidgetItem(QString::fromStdString(layer.name), list_);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable | Qt::ItemIsEnabled);
            item->setCheckState(Qt::Unchecked);
            ++hiddenCount;
        }
    }

    if (hiddenCount == 0) {
        layout->addWidget(new QLabel(tr("All layers are currently visible."), this));
        list_->setVisible(false);
    } else {
        layout->addWidget(new QLabel(tr("Select hidden layer(s) to show:"), this));
        layout->addWidget(list_, 1);
    }

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    if (auto* okBtn = buttons->button(QDialogButtonBox::Ok)) {
        okBtn->setEnabled(hiddenCount > 0);
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (item) {
            item->setCheckState(Qt::Checked);
            accept();
        }
    });
    layout->addWidget(buttons);
}

QStringList ShowLayerDialog::selectedLayerNames() const {
    QStringList names;
    if (!list_) {
        return names;
    }
    for (int i = 0; i < list_->count(); ++i) {
        const auto* item = list_->item(i);
        if (item && item->checkState() == Qt::Checked) {
            names.push_back(item->text());
        }
    }
    if (names.isEmpty() && list_->currentItem()) {
        names.push_back(list_->currentItem()->text());
    }
    return names;
}

}  // namespace irrigation::ui
