// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "import_repair_dialogs.hpp"
#include "number_locale.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>

#include <QAbstractItemView>
#include <QButtonGroup>
#include <QColorDialog>
#include <QFontComboBox>
#include <QFontDatabase>
#include <QIcon>
#include <QInputDialog>
#include <QListWidget>
#include <QPixmap>
#include <QRadioButton>
#include <QTabWidget>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace irrigation::ui {

namespace {

constexpr const char* kUserToolsSettingsGroup = "UserTools";

QString severityText(irrigation::core::DiagnosticSeverity sev) {
    switch (sev) {
        case irrigation::core::DiagnosticSeverity::Info: return QStringLiteral("Info");
        case irrigation::core::DiagnosticSeverity::Warning: return QStringLiteral("Warning");
        case irrigation::core::DiagnosticSeverity::Error: return QStringLiteral("Error");
    }
    return QStringLiteral("Info");
}

QFrame* createSummaryCard(const QString& title, int value, QWidget* parent) {
    auto* card = new QFrame(parent);
    card->setFrameShape(QFrame::StyledPanel);
    card->setFrameShadow(QFrame::Raised);
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(10, 6, 10, 6);
    layout->setSpacing(2);

    auto* valueLabel = new QLabel(QString::number(value), card);
    QFont valFont = valueLabel->font();
    valFont.setPointSize(valFont.pointSize() + 4);
    valFont.setBold(true);
    valueLabel->setFont(valFont);
    valueLabel->setAlignment(Qt::AlignCenter);

    auto* titleLabel = new QLabel(title, card);
    titleLabel->setAlignment(Qt::AlignCenter);
    titleLabel->setWordWrap(true);

    layout->addWidget(valueLabel);
    layout->addWidget(titleLabel);
    return card;
}

}  // namespace

// ============================================================================
// ImportExportSettingsDialog
// ============================================================================

namespace {

QColor defaultAciColor(int i) {
    static const QColor base[10] = {
        QColor(0, 0, 0), QColor(255, 0, 0), QColor(255, 255, 0), QColor(0, 255, 0),
        QColor(0, 255, 255), QColor(0, 0, 255), QColor(255, 0, 255), QColor(255, 255, 255),
        QColor(128, 128, 128), QColor(192, 192, 192)};
    if (i >= 0 && i < 10) {
        return base[i];
    }
    const int hue = (((i - 10) / 10) * 15) % 360;
    const int step = (i - 10) % 10;
    const int sat = (step % 2 == 0) ? 255 : 128;
    const int val = 255 - (step / 2) * 40;
    return QColor::fromHsv(hue, sat, val);
}

void paintSwatch(QTableWidgetItem* item, const QColor& c) {
    QPixmap pm(16, 12);
    pm.fill(c);
    item->setIcon(QIcon(pm));
    item->setText(c.name(QColor::HexRgb).toUpper());
    item->setData(Qt::UserRole, c);
}

QStringList builtInColorMapNames(bool isImport) {
    return isImport ? QStringList{QStringLiteral("Default"), QStringLiteral("One to One"), QStringLiteral("CAD Windows")}
                    : QStringList{QStringLiteral("Default"), QStringLiteral("CAD Windows")};
}

QString colorMapKey(bool isImport, const QString& name) {
    return QStringLiteral("ImportExportColorMaps/%1/%2").arg(isImport ? QStringLiteral("import") : QStringLiteral("export"), name);
}

QStringList tableColumnTexts(const QTableWidget* table, int column) {
    QStringList out;
    for (int r = 0; r < table->rowCount(); ++r) {
        out << (table->item(r, column) ? table->item(r, column)->text() : QString());
    }
    return out;
}

void resetColorTable(QTableWidget* table, bool isImport) {
    const QSignalBlocker blocker(table);
    for (int r = 0; r < 256; ++r) {
        if (isImport) {
            paintSwatch(table->item(r, 1), defaultAciColor(r));
            table->item(r, 3)->setText(QStringLiteral("0.0"));
        } else {
            table->item(r, 1)->setText(QString::number(r));
            table->item(r, 2)->setText(QStringLiteral("0.0"));
        }
    }
}

void applySavedColorMap(QTableWidget* table, bool isImport, const QString& name) {
    resetColorTable(table, isImport);
    QSettings s;
    const QStringList saved = s.value(colorMapKey(isImport, name)).toStringList();
    if (saved.size() != 256) {
        return;
    }
    for (int r = 0; r < 256; ++r) {
        if (isImport) {
            const QColor c(saved.at(r));
            if (c.isValid()) paintSwatch(table->item(r, 1), c);
        } else {
            table->item(r, 1)->setText(saved.at(r));
        }
    }
}

}  // namespace

ImportExportSettingsDialog::ImportExportSettingsDialog(
    const irrigation::core::ImportExportSettings& settings,
    QWidget* parent)
    : QDialog(parent), baseSettings_(settings) {
    setObjectName(QStringLiteral("importExportSettingsDialog"));
    setWindowTitle(tr("Import / Export Settings"));
    resize(760, 560);

    auto* mainLayout = new QVBoxLayout(this);
    tabs_ = new QTabWidget(this);
    tabs_->setObjectName(QStringLiteral("importExportTabs"));
    tabs_->addTab(buildDwgSettingsTab(), tr("DWG Settings"));
    tabs_->addTab(buildFontMapTab(true), tr("DWG Font Import"));
    tabs_->addTab(buildFontMapTab(false), tr("DWG Font Export"));
    tabs_->addTab(buildColorTab(true), tr("Color Import"));
    tabs_->addTab(buildColorTab(false), tr("Color Export"));
    mainLayout->addWidget(tabs_);

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    mainLayout->addWidget(buttons);

    connect(geographicLatLonCheck_, &QCheckBox::toggled,
            this, &ImportExportSettingsDialog::onGeographicToggled);

    // Keep the DWG tab's Base Import Unit and the GIS source-unit combo in sync.
    connect(importUnitGroup_, &QButtonGroup::idToggled, this, [this](int id, bool on) {
        if (!on) return;
        const int i = sourceUnitCombo_->findData(id);
        if (i >= 0) sourceUnitCombo_->setCurrentIndex(i);
    });
    connect(sourceUnitCombo_, &QComboBox::currentIndexChanged, this, [this](int) {
        if (auto* b = importUnitGroup_->button(sourceUnitCombo_->currentData().toInt())) b->setChecked(true);
    });

    setSettings(settings);
}

QWidget* ImportExportSettingsDialog::buildDwgSettingsTab() {
    using irrigation::core::LengthUnit;
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("importExportDwgTab"));
    auto* outer = new QVBoxLayout(page);
    auto* columns = new QHBoxLayout();

    auto makeUnitGroup = [this](QWidget* parent, QButtonGroup*& group, const QString& prefix) {
        group = new QButtonGroup(this);
        auto* row = new QHBoxLayout();
        struct U { LengthUnit u; const char* label; const char* name; };
        const U units[] = {{LengthUnit::Inch, "Inch", "Inch"}, {LengthUnit::Foot, "Feet", "Feet"},
                           {LengthUnit::Millimeter, "Millimeter", "Millimeter"},
                           {LengthUnit::Centimeter, "Centimeter", "Centimeter"}, {LengthUnit::Meter, "Meter", "Meter"}};
        for (const auto& u : units) {
            auto* rb = new QRadioButton(tr(u.label), parent);
            rb->setObjectName(prefix + QString::fromLatin1(u.name));
            group->addButton(rb, static_cast<int>(u.u));
            row->addWidget(rb);
        }
        return row;
    };

    auto* importBox = new QGroupBox(tr("Import Settings"), page);
    auto* importForm = new QFormLayout(importBox);
    importForm->addRow(tr("Base Import Unit:"), makeUnitGroup(importBox, importUnitGroup_, QStringLiteral("importUnit")));
    {
        xrefGroup_ = new QButtonGroup(this);
        auto* row = new QHBoxLayout();
        auto* keep = new QRadioButton(tr("Keep as DWG"), importBox);
        keep->setObjectName(QStringLiteral("xrefKeepDwgRadio"));
        auto* conv = new QRadioButton(tr("Convert to native CAD"), importBox);
        conv->setObjectName(QStringLiteral("xrefConvertRadio"));
        xrefGroup_->addButton(keep, 0);
        xrefGroup_->addButton(conv, 1);
        row->addWidget(keep);
        row->addWidget(conv);
        importForm->addRow(tr("XRef conversion:"), row);
    }
    {
        symbolGroup_ = new QButtonGroup(this);
        auto* row = new QHBoxLayout();
        auto* placement = new QRadioButton(tr("Scale Placement"), importBox);
        placement->setObjectName(QStringLiteral("symbolScalePlacementRadio"));
        auto* symbol = new QRadioButton(tr("Scale Symbol"), importBox);
        symbol->setObjectName(QStringLiteral("symbolScaleSymbolRadio"));
        symbolGroup_->addButton(placement, 1);
        symbolGroup_->addButton(symbol, 0);
        row->addWidget(placement);
        row->addWidget(symbol);
        importForm->addRow(tr("Symbol Conversion:"), row);
    }
    importIgnoreFontCheck_ = new QCheckBox(tr("Ignore font map (keep CAD font names)"), importBox);
    importIgnoreFontCheck_->setObjectName(QStringLiteral("importIgnoreFontMapCheck"));
    importForm->addRow(QString(), importIgnoreFontCheck_);
    importFontCombo_ = new QFontComboBox(importBox);
    importFontCombo_->setObjectName(QStringLiteral("importDefaultFontCombo"));
    importForm->addRow(tr("Default Import Font:"), importFontCombo_);
    importPaperSpaceCheck_ = new QCheckBox(tr("Import DWG Layout/Paper Space"), importBox);
    importPaperSpaceCheck_->setObjectName(QStringLiteral("importPaperSpaceCheck"));
    importForm->addRow(QString(), importPaperSpaceCheck_);
    columns->addWidget(importBox);

    auto* exportBox = new QGroupBox(tr("Export Settings"), page);
    auto* exportForm = new QFormLayout(exportBox);
    exportForm->addRow(tr("Base Export Unit:"), makeUnitGroup(exportBox, exportUnitGroup_, QStringLiteral("exportUnit")));
    exportVersionCombo_ = new QComboBox(exportBox);
    exportVersionCombo_->setObjectName(QStringLiteral("exportCadVersionCombo"));
    exportVersionCombo_->addItems({QStringLiteral("R12"), QStringLiteral("R13"), QStringLiteral("R14"),
                                   QStringLiteral("R2000/2002"), QStringLiteral("R2004/2006"),
                                   QStringLiteral("R2007/2009"), QStringLiteral("R2010/2012")});
    exportForm->addRow(tr("Export to CAD version:"), exportVersionCombo_);
    exportIgnoreFontCheck_ = new QCheckBox(tr("Ignore font map"), exportBox);
    exportIgnoreFontCheck_->setObjectName(QStringLiteral("exportIgnoreFontMapCheck"));
    exportForm->addRow(QString(), exportIgnoreFontCheck_);
    exportFontCombo_ = new QFontComboBox(exportBox);
    exportFontCombo_->setObjectName(QStringLiteral("exportDefaultFontCombo"));
    exportForm->addRow(tr("Default Export Font:"), exportFontCombo_);
    columns->addWidget(exportBox);
    outer->addLayout(columns);

    // Vector / GIS (non-DWG) import options: retained from REQ-PERS-006 so that
    // contour, projection and attribute mapping stay configurable.
    auto* gisBox = new QGroupBox(tr("Vector / GIS Import (non-DWG)"), page);
    auto* form = new QFormLayout(gisBox);
    sourceUnitCombo_ = new QComboBox(gisBox);
    sourceUnitCombo_->setObjectName(QStringLiteral("sourceUnitCombo"));
    sourceUnitCombo_->addItem(tr("Meters (m)"), static_cast<int>(LengthUnit::Meter));
    sourceUnitCombo_->addItem(tr("Millimeters (mm)"), static_cast<int>(LengthUnit::Millimeter));
    sourceUnitCombo_->addItem(tr("Centimeters (cm)"), static_cast<int>(LengthUnit::Centimeter));
    sourceUnitCombo_->addItem(tr("Feet (ft)"), static_cast<int>(LengthUnit::Foot));
    sourceUnitCombo_->addItem(tr("Inches (in)"), static_cast<int>(LengthUnit::Inch));
    form->addRow(tr("Source CAD/GIS Unit:"), sourceUnitCombo_);

    importAsContoursCheck_ = new QCheckBox(tr("Import entities as contour lines"), gisBox);
    importAsContoursCheck_->setObjectName(QStringLiteral("importAsContoursCheck"));
    form->addRow(QString(), importAsContoursCheck_);

    auto* utmRow = new QHBoxLayout();
    geographicLatLonCheck_ = new QCheckBox(tr("Geographic Lat/Lon (UTM WGS84)"), gisBox);
    geographicLatLonCheck_->setObjectName(QStringLiteral("geographicLatLonCheck"));
    utmZoneSpin_ = new QSpinBox(gisBox);
    utmZoneSpin_->setObjectName(QStringLiteral("utmZoneSpin"));
    utmZoneSpin_->setRange(0, 60);
    utmZoneSpin_->setSpecialValueText(tr("Auto"));
    utmZoneSpin_->setPrefix(tr("Zone "));
    utmRow->addWidget(geographicLatLonCheck_);
    utmRow->addWidget(utmZoneSpin_);
    form->addRow(QString(), utmRow);

    defaultLayerEdit_ = new QLineEdit(gisBox);
    defaultLayerEdit_->setObjectName(QStringLiteral("defaultLayerEdit"));
    form->addRow(tr("Default Layer:"), defaultLayerEdit_);
    elevFieldEdit_ = new QLineEdit(gisBox);
    elevFieldEdit_->setObjectName(QStringLiteral("elevFieldEdit"));
    form->addRow(tr("Elevation Attribute Field:"), elevFieldEdit_);
    layerFieldEdit_ = new QLineEdit(gisBox);
    layerFieldEdit_->setObjectName(QStringLiteral("layerFieldEdit"));
    form->addRow(tr("Layer Attribute Field:"), layerFieldEdit_);
    labelFieldEdit_ = new QLineEdit(gisBox);
    labelFieldEdit_->setObjectName(QStringLiteral("labelFieldEdit"));
    form->addRow(tr("Label Attribute Field:"), labelFieldEdit_);
    csvGroupedByIdCheck_ = new QCheckBox(tr("CSV contours grouped by ID (ID,X,Y[,Z])"), gisBox);
    csvGroupedByIdCheck_->setObjectName(QStringLiteral("csvGroupedByIdCheck"));
    form->addRow(QString(), csvGroupedByIdCheck_);
    outer->addWidget(gisBox);
    outer->addStretch();
    return page;
}

QWidget* ImportExportSettingsDialog::buildFontMapTab(bool isImport) {
    auto* page = new QWidget(this);
    page->setObjectName(isImport ? QStringLiteral("importExportFontImportTab")
                                 : QStringLiteral("importExportFontExportTab"));
    auto* outer = new QVBoxLayout(page);
    auto* group = new QGroupBox(isImport ? tr("Import CAD Font Mapping") : tr("Export CAD Font Mapping"), page);
    auto* row = new QHBoxLayout(group);

    const QStringList cadFonts{QStringLiteral("TXT"), QStringLiteral("SIMPLEX"), QStringLiteral("ROMANS"),
                               QStringLiteral("ROMAND"), QStringLiteral("ISOCP"), QStringLiteral("STANDARD"),
                               QStringLiteral("MONOTXT")};
    const QStringList appFonts = QFontDatabase::families();

    auto* leftCol = new QVBoxLayout();
    leftCol->addWidget(new QLabel(isImport ? tr("Source CAD fonts") : tr("Application fonts"), group));
    auto* leftList = new QListWidget(group);
    leftList->setObjectName(isImport ? QStringLiteral("fontImportSourceList") : QStringLiteral("fontExportSourceList"));
    leftList->addItems(isImport ? cadFonts : appFonts);
    leftCol->addWidget(leftList);

    auto* midCol = new QVBoxLayout();
    midCol->addWidget(new QLabel(isImport ? tr("Application fonts") : tr("Target CAD fonts"), group));
    auto* midList = new QListWidget(group);
    midList->setObjectName(isImport ? QStringLiteral("fontImportTargetList") : QStringLiteral("fontExportTargetList"));
    midList->addItems(isImport ? appFonts : cadFonts);
    midCol->addWidget(midList);

    // Custom font controls sit below the list that holds CAD font names.
    auto* customRow = new QHBoxLayout();
    auto* customEdit = new QLineEdit(group);
    customEdit->setObjectName(isImport ? QStringLiteral("fontImportCustomEdit") : QStringLiteral("fontExportCustomEdit"));
    customEdit->setPlaceholderText(tr("CAD font name"));
    auto* removeBtn = new QPushButton(tr("Remove"), group);
    removeBtn->setObjectName(isImport ? QStringLiteral("fontImportRemoveButton") : QStringLiteral("fontExportRemoveButton"));
    auto* addBtn = new QPushButton(tr("Add"), group);
    addBtn->setObjectName(isImport ? QStringLiteral("fontImportAddButton") : QStringLiteral("fontExportAddButton"));
    customRow->addWidget(customEdit, 1);
    customRow->addWidget(removeBtn);
    customRow->addWidget(addBtn);
    (isImport ? leftCol : midCol)->addLayout(customRow);

    auto* cadList = isImport ? leftList : midList;
    connect(addBtn, &QPushButton::clicked, group, [cadList, customEdit]() {
        const QString name = customEdit->text().trimmed();
        if (name.isEmpty() || !cadList->findItems(name, Qt::MatchExactly).isEmpty()) {
            return;
        }
        cadList->addItem(name);
        customEdit->clear();
    });
    connect(removeBtn, &QPushButton::clicked, group, [cadList, customEdit]() {
        QString name = customEdit->text().trimmed();
        if (name.isEmpty() && cadList->currentItem()) {
            name = cadList->currentItem()->text();
        }
        for (auto* it : cadList->findItems(name, Qt::MatchExactly)) {
            delete cadList->takeItem(cadList->row(it));
        }
    });

    auto* btnCol = new QVBoxLayout();
    btnCol->addStretch();
    auto* mapBtn = new QPushButton(QStringLiteral("-->"), group);
    mapBtn->setObjectName(isImport ? QStringLiteral("fontImportMapButton") : QStringLiteral("fontExportMapButton"));
    auto* unmapBtn = new QPushButton(QStringLiteral("<--"), group);
    unmapBtn->setObjectName(isImport ? QStringLiteral("fontImportUnmapButton") : QStringLiteral("fontExportUnmapButton"));
    btnCol->addWidget(mapBtn);
    btnCol->addWidget(unmapBtn);
    btnCol->addStretch();

    auto* rightCol = new QVBoxLayout();
    rightCol->addWidget(new QLabel(tr("Map:"), group));
    auto* mapList = new QListWidget(group);
    mapList->setObjectName(isImport ? QStringLiteral("fontImportMapList") : QStringLiteral("fontExportMapList"));
    rightCol->addWidget(mapList);
    (isImport ? importMapList_ : exportMapList_) = mapList;

    connect(mapBtn, &QPushButton::clicked, group, [leftList, midList, mapList]() {
        if (!leftList->currentItem() || !midList->currentItem()) {
            return;
        }
        const QString a = leftList->currentItem()->text();
        const QString b = midList->currentItem()->text();
        // 1-to-1 source constraint: replace any existing mapping for the same source font.
        for (int i = mapList->count() - 1; i >= 0; --i) {
            if (mapList->item(i)->data(Qt::UserRole).toStringList().value(0) == a) {
                delete mapList->takeItem(i);
            }
        }
        auto* it = new QListWidgetItem(a + QStringLiteral("-->") + b);
        it->setData(Qt::UserRole, QStringList{a, b});
        mapList->addItem(it);
    });
    connect(unmapBtn, &QPushButton::clicked, group, [mapList]() {
        if (mapList->currentItem()) {
            delete mapList->takeItem(mapList->currentRow());
        }
    });

    row->addLayout(leftCol, 2);
    row->addLayout(midCol, 2);
    row->addLayout(btnCol);
    row->addLayout(rightCol, 2);
    outer->addWidget(group);
    return page;
}

QWidget* ImportExportSettingsDialog::buildColorTab(bool isImport) {
    auto* page = new QWidget(this);
    page->setObjectName(isImport ? QStringLiteral("importExportColorImportTab")
                                 : QStringLiteral("importExportColorExportTab"));
    auto* outer = new QVBoxLayout(page);

    auto* topRow = new QHBoxLayout();
    auto* defRadio = new QRadioButton(tr("Use Default Mapping"), page);
    auto* customRadio = new QRadioButton(tr("Use Custom Map"), page);
    auto* mapCombo = new QComboBox(page);
    mapCombo->addItems(builtInColorMapNames(isImport));
    {
        QSettings s;
        s.beginGroup(QStringLiteral("ImportExportColorMapNames"));
        for (const QString& n : s.value(isImport ? QStringLiteral("import") : QStringLiteral("export")).toStringList()) {
            if (mapCombo->findText(n) < 0) mapCombo->addItem(n);
        }
    }
    topRow->addWidget(defRadio);
    topRow->addWidget(customRadio);
    topRow->addWidget(new QLabel(tr("Map:"), page));
    topRow->addWidget(mapCombo, 1);
    outer->addLayout(topRow);

    auto* optionsBox = new QGroupBox(tr("Map Options"), page);
    auto* optLayout = new QVBoxLayout(optionsBox);
    auto* table = new QTableWidget(256, isImport ? 4 : 3, optionsBox);
    if (isImport) {
        table->setHorizontalHeaderLabels({tr("DWG Color"), tr("App Color"), tr("Edit Color"), tr("Linewidth")});
    } else {
        table->setHorizontalHeaderLabels({tr("App Color"), tr("DWG Color"), tr("App Linewidth")});
    }
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    for (int r = 0; r < 256; ++r) {
        auto* idx = new QTableWidgetItem(QString::number(r));
        idx->setFlags(idx->flags() & ~Qt::ItemIsEditable);
        if (isImport) {
            table->setItem(r, 0, idx);
            auto* app = new QTableWidgetItem();
            app->setFlags(app->flags() & ~Qt::ItemIsEditable);
            table->setItem(r, 1, app);
            auto* edit = new QPushButton(tr("Edit..."), table);
            connect(edit, &QPushButton::clicked, table, [table, r]() {
                const QColor cur = table->item(r, 1)->data(Qt::UserRole).value<QColor>();
                const QColor c = QColorDialog::getColor(cur, table, QObject::tr("Select App Color"));
                if (c.isValid()) paintSwatch(table->item(r, 1), c);
            });
            table->setCellWidget(r, 2, edit);
            table->setItem(r, 3, new QTableWidgetItem(QStringLiteral("0.0")));
        } else {
            // App colour bar column mirrors the index; DWG colour column is editable.
            auto* bar = new QTableWidgetItem(QString::number(r));
            bar->setFlags(bar->flags() & ~Qt::ItemIsEditable);
            QPixmap pm(40, 10);
            pm.fill(defaultAciColor(r));
            bar->setIcon(QIcon(pm));
            table->setItem(r, 0, bar);
            table->setItem(r, 1, new QTableWidgetItem(QString::number(r)));
            table->setItem(r, 2, new QTableWidgetItem(QStringLiteral("0.0")));
        }
    }
    resetColorTable(table, isImport);
    optLayout->addWidget(table);

    if (isImport) {
        importLinewidthCheck_ = new QCheckBox(tr("Use linewidth mapping"), optionsBox);
        importLinewidthCheck_->setObjectName(QStringLiteral("importLinewidthMappingCheck"));
        auto* singleRow = new QHBoxLayout();
        importSingleColorCheck_ = new QCheckBox(tr("Import DWG to a single color:"), optionsBox);
        importSingleColorCheck_->setObjectName(QStringLiteral("importSingleColorCheck"));
        importSingleColorSpin_ = new QSpinBox(optionsBox);
        importSingleColorSpin_->setObjectName(QStringLiteral("importSingleColorSpin"));
        importSingleColorSpin_->setRange(0, 255);
        auto* swatch = new QLabel(optionsBox);
        swatch->setFixedSize(24, 14);
        auto updateSwatch = [swatch](int v) {
            QPixmap pm(24, 14);
            pm.fill(defaultAciColor(v));
            swatch->setPixmap(pm);
        };
        connect(importSingleColorSpin_, &QSpinBox::valueChanged, swatch, updateSwatch);
        updateSwatch(0);
        importSingleColorSpin_->setEnabled(false);
        connect(importSingleColorCheck_, &QCheckBox::toggled, importSingleColorSpin_, &QWidget::setEnabled);
        singleRow->addWidget(importSingleColorCheck_);
        singleRow->addWidget(importSingleColorSpin_);
        singleRow->addWidget(swatch);
        singleRow->addStretch();
        optLayout->addWidget(importLinewidthCheck_);
        optLayout->addLayout(singleRow);
    } else {
        exportColorOnlyRadio_ = new QRadioButton(tr("Use color to color conversion only"), optionsBox);
        exportColorOnlyRadio_->setObjectName(QStringLiteral("exportColorOnlyRadio"));
        exportLinewidthOnlyRadio_ = new QRadioButton(tr("Use linewidth to color conversion only"), optionsBox);
        exportLinewidthOnlyRadio_->setObjectName(QStringLiteral("exportLinewidthOnlyRadio"));
        exportColorOnlyRadio_->setChecked(true);
        optLayout->addWidget(exportColorOnlyRadio_);
        optLayout->addWidget(exportLinewidthOnlyRadio_);
    }
    outer->addWidget(optionsBox, 1);

    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();
    auto* deleteMap = new QPushButton(tr("Delete Map"), page);
    deleteMap->setObjectName(isImport ? QStringLiteral("colorImportDeleteMapButton") : QStringLiteral("colorExportDeleteMapButton"));
    auto* saveMap = new QPushButton(tr("Save Map"), page);
    saveMap->setObjectName(isImport ? QStringLiteral("colorImportSaveMapButton") : QStringLiteral("colorExportSaveMapButton"));
    auto* newMap = new QPushButton(tr("New Map"), page);
    newMap->setObjectName(isImport ? QStringLiteral("colorImportNewMapButton") : QStringLiteral("colorExportNewMapButton"));
    auto* reset = new QPushButton(tr("Reset"), page);
    reset->setObjectName(isImport ? QStringLiteral("colorImportResetButton") : QStringLiteral("colorExportResetButton"));
    for (auto* b : {deleteMap, saveMap, newMap, reset}) btnRow->addWidget(b);
    outer->addLayout(btnRow);

    // Behaviour: grid is editable only for custom maps.
    auto updateEnabled = [optionsBox, mapCombo, customRadio, deleteMap, saveMap, newMap, reset]() {
        const bool custom = customRadio->isChecked();
        optionsBox->setEnabled(custom);
        mapCombo->setEnabled(custom);
        deleteMap->setEnabled(custom);
        saveMap->setEnabled(custom);
        newMap->setEnabled(custom);
        reset->setEnabled(custom);
    };
    connect(customRadio, &QRadioButton::toggled, page, updateEnabled);
    defRadio->setChecked(true);
    updateEnabled();

    connect(mapCombo, &QComboBox::currentTextChanged, page, [table, isImport](const QString& name) {
        applySavedColorMap(table, isImport, name);
    });
    connect(reset, &QPushButton::clicked, page, [table, isImport]() { resetColorTable(table, isImport); });
    connect(saveMap, &QPushButton::clicked, page, [table, mapCombo, isImport]() {
        QSettings s;
        s.setValue(colorMapKey(isImport, mapCombo->currentText()), tableColumnTexts(table, 1));
    });
    connect(newMap, &QPushButton::clicked, page, [this, table, mapCombo, isImport]() {
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("New Map"), tr("Map name:"), QLineEdit::Normal, QString(), &ok).trimmed();
        if (!ok || name.isEmpty() || mapCombo->findText(name) >= 0) {
            return;
        }
        mapCombo->addItem(name);
        mapCombo->setCurrentText(name);
        resetColorTable(table, isImport);
        QSettings s;
        QStringList names = s.value(QStringLiteral("ImportExportColorMapNames/") + (isImport ? QStringLiteral("import") : QStringLiteral("export"))).toStringList();
        names << name;
        s.setValue(QStringLiteral("ImportExportColorMapNames/") + (isImport ? QStringLiteral("import") : QStringLiteral("export")), names);
        s.setValue(colorMapKey(isImport, name), tableColumnTexts(table, 1));
    });
    connect(deleteMap, &QPushButton::clicked, page, [table, mapCombo, isImport]() {
        const QString name = mapCombo->currentText();
        if (builtInColorMapNames(isImport).contains(name)) {
            return;  // built-in maps cannot be deleted
        }
        QSettings s;
        s.remove(colorMapKey(isImport, name));
        const QString key = QStringLiteral("ImportExportColorMapNames/") + (isImport ? QStringLiteral("import") : QStringLiteral("export"));
        QStringList names = s.value(key).toStringList();
        names.removeAll(name);
        s.setValue(key, names);
        mapCombo->removeItem(mapCombo->currentIndex());
        applySavedColorMap(table, isImport, mapCombo->currentText());
    });

    if (isImport) {
        importColorDefaultRadio_ = defRadio;
        importColorCustomRadio_ = customRadio;
        importColorMapCombo_ = mapCombo;
        importColorTable_ = table;
        defRadio->setObjectName(QStringLiteral("colorImportDefaultRadio"));
        customRadio->setObjectName(QStringLiteral("colorImportCustomRadio"));
        mapCombo->setObjectName(QStringLiteral("colorImportMapCombo"));
        table->setObjectName(QStringLiteral("colorImportTable"));
    } else {
        exportColorDefaultRadio_ = defRadio;
        exportColorCustomRadio_ = customRadio;
        exportColorMapCombo_ = mapCombo;
        exportColorTable_ = table;
        defRadio->setObjectName(QStringLiteral("colorExportDefaultRadio"));
        customRadio->setObjectName(QStringLiteral("colorExportCustomRadio"));
        mapCombo->setObjectName(QStringLiteral("colorExportMapCombo"));
        table->setObjectName(QStringLiteral("colorExportTable"));
    }
    return page;
}

void ImportExportSettingsDialog::setSettings(
    const irrigation::core::ImportExportSettings& settings) {
    baseSettings_ = settings;
    const int unitIdx = sourceUnitCombo_->findData(static_cast<int>(settings.sourceUnit));
    sourceUnitCombo_->setCurrentIndex(unitIdx >= 0 ? unitIdx : 0);
    importAsContoursCheck_->setChecked(settings.importAsContours);
    geographicLatLonCheck_->setChecked(settings.isGeographicLatLon);
    utmZoneSpin_->setValue(settings.forcedUtmZone);
    utmZoneSpin_->setEnabled(settings.isGeographicLatLon);
    defaultLayerEdit_->setText(QString::fromStdString(settings.defaultLayer));
    elevFieldEdit_->setText(QString::fromStdString(settings.elevationAttributeField));
    layerFieldEdit_->setText(QString::fromStdString(settings.layerAttributeField));
    labelFieldEdit_->setText(QString::fromStdString(settings.labelAttributeField));
    csvGroupedByIdCheck_->setChecked(settings.csvGroupedById);

    // DWG Settings tab: Base Import Unit mirrors sourceUnit.
    if (auto* b = importUnitGroup_->button(static_cast<int>(settings.sourceUnit))) b->setChecked(true);
    if (auto* b = exportUnitGroup_->button(static_cast<int>(settings.exportUnit))) b->setChecked(true);
    xrefGroup_->button(settings.xrefConvertToNative ? 1 : 0)->setChecked(true);
    symbolGroup_->button(settings.symbolScalePlacement ? 1 : 0)->setChecked(true);
    importIgnoreFontCheck_->setChecked(settings.importIgnoreFontMap);
    importFontCombo_->setCurrentFont(QFont(QString::fromStdString(settings.importDefaultFont)));
    importPaperSpaceCheck_->setChecked(settings.importPaperSpace);
    exportVersionCombo_->setCurrentIndex(std::clamp(settings.exportCadVersion, 0, exportVersionCombo_->count() - 1));
    exportIgnoreFontCheck_->setChecked(settings.exportIgnoreFontMap);
    exportFontCombo_->setCurrentFont(QFont(QString::fromStdString(settings.exportDefaultFont)));

    auto fillMap = [](QListWidget* list, const std::map<std::string, std::string>& m) {
        list->clear();
        for (const auto& [k, v] : m) {
            const QString a = QString::fromStdString(k);
            const QString b = QString::fromStdString(v);
            auto* it = new QListWidgetItem(a + QStringLiteral("-->") + b);
            it->setData(Qt::UserRole, QStringList{a, b});
            list->addItem(it);
        }
    };
    fillMap(importMapList_, settings.fontMap);
    fillMap(exportMapList_, settings.exportFontMap);

    // Color import.
    (settings.importColorCustom ? importColorCustomRadio_ : importColorDefaultRadio_)->setChecked(true);
    {
        const int i = importColorMapCombo_->findText(QString::fromStdString(settings.importColorMapName));
        if (i >= 0) importColorMapCombo_->setCurrentIndex(i);
    }
    resetColorTable(importColorTable_, true);
    for (const auto& [idx, c] : settings.colorMap) {
        if (idx >= 0 && idx < 256) {
            paintSwatch(importColorTable_->item(idx, 1), QColor(c.r, c.g, c.b, c.a));
        }
    }
    importLinewidthCheck_->setChecked(settings.importUseLinewidthMapping);
    importSingleColorCheck_->setChecked(settings.importSingleColor);
    importSingleColorSpin_->setValue(std::clamp(settings.importSingleColorIndex, 0, 255));

    // Color export.
    (settings.exportColorCustom ? exportColorCustomRadio_ : exportColorDefaultRadio_)->setChecked(true);
    {
        const int i = exportColorMapCombo_->findText(QString::fromStdString(settings.exportColorMapName));
        if (i >= 0) exportColorMapCombo_->setCurrentIndex(i);
    }
    (settings.exportLinewidthToColorOnly ? exportLinewidthOnlyRadio_ : exportColorOnlyRadio_)->setChecked(true);
}

irrigation::core::ImportExportSettings ImportExportSettingsDialog::settings() const {
    irrigation::core::ImportExportSettings out = baseSettings_;
    out.sourceUnit = static_cast<irrigation::core::LengthUnit>(sourceUnitCombo_->currentData().toInt());
    out.importAsContours = importAsContoursCheck_->isChecked();
    out.isGeographicLatLon = geographicLatLonCheck_->isChecked();
    out.forcedUtmZone = utmZoneSpin_->value();
    out.defaultLayer = defaultLayerEdit_->text().trimmed().toStdString();
    if (out.defaultLayer.empty()) {
        out.defaultLayer = "BACKGROUND";
    }
    out.elevationAttributeField = elevFieldEdit_->text().trimmed().toStdString();
    out.layerAttributeField = layerFieldEdit_->text().trimmed().toStdString();
    out.labelAttributeField = labelFieldEdit_->text().trimmed().toStdString();
    out.csvGroupedById = csvGroupedByIdCheck_->isChecked();

    out.exportUnit = static_cast<irrigation::core::LengthUnit>(
        exportUnitGroup_->checkedId() >= 0 ? exportUnitGroup_->checkedId() : static_cast<int>(baseSettings_.exportUnit));
    out.xrefConvertToNative = (xrefGroup_->checkedId() != 0);
    out.symbolScalePlacement = (symbolGroup_->checkedId() != 0);
    out.importIgnoreFontMap = importIgnoreFontCheck_->isChecked();
    out.importDefaultFont = importFontCombo_->currentFont().family().toStdString();
    out.importPaperSpace = importPaperSpaceCheck_->isChecked();
    out.exportCadVersion = exportVersionCombo_->currentIndex();
    out.exportIgnoreFontMap = exportIgnoreFontCheck_->isChecked();
    out.exportDefaultFont = exportFontCombo_->currentFont().family().toStdString();

    auto readMap = [](const QListWidget* list) {
        std::map<std::string, std::string> m;
        for (int i = 0; i < list->count(); ++i) {
            const QStringList pair = list->item(i)->data(Qt::UserRole).toStringList();
            if (pair.size() == 2) m[pair.at(0).toStdString()] = pair.at(1).toStdString();
        }
        return m;
    };
    out.fontMap = readMap(importMapList_);
    out.exportFontMap = readMap(exportMapList_);

    out.importColorCustom = importColorCustomRadio_->isChecked();
    out.importColorMapName = importColorMapCombo_->currentText().toStdString();
    out.colorMap.clear();
    // "Use Default Mapping" means no per-index overrides, whatever the (hidden) table holds.
    for (int r = 0; out.importColorCustom && r < importColorTable_->rowCount(); ++r) {
        const QColor c = importColorTable_->item(r, 1)->data(Qt::UserRole).value<QColor>();
        if (c.isValid() && c != defaultAciColor(r)) {
            out.colorMap[r] = irrigation::core::ColorRgba{
                static_cast<std::uint8_t>(c.red()), static_cast<std::uint8_t>(c.green()),
                static_cast<std::uint8_t>(c.blue()), static_cast<std::uint8_t>(c.alpha())};
        }
    }
    out.importUseLinewidthMapping = importLinewidthCheck_->isChecked();
    out.importSingleColor = importSingleColorCheck_->isChecked();
    out.importSingleColorIndex = importSingleColorSpin_->value();
    out.exportColorCustom = exportColorCustomRadio_->isChecked();
    out.exportColorMapName = exportColorMapCombo_->currentText().toStdString();
    out.exportLinewidthToColorOnly = exportLinewidthOnlyRadio_->isChecked();
    return out;
}

void ImportExportSettingsDialog::onGeographicToggled(bool checked) {
    utmZoneSpin_->setEnabled(checked);
}

// ============================================================================
// ScaleImageDialog
// ============================================================================

ScaleImageDialog::ScaleImageDialog(
    const irrigation::core::UnitSettings& units,
    const irrigation::core::Point2D& point1M,
    const irrigation::core::Point2D& point2M,
    QWidget* parent)
    : QDialog(parent), units_(units) {
    setObjectName(QStringLiteral("scaleImageDialog"));
    setWindowTitle(tr("Scale Raster Image by Two Points"));
    resize(420, 290);

    const QString unitSym = QString::fromStdString(
        irrigation::core::lengthUnitSymbol(units_.distance));
    const QString suffix = QStringLiteral(" %1").arg(unitSym);

    auto makeCoordSpin = [&](const QString& objName, double valueM) {
        auto* spin = new QDoubleSpinBox(this);
        spin->setObjectName(objName);
        spin->setRange(-1e7, 1e7);
        spin->setDecimals(3);
        spin->setSuffix(suffix);
        spin->setValue(irrigation::core::convertLength(
            valueM, irrigation::core::LengthUnit::Meter, units_.distance));
        return spin;
    };

    auto* mainLayout = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    auto* p1Row = new QHBoxLayout();
    p1XSpin_ = makeCoordSpin(QStringLiteral("p1XSpin"), point1M.x);
    p1YSpin_ = makeCoordSpin(QStringLiteral("p1YSpin"), point1M.y);
    p1Row->addWidget(new QLabel(tr("X:"), this));
    p1Row->addWidget(p1XSpin_);
    p1Row->addWidget(new QLabel(tr("Y:"), this));
    p1Row->addWidget(p1YSpin_);
    form->addRow(tr("Point 1:"), p1Row);

    auto* p2Row = new QHBoxLayout();
    p2XSpin_ = makeCoordSpin(QStringLiteral("p2XSpin"), point2M.x);
    p2YSpin_ = makeCoordSpin(QStringLiteral("p2YSpin"), point2M.y);
    p2Row->addWidget(new QLabel(tr("X:"), this));
    p2Row->addWidget(p2XSpin_);
    p2Row->addWidget(new QLabel(tr("Y:"), this));
    p2Row->addWidget(p2YSpin_);
    form->addRow(tr("Point 2:"), p2Row);

    const double initialDistM = std::hypot(point2M.x - point1M.x, point2M.y - point1M.y);
    targetDistanceSpin_ = new QDoubleSpinBox(this);
    targetDistanceSpin_->setObjectName(QStringLiteral("targetDistanceSpin"));
    targetDistanceSpin_->setRange(0.0, 1e7);
    targetDistanceSpin_->setDecimals(3);
    targetDistanceSpin_->setSuffix(suffix);
    targetDistanceSpin_->setValue(irrigation::core::convertLength(
        initialDistM > 1e-6 ? initialDistM : 10.0,
        irrigation::core::LengthUnit::Meter,
        units_.distance));
    form->addRow(tr("Target Distance:"), targetDistanceSpin_);

    mainLayout->addLayout(form);

    auto* previewGroup = new QGroupBox(tr("Scale Preview"), this);
    auto* previewForm = new QFormLayout(previewGroup);
    currentDistanceLabel_ = new QLabel(this);
    currentDistanceLabel_->setObjectName(QStringLiteral("currentDistanceLabel"));
    scaleFactorLabel_ = new QLabel(this);
    scaleFactorLabel_->setObjectName(QStringLiteral("scaleFactorLabel"));
    previewForm->addRow(tr("Current Distance:"), currentDistanceLabel_);
    previewForm->addRow(tr("Scale Factor:"), scaleFactorLabel_);
    mainLayout->addWidget(previewGroup);

    buttonBox_ = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttonBox_, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttonBox_, &QDialogButtonBox::rejected, this, &QDialog::reject);
    mainLayout->addWidget(buttonBox_);

    connect(p1XSpin_, &QDoubleSpinBox::valueChanged, this, &ScaleImageDialog::updatePreview);
    connect(p1YSpin_, &QDoubleSpinBox::valueChanged, this, &ScaleImageDialog::updatePreview);
    connect(p2XSpin_, &QDoubleSpinBox::valueChanged, this, &ScaleImageDialog::updatePreview);
    connect(p2YSpin_, &QDoubleSpinBox::valueChanged, this, &ScaleImageDialog::updatePreview);
    connect(targetDistanceSpin_, &QDoubleSpinBox::valueChanged,
            this, &ScaleImageDialog::updatePreview);

    updatePreview();
}

irrigation::core::Point2D ScaleImageDialog::point1() const {
    return irrigation::core::Point2D{
        irrigation::core::convertLength(
            p1XSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter),
        irrigation::core::convertLength(
            p1YSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter)};
}

irrigation::core::Point2D ScaleImageDialog::point2() const {
    return irrigation::core::Point2D{
        irrigation::core::convertLength(
            p2XSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter),
        irrigation::core::convertLength(
            p2YSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter)};
}

double ScaleImageDialog::targetDistanceM() const {
    return irrigation::core::convertLength(
        targetDistanceSpin_->value(), units_.distance, irrigation::core::LengthUnit::Meter);
}

double ScaleImageDialog::currentDistanceM() const {
    const auto p1 = point1();
    const auto p2 = point2();
    return std::hypot(p2.x - p1.x, p2.y - p1.y);
}

double ScaleImageDialog::scaleFactor() const {
    const double cur = currentDistanceM();
    if (cur <= 1e-9) {
        return 0.0;
    }
    return targetDistanceM() / cur;
}

void ScaleImageDialog::updatePreview() {
    const double curM = currentDistanceM();
    const double curDisplay = irrigation::core::convertLength(
        curM, irrigation::core::LengthUnit::Meter, units_.distance);
    const QString unitSym = QString::fromStdString(
        irrigation::core::lengthUnitSymbol(units_.distance));
    currentDistanceLabel_->setText(
        QStringLiteral("%1 %2").arg(formatNumber(curDisplay, 3)).arg(unitSym));

    const double tgtM = targetDistanceM();
    const bool valid = (curM > 1e-9 && tgtM > 1e-9);
    if (valid) {
        scaleFactorLabel_->setText(QStringLiteral("%1x").arg(formatNumber(tgtM / curM, 4)));
    } else {
        scaleFactorLabel_->setText(tr("Invalid (distance must be > 0)"));
    }
    if (auto* okBtn = buttonBox_->button(QDialogButtonBox::Ok)) {
        okBtn->setEnabled(valid);
    }
}

// ============================================================================
// RepairSummaryDialog
// ============================================================================

RepairSummaryDialog::RepairSummaryDialog(
    const irrigation::core::RepairReport& report,
    const irrigation::core::UnitSettings& units,
    QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("repairSummaryDialog"));
    setWindowTitle(tr("Project Repair Summary"));
    resize(720, 480);

    auto* mainLayout = new QVBoxLayout(this);

    auto* cardsGrid = new QGridLayout();
    cardsGrid->setSpacing(6);
    cardsGrid->addWidget(createSummaryCard(tr("Broken Links"), report.brokenLinksHealed, this), 0, 0);
    cardsGrid->addWidget(createSummaryCard(tr("Zero-Length Pipes"), report.zeroLengthPipesRemoved, this), 0, 1);
    cardsGrid->addWidget(createSummaryCard(tr("Duplicate Pipes"), report.duplicatePipesRemoved, this), 0, 2);
    cardsGrid->addWidget(createSummaryCard(tr("Orphan Junctions"), report.orphanJunctionsRemoved, this), 0, 3);
    cardsGrid->addWidget(createSummaryCard(tr("Drifted Endpoints"), report.driftedEndpointsHealed, this), 1, 0);
    cardsGrid->addWidget(createSummaryCard(tr("Layers Restored"), report.layersRestored, this), 1, 1);
    cardsGrid->addWidget(createSummaryCard(tr("Roles Reclassified"), report.pipeRolesReclassified, this), 1, 2);
    cardsGrid->addWidget(createSummaryCard(tr("Total Fixes"), report.totalFixes(), this), 1, 3);
    mainLayout->addLayout(cardsGrid);

    diagnosticsTable_ = new QTableWidget(this);
    diagnosticsTable_->setObjectName(QStringLiteral("repairDiagnosticsTable"));
    diagnosticsTable_->setColumnCount(4);
    diagnosticsTable_->setHorizontalHeaderLabels(
        {tr("Severity"), tr("Rule"), tr("Message"), tr("Location")});
    diagnosticsTable_->horizontalHeader()->setStretchLastSection(false);
    diagnosticsTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    diagnosticsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    diagnosticsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    diagnosticsTable_->setRowCount(static_cast<int>(report.diagnostics.size()));

    const QString unitSym = QString::fromStdString(
        irrigation::core::lengthUnitSymbol(units.distance));

    QStringList lines;
    lines << QStringLiteral("Project Repair Summary");
    lines << QStringLiteral("Broken Links Healed: %1").arg(report.brokenLinksHealed);
    lines << QStringLiteral("Zero-Length Pipes Removed: %1").arg(report.zeroLengthPipesRemoved);
    lines << QStringLiteral("Duplicate Pipes Removed: %1").arg(report.duplicatePipesRemoved);
    lines << QStringLiteral("Orphan Junctions Removed: %1").arg(report.orphanJunctionsRemoved);
    lines << QStringLiteral("Drifted Endpoints Healed: %1").arg(report.driftedEndpointsHealed);
    lines << QStringLiteral("Layers Restored: %1").arg(report.layersRestored);
    lines << QStringLiteral("Pipe Roles Reclassified: %1").arg(report.pipeRolesReclassified);
    lines << QStringLiteral("Total Fixes: %1").arg(report.totalFixes());

    if (!report.diagnostics.empty()) {
        lines << QStringLiteral("");
        lines << QStringLiteral("Diagnostics:");
    }

    for (std::size_t i = 0; i < report.diagnostics.size(); ++i) {
        const auto& d = report.diagnostics[i];
        const int row = static_cast<int>(i);
        const QString sev = severityText(d.severity);
        const QString rule = QString::fromStdString(d.ruleId);
        const QString msg = QString::fromStdString(d.message);
        QString locText;
        if (d.location.has_value()) {
            const double lx = irrigation::core::convertLength(
                d.location->x, irrigation::core::LengthUnit::Meter, units.distance);
            const double ly = irrigation::core::convertLength(
                d.location->y, irrigation::core::LengthUnit::Meter, units.distance);
            locText = QStringLiteral("(%1, %2) %3")
                          .arg(formatNumber(lx, 2))
                          .arg(formatNumber(ly, 2))
                          .arg(unitSym);
        }

        diagnosticsTable_->setItem(row, 0, new QTableWidgetItem(sev));
        diagnosticsTable_->setItem(row, 1, new QTableWidgetItem(rule));
        diagnosticsTable_->setItem(row, 2, new QTableWidgetItem(msg));
        diagnosticsTable_->setItem(row, 3, new QTableWidgetItem(locText));

        lines << QStringLiteral("[%1] %2: %3%4")
                     .arg(sev, rule, msg,
                          locText.isEmpty() ? QString() : QStringLiteral(" @ ") + locText);
    }

    summaryText_ = lines.join(QLatin1Char('\n'));
    mainLayout->addWidget(diagnosticsTable_, 1);

    auto* bottomRow = new QHBoxLayout();
    copyButton_ = new QPushButton(tr("Copy"), this);
    copyButton_->setObjectName(QStringLiteral("copyRepairSummaryButton"));
    connect(copyButton_, &QPushButton::clicked, this, &RepairSummaryDialog::onCopyClicked);
    bottomRow->addWidget(copyButton_);
    bottomRow->addStretch(1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    bottomRow->addWidget(buttons);
    mainLayout->addLayout(bottomRow);
}

QString RepairSummaryDialog::formattedSummaryText() const {
    return summaryText_;
}

void RepairSummaryDialog::onCopyClicked() {
    if (QClipboard* cb = QApplication::clipboard()) {
        cb->setText(summaryText_);
    }
}

// ============================================================================
// UserToolsDialog
// ============================================================================

UserToolsDialog::UserToolsDialog(
    const std::vector<irrigation::core::UserToolEntry>& tools,
    QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("userToolsDialog"));
    setWindowTitle(tr("Customize User Tools"));
    resize(740, 400);

    auto* mainLayout = new QVBoxLayout(this);

    toolsTable_ = new QTableWidget(this);
    toolsTable_->setObjectName(QStringLiteral("userToolsTable"));
    toolsTable_->setColumnCount(4);
    toolsTable_->setHorizontalHeaderLabels(
        {tr("Name"), tr("Executable"), tr("Arguments"), tr("Working Directory")});
    toolsTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    toolsTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    toolsTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Interactive);
    toolsTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Interactive);
    toolsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    toolsTable_->setSelectionMode(QAbstractItemView::SingleSelection);

    for (const auto& entry : tools) {
        appendRow(entry);
    }

    mainLayout->addWidget(toolsTable_, 1);

    auto* btnRow = new QHBoxLayout();
    addButton_ = new QPushButton(tr("Add"), this);
    addButton_->setObjectName(QStringLiteral("addUserToolButton"));
    deleteButton_ = new QPushButton(tr("Delete"), this);
    deleteButton_->setObjectName(QStringLiteral("deleteUserToolButton"));
    browseButton_ = new QPushButton(tr("Browse..."), this);
    browseButton_->setObjectName(QStringLiteral("browseUserToolButton"));

    connect(addButton_, &QPushButton::clicked, this, &UserToolsDialog::onAddClicked);
    connect(deleteButton_, &QPushButton::clicked, this, &UserToolsDialog::onDeleteClicked);
    connect(browseButton_, &QPushButton::clicked, this, &UserToolsDialog::onBrowseClicked);

    btnRow->addWidget(addButton_);
    btnRow->addWidget(deleteButton_);
    btnRow->addWidget(browseButton_);
    btnRow->addStretch(1);

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    btnRow->addWidget(buttons);

    mainLayout->addLayout(btnRow);
}

std::vector<irrigation::core::UserToolEntry> UserToolsDialog::tools() const {
    std::vector<irrigation::core::UserToolEntry> out;
    const int rows = toolsTable_->rowCount();
    out.reserve(static_cast<std::size_t>(rows));
    for (int r = 0; r < rows; ++r) {
        auto cellText = [&](int col) -> std::string {
            const QTableWidgetItem* it = toolsTable_->item(r, col);
            return it ? it->text().trimmed().toStdString() : std::string();
        };
        irrigation::core::UserToolEntry entry;
        entry.name = cellText(0);
        entry.executablePath = cellText(1);
        entry.arguments = cellText(2);
        entry.workingDirectory = cellText(3);
        if (!entry.name.empty() || !entry.executablePath.empty()) {
            out.push_back(std::move(entry));
        }
    }
    return out;
}

std::vector<irrigation::core::UserToolEntry> UserToolsDialog::loadSavedTools() {
    std::vector<irrigation::core::UserToolEntry> out;
    QSettings settings(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
    settings.beginGroup(QString::fromLatin1(kUserToolsSettingsGroup));
    const int count = settings.beginReadArray(QStringLiteral("entries"));
    out.reserve(static_cast<std::size_t>(count > 0 ? count : 0));
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        irrigation::core::UserToolEntry entry;
        entry.name = settings.value(QStringLiteral("name")).toString().toStdString();
        entry.executablePath = settings.value(QStringLiteral("executable")).toString().toStdString();
        entry.arguments = settings.value(QStringLiteral("arguments")).toString().toStdString();
        entry.workingDirectory = settings.value(QStringLiteral("workingDirectory")).toString().toStdString();
        if (!entry.name.empty() || !entry.executablePath.empty()) {
            out.push_back(std::move(entry));
        }
    }
    settings.endArray();
    settings.endGroup();
    return out;
}

void UserToolsDialog::saveTools(const std::vector<irrigation::core::UserToolEntry>& tools) {
    QSettings settings(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
    settings.beginGroup(QString::fromLatin1(kUserToolsSettingsGroup));
    settings.remove(QStringLiteral("entries"));
    settings.beginWriteArray(QStringLiteral("entries"), static_cast<int>(tools.size()));
    for (std::size_t i = 0; i < tools.size(); ++i) {
        settings.setArrayIndex(static_cast<int>(i));
        settings.setValue(QStringLiteral("name"), QString::fromStdString(tools[i].name));
        settings.setValue(QStringLiteral("executable"),
                          QString::fromStdString(tools[i].executablePath));
        settings.setValue(QStringLiteral("arguments"),
                          QString::fromStdString(tools[i].arguments));
        settings.setValue(QStringLiteral("workingDirectory"),
                          QString::fromStdString(tools[i].workingDirectory));
    }
    settings.endArray();
    settings.endGroup();
}

void UserToolsDialog::appendRow(const irrigation::core::UserToolEntry& entry) {
    const int row = toolsTable_->rowCount();
    toolsTable_->insertRow(row);
    toolsTable_->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(entry.name)));
    toolsTable_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(entry.executablePath)));
    toolsTable_->setItem(row, 2, new QTableWidgetItem(QString::fromStdString(entry.arguments)));
    toolsTable_->setItem(row, 3, new QTableWidgetItem(QString::fromStdString(entry.workingDirectory)));
}

void UserToolsDialog::onAddClicked() {
    irrigation::core::UserToolEntry blank;
    blank.name = "New Tool";
    appendRow(blank);
    const int row = toolsTable_->rowCount() - 1;
    toolsTable_->selectRow(row);
    if (auto* item = toolsTable_->item(row, 0)) {
        toolsTable_->editItem(item);
    }
}

void UserToolsDialog::onDeleteClicked() {
    const int row = toolsTable_->currentRow();
    if (row >= 0) {
        toolsTable_->removeRow(row);
    }
}

void UserToolsDialog::onBrowseClicked() {
    int row = toolsTable_->currentRow();
    if (row < 0) {
        if (toolsTable_->rowCount() == 0) {
            onAddClicked();
            row = 0;
        } else {
            row = 0;
            toolsTable_->selectRow(0);
        }
    }
    const QString exe = QFileDialog::getOpenFileName(
        this,
        tr("Select Executable"),
        QString(),
        tr("Executables (*.exe *.bat *.cmd);;All Files (*)"));
    if (exe.isEmpty()) {
        return;
    }
    if (auto* item = toolsTable_->item(row, 1)) {
        item->setText(exe);
    } else {
        toolsTable_->setItem(row, 1, new QTableWidgetItem(exe));
    }
}

}  // namespace irrigation::ui
