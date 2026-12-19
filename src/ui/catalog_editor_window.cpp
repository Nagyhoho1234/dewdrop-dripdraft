// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "catalog_editor_window.hpp"
#include "number_locale.hpp"
#include "path_utils.hpp"

#include <algorithm>
#include <functional>
#include <tuple>
#include <numeric>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include <QAbstractItemView>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QIntValidator>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMetaType>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QSize>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextEdit>
#include <QTextStream>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariant>

#include "curve_fit_dialog.hpp"
#include "curve_fit_panel.hpp"

namespace irrigation::ui {

namespace {

using irrigation::core::BasePriceType;
using irrigation::core::BulkPriceUpdateCriteria;
using irrigation::core::CatalogGroup;
using irrigation::core::CatalogItemBase;
using irrigation::core::CatalogSnapshot;
using irrigation::core::ConnectionGender;
using irrigation::core::ConnectionPort;
using irrigation::core::CurveFitKind;
using irrigation::core::CurveFitResult;
using irrigation::core::DataPoint;
using irrigation::core::ErrorCode;
using irrigation::core::FlowUnit;
using irrigation::core::LengthUnit;
using irrigation::core::OutletArcType;
using irrigation::core::PressureUnit;
using irrigation::core::PriceBasis;
using irrigation::core::Status;
using irrigation::core::UnitPreset;
using irrigation::core::UnitSettings;

constexpr int kDefaultStatusMessageMs = 5000;
constexpr double kMaxNumericValue = 1.0e9;

using Section = CatalogEditorWindow::Section;

struct SectionMeta {
    Section section;
    const char* label;
    const char* idPrefix;
};

constexpr std::array<SectionMeta, 20> kSections{{
    {Section::Pipes, "Pipes", "PIPE"},
    {Section::Tapes, "Tapes (Driplines)", "TAPE"},
    {Section::Valves, "Valves", "VLV"},
    {Section::OtherHydraulics, "Other Hydraulics", "HYD"},
    {Section::Pumps, "Pumps", "PMP"},
    {Section::Outlets, "Outlets", "OUT"},
    {Section::Nozzles, "Nozzles", "NOZ"},
    {Section::OutletConnectors, "Outlet Connectors", "OCN"},
    {Section::LateralTakeOffs, "Lateral Take-Offs", "LTO"},
    {Section::Couplers, "Couplers", "CPL"},
    {Section::Elbows, "Elbows", "ELB"},
    {Section::Tees, "Tees", "TEE"},
    {Section::Crosses, "Crosses", "CRS"},
    {Section::Wires, "Wires", "WIR"},
    {Section::Controllers, "Controllers", "CTL"},
    {Section::Lights, "Lights", "LGT"},
    {Section::OtherElectrics, "Other Electrics", "ELC"},
    {Section::Miscellaneous, "Miscellaneous", "MSC"},
    {Section::PipeFittingMatches, "Pipe Fitting Matching Table", "PFM"},
    {Section::SupplierMultipliers, "Supplier Code Multipliers", "SUP"},
}};

// Stack page indices matching createInspectorWidgets().
enum InspectorPage {
    PageEmpty = 0,
    PagePipes,
    PageTapes,
    PageValves,
    PageOtherHydraulics,
    PagePumps,
    PageOutlets,
    PageNozzles,
    PageOutletConnectors,
    PageLateralTakeOffs,
    PagePortSummary,
    PageElbows,
    PageWires,
    PageControllers,
    PageLights,
    PageOtherElectrics,
    PageMiscellaneous,
    PagePipeFittingMatch,
    PageSupplierMultiplier
};

QString catalogFileFilter() {
    const QString ext = QString::fromUtf8(irrigation::core::kCatalogFileExtension);
    return QStringLiteral("Irrigation Catalogs (*%1);;All Files (*)").arg(ext);
}

QString formatStatusMessage(const Status& status, const QString& fallback) {
    if (!status.message.empty()) {
        return QString::fromStdString(status.message);
    }
    return fallback;
}

QString sectionDisplayName(Section section) {
    for (const auto& meta : kSections) {
        if (meta.section == section) {
            return QString::fromLatin1(meta.label);
        }
    }
    return QStringLiteral("Unknown");
}

QString sectionIdPrefix(Section section) {
    for (const auto& meta : kSections) {
        if (meta.section == section) {
            return QString::fromLatin1(meta.idPrefix);
        }
    }
    return QStringLiteral("ITEM");
}

QString formatUnitPresetShort(UnitPreset preset) {
    return preset == UnitPreset::US ? QStringLiteral("US") : QStringLiteral("Metric");
}

QString genderLabel(ConnectionGender gender) {
    switch (gender) {
        case ConnectionGender::Male: return QStringLiteral("Male");
        case ConnectionGender::Female: return QStringLiteral("Female");
        case ConnectionGender::None: return QStringLiteral("None");
    }
    return QStringLiteral("None");
}

QString formatPortSummary(const QString& label, const ConnectionPort& port) {
    if (port.isEmpty()) {
        return QStringLiteral("%1: (empty)").arg(label);
    }
    return QStringLiteral("%1: code=%2  gender=%3  type=%4  nom=%5 mm")
        .arg(label,
             QString::fromStdString(port.matchingCode),
             genderLabel(port.gender),
             QString::fromStdString(port.connectionType),
             formatSignificant(port.nominalDiameterMm, 5));
}

QDoubleSpinBox* makeDoubleSpin(QWidget* parent,
                               double minVal = -kMaxNumericValue,
                               double maxVal = kMaxNumericValue,
                               int decimals = 4) {
    auto* spin = new QDoubleSpinBox(parent);
    spin->setRange(minVal, maxVal);
    spin->setDecimals(decimals);
    spin->setSingleStep(decimals >= 3 ? 0.1 : 1.0);
    return spin;
}

QSpinBox* makeIntSpin(QWidget* parent, int minVal = 0, int maxVal = 999999) {
    auto* spin = new QSpinBox(parent);
    spin->setRange(minVal, maxVal);
    return spin;
}

template <typename ItemT>
std::string generateUniqueId(const std::vector<ItemT>& items, const QString& prefix) {
    int counter = 1;
    while (counter < 1000000) {
        const std::string candidate =
            QStringLiteral("%1-%2").arg(prefix).arg(counter, 3, 10, QLatin1Char('0')).toStdString();
        const bool exists = std::any_of(items.begin(), items.end(),
                                        [&](const ItemT& it) { return it.base.id == candidate; });
        if (!exists) {
            return candidate;
        }
        ++counter;
    }
    return prefix.toStdString() + "-NEW";
}

template <typename ItemT>
bool baseMatchesFilter(const ItemT& item, const QString& filterLower) {
    if (filterLower.isEmpty()) {
        return true;
    }
    const auto& b = item.base;
    return QString::fromStdString(b.id).toLower().contains(filterLower) ||
           QString::fromStdString(b.description).toLower().contains(filterLower) ||
           QString::fromStdString(b.warehouseCode).toLower().contains(filterLower) ||
           QString::fromStdString(b.supplierCode).toLower().contains(filterLower) ||
           QString::fromStdString(b.usageCode).toLower().contains(filterLower);
}

void setTableRowForBase(QTableWidget* table,
                        int row,
                        std::size_t sourceIndex,
                        const CatalogItemBase& b) {
    auto* idItem = new QTableWidgetItem(QString::fromStdString(b.id));
    idItem->setData(Qt::UserRole, static_cast<qulonglong>(sourceIndex));
    table->setItem(row, 0, idItem);
    table->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(b.description)));
    table->setItem(row, 2, new QTableWidgetItem(QString::fromStdString(b.warehouseCode)));
    table->setItem(row, 3, new QTableWidgetItem(QString::fromStdString(b.supplierCode)));
    table->setItem(row, 4, new QTableWidgetItem(QString::fromStdString(b.usageCode)));
    table->setItem(row, 5, new QTableWidgetItem(formatNumber(b.wholesaleCost, 2)));
    table->setItem(row, 6, new QTableWidgetItem(formatNumber(b.retailPrice, 2)));
}

// ---- Default multi-column sort orders per component group ([Order] first, then group key) ----
using irrigation::core::PipeCatalogItem;
using irrigation::core::TapeCatalogItem;
using irrigation::core::ValveCatalogItem;
using irrigation::core::OtherHydraulicCatalogItem;
using irrigation::core::LateralTakeOffCatalogItem;
using irrigation::core::CouplerCatalogItem;
using irrigation::core::ElbowCatalogItem;
using irrigation::core::TeeCatalogItem;
using irrigation::core::CrossCatalogItem;
using irrigation::core::PumpCatalogItem;
using irrigation::core::OutletCatalogItem;
using irrigation::core::NozzleCatalogItem;
using irrigation::core::OutletConnectorCatalogItem;
using irrigation::core::WireCatalogItem;
using irrigation::core::ControllerCatalogItem;
using irrigation::core::LightCatalogItem;
using irrigation::core::OtherElectricCatalogItem;
using irrigation::core::MiscellaneousCatalogItem;

inline bool defaultSortLess(const PipeCatalogItem& a, const PipeCatalogItem& b) {
    return std::tie(a.pipeType, a.actualDiameterMm, a.base.wholesaleCost, a.base.description) <
           std::tie(b.pipeType, b.actualDiameterMm, b.base.wholesaleCost, b.base.description);
}
inline bool defaultSortLess(const TapeCatalogItem& a, const TapeCatalogItem& b) {
    return std::tie(a.pipeType, a.nominalDiameterMm, a.nominalSdrLphPer100m, a.base.description) <
           std::tie(b.pipeType, b.nominalDiameterMm, b.nominalSdrLphPer100m, b.base.description);
}
inline bool defaultSortLess(const ValveCatalogItem& a, const ValveCatalogItem& b) {
    return std::tie(a.inlet.nominalDiameterMm, a.outlet.nominalDiameterMm, a.inlet.matchingCode, a.base.description) <
           std::tie(b.inlet.nominalDiameterMm, b.outlet.nominalDiameterMm, b.inlet.matchingCode, b.base.description);
}
inline bool defaultSortLess(const OtherHydraulicCatalogItem& a, const OtherHydraulicCatalogItem& b) {
    return std::tie(a.fittingType, a.inlet.nominalDiameterMm, a.outlet.nominalDiameterMm, a.base.description) <
           std::tie(b.fittingType, b.inlet.nominalDiameterMm, b.outlet.nominalDiameterMm, b.base.description);
}
inline bool defaultSortLess(const LateralTakeOffCatalogItem& a, const LateralTakeOffCatalogItem& b) {
    return std::tie(a.majorPipeType, a.minSubmainDiameterMm, a.lateralDiameterMm, a.minorPort.matchingCode, a.base.wholesaleCost) <
           std::tie(b.majorPipeType, b.minSubmainDiameterMm, b.lateralDiameterMm, b.minorPort.matchingCode, b.base.wholesaleCost);
}
inline bool defaultSortLess(const CouplerCatalogItem& a, const CouplerCatalogItem& b) {
    return std::tie(a.majorPort.matchingCode, a.majorPort.nominalDiameterMm, a.minorPort.matchingCode, a.minorPort.nominalDiameterMm, a.base.wholesaleCost) <
           std::tie(b.majorPort.matchingCode, b.majorPort.nominalDiameterMm, b.minorPort.matchingCode, b.minorPort.nominalDiameterMm, b.base.wholesaleCost);
}
inline bool defaultSortLess(const ElbowCatalogItem& a, const ElbowCatalogItem& b) {
    return std::tie(a.majorPort.matchingCode, a.majorPort.nominalDiameterMm, a.minorPort.matchingCode, a.minorPort.nominalDiameterMm, a.bendAngleDeg, a.base.wholesaleCost) <
           std::tie(b.majorPort.matchingCode, b.majorPort.nominalDiameterMm, b.minorPort.matchingCode, b.minorPort.nominalDiameterMm, b.bendAngleDeg, b.base.wholesaleCost);
}
inline bool defaultSortLess(const TeeCatalogItem& a, const TeeCatalogItem& b) {
    return std::tie(a.majorPort.matchingCode, a.majorPort.nominalDiameterMm, a.minorPort.matchingCode, a.minorPort.nominalDiameterMm, a.base.wholesaleCost) <
           std::tie(b.majorPort.matchingCode, b.majorPort.nominalDiameterMm, b.minorPort.matchingCode, b.minorPort.nominalDiameterMm, b.base.wholesaleCost);
}
inline bool defaultSortLess(const CrossCatalogItem& a, const CrossCatalogItem& b) {
    return std::tie(a.majorPort.matchingCode, a.majorPort.nominalDiameterMm, a.minorPort.matchingCode, a.minorPort.nominalDiameterMm, a.base.wholesaleCost) <
           std::tie(b.majorPort.matchingCode, b.majorPort.nominalDiameterMm, b.minorPort.matchingCode, b.minorPort.nominalDiameterMm, b.base.wholesaleCost);
}
inline bool defaultSortLess(const PumpCatalogItem& a, const PumpCatalogItem& b) {
    return std::tie(a.inlet.nominalDiameterMm, a.outlet.nominalDiameterMm, a.base.description) <
           std::tie(b.inlet.nominalDiameterMm, b.outlet.nominalDiameterMm, b.base.description);
}
inline bool defaultSortLess(const OutletCatalogItem& a, const OutletCatalogItem& b) {
    return std::make_tuple(static_cast<int>(a.arcType), a.inlet.nominalDiameterMm, std::cref(a.base.description)) <
           std::make_tuple(static_cast<int>(b.arcType), b.inlet.nominalDiameterMm, std::cref(b.base.description));
}
inline bool defaultSortLess(const NozzleCatalogItem& a, const NozzleCatalogItem& b) {
    return std::tie(a.base.description, a.arcDeg, a.minPressureM) <
           std::tie(b.base.description, b.arcDeg, b.minPressureM);
}
inline bool defaultSortLess(const OutletConnectorCatalogItem& a, const OutletConnectorCatalogItem& b) {
    return std::tie(a.inlet.nominalDiameterMm, a.outlet.nominalDiameterMm, a.inlet.matchingCode, a.outlet.matchingCode, a.base.description) <
           std::tie(b.inlet.nominalDiameterMm, b.outlet.nominalDiameterMm, b.inlet.matchingCode, b.outlet.matchingCode, b.base.description);
}
inline bool defaultSortLess(const WireCatalogItem& a, const WireCatalogItem& b) {
    return std::tie(a.wireType, a.nominalSize, a.base.wholesaleCost, a.base.description) <
           std::tie(b.wireType, b.nominalSize, b.base.wholesaleCost, b.base.description);
}
inline bool defaultSortLess(const ControllerCatalogItem& a, const ControllerCatalogItem& b) {
    return std::tie(a.stationCount, a.base.description) < std::tie(b.stationCount, b.base.description);
}
inline bool defaultSortLess(const LightCatalogItem& a, const LightCatalogItem& b) {
    return std::tie(a.ratingW, a.nominalVoltageV, a.base.description) <
           std::tie(b.ratingW, b.nominalVoltageV, b.base.description);
}
inline bool defaultSortLess(const OtherElectricCatalogItem& a, const OtherElectricCatalogItem& b) {
    return std::tie(a.ratingW, a.voltageV, a.base.description) <
           std::tie(b.ratingW, b.voltageV, b.base.description);
}
inline bool defaultSortLess(const MiscellaneousCatalogItem& a, const MiscellaneousCatalogItem& b) {
    return std::tie(a.base.description, a.size1Mm, a.size2Mm) <
           std::tie(b.base.description, b.size1Mm, b.size2Mm);
}
template <typename ItemT>
void populateComponentTable(QTableWidget* table,
                            const std::vector<ItemT>& items,
                            const QString& filterLower) {
    table->setColumnCount(7);
    table->setHorizontalHeaderLabels({
        QStringLiteral("ID"),
        QStringLiteral("Description"),
        QStringLiteral("Warehouse"),
        QStringLiteral("Supplier"),
        QStringLiteral("Usage"),
        QStringLiteral("Wholesale"),
        QStringLiteral("Retail"),
    });
    table->setRowCount(0);

    std::vector<std::size_t> order(items.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t x, std::size_t y) {
        if (items[x].base.sortOrder != items[y].base.sortOrder) {
            return items[x].base.sortOrder < items[y].base.sortOrder;
        }
        return defaultSortLess(items[x], items[y]);
    });
    for (const std::size_t i : order) {
        if (!baseMatchesFilter(items[i], filterLower)) {
            continue;
        }
        const int row = table->rowCount();
        table->insertRow(row);
        setTableRowForBase(table, row, i, items[i].base);
    }
}

const CatalogItemBase* getBaseForSection(const CatalogSnapshot& cat,
                                         Section section,
                                         std::size_t idx) {
    switch (section) {
        case Section::Pipes:
            return idx < cat.pipes.size() ? &cat.pipes[idx].base : nullptr;
        case Section::Tapes:
            return idx < cat.tapes.size() ? &cat.tapes[idx].base : nullptr;
        case Section::Valves:
            return idx < cat.valves.size() ? &cat.valves[idx].base : nullptr;
        case Section::OtherHydraulics:
            return idx < cat.otherHydraulics.size() ? &cat.otherHydraulics[idx].base : nullptr;
        case Section::Pumps:
            return idx < cat.pumps.size() ? &cat.pumps[idx].base : nullptr;
        case Section::Outlets:
            return idx < cat.outlets.size() ? &cat.outlets[idx].base : nullptr;
        case Section::Nozzles:
            return idx < cat.nozzles.size() ? &cat.nozzles[idx].base : nullptr;
        case Section::OutletConnectors:
            return idx < cat.outletConnectors.size() ? &cat.outletConnectors[idx].base : nullptr;
        case Section::LateralTakeOffs:
            return idx < cat.lateralTakeOffs.size() ? &cat.lateralTakeOffs[idx].base : nullptr;
        case Section::Couplers:
            return idx < cat.couplers.size() ? &cat.couplers[idx].base : nullptr;
        case Section::Elbows:
            return idx < cat.elbows.size() ? &cat.elbows[idx].base : nullptr;
        case Section::Tees:
            return idx < cat.tees.size() ? &cat.tees[idx].base : nullptr;
        case Section::Crosses:
            return idx < cat.crosses.size() ? &cat.crosses[idx].base : nullptr;
        case Section::Wires:
            return idx < cat.wires.size() ? &cat.wires[idx].base : nullptr;
        case Section::Controllers:
            return idx < cat.controllers.size() ? &cat.controllers[idx].base : nullptr;
        case Section::Lights:
            return idx < cat.lights.size() ? &cat.lights[idx].base : nullptr;
        case Section::OtherElectrics:
            return idx < cat.otherElectrics.size() ? &cat.otherElectrics[idx].base : nullptr;
        case Section::Miscellaneous:
            return idx < cat.miscellaneous.size() ? &cat.miscellaneous[idx].base : nullptr;
        case Section::PipeFittingMatches:
        case Section::SupplierMultipliers:
            return nullptr;
    }
    return nullptr;
}

class BulkPriceUpdateDialog final : public QDialog {
public:
    explicit BulkPriceUpdateDialog(QWidget* parent = nullptr) : QDialog(parent) {
        setWindowTitle(tr("Bulk Price Update"));
        setObjectName(QStringLiteral("bulkPriceUpdateDialog"));
        resize(380, 220);

        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(16, 16, 16, 16);
        layout->setSpacing(12);

        auto* form = new QFormLayout();
        groupCombo_ = new QComboBox(this);
        groupCombo_->addItem(tr("All Component Groups"), QVariant(-1));
        for (int i = 0; i < 18; ++i) {
            const auto& meta = kSections[static_cast<std::size_t>(i)];
            groupCombo_->addItem(QString::fromLatin1(meta.label), QVariant(i));
        }

        supplierEdit_ = new QLineEdit(this);
        supplierEdit_->setMaxLength(4);
        supplierEdit_->setPlaceholderText(tr("Optional 4-char supplier code"));

        wholesaleSpin_ = makeDoubleSpin(this, 0.0, 100.0, 4);
        wholesaleSpin_->setValue(1.0);
        retailSpin_ = makeDoubleSpin(this, 0.0, 100.0, 4);
        retailSpin_->setValue(1.0);

        form->addRow(tr("Group:"), groupCombo_);
        form->addRow(tr("Supplier Code:"), supplierEdit_);
        form->addRow(tr("Wholesale Multiplier:"), wholesaleSpin_);
        form->addRow(tr("Retail Multiplier:"), retailSpin_);
        layout->addLayout(form);

        auto* buttons = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        if (auto* okBtn = buttons->button(QDialogButtonBox::Ok)) {
            okBtn->setText(tr("Apply"));
            okBtn->setProperty("primary", true);
        }
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttons);
    }

    [[nodiscard]] BulkPriceUpdateCriteria criteria() const {
        BulkPriceUpdateCriteria c;
        const int groupIdx = groupCombo_->currentData().toInt();
        if (groupIdx >= 0 && groupIdx < 18) {
            c.group = static_cast<CatalogGroup>(groupIdx);
        }
        const QString sup = supplierEdit_->text().trimmed();
        if (!sup.isEmpty()) {
            c.supplierCode = sup.toStdString();
        }
        c.wholesaleMultiplier = wholesaleSpin_->value();
        c.retailMultiplier = retailSpin_->value();
        return c;
    }

private:
    QComboBox* groupCombo_ = nullptr;
    QLineEdit* supplierEdit_ = nullptr;
    QDoubleSpinBox* wholesaleSpin_ = nullptr;
    QDoubleSpinBox* retailSpin_ = nullptr;
};

// ---------- Unit precision helpers ----------

void setConvertedSpinValue(QDoubleSpinBox* spin, double siValue, double displayValue) {
    QSignalBlocker blocker(spin);
    spin->setValue(displayValue);
    spin->setProperty("siValue", siValue);
    spin->setProperty("displayedValue", spin->value());
}

template <typename ConverterFn>
double readConvertedSpinValue(const QDoubleSpinBox* spin, ConverterFn&& toSi) {
    const QVariant siVar = spin->property("siValue");
    const QVariant dispVar = spin->property("displayedValue");
    if (siVar.isValid() && dispVar.isValid() &&
        std::abs(spin->value() - dispVar.toDouble()) <= 1e-12) {
        return siVar.toDouble();
    }
    return toSi(spin->value());
}

// ---------- Catalog group & assembly helpers ----------

bool isAllowedAssemblyMemberGroup(CatalogGroup group) {
    return group != CatalogGroup::Pipes &&
           group != CatalogGroup::Tapes &&
           group != CatalogGroup::Wires;
}

QString catalogGroupDisplayName(CatalogGroup group) {
    const int idx = static_cast<int>(group);
    if (idx >= 0 && idx < 18) {
        return QString::fromLatin1(kSections[static_cast<std::size_t>(idx)].label);
    }
    return QStringLiteral("Unknown");
}

bool sectionHasPorts(Section section) {
    switch (section) {
        case Section::Valves:
        case Section::OtherHydraulics:
        case Section::Pumps:
        case Section::Outlets:
        case Section::OutletConnectors:
        case Section::LateralTakeOffs:
        case Section::Couplers:
        case Section::Elbows:
        case Section::Tees:
        case Section::Crosses:
            return true;
        default:
            return false;
    }
}

template <typename Fn>
void forEachComponentGroupConst(const CatalogSnapshot& cat, Fn&& fn) {
    fn(CatalogGroup::Pipes, cat.pipes);
    fn(CatalogGroup::Tapes, cat.tapes);
    fn(CatalogGroup::Valves, cat.valves);
    fn(CatalogGroup::OtherHydraulics, cat.otherHydraulics);
    fn(CatalogGroup::Pumps, cat.pumps);
    fn(CatalogGroup::Outlets, cat.outlets);
    fn(CatalogGroup::Nozzles, cat.nozzles);
    fn(CatalogGroup::OutletConnectors, cat.outletConnectors);
    fn(CatalogGroup::LateralTakeOffs, cat.lateralTakeOffs);
    fn(CatalogGroup::Couplers, cat.couplers);
    fn(CatalogGroup::Elbows, cat.elbows);
    fn(CatalogGroup::Tees, cat.tees);
    fn(CatalogGroup::Crosses, cat.crosses);
    fn(CatalogGroup::Wires, cat.wires);
    fn(CatalogGroup::Controllers, cat.controllers);
    fn(CatalogGroup::Lights, cat.lights);
    fn(CatalogGroup::OtherElectrics, cat.otherElectrics);
    fn(CatalogGroup::Miscellaneous, cat.miscellaneous);
}

template <typename Fn>
void forEachComponentGroupMut(CatalogSnapshot& cat, Fn&& fn) {
    fn(CatalogGroup::Pipes, cat.pipes);
    fn(CatalogGroup::Tapes, cat.tapes);
    fn(CatalogGroup::Valves, cat.valves);
    fn(CatalogGroup::OtherHydraulics, cat.otherHydraulics);
    fn(CatalogGroup::Pumps, cat.pumps);
    fn(CatalogGroup::Outlets, cat.outlets);
    fn(CatalogGroup::Nozzles, cat.nozzles);
    fn(CatalogGroup::OutletConnectors, cat.outletConnectors);
    fn(CatalogGroup::LateralTakeOffs, cat.lateralTakeOffs);
    fn(CatalogGroup::Couplers, cat.couplers);
    fn(CatalogGroup::Elbows, cat.elbows);
    fn(CatalogGroup::Tees, cat.tees);
    fn(CatalogGroup::Crosses, cat.crosses);
    fn(CatalogGroup::Wires, cat.wires);
    fn(CatalogGroup::Controllers, cat.controllers);
    fn(CatalogGroup::Lights, cat.lights);
    fn(CatalogGroup::OtherElectrics, cat.otherElectrics);
    fn(CatalogGroup::Miscellaneous, cat.miscellaneous);
}

const CatalogItemBase* findBaseConst(const CatalogSnapshot& cat,
                                     CatalogGroup group,
                                     const std::string& id) {
    const CatalogItemBase* found = nullptr;
    forEachComponentGroupConst(cat, [&](CatalogGroup g, const auto& vec) {
        if (g != group || found) {
            return;
        }
        for (const auto& it : vec) {
            if (it.base.id == id) {
                found = &it.base;
                return;
            }
        }
    });
    return found;
}

CatalogItemBase* findBaseMut(CatalogSnapshot& cat,
                             CatalogGroup group,
                             const std::string& id) {
    CatalogItemBase* found = nullptr;
    forEachComponentGroupMut(cat, [&](CatalogGroup g, auto& vec) {
        if (g != group || found) {
            return;
        }
        for (auto& it : vec) {
            if (it.base.id == id) {
                found = &it.base;
                return;
            }
        }
    });
    return found;
}

bool wouldCreateAssemblyCycle(const CatalogSnapshot& cat,
                              CatalogGroup parentGroup,
                              const std::string& parentId,
                              CatalogGroup childGroup,
                              const std::string& childId) {
    if (parentGroup == childGroup && parentId == childId) {
        return true;
    }
    auto makeKey = [](CatalogGroup g, const std::string& id) {
        return std::to_string(static_cast<int>(g)) + '\0' + id;
    };
    const std::string targetKey = makeKey(parentGroup, parentId);
    std::unordered_set<std::string> visited;
    std::vector<std::pair<CatalogGroup, std::string>> stack;
    stack.emplace_back(childGroup, childId);

    while (!stack.empty()) {
        const auto [curGroup, curId] = stack.back();
        stack.pop_back();
        const std::string key = makeKey(curGroup, curId);
        if (key == targetKey) {
            return true;
        }
        if (!visited.insert(key).second) {
            continue;
        }
        const CatalogItemBase* base = findBaseConst(cat, curGroup, curId);
        if (!base) {
            continue;
        }
        for (const auto& member : base->assemblyMembers) {
            stack.emplace_back(member.group, member.itemId);
        }
    }
    return false;
}

QStringList findReferencingItems(const CatalogSnapshot& cat,
                                 CatalogGroup targetGroup,
                                 const std::string& targetId) {
    QStringList refs;
    forEachComponentGroupConst(cat, [&](CatalogGroup g, const auto& vec) {
        for (const auto& item : vec) {
            for (const auto& member : item.base.assemblyMembers) {
                if (member.group == targetGroup && member.itemId == targetId) {
                    refs.push_back(
                        QStringLiteral("assembly %1 (%2)")
                            .arg(QString::fromStdString(item.base.id),
                                 catalogGroupDisplayName(g)));
                    break;
                }
            }
        }
    });
    if (targetGroup == CatalogGroup::Nozzles) {
        for (const auto& outlet : cat.outlets) {
            bool referenced = (outlet.defaultNozzleId == targetId);
            if (!referenced) {
                referenced = std::find(outlet.linkedNozzleIds.begin(),
                                       outlet.linkedNozzleIds.end(),
                                       targetId) != outlet.linkedNozzleIds.end();
            }
            if (referenced) {
                refs.push_back(QStringLiteral("outlet %1")
                                   .arg(QString::fromStdString(outlet.base.id)));
            }
        }
    }
    return refs;
}

std::string generateUniquePipeType(
    const std::vector<irrigation::core::PipeFittingMatchEntry>& entries) {
    auto exists = [&](const std::string& pt) {
        return std::any_of(entries.begin(), entries.end(),
                           [&](const auto& e) { return e.pipeType == pt; });
    };
    if (!exists("PVC")) {
        return "PVC";
    }
    for (int i = 1; i < 100; ++i) {
        const std::string cand =
            QStringLiteral("PV%1").arg(i, 2, 10, QLatin1Char('0')).toStdString();
        if (!exists(cand)) {
            return cand;
        }
    }
    return "NEW";
}

std::string generateUniqueSupplierCode(
    const std::vector<irrigation::core::SupplierMultiplierEntry>& entries) {
    auto exists = [&](const std::string& sc) {
        return std::any_of(entries.begin(), entries.end(),
                           [&](const auto& e) { return e.supplierCode == sc; });
    };
    if (!exists("GENR")) {
        return "GENR";
    }
    for (int i = 1; i < 100; ++i) {
        const std::string cand =
            QStringLiteral("GN%1").arg(i, 2, 10, QLatin1Char('0')).toStdString();
        if (!exists(cand)) {
            return cand;
        }
    }
    return "SUP1";
}

// ---------- Text field helper for Find/Replace ----------

int replaceInStdString(std::string& field,
                       const QString& needle,
                       const QString& replacement,
                       Qt::CaseSensitivity cs) {
    const QString src = QString::fromStdString(field);
    const int count = static_cast<int>(src.count(needle, cs));
    if (count == 0) {
        return 0;
    }
    QString updated = src;
    updated.replace(needle, replacement, cs);
    field = updated.toStdString();
    return count;
}

bool baseMatchesText(const CatalogItemBase& b,
                     const QString& needle,
                     int fieldIndex,
                     Qt::CaseSensitivity cs) {
    auto hit = [&](const std::string& s) {
        return QString::fromStdString(s).contains(needle, cs);
    };
    switch (fieldIndex) {
        case 1: return hit(b.description);
        case 2: return hit(b.warehouseCode);
        case 3: return hit(b.supplierCode);
        case 4: return hit(b.label);
        case 5: return hit(b.usageCode);
        default:
            return hit(b.description) || hit(b.warehouseCode) ||
                   hit(b.supplierCode) || hit(b.label) || hit(b.usageCode);
    }
}

int replaceInBaseFields(CatalogItemBase& b,
                        const QString& needle,
                        const QString& replacement,
                        int fieldIndex,
                        Qt::CaseSensitivity cs) {
    int total = 0;
    if (fieldIndex == 0 || fieldIndex == 1) {
        total += replaceInStdString(b.description, needle, replacement, cs);
    }
    if (fieldIndex == 0 || fieldIndex == 2) {
        total += replaceInStdString(b.warehouseCode, needle, replacement, cs);
    }
    if (fieldIndex == 0 || fieldIndex == 3) {
        total += replaceInStdString(b.supplierCode, needle, replacement, cs);
    }
    if (fieldIndex == 0 || fieldIndex == 4) {
        total += replaceInStdString(b.label, needle, replacement, cs);
    }
    if (fieldIndex == 0 || fieldIndex == 5) {
        total += replaceInStdString(b.usageCode, needle, replacement, cs);
    }
    return total;
}

// ---------- Assembly Member Dialog ----------

class AssemblyMemberDialog final : public QDialog {
public:
    explicit AssemblyMemberDialog(const CatalogSnapshot& catalog,
                                  CatalogGroup parentGroup,
                                  const std::string& parentId,
                                  QWidget* parent = nullptr)
        : QDialog(parent),
          catalog_(catalog),
          parentGroup_(parentGroup),
          parentId_(parentId) {
        setWindowTitle(tr("Add Assembly Member"));
        setObjectName(QStringLiteral("assemblyMemberDialog"));
        resize(440, 190);

        auto* layout = new QVBoxLayout(this);
        auto* form = new QFormLayout();

        groupCombo_ = new QComboBox(this);
        groupCombo_->setObjectName(QStringLiteral("assemblyMemberGroupCombo"));
        for (int i = 0; i < 18; ++i) {
            const auto grp = static_cast<CatalogGroup>(i);
            if (!isAllowedAssemblyMemberGroup(grp)) {
                continue;  // Pipes, Tapes, and Wires cannot be assembly members
            }
            groupCombo_->addItem(catalogGroupDisplayName(grp), QVariant(i));
        }

        itemCombo_ = new QComboBox(this);
        itemCombo_->setObjectName(QStringLiteral("assemblyMemberItemCombo"));

        qtySpin_ = makeDoubleSpin(this, 0.0001, 1.0e6, 4);
        qtySpin_->setObjectName(QStringLiteral("assemblyMemberQtySpin"));
        qtySpin_->setValue(1.0);

        form->addRow(tr("Component Group:"), groupCombo_);
        form->addRow(tr("Item:"), itemCombo_);
        form->addRow(tr("Quantity:"), qtySpin_);
        layout->addLayout(form);

        auto* noteLabel = new QLabel(
            tr("Note: Pipes, Tapes, and Wires cannot be added as assembly members."), this);
        noteLabel->setWordWrap(true);
        noteLabel->setProperty("role", QStringLiteral("muted"));
        layout->addWidget(noteLabel);

        buttons_ = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(buttons_, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttons_);

        connect(groupCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this](int) { populateItemsForCurrentGroup(); });
        populateItemsForCurrentGroup();
    }

    [[nodiscard]] CatalogGroup selectedGroup() const {
        return static_cast<CatalogGroup>(groupCombo_->currentData().toInt());
    }

    [[nodiscard]] std::string selectedItemId() const {
        return itemCombo_->currentData().toString().toStdString();
    }

    [[nodiscard]] double selectedQuantity() const {
        return qtySpin_->value();
    }

private:
    void populateItemsForCurrentGroup() {
        itemCombo_->clear();
        const CatalogGroup grp = selectedGroup();
        forEachComponentGroupConst(catalog_, [&](CatalogGroup g, const auto& vec) {
            if (g != grp) {
                return;
            }
            for (const auto& item : vec) {
                const QString id = QString::fromStdString(item.base.id);
                const QString desc = QString::fromStdString(item.base.description);
                const QString label =
                    desc.isEmpty() ? id : QStringLiteral("%1 — %2").arg(id, desc);
                itemCombo_->addItem(label, id);
            }
        });
        if (auto* okBtn = buttons_->button(QDialogButtonBox::Ok)) {
            okBtn->setEnabled(itemCombo_->count() > 0);
        }
        (void)parentGroup_;
        (void)parentId_;
    }

    const CatalogSnapshot& catalog_;
    CatalogGroup parentGroup_;
    std::string parentId_;
    QComboBox* groupCombo_ = nullptr;
    QComboBox* itemCombo_ = nullptr;
    QDoubleSpinBox* qtySpin_ = nullptr;
    QDialogButtonBox* buttons_ = nullptr;
};

// ---------- Pure in-memory read-only SQL SELECT evaluator ----------

struct SqlCell {
    bool isNumeric = false;
    double numVal = 0.0;
    QString strVal;
};

struct SqlTableData {
    QStringList columns;
    std::vector<std::vector<SqlCell>> rows;
};

struct SqlQueryResult {
    bool ok = false;
    QString error;
    QStringList columns;
    std::vector<std::vector<QString>> rows;
};

SqlCell cellStr(const std::string& s) {
    return SqlCell{false, 0.0, QString::fromStdString(s)};
}

SqlCell cellQStr(const QString& s) {
    return SqlCell{false, 0.0, s};
}

SqlCell cellNum(double v) {
    // strVal is the classic ('.') text used by LIKE / string predicates; the
    // localized form is produced only when results are displayed.
    return SqlCell{true, v, QLocale::c().toString(v, 'g', 10)};
}

SqlCell cellInt(int v) {
    return SqlCell{true, static_cast<double>(v), QString::number(v)};
}

SqlCell cellBool(bool b) {
    return SqlCell{true, b ? 1.0 : 0.0, b ? QStringLiteral("1") : QStringLiteral("0")};
}

QString priceBasisLabel(PriceBasis b) {
    return b == PriceBasis::PerRoll ? QStringLiteral("per_roll") : QStringLiteral("per_length");
}

QString arcTypeLabel(OutletArcType t) {
    switch (t) {
        case OutletArcType::Fixed: return QStringLiteral("fixed");
        case OutletArcType::Variable: return QStringLiteral("variable");
        case OutletArcType::Matched: return QStringLiteral("matched");
        case OutletArcType::DemandPoint: return QStringLiteral("demand_point");
    }
    return QStringLiteral("fixed");
}

QString joinIds(const std::vector<std::string>& ids) {
    QStringList list;
    list.reserve(static_cast<int>(ids.size()));
    for (const auto& id : ids) {
        list.push_back(QString::fromStdString(id));
    }
    return list.join(QLatin1Char(','));
}

void appendBaseCells(std::vector<SqlCell>& row, const CatalogItemBase& b) {
    row.push_back(cellStr(b.id));
    row.push_back(cellStr(b.description));
    row.push_back(cellStr(b.warehouseCode));
    row.push_back(cellStr(b.supplierCode));
    row.push_back(cellStr(b.label));
    row.push_back(cellStr(b.usageCode));
    row.push_back(cellNum(b.wholesaleCost));
    row.push_back(cellNum(b.retailPrice));
    row.push_back(cellInt(b.sortOrder));
    row.push_back(cellBool(b.isAssembly));
}

QStringList baseColumns() {
    return {
        QStringLiteral("id"),
        QStringLiteral("description"),
        QStringLiteral("warehouse_code"),
        QStringLiteral("supplier_code"),
        QStringLiteral("label"),
        QStringLiteral("usage_code"),
        QStringLiteral("wholesale_cost"),
        QStringLiteral("retail_price"),
        QStringLiteral("sort_order"),
        QStringLiteral("is_assembly"),
    };
}

QStringList availableSqlTables() {
    return {
        QStringLiteral("pipes"),
        QStringLiteral("tapes"),
        QStringLiteral("valves"),
        QStringLiteral("other_hydraulics"),
        QStringLiteral("pumps"),
        QStringLiteral("outlets"),
        QStringLiteral("nozzles"),
        QStringLiteral("outlet_connectors"),
        QStringLiteral("lateral_take_offs"),
        QStringLiteral("couplers"),
        QStringLiteral("elbows"),
        QStringLiteral("tees"),
        QStringLiteral("crosses"),
        QStringLiteral("fittings"),
        QStringLiteral("wires"),
        QStringLiteral("controllers"),
        QStringLiteral("lights"),
        QStringLiteral("other_electrics"),
        QStringLiteral("miscellaneous"),
        QStringLiteral("assemblies"),
        QStringLiteral("catalog_items"),
        QStringLiteral("pipe_fitting_matches"),
        QStringLiteral("supplier_multipliers"),
    };
}

std::optional<SqlTableData> buildSqlTable(const CatalogSnapshot& cat,
                                          const QString& tableNameLower) {
    SqlTableData data;
    if (tableNameLower == QLatin1String("pipes")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("pipe_type"), QStringLiteral("nominal_diameter_mm"),
            QStringLiteral("actual_diameter_mm"), QStringLiteral("roughness_c"),
            QStringLiteral("allowable_pressure_m"), QStringLiteral("price_basis")};
        for (const auto& it : cat.pipes) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellStr(it.pipeType));
            r.push_back(cellNum(it.nominalDiameterMm));
            r.push_back(cellNum(it.actualDiameterMm));
            r.push_back(cellNum(it.roughnessC));
            r.push_back(cellNum(it.allowablePressureM));
            r.push_back(cellQStr(priceBasisLabel(it.priceBasis)));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("tapes")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("pipe_type"), QStringLiteral("cov"),
            QStringLiteral("nominal_diameter_mm"), QStringLiteral("actual_diameter_mm"),
            QStringLiteral("roughness_c"), QStringLiteral("allowable_pressure_m"),
            QStringLiteral("default_inlet_pressure_m"), QStringLiteral("min_pressure_m"),
            QStringLiteral("max_pressure_m"), QStringLiteral("emitter_k"),
            QStringLiteral("emitter_n"), QStringLiteral("emitter_kd"),
            QStringLiteral("emitter_spacing_m"), QStringLiteral("price_basis")};
        for (const auto& it : cat.tapes) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellStr(it.pipeType));
            r.push_back(cellNum(it.cov));
            r.push_back(cellNum(it.nominalDiameterMm));
            r.push_back(cellNum(it.actualDiameterMm));
            r.push_back(cellNum(it.roughnessC));
            r.push_back(cellNum(it.allowablePressureM));
            r.push_back(cellNum(it.defaultInletPressureM));
            r.push_back(cellNum(it.minPressureM));
            r.push_back(cellNum(it.maxPressureM));
            r.push_back(cellNum(it.emitterConstantK));
            r.push_back(cellNum(it.emitterIndexN));
            r.push_back(cellNum(it.emitterBarbFactorKd));
            r.push_back(cellNum(it.emitterSpacingM));
            r.push_back(cellQStr(priceBasisLabel(it.priceBasis)));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("valves")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("headloss_k"), QStringLiteral("headloss_n"),
            QStringLiteral("headloss_c"), QStringLiteral("min_flow_m3h"),
            QStringLiteral("max_flow_m3h"), QStringLiteral("inlet_code"),
            QStringLiteral("outlet_code")};
        for (const auto& it : cat.valves) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellNum(it.headlossConstant));
            r.push_back(cellNum(it.headlossIndex));
            r.push_back(cellNum(it.headlossIntercept));
            r.push_back(cellNum(it.minFlowM3h));
            r.push_back(cellNum(it.maxFlowM3h));
            r.push_back(cellStr(it.inlet.matchingCode));
            r.push_back(cellStr(it.outlet.matchingCode));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("other_hydraulics")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("fitting_type"), QStringLiteral("headloss_k"),
            QStringLiteral("headloss_n"), QStringLiteral("headloss_c"),
            QStringLiteral("min_flow_m3h"), QStringLiteral("max_flow_m3h")};
        for (const auto& it : cat.otherHydraulics) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellStr(it.fittingType));
            r.push_back(cellNum(it.headlossConstant));
            r.push_back(cellNum(it.headlossIndex));
            r.push_back(cellNum(it.headlossIntercept));
            r.push_back(cellNum(it.minFlowM3h));
            r.push_back(cellNum(it.maxFlowM3h));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("pumps")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("curve_a"), QStringLiteral("curve_b"),
            QStringLiteral("curve_c"), QStringLiteral("min_flow_m3h"),
            QStringLiteral("max_flow_m3h")};
        for (const auto& it : cat.pumps) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellNum(it.curveA));
            r.push_back(cellNum(it.curveB));
            r.push_back(cellNum(it.curveC));
            r.push_back(cellNum(it.minFlowM3h));
            r.push_back(cellNum(it.maxFlowM3h));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("outlets")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("arc_type"), QStringLiteral("default_nozzle_id"),
            QStringLiteral("default_pressure_m"), QStringLiteral("default_flow_lh"),
            QStringLiteral("default_arc_deg"), QStringLiteral("linked_nozzle_ids"),
            QStringLiteral("flow_tol_above_pct"), QStringLiteral("flow_tol_below_pct"),
            QStringLiteral("pressure_tol_above_pct"), QStringLiteral("pressure_tol_below_pct")};
        for (const auto& it : cat.outlets) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellQStr(arcTypeLabel(it.arcType)));
            r.push_back(cellStr(it.defaultNozzleId));
            r.push_back(cellNum(it.defaultPressureM));
            r.push_back(cellNum(it.defaultFlowLh));
            r.push_back(cellNum(it.defaultArcDeg));
            r.push_back(cellQStr(joinIds(it.linkedNozzleIds)));
            r.push_back(cellNum(it.flowToleranceAbovePct));
            r.push_back(cellNum(it.flowToleranceBelowPct));
            r.push_back(cellNum(it.pressureToleranceAbovePct));
            r.push_back(cellNum(it.pressureToleranceBelowPct));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("nozzles")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("cov"), QStringLiteral("radius_eq_a"),
            QStringLiteral("radius_eq_b"), QStringLiteral("arc_deg"),
            QStringLiteral("flow_k"), QStringLiteral("flow_n"),
            QStringLiteral("min_pressure_m"), QStringLiteral("max_pressure_m")};
        for (const auto& it : cat.nozzles) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellNum(it.cov));
            r.push_back(cellNum(it.radiusEqA));
            r.push_back(cellNum(it.radiusEqB));
            r.push_back(cellNum(it.arcDeg));
            r.push_back(cellNum(it.flowConstant));
            r.push_back(cellNum(it.flowIndex));
            r.push_back(cellNum(it.minPressureM));
            r.push_back(cellNum(it.maxPressureM));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("outlet_connectors")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("height_above_ground_m"), QStringLiteral("equiv_length_diameter_mm"),
            QStringLiteral("hl_equiv_length_m")};
        for (const auto& it : cat.outletConnectors) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellNum(it.heightAboveGroundM));
            r.push_back(cellNum(it.equivLengthDiameterMm));
            r.push_back(cellNum(it.hlEquivLengthM));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("lateral_take_offs")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("major_pipe_type"), QStringLiteral("min_submain_diameter_mm"),
            QStringLiteral("lateral_diameter_mm")};
        for (const auto& it : cat.lateralTakeOffs) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellStr(it.majorPipeType));
            r.push_back(cellNum(it.minSubmainDiameterMm));
            r.push_back(cellNum(it.lateralDiameterMm));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("couplers")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("major_code"), QStringLiteral("minor_code")};
        for (const auto& it : cat.couplers) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellStr(it.majorPort.matchingCode));
            r.push_back(cellStr(it.minorPort.matchingCode));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("elbows")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("bend_angle_deg"), QStringLiteral("major_code"),
            QStringLiteral("minor_code")};
        for (const auto& it : cat.elbows) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellNum(it.bendAngleDeg));
            r.push_back(cellStr(it.majorPort.matchingCode));
            r.push_back(cellStr(it.minorPort.matchingCode));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("tees")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("major_code"), QStringLiteral("minor_code")};
        for (const auto& it : cat.tees) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellStr(it.majorPort.matchingCode));
            r.push_back(cellStr(it.minorPort.matchingCode));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("crosses")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("major_code"), QStringLiteral("minor_code")};
        for (const auto& it : cat.crosses) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellStr(it.majorPort.matchingCode));
            r.push_back(cellStr(it.minorPort.matchingCode));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("fittings")) {
        data.columns = QStringList{QStringLiteral("group")} + baseColumns();
        auto addF = [&](CatalogGroup g, const auto& vec) {
            for (const auto& it : vec) {
                std::vector<SqlCell> r;
                r.push_back(cellQStr(catalogGroupDisplayName(g)));
                appendBaseCells(r, it.base);
                data.rows.push_back(std::move(r));
            }
        };
        addF(CatalogGroup::OutletConnectors, cat.outletConnectors);
        addF(CatalogGroup::LateralTakeOffs, cat.lateralTakeOffs);
        addF(CatalogGroup::Couplers, cat.couplers);
        addF(CatalogGroup::Elbows, cat.elbows);
        addF(CatalogGroup::Tees, cat.tees);
        addF(CatalogGroup::Crosses, cat.crosses);
        return data;
    }
    if (tableNameLower == QLatin1String("wires")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("wire_type"), QStringLiteral("nominal_size"),
            QStringLiteral("resistance"), QStringLiteral("voltage_rating")};
        for (const auto& it : cat.wires) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellStr(it.wireType));
            r.push_back(cellNum(it.nominalSize));
            r.push_back(cellNum(it.resistance));
            r.push_back(cellNum(it.voltageRating));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("controllers")) {
        data.columns = baseColumns() + QStringList{QStringLiteral("station_count")};
        for (const auto& it : cat.controllers) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellInt(it.stationCount));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("lights")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("rating_w"), QStringLiteral("nominal_voltage_v")};
        for (const auto& it : cat.lights) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellNum(it.ratingW));
            r.push_back(cellNum(it.nominalVoltageV));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("other_electrics")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("rating_w"), QStringLiteral("voltage_v")};
        for (const auto& it : cat.otherElectrics) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellNum(it.ratingW));
            r.push_back(cellNum(it.voltageV));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("miscellaneous")) {
        data.columns = baseColumns() + QStringList{
            QStringLiteral("size1_mm"), QStringLiteral("size2_mm")};
        for (const auto& it : cat.miscellaneous) {
            std::vector<SqlCell> r;
            appendBaseCells(r, it.base);
            r.push_back(cellNum(it.size1Mm));
            r.push_back(cellNum(it.size2Mm));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("assemblies")) {
        data.columns = QStringList{QStringLiteral("group")} + baseColumns() +
                       QStringList{QStringLiteral("member_count")};
        forEachComponentGroupConst(cat, [&](CatalogGroup g, const auto& vec) {
            for (const auto& it : vec) {
                if (!it.base.isAssembly) {
                    continue;
                }
                std::vector<SqlCell> r;
                r.push_back(cellQStr(catalogGroupDisplayName(g)));
                appendBaseCells(r, it.base);
                r.push_back(cellInt(static_cast<int>(it.base.assemblyMembers.size())));
                data.rows.push_back(std::move(r));
            }
        });
        return data;
    }
    if (tableNameLower == QLatin1String("catalog_items")) {
        data.columns = QStringList{QStringLiteral("group")} + baseColumns();
        forEachComponentGroupConst(cat, [&](CatalogGroup g, const auto& vec) {
            for (const auto& it : vec) {
                std::vector<SqlCell> r;
                r.push_back(cellQStr(catalogGroupDisplayName(g)));
                appendBaseCells(r, it.base);
                data.rows.push_back(std::move(r));
            }
        });
        return data;
    }
    if (tableNameLower == QLatin1String("pipe_fitting_matches")) {
        data.columns = {
            QStringLiteral("pipe_type"), QStringLiteral("gender"),
            QStringLiteral("connection_type"), QStringLiteral("fitting_type"),
            QStringLiteral("max_angle_deg"), QStringLiteral("extra_allowance_pct"),
            QStringLiteral("rounding_m"), QStringLiteral("roll_length_m")};
        for (const auto& e : cat.pipeFittingMatches) {
            std::vector<SqlCell> r;
            r.push_back(cellStr(e.pipeType));
            r.push_back(cellQStr(genderLabel(e.gender)));
            r.push_back(cellStr(e.connectionType));
            r.push_back(cellStr(e.fittingType));
            r.push_back(cellNum(e.maxAngleDeg));
            r.push_back(cellNum(e.extraAllowancePct));
            r.push_back(cellNum(e.roundingM));
            r.push_back(cellNum(e.rollLengthM));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    if (tableNameLower == QLatin1String("supplier_multipliers")) {
        data.columns = {
            QStringLiteral("supplier_code"), QStringLiteral("description"),
            QStringLiteral("base_price"), QStringLiteral("multiplier_a"),
            QStringLiteral("multiplier_b"), QStringLiteral("multiplier_b_enabled"),
            QStringLiteral("multiplier_c"), QStringLiteral("multiplier_c_enabled"),
            QStringLiteral("multiplier_d"), QStringLiteral("multiplier_d_enabled")};
        for (const auto& e : cat.supplierMultipliers) {
            std::vector<SqlCell> r;
            r.push_back(cellStr(e.supplierCode));
            r.push_back(cellStr(e.description));
            r.push_back(cellQStr(e.basePrice == BasePriceType::Retail
                                     ? QStringLiteral("retail")
                                     : QStringLiteral("wholesale")));
            r.push_back(cellNum(e.multiplierA));
            r.push_back(cellNum(e.multiplierB));
            r.push_back(cellBool(e.multiplierBEnabled));
            r.push_back(cellNum(e.multiplierC));
            r.push_back(cellBool(e.multiplierCEnabled));
            r.push_back(cellNum(e.multiplierD));
            r.push_back(cellBool(e.multiplierDEnabled));
            data.rows.push_back(std::move(r));
        }
        return data;
    }
    return std::nullopt;
}

enum class SqlTokKind { Ident, String, Number, Op, Comma, Star, Semi, End };

struct SqlToken {
    SqlTokKind kind;
    QString text;
};

bool tokenizeSql(const QString& input,
                 std::vector<SqlToken>& outTokens,
                 QString& outError) {
    outTokens.clear();
    qsizetype i = 0;
    const qsizetype n = input.size();
    while (i < n) {
        const QChar c = input[i];
        if (c.isSpace()) {
            ++i;
            continue;
        }
        if (c == QLatin1Char('-') && i + 1 < n && input[i + 1] == QLatin1Char('-')) {
            outError = QStringLiteral("SQL comments ('--') are not allowed.");
            return false;
        }
        if (c == QLatin1Char('/') && i + 1 < n && input[i + 1] == QLatin1Char('*')) {
            outError = QStringLiteral("SQL block comments ('/*') are not allowed.");
            return false;
        }
        if (c == QLatin1Char(';')) {
            outTokens.push_back({SqlTokKind::Semi, QStringLiteral(";")});
            ++i;
            continue;
        }
        if (c == QLatin1Char(',')) {
            outTokens.push_back({SqlTokKind::Comma, QStringLiteral(",")});
            ++i;
            continue;
        }
        if (c == QLatin1Char('*')) {
            outTokens.push_back({SqlTokKind::Star, QStringLiteral("*")});
            ++i;
            continue;
        }
        if (c == QLatin1Char('\'')) {
            ++i;
            QString val;
            bool closed = false;
            while (i < n) {
                if (input[i] == QLatin1Char('\'')) {
                    if (i + 1 < n && input[i + 1] == QLatin1Char('\'')) {
                        val.append(QLatin1Char('\''));
                        i += 2;
                        continue;
                    }
                    closed = true;
                    ++i;
                    break;
                }
                val.append(input[i]);
                ++i;
            }
            if (!closed) {
                outError = QStringLiteral("Unterminated string literal.");
                return false;
            }
            outTokens.push_back({SqlTokKind::String, val});
            continue;
        }
        if (c == QLatin1Char('=') || c == QLatin1Char('<') ||
            c == QLatin1Char('>') || c == QLatin1Char('!')) {
            if (i + 1 < n) {
                const QString two = input.mid(i, 2);
                if (two == QLatin1String("<=") || two == QLatin1String(">=") ||
                    two == QLatin1String("!=") || two == QLatin1String("<>")) {
                    outTokens.push_back({SqlTokKind::Op, two});
                    i += 2;
                    continue;
                }
            }
            if (c == QLatin1Char('!')) {
                outError = QStringLiteral("Unexpected operator '!'.");
                return false;
            }
            outTokens.push_back({SqlTokKind::Op, QString(c)});
            ++i;
            continue;
        }
        if (c.isDigit() ||
            (c == QLatin1Char('-') && i + 1 < n && input[i + 1].isDigit())) {
            const qsizetype start = i;
            if (c == QLatin1Char('-')) {
                ++i;
            }
            bool seenDot = false;
            while (i < n && (input[i].isDigit() ||
                             (!seenDot && input[i] == QLatin1Char('.')))) {
                if (input[i] == QLatin1Char('.')) {
                    seenDot = true;
                }
                ++i;
            }
            outTokens.push_back({SqlTokKind::Number, input.mid(start, i - start)});
            continue;
        }
        if (c.isLetter() || c == QLatin1Char('_')) {
            const qsizetype start = i;
            while (i < n && (input[i].isLetterOrNumber() || input[i] == QLatin1Char('_'))) {
                ++i;
            }
            outTokens.push_back({SqlTokKind::Ident, input.mid(start, i - start)});
            continue;
        }
        outError = QStringLiteral("Unexpected character '%1' in query.").arg(c);
        return false;
    }
    outTokens.push_back({SqlTokKind::End, QString()});
    return true;
}

bool matchSqlLike(const QString& text, const QString& pattern) {
    const QString t = text.toLower();
    const QString p = pattern.toLower();
    const auto n = static_cast<std::size_t>(t.size());
    const auto m = static_cast<std::size_t>(p.size());
    std::vector<std::vector<bool>> dp(n + 1, std::vector<bool>(m + 1, false));
    dp[0][0] = true;
    for (std::size_t j = 1; j <= m; ++j) {
        if (p[static_cast<qsizetype>(j - 1)] == QLatin1Char('%')) {
            dp[0][j] = dp[0][j - 1];
        }
    }
    for (std::size_t i = 1; i <= n; ++i) {
        for (std::size_t j = 1; j <= m; ++j) {
            const QChar pc = p[static_cast<qsizetype>(j - 1)];
            if (pc == QLatin1Char('%')) {
                dp[i][j] = dp[i - 1][j] || dp[i][j - 1];
            } else if (pc == QLatin1Char('_') || pc == t[static_cast<qsizetype>(i - 1)]) {
                dp[i][j] = dp[i - 1][j - 1];
            }
        }
    }
    return dp[n][m];
}

int findColumnIndex(const QStringList& columns, const QString& name) {
    const QString target = name.toLower();
    for (qsizetype i = 0; i < columns.size(); ++i) {
        if (columns[i].toLower() == target) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

SqlQueryResult evaluateReadOnlySql(const CatalogSnapshot& catalog,
                                   const QString& rawQuery) {
    SqlQueryResult result;
    const QString trimmed = rawQuery.trimmed();
    if (trimmed.isEmpty()) {
        result.error = QStringLiteral("Query is empty. Enter a SELECT statement.");
        return result;
    }

    std::vector<SqlToken> tokens;
    if (!tokenizeSql(trimmed, tokens, result.error)) {
        return result;
    }
    if (tokens.empty() || tokens[0].kind == SqlTokKind::End) {
        result.error = QStringLiteral("Query is empty.");
        return result;
    }

    // Reject stacked statements (any semicolon except a single trailing one)
    for (std::size_t i = 0; i + 1 < tokens.size(); ++i) {
        if (tokens[i].kind == SqlTokKind::Semi) {
            const bool isSingleTrailing =
                (i + 2 == tokens.size() && tokens[i + 1].kind == SqlTokKind::End);
            if (!isSingleTrailing) {
                result.error = QStringLiteral(
                    "Stacked or multiple SQL statements are rejected (unexpected ';'). "
                    "Only a single read-only SELECT statement is allowed.");
                return result;
            }
        }
    }

    // Reject any forbidden DDL/DML/admin keywords outside string literals
    static const QStringList kForbidden = {
        QStringLiteral("INSERT"),   QStringLiteral("UPDATE"),
        QStringLiteral("DELETE"),   QStringLiteral("DROP"),
        QStringLiteral("ALTER"),    QStringLiteral("CREATE"),
        QStringLiteral("REPLACE"),  QStringLiteral("TRUNCATE"),
        QStringLiteral("PRAGMA"),   QStringLiteral("ATTACH"),
        QStringLiteral("DETACH"),   QStringLiteral("VACUUM"),
        QStringLiteral("GRANT"),    QStringLiteral("REVOKE"),
        QStringLiteral("BEGIN"),    QStringLiteral("COMMIT"),
        QStringLiteral("ROLLBACK"), QStringLiteral("EXEC"),
        QStringLiteral("EXECUTE"),
    };
    for (const auto& tok : tokens) {
        if (tok.kind == SqlTokKind::Ident && kForbidden.contains(tok.text.toUpper())) {
            result.error = QStringLiteral(
                "Read-only query engine rejected forbidden keyword '%1'. "
                "Only SELECT statements are permitted.")
                .arg(tok.text.toUpper());
            return result;
        }
    }

    std::size_t pos = 0;
    auto isKw = [&](const char* kw) {
        return pos < tokens.size() && tokens[pos].kind == SqlTokKind::Ident &&
               tokens[pos].text.compare(QLatin1String(kw), Qt::CaseInsensitive) == 0;
    };

    if (!isKw("SELECT")) {
        result.error = QStringLiteral(
            "Only read-only SELECT queries are supported (found '%1').")
            .arg(tokens[0].text);
        return result;
    }
    ++pos;

    // Parse SELECT list
    bool selectAll = false;
    QStringList requestedCols;
    if (tokens[pos].kind == SqlTokKind::Star) {
        selectAll = true;
        ++pos;
    } else {
        while (true) {
            if (tokens[pos].kind != SqlTokKind::Ident) {
                result.error = QStringLiteral(
                    "Expected column name or '*' in SELECT list, found '%1'.")
                    .arg(tokens[pos].text);
                return result;
            }
            requestedCols.push_back(tokens[pos].text);
            ++pos;
            if (tokens[pos].kind == SqlTokKind::Comma) {
                ++pos;
                continue;
            }
            break;
        }
    }

    if (!isKw("FROM")) {
        result.error = QStringLiteral("Expected FROM clause, found '%1'.")
                           .arg(tokens[pos].text);
        return result;
    }
    ++pos;

    if (tokens[pos].kind != SqlTokKind::Ident) {
        result.error = QStringLiteral("Expected table name after FROM, found '%1'.")
                           .arg(tokens[pos].text);
        return result;
    }
    const QString tableName = tokens[pos].text;
    ++pos;

    auto optTable = buildSqlTable(catalog, tableName.toLower());
    if (!optTable.has_value()) {
        result.error = QStringLiteral("Unknown table '%1'. Available tables: %2")
                           .arg(tableName, availableSqlTables().join(QStringLiteral(", ")));
        return result;
    }
    SqlTableData table = std::move(*optTable);

    // Resolve projected column indices
    std::vector<int> projIndices;
    if (selectAll) {
        result.columns = table.columns;
        for (qsizetype c = 0; c < table.columns.size(); ++c) {
            projIndices.push_back(static_cast<int>(c));
        }
    } else {
        for (const auto& col : requestedCols) {
            const int cIdx = findColumnIndex(table.columns, col);
            if (cIdx < 0) {
                result.error = QStringLiteral("Unknown column '%1' in table '%2'.")
                                   .arg(col, tableName);
                return result;
            }
            projIndices.push_back(cIdx);
            result.columns.push_back(table.columns[cIdx]);
        }
    }

    // Parse optional WHERE col op val [AND ...]
    struct WherePred {
        int colIdx = -1;
        QString op;
        bool rhsIsNumber = false;
        double rhsNum = 0.0;
        QString rhsStr;
    };
    std::vector<WherePred> preds;
    if (isKw("WHERE")) {
        ++pos;
        while (true) {
            if (tokens[pos].kind != SqlTokKind::Ident) {
                result.error = QStringLiteral(
                    "Expected column name in WHERE clause, found '%1'.")
                    .arg(tokens[pos].text);
                return result;
            }
            const QString colName = tokens[pos].text;
            const int colIdx = findColumnIndex(table.columns, colName);
            if (colIdx < 0) {
                result.error = QStringLiteral("Unknown column '%1' in WHERE clause.")
                                   .arg(colName);
                return result;
            }
            ++pos;

            WherePred pred;
            pred.colIdx = colIdx;
            if (tokens[pos].kind == SqlTokKind::Op) {
                pred.op = tokens[pos].text;
                ++pos;
            } else if (isKw("LIKE")) {
                pred.op = QStringLiteral("LIKE");
                ++pos;
            } else {
                result.error = QStringLiteral(
                    "Expected comparison operator (=, !=, <>, <, <=, >, >=, LIKE) in WHERE, found '%1'.")
                    .arg(tokens[pos].text);
                return result;
            }

            if (tokens[pos].kind == SqlTokKind::Number) {
                bool ok = false;
                pred.rhsNum = tokens[pos].text.toDouble(&ok);
                if (!ok) {
                    result.error = QStringLiteral("Invalid numeric literal '%1'.")
                                       .arg(tokens[pos].text);
                    return result;
                }
                pred.rhsIsNumber = true;
                pred.rhsStr = tokens[pos].text;
                ++pos;
            } else if (tokens[pos].kind == SqlTokKind::String ||
                       tokens[pos].kind == SqlTokKind::Ident) {
                pred.rhsIsNumber = false;
                pred.rhsStr = tokens[pos].text;
                ++pos;
            } else {
                result.error = QStringLiteral(
                    "Expected value literal in WHERE clause, found '%1'.")
                    .arg(tokens[pos].text);
                return result;
            }
            preds.push_back(std::move(pred));

            if (isKw("AND")) {
                ++pos;
                continue;
            }
            break;
        }
    }

    // Filter rows
    std::vector<std::size_t> rowIndices;
    rowIndices.reserve(table.rows.size());
    for (std::size_t r = 0; r < table.rows.size(); ++r) {
        bool match = true;
        for (const auto& p : preds) {
            const SqlCell& cell = table.rows[r][static_cast<std::size_t>(p.colIdx)];
            if (p.op == QLatin1String("LIKE")) {
                if (!matchSqlLike(cell.strVal, p.rhsStr)) {
                    match = false;
                    break;
                }
                continue;
            }
            int cmp = 0;
            if (cell.isNumeric && p.rhsIsNumber) {
                if (cell.numVal < p.rhsNum) cmp = -1;
                else if (cell.numVal > p.rhsNum) cmp = 1;
                else cmp = 0;
            } else {
                cmp = QString::compare(cell.strVal, p.rhsStr, Qt::CaseSensitive);
            }
            if (p.op == QLatin1String("=")) match = (cmp == 0);
            else if (p.op == QLatin1String("!=") || p.op == QLatin1String("<>")) match = (cmp != 0);
            else if (p.op == QLatin1String("<")) match = (cmp < 0);
            else if (p.op == QLatin1String("<=")) match = (cmp <= 0);
            else if (p.op == QLatin1String(">")) match = (cmp > 0);
            else if (p.op == QLatin1String(">=")) match = (cmp >= 0);
            if (!match) {
                break;
            }
        }
        if (match) {
            rowIndices.push_back(r);
        }
    }

    // Parse optional ORDER BY col [ASC|DESC]
    if (isKw("ORDER")) {
        ++pos;
        if (!isKw("BY")) {
            result.error = QStringLiteral("Expected BY after ORDER.");
            return result;
        }
        ++pos;
        if (tokens[pos].kind != SqlTokKind::Ident) {
            result.error = QStringLiteral("Expected column name after ORDER BY.");
            return result;
        }
        const QString orderCol = tokens[pos].text;
        const int orderIdx = findColumnIndex(table.columns, orderCol);
        if (orderIdx < 0) {
            result.error = QStringLiteral("Unknown column '%1' in ORDER BY clause.")
                               .arg(orderCol);
            return result;
        }
        ++pos;
        bool desc = false;
        if (isKw("ASC")) {
            ++pos;
        } else if (isKw("DESC")) {
            desc = true;
            ++pos;
        }

        std::stable_sort(
            rowIndices.begin(), rowIndices.end(),
            [&](std::size_t a, std::size_t b) {
                const SqlCell& ca = table.rows[a][static_cast<std::size_t>(orderIdx)];
                const SqlCell& cb = table.rows[b][static_cast<std::size_t>(orderIdx)];
                int cmp = 0;
                if (ca.isNumeric && cb.isNumeric) {
                    if (ca.numVal < cb.numVal) cmp = -1;
                    else if (ca.numVal > cb.numVal) cmp = 1;
                    else cmp = 0;
                } else {
                    cmp = QString::compare(ca.strVal, cb.strVal, Qt::CaseInsensitive);
                }
                return desc ? (cmp > 0) : (cmp < 0);
            });
    }

    // Parse optional LIMIT n
    std::optional<std::size_t> limit;
    if (isKw("LIMIT")) {
        ++pos;
        if (tokens[pos].kind != SqlTokKind::Number) {
            result.error = QStringLiteral("Expected non-negative integer after LIMIT, found '%1'.")
                               .arg(tokens[pos].text);
            return result;
        }
        bool ok = false;
        const int limVal = tokens[pos].text.toInt(&ok);
        if (!ok || limVal < 0) {
            result.error = QStringLiteral("Invalid LIMIT value '%1' (must be non-negative integer).")
                               .arg(tokens[pos].text);
            return result;
        }
        limit = static_cast<std::size_t>(limVal);
        ++pos;
    }

    if (tokens[pos].kind == SqlTokKind::Semi) {
        ++pos;
    }
    if (tokens[pos].kind != SqlTokKind::End) {
        result.error = QStringLiteral("Unexpected token '%1' in query.")
                           .arg(tokens[pos].text);
        return result;
    }

    const std::size_t count =
        limit.has_value() ? std::min(rowIndices.size(), *limit) : rowIndices.size();
    result.rows.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto& srcRow = table.rows[rowIndices[i]];
        std::vector<QString> outRow;
        outRow.reserve(projIndices.size());
        for (int cIdx : projIndices) {
            const SqlCell& cell = srcRow[static_cast<std::size_t>(cIdx)];
            outRow.push_back(cell.isNumeric
                                 ? QString::fromStdString(irrigation::core::localizeDecimalPoint(
                                       cell.strVal.toStdString()))
                                 : cell.strVal);
        }
        result.rows.push_back(std::move(outRow));
    }
    result.ok = true;
    return result;
}

QString escapeCsvField(const QString& field) {
    if (field.contains(listSeparator()) ||
        field.contains(QLatin1Char('"')) ||
        field.contains(QLatin1Char('\n')) || field.contains(QLatin1Char('\r'))) {
        QString escaped = field;
        escaped.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        return QStringLiteral("\"%1\"").arg(escaped);
    }
    return field;
}

}  // namespace

CatalogEditorWindow::CatalogEditorWindow(
    std::unique_ptr<irrigation::core::ICatalogSession> session,
    QWidget* parent)
    : QMainWindow(parent),
      session_(session ? std::move(session) : irrigation::core::createCatalogSession()),
      manager_(irrigation::core::createCatalogManager()),
      themeMode_(irrigation::ui::style::currentTheme()) {
    qRegisterMetaType<irrigation::core::ErrorCode>("irrigation::core::ErrorCode");
    qRegisterMetaType<irrigation::core::CurveFitResult>("irrigation::core::CurveFitResult");

    setObjectName(QStringLiteral("catalogEditorWindow"));
    setWindowFlag(Qt::Window, true);
    resize(1380, 780);
    setMinimumSize(940, 580);

    {
        QSettings settings(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
        warnBeforeDelete_ = settings.value(QStringLiteral("catalog/warnBeforeDelete"), true).toBool();
        showInternalErrors_ = settings.value(QStringLiteral("catalog/showInternalErrors"), true).toBool();
        showQueryTab_ = settings.value(QStringLiteral("catalog/showQueryTab"), true).toBool();
    }
    loadSavedQueries();

    createActions();
    createMenus();
    createToolBar();
    createCentralLayout();
    createCurveFitDock();
    createStatusBar();

    refreshIcons();
    refreshInspectorUnitLabels();
    refreshRecentFilesMenu();
    populateQueryPresetCombo();
    refreshAll();
    statusBar()->showMessage(tr("Ready"));
}

CatalogEditorWindow::~CatalogEditorWindow() {
    refreshing_ = true;
    if (groupList_) {
        groupList_->blockSignals(true);
    }
    if (itemTable_) {
        itemTable_->blockSignals(true);
    }
}

void CatalogEditorWindow::createActions() {
    // File actions
    newAction_ = new QAction(tr("&New"), this);
    newAction_->setObjectName(QStringLiteral("catalogActionNew"));
    newAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_N));
    connect(newAction_, &QAction::triggered, this, &CatalogEditorWindow::onNewTriggered);

    openAction_ = new QAction(tr("&Open..."), this);
    openAction_->setObjectName(QStringLiteral("catalogActionOpen"));
    openAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_O));
    connect(openAction_, &QAction::triggered, this, &CatalogEditorWindow::onOpenTriggered);

    closeAction_ = new QAction(tr("&Close"), this);
    closeAction_->setObjectName(QStringLiteral("catalogActionClose"));
    closeAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
    connect(closeAction_, &QAction::triggered, this, &QWidget::close);

    // Keep internal save action alive for tests/programmatic callers
    saveAction_ = new QAction(tr("&Save"), this);
    saveAction_->setObjectName(QStringLiteral("catalogActionSave"));
    connect(saveAction_, &QAction::triggered, this, &CatalogEditorWindow::onSaveTriggered);

    saveCopyAsAction_ = new QAction(tr("&Save Copy As..."), this);
    saveCopyAsAction_->setObjectName(QStringLiteral("catalogActionSaveCopyAs"));
    saveCopyAsAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_S));
    connect(saveCopyAsAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onSaveCopyAsTriggered);

    mergeAction_ = new QAction(tr("&Merge..."), this);
    mergeAction_->setObjectName(QStringLiteral("catalogActionMerge"));
    mergeAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_M));
    connect(mergeAction_, &QAction::triggered, this, &CatalogEditorWindow::onMergeTriggered);

    for (std::size_t i = 0; i < recentFileActions_.size(); ++i) {
        auto* act = new QAction(this);
        act->setObjectName(QStringLiteral("catalogActionRecent%1").arg(i + 1));
        act->setVisible(false);
        connect(act, &QAction::triggered, this, &CatalogEditorWindow::onRecentFileTriggered);
        recentFileActions_[i] = act;
    }

    exitAction_ = new QAction(tr("E&xit"), this);
    exitAction_->setObjectName(QStringLiteral("catalogActionExit"));
    exitAction_->setShortcut(QKeySequence(Qt::ALT | Qt::Key_F4));
    connect(exitAction_, &QAction::triggered, this, &QWidget::close);

    // Edit actions
    undoAction_ = new QAction(tr("&Undo"), this);
    undoAction_->setObjectName(QStringLiteral("catalogActionUndo"));
    undoAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Z));
    connect(undoAction_, &QAction::triggered, this, &CatalogEditorWindow::onUndoTriggered);

    redoAction_ = new QAction(tr("&Redo"), this);
    redoAction_->setObjectName(QStringLiteral("catalogActionRedo"));
    redoAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    connect(redoAction_, &QAction::triggered, this, &CatalogEditorWindow::onRedoTriggered);

    undoRecordAction_ = new QAction(tr("Undo &Record"), this);
    undoRecordAction_->setObjectName(QStringLiteral("catalogActionUndoRecord"));
    connect(undoRecordAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onUndoRecordTriggered);

    textCutAction_ = new QAction(tr("Cu&t"), this);
    textCutAction_->setObjectName(QStringLiteral("catalogActionTextCut"));
    textCutAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_X));
    connect(textCutAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onTextCutTriggered);

    textCopyAction_ = new QAction(tr("&Copy"), this);
    textCopyAction_->setObjectName(QStringLiteral("catalogActionTextCopy"));
    textCopyAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_C));
    connect(textCopyAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onTextCopyTriggered);

    textPasteAction_ = new QAction(tr("&Paste"), this);
    textPasteAction_->setObjectName(QStringLiteral("catalogActionTextPaste"));
    textPasteAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_V));
    connect(textPasteAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onTextPasteTriggered);

    copyAction_ = new QAction(tr("Copy Component"), this);
    copyAction_->setObjectName(QStringLiteral("catalogActionCopy"));
    copyAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    connect(copyAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onCopyComponentTriggered);

    pasteAction_ = new QAction(tr("Paste Component"), this);
    pasteAction_->setObjectName(QStringLiteral("catalogActionPaste"));
    pasteAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
    connect(pasteAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onPasteComponentTriggered);

    copyPasteAction_ = new QAction(tr("Copy/&Paste Component"), this);
    copyPasteAction_->setObjectName(QStringLiteral("catalogActionCopyPaste"));
    connect(copyPasteAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onCopyPasteComponentTriggered);

    findAction_ = new QAction(tr("&Find..."), this);
    findAction_->setObjectName(QStringLiteral("catalogActionFind"));
    findAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_F));
    connect(findAction_, &QAction::triggered, this, &CatalogEditorWindow::onFindTriggered);

    findReplaceAction_ = new QAction(tr("&Replace..."), this);
    findReplaceAction_->setObjectName(QStringLiteral("catalogActionFindReplace"));
    findReplaceAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_H));
    connect(findReplaceAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onFindReplaceTriggered);

    findNextAction_ = new QAction(tr("Find &Next"), this);
    findNextAction_->setObjectName(QStringLiteral("catalogActionFindNext"));
    findNextAction_->setShortcut(QKeySequence(Qt::Key_F3));
    connect(findNextAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onFindNextTriggered);

    findPrevAction_ = new QAction(tr("Find &Previous"), this);
    findPrevAction_->setObjectName(QStringLiteral("catalogActionFindPrevious"));
    findPrevAction_->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F3));
    connect(findPrevAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onFindPreviousTriggered);

    // View actions
    curveFitAction_ = new QAction(tr("&Curve Fit"), this);
    curveFitAction_->setObjectName(QStringLiteral("catalogActionCurveFit"));
    curveFitAction_->setCheckable(true);
    curveFitAction_->setChecked(true);
    curveFitAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_T));
    connect(curveFitAction_, &QAction::toggled,
            this, &CatalogEditorWindow::onViewCurveFitToggled);

    statusBarToggleAction_ = new QAction(tr("&Status Bar"), this);
    statusBarToggleAction_->setObjectName(QStringLiteral("catalogActionStatusBar"));
    statusBarToggleAction_->setCheckable(true);
    statusBarToggleAction_->setChecked(true);
    connect(statusBarToggleAction_, &QAction::toggled,
            this, &CatalogEditorWindow::onViewStatusBarToggled);

    // Component actions
    addItemAction_ = new QAction(tr("&Add Item"), this);
    addItemAction_->setObjectName(QStringLiteral("catalogActionAddItem"));
    addItemAction_->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Return));
    connect(addItemAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onAddItemTriggered);

    editItemAction_ = new QAction(tr("&Edit Item"), this);
    editItemAction_->setObjectName(QStringLiteral("catalogActionEditItem"));
    editItemAction_->setShortcut(QKeySequence(Qt::Key_Return));
    editItemAction_->setShortcutContext(Qt::WidgetShortcut);
    connect(editItemAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onEditItemTriggered);

    deleteItemAction_ = new QAction(tr("&Delete Item"), this);
    deleteItemAction_->setObjectName(QStringLiteral("catalogActionDeleteItem"));
    connect(deleteItemAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onDeleteItemTriggered);

    newAssemblyAction_ = new QAction(tr("&New Assembly"), this);
    newAssemblyAction_->setObjectName(QStringLiteral("catalogActionNewAssembly"));
    connect(newAssemblyAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onNewAssemblyTriggered);

    editAssemblyAction_ = new QAction(tr("E&dit Assembly"), this);
    editAssemblyAction_->setObjectName(QStringLiteral("catalogActionEditAssembly"));
    connect(editAssemblyAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onEditAssemblyTriggered);

    addToAssemblyAction_ = new QAction(tr("Add &to Assembly"), this);
    addToAssemblyAction_->setObjectName(QStringLiteral("catalogActionAddToAssembly"));
    connect(addToAssemblyAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onAddToAssemblyTriggered);

    removeFromAssemblyAction_ = new QAction(tr("&Remove From Assembly"), this);
    removeFromAssemblyAction_->setObjectName(QStringLiteral("catalogActionRemoveFromAssembly"));
    connect(removeFromAssemblyAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onRemoveFromAssemblyTriggered);

    finishAssemblyAction_ = new QAction(tr("&Finish Assembly"), this);
    finishAssemblyAction_->setObjectName(QStringLiteral("catalogActionFinishAssembly"));
    connect(finishAssemblyAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onFinishAssemblyTriggered);

    editNozzlesAction_ = new QAction(tr("Edit &Nozzles"), this);
    editNozzlesAction_->setObjectName(QStringLiteral("catalogActionEditNozzles"));
    connect(editNozzlesAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onEditNozzlesTriggered);

    addNozzlesAction_ = new QAction(tr("Add No&zzles"), this);
    addNozzlesAction_->setObjectName(QStringLiteral("catalogActionAddNozzles"));
    connect(addNozzlesAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onAddNozzlesTriggered);

    removeNozzlesAction_ = new QAction(tr("Re&move Nozzles"), this);
    removeNozzlesAction_->setObjectName(QStringLiteral("catalogActionRemoveNozzles"));
    connect(removeNozzlesAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onRemoveNozzlesTriggered);

    // Query actions
    queryExecuteAction_ = new QAction(tr("&Execute Query"), this);
    queryExecuteAction_->setObjectName(QStringLiteral("catalogActionQueryExecute"));
    queryExecuteAction_->setShortcut(QKeySequence(Qt::Key_F5));
    connect(queryExecuteAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onQueryExecuteTriggered);

    querySaveAction_ = new QAction(tr("&Save Query"), this);
    querySaveAction_->setObjectName(QStringLiteral("catalogActionQuerySave"));
    connect(querySaveAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onQuerySaveTriggered);

    queryDeleteAction_ = new QAction(tr("&Delete Query"), this);
    queryDeleteAction_->setObjectName(QStringLiteral("catalogActionQueryDelete"));
    connect(queryDeleteAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onQueryDeleteTriggered);

    queryReloadAction_ = new QAction(tr("&Reload Query"), this);
    queryReloadAction_->setObjectName(QStringLiteral("catalogActionQueryReload"));
    connect(queryReloadAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onQueryReloadTriggered);

    // Window actions
    windowCascadeAction_ = new QAction(tr("&Cascade"), this);
    windowCascadeAction_->setObjectName(QStringLiteral("catalogActionWindowCascade"));
    connect(windowCascadeAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onWindowCascadeTriggered);

    windowTileAction_ = new QAction(tr("&Tile"), this);
    windowTileAction_->setObjectName(QStringLiteral("catalogActionWindowTile"));
    connect(windowTileAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onWindowTileTriggered);

    windowArrangeIconsAction_ = new QAction(tr("&Arrange Icons"), this);
    windowArrangeIconsAction_->setObjectName(QStringLiteral("catalogActionWindowArrangeIcons"));
    connect(windowArrangeIconsAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onWindowArrangeIconsTriggered);

    windowSelfAction_ = new QAction(tr("1 Active Catalog"), this);
    windowSelfAction_->setCheckable(true);
    windowSelfAction_->setChecked(true);
    connect(windowSelfAction_, &QAction::triggered, this, [this]() {
        raise();
        activateWindow();
    });

    // Tools actions
    cleanFieldsAction_ = new QAction(tr("&Clean Fields"), this);
    cleanFieldsAction_->setObjectName(QStringLiteral("catalogActionCleanFields"));
    connect(cleanFieldsAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onCleanFieldsTriggered);

    deleteOrphanNozzlesAction_ = new QAction(tr("Delete &Orphan Nozzles"), this);
    deleteOrphanNozzlesAction_->setObjectName(QStringLiteral("catalogActionDeleteOrphanNozzles"));
    connect(deleteOrphanNozzlesAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onDeleteOrphanNozzlesTriggered);

    unitsActionGroup_ = new QActionGroup(this);
    unitsActionGroup_->setExclusive(true);

    unitsMetricAction_ = new QAction(tr("&Metric"), this);
    unitsMetricAction_->setObjectName(QStringLiteral("catalogActionUnitsMetric"));
    unitsMetricAction_->setCheckable(true);
    unitsMetricAction_->setChecked(unitPreset_ == UnitPreset::Metric);
    unitsActionGroup_->addAction(unitsMetricAction_);
    connect(unitsMetricAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onUnitsMetricTriggered);

    unitsUsAction_ = new QAction(tr("&US"), this);
    unitsUsAction_->setObjectName(QStringLiteral("catalogActionUnitsUs"));
    unitsUsAction_->setCheckable(true);
    unitsUsAction_->setChecked(unitPreset_ == UnitPreset::US);
    unitsActionGroup_->addAction(unitsUsAction_);
    connect(unitsUsAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onUnitsUsTriggered);

    optionsAction_ = new QAction(tr("&Options..."), this);
    optionsAction_->setObjectName(QStringLiteral("catalogActionOptions"));
    connect(optionsAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onToolsOptionsTriggered);

    customizeAction_ = new QAction(tr("C&ustomize..."), this);
    customizeAction_->setObjectName(QStringLiteral("catalogActionCustomize"));
    connect(customizeAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onToolsCustomizeTriggered);

    sqlQueryAction_ = new QAction(tr("&SQL Query..."), this);
    sqlQueryAction_->setObjectName(QStringLiteral("catalogActionSqlQuery"));
    connect(sqlQueryAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onSqlQueryTriggered);

    bulkPriceUpdateAction_ = new QAction(tr("&Bulk Price Update..."), this);
    bulkPriceUpdateAction_->setObjectName(QStringLiteral("catalogActionBulkPriceUpdate"));
    connect(bulkPriceUpdateAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onBulkPriceUpdateTriggered);

    seedRefAction_ = new QAction(tr("Seed &Reference Catalog"), this);
    seedRefAction_->setObjectName(QStringLiteral("catalogActionSeedRef"));
    connect(seedRefAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onSeedReferenceTriggered);

    // Help actions
    helpContentsAction_ = new QAction(tr("&Contents"), this);
    helpContentsAction_->setObjectName(QStringLiteral("catalogActionHelpContents"));
    helpContentsAction_->setShortcut(QKeySequence(Qt::Key_F1));
    connect(helpContentsAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onHelpContentsTriggered);

    helpAboutAction_ = new QAction(tr("&About..."), this);
    helpAboutAction_->setObjectName(QStringLiteral("catalogActionHelpAbout"));
    connect(helpAboutAction_, &QAction::triggered,
            this, &CatalogEditorWindow::onHelpAboutTriggered);
}

void CatalogEditorWindow::createMenus() {
    QMenuBar* bar = menuBar();

    // Exact 8 top-level menus per MENUS_AND_COMMANDS.md §4
    // 1. File
    fileMenu_ = bar->addMenu(tr("&File"));
    fileMenu_->setObjectName(QStringLiteral("catalogMenuFile"));
    fileMenu_->addAction(newAction_);
    fileMenu_->addAction(openAction_);
    fileMenu_->addAction(closeAction_);
    fileMenu_->addAction(saveCopyAsAction_);
    fileMenu_->addAction(mergeAction_);
    fileMenu_->addSeparator();
    for (QAction* act : recentFileActions_) {
        fileMenu_->addAction(act);
    }
    fileMenu_->addSeparator();
    fileMenu_->addAction(exitAction_);

    // 2. Edit
    editMenu_ = bar->addMenu(tr("&Edit"));
    editMenu_->setObjectName(QStringLiteral("catalogMenuEdit"));
    editMenu_->addAction(undoAction_);
    editMenu_->addAction(redoAction_);
    editMenu_->addAction(undoRecordAction_);
    editMenu_->addSeparator();
    editMenu_->addAction(textCutAction_);
    editMenu_->addAction(textCopyAction_);
    editMenu_->addAction(textPasteAction_);
    editMenu_->addSeparator();
    editMenu_->addAction(copyAction_);
    editMenu_->addAction(pasteAction_);
    editMenu_->addSeparator();
    editMenu_->addAction(findAction_);
    editMenu_->addAction(findReplaceAction_);
    editMenu_->addAction(findNextAction_);
    editMenu_->addAction(findPrevAction_);

    // 3. View
    viewMenu_ = bar->addMenu(tr("&View"));
    viewMenu_->setObjectName(QStringLiteral("catalogMenuView"));
    viewMenu_->addAction(curveFitAction_);
    viewMenu_->addAction(statusBarToggleAction_);

    // 4. Component
    componentMenu_ = bar->addMenu(tr("&Component"));
    componentMenu_->setObjectName(QStringLiteral("catalogMenuComponent"));
    componentMenu_->addAction(addItemAction_);
    componentMenu_->addAction(editItemAction_);
    componentMenu_->addAction(deleteItemAction_);
    componentMenu_->addSeparator();
    componentMenu_->addAction(newAssemblyAction_);
    componentMenu_->addAction(editAssemblyAction_);
    componentMenu_->addAction(addToAssemblyAction_);
    componentMenu_->addAction(removeFromAssemblyAction_);
    componentMenu_->addAction(finishAssemblyAction_);
    componentMenu_->addSeparator();
    componentMenu_->addAction(editNozzlesAction_);
    componentMenu_->addAction(addNozzlesAction_);
    componentMenu_->addAction(removeNozzlesAction_);

    // 5. Query
    queryMenu_ = bar->addMenu(tr("&Query"));
    queryMenu_->setObjectName(QStringLiteral("catalogMenuQuery"));
    queryMenu_->addAction(queryExecuteAction_);
    queryMenu_->addAction(querySaveAction_);
    queryMenu_->addAction(queryDeleteAction_);
    queryMenu_->addAction(queryReloadAction_);

    // 6. Window
    windowMenu_ = bar->addMenu(tr("&Window"));
    windowMenu_->setObjectName(QStringLiteral("catalogMenuWindow"));
    windowMenu_->addAction(windowCascadeAction_);
    windowMenu_->addAction(windowTileAction_);
    windowMenu_->addAction(windowArrangeIconsAction_);
    windowMenu_->addSeparator();
    windowMenu_->addAction(windowSelfAction_);

    // 7. Tools
    toolsMenu_ = bar->addMenu(tr("&Tools"));
    toolsMenu_->setObjectName(QStringLiteral("catalogMenuTools"));
    toolsMenu_->addAction(cleanFieldsAction_);
    toolsMenu_->addAction(deleteOrphanNozzlesAction_);
    unitsMenu_ = toolsMenu_->addMenu(tr("&Units..."));
    unitsMenu_->setObjectName(QStringLiteral("catalogMenuUnits"));
    unitsMenu_->addAction(unitsMetricAction_);
    unitsMenu_->addAction(unitsUsAction_);
    toolsMenu_->addAction(optionsAction_);
    toolsMenu_->addAction(customizeAction_);
    toolsMenu_->addSeparator();
    toolsMenu_->addAction(sqlQueryAction_);
    toolsMenu_->addAction(bulkPriceUpdateAction_);
    toolsMenu_->addAction(seedRefAction_);

    // 8. Help
    helpMenu_ = bar->addMenu(tr("&Help"));
    helpMenu_->setObjectName(QStringLiteral("catalogMenuHelp"));
    helpMenu_->addAction(helpContentsAction_);
    helpMenu_->addAction(helpAboutAction_);
}

void CatalogEditorWindow::createToolBar() {
    toolBar_ = addToolBar(tr("Catalog Toolbar"));
    toolBar_->setObjectName(QStringLiteral("catalogTopToolBar"));
    toolBar_->setMovable(true);
    toolBar_->setIconSize(QSize(18, 18));
    toolBar_->setToolButtonStyle(Qt::ToolButtonIconOnly);

    // Group 1: File, Clipboard & Help
    toolBar_->addAction(newAction_);
    toolBar_->addAction(openAction_);
    toolBar_->addAction(saveCopyAsAction_);
    toolBar_->addAction(mergeAction_);
    toolBar_->addSeparator();
    toolBar_->addAction(textCutAction_);
    toolBar_->addAction(textCopyAction_);
    toolBar_->addAction(textPasteAction_);
    toolBar_->addAction(copyAction_);   // Copy Component (Ctrl+Shift+C)
    toolBar_->addAction(pasteAction_);  // Paste Component (Ctrl+Shift+V)
    toolBar_->addSeparator();
    toolBar_->addAction(helpAboutAction_);

    // Group 2: Inline Find Bar
    toolBar_->addSeparator();
    toolBar_->addAction(findAction_);
    toolBar_->addAction(findPrevAction_);
    toolBar_->addAction(findNextAction_);
    quickSearchCombo_ = new QComboBox(toolBar_);
    quickSearchCombo_->setObjectName(QStringLiteral("catalogQuickSearchCombo"));
    quickSearchCombo_->setEditable(true);
    quickSearchCombo_->setInsertPolicy(QComboBox::NoInsert);
    quickSearchCombo_->setMinimumWidth(160);
    quickSearchCombo_->setMaximumWidth(220);
    if (auto* le = quickSearchCombo_->lineEdit()) {
        le->setPlaceholderText(tr("Quick Search..."));
        le->setClearButtonEnabled(true);
    }
    toolBar_->addWidget(quickSearchCombo_);
    connect(quickSearchCombo_, &QComboBox::editTextChanged,
            this, &CatalogEditorWindow::onQuickSearchChanged);

    // Group 3: Component, Assembly & Nozzle Operations
    toolBar_->addSeparator();
    toolBar_->addAction(addItemAction_);
    toolBar_->addAction(editItemAction_);
    toolBar_->addAction(deleteItemAction_);
    toolBar_->addSeparator();
    toolBar_->addAction(newAssemblyAction_);
    toolBar_->addAction(editAssemblyAction_);
    toolBar_->addAction(addToAssemblyAction_);
    toolBar_->addAction(removeFromAssemblyAction_);
    toolBar_->addAction(finishAssemblyAction_);
    toolBar_->addSeparator();
    toolBar_->addAction(editNozzlesAction_);
    toolBar_->addAction(addNozzlesAction_);
    toolBar_->addAction(removeNozzlesAction_);

    // Group 4: Query toolbar (Execute F5, Save, Delete, Reload); hidden when Show Query tab is off.
    queryToolBar_ = addToolBar(tr("Query Toolbar"));
    queryToolBar_->setObjectName(QStringLiteral("catalogQueryToolBar"));
    queryToolBar_->setMovable(true);
    queryToolBar_->setIconSize(QSize(18, 18));
    queryToolBar_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    queryToolBar_->addAction(queryExecuteAction_);
    queryToolBar_->addAction(querySaveAction_);
    queryToolBar_->addAction(queryDeleteAction_);
    queryToolBar_->addAction(queryReloadAction_);
    queryToolBar_->setVisible(showQueryTab_);
}

void CatalogEditorWindow::createCentralLayout() {
    splitter_ = new QSplitter(Qt::Horizontal, this);
    splitter_->setObjectName(QStringLiteral("catalogSplitter"));
    splitter_->setChildrenCollapsible(false);

    // Left pane: Group navigator list (kept intact & bidirectionally synced with catalogGroupTabs)
    auto* leftPane = new QWidget(splitter_);
    auto* leftLayout = new QVBoxLayout(leftPane);
    leftLayout->setContentsMargins(6, 6, 3, 6);
    leftLayout->setSpacing(4);

    auto* groupHeader = new QLabel(tr("Catalog Groups"), leftPane);
    QFont hdrFont = groupHeader->font();
    hdrFont.setWeight(QFont::DemiBold);
    groupHeader->setFont(hdrFont);
    leftLayout->addWidget(groupHeader);

    groupList_ = new QListWidget(leftPane);
    groupList_->setObjectName(QStringLiteral("catalogGroupList"));
    for (const auto& meta : kSections) {
        auto* item = new QListWidgetItem(QString::fromLatin1(meta.label), groupList_);
        item->setData(Qt::UserRole, static_cast<int>(meta.section));
    }
    groupList_->setCurrentRow(0);
    leftLayout->addWidget(groupList_, 1);

    // Center pane: Horizontal Component Group Tab Bar + Filter + Vertical Splitter (Grid/Nav + Sub-Pane)
    auto* centerPane = new QWidget(splitter_);
    auto* centerLayout = new QVBoxLayout(centerPane);
    centerLayout->setContentsMargins(3, 6, 3, 6);
    centerLayout->setSpacing(4);

    groupTabs_ = new QTabBar(centerPane);
    groupTabs_->setObjectName(QStringLiteral("catalogGroupTabs"));
    groupTabs_->setExpanding(false);
    groupTabs_->setUsesScrollButtons(true);
    groupTabs_->setElideMode(Qt::ElideNone);
    for (const auto& meta : kSections) {
        const int idx = groupTabs_->addTab(QString::fromLatin1(meta.label));
        groupTabs_->setTabData(idx, static_cast<int>(meta.section));
    }
    groupTabs_->setCurrentIndex(0);
    centerLayout->addWidget(groupTabs_);

    searchEdit_ = new QLineEdit(centerPane);
    searchEdit_->setObjectName(QStringLiteral("catalogSearchEdit"));
    searchEdit_->setClearButtonEnabled(true);
    searchEdit_->setPlaceholderText(
        tr("Filter by ID, description, warehouse, supplier, or usage..."));
    centerLayout->addWidget(searchEdit_);

    verticalSplitter_ = new QSplitter(Qt::Vertical, centerPane);
    verticalSplitter_->setObjectName(QStringLiteral("catalogVerticalSplitter"));
    verticalSplitter_->setChildrenCollapsible(false);

    // Upper grid + Record Navigator bar
    auto* upperGridPane = new QWidget(verticalSplitter_);
    auto* upperLayout = new QVBoxLayout(upperGridPane);
    upperLayout->setContentsMargins(0, 0, 0, 0);
    upperLayout->setSpacing(2);

    itemTable_ = new QTableWidget(0, 7, upperGridPane);
    itemTable_->setObjectName(QStringLiteral("catalogItemTable"));
    itemTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    itemTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    itemTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    itemTable_->setAlternatingRowColors(true);
    itemTable_->verticalHeader()->setVisible(true);
    itemTable_->verticalHeader()->setDefaultSectionSize(22);
    itemTable_->horizontalHeader()->setStretchLastSection(true);
    itemTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    itemTable_->addAction(editItemAction_);
    upperLayout->addWidget(itemTable_, 1);

    upperLayout->addWidget(createRecordNavBar(upperGridPane));

    // Lower Sub-Pane (Assembly Items + Query)
    subPaneTabs_ = createSubPane(verticalSplitter_);

    verticalSplitter_->addWidget(upperGridPane);
    verticalSplitter_->addWidget(subPaneTabs_);
    verticalSplitter_->setStretchFactor(0, 3);
    verticalSplitter_->setStretchFactor(1, 1);
    verticalSplitter_->setSizes({420, 170});
    centerLayout->addWidget(verticalSplitter_, 1);

    // Right pane: Scrollable Inspector panel
    auto* rightPane = new QWidget(splitter_);
    auto* rightOuterLayout = new QVBoxLayout(rightPane);
    rightOuterLayout->setContentsMargins(3, 6, 6, 6);
    rightOuterLayout->setSpacing(6);

    inspectorTitleLabel_ = new QLabel(tr("Inspector"), rightPane);
    inspectorTitleLabel_->setFont(hdrFont);
    rightOuterLayout->addWidget(inspectorTitleLabel_);

    auto* scrollArea = new QScrollArea(rightPane);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    auto* inspectorContent = new QWidget(scrollArea);
    createInspectorWidgets(inspectorContent);
    trackInspectorEdits(inspectorContent);
    scrollArea->setWidget(inspectorContent);
    rightOuterLayout->addWidget(scrollArea, 1);

    applyChangesButton_ = new QPushButton(tr("Apply Changes"), rightPane);
    applyChangesButton_->setObjectName(QStringLiteral("catalogApplyChangesButton"));
    applyChangesButton_->setProperty("primary", true);
    applyChangesButton_->setEnabled(false);
    rightOuterLayout->addWidget(applyChangesButton_);

    splitter_->addWidget(leftPane);
    splitter_->addWidget(centerPane);
    splitter_->addWidget(rightPane);
    splitter_->setStretchFactor(0, 0);
    splitter_->setStretchFactor(1, 1);
    splitter_->setStretchFactor(2, 0);
    splitter_->setSizes({185, 535, 320});

    setCentralWidget(splitter_);

    connect(groupList_, &QListWidget::currentRowChanged,
            this, &CatalogEditorWindow::onSectionChanged);
    connect(groupTabs_, &QTabBar::currentChanged,
            this, &CatalogEditorWindow::onGroupTabChanged);
    connect(searchEdit_, &QLineEdit::textChanged,
            this, &CatalogEditorWindow::onFilterTextChanged);
    connect(itemTable_, &QTableWidget::itemSelectionChanged,
            this, &CatalogEditorWindow::onTableSelectionChanged);
    connect(applyChangesButton_, &QPushButton::clicked,
            this, &CatalogEditorWindow::onApplyChangesClicked);
}

QWidget* CatalogEditorWindow::createRecordNavBar(QWidget* parent) {
    recordNavBar_ = new QWidget(parent);
    recordNavBar_->setObjectName(QStringLiteral("catalogRecordNavBar"));
    auto* navLayout = new QHBoxLayout(recordNavBar_);
    navLayout->setContentsMargins(2, 2, 2, 2);
    navLayout->setSpacing(4);

    navFirstBtn_ = new QPushButton(QStringLiteral("|<"), recordNavBar_);
    navFirstBtn_->setObjectName(QStringLiteral("catalogNavFirstButton"));
    navFirstBtn_->setFixedSize(28, 22);
    navFirstBtn_->setToolTip(tr("First Record"));

    navPrevBtn_ = new QPushButton(QStringLiteral("<"), recordNavBar_);
    navPrevBtn_->setObjectName(QStringLiteral("catalogNavPrevButton"));
    navPrevBtn_->setFixedSize(26, 22);
    navPrevBtn_->setToolTip(tr("Previous Record"));

    auto* recLabel = new QLabel(tr("Record"), recordNavBar_);
    navRecordEdit_ = new QLineEdit(QStringLiteral("0"), recordNavBar_);
    navRecordEdit_->setObjectName(QStringLiteral("catalogNavRecordEdit"));
    navRecordEdit_->setFixedWidth(56);
    navRecordEdit_->setAlignment(Qt::AlignCenter);
    navRecordEdit_->setValidator(new QIntValidator(1, 999999, navRecordEdit_));

    navCountLabel_ = new QLabel(tr("of 0"), recordNavBar_);
    navCountLabel_->setObjectName(QStringLiteral("catalogNavCountLabel"));

    navNextBtn_ = new QPushButton(QStringLiteral(">"), recordNavBar_);
    navNextBtn_->setObjectName(QStringLiteral("catalogNavNextButton"));
    navNextBtn_->setFixedSize(26, 22);
    navNextBtn_->setToolTip(tr("Next Record"));

    navLastBtn_ = new QPushButton(QStringLiteral(">|"), recordNavBar_);
    navLastBtn_->setObjectName(QStringLiteral("catalogNavLastButton"));
    navLastBtn_->setFixedSize(28, 22);
    navLastBtn_->setToolTip(tr("Last Record"));

    navLayout->addWidget(navFirstBtn_);
    navLayout->addWidget(navPrevBtn_);
    navLayout->addWidget(recLabel);
    navLayout->addWidget(navRecordEdit_);
    navLayout->addWidget(navCountLabel_);
    navLayout->addWidget(navNextBtn_);
    navLayout->addWidget(navLastBtn_);
    navLayout->addStretch(1);

    connect(navFirstBtn_, &QPushButton::clicked,
            this, &CatalogEditorWindow::onNavFirstClicked);
    connect(navPrevBtn_, &QPushButton::clicked,
            this, &CatalogEditorWindow::onNavPrevClicked);
    connect(navNextBtn_, &QPushButton::clicked,
            this, &CatalogEditorWindow::onNavNextClicked);
    connect(navLastBtn_, &QPushButton::clicked,
            this, &CatalogEditorWindow::onNavLastClicked);
    connect(navRecordEdit_, &QLineEdit::returnPressed,
            this, &CatalogEditorWindow::onNavRecordSubmitted);
    return recordNavBar_;
}

QTabWidget* CatalogEditorWindow::createSubPane(QWidget* parent) {
    auto* tabs = new QTabWidget(parent);
    tabs->setObjectName(QStringLiteral("catalogSubPaneTabs"));
    tabs->setTabPosition(QTabWidget::South);

    // Tab 0: Assembly Items
    auto* asmPane = new QWidget(tabs);
    auto* asmLayout = new QVBoxLayout(asmPane);
    asmLayout->setContentsMargins(6, 6, 6, 6);
    asmLayout->setSpacing(4);

    subPaneAssemblyTable_ = new QTableWidget(0, 6, asmPane);
    subPaneAssemblyTable_->setObjectName(QStringLiteral("catalogSubPaneAssemblyTable"));
    subPaneAssemblyTable_->setHorizontalHeaderLabels({
        tr("Group"),
        tr("Item ID"),
        tr("Description"),
        tr("Qty"),
        tr("Wholesale"),
        tr("Retail"),
    });
    subPaneAssemblyTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    subPaneAssemblyTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    subPaneAssemblyTable_->verticalHeader()->setVisible(false);
    subPaneAssemblyTable_->verticalHeader()->setDefaultSectionSize(20);
    subPaneAssemblyTable_->horizontalHeader()->setStretchLastSection(true);
    asmLayout->addWidget(subPaneAssemblyTable_, 1);

    auto* asmBtnRow = new QHBoxLayout();
    subPaneAsmAddBtn_ = new QPushButton(tr("+ Add Member"), asmPane);
    subPaneAsmRemoveBtn_ = new QPushButton(tr("- Remove"), asmPane);
    subPaneAsmRecalcBtn_ = new QPushButton(tr("Recalc Price"), asmPane);
    asmBtnRow->addWidget(subPaneAsmAddBtn_);
    asmBtnRow->addWidget(subPaneAsmRemoveBtn_);
    asmBtnRow->addWidget(subPaneAsmRecalcBtn_);
    asmBtnRow->addStretch(1);
    asmLayout->addLayout(asmBtnRow);

    connect(subPaneAsmAddBtn_, &QPushButton::clicked,
            this, &CatalogEditorWindow::onAssemblyAddMemberClicked);
    connect(subPaneAsmRemoveBtn_, &QPushButton::clicked,
            this, &CatalogEditorWindow::onRemoveFromAssemblyTriggered);
    connect(subPaneAsmRecalcBtn_, &QPushButton::clicked,
            this, &CatalogEditorWindow::onAssemblyRecalcPriceClicked);
    connect(subPaneAssemblyTable_, &QTableWidget::cellChanged,
            this, &CatalogEditorWindow::onSubPaneAssemblyCellChanged);

    tabs->addTab(asmPane, tr("Assembly Items"));

    // Tab 1: Query
    auto* queryPane = new QWidget(tabs);
    auto* queryLayout = new QVBoxLayout(queryPane);
    queryLayout->setContentsMargins(6, 6, 6, 6);
    queryLayout->setSpacing(4);

    auto* presetRow = new QHBoxLayout();
    presetRow->addWidget(new QLabel(tr("Query name:"), queryPane));
    subPaneQueryPresetCombo_ = new QComboBox(queryPane);
    subPaneQueryPresetCombo_->setObjectName(QStringLiteral("catalogSubPaneQueryPresetCombo"));
    presetRow->addWidget(subPaneQueryPresetCombo_, 1);
    subPaneQueryExecBtn_ = new QPushButton(tr("Execute Query"), queryPane);
    subPaneQueryExecBtn_->setObjectName(QStringLiteral("catalogSubPaneQueryExecuteButton"));
    subPaneQueryExecBtn_->setProperty("primary", true);
    presetRow->addWidget(subPaneQueryExecBtn_);
    queryLayout->addLayout(presetRow);

    subPaneQueryEdit_ = new QPlainTextEdit(queryPane);
    subPaneQueryEdit_->setObjectName(QStringLiteral("catalogSubPaneQueryEdit"));
    subPaneQueryEdit_->setMaximumHeight(68);
    subPaneQueryEdit_->setPlainText(
        QStringLiteral("SELECT id, description, wholesale_cost, retail_price FROM pipes LIMIT 25"));
    queryLayout->addWidget(subPaneQueryEdit_);

    subPaneQueryStatusLabel_ = new QLabel(tr("Ready"), queryPane);
    subPaneQueryStatusLabel_->setObjectName(QStringLiteral("catalogSubPaneQueryStatusLabel"));
    subPaneQueryStatusLabel_->setProperty("role", QStringLiteral("muted"));
    queryLayout->addWidget(subPaneQueryStatusLabel_);

    subPaneQueryResultsTable_ = new QTableWidget(0, 0, queryPane);
    subPaneQueryResultsTable_->setObjectName(QStringLiteral("catalogSubPaneQueryResultsTable"));
    subPaneQueryResultsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    subPaneQueryResultsTable_->setAlternatingRowColors(true);
    subPaneQueryResultsTable_->horizontalHeader()->setStretchLastSection(true);
    subPaneQueryResultsTable_->verticalHeader()->setDefaultSectionSize(20);
    queryLayout->addWidget(subPaneQueryResultsTable_, 1);

    connect(subPaneQueryPresetCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CatalogEditorWindow::onSubPaneQueryPresetChanged);
    connect(subPaneQueryExecBtn_, &QPushButton::clicked,
            this, &CatalogEditorWindow::onQueryExecuteTriggered);

    tabs->addTab(queryPane, tr("Query"));
    tabs->setTabVisible(1, showQueryTab_);
    return tabs;
}

void CatalogEditorWindow::createCurveFitDock() {
    curveFitDock_ = new QDockWidget(tr("Curve Fit"), this);
    curveFitDock_->setObjectName(QStringLiteral("catalogCurveFitDock"));
    curveFitDock_->setAllowedAreas(Qt::RightDockWidgetArea | Qt::LeftDockWidgetArea);
    curveFitDock_->setFeatures(QDockWidget::DockWidgetClosable |
                               QDockWidget::DockWidgetMovable |
                               QDockWidget::DockWidgetFloatable);

    curveFitPanel_ = new CurveFitPanel(irrigation::core::createCurveFitter(), curveFitDock_);
    curveFitPanel_->setUnitPreset(unitPreset_);
    curveFitPanel_->setThemeMode(themeMode_);
    curveFitDock_->setWidget(curveFitPanel_);

    // Custom title bar: "Curve Fit" + [Pin / Auto-Hide] pushpin + [X] close.
    {
        auto* titleBar = new QWidget(curveFitDock_);
        titleBar->setObjectName(QStringLiteral("catalogCurveFitTitleBar"));
        auto* tl = new QHBoxLayout(titleBar);
        tl->setContentsMargins(6, 2, 2, 2);
        tl->addWidget(new QLabel(tr("Curve Fit"), titleBar), 1);
        auto* pin = new QToolButton(titleBar);
        pin->setObjectName(QStringLiteral("catalogCurveFitPinButton"));
        pin->setText(QStringLiteral("\u2022"));
        pin->setCheckable(true);
        pin->setChecked(true);
        pin->setAutoRaise(true);
        pin->setToolTip(tr("Pin (docked) / Auto-Hide (floating)"));
        connect(pin, &QToolButton::toggled, curveFitDock_, [this](bool pinned) {
            curveFitDock_->setFloating(!pinned);
        });
        tl->addWidget(pin);
        auto* close = new QToolButton(titleBar);
        close->setObjectName(QStringLiteral("catalogCurveFitCloseButton"));
        close->setText(QStringLiteral("\u00D7"));
        close->setAutoRaise(true);
        close->setToolTip(tr("Close"));
        connect(close, &QToolButton::clicked, curveFitDock_, &QDockWidget::hide);
        tl->addWidget(close);
        curveFitDock_->setTitleBarWidget(titleBar);
    }
    addDockWidget(Qt::RightDockWidgetArea, curveFitDock_);
    resizeDocks({curveFitDock_}, {315}, Qt::Horizontal);

    connect(curveFitPanel_, &CurveFitPanel::transferRequested,
            this, &CatalogEditorWindow::onCurveFitTransferRequested);
    connect(curveFitDock_, &QDockWidget::visibilityChanged,
            this, [this](bool visible) {
                if (curveFitAction_) {
                    QSignalBlocker blocker(curveFitAction_);
                    curveFitAction_->setChecked(visible);
                }
            });
}

void CatalogEditorWindow::createInspectorWidgets(QWidget* parent) {
    auto* layout = new QVBoxLayout(parent);
    layout->setContentsMargins(0, 0, 4, 0);
    layout->setSpacing(10);

    // Common item fields
    commonGroupBox_ = new QGroupBox(tr("Common Fields"), parent);
    auto* commonForm = new QFormLayout(commonGroupBox_);
    commonForm->setSpacing(6);

    idEdit_ = new QLineEdit(commonGroupBox_);
    idEdit_->setObjectName(QStringLiteral("inspectorIdEdit"));
    idEdit_->setReadOnly(true);

    descriptionEdit_ = new QLineEdit(commonGroupBox_);
    descriptionEdit_->setObjectName(QStringLiteral("inspectorDescriptionEdit"));
    descriptionEdit_->setMaxLength(40);

    warehouseCodeEdit_ = new QLineEdit(commonGroupBox_);
    warehouseCodeEdit_->setObjectName(QStringLiteral("inspectorWarehouseEdit"));
    warehouseCodeEdit_->setMaxLength(32);

    supplierCodeEdit_ = new QLineEdit(commonGroupBox_);
    supplierCodeEdit_->setObjectName(QStringLiteral("inspectorSupplierEdit"));
    supplierCodeEdit_->setMaxLength(4);

    labelEdit_ = new QLineEdit(commonGroupBox_);
    labelEdit_->setObjectName(QStringLiteral("inspectorLabelEdit"));

    usageCodeEdit_ = new QLineEdit(commonGroupBox_);
    usageCodeEdit_->setObjectName(QStringLiteral("inspectorUsageEdit"));

    wholesaleSpin_ = makeDoubleSpin(commonGroupBox_, 0.0, kMaxNumericValue, 4);
    wholesaleSpin_->setObjectName(QStringLiteral("inspectorWholesaleSpin"));

    retailSpin_ = makeDoubleSpin(commonGroupBox_, 0.0, kMaxNumericValue, 4);
    retailSpin_->setObjectName(QStringLiteral("inspectorRetailSpin"));

    sortOrderSpin_ = makeIntSpin(commonGroupBox_, 0, 999999);
    sortOrderSpin_->setObjectName(QStringLiteral("inspectorSortOrderSpin"));

    isAssemblyCheck_ = new QCheckBox(tr("Is Assembly"), commonGroupBox_);
    isAssemblyCheck_->setObjectName(QStringLiteral("inspectorIsAssemblyCheck"));

    commonForm->addRow(tr("ID:"), idEdit_);
    commonForm->addRow(tr("Description:"), descriptionEdit_);
    commonForm->addRow(tr("Warehouse Code:"), warehouseCodeEdit_);
    commonForm->addRow(tr("Supplier Code:"), supplierCodeEdit_);
    commonForm->addRow(tr("Label:"), labelEdit_);
    commonForm->addRow(tr("Usage Code:"), usageCodeEdit_);
    commonForm->addRow(tr("Wholesale Cost:"), wholesaleSpin_);
    commonForm->addRow(tr("Retail Price:"), retailSpin_);
    commonForm->addRow(tr("Sort Order:"), sortOrderSpin_);
    commonForm->addRow(QString(), isAssemblyCheck_);
    connect(isAssemblyCheck_, &QCheckBox::toggled,
            this, &CatalogEditorWindow::onIsAssemblyToggled);
    layout->addWidget(commonGroupBox_);

    // Assembly member editor (FH-P1-14a)
    assemblyGroupBox_ = new QGroupBox(tr("Assembly Members"), parent);
    assemblyGroupBox_->setObjectName(QStringLiteral("inspectorAssemblyGroupBox"));
    auto* asmLayout = new QVBoxLayout(assemblyGroupBox_);
    asmLayout->setContentsMargins(8, 8, 8, 8);
    asmLayout->setSpacing(6);

    assemblyTable_ = new QTableWidget(0, 6, assemblyGroupBox_);
    assemblyTable_->setObjectName(QStringLiteral("inspectorAssemblyTable"));
    assemblyTable_->setHorizontalHeaderLabels({
        tr("Group"),
        tr("Item ID"),
        tr("Qty"),
        tr("Usage"),
        tr("Wholesale"),
        tr("Retail"),
    });
    assemblyTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    assemblyTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    assemblyTable_->verticalHeader()->setVisible(false);
    assemblyTable_->verticalHeader()->setDefaultSectionSize(22);
    assemblyTable_->horizontalHeader()->setStretchLastSection(true);
    assemblyTable_->setMinimumHeight(130);
    connect(assemblyTable_, &QTableWidget::cellChanged,
            this, &CatalogEditorWindow::onAssemblyTableCellChanged);
    asmLayout->addWidget(assemblyTable_);

    auto* asmBtnRow = new QHBoxLayout();
    assemblyAddBtn_ = new QPushButton(tr("Add Member"), assemblyGroupBox_);
    assemblyAddBtn_->setObjectName(QStringLiteral("inspectorAssemblyAddButton"));
    assemblyRemoveBtn_ = new QPushButton(tr("Remove Member"), assemblyGroupBox_);
    assemblyRemoveBtn_->setObjectName(QStringLiteral("inspectorAssemblyRemoveButton"));
    assemblyRecalcBtn_ = new QPushButton(tr("Recalculate Price"), assemblyGroupBox_);
    assemblyRecalcBtn_->setObjectName(QStringLiteral("inspectorAssemblyRecalcButton"));
    asmBtnRow->addWidget(assemblyAddBtn_);
    asmBtnRow->addWidget(assemblyRemoveBtn_);
    asmBtnRow->addWidget(assemblyRecalcBtn_);
    asmLayout->addLayout(asmBtnRow);

    connect(assemblyAddBtn_, &QPushButton::clicked,
            this, &CatalogEditorWindow::onAssemblyAddMemberClicked);
    connect(assemblyRemoveBtn_, &QPushButton::clicked,
            this, &CatalogEditorWindow::onAssemblyRemoveMemberClicked);
    connect(assemblyRecalcBtn_, &QPushButton::clicked,
            this, &CatalogEditorWindow::onAssemblyRecalcPriceClicked);

    assemblyGroupBox_->setVisible(false);
    layout->addWidget(assemblyGroupBox_);

    // Group-specific stacked widget
    auto* specificBox = new QGroupBox(tr("Group-Specific Properties"), parent);
    auto* specificOuter = new QVBoxLayout(specificBox);
    specificOuter->setContentsMargins(8, 8, 8, 8);
    specificStack_ = new QStackedWidget(specificBox);

    // PageEmpty (0)
    auto* emptyPage = new QWidget(specificStack_);
    auto* emptyLayout = new QVBoxLayout(emptyPage);
    auto* emptyLabel = new QLabel(tr("Select an item to inspect and edit its properties."),
                                  emptyPage);
    emptyLabel->setProperty("role", QStringLiteral("muted"));
    emptyLabel->setWordWrap(true);
    emptyLayout->addWidget(emptyLabel);
    emptyLayout->addStretch(1);
    specificStack_->addWidget(emptyPage);

    // PagePipes (1)
    auto* pipesPage = new QWidget(specificStack_);
    auto* pipesForm = new QFormLayout(pipesPage);
    pipeTypeEdit_ = new QLineEdit(pipesPage);
    pipeTypeEdit_->setMaxLength(4);
    pipePriceBasisCombo_ = new QComboBox(pipesPage);
    pipePriceBasisCombo_->setObjectName(QStringLiteral("inspectorPipePriceBasisCombo"));
    pipePriceBasisCombo_->addItem(tr("Per Length (per_length)"),
                                  static_cast<int>(PriceBasis::PerLength));
    pipePriceBasisCombo_->addItem(tr("Per Roll (per_roll)"),
                                  static_cast<int>(PriceBasis::PerRoll));
    pipeNomDiamLabel_ = new QLabel(tr("Nominal Diameter:"), pipesPage);
    pipeNomDiamSpin_ = makeDoubleSpin(pipesPage, 0.0, kMaxNumericValue, 4);
    pipeNomDiamSpin_->setObjectName(QStringLiteral("inspectorPipeNomDiamSpin"));
    pipeActDiamLabel_ = new QLabel(tr("Actual Diameter:"), pipesPage);
    pipeActDiamSpin_ = makeDoubleSpin(pipesPage, 0.0, kMaxNumericValue, 4);
    pipeActDiamSpin_->setObjectName(QStringLiteral("inspectorPipeActDiamSpin"));
    pipeRoughnessSpin_ = makeDoubleSpin(pipesPage, 0.0, 1000.0, 2);
    pipeAllowPressureLabel_ = new QLabel(tr("Allowable Pressure:"), pipesPage);
    pipeAllowPressureSpin_ = makeDoubleSpin(pipesPage, 0.0, kMaxNumericValue, 4);
    pipeAllowPressureSpin_->setObjectName(QStringLiteral("inspectorPipeAllowPressureSpin"));
    pipesForm->addRow(tr("Pipe Type:"), pipeTypeEdit_);
    pipesForm->addRow(tr("Price Basis:"), pipePriceBasisCombo_);
    pipesForm->addRow(pipeNomDiamLabel_, pipeNomDiamSpin_);
    pipesForm->addRow(pipeActDiamLabel_, pipeActDiamSpin_);
    pipesForm->addRow(tr("Roughness (C):"), pipeRoughnessSpin_);
    pipesForm->addRow(pipeAllowPressureLabel_, pipeAllowPressureSpin_);
    specificStack_->addWidget(pipesPage);

    // PageTapes (2) — M13 / FQHelp Fig 3-8
    auto* tapesPage = new QWidget(specificStack_);
    auto* tapesForm = new QFormLayout(tapesPage);
    tapeTypeEdit_ = new QLineEdit(tapesPage);
    tapeTypeEdit_->setObjectName(QStringLiteral("inspectorTapeTypeEdit"));
    tapeTypeEdit_->setMaxLength(4);
    tapePriceBasisCombo_ = new QComboBox(tapesPage);
    tapePriceBasisCombo_->setObjectName(QStringLiteral("inspectorTapePriceBasisCombo"));
    tapePriceBasisCombo_->addItem(tr("Per Length (per_length)"),
                                  static_cast<int>(PriceBasis::PerLength));
    tapePriceBasisCombo_->addItem(tr("Per Roll (per_roll)"),
                                  static_cast<int>(PriceBasis::PerRoll));
    tapeCovSpin_ = makeDoubleSpin(tapesPage, 0.0, 1.0, 4);
    tapeCovSpin_->setObjectName(QStringLiteral("inspectorTapeCovSpin"));
    tapeNomDiamLabel_ = new QLabel(tr("Nominal Diameter:"), tapesPage);
    tapeNomDiamSpin_ = makeDoubleSpin(tapesPage, 0.0, kMaxNumericValue, 3);
    tapeNomDiamSpin_->setObjectName(QStringLiteral("inspectorTapeNomDiamSpin"));
    tapeActDiamLabel_ = new QLabel(tr("Actual Diameter:"), tapesPage);
    tapeActDiamSpin_ = makeDoubleSpin(tapesPage, 0.0, kMaxNumericValue, 3);
    tapeActDiamSpin_->setObjectName(QStringLiteral("inspectorTapeActDiamSpin"));
    tapeRoughnessSpin_ = makeDoubleSpin(tapesPage, 0.0, 1000.0, 2);
    tapeRoughnessSpin_->setObjectName(QStringLiteral("inspectorTapeRoughnessSpin"));
    tapeAllowPressureLabel_ = new QLabel(tr("Allowable Pressure:"), tapesPage);
    tapeAllowPressureSpin_ = makeDoubleSpin(tapesPage, 0.0, kMaxNumericValue, 3);
    tapeAllowPressureSpin_->setObjectName(QStringLiteral("inspectorTapeAllowPressureSpin"));
    tapeDefaultInletPLabel_ = new QLabel(tr("Default Inlet Pressure:"), tapesPage);
    tapeDefaultInletPSpin_ = makeDoubleSpin(tapesPage, 0.0, kMaxNumericValue, 3);
    tapeDefaultInletPSpin_->setObjectName(QStringLiteral("inspectorTapeDefaultInletPSpin"));
    tapeMinPLabel_ = new QLabel(tr("Min Pressure:"), tapesPage);
    tapeMinPSpin_ = makeDoubleSpin(tapesPage, 0.0, kMaxNumericValue, 3);
    tapeMinPSpin_->setObjectName(QStringLiteral("inspectorTapeMinPSpin"));
    tapeMaxPLabel_ = new QLabel(tr("Max Pressure:"), tapesPage);
    tapeMaxPSpin_ = makeDoubleSpin(tapesPage, 0.0, kMaxNumericValue, 3);
    tapeMaxPSpin_->setObjectName(QStringLiteral("inspectorTapeMaxPSpin"));
    tapeZoneTolAboveSpin_ = makeDoubleSpin(tapesPage, 0.0, 100.0, 2);
    tapeZoneTolAboveSpin_->setObjectName(QStringLiteral("inspectorTapeZoneTolAboveSpin"));
    tapeZoneTolBelowSpin_ = makeDoubleSpin(tapesPage, 0.0, 100.0, 2);
    tapeZoneTolBelowSpin_->setObjectName(QStringLiteral("inspectorTapeZoneTolBelowSpin"));
    tapeNominalSdrSpin_ = makeDoubleSpin(tapesPage, 0.0, kMaxNumericValue, 2);
    tapeNominalSdrSpin_->setObjectName(QStringLiteral("inspectorTapeNominalSdrSpin"));
    tapeUseIterationCheck_ = new QCheckBox(tr("Use Iteration Method"), tapesPage);
    tapeUseIterationCheck_->setObjectName(QStringLiteral("inspectorTapeUseIterationCheck"));
    tapeEmitterKSpin_ = makeDoubleSpin(tapesPage, 0.0, kMaxNumericValue, 6);
    tapeEmitterKSpin_->setObjectName(QStringLiteral("inspectorTapeEmitterKSpin"));
    tapeEmitterNSpin_ = makeDoubleSpin(tapesPage, 0.0, 5.0, 4);
    tapeEmitterNSpin_->setObjectName(QStringLiteral("inspectorTapeEmitterNSpin"));
    tapeEmitterKdSpin_ = makeDoubleSpin(tapesPage, 0.0, 2.0, 4);
    tapeEmitterKdSpin_->setObjectName(QStringLiteral("inspectorTapeEmitterKdSpin"));
    tapeEmitterSpacingLabel_ = new QLabel(tr("Emitter Spacing:"), tapesPage);
    tapeEmitterSpacingSpin_ = makeDoubleSpin(tapesPage, 0.0, kMaxNumericValue, 4);
    tapeEmitterSpacingSpin_->setObjectName(QStringLiteral("inspectorTapeEmitterSpacingSpin"));
    tapeLegacyConstSpin_ = makeDoubleSpin(tapesPage, -kMaxNumericValue, kMaxNumericValue, 6);
    tapeLegacyConstSpin_->setObjectName(QStringLiteral("inspectorTapeLegacyConstSpin"));
    tapeLegacyLenSpin_ = makeDoubleSpin(tapesPage, -kMaxNumericValue, kMaxNumericValue, 6);
    tapeLegacyLenSpin_->setObjectName(QStringLiteral("inspectorTapeLegacyLenSpin"));
    tapeLegacyPressSpin_ = makeDoubleSpin(tapesPage, -kMaxNumericValue, kMaxNumericValue, 6);
    tapeLegacyPressSpin_->setObjectName(QStringLiteral("inspectorTapeLegacyPressSpin"));
    tapeLegacySlopeSpin_ = makeDoubleSpin(tapesPage, -kMaxNumericValue, kMaxNumericValue, 6);
    tapeLegacySlopeSpin_->setObjectName(QStringLiteral("inspectorTapeLegacySlopeSpin"));

    tapesForm->addRow(tr("Pipe Type:"), tapeTypeEdit_);
    tapesForm->addRow(tr("Price Basis:"), tapePriceBasisCombo_);
    tapesForm->addRow(tr("COV:"), tapeCovSpin_);
    tapesForm->addRow(tapeNomDiamLabel_, tapeNomDiamSpin_);
    tapesForm->addRow(tapeActDiamLabel_, tapeActDiamSpin_);
    tapesForm->addRow(tr("Roughness (C):"), tapeRoughnessSpin_);
    tapesForm->addRow(tapeAllowPressureLabel_, tapeAllowPressureSpin_);
    tapesForm->addRow(tapeDefaultInletPLabel_, tapeDefaultInletPSpin_);
    tapesForm->addRow(tapeMinPLabel_, tapeMinPSpin_);
    tapesForm->addRow(tapeMaxPLabel_, tapeMaxPSpin_);
    tapesForm->addRow(tr("Zone Tol Above (%):"), tapeZoneTolAboveSpin_);
    tapesForm->addRow(tr("Zone Tol Below (%):"), tapeZoneTolBelowSpin_);
    tapesForm->addRow(tr("Nominal SDR (L/h/100m):"), tapeNominalSdrSpin_);
    tapesForm->addRow(QString(), tapeUseIterationCheck_);
    tapesForm->addRow(tr("Emitter Constant K:"), tapeEmitterKSpin_);
    tapesForm->addRow(tr("Emitter Index n:"), tapeEmitterNSpin_);
    tapesForm->addRow(tr("Emitter Barb Factor Kd:"), tapeEmitterKdSpin_);
    tapesForm->addRow(tapeEmitterSpacingLabel_, tapeEmitterSpacingSpin_);
    tapesForm->addRow(tr("Legacy Constant:"), tapeLegacyConstSpin_);
    tapesForm->addRow(tr("Legacy Length Factor:"), tapeLegacyLenSpin_);
    tapesForm->addRow(tr("Legacy Pressure Factor:"), tapeLegacyPressSpin_);
    tapesForm->addRow(tr("Legacy Slope Factor:"), tapeLegacySlopeSpin_);
    specificStack_->addWidget(tapesPage);

    // PageValves (3)
    auto* valvesPage = new QWidget(specificStack_);
    auto* valvesForm = new QFormLayout(valvesPage);
    valveKSpin_ = makeDoubleSpin(valvesPage, -kMaxNumericValue, kMaxNumericValue, 6);
    valveNSpin_ = makeDoubleSpin(valvesPage, -kMaxNumericValue, kMaxNumericValue, 6);
    valveCSpin_ = makeDoubleSpin(valvesPage, -kMaxNumericValue, kMaxNumericValue, 6);
    valveMinFlowLabel_ = new QLabel(tr("Min Flow:"), valvesPage);
    valveMinFlowSpin_ = makeDoubleSpin(valvesPage, 0.0, kMaxNumericValue, 3);
    valveMaxFlowLabel_ = new QLabel(tr("Max Flow:"), valvesPage);
    valveMaxFlowSpin_ = makeDoubleSpin(valvesPage, 0.0, kMaxNumericValue, 3);
    valvesForm->addRow(tr("Headloss K:"), valveKSpin_);
    valvesForm->addRow(tr("Headloss n:"), valveNSpin_);
    valvesForm->addRow(tr("Headloss C:"), valveCSpin_);
    valvesForm->addRow(valveMinFlowLabel_, valveMinFlowSpin_);
    valvesForm->addRow(valveMaxFlowLabel_, valveMaxFlowSpin_);
    specificStack_->addWidget(valvesPage);

    // PageOtherHydraulics (3)
    auto* otherHydPage = new QWidget(specificStack_);
    auto* otherHydForm = new QFormLayout(otherHydPage);
    otherHydFittingTypeEdit_ = new QLineEdit(otherHydPage);
    otherHydKSpin_ = makeDoubleSpin(otherHydPage, -kMaxNumericValue, kMaxNumericValue, 6);
    otherHydNSpin_ = makeDoubleSpin(otherHydPage, -kMaxNumericValue, kMaxNumericValue, 6);
    otherHydCSpin_ = makeDoubleSpin(otherHydPage, -kMaxNumericValue, kMaxNumericValue, 6);
    otherHydMinFlowLabel_ = new QLabel(tr("Min Flow:"), otherHydPage);
    otherHydMinFlowSpin_ = makeDoubleSpin(otherHydPage, 0.0, kMaxNumericValue, 3);
    otherHydMaxFlowLabel_ = new QLabel(tr("Max Flow:"), otherHydPage);
    otherHydMaxFlowSpin_ = makeDoubleSpin(otherHydPage, 0.0, kMaxNumericValue, 3);
    otherHydForm->addRow(tr("Fitting Type:"), otherHydFittingTypeEdit_);
    otherHydForm->addRow(tr("Headloss K:"), otherHydKSpin_);
    otherHydForm->addRow(tr("Headloss n:"), otherHydNSpin_);
    otherHydForm->addRow(tr("Headloss C:"), otherHydCSpin_);
    otherHydForm->addRow(otherHydMinFlowLabel_, otherHydMinFlowSpin_);
    otherHydForm->addRow(otherHydMaxFlowLabel_, otherHydMaxFlowSpin_);
    specificStack_->addWidget(otherHydPage);

    // PagePumps (4)
    auto* pumpsPage = new QWidget(specificStack_);
    auto* pumpsForm = new QFormLayout(pumpsPage);
    pumpASpin_ = makeDoubleSpin(pumpsPage, -kMaxNumericValue, kMaxNumericValue, 6);
    pumpBSpin_ = makeDoubleSpin(pumpsPage, -kMaxNumericValue, kMaxNumericValue, 6);
    pumpCSpin_ = makeDoubleSpin(pumpsPage, -kMaxNumericValue, kMaxNumericValue, 6);
    pumpMinFlowLabel_ = new QLabel(tr("Min Flow:"), pumpsPage);
    pumpMinFlowSpin_ = makeDoubleSpin(pumpsPage, 0.0, kMaxNumericValue, 3);
    pumpMaxFlowLabel_ = new QLabel(tr("Max Flow:"), pumpsPage);
    pumpMaxFlowSpin_ = makeDoubleSpin(pumpsPage, 0.0, kMaxNumericValue, 3);
    pumpsForm->addRow(tr("Curve A:"), pumpASpin_);
    pumpsForm->addRow(tr("Curve B:"), pumpBSpin_);
    pumpsForm->addRow(tr("Curve C:"), pumpCSpin_);
    pumpsForm->addRow(pumpMinFlowLabel_, pumpMinFlowSpin_);
    pumpsForm->addRow(pumpMaxFlowLabel_, pumpMaxFlowSpin_);
    specificStack_->addWidget(pumpsPage);

    // PageOutlets (5)
    auto* outletsPage = new QWidget(specificStack_);
    auto* outletsForm = new QFormLayout(outletsPage);
    outletArcTypeCombo_ = new QComboBox(outletsPage);
    outletArcTypeCombo_->setObjectName(QStringLiteral("inspectorOutletArcTypeCombo"));
    outletArcTypeCombo_->addItem(tr("Fixed"), static_cast<int>(OutletArcType::Fixed));
    outletArcTypeCombo_->addItem(tr("Variable"), static_cast<int>(OutletArcType::Variable));
    outletArcTypeCombo_->addItem(tr("Matched"), static_cast<int>(OutletArcType::Matched));
    outletArcTypeCombo_->addItem(tr("Demand Point"),
                                 static_cast<int>(OutletArcType::DemandPoint));
    outletDefaultNozzleCombo_ = new QComboBox(outletsPage);
    outletDefaultNozzleCombo_->setObjectName(
        QStringLiteral("inspectorOutletDefaultNozzleCombo"));
    outletDefaultPressureLabel_ = new QLabel(tr("Default Pressure:"), outletsPage);
    outletDefaultPressureSpin_ = makeDoubleSpin(outletsPage, 0.0, kMaxNumericValue, 4);
    outletDefaultPressureSpin_->setObjectName(
        QStringLiteral("inspectorOutletDefaultPressureSpin"));
    outletDefaultFlowLabel_ = new QLabel(tr("Default Flow:"), outletsPage);
    outletDefaultFlowSpin_ = makeDoubleSpin(outletsPage, 0.0, kMaxNumericValue, 4);
    outletDefaultFlowSpin_->setObjectName(QStringLiteral("inspectorOutletDefaultFlowSpin"));
    outletDefaultArcSpin_ = makeDoubleSpin(outletsPage, 0.0, 360.0, 1);
    outletDefaultArcSpin_->setObjectName(QStringLiteral("inspectorOutletDefaultArcSpin"));
    outletFlowTolAboveSpin_ = makeDoubleSpin(outletsPage, 0.0, 1000.0, 2);
    outletFlowTolAboveSpin_->setObjectName(QStringLiteral("inspectorOutletFlowTolAboveSpin"));
    outletFlowTolBelowSpin_ = makeDoubleSpin(outletsPage, 0.0, 100.0, 2);
    outletFlowTolBelowSpin_->setObjectName(QStringLiteral("inspectorOutletFlowTolBelowSpin"));
    outletPressTolAboveSpin_ = makeDoubleSpin(outletsPage, 0.0, 1000.0, 2);
    outletPressTolAboveSpin_->setObjectName(QStringLiteral("inspectorOutletPressTolAboveSpin"));
    outletPressTolBelowSpin_ = makeDoubleSpin(outletsPage, 0.0, 100.0, 2);
    outletPressTolBelowSpin_->setObjectName(QStringLiteral("inspectorOutletPressTolBelowSpin"));

    outletLinkedNozzlesList_ = new QListWidget(outletsPage);
    outletLinkedNozzlesList_->setObjectName(
        QStringLiteral("inspectorOutletLinkedNozzlesList"));
    outletLinkedNozzlesList_->setMinimumHeight(80);
    outletLinkNozzleCombo_ = new QComboBox(outletsPage);
    outletLinkNozzleCombo_->setObjectName(QStringLiteral("inspectorOutletLinkNozzleCombo"));
    outletAddLinkedNozzleBtn_ = new QPushButton(tr("Link"), outletsPage);
    outletAddLinkedNozzleBtn_->setObjectName(
        QStringLiteral("inspectorOutletAddLinkedNozzleButton"));
    outletRemoveLinkedNozzleBtn_ = new QPushButton(tr("Unlink"), outletsPage);
    outletRemoveLinkedNozzleBtn_->setObjectName(
        QStringLiteral("inspectorOutletRemoveLinkedNozzleButton"));
    connect(outletAddLinkedNozzleBtn_, &QPushButton::clicked,
            this, &CatalogEditorWindow::onOutletAddLinkedNozzleClicked);
    connect(outletRemoveLinkedNozzleBtn_, &QPushButton::clicked,
            this, &CatalogEditorWindow::onOutletRemoveLinkedNozzleClicked);

    outletsForm->addRow(tr("Arc Type:"), outletArcTypeCombo_);
    outletsForm->addRow(tr("Default Nozzle ID:"), outletDefaultNozzleCombo_);
    outletsForm->addRow(outletDefaultPressureLabel_, outletDefaultPressureSpin_);
    outletsForm->addRow(outletDefaultFlowLabel_, outletDefaultFlowSpin_);
    outletsForm->addRow(tr("Default Arc (deg):"), outletDefaultArcSpin_);
    outletsForm->addRow(tr("Flow Tol Above (%):"), outletFlowTolAboveSpin_);
    outletsForm->addRow(tr("Flow Tol Below (%):"), outletFlowTolBelowSpin_);
    outletsForm->addRow(tr("Pressure Tol Above (%):"), outletPressTolAboveSpin_);
    outletsForm->addRow(tr("Pressure Tol Below (%):"), outletPressTolBelowSpin_);
    outletsForm->addRow(tr("Linked Nozzles:"), outletLinkedNozzlesList_);
    auto* linkRow = new QHBoxLayout();
    linkRow->addWidget(outletLinkNozzleCombo_, 1);
    linkRow->addWidget(outletAddLinkedNozzleBtn_);
    linkRow->addWidget(outletRemoveLinkedNozzleBtn_);
    outletsForm->addRow(QString(), linkRow);
    specificStack_->addWidget(outletsPage);

    // PageNozzles (6)
    auto* nozzlesPage = new QWidget(specificStack_);
    auto* nozzlesForm = new QFormLayout(nozzlesPage);
    nozzleKSpin_ = makeDoubleSpin(nozzlesPage, -kMaxNumericValue, kMaxNumericValue, 6);
    nozzleNSpin_ = makeDoubleSpin(nozzlesPage, -kMaxNumericValue, kMaxNumericValue, 6);
    nozzleCovSpin_ = makeDoubleSpin(nozzlesPage, 0.0, kMaxNumericValue, 4);
    nozzleRadiusASpin_ = makeDoubleSpin(nozzlesPage, -kMaxNumericValue, kMaxNumericValue, 6);
    nozzleRadiusBSpin_ = makeDoubleSpin(nozzlesPage, -kMaxNumericValue, kMaxNumericValue, 6);
    nozzleArcSpin_ = makeDoubleSpin(nozzlesPage, 0.0, 360.0, 1);
    nozzleMinPLabel_ = new QLabel(tr("Min Pressure:"), nozzlesPage);
    nozzleMinPSpin_ = makeDoubleSpin(nozzlesPage, 0.0, kMaxNumericValue, 3);
    nozzleMaxPLabel_ = new QLabel(tr("Max Pressure:"), nozzlesPage);
    nozzleMaxPSpin_ = makeDoubleSpin(nozzlesPage, 0.0, kMaxNumericValue, 3);
    nozzlesForm->addRow(tr("Flow K:"), nozzleKSpin_);
    nozzlesForm->addRow(tr("Flow n:"), nozzleNSpin_);
    nozzlesForm->addRow(tr("COV:"), nozzleCovSpin_);
    nozzlesForm->addRow(tr("Radius Eq A:"), nozzleRadiusASpin_);
    nozzlesForm->addRow(tr("Radius Eq B:"), nozzleRadiusBSpin_);
    nozzlesForm->addRow(tr("Arc (deg):"), nozzleArcSpin_);
    nozzlesForm->addRow(nozzleMinPLabel_, nozzleMinPSpin_);
    nozzlesForm->addRow(nozzleMaxPLabel_, nozzleMaxPSpin_);
    specificStack_->addWidget(nozzlesPage);

    // PageOutletConnectors (7)
    auto* connPage = new QWidget(specificStack_);
    auto* connForm = new QFormLayout(connPage);
    connHeightLabel_ = new QLabel(tr("Height Above Ground:"), connPage);
    connHeightSpin_ = makeDoubleSpin(connPage, -100.0, 100.0, 4);
    connHeightSpin_->setObjectName(QStringLiteral("inspectorConnHeightSpin"));
    connEquivDiamLabel_ = new QLabel(tr("Equiv Length Diam:"), connPage);
    connEquivDiamSpin_ = makeDoubleSpin(connPage, 0.0, kMaxNumericValue, 4);
    connHlEquivLenLabel_ = new QLabel(tr("HL Equiv Length:"), connPage);
    connHlEquivLenSpin_ = makeDoubleSpin(connPage, 0.0, kMaxNumericValue, 4);
    connForm->addRow(connHeightLabel_, connHeightSpin_);
    connForm->addRow(connEquivDiamLabel_, connEquivDiamSpin_);
    connForm->addRow(connHlEquivLenLabel_, connHlEquivLenSpin_);
    specificStack_->addWidget(connPage);

    // PageLateralTakeOffs (8)
    auto* ltoPage = new QWidget(specificStack_);
    auto* ltoForm = new QFormLayout(ltoPage);
    ltoMajorPipeTypeEdit_ = new QLineEdit(ltoPage);
    ltoMajorPipeTypeEdit_->setMaxLength(4);
    ltoMinSubmainDiamLabel_ = new QLabel(tr("Min Submain Diam:"), ltoPage);
    ltoMinSubmainDiamSpin_ = makeDoubleSpin(ltoPage, 0.0, kMaxNumericValue, 3);
    ltoLateralDiamLabel_ = new QLabel(tr("Lateral Diam:"), ltoPage);
    ltoLateralDiamSpin_ = makeDoubleSpin(ltoPage, 0.0, kMaxNumericValue, 3);
    ltoForm->addRow(tr("Major Pipe Type:"), ltoMajorPipeTypeEdit_);
    ltoForm->addRow(ltoMinSubmainDiamLabel_, ltoMinSubmainDiamSpin_);
    ltoForm->addRow(ltoLateralDiamLabel_, ltoLateralDiamSpin_);
    specificStack_->addWidget(ltoPage);

    // PagePortSummary (9)
    auto* portPage = new QWidget(specificStack_);
    auto* portLayout = new QVBoxLayout(portPage);
    portSummaryLabel_ = new QLabel(portPage);
    portSummaryLabel_->setProperty("role", QStringLiteral("mono"));
    portSummaryLabel_->setWordWrap(true);
    portLayout->addWidget(portSummaryLabel_);
    portLayout->addStretch(1);
    specificStack_->addWidget(portPage);

    // PageElbows (10)
    auto* elbowsPage = new QWidget(specificStack_);
    auto* elbowsForm = new QFormLayout(elbowsPage);
    elbowAngleSpin_ = makeDoubleSpin(elbowsPage, 0.0, 360.0, 2);
    elbowsForm->addRow(tr("Bend Angle (deg):"), elbowAngleSpin_);
    specificStack_->addWidget(elbowsPage);

    // PageWires (11)
    auto* wiresPage = new QWidget(specificStack_);
    auto* wiresForm = new QFormLayout(wiresPage);
    wireTypeEdit_ = new QLineEdit(wiresPage);
    wireTypeEdit_->setMaxLength(3);
    wireSizeSpin_ = makeDoubleSpin(wiresPage, 0.0, kMaxNumericValue, 3);
    wireResistanceSpin_ = makeDoubleSpin(wiresPage, 0.0, kMaxNumericValue, 6);
    wireVoltageSpin_ = makeDoubleSpin(wiresPage, 0.0, kMaxNumericValue, 2);
    wiresForm->addRow(tr("Wire Type:"), wireTypeEdit_);
    wiresForm->addRow(tr("Nominal Size:"), wireSizeSpin_);
    wiresForm->addRow(tr("Resistance:"), wireResistanceSpin_);
    wiresForm->addRow(tr("Voltage Rating:"), wireVoltageSpin_);
    specificStack_->addWidget(wiresPage);

    // PageControllers (12)
    auto* ctrlPage = new QWidget(specificStack_);
    auto* ctrlForm = new QFormLayout(ctrlPage);
    controllerStationsSpin_ = makeIntSpin(ctrlPage, 0, 10000);
    ctrlForm->addRow(tr("Station Count:"), controllerStationsSpin_);
    specificStack_->addWidget(ctrlPage);

    // PageLights (13)
    auto* lightsPage = new QWidget(specificStack_);
    auto* lightsForm = new QFormLayout(lightsPage);
    lightRatingWSpin_ = makeDoubleSpin(lightsPage, 0.0, kMaxNumericValue, 2);
    lightVoltageVSpin_ = makeDoubleSpin(lightsPage, 0.0, kMaxNumericValue, 2);
    lightVoltTolAboveSpin_ = makeDoubleSpin(lightsPage, 0.0, 100.0, 2);
    lightVoltTolBelowSpin_ = makeDoubleSpin(lightsPage, 0.0, 100.0, 2);
    lightsForm->addRow(tr("Rating (W):"), lightRatingWSpin_);
    lightsForm->addRow(tr("Nominal Voltage (V):"), lightVoltageVSpin_);
    lightsForm->addRow(tr("Volt Tol Above (%):"), lightVoltTolAboveSpin_);
    lightsForm->addRow(tr("Volt Tol Below (%):"), lightVoltTolBelowSpin_);
    specificStack_->addWidget(lightsPage);

    // PageOtherElectrics (14)
    auto* otherElecPage = new QWidget(specificStack_);
    auto* otherElecForm = new QFormLayout(otherElecPage);
    otherElecRatingWSpin_ = makeDoubleSpin(otherElecPage, 0.0, kMaxNumericValue, 2);
    otherElecVoltageVSpin_ = makeDoubleSpin(otherElecPage, 0.0, kMaxNumericValue, 2);
    otherElecForm->addRow(tr("Rating (W):"), otherElecRatingWSpin_);
    otherElecForm->addRow(tr("Voltage (V):"), otherElecVoltageVSpin_);
    specificStack_->addWidget(otherElecPage);

    // PageMiscellaneous (15)
    auto* miscPage = new QWidget(specificStack_);
    auto* miscForm = new QFormLayout(miscPage);
    miscSize1Label_ = new QLabel(tr("Size 1:"), miscPage);
    miscSize1Spin_ = makeDoubleSpin(miscPage, 0.0, kMaxNumericValue, 3);
    miscSize2Label_ = new QLabel(tr("Size 2:"), miscPage);
    miscSize2Spin_ = makeDoubleSpin(miscPage, 0.0, kMaxNumericValue, 3);
    miscForm->addRow(miscSize1Label_, miscSize1Spin_);
    miscForm->addRow(miscSize2Label_, miscSize2Spin_);
    specificStack_->addWidget(miscPage);

    // PagePipeFittingMatch (16)
    auto* pfmPage = new QWidget(specificStack_);
    auto* pfmForm = new QFormLayout(pfmPage);
    pfmPipeTypeEdit_ = new QLineEdit(pfmPage);
    pfmPipeTypeEdit_->setObjectName(QStringLiteral("inspectorPfmPipeTypeEdit"));
    pfmPipeTypeEdit_->setMaxLength(4);
    pfmGenderCombo_ = new QComboBox(pfmPage);
    pfmGenderCombo_->setObjectName(QStringLiteral("inspectorPfmGenderCombo"));
    pfmGenderCombo_->addItem(tr("None"), static_cast<int>(ConnectionGender::None));
    pfmGenderCombo_->addItem(tr("Male"), static_cast<int>(ConnectionGender::Male));
    pfmGenderCombo_->addItem(tr("Female"), static_cast<int>(ConnectionGender::Female));
    pfmConnTypeEdit_ = new QLineEdit(pfmPage);
    pfmConnTypeEdit_->setObjectName(QStringLiteral("inspectorPfmConnTypeEdit"));
    pfmConnTypeEdit_->setMaxLength(1);
    pfmFittingTypeEdit_ = new QLineEdit(pfmPage);
    pfmFittingTypeEdit_->setObjectName(QStringLiteral("inspectorPfmFittingTypeEdit"));
    pfmFittingTypeEdit_->setMaxLength(4);
    pfmMaxAngleSpin_ = makeDoubleSpin(pfmPage, 0.0, 360.0, 2);
    pfmExtraPctSpin_ = makeDoubleSpin(pfmPage, 0.0, 1000.0, 2);
    pfmRoundingLabel_ = new QLabel(tr("Rounding:"), pfmPage);
    pfmRoundingSpin_ = makeDoubleSpin(pfmPage, 0.0, kMaxNumericValue, 3);
    pfmRollLenLabel_ = new QLabel(tr("Roll Length:"), pfmPage);
    pfmRollLenSpin_ = makeDoubleSpin(pfmPage, 0.0, kMaxNumericValue, 3);
    pfmForm->addRow(tr("Pipe Type:"), pfmPipeTypeEdit_);
    pfmForm->addRow(tr("Gender:"), pfmGenderCombo_);
    pfmForm->addRow(tr("Conn Type:"), pfmConnTypeEdit_);
    pfmForm->addRow(tr("Fitting Type:"), pfmFittingTypeEdit_);
    pfmForm->addRow(tr("Max Angle (deg):"), pfmMaxAngleSpin_);
    pfmForm->addRow(tr("Extra Allowance (%):"), pfmExtraPctSpin_);
    pfmForm->addRow(pfmRoundingLabel_, pfmRoundingSpin_);
    pfmForm->addRow(pfmRollLenLabel_, pfmRollLenSpin_);
    specificStack_->addWidget(pfmPage);

    // PageSupplierMultiplier (17)
    auto* supPage = new QWidget(specificStack_);
    auto* supForm = new QFormLayout(supPage);
    supCodeEdit_ = new QLineEdit(supPage);
    supCodeEdit_->setObjectName(QStringLiteral("inspectorSupCodeEdit"));
    supCodeEdit_->setMaxLength(4);
    supDescEdit_ = new QLineEdit(supPage);
    supDescEdit_->setObjectName(QStringLiteral("inspectorSupDescEdit"));
    supBasePriceCombo_ = new QComboBox(supPage);
    supBasePriceCombo_->addItem(tr("Wholesale"), static_cast<int>(BasePriceType::Wholesale));
    supBasePriceCombo_->addItem(tr("Retail"), static_cast<int>(BasePriceType::Retail));
    supMultASpin_ = makeDoubleSpin(supPage, 0.0, 1000.0, 4);
    supMultBCheck_ = new QCheckBox(tr("Enable B"), supPage);
    supMultBSpin_ = makeDoubleSpin(supPage, 0.0, 1000.0, 4);
    supMultCCheck_ = new QCheckBox(tr("Enable C"), supPage);
    supMultCSpin_ = makeDoubleSpin(supPage, 0.0, 1000.0, 4);
    supMultDCheck_ = new QCheckBox(tr("Enable D"), supPage);
    supMultDSpin_ = makeDoubleSpin(supPage, 0.0, 1000.0, 4);
    supForm->addRow(tr("Supplier Code:"), supCodeEdit_);
    supForm->addRow(tr("Description:"), supDescEdit_);
    supForm->addRow(tr("Base Price:"), supBasePriceCombo_);
    supForm->addRow(tr("Multiplier A:"), supMultASpin_);
    supForm->addRow(supMultBCheck_, supMultBSpin_);
    supForm->addRow(supMultCCheck_, supMultCSpin_);
    supForm->addRow(supMultDCheck_, supMultDSpin_);
    specificStack_->addWidget(supPage);

    specificOuter->addWidget(specificStack_);
    layout->addWidget(specificBox);

    // Editable Connection Ports section (FH-P1-14b, all 10 port-bearing groups incl. Cross Major/Minor)
    connectionPortsBox_ = new QGroupBox(tr("Connection Ports"), parent);
    connectionPortsBox_->setObjectName(QStringLiteral("inspectorPortsGroupBox"));
    auto* portsLayout = new QVBoxLayout(connectionPortsBox_);
    portsLayout->setContentsMargins(8, 8, 8, 8);
    portsLayout->setSpacing(6);
    createPortEditorGroup(port1_, tr("Inlet Port"), QStringLiteral("inspectorPort1"),
                          connectionPortsBox_);
    createPortEditorGroup(port2_, tr("Outlet Port"), QStringLiteral("inspectorPort2"),
                          connectionPortsBox_);
    portsLayout->addWidget(port1_.box);
    portsLayout->addWidget(port2_.box);
    connectionPortsBox_->setVisible(false);
    layout->addWidget(connectionPortsBox_);

    layout->addStretch(1);
}

void CatalogEditorWindow::createPortEditorGroup(PortEditorWidgets& w,
                                                const QString& title,
                                                const QString& prefix,
                                                QWidget* parent) {
    w.box = new QGroupBox(title, parent);
    w.box->setObjectName(prefix + QStringLiteral("Box"));
    auto* form = new QFormLayout(w.box);
    form->setSpacing(4);

    w.matchingCodeEdit = new QLineEdit(w.box);
    w.matchingCodeEdit->setObjectName(prefix + QStringLiteral("CodeEdit"));
    w.matchingCodeEdit->setMaxLength(4);
    w.matchingCodeEdit->setPlaceholderText(tr("e.g. PVC or NONE"));

    w.genderCombo = new QComboBox(w.box);
    w.genderCombo->setObjectName(prefix + QStringLiteral("GenderCombo"));
    w.genderCombo->addItem(tr("None"), static_cast<int>(ConnectionGender::None));
    w.genderCombo->addItem(tr("Male"), static_cast<int>(ConnectionGender::Male));
    w.genderCombo->addItem(tr("Female"), static_cast<int>(ConnectionGender::Female));

    w.connTypeEdit = new QLineEdit(w.box);
    w.connTypeEdit->setObjectName(prefix + QStringLiteral("TypeEdit"));
    w.connTypeEdit->setMaxLength(4);
    w.connTypeEdit->setPlaceholderText(tr("S / T / B / F"));

    w.nomDiamLabel = new QLabel(tr("Nominal Diameter (mm):"), w.box);
    w.nomDiamLabel->setObjectName(prefix + QStringLiteral("NomDiamLabel"));
    w.nomDiamSpin = makeDoubleSpin(w.box, 0.0, kMaxNumericValue, 4);
    w.nomDiamSpin->setObjectName(prefix + QStringLiteral("NomDiamSpin"));

    form->addRow(tr("Matching Code:"), w.matchingCodeEdit);
    form->addRow(tr("Gender:"), w.genderCombo);
    form->addRow(tr("Connection Type:"), w.connTypeEdit);
    form->addRow(w.nomDiamLabel, w.nomDiamSpin);
}

void CatalogEditorWindow::createStatusBar() {
    fileStatusLabel_ = new QLabel(this);
    fileStatusLabel_->setObjectName(QStringLiteral("catalogStatusFileLabel"));
    fileStatusLabel_->setContentsMargins(6, 0, 6, 0);

    unitsStatusLabel_ = new QLabel(this);
    unitsStatusLabel_->setObjectName(QStringLiteral("catalogStatusUnitsLabel"));
    unitsStatusLabel_->setContentsMargins(6, 0, 6, 0);

    itemCountStatusLabel_ = new QLabel(this);
    itemCountStatusLabel_->setObjectName(QStringLiteral("catalogStatusItemCountLabel"));
    itemCountStatusLabel_->setContentsMargins(6, 0, 6, 0);

    statusBar()->addPermanentWidget(fileStatusLabel_);
    statusBar()->addPermanentWidget(unitsStatusLabel_);
    statusBar()->addPermanentWidget(itemCountStatusLabel_);

    // Keyboard lock indicator boxes (CAP / NUM / SCRL).
    const struct { const char* text; const char* name; bool on; } locks[] = {
        {"CAP", "catalogStatusCap", false},
        {"NUM", "catalogStatusNum", true},
        {"SCRL", "catalogStatusScrl", false},
    };
    for (const auto& lk : locks) {
        auto* lab = new QLabel(QString::fromLatin1(lk.text), this);
        lab->setObjectName(QString::fromLatin1(lk.name));
        lab->setFrameShape(QFrame::StyledPanel);
        lab->setContentsMargins(6, 0, 6, 0);
        lab->setEnabled(lk.on);
        statusBar()->addPermanentWidget(lab);
    }
}

void CatalogEditorWindow::refreshIcons() {
    using irrigation::ui::style::IconId;
    using irrigation::ui::style::loadIcon;

    newAction_->setIcon(loadIcon(IconId::FileNew, themeMode_));
    openAction_->setIcon(loadIcon(IconId::FileOpen, themeMode_));
    closeAction_->setIcon(loadIcon(IconId::FileExit, themeMode_));
    saveAction_->setIcon(loadIcon(IconId::FileSave, themeMode_));
    saveCopyAsAction_->setIcon(loadIcon(IconId::FileSaveAs, themeMode_));
    mergeAction_->setIcon(loadIcon(IconId::Merge, themeMode_));
    exitAction_->setIcon(loadIcon(IconId::FileExit, themeMode_));

    undoAction_->setIcon(loadIcon(IconId::Undo, themeMode_));
    redoAction_->setIcon(loadIcon(IconId::Redo, themeMode_));
    textCutAction_->setIcon(loadIcon(IconId::Cut, themeMode_));
    textCopyAction_->setIcon(loadIcon(IconId::Copy, themeMode_));
    textPasteAction_->setIcon(loadIcon(IconId::Paste, themeMode_));
    copyAction_->setIcon(loadIcon(IconId::CopyMultiple, themeMode_));
    pasteAction_->setIcon(loadIcon(IconId::Paste, themeMode_));
    queryExecuteAction_->setIcon(loadIcon(IconId::SqlQuery, themeMode_));
    querySaveAction_->setIcon(loadIcon(IconId::FileSave, themeMode_));
    queryDeleteAction_->setIcon(loadIcon(IconId::DeleteItem, themeMode_));
    queryReloadAction_->setIcon(loadIcon(IconId::CleanFields, themeMode_));
    copyPasteAction_->setIcon(loadIcon(IconId::Copy, themeMode_));
    findAction_->setIcon(loadIcon(IconId::FindItem, themeMode_));
    findNextAction_->setIcon(loadIcon(IconId::FindItem, themeMode_));
    findPrevAction_->setIcon(loadIcon(IconId::FindItem, themeMode_));
    findReplaceAction_->setIcon(loadIcon(IconId::FindItem, themeMode_));

    curveFitAction_->setIcon(loadIcon(IconId::CurveFit, themeMode_));

    addItemAction_->setIcon(loadIcon(IconId::CatalogEditor, themeMode_));
    editItemAction_->setIcon(loadIcon(IconId::ChangeItem, themeMode_));
    deleteItemAction_->setIcon(loadIcon(IconId::DeleteItem, themeMode_));
    newAssemblyAction_->setIcon(loadIcon(IconId::AssemblyNew, themeMode_));
    editAssemblyAction_->setIcon(loadIcon(IconId::AssemblyEdit, themeMode_));
    addToAssemblyAction_->setIcon(loadIcon(IconId::AssemblyNew, themeMode_));
    removeFromAssemblyAction_->setIcon(loadIcon(IconId::DeleteItem, themeMode_));
    finishAssemblyAction_->setIcon(loadIcon(IconId::AssemblyEdit, themeMode_));
    editNozzlesAction_->setIcon(loadIcon(IconId::NozzleEdit, themeMode_));
    addNozzlesAction_->setIcon(loadIcon(IconId::NozzleEdit, themeMode_));
    removeNozzlesAction_->setIcon(loadIcon(IconId::DeleteItem, themeMode_));

    windowCascadeAction_->setIcon(loadIcon(IconId::WindowCascade, themeMode_));
    windowTileAction_->setIcon(loadIcon(IconId::WindowTile, themeMode_));

    cleanFieldsAction_->setIcon(loadIcon(IconId::CleanFields, themeMode_));
    deleteOrphanNozzlesAction_->setIcon(loadIcon(IconId::DeleteOrphanNozzles, themeMode_));
    sqlQueryAction_->setIcon(loadIcon(IconId::SqlQuery, themeMode_));
    seedRefAction_->setIcon(loadIcon(IconId::CatalogEditor, themeMode_));

    helpContentsAction_->setIcon(loadIcon(IconId::HelpTopics, themeMode_));
    helpAboutAction_->setIcon(loadIcon(IconId::HelpAbout, themeMode_));

    setWindowIcon(irrigation::ui::style::appIcon());
}

void CatalogEditorWindow::refreshAll() {
    refreshSectionList();
    refreshGroupTabs();
    refreshNozzleCombo();
    refreshTable();
    refreshRecordNavigator();
    refreshSubPane();
    refreshInspector();
    syncCurveFitPanel();
    refreshStatusBar();
    refreshActionStates();
    updateWindowMenu();
}

void CatalogEditorWindow::refreshSectionList() {
    for (int i = 0; i < groupList_->count(); ++i) {
        QListWidgetItem* item = groupList_->item(i);
        if (!item) {
            continue;
        }
        const auto sec = static_cast<Section>(item->data(Qt::UserRole).toInt());
        item->setText(QStringLiteral("%1 (%2)")
                          .arg(sectionDisplayName(sec))
                          .arg(static_cast<qulonglong>(sectionItemCount(sec))));
    }
}

void CatalogEditorWindow::refreshGroupTabs() {
    if (!groupTabs_) {
        return;
    }
    QSignalBlocker blocker(groupTabs_);
    for (int i = 0; i < groupTabs_->count(); ++i) {
        const auto sec = static_cast<Section>(groupTabs_->tabData(i).toInt());
        groupTabs_->setTabText(i, sectionDisplayName(sec));
    }
    const int curRow = groupList_->currentRow();
    if (curRow >= 0 && curRow < groupTabs_->count() && groupTabs_->currentIndex() != curRow) {
        groupTabs_->setCurrentIndex(curRow);
    }
}

void CatalogEditorWindow::refreshNozzleCombo() {
    const QString prevId = outletDefaultNozzleCombo_->currentData().toString();
    const QString prevLinkId = outletLinkNozzleCombo_
                                   ? outletLinkNozzleCombo_->currentData().toString()
                                   : QString();
    QSignalBlocker blocker(outletDefaultNozzleCombo_);
    outletDefaultNozzleCombo_->clear();
    outletDefaultNozzleCombo_->addItem(tr("(None)"), QString());

    std::unique_ptr<QSignalBlocker> linkBlocker;
    if (outletLinkNozzleCombo_) {
        linkBlocker = std::make_unique<QSignalBlocker>(outletLinkNozzleCombo_);
        outletLinkNozzleCombo_->clear();
    }

    for (const auto& noz : session_->currentCatalog().nozzles) {
        const QString id = QString::fromStdString(noz.base.id);
        const QString desc = QString::fromStdString(noz.base.description);
        const QString text =
            desc.isEmpty() ? id : QStringLiteral("%1 — %2").arg(id, desc);
        outletDefaultNozzleCombo_->addItem(text, id);
        if (outletLinkNozzleCombo_) {
            outletLinkNozzleCombo_->addItem(text, id);
        }
    }

    const int idx = outletDefaultNozzleCombo_->findData(prevId);
    outletDefaultNozzleCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
    if (outletLinkNozzleCombo_) {
        const int lIdx = outletLinkNozzleCombo_->findData(prevLinkId);
        if (lIdx >= 0) {
            outletLinkNozzleCombo_->setCurrentIndex(lIdx);
        }
    }
}

void CatalogEditorWindow::refreshTable() {
    const std::optional<std::size_t> prevIndex = selectedItemIndex();
    const Section section = currentSection();
    const CatalogSnapshot& cat = session_->currentCatalog();
    const QString filterLower = searchEdit_->text().trimmed().toLower();

    refreshing_ = true;
    itemTable_->setSortingEnabled(false);

    switch (section) {
        case Section::Pipes:
            populateComponentTable(itemTable_, cat.pipes, filterLower);
            break;
        case Section::Tapes:
            populateComponentTable(itemTable_, cat.tapes, filterLower);
            break;
        case Section::Valves:
            populateComponentTable(itemTable_, cat.valves, filterLower);
            break;
        case Section::OtherHydraulics:
            populateComponentTable(itemTable_, cat.otherHydraulics, filterLower);
            break;
        case Section::Pumps:
            populateComponentTable(itemTable_, cat.pumps, filterLower);
            break;
        case Section::Outlets:
            populateComponentTable(itemTable_, cat.outlets, filterLower);
            break;
        case Section::Nozzles:
            populateComponentTable(itemTable_, cat.nozzles, filterLower);
            break;
        case Section::OutletConnectors:
            populateComponentTable(itemTable_, cat.outletConnectors, filterLower);
            break;
        case Section::LateralTakeOffs:
            populateComponentTable(itemTable_, cat.lateralTakeOffs, filterLower);
            break;
        case Section::Couplers:
            populateComponentTable(itemTable_, cat.couplers, filterLower);
            break;
        case Section::Elbows:
            populateComponentTable(itemTable_, cat.elbows, filterLower);
            break;
        case Section::Tees:
            populateComponentTable(itemTable_, cat.tees, filterLower);
            break;
        case Section::Crosses:
            populateComponentTable(itemTable_, cat.crosses, filterLower);
            break;
        case Section::Wires:
            populateComponentTable(itemTable_, cat.wires, filterLower);
            break;
        case Section::Controllers:
            populateComponentTable(itemTable_, cat.controllers, filterLower);
            break;
        case Section::Lights:
            populateComponentTable(itemTable_, cat.lights, filterLower);
            break;
        case Section::OtherElectrics:
            populateComponentTable(itemTable_, cat.otherElectrics, filterLower);
            break;
        case Section::Miscellaneous:
            populateComponentTable(itemTable_, cat.miscellaneous, filterLower);
            break;
        case Section::PipeFittingMatches: {
            const UnitSettings u = UnitSettings::fromPreset(unitPreset_);
            const QString lenSym =
                QString::fromStdString(irrigation::core::lengthUnitSymbol(u.distance));
            itemTable_->setColumnCount(8);
            itemTable_->setHorizontalHeaderLabels({
                tr("Pipe Type"),
                tr("Gender"),
                tr("Conn Type"),
                tr("Fitting Type"),
                tr("Max Angle"),
                tr("Extra %"),
                tr("Rounding (%1)").arg(lenSym),
                tr("Roll Len (%1)").arg(lenSym),
            });
            itemTable_->setRowCount(0);
            for (std::size_t i = 0; i < cat.pipeFittingMatches.size(); ++i) {
                const auto& e = cat.pipeFittingMatches[i];
                if (!filterLower.isEmpty() &&
                    !QString::fromStdString(e.pipeType).toLower().contains(filterLower) &&
                    !QString::fromStdString(e.fittingType).toLower().contains(filterLower) &&
                    !QString::fromStdString(e.connectionType).toLower().contains(filterLower)) {
                    continue;
                }
                const int row = itemTable_->rowCount();
                itemTable_->insertRow(row);
                auto* keyItem = new QTableWidgetItem(QString::fromStdString(e.pipeType));
                keyItem->setData(Qt::UserRole, static_cast<qulonglong>(i));
                itemTable_->setItem(row, 0, keyItem);
                itemTable_->setItem(row, 1, new QTableWidgetItem(genderLabel(e.gender)));
                itemTable_->setItem(row, 2,
                                    new QTableWidgetItem(QString::fromStdString(e.connectionType)));
                itemTable_->setItem(row, 3,
                                    new QTableWidgetItem(QString::fromStdString(e.fittingType)));
                itemTable_->setItem(row, 4,
                                    new QTableWidgetItem(formatNumber(e.maxAngleDeg, 1)));
                itemTable_->setItem(row, 5,
                                    new QTableWidgetItem(formatNumber(e.extraAllowancePct, 1)));
                itemTable_->setItem(
                    row, 6, new QTableWidgetItem(formatNumber(mToDisplayLen(e.roundingM), 3)));
                itemTable_->setItem(
                    row, 7, new QTableWidgetItem(formatNumber(mToDisplayLen(e.rollLengthM), 2)));
            }
            break;
        }
        case Section::SupplierMultipliers: {
            itemTable_->setColumnCount(7);
            itemTable_->setHorizontalHeaderLabels({
                tr("Supplier"),
                tr("Description"),
                tr("Base Price"),
                tr("Mult A"),
                tr("Mult B"),
                tr("Mult C"),
                tr("Mult D"),
            });
            itemTable_->setRowCount(0);
            for (std::size_t i = 0; i < cat.supplierMultipliers.size(); ++i) {
                const auto& e = cat.supplierMultipliers[i];
                if (!filterLower.isEmpty() &&
                    !QString::fromStdString(e.supplierCode).toLower().contains(filterLower) &&
                    !QString::fromStdString(e.description).toLower().contains(filterLower)) {
                    continue;
                }
                const int row = itemTable_->rowCount();
                itemTable_->insertRow(row);
                auto* keyItem = new QTableWidgetItem(QString::fromStdString(e.supplierCode));
                keyItem->setData(Qt::UserRole, static_cast<qulonglong>(i));
                itemTable_->setItem(row, 0, keyItem);
                itemTable_->setItem(row, 1,
                                    new QTableWidgetItem(QString::fromStdString(e.description)));
                itemTable_->setItem(row, 2,
                                    new QTableWidgetItem(e.basePrice == BasePriceType::Retail
                                                             ? tr("Retail")
                                                             : tr("Wholesale")));
                itemTable_->setItem(row, 3,
                                    new QTableWidgetItem(formatNumber(e.multiplierA, 4)));
                itemTable_->setItem(row, 4,
                                    new QTableWidgetItem(e.multiplierBEnabled
                                                             ? formatNumber(e.multiplierB, 4)
                                                             : QStringLiteral("—")));
                itemTable_->setItem(row, 5,
                                    new QTableWidgetItem(e.multiplierCEnabled
                                                             ? formatNumber(e.multiplierC, 4)
                                                             : QStringLiteral("—")));
                itemTable_->setItem(row, 6,
                                    new QTableWidgetItem(e.multiplierDEnabled
                                                             ? formatNumber(e.multiplierD, 4)
                                                             : QStringLiteral("—")));
            }
            break;
        }
    }

    // Restore selection if still present
    if (prevIndex.has_value()) {
        for (int r = 0; r < itemTable_->rowCount(); ++r) {
            const QTableWidgetItem* it = itemTable_->item(r, 0);
            if (it && it->data(Qt::UserRole).toULongLong() == static_cast<qulonglong>(*prevIndex)) {
                itemTable_->selectRow(r);
                break;
            }
        }
    } else if (itemTable_->rowCount() > 0) {
        itemTable_->selectRow(0);
    }

    refreshing_ = false;
}

void CatalogEditorWindow::refreshInspectorUnitLabels() {
    const UnitSettings u = UnitSettings::fromPreset(unitPreset_);
    const QString diamSym = QString::fromStdString(irrigation::core::lengthUnitSymbol(u.diameter));
    const QString lenSym = QString::fromStdString(irrigation::core::lengthUnitSymbol(u.distance));
    const QString pressSym = QString::fromStdString(irrigation::core::pressureUnitSymbol(u.pressure));
    const QString flowSym = QString::fromStdString(irrigation::core::flowUnitSymbol(u.flow));

    pipeNomDiamLabel_->setText(tr("Nominal Diameter (%1):").arg(diamSym));
    pipeActDiamLabel_->setText(tr("Actual Diameter (%1):").arg(diamSym));
    pipeAllowPressureLabel_->setText(tr("Allowable Pressure (%1):").arg(pressSym));

    tapeNomDiamLabel_->setText(tr("Nominal Diameter (%1):").arg(diamSym));
    tapeActDiamLabel_->setText(tr("Actual Diameter (%1):").arg(diamSym));
    tapeAllowPressureLabel_->setText(tr("Allowable Pressure (%1):").arg(pressSym));
    tapeDefaultInletPLabel_->setText(tr("Default Inlet Pressure (%1):").arg(pressSym));
    tapeMinPLabel_->setText(tr("Min Pressure (%1):").arg(pressSym));
    tapeMaxPLabel_->setText(tr("Max Pressure (%1):").arg(pressSym));
    tapeEmitterSpacingLabel_->setText(tr("Emitter Spacing (%1):").arg(lenSym));

    valveMinFlowLabel_->setText(tr("Min Flow (%1):").arg(flowSym));
    valveMaxFlowLabel_->setText(tr("Max Flow (%1):").arg(flowSym));
    otherHydMinFlowLabel_->setText(tr("Min Flow (%1):").arg(flowSym));
    otherHydMaxFlowLabel_->setText(tr("Max Flow (%1):").arg(flowSym));
    pumpMinFlowLabel_->setText(tr("Min Flow (%1):").arg(flowSym));
    pumpMaxFlowLabel_->setText(tr("Max Flow (%1):").arg(flowSym));

    outletDefaultPressureLabel_->setText(tr("Default Pressure (%1):").arg(pressSym));
    outletDefaultFlowLabel_->setText(tr("Default Flow (%1):").arg(flowSym));

    nozzleMinPLabel_->setText(tr("Min Pressure (%1):").arg(pressSym));
    nozzleMaxPLabel_->setText(tr("Max Pressure (%1):").arg(pressSym));

    connHeightLabel_->setText(tr("Height Above Ground (%1):").arg(lenSym));
    connHeightSpin_->setRange(mToDisplayLen(-100.0), mToDisplayLen(100.0));
    connEquivDiamLabel_->setText(tr("Equiv Length Diam (%1):").arg(diamSym));
    connHlEquivLenLabel_->setText(tr("HL Equiv Length (%1):").arg(lenSym));

    ltoMinSubmainDiamLabel_->setText(tr("Min Submain Diam (%1):").arg(diamSym));
    ltoLateralDiamLabel_->setText(tr("Lateral Diam (%1):").arg(diamSym));

    miscSize1Label_->setText(tr("Size 1 (%1):").arg(diamSym));
    miscSize2Label_->setText(tr("Size 2 (%1):").arg(diamSym));

    pfmRoundingLabel_->setText(tr("Rounding (%1):").arg(lenSym));
    pfmRollLenLabel_->setText(tr("Roll Length (%1):").arg(lenSym));

    if (port1_.nomDiamLabel) {
        port1_.nomDiamLabel->setText(tr("Nominal Diameter (%1):").arg(diamSym));
    }
    if (port2_.nomDiamLabel) {
        port2_.nomDiamLabel->setText(tr("Nominal Diameter (%1):").arg(diamSym));
    }
}

void CatalogEditorWindow::populatePortWidgets(PortEditorWidgets& w,
                                              const ConnectionPort& port) const {
    if (!w.box) {
        return;
    }
    w.matchingCodeEdit->setText(QString::fromStdString(port.matchingCode));
    const int gIdx = w.genderCombo->findData(static_cast<int>(port.gender));
    w.genderCombo->setCurrentIndex(gIdx >= 0 ? gIdx : 0);
    w.connTypeEdit->setText(QString::fromStdString(port.connectionType));
    setConvertedSpinValue(w.nomDiamSpin,
                          port.nominalDiameterMm,
                          mmToDisplayDiam(port.nominalDiameterMm));
}

void CatalogEditorWindow::readPortWidgets(const PortEditorWidgets& w,
                                          ConnectionPort& port) const {
    if (!w.box) {
        return;
    }
    port.matchingCode = w.matchingCodeEdit->text().trimmed().toStdString();
    port.gender = static_cast<ConnectionGender>(w.genderCombo->currentData().toInt());
    port.connectionType = w.connTypeEdit->text().trimmed().toStdString();
    port.nominalDiameterMm =
        readConvertedSpinValue(w.nomDiamSpin, [this](double v) { return displayDiamToMm(v); });
}

void CatalogEditorWindow::refreshConnectionPortEditors() {
    if (!connectionPortsBox_) {
        return;
    }
    const Section section = currentSection();
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    if (!optIdx.has_value() || !sectionHasPorts(section)) {
        connectionPortsBox_->setVisible(false);
        return;
    }
    const CatalogSnapshot& cat = session_->currentCatalog();
    const std::size_t idx = *optIdx;
    connectionPortsBox_->setVisible(true);

    switch (section) {
        case Section::Valves:
            if (idx >= cat.valves.size()) return;
            port1_.box->setTitle(tr("Inlet Port"));
            port2_.box->setTitle(tr("Outlet Port"));
            port2_.box->setVisible(true);
            populatePortWidgets(port1_, cat.valves[idx].inlet);
            populatePortWidgets(port2_, cat.valves[idx].outlet);
            break;
        case Section::OtherHydraulics:
            if (idx >= cat.otherHydraulics.size()) return;
            port1_.box->setTitle(tr("Inlet Port"));
            port2_.box->setTitle(tr("Outlet Port (optional)"));
            port2_.box->setVisible(true);
            populatePortWidgets(port1_, cat.otherHydraulics[idx].inlet);
            populatePortWidgets(port2_, cat.otherHydraulics[idx].outlet);
            break;
        case Section::Pumps:
            if (idx >= cat.pumps.size()) return;
            port1_.box->setTitle(tr("Inlet Port"));
            port2_.box->setTitle(tr("Outlet Port"));
            port2_.box->setVisible(true);
            populatePortWidgets(port1_, cat.pumps[idx].inlet);
            populatePortWidgets(port2_, cat.pumps[idx].outlet);
            break;
        case Section::Outlets:
            if (idx >= cat.outlets.size()) return;
            port1_.box->setTitle(tr("Inlet Port"));
            port2_.box->setVisible(false);
            populatePortWidgets(port1_, cat.outlets[idx].inlet);
            break;
        case Section::OutletConnectors:
            if (idx >= cat.outletConnectors.size()) return;
            port1_.box->setTitle(tr("Inlet Port"));
            port2_.box->setTitle(tr("Outlet Port"));
            port2_.box->setVisible(true);
            populatePortWidgets(port1_, cat.outletConnectors[idx].inlet);
            populatePortWidgets(port2_, cat.outletConnectors[idx].outlet);
            break;
        case Section::LateralTakeOffs:
            if (idx >= cat.lateralTakeOffs.size()) return;
            port1_.box->setTitle(tr("Minor Port"));
            port2_.box->setVisible(false);
            populatePortWidgets(port1_, cat.lateralTakeOffs[idx].minorPort);
            break;
        case Section::Couplers:
            if (idx >= cat.couplers.size()) return;
            port1_.box->setTitle(tr("Major Port"));
            port2_.box->setTitle(tr("Minor Port (empty for End Cap)"));
            port2_.box->setVisible(true);
            populatePortWidgets(port1_, cat.couplers[idx].majorPort);
            populatePortWidgets(port2_, cat.couplers[idx].minorPort);
            break;
        case Section::Elbows:
            if (idx >= cat.elbows.size()) return;
            port1_.box->setTitle(tr("Major Port"));
            port2_.box->setTitle(tr("Minor Port"));
            port2_.box->setVisible(true);
            populatePortWidgets(port1_, cat.elbows[idx].majorPort);
            populatePortWidgets(port2_, cat.elbows[idx].minorPort);
            break;
        case Section::Tees:
            if (idx >= cat.tees.size()) return;
            port1_.box->setTitle(tr("Major Port"));
            port2_.box->setTitle(tr("Minor Port"));
            port2_.box->setVisible(true);
            populatePortWidgets(port1_, cat.tees[idx].majorPort);
            populatePortWidgets(port2_, cat.tees[idx].minorPort);
            break;
        case Section::Crosses:
            if (idx >= cat.crosses.size()) return;
            port1_.box->setTitle(tr("Major Port (Primary Axis)"));
            port2_.box->setTitle(tr("Minor Port (Perpendicular Axis)"));
            port2_.box->setVisible(true);
            populatePortWidgets(port1_, cat.crosses[idx].majorPort);
            populatePortWidgets(port2_, cat.crosses[idx].minorPort);
            break;
        default:
            connectionPortsBox_->setVisible(false);
            break;
    }
}

void CatalogEditorWindow::refreshAssemblyEditor() {
    if (!assemblyGroupBox_ || !assemblyTable_) {
        return;
    }
    const Section section = currentSection();
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    if (!optIdx.has_value() || !isComponentGroupSection(section) ||
        section == Section::Tapes) {
        assemblyGroupBox_->setVisible(false);
        return;
    }
    const CatalogSnapshot& cat = session_->currentCatalog();
    const CatalogItemBase* base = getBaseForSection(cat, section, *optIdx);
    if (!base) {
        assemblyGroupBox_->setVisible(false);
        return;
    }

    const bool showAsm = isAssemblyCheck_->isChecked() || base->isAssembly ||
                         !base->assemblyMembers.empty();
    assemblyGroupBox_->setVisible(showAsm);
    assemblyGroupBox_->setEnabled(true);

    QSignalBlocker blocker(assemblyTable_);
    assemblyTable_->setRowCount(0);
    for (std::size_t i = 0; i < base->assemblyMembers.size(); ++i) {
        const auto& member = base->assemblyMembers[i];
        const CatalogItemBase* childBase = findBaseConst(cat, member.group, member.itemId);
        const int row = assemblyTable_->rowCount();
        assemblyTable_->insertRow(row);

        auto* grpItem = new QTableWidgetItem(catalogGroupDisplayName(member.group));
        grpItem->setFlags(grpItem->flags() & ~Qt::ItemIsEditable);
        grpItem->setData(Qt::UserRole, static_cast<int>(i));
        assemblyTable_->setItem(row, 0, grpItem);

        auto* idItem = new QTableWidgetItem(QString::fromStdString(member.itemId));
        idItem->setFlags(idItem->flags() & ~Qt::ItemIsEditable);
        assemblyTable_->setItem(row, 1, idItem);

        auto* qtyItem = new QTableWidgetItem(formatSignificant(member.quantity, 6));
        assemblyTable_->setItem(row, 2, qtyItem);

        const QString usageStr =
            childBase ? QString::fromStdString(childBase->usageCode) : QStringLiteral("?");
        auto* usageItem = new QTableWidgetItem(usageStr);
        usageItem->setFlags(usageItem->flags() & ~Qt::ItemIsEditable);
        assemblyTable_->setItem(row, 3, usageItem);

        const double ws = childBase ? childBase->wholesaleCost * member.quantity : 0.0;
        const double rt = childBase ? childBase->retailPrice * member.quantity : 0.0;
        auto* wsItem = new QTableWidgetItem(formatNumber(ws, 2));
        wsItem->setFlags(wsItem->flags() & ~Qt::ItemIsEditable);
        assemblyTable_->setItem(row, 4, wsItem);

        auto* rtItem = new QTableWidgetItem(formatNumber(rt, 2));
        rtItem->setFlags(rtItem->flags() & ~Qt::ItemIsEditable);
        assemblyTable_->setItem(row, 5, rtItem);
    }
    assemblyRemoveBtn_->setEnabled(assemblyTable_->rowCount() > 0);
}

void CatalogEditorWindow::refreshOutletLinkedNozzlesList(
    const irrigation::core::OutletCatalogItem& outlet) {
    if (!outletLinkedNozzlesList_) {
        return;
    }
    QSignalBlocker blocker(outletLinkedNozzlesList_);
    outletLinkedNozzlesList_->clear();
    const CatalogSnapshot& cat = session_->currentCatalog();
    for (const auto& nzId : outlet.linkedNozzleIds) {
        const QString id = QString::fromStdString(nzId);
        const CatalogItemBase* noz = findBaseConst(cat, CatalogGroup::Nozzles, nzId);
        const QString label = noz && !noz->description.empty()
                                  ? QStringLiteral("%1 — %2").arg(
                                        id, QString::fromStdString(noz->description))
                                  : (noz ? id : tr("%1 (missing)").arg(id));
        auto* item = new QListWidgetItem(label, outletLinkedNozzlesList_);
        item->setData(Qt::UserRole, id);
    }
}

void CatalogEditorWindow::populateCommonFields(const CatalogItemBase& base) {
    idEdit_->setText(QString::fromStdString(base.id));
    descriptionEdit_->setText(QString::fromStdString(base.description));
    warehouseCodeEdit_->setText(QString::fromStdString(base.warehouseCode));
    supplierCodeEdit_->setText(QString::fromStdString(base.supplierCode));
    labelEdit_->setText(QString::fromStdString(base.label));
    usageCodeEdit_->setText(QString::fromStdString(base.usageCode));
    wholesaleSpin_->setValue(base.wholesaleCost);
    retailSpin_->setValue(base.retailPrice);
    sortOrderSpin_->setValue(base.sortOrder);
    isAssemblyCheck_->setChecked(base.isAssembly);
}

void CatalogEditorWindow::readCommonFields(CatalogItemBase& base) const {
    base.description = descriptionEdit_->text().trimmed().toStdString();
    base.warehouseCode = warehouseCodeEdit_->text().trimmed().toStdString();
    base.supplierCode = supplierCodeEdit_->text().trimmed().toStdString();
    base.label = labelEdit_->text().trimmed().toStdString();
    base.usageCode = usageCodeEdit_->text().trimmed().toStdString();
    base.wholesaleCost = wholesaleSpin_->value();
    base.retailPrice = retailSpin_->value();
    base.sortOrder = sortOrderSpin_->value();
    base.isAssembly = isAssemblyCheck_->isChecked();
}

void CatalogEditorWindow::setInspectorEnabled(bool enabled) {
    commonGroupBox_->setEnabled(enabled);
    specificStack_->setEnabled(enabled);
    applyChangesButton_->setEnabled(enabled);
}

void CatalogEditorWindow::refreshInspector() {
    const Section section = currentSection();
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    struct LoadGuard {
        CatalogEditorWindow* w;
        explicit LoadGuard(CatalogEditorWindow* win) : w(win) { w->inspectorLoading_ = true; }
        ~LoadGuard() {
            w->inspectorLoading_ = false;
            w->inspectorDirty_ = false;
        }
    } loadGuard(this);
    inspectedSection_ = section;
    inspectedIndex_ = optIdx;
    inspectorTitleLabel_->setText(tr("Inspector — %1").arg(sectionDisplayName(section)));

    if (!optIdx.has_value()) {
        commonGroupBox_->setVisible(isComponentGroupSection(section));
        if (assemblyGroupBox_) assemblyGroupBox_->setVisible(false);
        if (connectionPortsBox_) connectionPortsBox_->setVisible(false);
        specificStack_->setCurrentIndex(PageEmpty);
        setInspectorEnabled(false);
        return;
    }

    const std::size_t idx = *optIdx;
    const CatalogSnapshot& cat = session_->currentCatalog();

    if (isComponentGroupSection(section)) {
        commonGroupBox_->setVisible(true);
        const CatalogItemBase* base = getBaseForSection(cat, section, idx);
        if (!base) {
            specificStack_->setCurrentIndex(PageEmpty);
            setInspectorEnabled(false);
            return;
        }
        populateCommonFields(*base);
        setInspectorEnabled(true);
        if (section == Section::Tapes) {
            isAssemblyCheck_->setChecked(false);
            isAssemblyCheck_->setEnabled(false);
        } else {
            isAssemblyCheck_->setEnabled(true);
        }
    } else {
        commonGroupBox_->setVisible(false);
        specificStack_->setEnabled(true);
        applyChangesButton_->setEnabled(true);
    }

    switch (section) {
        case Section::Pipes: {
            const auto& item = cat.pipes[idx];
            pipeTypeEdit_->setText(QString::fromStdString(item.pipeType));
            const int pbIdx = pipePriceBasisCombo_->findData(static_cast<int>(item.priceBasis));
            pipePriceBasisCombo_->setCurrentIndex(pbIdx >= 0 ? pbIdx : 0);
            setConvertedSpinValue(pipeNomDiamSpin_, item.nominalDiameterMm,
                                  mmToDisplayDiam(item.nominalDiameterMm));
            setConvertedSpinValue(pipeActDiamSpin_, item.actualDiameterMm,
                                  mmToDisplayDiam(item.actualDiameterMm));
            pipeRoughnessSpin_->setValue(item.roughnessC);
            setConvertedSpinValue(pipeAllowPressureSpin_, item.allowablePressureM,
                                  mHeadToDisplayPressure(item.allowablePressureM));
            specificStack_->setCurrentIndex(PagePipes);
            break;
        }
        case Section::Tapes: {
            const auto& item = cat.tapes[idx];
            tapeTypeEdit_->setText(QString::fromStdString(item.pipeType));
            const int pbIdx = tapePriceBasisCombo_->findData(static_cast<int>(item.priceBasis));
            tapePriceBasisCombo_->setCurrentIndex(pbIdx >= 0 ? pbIdx : 0);
            tapeCovSpin_->setValue(item.cov);
            setConvertedSpinValue(tapeNomDiamSpin_, item.nominalDiameterMm,
                                  mmToDisplayDiam(item.nominalDiameterMm));
            setConvertedSpinValue(tapeActDiamSpin_, item.actualDiameterMm,
                                  mmToDisplayDiam(item.actualDiameterMm));
            tapeRoughnessSpin_->setValue(item.roughnessC);
            setConvertedSpinValue(tapeAllowPressureSpin_, item.allowablePressureM,
                                  mHeadToDisplayPressure(item.allowablePressureM));
            setConvertedSpinValue(tapeDefaultInletPSpin_, item.defaultInletPressureM,
                                  mHeadToDisplayPressure(item.defaultInletPressureM));
            setConvertedSpinValue(tapeMinPSpin_, item.minPressureM,
                                  mHeadToDisplayPressure(item.minPressureM));
            setConvertedSpinValue(tapeMaxPSpin_, item.maxPressureM,
                                  mHeadToDisplayPressure(item.maxPressureM));
            tapeZoneTolAboveSpin_->setValue(item.zonePressureTolAbovePct);
            tapeZoneTolBelowSpin_->setValue(item.zonePressureTolBelowPct);
            tapeNominalSdrSpin_->setValue(item.nominalSdrLphPer100m);
            tapeUseIterationCheck_->setChecked(item.useIterationMethod);
            tapeEmitterKSpin_->setValue(item.emitterConstantK);
            tapeEmitterNSpin_->setValue(item.emitterIndexN);
            tapeEmitterKdSpin_->setValue(item.emitterBarbFactorKd);
            setConvertedSpinValue(tapeEmitterSpacingSpin_, item.emitterSpacingM,
                                  mToDisplayLen(item.emitterSpacingM));
            tapeLegacyConstSpin_->setValue(item.legacyConstant);
            tapeLegacyLenSpin_->setValue(item.legacyLengthFactor);
            tapeLegacyPressSpin_->setValue(item.legacyPressureFactor);
            tapeLegacySlopeSpin_->setValue(item.legacySlopeFactor);
            specificStack_->setCurrentIndex(PageTapes);
            break;
        }
        case Section::Valves: {
            const auto& item = cat.valves[idx];
            valveKSpin_->setValue(item.headlossConstant);
            valveNSpin_->setValue(item.headlossIndex);
            valveCSpin_->setValue(item.headlossIntercept);
            setConvertedSpinValue(valveMinFlowSpin_, item.minFlowM3h,
                                  m3hToDisplayFlow(item.minFlowM3h));
            setConvertedSpinValue(valveMaxFlowSpin_, item.maxFlowM3h,
                                  m3hToDisplayFlow(item.maxFlowM3h));
            specificStack_->setCurrentIndex(PageValves);
            break;
        }
        case Section::OtherHydraulics: {
            const auto& item = cat.otherHydraulics[idx];
            otherHydFittingTypeEdit_->setText(QString::fromStdString(item.fittingType));
            otherHydKSpin_->setValue(item.headlossConstant);
            otherHydNSpin_->setValue(item.headlossIndex);
            otherHydCSpin_->setValue(item.headlossIntercept);
            setConvertedSpinValue(otherHydMinFlowSpin_, item.minFlowM3h,
                                  m3hToDisplayFlow(item.minFlowM3h));
            setConvertedSpinValue(otherHydMaxFlowSpin_, item.maxFlowM3h,
                                  m3hToDisplayFlow(item.maxFlowM3h));
            specificStack_->setCurrentIndex(PageOtherHydraulics);
            break;
        }
        case Section::Pumps: {
            const auto& item = cat.pumps[idx];
            pumpASpin_->setValue(item.curveA);
            pumpBSpin_->setValue(item.curveB);
            pumpCSpin_->setValue(item.curveC);
            setConvertedSpinValue(pumpMinFlowSpin_, item.minFlowM3h,
                                  m3hToDisplayFlow(item.minFlowM3h));
            setConvertedSpinValue(pumpMaxFlowSpin_, item.maxFlowM3h,
                                  m3hToDisplayFlow(item.maxFlowM3h));
            specificStack_->setCurrentIndex(PagePumps);
            break;
        }
        case Section::Outlets: {
            const auto& item = cat.outlets[idx];
            refreshNozzleCombo();
            const int arcIdx = outletArcTypeCombo_->findData(static_cast<int>(item.arcType));
            outletArcTypeCombo_->setCurrentIndex(arcIdx >= 0 ? arcIdx : 0);

            const QString defNozId = QString::fromStdString(item.defaultNozzleId);
            int nozIdx = outletDefaultNozzleCombo_->findData(defNozId);
            if (nozIdx < 0 && !defNozId.isEmpty()) {
                outletDefaultNozzleCombo_->addItem(
                    tr("%1 (missing)").arg(defNozId), defNozId);
                nozIdx = outletDefaultNozzleCombo_->count() - 1;
            }
            outletDefaultNozzleCombo_->setCurrentIndex(nozIdx >= 0 ? nozIdx : 0);

            setConvertedSpinValue(outletDefaultPressureSpin_, item.defaultPressureM,
                                  mHeadToDisplayPressure(item.defaultPressureM));
            setConvertedSpinValue(outletDefaultFlowSpin_, item.defaultFlowLh,
                                  lhToDisplayFlow(item.defaultFlowLh));
            outletDefaultArcSpin_->setValue(item.defaultArcDeg);
            outletFlowTolAboveSpin_->setValue(item.flowToleranceAbovePct);
            outletFlowTolBelowSpin_->setValue(item.flowToleranceBelowPct);
            outletPressTolAboveSpin_->setValue(item.pressureToleranceAbovePct);
            outletPressTolBelowSpin_->setValue(item.pressureToleranceBelowPct);
            refreshOutletLinkedNozzlesList(item);
            specificStack_->setCurrentIndex(PageOutlets);
            break;
        }
        case Section::Nozzles: {
            const auto& item = cat.nozzles[idx];
            nozzleKSpin_->setValue(item.flowConstant);
            nozzleNSpin_->setValue(item.flowIndex);
            nozzleCovSpin_->setValue(item.cov);
            nozzleRadiusASpin_->setValue(item.radiusEqA);
            nozzleRadiusBSpin_->setValue(item.radiusEqB);
            nozzleArcSpin_->setValue(item.arcDeg);
            setConvertedSpinValue(nozzleMinPSpin_, item.minPressureM,
                                  mHeadToDisplayPressure(item.minPressureM));
            setConvertedSpinValue(nozzleMaxPSpin_, item.maxPressureM,
                                  mHeadToDisplayPressure(item.maxPressureM));
            specificStack_->setCurrentIndex(PageNozzles);
            break;
        }
        case Section::OutletConnectors: {
            const auto& item = cat.outletConnectors[idx];
            setConvertedSpinValue(connHeightSpin_, item.heightAboveGroundM,
                                  mToDisplayLen(item.heightAboveGroundM));
            setConvertedSpinValue(connEquivDiamSpin_, item.equivLengthDiameterMm,
                                  mmToDisplayDiam(item.equivLengthDiameterMm));
            setConvertedSpinValue(connHlEquivLenSpin_, item.hlEquivLengthM,
                                  mToDisplayLen(item.hlEquivLengthM));
            specificStack_->setCurrentIndex(PageOutletConnectors);
            break;
        }
        case Section::LateralTakeOffs: {
            const auto& item = cat.lateralTakeOffs[idx];
            ltoMajorPipeTypeEdit_->setText(QString::fromStdString(item.majorPipeType));
            setConvertedSpinValue(ltoMinSubmainDiamSpin_, item.minSubmainDiameterMm,
                                  mmToDisplayDiam(item.minSubmainDiameterMm));
            setConvertedSpinValue(ltoLateralDiamSpin_, item.lateralDiameterMm,
                                  mmToDisplayDiam(item.lateralDiameterMm));
            specificStack_->setCurrentIndex(PageLateralTakeOffs);
            break;
        }
        case Section::Couplers: {
            const auto& item = cat.couplers[idx];
            portSummaryLabel_->setText(
                formatPortSummary(tr("Major"), item.majorPort) + QStringLiteral("\n") +
                formatPortSummary(tr("Minor"), item.minorPort));
            specificStack_->setCurrentIndex(PagePortSummary);
            break;
        }
        case Section::Elbows: {
            const auto& item = cat.elbows[idx];
            elbowAngleSpin_->setValue(item.bendAngleDeg);
            specificStack_->setCurrentIndex(PageElbows);
            break;
        }
        case Section::Tees: {
            const auto& item = cat.tees[idx];
            portSummaryLabel_->setText(
                formatPortSummary(tr("Major"), item.majorPort) + QStringLiteral("\n") +
                formatPortSummary(tr("Minor"), item.minorPort));
            specificStack_->setCurrentIndex(PagePortSummary);
            break;
        }
        case Section::Crosses: {
            const auto& item = cat.crosses[idx];
            portSummaryLabel_->setText(
                formatPortSummary(tr("Major"), item.majorPort) + QStringLiteral("\n") +
                formatPortSummary(tr("Minor"), item.minorPort));
            specificStack_->setCurrentIndex(PagePortSummary);
            break;
        }
        case Section::Wires: {
            const auto& item = cat.wires[idx];
            wireTypeEdit_->setText(QString::fromStdString(item.wireType));
            wireSizeSpin_->setValue(item.nominalSize);
            wireResistanceSpin_->setValue(item.resistance);
            wireVoltageSpin_->setValue(item.voltageRating);
            specificStack_->setCurrentIndex(PageWires);
            break;
        }
        case Section::Controllers: {
            const auto& item = cat.controllers[idx];
            controllerStationsSpin_->setValue(item.stationCount);
            specificStack_->setCurrentIndex(PageControllers);
            break;
        }
        case Section::Lights: {
            const auto& item = cat.lights[idx];
            lightRatingWSpin_->setValue(item.ratingW);
            lightVoltageVSpin_->setValue(item.nominalVoltageV);
            lightVoltTolAboveSpin_->setValue(item.voltToleranceAbovePct);
            lightVoltTolBelowSpin_->setValue(item.voltToleranceBelowPct);
            specificStack_->setCurrentIndex(PageLights);
            break;
        }
        case Section::OtherElectrics: {
            const auto& item = cat.otherElectrics[idx];
            otherElecRatingWSpin_->setValue(item.ratingW);
            otherElecVoltageVSpin_->setValue(item.voltageV);
            specificStack_->setCurrentIndex(PageOtherElectrics);
            break;
        }
        case Section::Miscellaneous: {
            const auto& item = cat.miscellaneous[idx];
            setConvertedSpinValue(miscSize1Spin_, item.size1Mm, mmToDisplayDiam(item.size1Mm));
            setConvertedSpinValue(miscSize2Spin_, item.size2Mm, mmToDisplayDiam(item.size2Mm));
            specificStack_->setCurrentIndex(PageMiscellaneous);
            break;
        }
        case Section::PipeFittingMatches: {
            const auto& e = cat.pipeFittingMatches[idx];
            pfmPipeTypeEdit_->setText(QString::fromStdString(e.pipeType));
            const int gIdx = pfmGenderCombo_->findData(static_cast<int>(e.gender));
            pfmGenderCombo_->setCurrentIndex(gIdx >= 0 ? gIdx : 0);
            pfmConnTypeEdit_->setText(QString::fromStdString(e.connectionType));
            pfmFittingTypeEdit_->setText(QString::fromStdString(e.fittingType));
            pfmMaxAngleSpin_->setValue(e.maxAngleDeg);
            pfmExtraPctSpin_->setValue(e.extraAllowancePct);
            setConvertedSpinValue(pfmRoundingSpin_, e.roundingM, mToDisplayLen(e.roundingM));
            setConvertedSpinValue(pfmRollLenSpin_, e.rollLengthM, mToDisplayLen(e.rollLengthM));
            specificStack_->setCurrentIndex(PagePipeFittingMatch);
            break;
        }
        case Section::SupplierMultipliers: {
            const auto& e = cat.supplierMultipliers[idx];
            supCodeEdit_->setText(QString::fromStdString(e.supplierCode));
            supDescEdit_->setText(QString::fromStdString(e.description));
            const int bpIdx = supBasePriceCombo_->findData(static_cast<int>(e.basePrice));
            supBasePriceCombo_->setCurrentIndex(bpIdx >= 0 ? bpIdx : 0);
            supMultASpin_->setValue(e.multiplierA);
            supMultBCheck_->setChecked(e.multiplierBEnabled);
            supMultBSpin_->setValue(e.multiplierB);
            supMultCCheck_->setChecked(e.multiplierCEnabled);
            supMultCSpin_->setValue(e.multiplierC);
            supMultDCheck_->setChecked(e.multiplierDEnabled);
            supMultDSpin_->setValue(e.multiplierD);
            specificStack_->setCurrentIndex(PageSupplierMultiplier);
            break;
        }
    }

    refreshAssemblyEditor();
    refreshConnectionPortEditors();
}

void CatalogEditorWindow::refreshStatusBar() {
    const std::optional<std::filesystem::path> fp = session_->filePath();
    const QString fileName =
        fp.has_value() ? QFileInfo(QString::fromStdWString(fp->wstring())).fileName()
                       : tr("Untitled Catalog");
    const bool dirty = session_->isDirty();

    QString title = QStringLiteral("%1[*] - Component Catalog Editor").arg(fileName);
    setWindowTitle(title);
    setWindowModified(dirty);

    fileStatusLabel_->setText(dirty ? fileName + QStringLiteral("*") : fileName);
    unitsStatusLabel_->setText(
        tr("Units: %1").arg(formatUnitPresetShort(unitPreset_)));
    itemCountStatusLabel_->setText(
        tr("Items: %1").arg(static_cast<qulonglong>(totalItemCount())));
}

void CatalogEditorWindow::refreshActionStates() {
    undoAction_->setEnabled(session_->canUndo());
    redoAction_->setEnabled(session_->canRedo());

    const Section sec = currentSection();
    const bool hasSelection = selectedItemIndex().has_value();
    const bool isGroup = isComponentGroupSection(sec);
    const bool canAssemble = isGroup && sec != Section::Pipes && sec != Section::Tapes &&
                             sec != Section::Wires;
    const bool isOutlet = (sec == Section::Outlets);

    editItemAction_->setEnabled(hasSelection);
    deleteItemAction_->setEnabled(hasSelection);
    copyAction_->setEnabled(hasSelection && isGroup);
    pasteAction_->setEnabled(clipboardGroup_.has_value() && !clipboardItemId_.empty());
    copyPasteAction_->setEnabled(hasSelection && isGroup);

    if (newAssemblyAction_) newAssemblyAction_->setEnabled(canAssemble);
    if (editAssemblyAction_) editAssemblyAction_->setEnabled(canAssemble && hasSelection);
    if (addToAssemblyAction_) addToAssemblyAction_->setEnabled(canAssemble && hasSelection);
    if (removeFromAssemblyAction_) {
        const bool hasSubSel = subPaneAssemblyTable_ && subPaneAssemblyTable_->currentRow() >= 0;
        const bool hasInspSel = assemblyTable_ && assemblyTable_->currentRow() >= 0;
        removeFromAssemblyAction_->setEnabled(canAssemble && (hasSubSel || hasInspSel));
    }
    if (finishAssemblyAction_) finishAssemblyAction_->setEnabled(canAssemble && hasSelection);

    if (editNozzlesAction_) editNozzlesAction_->setEnabled(isOutlet && hasSelection);
    if (addNozzlesAction_) addNozzlesAction_->setEnabled(isOutlet && hasSelection);
    if (removeNozzlesAction_) removeNozzlesAction_->setEnabled(isOutlet && hasSelection);
}

void CatalogEditorWindow::setUnitPreset(UnitPreset preset) {
    if (unitPreset_ != preset && !resolvePendingInspectorEdits()) {
        // Cancelled: put the menu check marks back on the active preset.
        if (unitsMetricAction_ && unitsUsAction_) {
            QSignalBlocker bm(unitsMetricAction_);
            QSignalBlocker bu(unitsUsAction_);
            unitsMetricAction_->setChecked(unitPreset_ == UnitPreset::Metric);
            unitsUsAction_->setChecked(unitPreset_ == UnitPreset::US);
        }
        return;
    }
    if (unitsMetricAction_ && unitsUsAction_) {
        QSignalBlocker bm(unitsMetricAction_);
        QSignalBlocker bu(unitsUsAction_);
        unitsMetricAction_->setChecked(preset == UnitPreset::Metric);
        unitsUsAction_->setChecked(preset == UnitPreset::US);
    }
    if (unitPreset_ == preset) {
        return;
    }
    unitPreset_ = preset;
    if (curveFitPanel_) {
        curveFitPanel_->setUnitPreset(preset);
    }
    refreshInspectorUnitLabels();
    refreshTable();
    refreshRecordNavigator();
    refreshSubPane();
    refreshInspector();
    syncCurveFitPanel();
    refreshStatusBar();
}

UnitPreset CatalogEditorWindow::unitPreset() const {
    return unitPreset_;
}

void CatalogEditorWindow::setThemeMode(irrigation::ui::style::ThemeMode mode) {
    themeMode_ = mode;
    if (curveFitPanel_) {
        curveFitPanel_->setThemeMode(mode);
    }
    refreshIcons();
}

irrigation::ui::style::ThemeMode CatalogEditorWindow::themeMode() const {
    return themeMode_;
}

void CatalogEditorWindow::setError(ErrorCode code, const QString& message) {
    lastErrorCode_ = code;
    lastError_ = message;
    statusBar()->showMessage(message, kDefaultStatusMessageMs);
    emit errorOccurred(code, message);
}

void CatalogEditorWindow::clearError() {
    lastErrorCode_ = ErrorCode::Ok;
    lastError_.clear();
}

void CatalogEditorWindow::showInteractiveError(const QString& title,
                                               const QString& fallbackMessage) {
    const QString detail = lastError_.isEmpty() ? fallbackMessage : lastError_;
    QMessageBox::warning(this, title, detail);
}

bool CatalogEditorWindow::newCatalog() {
    const Status st = session_->newCatalog();
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to create a new catalog.")));
        return false;
    }
    clearError();
    refreshAll();
    statusBar()->showMessage(tr("New catalog created"), kDefaultStatusMessageMs);
    emit catalogChanged();
    return true;
}

bool CatalogEditorWindow::seedReferenceCatalog() {
    const Status st = session_->seedReferenceCatalog();
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to seed reference catalog.")));
        return false;
    }
    clearError();
    refreshAll();
    statusBar()->showMessage(
        tr("Seeded reference catalog (%1 items)")
            .arg(static_cast<qulonglong>(totalItemCount())),
        kDefaultStatusMessageMs);
    emit catalogChanged();
    return true;
}

bool CatalogEditorWindow::openCatalogFile(const QString& filePath) {
    if (filePath.trimmed().isEmpty()) {
        setError(ErrorCode::InvalidArgument, tr("No catalog file path specified."));
        return false;
    }
    const Status st = session_->openCatalog(toFileSystemPath(filePath));
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to open catalog file.")));
        return false;
    }
    clearError();
    addRecentFile(filePath);
    refreshAll();
    statusBar()->showMessage(tr("Opened %1").arg(QFileInfo(filePath).fileName()),
                             kDefaultStatusMessageMs);
    emit catalogChanged();
    return true;
}

bool CatalogEditorWindow::saveCatalog() {
    if (!session_->filePath().has_value()) {
        setError(ErrorCode::InvalidArgument,
                 tr("No file path assigned to the catalog. Use Save Copy As."));
        return false;
    }
    const Status st = session_->saveCatalog();
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to save catalog file.")));
        return false;
    }
    clearError();
    refreshStatusBar();
    refreshActionStates();
    statusBar()->showMessage(
        tr("Saved %1").arg(QFileInfo(QString::fromStdWString(session_->filePath()->wstring()))
                               .fileName()),
        kDefaultStatusMessageMs);
    emit catalogChanged();
    return true;
}

bool CatalogEditorWindow::saveCatalogCopyAs(const QString& filePath) {
    if (filePath.trimmed().isEmpty()) {
        setError(ErrorCode::InvalidArgument, tr("No destination file path specified."));
        return false;
    }
    const Status st = session_->saveCopyAs(toFileSystemPath(filePath));
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to save catalog copy.")));
        return false;
    }
    clearError();
    addRecentFile(filePath);
    refreshStatusBar();
    refreshActionStates();
    updateWindowMenu();
    statusBar()->showMessage(tr("Saved %1").arg(QFileInfo(filePath).fileName()),
                             kDefaultStatusMessageMs);
    emit catalogChanged();
    return true;
}

bool CatalogEditorWindow::mergeCatalogFile(const QString& filePath) {
    if (filePath.trimmed().isEmpty()) {
        setError(ErrorCode::InvalidArgument, tr("No catalog file path specified to merge."));
        return false;
    }
    const auto res = session_->mergeFromFile(toFileSystemPath(filePath));
    if (!res.ok()) {
        setError(res.error, res.message.empty() ? tr("Failed to merge catalog file.")
                                                : QString::fromStdString(res.message));
        return false;
    }
    clearError();
    refreshAll();
    statusBar()->showMessage(
        tr("Merged: %1 added, %2 skipped")
            .arg(res.value->itemsAdded)
            .arg(res.value->itemsSkippedDuplicate),
        kDefaultStatusMessageMs);
    emit catalogChanged();
    return true;
}

bool CatalogEditorWindow::undoAction() {
    if (!resolvePendingInspectorEdits()) {
        return false;
    }
    const Status st = session_->undo();
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Nothing to undo.")));
        refreshActionStates();
        return false;
    }
    clearError();
    refreshAll();
    statusBar()->showMessage(tr("Undid last change"), kDefaultStatusMessageMs);
    emit catalogChanged();
    return true;
}

bool CatalogEditorWindow::redoAction() {
    if (!resolvePendingInspectorEdits()) {
        return false;
    }
    const Status st = session_->redo();
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Nothing to redo.")));
        refreshActionStates();
        return false;
    }
    clearError();
    refreshAll();
    statusBar()->showMessage(tr("Redid last change"), kDefaultStatusMessageMs);
    emit catalogChanged();
    return true;
}

bool CatalogEditorWindow::runCurveFit(CurveFitKind kind,
                                      const std::vector<DataPoint>& points,
                                      CurveFitResult* outResult) {
    CurveFitDialog dialog(irrigation::core::createCurveFitter(), this);
    dialog.setCurveKind(kind);
    dialog.setDataPoints(points);
    if (!dialog.calculateFit()) {
        setError(dialog.lastErrorCode(), dialog.lastError());
        return false;
    }
    clearError();
    if (outResult && dialog.lastResult().has_value()) {
        *outResult = *dialog.lastResult();
    }
    return true;
}

const irrigation::core::ICatalogSession& CatalogEditorWindow::catalogSession() const {
    return *session_;
}

QString CatalogEditorWindow::lastError() const {
    return lastError_;
}

ErrorCode CatalogEditorWindow::lastErrorCode() const {
    return lastErrorCode_;
}

CurveFitPanel* CatalogEditorWindow::curveFitPanel() const {
    return curveFitPanel_;
}

QDockWidget* CatalogEditorWindow::curveFitDock() const {
    return curveFitDock_;
}

Section CatalogEditorWindow::currentSection() const {
    const QListWidgetItem* item = groupList_->currentItem();
    if (!item) {
        return Section::Pipes;
    }
    return static_cast<Section>(item->data(Qt::UserRole).toInt());
}

std::optional<std::size_t> CatalogEditorWindow::selectedItemIndex() const {
    const int row = itemTable_->currentRow();
    if (row < 0 || row >= itemTable_->rowCount()) {
        return std::nullopt;
    }
    const QTableWidgetItem* it = itemTable_->item(row, 0);
    if (!it) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(it->data(Qt::UserRole).toULongLong());
}

std::size_t CatalogEditorWindow::sectionItemCount(Section section) const {
    const CatalogSnapshot& c = session_->currentCatalog();
    switch (section) {
        case Section::Pipes: return c.pipes.size();
        case Section::Tapes: return c.tapes.size();
        case Section::Valves: return c.valves.size();
        case Section::OtherHydraulics: return c.otherHydraulics.size();
        case Section::Pumps: return c.pumps.size();
        case Section::Outlets: return c.outlets.size();
        case Section::Nozzles: return c.nozzles.size();
        case Section::OutletConnectors: return c.outletConnectors.size();
        case Section::LateralTakeOffs: return c.lateralTakeOffs.size();
        case Section::Couplers: return c.couplers.size();
        case Section::Elbows: return c.elbows.size();
        case Section::Tees: return c.tees.size();
        case Section::Crosses: return c.crosses.size();
        case Section::Wires: return c.wires.size();
        case Section::Controllers: return c.controllers.size();
        case Section::Lights: return c.lights.size();
        case Section::OtherElectrics: return c.otherElectrics.size();
        case Section::Miscellaneous: return c.miscellaneous.size();
        case Section::PipeFittingMatches: return c.pipeFittingMatches.size();
        case Section::SupplierMultipliers: return c.supplierMultipliers.size();
    }
    return 0;
}

std::size_t CatalogEditorWindow::totalItemCount() const {
    std::size_t total = 0;
    for (int i = 0; i < 18; ++i) {
        total += sectionItemCount(static_cast<Section>(i));
    }
    return total;
}

bool CatalogEditorWindow::isComponentGroupSection(Section section) const {
    return static_cast<int>(section) < 18;
}

CatalogGroup CatalogEditorWindow::sectionToGroup(Section section) const {
    return static_cast<CatalogGroup>(static_cast<int>(section));
}

double CatalogEditorWindow::mmToDisplayDiam(double mm) const {
    const auto u = UnitSettings::fromPreset(unitPreset_);
    return irrigation::core::convertLength(mm, LengthUnit::Millimeter, u.diameter);
}

double CatalogEditorWindow::displayDiamToMm(double val) const {
    const auto u = UnitSettings::fromPreset(unitPreset_);
    return irrigation::core::convertLength(val, u.diameter, LengthUnit::Millimeter);
}

double CatalogEditorWindow::mToDisplayLen(double m) const {
    const auto u = UnitSettings::fromPreset(unitPreset_);
    return irrigation::core::convertLength(m, LengthUnit::Meter, u.distance);
}

double CatalogEditorWindow::displayLenToM(double val) const {
    const auto u = UnitSettings::fromPreset(unitPreset_);
    return irrigation::core::convertLength(val, u.distance, LengthUnit::Meter);
}

double CatalogEditorWindow::mHeadToDisplayPressure(double mHead) const {
    const auto u = UnitSettings::fromPreset(unitPreset_);
    return irrigation::core::convertPressure(mHead, PressureUnit::MeterHead, u.pressure);
}

double CatalogEditorWindow::displayPressureToMHead(double val) const {
    const auto u = UnitSettings::fromPreset(unitPreset_);
    return irrigation::core::convertPressure(val, u.pressure, PressureUnit::MeterHead);
}

double CatalogEditorWindow::m3hToDisplayFlow(double m3h) const {
    const auto u = UnitSettings::fromPreset(unitPreset_);
    return irrigation::core::convertFlow(m3h, FlowUnit::CubicMetersPerHour, u.flow);
}

double CatalogEditorWindow::displayFlowToM3h(double val) const {
    const auto u = UnitSettings::fromPreset(unitPreset_);
    return irrigation::core::convertFlow(val, u.flow, FlowUnit::CubicMetersPerHour);
}

double CatalogEditorWindow::lhToDisplayFlow(double lh) const {
    const auto u = UnitSettings::fromPreset(unitPreset_);
    return irrigation::core::convertFlow(lh, FlowUnit::LitersPerHour, u.flow);
}

double CatalogEditorWindow::displayFlowToLh(double val) const {
    const auto u = UnitSettings::fromPreset(unitPreset_);
    return irrigation::core::convertFlow(val, u.flow, FlowUnit::LitersPerHour);
}

bool CatalogEditorWindow::maybeSave() {
    // Inspector edits are not part of the session until applied; closing / replacing
    // the catalog would silently drop them.
    if (!resolvePendingInspectorEdits()) {
        return false;
    }
    if (!session_->isDirty()) {
        return true;
    }

    const QMessageBox::StandardButton choice = QMessageBox::warning(
        this,
        tr("Unsaved Catalog Changes"),
        tr("The catalog has unsaved changes.\nDo you want to save your changes?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);

    if (choice == QMessageBox::Save) {
        onSaveTriggered();
        return !session_->isDirty();
    }
    return choice == QMessageBox::Discard;
}

void CatalogEditorWindow::closeEvent(QCloseEvent* event) {
    if (maybeSave()) {
        event->accept();
    } else {
        event->ignore();
    }
}

void CatalogEditorWindow::onNewTriggered() {
    if (!maybeSave()) {
        return;
    }
    if (!newCatalog()) {
        showInteractiveError(tr("New Catalog Error"), tr("Unable to create catalog."));
    }
}

void CatalogEditorWindow::onOpenTriggered() {
    if (!maybeSave()) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open Catalog"), QString(), catalogFileFilter());
    if (path.isEmpty()) {
        return;
    }
    if (!openCatalogFile(path)) {
        showInteractiveError(tr("Open Catalog Error"), tr("Unable to open catalog file."));
    }
}

void CatalogEditorWindow::onSaveTriggered() {
    if (!session_->filePath().has_value()) {
        onSaveCopyAsTriggered();
        return;
    }
    if (!saveCatalog()) {
        showInteractiveError(tr("Save Catalog Error"), tr("Unable to save catalog file."));
    }
}

void CatalogEditorWindow::onSaveCopyAsTriggered() {
    const QString ext = QString::fromUtf8(irrigation::core::kCatalogFileExtension);
    QString path = QFileDialog::getSaveFileName(
        this, tr("Save Catalog Copy As"), QStringLiteral("catalog") + ext, catalogFileFilter());
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += ext;
    }
    if (!saveCatalogCopyAs(path)) {
        showInteractiveError(tr("Save Catalog Error"), tr("Unable to save catalog copy."));
    }
}

void CatalogEditorWindow::onMergeTriggered() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Merge Catalog"), QString(), catalogFileFilter());
    if (path.isEmpty()) {
        return;
    }
    if (!mergeCatalogFile(path)) {
        showInteractiveError(tr("Merge Catalog Error"), tr("Unable to merge catalog file."));
    }
}

void CatalogEditorWindow::onSeedReferenceTriggered() {
    if (!maybeSave()) {
        return;
    }
    if (!seedReferenceCatalog()) {
        showInteractiveError(tr("Seed Reference Catalog Error"),
                             tr("Unable to seed reference catalog."));
    }
}

void CatalogEditorWindow::onUndoTriggered() {
    (void)undoAction();
}

void CatalogEditorWindow::onRedoTriggered() {
    (void)redoAction();
}

void CatalogEditorWindow::onAddItemTriggered() {
    if (!resolvePendingInspectorEdits()) {
        return;
    }
    const Section section = currentSection();
    const QString prefix = sectionIdPrefix(section);

    const Status st = session_->applyMutation(
        "Add " + sectionDisplayName(section).toStdString(),
        [section, prefix](CatalogSnapshot& cat) -> Status {
            switch (section) {
                case Section::Pipes: {
                    irrigation::core::PipeCatalogItem item;
                    item.base.id = generateUniqueId(cat.pipes, prefix);
                    item.base.description = "New Pipe";
                    item.base.supplierCode = "GENR";
                    item.actualDiameterMm = 25.0;
                    item.nominalDiameterMm = 25.0;
                    item.roughnessC = 140.0;
                    item.priceBasis = PriceBasis::PerLength;
                    cat.pipes.push_back(std::move(item));
                    break;
                }
                case Section::Tapes: {
                    irrigation::core::TapeCatalogItem item;
                    item.base.id = generateUniqueId(cat.tapes, prefix);
                    item.base.description = "New Tape (Dripline)";
                    item.base.supplierCode = "GENR";
                    item.base.usageCode = "L";
                    item.base.isAssembly = false;
                    item.pipeType = "LDP";
                    item.nominalDiameterMm = 16.0;
                    item.actualDiameterMm = 13.8;
                    item.roughnessC = 140.0;
                    item.defaultInletPressureM = 10.0;
                    item.useIterationMethod = true;
                    item.emitterIndexN = 0.5;
                    item.emitterSpacingM = 0.4;
                    item.priceBasis = PriceBasis::PerLength;
                    cat.tapes.push_back(std::move(item));
                    break;
                }
                case Section::Valves: {
                    irrigation::core::ValveCatalogItem item;
                    item.base.id = generateUniqueId(cat.valves, prefix);
                    item.base.description = "New Valve";
                    item.base.supplierCode = "GENR";
                    cat.valves.push_back(std::move(item));
                    break;
                }
                case Section::OtherHydraulics: {
                    irrigation::core::OtherHydraulicCatalogItem item;
                    item.base.id = generateUniqueId(cat.otherHydraulics, prefix);
                    item.base.description = "New Hydraulic Item";
                    item.base.supplierCode = "GENR";
                    cat.otherHydraulics.push_back(std::move(item));
                    break;
                }
                case Section::Pumps: {
                    irrigation::core::PumpCatalogItem item;
                    item.base.id = generateUniqueId(cat.pumps, prefix);
                    item.base.description = "New Pump";
                    item.base.supplierCode = "GENR";
                    cat.pumps.push_back(std::move(item));
                    break;
                }
                case Section::Outlets: {
                    irrigation::core::OutletCatalogItem item;
                    item.base.id = generateUniqueId(cat.outlets, prefix);
                    item.base.description = "New Outlet";
                    item.base.supplierCode = "GENR";
                    cat.outlets.push_back(std::move(item));
                    break;
                }
                case Section::Nozzles: {
                    irrigation::core::NozzleCatalogItem item;
                    item.base.id = generateUniqueId(cat.nozzles, prefix);
                    item.base.description = "New Nozzle";
                    item.base.supplierCode = "GENR";
                    cat.nozzles.push_back(std::move(item));
                    break;
                }
                case Section::OutletConnectors: {
                    irrigation::core::OutletConnectorCatalogItem item;
                    item.base.id = generateUniqueId(cat.outletConnectors, prefix);
                    item.base.description = "New Outlet Connector";
                    item.base.supplierCode = "GENR";
                    cat.outletConnectors.push_back(std::move(item));
                    break;
                }
                case Section::LateralTakeOffs: {
                    irrigation::core::LateralTakeOffCatalogItem item;
                    item.base.id = generateUniqueId(cat.lateralTakeOffs, prefix);
                    item.base.description = "New Lateral Take-Off";
                    item.base.supplierCode = "GENR";
                    cat.lateralTakeOffs.push_back(std::move(item));
                    break;
                }
                case Section::Couplers: {
                    irrigation::core::CouplerCatalogItem item;
                    item.base.id = generateUniqueId(cat.couplers, prefix);
                    item.base.description = "New Coupler";
                    item.base.supplierCode = "GENR";
                    cat.couplers.push_back(std::move(item));
                    break;
                }
                case Section::Elbows: {
                    irrigation::core::ElbowCatalogItem item;
                    item.base.id = generateUniqueId(cat.elbows, prefix);
                    item.base.description = "New Elbow";
                    item.base.supplierCode = "GENR";
                    cat.elbows.push_back(std::move(item));
                    break;
                }
                case Section::Tees: {
                    irrigation::core::TeeCatalogItem item;
                    item.base.id = generateUniqueId(cat.tees, prefix);
                    item.base.description = "New Tee";
                    item.base.supplierCode = "GENR";
                    cat.tees.push_back(std::move(item));
                    break;
                }
                case Section::Crosses: {
                    irrigation::core::CrossCatalogItem item;
                    item.base.id = generateUniqueId(cat.crosses, prefix);
                    item.base.description = "New Cross";
                    item.base.supplierCode = "GENR";
                    cat.crosses.push_back(std::move(item));
                    break;
                }
                case Section::Wires: {
                    irrigation::core::WireCatalogItem item;
                    item.base.id = generateUniqueId(cat.wires, prefix);
                    item.base.description = "New Wire";
                    item.base.supplierCode = "GENR";
                    cat.wires.push_back(std::move(item));
                    break;
                }
                case Section::Controllers: {
                    irrigation::core::ControllerCatalogItem item;
                    item.base.id = generateUniqueId(cat.controllers, prefix);
                    item.base.description = "New Controller";
                    item.base.supplierCode = "GENR";
                    cat.controllers.push_back(std::move(item));
                    break;
                }
                case Section::Lights: {
                    irrigation::core::LightCatalogItem item;
                    item.base.id = generateUniqueId(cat.lights, prefix);
                    item.base.description = "New Light";
                    item.base.supplierCode = "GENR";
                    cat.lights.push_back(std::move(item));
                    break;
                }
                case Section::OtherElectrics: {
                    irrigation::core::OtherElectricCatalogItem item;
                    item.base.id = generateUniqueId(cat.otherElectrics, prefix);
                    item.base.description = "New Electric Item";
                    item.base.supplierCode = "GENR";
                    cat.otherElectrics.push_back(std::move(item));
                    break;
                }
                case Section::Miscellaneous: {
                    irrigation::core::MiscellaneousCatalogItem item;
                    item.base.id = generateUniqueId(cat.miscellaneous, prefix);
                    item.base.description = "New Misc Item";
                    item.base.supplierCode = "GENR";
                    cat.miscellaneous.push_back(std::move(item));
                    break;
                }
                case Section::PipeFittingMatches: {
                    irrigation::core::PipeFittingMatchEntry e;
                    e.pipeType = generateUniquePipeType(cat.pipeFittingMatches);
                    e.connectionType = "S";
                    e.fittingType = e.pipeType;
                    cat.pipeFittingMatches.push_back(std::move(e));
                    break;
                }
                case Section::SupplierMultipliers: {
                    irrigation::core::SupplierMultiplierEntry e;
                    e.supplierCode = generateUniqueSupplierCode(cat.supplierMultipliers);
                    e.description = "New Supplier";
                    e.multiplierA = 1.0;
                    cat.supplierMultipliers.push_back(std::move(e));
                    break;
                }
            }
            return Status::success();
        });

    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to add item.")));
        return;
    }

    clearError();
    refreshAll();
    // Select the NEW item by its catalog index: the visible row order may differ from
    // catalog order (filter / sort), so the last visible row is not necessarily it.
    const std::size_t newIdx = sectionItemCount(section) - 1;
    if (!selectItemByCatalogIndex(newIdx) && !searchEdit_->text().isEmpty()) {
        searchEdit_->clear();  // new item hidden by the active filter -> show everything
        selectItemByCatalogIndex(newIdx);
    }
    statusBar()->showMessage(tr("Added item to %1").arg(sectionDisplayName(section)),
                             kDefaultStatusMessageMs);
    emit catalogChanged();
}

void CatalogEditorWindow::onDeleteItemTriggered() {
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    if (!optIdx.has_value()) {
        return;
    }
    const Section section = currentSection();
    const std::size_t idx = *optIdx;

    if (warnBeforeDelete_) {
        const QTableWidgetItem* keyItem = itemTable_->item(itemTable_->currentRow(), 0);
        const QString what = keyItem ? keyItem->text() : QString();
        const auto choice = QMessageBox::question(
            this, tr("Delete Item"),
            tr("Delete '%1' from %2?").arg(what, sectionDisplayName(section)),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (choice != QMessageBox::Yes) {
            return;
        }
    }

    const Status st = session_->applyMutation(
        "Delete " + sectionDisplayName(section).toStdString(),
        [this, section, idx](CatalogSnapshot& cat) -> Status {
            // Referential-integrity delete guard (FH-P2-17)
            if (isComponentGroupSection(section)) {
                const CatalogItemBase* base = getBaseForSection(cat, section, idx);
                if (!base) {
                    return Status::failure(ErrorCode::NotFound, "Item index out of range.");
                }
                const CatalogGroup grp = sectionToGroup(section);
                const QStringList refs = findReferencingItems(cat, grp, base->id);
                if (!refs.isEmpty()) {
                    return Status::failure(
                        ErrorCode::ValidationFailed,
                        tr("Cannot delete '%1': still referenced by %2.")
                            .arg(QString::fromStdString(base->id),
                                 refs.join(QStringLiteral(", ")))
                            .toStdString());
                }
            } else if (section == Section::PipeFittingMatches) {
                if (idx >= cat.pipeFittingMatches.size()) {
                    return Status::failure(ErrorCode::NotFound, "Entry index out of range.");
                }
                const std::string& pipeType = cat.pipeFittingMatches[idx].pipeType;
                const std::size_t countSameType = static_cast<std::size_t>(std::count_if(
                    cat.pipeFittingMatches.begin(), cat.pipeFittingMatches.end(),
                    [&](const auto& e) { return e.pipeType == pipeType; }));
                if (countSameType <= 1) {
                    const Status delSt = manager_->validatePipeTypeDeletion(cat, pipeType);
                    if (!delSt.ok()) {
                        return delSt;
                    }
                }
            }

            auto eraseAt = [idx](auto& vec) -> Status {
                if (idx >= vec.size()) {
                    return Status::failure(ErrorCode::NotFound, "Item index out of range.");
                }
                vec.erase(vec.begin() + static_cast<std::ptrdiff_t>(idx));
                return Status::success();
            };

            switch (section) {
                case Section::Pipes: return eraseAt(cat.pipes);
                case Section::Tapes: return eraseAt(cat.tapes);
                case Section::Valves: return eraseAt(cat.valves);
                case Section::OtherHydraulics: return eraseAt(cat.otherHydraulics);
                case Section::Pumps: return eraseAt(cat.pumps);
                case Section::Outlets: return eraseAt(cat.outlets);
                case Section::Nozzles: return eraseAt(cat.nozzles);
                case Section::OutletConnectors: return eraseAt(cat.outletConnectors);
                case Section::LateralTakeOffs: return eraseAt(cat.lateralTakeOffs);
                case Section::Couplers: return eraseAt(cat.couplers);
                case Section::Elbows: return eraseAt(cat.elbows);
                case Section::Tees: return eraseAt(cat.tees);
                case Section::Crosses: return eraseAt(cat.crosses);
                case Section::Wires: return eraseAt(cat.wires);
                case Section::Controllers: return eraseAt(cat.controllers);
                case Section::Lights: return eraseAt(cat.lights);
                case Section::OtherElectrics: return eraseAt(cat.otherElectrics);
                case Section::Miscellaneous: return eraseAt(cat.miscellaneous);
                case Section::PipeFittingMatches: return eraseAt(cat.pipeFittingMatches);
                case Section::SupplierMultipliers: return eraseAt(cat.supplierMultipliers);
            }
            return Status::failure(ErrorCode::InvalidArgument, "Unknown section.");
        });

    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to delete item.")));
        return;
    }

    clearError();
    refreshAll();
    statusBar()->showMessage(tr("Deleted item from %1").arg(sectionDisplayName(section)),
                             kDefaultStatusMessageMs);
    emit catalogChanged();
}

void CatalogEditorWindow::onCopyComponentTriggered() {
    const Section section = currentSection();
    if (!isComponentGroupSection(section)) {
        return;
    }
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    if (!optIdx.has_value()) {
        return;
    }
    const CatalogItemBase* base = getBaseForSection(session_->currentCatalog(), section, *optIdx);
    if (!base) {
        return;
    }
    clipboardGroup_ = sectionToGroup(section);
    clipboardItemId_ = base->id;
    refreshActionStates();
    statusBar()->showMessage(
        tr("Copied %1").arg(QString::fromStdString(clipboardItemId_)),
        kDefaultStatusMessageMs);
}

void CatalogEditorWindow::onPasteComponentTriggered() {
    if (!clipboardGroup_.has_value() || clipboardItemId_.empty()) {
        return;
    }
    if (!resolvePendingInspectorEdits()) {
        return;
    }
    const CatalogGroup grp = *clipboardGroup_;
    const std::string srcId = clipboardItemId_;
    std::string newId;

    const Status st = session_->applyMutation(
        "Paste component " + srcId,
        [this, grp, srcId, &newId](CatalogSnapshot& cat) -> Status {
            const auto res = manager_->copyPasteComponent(cat, grp, srcId);
            if (!res.ok()) {
                return Status::failure(res.error, res.message, res.diagnostics);
            }
            newId = *res.value;
            return Status::success(res.diagnostics);
        });

    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to paste component.")));
        return;
    }

    clearError();
    refreshAll();
    statusBar()->showMessage(
        tr("Pasted component as %1").arg(QString::fromStdString(newId)),
        kDefaultStatusMessageMs);
    emit catalogChanged();
}

void CatalogEditorWindow::onCopyPasteComponentTriggered() {
    onCopyComponentTriggered();
    if (clipboardGroup_.has_value() && !clipboardItemId_.empty()) {
        onPasteComponentTriggered();
    }
}

void CatalogEditorWindow::onCurveFitTriggered() {
    if (!curveFitDock_) {
        return;
    }
    const bool show = !curveFitDock_->isVisible();
    curveFitDock_->setVisible(show);
    if (show) {
        curveFitDock_->raise();
        syncCurveFitPanel();
    }
}

void CatalogEditorWindow::applyFittedCurveToSelected(const CurveFitResult& result) {
    if (!resolvePendingInspectorEdits()) {
        return;
    }
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    const Section section = currentSection();
    if (!optIdx.has_value()) {
        statusBar()->showMessage(
            tr("Curve fit calculated (A=%1, B=%2, C=%3, R\u00B2=%4). Select a matching item to apply.")
                .arg(formatSignificant(result.coeffA, 5))
                .arg(formatSignificant(result.coeffB, 5))
                .arg(formatSignificant(result.coeffC, 5))
                .arg(formatNumber(result.rSquared, 4)),
            kDefaultStatusMessageMs);
        return;
    }

    const std::size_t idx = *optIdx;
    bool applied = false;

    const Status st = session_->applyMutation(
        "Apply curve fit coefficients",
        [section, idx, result, &applied](CatalogSnapshot& cat) -> Status {
            switch (result.kind) {
                case CurveFitKind::OutletFlow:
                    if (section == Section::Nozzles && idx < cat.nozzles.size()) {
                        cat.nozzles[idx].flowConstant = result.coeffA;
                        cat.nozzles[idx].flowIndex = result.coeffB;
                        applied = true;
                    } else if (section == Section::Outlets && idx < cat.outlets.size()) {
                        const std::string& defNz = cat.outlets[idx].defaultNozzleId;
                        for (auto& nz : cat.nozzles) {
                            if (nz.base.id == defNz) {
                                nz.flowConstant = result.coeffA;
                                nz.flowIndex = result.coeffB;
                                applied = true;
                                break;
                            }
                        }
                    }
                    break;
                case CurveFitKind::OutletRadius:
                    if (section == Section::Nozzles && idx < cat.nozzles.size()) {
                        cat.nozzles[idx].radiusEqA = result.coeffA;
                        cat.nozzles[idx].radiusEqB = result.coeffB;
                        applied = true;
                    } else if (section == Section::Outlets && idx < cat.outlets.size()) {
                        const std::string& defNz = cat.outlets[idx].defaultNozzleId;
                        for (auto& nz : cat.nozzles) {
                            if (nz.base.id == defNz) {
                                nz.radiusEqA = result.coeffA;
                                nz.radiusEqB = result.coeffB;
                                applied = true;
                                break;
                            }
                        }
                    }
                    break;
                case CurveFitKind::ValveHeadlossPower:
                case CurveFitKind::ValveHeadlossWithIntercept:
                    if (section == Section::Valves && idx < cat.valves.size()) {
                        cat.valves[idx].headlossConstant = result.coeffA;
                        cat.valves[idx].headlossIndex = result.coeffB;
                        cat.valves[idx].headlossIntercept = result.coeffC;
                        applied = true;
                    } else if (section == Section::OtherHydraulics &&
                               idx < cat.otherHydraulics.size()) {
                        cat.otherHydraulics[idx].headlossConstant = result.coeffA;
                        cat.otherHydraulics[idx].headlossIndex = result.coeffB;
                        cat.otherHydraulics[idx].headlossIntercept = result.coeffC;
                        applied = true;
                    }
                    break;
                case CurveFitKind::PumpHeadFlow:
                    if (section == Section::Pumps && idx < cat.pumps.size()) {
                        cat.pumps[idx].curveA = result.coeffA;
                        cat.pumps[idx].curveB = result.coeffB;
                        cat.pumps[idx].curveC = result.coeffC;
                        applied = true;
                    }
                    break;
            }
            if (!applied) {
                return Status::failure(
                    ErrorCode::InvalidArgument,
                    "Selected item group does not match the fitted curve kind.");
            }
            return Status::success();
        });

    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Could not apply curve fit.")));
        return;
    }

    clearError();
    refreshInspector();
    syncCurveFitPanel();
    refreshStatusBar();
    refreshActionStates();
    statusBar()->showMessage(tr("Applied curve fit coefficients."), kDefaultStatusMessageMs);
    emit catalogChanged();
}

void CatalogEditorWindow::onCleanFieldsTriggered() {
    if (!resolvePendingInspectorEdits()) {
        return;
    }
    irrigation::core::CleanFieldsReport report;
    const Status st = session_->applyMutation(
        "Clean catalog fields",
        [this, &report](CatalogSnapshot& cat) -> Status {
            report = manager_->cleanFields(cat);
            return Status::success();
        });

    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to clean fields.")));
        return;
    }

    clearError();
    refreshAll();
    statusBar()->showMessage(
        tr("Clean Fields: %1 item(s) modified, %2 field(s) trimmed")
            .arg(report.itemsModified)
            .arg(report.fieldsTrimmed),
        kDefaultStatusMessageMs);
    emit catalogChanged();
}

void CatalogEditorWindow::onDeleteOrphanNozzlesTriggered() {
    if (!resolvePendingInspectorEdits()) {
        return;
    }
    irrigation::core::OrphanNozzleReport report;
    const Status st = session_->applyMutation(
        "Delete orphan nozzles",
        [this, &report](CatalogSnapshot& cat) -> Status {
            report = manager_->deleteOrphanNozzles(cat);
            return Status::success();
        });

    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to delete orphan nozzles.")));
        return;
    }

    clearError();
    refreshAll();
    statusBar()->showMessage(
        tr("Removed %1 orphan nozzle(s)").arg(report.removedCount),
        kDefaultStatusMessageMs);
    emit catalogChanged();
}

void CatalogEditorWindow::onBulkPriceUpdateTriggered() {
    if (!resolvePendingInspectorEdits()) {
        return;
    }
    BulkPriceUpdateDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const BulkPriceUpdateCriteria criteria = dialog.criteria();
    int updatedCount = 0;

    const Status st = session_->applyMutation(
        "Bulk price update",
        [this, criteria, &updatedCount](CatalogSnapshot& cat) -> Status {
            const auto res = manager_->applyBulkPriceUpdate(cat, criteria);
            if (!res.ok()) {
                return Status::failure(res.error, res.message, res.diagnostics);
            }
            updatedCount = *res.value;
            return Status::success(res.diagnostics);
        });

    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Bulk price update failed.")));
        showInteractiveError(tr("Bulk Price Update Error"),
                             tr("Unable to apply bulk price update."));
        return;
    }

    clearError();
    refreshAll();
    statusBar()->showMessage(
        tr("Bulk price update applied to %1 item(s)").arg(updatedCount),
        kDefaultStatusMessageMs);
    emit catalogChanged();
}

void CatalogEditorWindow::onSectionChanged(int row) {
    if (inspectorDirty_ && static_cast<int>(inspectedSection_) != row &&
        !resolvePendingInspectorEdits()) {
        // User cancelled: go back to the section whose edits are pending.
        const int back = static_cast<int>(inspectedSection_);
        QSignalBlocker b1(groupList_);
        QSignalBlocker b2(groupTabs_);
        groupList_->setCurrentRow(back);
        if (groupTabs_ && back < groupTabs_->count()) {
            groupTabs_->setCurrentIndex(back);
        }
        return;
    }
    if (groupTabs_ && row >= 0 && row < groupTabs_->count() && groupTabs_->currentIndex() != row) {
        QSignalBlocker blocker(groupTabs_);
        groupTabs_->setCurrentIndex(row);
    }
    refreshTable();
    refreshRecordNavigator();
    refreshSubPane();
    refreshInspector();
    syncCurveFitPanel();
    refreshActionStates();
}

void CatalogEditorWindow::onGroupTabChanged(int index) {
    if (groupList_ && index >= 0 && index < groupList_->count() &&
        groupList_->currentRow() != index) {
        groupList_->setCurrentRow(index);
    }
}

void CatalogEditorWindow::onFilterTextChanged(const QString& text) {
    if (!resolvePendingInspectorEdits()) {
        // Cancelled: restore the previous filter so the edited item stays visible.
        QSignalBlocker b1(searchEdit_);
        searchEdit_->setText(appliedFilterText_);
        if (quickSearchCombo_) {
            QSignalBlocker b2(quickSearchCombo_);
            quickSearchCombo_->setEditText(appliedFilterText_);
        }
        return;
    }
    appliedFilterText_ = text;
    if (quickSearchCombo_ && quickSearchCombo_->currentText() != text) {
        QSignalBlocker blocker(quickSearchCombo_);
        quickSearchCombo_->setEditText(text);
    }
    refreshTable();
    refreshRecordNavigator();
    refreshSubPane();
    refreshInspector();
    syncCurveFitPanel();
    refreshActionStates();
}

void CatalogEditorWindow::onQuickSearchChanged(const QString& text) {
    if (searchEdit_ && searchEdit_->text() != text) {
        searchEdit_->setText(text);
    }
}

void CatalogEditorWindow::onTableSelectionChanged() {
    if (refreshing_) {
        return;
    }
    if (inspectorDirty_ && inspectedIndex_.has_value() &&
        inspectedSection_ == currentSection() && selectedItemIndex() != inspectedIndex_) {
        const std::size_t keep = *inspectedIndex_;
        if (!resolvePendingInspectorEdits()) {
            refreshing_ = true;
            selectItemByCatalogIndex(keep);
            refreshing_ = false;
            return;
        }
    }
    refreshRecordNavigator();
    refreshSubPane();
    refreshInspector();
    syncCurveFitPanel();
    refreshActionStates();
}

void CatalogEditorWindow::onApplyChangesClicked() {
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    if (!optIdx.has_value()) {
        return;
    }
    applyInspectorChanges(currentSection(), *optIdx);
}

bool CatalogEditorWindow::applyInspectorChanges(Section section, std::size_t idx) {
    const Status st = session_->applyMutation(
        "Edit " + sectionDisplayName(section).toStdString(),
        [this, section, idx](CatalogSnapshot& cat) -> Status {
            switch (section) {
                case Section::Pipes: {
                    if (idx >= cat.pipes.size()) {
                        return Status::failure(ErrorCode::NotFound, "Pipe index out of range.");
                    }
                    auto& it = cat.pipes[idx];
                    readCommonFields(it.base);
                    it.pipeType = pipeTypeEdit_->text().trimmed().toStdString();
                    it.priceBasis = static_cast<PriceBasis>(
                        pipePriceBasisCombo_->currentData().toInt());
                    it.nominalDiameterMm = readConvertedSpinValue(
                        pipeNomDiamSpin_, [this](double v) { return displayDiamToMm(v); });
                    it.actualDiameterMm = readConvertedSpinValue(
                        pipeActDiamSpin_, [this](double v) { return displayDiamToMm(v); });
                    it.roughnessC = pipeRoughnessSpin_->value();
                    it.allowablePressureM = readConvertedSpinValue(
                        pipeAllowPressureSpin_,
                        [this](double v) { return displayPressureToMHead(v); });
                    return Status::success();
                }
                case Section::Tapes: {
                    if (idx >= cat.tapes.size()) {
                        return Status::failure(ErrorCode::NotFound, "Tape index out of range.");
                    }
                    auto& it = cat.tapes[idx];
                    readCommonFields(it.base);
                    it.base.isAssembly = false;
                    if (!it.base.usageCode.empty() && it.base.usageCode != "L") {
                        return Status::failure(
                            ErrorCode::ValidationFailed,
                            "Tape usage code must be \"L\" or blank.");
                    }
                    it.pipeType = tapeTypeEdit_->text().trimmed().toStdString();
                    it.priceBasis = static_cast<PriceBasis>(
                        tapePriceBasisCombo_->currentData().toInt());
                    it.cov = tapeCovSpin_->value();
                    it.nominalDiameterMm = readConvertedSpinValue(
                        tapeNomDiamSpin_, [this](double v) { return displayDiamToMm(v); });
                    it.actualDiameterMm = readConvertedSpinValue(
                        tapeActDiamSpin_, [this](double v) { return displayDiamToMm(v); });
                    it.roughnessC = tapeRoughnessSpin_->value();
                    it.allowablePressureM = readConvertedSpinValue(
                        tapeAllowPressureSpin_,
                        [this](double v) { return displayPressureToMHead(v); });
                    it.defaultInletPressureM = readConvertedSpinValue(
                        tapeDefaultInletPSpin_,
                        [this](double v) { return displayPressureToMHead(v); });
                    it.minPressureM = readConvertedSpinValue(
                        tapeMinPSpin_,
                        [this](double v) { return displayPressureToMHead(v); });
                    it.maxPressureM = readConvertedSpinValue(
                        tapeMaxPSpin_,
                        [this](double v) { return displayPressureToMHead(v); });
                    it.zonePressureTolAbovePct = tapeZoneTolAboveSpin_->value();
                    it.zonePressureTolBelowPct = tapeZoneTolBelowSpin_->value();
                    it.nominalSdrLphPer100m = tapeNominalSdrSpin_->value();
                    it.useIterationMethod = tapeUseIterationCheck_->isChecked();
                    it.emitterConstantK = tapeEmitterKSpin_->value();
                    it.emitterIndexN = tapeEmitterNSpin_->value();
                    it.emitterBarbFactorKd = tapeEmitterKdSpin_->value();
                    it.emitterSpacingM = readConvertedSpinValue(
                        tapeEmitterSpacingSpin_,
                        [this](double v) { return displayLenToM(v); });
                    it.legacyConstant = tapeLegacyConstSpin_->value();
                    it.legacyLengthFactor = tapeLegacyLenSpin_->value();
                    it.legacyPressureFactor = tapeLegacyPressSpin_->value();
                    it.legacySlopeFactor = tapeLegacySlopeSpin_->value();
                    return Status::success();
                }
                case Section::Valves: {
                    if (idx >= cat.valves.size()) {
                        return Status::failure(ErrorCode::NotFound, "Valve index out of range.");
                    }
                    auto& it = cat.valves[idx];
                    readCommonFields(it.base);
                    readPortWidgets(port1_, it.inlet);
                    readPortWidgets(port2_, it.outlet);
                    it.headlossConstant = valveKSpin_->value();
                    it.headlossIndex = valveNSpin_->value();
                    it.headlossIntercept = valveCSpin_->value();
                    it.minFlowM3h = readConvertedSpinValue(
                        valveMinFlowSpin_, [this](double v) { return displayFlowToM3h(v); });
                    it.maxFlowM3h = readConvertedSpinValue(
                        valveMaxFlowSpin_, [this](double v) { return displayFlowToM3h(v); });
                    return Status::success();
                }
                case Section::OtherHydraulics: {
                    if (idx >= cat.otherHydraulics.size()) {
                        return Status::failure(ErrorCode::NotFound, "Item index out of range.");
                    }
                    auto& it = cat.otherHydraulics[idx];
                    readCommonFields(it.base);
                    readPortWidgets(port1_, it.inlet);
                    readPortWidgets(port2_, it.outlet);
                    it.fittingType = otherHydFittingTypeEdit_->text().trimmed().toStdString();
                    it.headlossConstant = otherHydKSpin_->value();
                    it.headlossIndex = otherHydNSpin_->value();
                    it.headlossIntercept = otherHydCSpin_->value();
                    it.minFlowM3h = readConvertedSpinValue(
                        otherHydMinFlowSpin_,
                        [this](double v) { return displayFlowToM3h(v); });
                    it.maxFlowM3h = readConvertedSpinValue(
                        otherHydMaxFlowSpin_,
                        [this](double v) { return displayFlowToM3h(v); });
                    return Status::success();
                }
                case Section::Pumps: {
                    if (idx >= cat.pumps.size()) {
                        return Status::failure(ErrorCode::NotFound, "Pump index out of range.");
                    }
                    auto& it = cat.pumps[idx];
                    readCommonFields(it.base);
                    readPortWidgets(port1_, it.inlet);
                    readPortWidgets(port2_, it.outlet);
                    it.curveA = pumpASpin_->value();
                    it.curveB = pumpBSpin_->value();
                    it.curveC = pumpCSpin_->value();
                    it.minFlowM3h = readConvertedSpinValue(
                        pumpMinFlowSpin_, [this](double v) { return displayFlowToM3h(v); });
                    it.maxFlowM3h = readConvertedSpinValue(
                        pumpMaxFlowSpin_, [this](double v) { return displayFlowToM3h(v); });
                    return Status::success();
                }
                case Section::Outlets: {
                    if (idx >= cat.outlets.size()) {
                        return Status::failure(ErrorCode::NotFound, "Outlet index out of range.");
                    }
                    auto& it = cat.outlets[idx];
                    readCommonFields(it.base);
                    readPortWidgets(port1_, it.inlet);
                    it.arcType = static_cast<OutletArcType>(
                        outletArcTypeCombo_->currentData().toInt());
                    it.defaultNozzleId =
                        outletDefaultNozzleCombo_->currentData().toString().toStdString();
                    it.defaultPressureM = readConvertedSpinValue(
                        outletDefaultPressureSpin_,
                        [this](double v) { return displayPressureToMHead(v); });
                    it.defaultFlowLh = readConvertedSpinValue(
                        outletDefaultFlowSpin_,
                        [this](double v) { return displayFlowToLh(v); });
                    it.defaultArcDeg = outletDefaultArcSpin_->value();
                    it.flowToleranceAbovePct = outletFlowTolAboveSpin_->value();
                    it.flowToleranceBelowPct = outletFlowTolBelowSpin_->value();
                    it.pressureToleranceAbovePct = outletPressTolAboveSpin_->value();
                    it.pressureToleranceBelowPct = outletPressTolBelowSpin_->value();
                    it.linkedNozzleIds.clear();
                    if (outletLinkedNozzlesList_) {
                        for (int r = 0; r < outletLinkedNozzlesList_->count(); ++r) {
                            const QString id =
                                outletLinkedNozzlesList_->item(r)->data(Qt::UserRole).toString();
                            if (!id.isEmpty()) {
                                it.linkedNozzleIds.push_back(id.toStdString());
                            }
                        }
                    }
                    return Status::success();
                }
                case Section::Nozzles: {
                    if (idx >= cat.nozzles.size()) {
                        return Status::failure(ErrorCode::NotFound, "Nozzle index out of range.");
                    }
                    auto& it = cat.nozzles[idx];
                    readCommonFields(it.base);
                    it.flowConstant = nozzleKSpin_->value();
                    it.flowIndex = nozzleNSpin_->value();
                    it.cov = nozzleCovSpin_->value();
                    it.radiusEqA = nozzleRadiusASpin_->value();
                    it.radiusEqB = nozzleRadiusBSpin_->value();
                    it.arcDeg = nozzleArcSpin_->value();
                    it.minPressureM = readConvertedSpinValue(
                        nozzleMinPSpin_,
                        [this](double v) { return displayPressureToMHead(v); });
                    it.maxPressureM = readConvertedSpinValue(
                        nozzleMaxPSpin_,
                        [this](double v) { return displayPressureToMHead(v); });
                    return Status::success();
                }
                case Section::OutletConnectors: {
                    if (idx >= cat.outletConnectors.size()) {
                        return Status::failure(ErrorCode::NotFound, "Item index out of range.");
                    }
                    auto& it = cat.outletConnectors[idx];
                    readCommonFields(it.base);
                    readPortWidgets(port1_, it.inlet);
                    readPortWidgets(port2_, it.outlet);
                    it.heightAboveGroundM = readConvertedSpinValue(
                        connHeightSpin_, [this](double v) { return displayLenToM(v); });
                    it.equivLengthDiameterMm = readConvertedSpinValue(
                        connEquivDiamSpin_, [this](double v) { return displayDiamToMm(v); });
                    it.hlEquivLengthM = readConvertedSpinValue(
                        connHlEquivLenSpin_, [this](double v) { return displayLenToM(v); });
                    return Status::success();
                }
                case Section::LateralTakeOffs: {
                    if (idx >= cat.lateralTakeOffs.size()) {
                        return Status::failure(ErrorCode::NotFound, "Item index out of range.");
                    }
                    auto& it = cat.lateralTakeOffs[idx];
                    readCommonFields(it.base);
                    readPortWidgets(port1_, it.minorPort);
                    it.majorPipeType = ltoMajorPipeTypeEdit_->text().trimmed().toStdString();
                    it.minSubmainDiameterMm = readConvertedSpinValue(
                        ltoMinSubmainDiamSpin_,
                        [this](double v) { return displayDiamToMm(v); });
                    it.lateralDiameterMm = readConvertedSpinValue(
                        ltoLateralDiamSpin_,
                        [this](double v) { return displayDiamToMm(v); });
                    return Status::success();
                }
                case Section::Couplers:
                    if (idx >= cat.couplers.size()) {
                        return Status::failure(ErrorCode::NotFound, "Item index out of range.");
                    }
                    readCommonFields(cat.couplers[idx].base);
                    readPortWidgets(port1_, cat.couplers[idx].majorPort);
                    readPortWidgets(port2_, cat.couplers[idx].minorPort);
                    return Status::success();
                case Section::Elbows:
                    if (idx >= cat.elbows.size()) {
                        return Status::failure(ErrorCode::NotFound, "Item index out of range.");
                    }
                    readCommonFields(cat.elbows[idx].base);
                    readPortWidgets(port1_, cat.elbows[idx].majorPort);
                    readPortWidgets(port2_, cat.elbows[idx].minorPort);
                    cat.elbows[idx].bendAngleDeg = elbowAngleSpin_->value();
                    return Status::success();
                case Section::Tees:
                    if (idx >= cat.tees.size()) {
                        return Status::failure(ErrorCode::NotFound, "Item index out of range.");
                    }
                    readCommonFields(cat.tees[idx].base);
                    readPortWidgets(port1_, cat.tees[idx].majorPort);
                    readPortWidgets(port2_, cat.tees[idx].minorPort);
                    return Status::success();
                case Section::Crosses:
                    if (idx >= cat.crosses.size()) {
                        return Status::failure(ErrorCode::NotFound, "Item index out of range.");
                    }
                    readCommonFields(cat.crosses[idx].base);
                    readPortWidgets(port1_, cat.crosses[idx].majorPort);
                    readPortWidgets(port2_, cat.crosses[idx].minorPort);
                    return Status::success();
                case Section::Wires: {
                    if (idx >= cat.wires.size()) {
                        return Status::failure(ErrorCode::NotFound, "Item index out of range.");
                    }
                    auto& it = cat.wires[idx];
                    readCommonFields(it.base);
                    it.wireType = wireTypeEdit_->text().trimmed().toStdString();
                    it.nominalSize = wireSizeSpin_->value();
                    it.resistance = wireResistanceSpin_->value();
                    it.voltageRating = wireVoltageSpin_->value();
                    return Status::success();
                }
                case Section::Controllers:
                    if (idx >= cat.controllers.size()) {
                        return Status::failure(ErrorCode::NotFound, "Item index out of range.");
                    }
                    readCommonFields(cat.controllers[idx].base);
                    cat.controllers[idx].stationCount = controllerStationsSpin_->value();
                    return Status::success();
                case Section::Lights: {
                    if (idx >= cat.lights.size()) {
                        return Status::failure(ErrorCode::NotFound, "Item index out of range.");
                    }
                    auto& it = cat.lights[idx];
                    readCommonFields(it.base);
                    it.ratingW = lightRatingWSpin_->value();
                    it.nominalVoltageV = lightVoltageVSpin_->value();
                    it.voltToleranceAbovePct = lightVoltTolAboveSpin_->value();
                    it.voltToleranceBelowPct = lightVoltTolBelowSpin_->value();
                    return Status::success();
                }
                case Section::OtherElectrics:
                    if (idx >= cat.otherElectrics.size()) {
                        return Status::failure(ErrorCode::NotFound, "Item index out of range.");
                    }
                    readCommonFields(cat.otherElectrics[idx].base);
                    cat.otherElectrics[idx].ratingW = otherElecRatingWSpin_->value();
                    cat.otherElectrics[idx].voltageV = otherElecVoltageVSpin_->value();
                    return Status::success();
                case Section::Miscellaneous:
                    if (idx >= cat.miscellaneous.size()) {
                        return Status::failure(ErrorCode::NotFound, "Item index out of range.");
                    }
                    readCommonFields(cat.miscellaneous[idx].base);
                    cat.miscellaneous[idx].size1Mm = readConvertedSpinValue(
                        miscSize1Spin_, [this](double v) { return displayDiamToMm(v); });
                    cat.miscellaneous[idx].size2Mm = readConvertedSpinValue(
                        miscSize2Spin_, [this](double v) { return displayDiamToMm(v); });
                    return Status::success();
                case Section::PipeFittingMatches: {
                    if (idx >= cat.pipeFittingMatches.size()) {
                        return Status::failure(ErrorCode::NotFound, "Entry index out of range.");
                    }
                    const std::string newPipeType = pfmPipeTypeEdit_->text().trimmed().toStdString();
                    if (newPipeType.empty()) {
                        return Status::failure(
                            ErrorCode::ValidationFailed,
                            "Pipe type cannot be empty in Pipe Fitting Matching Table.");
                    }
                    for (std::size_t j = 0; j < cat.pipeFittingMatches.size(); ++j) {
                        if (j != idx && cat.pipeFittingMatches[j].pipeType == newPipeType) {
                            return Status::failure(
                                ErrorCode::ValidationFailed,
                                "Duplicate pipe type '" + newPipeType +
                                    "' already exists in Pipe Fitting Matching Table.");
                        }
                    }
                    auto& e = cat.pipeFittingMatches[idx];
                    e.pipeType = newPipeType;
                    e.gender = static_cast<ConnectionGender>(
                        pfmGenderCombo_->currentData().toInt());
                    e.connectionType = pfmConnTypeEdit_->text().trimmed().toStdString();
                    e.fittingType = pfmFittingTypeEdit_->text().trimmed().toStdString();
                    e.maxAngleDeg = pfmMaxAngleSpin_->value();
                    e.extraAllowancePct = pfmExtraPctSpin_->value();
                    e.roundingM = readConvertedSpinValue(
                        pfmRoundingSpin_, [this](double v) { return displayLenToM(v); });
                    e.rollLengthM = readConvertedSpinValue(
                        pfmRollLenSpin_, [this](double v) { return displayLenToM(v); });
                    return Status::success();
                }
                case Section::SupplierMultipliers: {
                    if (idx >= cat.supplierMultipliers.size()) {
                        return Status::failure(ErrorCode::NotFound, "Entry index out of range.");
                    }
                    const std::string newSupCode = supCodeEdit_->text().trimmed().toStdString();
                    if (newSupCode.empty()) {
                        return Status::failure(
                            ErrorCode::ValidationFailed,
                            "Supplier code cannot be empty in Supplier Code Multipliers.");
                    }
                    for (std::size_t j = 0; j < cat.supplierMultipliers.size(); ++j) {
                        if (j != idx && cat.supplierMultipliers[j].supplierCode == newSupCode) {
                            return Status::failure(
                                ErrorCode::ValidationFailed,
                                "Duplicate supplier code '" + newSupCode +
                                    "' already exists in Supplier Code Multipliers.");
                        }
                    }
                    auto& e = cat.supplierMultipliers[idx];
                    e.supplierCode = newSupCode;
                    e.description = supDescEdit_->text().trimmed().toStdString();
                    e.basePrice = static_cast<BasePriceType>(
                        supBasePriceCombo_->currentData().toInt());
                    e.multiplierA = supMultASpin_->value();
                    e.multiplierBEnabled = supMultBCheck_->isChecked();
                    e.multiplierB = supMultBSpin_->value();
                    e.multiplierCEnabled = supMultCCheck_->isChecked();
                    e.multiplierC = supMultCSpin_->value();
                    e.multiplierDEnabled = supMultDCheck_->isChecked();
                    e.multiplierD = supMultDSpin_->value();
                    return Status::success();
                }
            }
            return Status::failure(ErrorCode::InvalidArgument, "Unknown section.");
        });

    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to apply changes.")));
        return false;
    }

    clearError();
    inspectorDirty_ = false;
    refreshAll();
    statusBar()->showMessage(tr("Changes applied"), kDefaultStatusMessageMs);
    emit catalogChanged();
    return true;
}

// Asks what to do with inspector edits that were not applied. Returns false when the
// caller must abort (user cancelled, or Apply failed validation).
bool CatalogEditorWindow::resolvePendingInspectorEdits() {
    if (!inspectorDirty_ || !inspectedIndex_.has_value()) {
        return true;
    }
    const QMessageBox::StandardButton choice = QMessageBox::question(
        this, tr("Unapplied Changes"),
        tr("The inspector has changes that were not applied.\nApply them before continuing?"),
        QMessageBox::Apply | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Apply);
    if (choice == QMessageBox::Apply) {
        return applyInspectorChanges(inspectedSection_, *inspectedIndex_);
    }
    if (choice == QMessageBox::Discard) {
        inspectorDirty_ = false;
        return true;
    }
    return false;
}

bool CatalogEditorWindow::selectItemByCatalogIndex(std::size_t catalogIdx) {
    for (int r = 0; r < itemTable_->rowCount(); ++r) {
        const QTableWidgetItem* it = itemTable_->item(r, 0);
        if (it && it->data(Qt::UserRole).toULongLong() == static_cast<qulonglong>(catalogIdx)) {
            itemTable_->selectRow(r);
            return true;
        }
    }
    return false;
}

void CatalogEditorWindow::trackInspectorEdits(QWidget* root) {
    auto mark = [this]() {
        if (!inspectorLoading_ && !refreshing_) {
            inspectorDirty_ = true;
        }
    };
    for (auto* w : root->findChildren<QLineEdit*>()) {
        connect(w, &QLineEdit::textEdited, this, mark);
    }
    for (auto* w : root->findChildren<QPlainTextEdit*>()) {
        connect(w, &QPlainTextEdit::textChanged, this, mark);
    }
    for (auto* w : root->findChildren<QSpinBox*>()) {
        connect(w, qOverload<int>(&QSpinBox::valueChanged), this, mark);
    }
    for (auto* w : root->findChildren<QDoubleSpinBox*>()) {
        connect(w, qOverload<double>(&QDoubleSpinBox::valueChanged), this, mark);
    }
    for (auto* w : root->findChildren<QComboBox*>()) {
        if (w == outletLinkNozzleCombo_) {
            continue;  // picker for the "Add" button, not an edited field
        }
        connect(w, qOverload<int>(&QComboBox::currentIndexChanged), this, mark);
    }
    for (auto* w : root->findChildren<QCheckBox*>()) {
        connect(w, &QCheckBox::toggled, this, mark);
    }
}

// ---------- Settings -> Units (FH-P1-14e) ----------

void CatalogEditorWindow::onUnitsMetricTriggered() {
    setUnitPreset(UnitPreset::Metric);
}

void CatalogEditorWindow::onUnitsUsTriggered() {
    setUnitPreset(UnitPreset::US);
}

// ---------- Assembly Member Editor slots (FH-P1-14a) ----------

void CatalogEditorWindow::onIsAssemblyToggled(bool checked) {
    if (!assemblyGroupBox_) {
        return;
    }
    const Section section = currentSection();
    if (!isComponentGroupSection(section) || section == Section::Tapes ||
        !selectedItemIndex().has_value()) {
        assemblyGroupBox_->setVisible(false);
        return;
    }
    assemblyGroupBox_->setVisible(checked || assemblyTable_->rowCount() > 0);
}

void CatalogEditorWindow::onAssemblyAddMemberClicked() {
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    const Section section = currentSection();
    if (!optIdx.has_value() || !isComponentGroupSection(section) ||
        section == Section::Tapes) {
        return;
    }
    const CatalogGroup parentGroup = sectionToGroup(section);
    const CatalogItemBase* parentBase =
        getBaseForSection(session_->currentCatalog(), section, *optIdx);
    if (!parentBase) {
        return;
    }
    const std::string parentId = parentBase->id;

    AssemblyMemberDialog dlg(session_->currentCatalog(), parentGroup, parentId, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    const CatalogGroup childGroup = dlg.selectedGroup();
    const std::string childId = dlg.selectedItemId();
    const double qty = dlg.selectedQuantity();

    if (!isAllowedAssemblyMemberGroup(childGroup)) {
        setError(ErrorCode::ValidationFailed,
                 tr("Pipes, Tapes, and Wires cannot be added as assembly members."));
        return;
    }
    if (childId.empty()) {
        setError(ErrorCode::InvalidArgument, tr("No component selected to add."));
        return;
    }

    const Status st = session_->applyMutation(
        "Add assembly member " + childId,
        [parentGroup, parentId, childGroup, childId, qty](CatalogSnapshot& cat) -> Status {
            if (!isAllowedAssemblyMemberGroup(childGroup)) {
                return Status::failure(
                    ErrorCode::ValidationFailed,
                    "Pipes, Tapes, and Wires cannot be added as assembly members.");
            }
            if (wouldCreateAssemblyCycle(cat, parentGroup, parentId, childGroup, childId)) {
                return Status::failure(
                    ErrorCode::TopologicalViolation,
                    "Adding '" + childId + "' would create a cyclic assembly reference.");
            }
            CatalogItemBase* pBase = findBaseMut(cat, parentGroup, parentId);
            if (!pBase) {
                return Status::failure(ErrorCode::NotFound, "Parent assembly item not found.");
            }
            pBase->isAssembly = true;
            irrigation::core::AssemblyMember member;
            member.group = childGroup;
            member.itemId = childId;
            member.quantity = qty;
            pBase->assemblyMembers.push_back(std::move(member));
            return Status::success();
        });

    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to add assembly member.")));
        return;
    }
    clearError();
    refreshAll();
    statusBar()->showMessage(
        tr("Added member %1 to assembly %2")
            .arg(QString::fromStdString(childId), QString::fromStdString(parentId)),
        kDefaultStatusMessageMs);
    emit catalogChanged();
}

void CatalogEditorWindow::onAssemblyRemoveMemberClicked() {
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    const Section section = currentSection();
    if (!optIdx.has_value() || !isComponentGroupSection(section) ||
        !assemblyTable_) {
        return;
    }
    const int row = assemblyTable_->currentRow();
    if (row < 0 || row >= assemblyTable_->rowCount()) {
        return;
    }
    const auto memberIdx =
        static_cast<std::size_t>(assemblyTable_->item(row, 0)->data(Qt::UserRole).toInt());
    const CatalogGroup parentGroup = sectionToGroup(section);
    const CatalogItemBase* parentBase =
        getBaseForSection(session_->currentCatalog(), section, *optIdx);
    if (!parentBase) {
        return;
    }
    const std::string parentId = parentBase->id;

    const Status st = session_->applyMutation(
        "Remove assembly member",
        [parentGroup, parentId, memberIdx](CatalogSnapshot& cat) -> Status {
            CatalogItemBase* pBase = findBaseMut(cat, parentGroup, parentId);
            if (!pBase || memberIdx >= pBase->assemblyMembers.size()) {
                return Status::failure(ErrorCode::NotFound, "Assembly member not found.");
            }
            pBase->assemblyMembers.erase(
                pBase->assemblyMembers.begin() + static_cast<std::ptrdiff_t>(memberIdx));
            return Status::success();
        });

    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to remove assembly member.")));
        return;
    }
    clearError();
    refreshAll();
    statusBar()->showMessage(tr("Removed assembly member."), kDefaultStatusMessageMs);
    emit catalogChanged();
}

void CatalogEditorWindow::onAssemblyRecalcPriceClicked() {
    const Status st = session_->applyMutation(
        "Recalculate assembly prices",
        [this](CatalogSnapshot& cat) -> Status {
            return manager_->recalculateAssemblyPrices(cat);
        });

    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to recalculate assembly prices.")));
        return;
    }
    clearError();
    refreshAll();
    statusBar()->showMessage(tr("Assembly prices recalculated."), kDefaultStatusMessageMs);
    emit catalogChanged();
}

void CatalogEditorWindow::onAssemblyTableCellChanged(int row, int column) {
    if (column != 2 || !assemblyTable_ || row < 0 || row >= assemblyTable_->rowCount()) {
        return;
    }
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    const Section section = currentSection();
    if (!optIdx.has_value() || !isComponentGroupSection(section)) {
        return;
    }
    const QTableWidgetItem* grpItem = assemblyTable_->item(row, 0);
    const QTableWidgetItem* qtyItem = assemblyTable_->item(row, 2);
    if (!grpItem || !qtyItem) {
        return;
    }
    const auto parsedQty = parseNumber(qtyItem->text());
    const bool ok = parsedQty.has_value();
    const double newQty = parsedQty.value_or(0.0);
    if (!ok || !std::isfinite(newQty) || newQty <= 0.0) {
        setError(ErrorCode::InvalidArgument,
                 tr("Assembly member quantity must be a positive number."));
        refreshAssemblyEditor();
        return;
    }
    const auto memberIdx = static_cast<std::size_t>(grpItem->data(Qt::UserRole).toInt());
    const CatalogGroup parentGroup = sectionToGroup(section);
    const CatalogItemBase* parentBase =
        getBaseForSection(session_->currentCatalog(), section, *optIdx);
    if (!parentBase) {
        return;
    }
    const std::string parentId = parentBase->id;

    const Status st = session_->applyMutation(
        "Update assembly member quantity",
        [parentGroup, parentId, memberIdx, newQty](CatalogSnapshot& cat) -> Status {
            CatalogItemBase* pBase = findBaseMut(cat, parentGroup, parentId);
            if (!pBase || memberIdx >= pBase->assemblyMembers.size()) {
                return Status::failure(ErrorCode::NotFound, "Assembly member not found.");
            }
            pBase->assemblyMembers[memberIdx].quantity = newQty;
            return Status::success();
        });

    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to update quantity.")));
        refreshAssemblyEditor();
        return;
    }
    clearError();
    refreshAssemblyEditor();
    refreshActionStates();
    emit catalogChanged();
}

// ---------- Outlet linkedNozzleIds editor slots (FH-P1-14c) ----------

void CatalogEditorWindow::onOutletAddLinkedNozzleClicked() {
    if (!outletLinkNozzleCombo_ || !outletLinkedNozzlesList_) {
        return;
    }
    const QString id = outletLinkNozzleCombo_->currentData().toString();
    if (id.isEmpty()) {
        return;
    }
    for (int r = 0; r < outletLinkedNozzlesList_->count(); ++r) {
        if (outletLinkedNozzlesList_->item(r)->data(Qt::UserRole).toString() == id) {
            return;  // Already linked
        }
    }
    auto* item = new QListWidgetItem(outletLinkNozzleCombo_->currentText(),
                                     outletLinkedNozzlesList_);
    item->setData(Qt::UserRole, id);
    if (!inspectorLoading_ && !refreshing_) {
        inspectorDirty_ = true;
    }
}

void CatalogEditorWindow::onOutletRemoveLinkedNozzleClicked() {
    if (!outletLinkedNozzlesList_) {
        return;
    }
    const int row = outletLinkedNozzlesList_->currentRow();
    if (row >= 0 && row < outletLinkedNozzlesList_->count()) {
        delete outletLinkedNozzlesList_->takeItem(row);
        if (!inspectorLoading_ && !refreshing_) {
            inspectorDirty_ = true;
        }
    }
}

// ---------- Edit -> Find / Replace (FH-P1-14d) ----------

bool CatalogEditorWindow::findNextMatch(const QString& needle,
                                        int fieldIndex,
                                        int scopeIndex,
                                        bool caseSensitive,
                                        QString* outStatus,
                                        bool forward) {
    if (needle.isEmpty()) {
        if (outStatus) *outStatus = tr("Enter text to find.");
        return false;
    }
    lastFindText_ = needle;
    lastFindFieldIndex_ = fieldIndex;
    lastFindScopeIndex_ = scopeIndex;
    lastFindCaseSensitive_ = caseSensitive;

    const Qt::CaseSensitivity cs =
        caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
    const CatalogSnapshot& cat = session_->currentCatalog();

    std::vector<Section> sectionsToSearch;
    if (scopeIndex == 0 && !isComponentGroupSection(currentSection())) {
        // "Current Section" on a non-component section (fitting matches, suppliers):
        // there is nothing searchable there; do NOT widen to the whole catalog.
        if (outStatus) *outStatus = tr("The current section has no component items to search.");
        return false;
    }
    if (scopeIndex == 0) {
        sectionsToSearch.push_back(currentSection());
    } else {
        for (int i = 0; i < 18; ++i) {
            sectionsToSearch.push_back(static_cast<Section>(i));
        }
    }

    const Section curSec = currentSection();
    const std::optional<std::size_t> curIdx = selectedItemIndex();

    struct MatchPos { Section sec; std::size_t idx; };
    std::vector<MatchPos> matches;
    int afterCursor = -1;
    int beforeCursor = -1;

    for (Section sec : sectionsToSearch) {
        const std::size_t count = sectionItemCount(sec);
        for (std::size_t i = 0; i < count; ++i) {
            const CatalogItemBase* b = getBaseForSection(cat, sec, i);
            if (!b || !baseMatchesText(*b, needle, fieldIndex, cs)) {
                continue;
            }
            const bool isBefore =
                static_cast<int>(sec) < static_cast<int>(curSec) ||
                (sec == curSec && curIdx.has_value() && i < *curIdx);
            const bool isAfter =
                static_cast<int>(sec) > static_cast<int>(curSec) ||
                (sec == curSec && (!curIdx.has_value() || i > *curIdx));
            if (isBefore) {
                beforeCursor = static_cast<int>(matches.size());
            }
            if (afterCursor < 0 && isAfter) {
                afterCursor = static_cast<int>(matches.size());
            }
            matches.push_back({sec, i});
        }
    }

    if (matches.empty()) {
        if (outStatus) *outStatus = tr("No matches found for '%1'.").arg(needle);
        return false;
    }
    int chosen = 0;
    if (forward) {
        chosen = afterCursor >= 0 ? afterCursor : 0;
    } else {
        chosen = beforeCursor >= 0 ? beforeCursor : static_cast<int>(matches.size()) - 1;
    }
    const MatchPos target = matches[static_cast<std::size_t>(chosen)];
    if (target.sec != currentSection()) {
        groupList_->setCurrentRow(static_cast<int>(target.sec));
    }
    if (!searchEdit_->text().isEmpty()) {
        searchEdit_->clear();
    }
    for (int r = 0; r < itemTable_->rowCount(); ++r) {
        const QTableWidgetItem* it = itemTable_->item(r, 0);
        if (it && it->data(Qt::UserRole).toULongLong() == static_cast<qulonglong>(target.idx)) {
            itemTable_->selectRow(r);
            itemTable_->scrollToItem(it);
            break;
        }
    }
    if (outStatus) {
        *outStatus = tr("Found match (%1 total).").arg(static_cast<qulonglong>(matches.size()));
    }
    return true;
}

bool CatalogEditorWindow::replaceCurrentMatch(const QString& needle,
                                              const QString& replacement,
                                              int fieldIndex,
                                              bool caseSensitive,
                                              QString* outStatus) {
    if (needle.isEmpty()) {
        if (outStatus) *outStatus = tr("Enter text to find.");
        return false;
    }
    const Section sec = currentSection();
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    if (!isComponentGroupSection(sec) || !optIdx.has_value()) {
        if (outStatus) *outStatus = tr("Select a component item to replace.");
        return false;
    }
    const Qt::CaseSensitivity cs =
        caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
    const CatalogGroup grp = sectionToGroup(sec);
    const CatalogItemBase* curBase =
        getBaseForSection(session_->currentCatalog(), sec, *optIdx);
    if (!curBase) {
        return false;
    }
    const std::string itemId = curBase->id;
    int replacedCount = 0;

    const Status st = session_->applyMutation(
        "Find/Replace in " + itemId,
        [grp, itemId, needle, replacement, fieldIndex, cs, &replacedCount](
            CatalogSnapshot& cat) -> Status {
            CatalogItemBase* b = findBaseMut(cat, grp, itemId);
            if (!b) {
                return Status::failure(ErrorCode::NotFound, "Item not found.");
            }
            replacedCount = replaceInBaseFields(*b, needle, replacement, fieldIndex, cs);
            if (replacedCount == 0) {
                return Status::failure(ErrorCode::NotFound, "No match in selected item.");
            }
            return Status::success();
        });

    if (!st.ok()) {
        if (outStatus) *outStatus = tr("No match in currently selected item.");
        return false;
    }
    clearError();
    refreshAll();
    if (outStatus) {
        *outStatus = tr("Replaced %1 occurrence(s) in %2.")
                         .arg(replacedCount)
                         .arg(QString::fromStdString(itemId));
    }
    emit catalogChanged();
    return true;
}

int CatalogEditorWindow::replaceAllMatches(const QString& needle,
                                           const QString& replacement,
                                           int fieldIndex,
                                           int scopeIndex,
                                           bool caseSensitive,
                                           QString* outStatus) {
    if (needle.isEmpty()) {
        if (outStatus) *outStatus = tr("Enter text to find.");
        return 0;
    }
    const Qt::CaseSensitivity cs =
        caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
    if (scopeIndex == 0 && !isComponentGroupSection(currentSection())) {
        if (outStatus) *outStatus = tr("The current section has no component items to replace.");
        return 0;
    }
    const bool currentOnly = (scopeIndex == 0);
    const CatalogGroup curGrp = sectionToGroup(currentSection());
    int totalReplaced = 0;
    int itemsTouched = 0;

    const Status st = session_->applyMutation(
        "Replace All '" + needle.toStdString() + "'",
        [currentOnly, curGrp, needle, replacement, fieldIndex, cs, &totalReplaced,
         &itemsTouched](CatalogSnapshot& cat) -> Status {
            forEachComponentGroupMut(cat, [&](CatalogGroup g, auto& vec) {
                if (currentOnly && g != curGrp) {
                    return;
                }
                for (auto& item : vec) {
                    const int n =
                        replaceInBaseFields(item.base, needle, replacement, fieldIndex, cs);
                    if (n > 0) {
                        totalReplaced += n;
                        ++itemsTouched;
                    }
                }
            });
            if (totalReplaced == 0) {
                return Status::failure(ErrorCode::NotFound, "No matches found.");
            }
            return Status::success();
        });

    if (!st.ok()) {
        if (outStatus) *outStatus = tr("No matches found for '%1'.").arg(needle);
        return 0;
    }
    clearError();
    refreshAll();
    if (outStatus) {
        *outStatus = tr("Replaced %1 occurrence(s) across %2 item(s).")
                         .arg(totalReplaced)
                         .arg(itemsTouched);
    }
    emit catalogChanged();
    return totalReplaced;
}

void CatalogEditorWindow::onFindReplaceTriggered() {
    if (!findReplaceDialog_) {
        findReplaceDialog_ = new QDialog(this);
        findReplaceDialog_->setObjectName(QStringLiteral("catalogFindReplaceDialog"));
        findReplaceDialog_->setWindowTitle(tr("Find / Replace"));
        findReplaceDialog_->resize(440, 260);

        auto* layout = new QVBoxLayout(findReplaceDialog_);
        auto* form = new QFormLayout();

        auto* findEdit = new QLineEdit(findReplaceDialog_);
        findEdit->setObjectName(QStringLiteral("findReplaceFindEdit"));
        auto* replaceEdit = new QLineEdit(findReplaceDialog_);
        replaceEdit->setObjectName(QStringLiteral("findReplaceReplaceEdit"));

        auto* fieldCombo = new QComboBox(findReplaceDialog_);
        fieldCombo->setObjectName(QStringLiteral("findReplaceFieldCombo"));
        fieldCombo->addItems({
            tr("All Text Fields"),
            tr("Description"),
            tr("Warehouse Code"),
            tr("Supplier Code"),
            tr("Label"),
            tr("Usage Code"),
        });

        auto* scopeCombo = new QComboBox(findReplaceDialog_);
        scopeCombo->setObjectName(QStringLiteral("findReplaceScopeCombo"));
        scopeCombo->addItems({
            tr("Current Section"),
            tr("All Component Groups"),
        });

        auto* caseCheck = new QCheckBox(tr("Case sensitive"), findReplaceDialog_);
        caseCheck->setObjectName(QStringLiteral("findReplaceCaseCheck"));

        form->addRow(tr("Find:"), findEdit);
        form->addRow(tr("Replace with:"), replaceEdit);
        form->addRow(tr("Field:"), fieldCombo);
        form->addRow(tr("Scope:"), scopeCombo);
        form->addRow(QString(), caseCheck);
        layout->addLayout(form);

        auto* statusLabel = new QLabel(findReplaceDialog_);
        statusLabel->setObjectName(QStringLiteral("findReplaceStatusLabel"));
        statusLabel->setProperty("role", QStringLiteral("muted"));
        layout->addWidget(statusLabel);

        auto* btnRow = new QHBoxLayout();
        auto* findNextBtn = new QPushButton(tr("Find Next"), findReplaceDialog_);
        findNextBtn->setObjectName(QStringLiteral("findReplaceFindNextButton"));
        auto* replaceBtn = new QPushButton(tr("Replace"), findReplaceDialog_);
        replaceBtn->setObjectName(QStringLiteral("findReplaceReplaceButton"));
        auto* replaceAllBtn = new QPushButton(tr("Replace All"), findReplaceDialog_);
        replaceAllBtn->setObjectName(QStringLiteral("findReplaceReplaceAllButton"));
        auto* closeBtn = new QPushButton(tr("Close"), findReplaceDialog_);
        btnRow->addWidget(findNextBtn);
        btnRow->addWidget(replaceBtn);
        btnRow->addWidget(replaceAllBtn);
        btnRow->addStretch(1);
        btnRow->addWidget(closeBtn);
        layout->addLayout(btnRow);

        connect(findNextBtn, &QPushButton::clicked, findReplaceDialog_,
                [this, findEdit, fieldCombo, scopeCombo, caseCheck, statusLabel]() {
                    QString msg;
                    findNextMatch(findEdit->text(), fieldCombo->currentIndex(),
                                  scopeCombo->currentIndex(), caseCheck->isChecked(), &msg);
                    statusLabel->setText(msg);
                });
        connect(replaceBtn, &QPushButton::clicked, findReplaceDialog_,
                [this, findEdit, replaceEdit, fieldCombo, caseCheck, statusLabel]() {
                    QString msg;
                    replaceCurrentMatch(findEdit->text(), replaceEdit->text(),
                                        fieldCombo->currentIndex(), caseCheck->isChecked(), &msg);
                    statusLabel->setText(msg);
                });
        connect(replaceAllBtn, &QPushButton::clicked, findReplaceDialog_,
                [this, findEdit, replaceEdit, fieldCombo, scopeCombo, caseCheck, statusLabel]() {
                    QString msg;
                    replaceAllMatches(findEdit->text(), replaceEdit->text(),
                                      fieldCombo->currentIndex(), scopeCombo->currentIndex(),
                                      caseCheck->isChecked(), &msg);
                    statusLabel->setText(msg);
                });
        connect(closeBtn, &QPushButton::clicked, findReplaceDialog_, &QDialog::hide);
    }

    findReplaceDialog_->show();
    findReplaceDialog_->raise();
    findReplaceDialog_->activateWindow();
}

// ---------- Tools -> SQL Query (FH-P1-14f) ----------

void CatalogEditorWindow::onSqlQueryTriggered() {
    if (!sqlQueryDialog_) {
        sqlQueryDialog_ = new QDialog(this);
        sqlQueryDialog_->setObjectName(QStringLiteral("catalogSqlQueryDialog"));
        sqlQueryDialog_->setWindowTitle(tr("SQL Query (Read-Only)"));
        sqlQueryDialog_->resize(780, 520);

        auto* layout = new QVBoxLayout(sqlQueryDialog_);

        auto* hintLabel = new QLabel(
            tr("Read-only in-memory SELECT query. Tables: %1")
                .arg(availableSqlTables().join(QStringLiteral(", "))),
            sqlQueryDialog_);
        hintLabel->setWordWrap(true);
        hintLabel->setProperty("role", QStringLiteral("muted"));
        layout->addWidget(hintLabel);

        auto* queryEdit = new QPlainTextEdit(sqlQueryDialog_);
        queryEdit->setObjectName(QStringLiteral("sqlQueryEdit"));
        queryEdit->setMaximumHeight(110);
        queryEdit->setPlainText(
            QStringLiteral("SELECT group, id, description, wholesale_cost, retail_price "
                           "FROM catalog_items LIMIT 25"));
        layout->addWidget(queryEdit);

        auto* btnRow = new QHBoxLayout();
        auto* execBtn = new QPushButton(tr("Execute"), sqlQueryDialog_);
        execBtn->setObjectName(QStringLiteral("sqlQueryExecuteButton"));
        execBtn->setProperty("primary", true);
        auto* copyCsvBtn = new QPushButton(tr("Copy CSV"), sqlQueryDialog_);
        copyCsvBtn->setObjectName(QStringLiteral("sqlQueryCopyCsvButton"));
        auto* exportCsvBtn = new QPushButton(tr("Export CSV..."), sqlQueryDialog_);
        exportCsvBtn->setObjectName(QStringLiteral("sqlQueryExportCsvButton"));
        auto* closeBtn = new QPushButton(tr("Close"), sqlQueryDialog_);
        btnRow->addWidget(execBtn);
        btnRow->addWidget(copyCsvBtn);
        btnRow->addWidget(exportCsvBtn);
        btnRow->addStretch(1);
        btnRow->addWidget(closeBtn);
        layout->addLayout(btnRow);

        auto* statusLabel = new QLabel(tr("Ready"), sqlQueryDialog_);
        statusLabel->setObjectName(QStringLiteral("sqlQueryStatusLabel"));
        layout->addWidget(statusLabel);

        auto* table = new QTableWidget(0, 0, sqlQueryDialog_);
        table->setObjectName(QStringLiteral("sqlQueryResultsTable"));
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setAlternatingRowColors(true);
        table->horizontalHeader()->setStretchLastSection(true);
        layout->addWidget(table, 1);

        auto buildCsv = [table]() -> QString {
            QStringList lines;
            QStringList headers;
            for (int c = 0; c < table->columnCount(); ++c) {
                const auto* h = table->horizontalHeaderItem(c);
                headers.push_back(escapeCsvField(h ? h->text() : QString()));
            }
            lines.push_back(headers.join(listSeparator()));
            for (int r = 0; r < table->rowCount(); ++r) {
                QStringList fields;
                for (int c = 0; c < table->columnCount(); ++c) {
                    const auto* it = table->item(r, c);
                    fields.push_back(escapeCsvField(it ? it->text() : QString()));
                }
                lines.push_back(fields.join(listSeparator()));
            }
            return lines.join(QLatin1Char('\n'));
        };

        connect(execBtn, &QPushButton::clicked, sqlQueryDialog_,
                [this, queryEdit, table, statusLabel]() {
                    const SqlQueryResult res =
                        evaluateReadOnlySql(session_->currentCatalog(),
                                            queryEdit->toPlainText());
                    if (!res.ok) {
                        table->setRowCount(0);
                        table->setColumnCount(0);
                        statusLabel->setText(tr("Error: %1").arg(res.error));
                        return;
                    }
                    table->setColumnCount(static_cast<int>(res.columns.size()));
                    table->setHorizontalHeaderLabels(res.columns);
                    table->setRowCount(static_cast<int>(res.rows.size()));
                    for (std::size_t r = 0; r < res.rows.size(); ++r) {
                        const auto& rowData = res.rows[r];
                        for (std::size_t c = 0; c < rowData.size(); ++c) {
                            table->setItem(static_cast<int>(r),
                                           static_cast<int>(c),
                                           new QTableWidgetItem(rowData[c]));
                        }
                    }
                    statusLabel->setText(
                        tr("%1 row(s) returned.")
                            .arg(static_cast<qulonglong>(res.rows.size())));
                });
        connect(copyCsvBtn, &QPushButton::clicked, sqlQueryDialog_,
                [buildCsv, statusLabel]() {
                    if (QClipboard* cb = QApplication::clipboard()) {
                        cb->setText(buildCsv());
                        statusLabel->setText(tr("Results copied as CSV."));
                    }
                });
        connect(exportCsvBtn, &QPushButton::clicked, sqlQueryDialog_,
                [this, buildCsv, statusLabel]() {
                    const QString path = QFileDialog::getSaveFileName(
                        sqlQueryDialog_, tr("Export Query Results as CSV"),
                        QStringLiteral("catalog_query.csv"),
                        tr("CSV Files (*.csv);;All Files (*)"));
                    if (path.isEmpty()) {
                        return;
                    }
                    QFile f(path);
                    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
                        statusLabel->setText(tr("Failed to open file for writing: %1")
                                                 .arg(f.errorString()));
                        return;
                    }
                    QTextStream out(&f);
                    out << buildCsv() << '\n';
                    statusLabel->setText(tr("Exported CSV to %1").arg(QFileInfo(path).fileName()));
                });
        connect(closeBtn, &QPushButton::clicked, sqlQueryDialog_, &QDialog::hide);
    }

    sqlQueryDialog_->show();
    sqlQueryDialog_->raise();
    sqlQueryDialog_->activateWindow();
}

// ---------- Recent Files, Options, Customize, Help ----------

void CatalogEditorWindow::refreshRecentFilesMenu() {
    QSettings settings(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
    const QStringList recents = settings.value(QStringLiteral("catalog/recentFiles")).toStringList();
    for (std::size_t i = 0; i < recentFileActions_.size(); ++i) {
        QAction* act = recentFileActions_[i];
        if (!act) {
            continue;
        }
        if (static_cast<int>(i) < recents.size()) {
            const QString path = recents[static_cast<int>(i)];
            const QString label = QStringLiteral("&%1 %2")
                                      .arg(i + 1)
                                      .arg(QFileInfo(path).fileName());
            act->setText(label);
            act->setData(path);
            act->setStatusTip(path);
            act->setToolTip(path);
            act->setVisible(true);
        } else {
            act->setData(QString());
            act->setVisible(false);
        }
    }
}

void CatalogEditorWindow::addRecentFile(const QString& filePath) {
    if (filePath.trimmed().isEmpty()) {
        return;
    }
    const QString absPath = QFileInfo(filePath).absoluteFilePath();
    QSettings settings(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
    QStringList recents = settings.value(QStringLiteral("catalog/recentFiles")).toStringList();
    recents.removeAll(absPath);
    recents.prepend(absPath);
    while (recents.size() > static_cast<int>(recentFileActions_.size())) {
        recents.removeLast();
    }
    settings.setValue(QStringLiteral("catalog/recentFiles"), recents);
    refreshRecentFilesMenu();
}

void CatalogEditorWindow::onRecentFileTriggered() {
    auto* act = qobject_cast<QAction*>(sender());
    if (!act) {
        return;
    }
    const QString path = act->data().toString();
    if (path.isEmpty() || !maybeSave()) {
        return;
    }
    if (!openCatalogFile(path)) {
        showInteractiveError(tr("Open Recent Catalog Error"),
                             tr("Unable to open recent catalog file."));
    }
}

void CatalogEditorWindow::onUndoRecordTriggered() {
    refreshInspector();
    syncCurveFitPanel();
    statusBar()->showMessage(tr("Reverted unsaved field edits on current record."),
                             kDefaultStatusMessageMs);
}

void CatalogEditorWindow::onTextCutTriggered() {
    QWidget* fw = QApplication::focusWidget();
    if (auto* le = qobject_cast<QLineEdit*>(fw)) {
        le->cut();
    } else if (auto* pte = qobject_cast<QPlainTextEdit*>(fw)) {
        pte->cut();
    } else if (auto* te = qobject_cast<QTextEdit*>(fw)) {
        te->cut();
    }
}

void CatalogEditorWindow::onTextCopyTriggered() {
    QWidget* fw = QApplication::focusWidget();
    if (auto* le = qobject_cast<QLineEdit*>(fw)) {
        le->copy();
    } else if (auto* pte = qobject_cast<QPlainTextEdit*>(fw)) {
        pte->copy();
    } else if (auto* te = qobject_cast<QTextEdit*>(fw)) {
        te->copy();
    }
}

void CatalogEditorWindow::onTextPasteTriggered() {
    QWidget* fw = QApplication::focusWidget();
    if (auto* le = qobject_cast<QLineEdit*>(fw)) {
        le->paste();
    } else if (auto* pte = qobject_cast<QPlainTextEdit*>(fw)) {
        pte->paste();
    } else if (auto* te = qobject_cast<QTextEdit*>(fw)) {
        te->paste();
    }
}

void CatalogEditorWindow::onEditItemTriggered() {
    if (!selectedItemIndex().has_value()) {
        return;
    }
    if (descriptionEdit_ && descriptionEdit_->isVisible() && descriptionEdit_->isEnabled()) {
        descriptionEdit_->setFocus();
        descriptionEdit_->selectAll();
    } else if (pfmPipeTypeEdit_ && pfmPipeTypeEdit_->isVisible()) {
        pfmPipeTypeEdit_->setFocus();
        pfmPipeTypeEdit_->selectAll();
    } else if (supCodeEdit_ && supCodeEdit_->isVisible()) {
        supCodeEdit_->setFocus();
        supCodeEdit_->selectAll();
    }
}

void CatalogEditorWindow::onFindTriggered() {
    onFindReplaceTriggered();
    if (findReplaceDialog_) {
        if (auto* findEdit = findReplaceDialog_->findChild<QLineEdit*>(
                QStringLiteral("findReplaceFindEdit"))) {
            findEdit->setFocus();
            findEdit->selectAll();
        }
    }
}

void CatalogEditorWindow::onFindNextTriggered() {
    QString query = lastFindText_;
    if (query.isEmpty() && quickSearchCombo_) {
        query = quickSearchCombo_->currentText().trimmed();
    }
    if (query.isEmpty()) {
        onFindTriggered();
        return;
    }
    QString msg;
    findNextMatch(query, lastFindFieldIndex_, lastFindScopeIndex_,
                  lastFindCaseSensitive_, &msg, true);
    statusBar()->showMessage(msg, kDefaultStatusMessageMs);
}

void CatalogEditorWindow::onFindPreviousTriggered() {
    QString query = lastFindText_;
    if (query.isEmpty() && quickSearchCombo_) {
        query = quickSearchCombo_->currentText().trimmed();
    }
    if (query.isEmpty()) {
        onFindTriggered();
        return;
    }
    QString msg;
    findNextMatch(query, lastFindFieldIndex_, lastFindScopeIndex_,
                  lastFindCaseSensitive_, &msg, false);
    statusBar()->showMessage(msg, kDefaultStatusMessageMs);
}

void CatalogEditorWindow::onViewCurveFitToggled(bool visible) {
    if (curveFitDock_ && curveFitDock_->isVisible() != visible) {
        curveFitDock_->setVisible(visible);
        if (visible) {
            syncCurveFitPanel();
        }
    }
}

void CatalogEditorWindow::onViewStatusBarToggled(bool visible) {
    statusBar()->setVisible(visible);
}

// ---------- Component Assembly & Nozzle Workflow Slots ----------

void CatalogEditorWindow::onNewAssemblyTriggered() {
    const Section section = currentSection();
    if (!isComponentGroupSection(section) || section == Section::Pipes ||
        section == Section::Tapes || section == Section::Wires) {
        statusBar()->showMessage(tr("Assemblies are not supported in this component group."),
                                 kDefaultStatusMessageMs);
        return;
    }
    const std::size_t countBefore = sectionItemCount(section);
    onAddItemTriggered();
    // Only the freshly appended item may be flagged; if Add failed, do nothing rather
    // than marking whatever row happens to be selected.
    if (sectionItemCount(section) != countBefore + 1) {
        return;
    }
    const CatalogGroup grp = sectionToGroup(section);
    const std::size_t idx = countBefore;
    const Status st = session_->applyMutation(
        "Mark item as assembly",
        [grp, section, idx](CatalogSnapshot& cat) -> Status {
            CatalogItemBase* b = nullptr;
            const CatalogItemBase* cb = getBaseForSection(cat, section, idx);
            if (cb) {
                b = findBaseMut(cat, grp, cb->id);
            }
            if (!b) {
                return Status::failure(ErrorCode::NotFound, "Item not found.");
            }
            b->isAssembly = true;
            return Status::success();
        });
    if (st.ok()) {
        refreshAll();
        if (subPaneTabs_) {
            subPaneTabs_->setCurrentIndex(0);
        }
        statusBar()->showMessage(tr("Created new assembly. Add constituent members below."),
                                 kDefaultStatusMessageMs);
        emit catalogChanged();
    }
}

void CatalogEditorWindow::onEditAssemblyTriggered() {
    if (!selectedItemIndex().has_value()) {
        return;
    }
    if (isAssemblyCheck_) {
        isAssemblyCheck_->setChecked(true);
    }
    if (subPaneTabs_) {
        subPaneTabs_->setCurrentIndex(0);
    }
    refreshSubPane();
    if (subPaneAssemblyTable_) {
        subPaneAssemblyTable_->setFocus();
    }
}

void CatalogEditorWindow::onAddToAssemblyTriggered() {
    onAssemblyAddMemberClicked();
}

void CatalogEditorWindow::onRemoveFromAssemblyTriggered() {
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    const Section section = currentSection();
    if (!optIdx.has_value() || !isComponentGroupSection(section)) {
        return;
    }
    int row = -1;
    if (subPaneAssemblyTable_ && subPaneAssemblyTable_->currentRow() >= 0) {
        row = subPaneAssemblyTable_->currentRow();
        const QTableWidgetItem* grpItem = subPaneAssemblyTable_->item(row, 0);
        if (!grpItem) {
            return;
        }
        const auto memberIdx = static_cast<std::size_t>(grpItem->data(Qt::UserRole).toInt());
        const CatalogGroup parentGroup = sectionToGroup(section);
        const CatalogItemBase* parentBase =
            getBaseForSection(session_->currentCatalog(), section, *optIdx);
        if (!parentBase) {
            return;
        }
        const std::string parentId = parentBase->id;
        const Status st = session_->applyMutation(
            "Remove assembly member",
            [parentGroup, parentId, memberIdx](CatalogSnapshot& cat) -> Status {
                CatalogItemBase* pBase = findBaseMut(cat, parentGroup, parentId);
                if (!pBase || memberIdx >= pBase->assemblyMembers.size()) {
                    return Status::failure(ErrorCode::NotFound, "Assembly member not found.");
                }
                pBase->assemblyMembers.erase(
                    pBase->assemblyMembers.begin() + static_cast<std::ptrdiff_t>(memberIdx));
                return Status::success();
            });
        if (!st.ok()) {
            setError(st.error, formatStatusMessage(st, tr("Failed to remove assembly member.")));
            return;
        }
        clearError();
        refreshAll();
        statusBar()->showMessage(tr("Removed assembly member."), kDefaultStatusMessageMs);
        emit catalogChanged();
        return;
    }
    onAssemblyRemoveMemberClicked();
}

void CatalogEditorWindow::onFinishAssemblyTriggered() {
    onAssemblyRecalcPriceClicked();
}

void CatalogEditorWindow::onEditNozzlesTriggered() {
    if (currentSection() != Section::Outlets || !selectedItemIndex().has_value()) {
        statusBar()->showMessage(tr("Select an Outlet on the Outlets tab to edit linked nozzles."),
                                 kDefaultStatusMessageMs);
        return;
    }
    if (outletLinkedNozzlesList_) {
        outletLinkedNozzlesList_->setFocus();
    }
    if (subPaneTabs_) {
        subPaneTabs_->setCurrentIndex(0);
    }
}

void CatalogEditorWindow::onAddNozzlesTriggered() {
    if (currentSection() != Section::Outlets || !selectedItemIndex().has_value()) {
        return;
    }
    onOutletAddLinkedNozzleClicked();
    onApplyChangesClicked();
}

void CatalogEditorWindow::onRemoveNozzlesTriggered() {
    if (currentSection() != Section::Outlets || !selectedItemIndex().has_value()) {
        return;
    }
    onOutletRemoveLinkedNozzleClicked();
    onApplyChangesClicked();
}

// ---------- Record Navigator ----------

void CatalogEditorWindow::refreshRecordNavigator() {
    if (!recordNavBar_ || !itemTable_) {
        return;
    }
    const int count = itemTable_->rowCount();
    const int cur = itemTable_->currentRow();
    const int displayRow = (count > 0 && cur >= 0) ? (cur + 1) : 0;

    if (navRecordEdit_) {
        QSignalBlocker blocker(navRecordEdit_);
        navRecordEdit_->setText(QString::number(displayRow));
        navRecordEdit_->setEnabled(count > 0);
    }
    if (navCountLabel_) {
        navCountLabel_->setText(tr("of %1").arg(count));
    }
    if (navFirstBtn_) navFirstBtn_->setEnabled(count > 0 && cur > 0);
    if (navPrevBtn_) navPrevBtn_->setEnabled(count > 0 && cur > 0);
    if (navNextBtn_) navNextBtn_->setEnabled(count > 0 && cur >= 0 && cur < count - 1);
    if (navLastBtn_) navLastBtn_->setEnabled(count > 0 && cur >= 0 && cur < count - 1);
}

void CatalogEditorWindow::onNavFirstClicked() {
    if (itemTable_ && itemTable_->rowCount() > 0) {
        itemTable_->selectRow(0);
        itemTable_->scrollToItem(itemTable_->item(0, 0));
    }
}

void CatalogEditorWindow::onNavPrevClicked() {
    if (!itemTable_ || itemTable_->rowCount() == 0) {
        return;
    }
    const int target = std::max(0, itemTable_->currentRow() - 1);
    itemTable_->selectRow(target);
    itemTable_->scrollToItem(itemTable_->item(target, 0));
}

void CatalogEditorWindow::onNavNextClicked() {
    if (!itemTable_ || itemTable_->rowCount() == 0) {
        return;
    }
    const int target = std::min(itemTable_->rowCount() - 1, itemTable_->currentRow() + 1);
    itemTable_->selectRow(target);
    itemTable_->scrollToItem(itemTable_->item(target, 0));
}

void CatalogEditorWindow::onNavLastClicked() {
    if (itemTable_ && itemTable_->rowCount() > 0) {
        const int last = itemTable_->rowCount() - 1;
        itemTable_->selectRow(last);
        itemTable_->scrollToItem(itemTable_->item(last, 0));
    }
}

void CatalogEditorWindow::onNavRecordSubmitted() {
    if (!itemTable_ || !navRecordEdit_ || itemTable_->rowCount() == 0) {
        return;
    }
    bool ok = false;
    const int requested = navRecordEdit_->text().trimmed().toInt(&ok);
    if (!ok) {
        refreshRecordNavigator();
        return;
    }
    const int clamped = std::clamp(requested, 1, itemTable_->rowCount()) - 1;
    itemTable_->selectRow(clamped);
    itemTable_->scrollToItem(itemTable_->item(clamped, 0));
    refreshRecordNavigator();
}

// ---------- Lower Sub-Pane (Assembly Items + Query) ----------

void CatalogEditorWindow::refreshSubPane() {
    if (!subPaneAssemblyTable_) {
        return;
    }
    const Section section = currentSection();
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    QSignalBlocker blocker(subPaneAssemblyTable_);
    subPaneAssemblyTable_->setRowCount(0);

    const bool canAssemble = isComponentGroupSection(section) &&
                             section != Section::Pipes &&
                             section != Section::Tapes &&
                             section != Section::Wires;
    if (subPaneAsmAddBtn_) subPaneAsmAddBtn_->setEnabled(canAssemble && optIdx.has_value());
    if (subPaneAsmRemoveBtn_) subPaneAsmRemoveBtn_->setEnabled(false);
    if (subPaneAsmRecalcBtn_) subPaneAsmRecalcBtn_->setEnabled(canAssemble && optIdx.has_value());

    if (!optIdx.has_value() || !isComponentGroupSection(section)) {
        return;
    }
    const CatalogSnapshot& cat = session_->currentCatalog();
    const CatalogItemBase* base = getBaseForSection(cat, section, *optIdx);
    if (!base) {
        return;
    }
    for (std::size_t i = 0; i < base->assemblyMembers.size(); ++i) {
        const auto& member = base->assemblyMembers[i];
        const CatalogItemBase* childBase = findBaseConst(cat, member.group, member.itemId);
        const int row = subPaneAssemblyTable_->rowCount();
        subPaneAssemblyTable_->insertRow(row);

        auto* grpItem = new QTableWidgetItem(catalogGroupDisplayName(member.group));
        grpItem->setFlags(grpItem->flags() & ~Qt::ItemIsEditable);
        grpItem->setData(Qt::UserRole, static_cast<int>(i));
        subPaneAssemblyTable_->setItem(row, 0, grpItem);

        auto* idItem = new QTableWidgetItem(QString::fromStdString(member.itemId));
        idItem->setFlags(idItem->flags() & ~Qt::ItemIsEditable);
        subPaneAssemblyTable_->setItem(row, 1, idItem);

        auto* descItem = new QTableWidgetItem(
            childBase ? QString::fromStdString(childBase->description) : tr("(missing)"));
        descItem->setFlags(descItem->flags() & ~Qt::ItemIsEditable);
        subPaneAssemblyTable_->setItem(row, 2, descItem);

        auto* qtyItem = new QTableWidgetItem(formatSignificant(member.quantity, 6));
        subPaneAssemblyTable_->setItem(row, 3, qtyItem);

        const double ws = childBase ? childBase->wholesaleCost * member.quantity : 0.0;
        const double rt = childBase ? childBase->retailPrice * member.quantity : 0.0;
        auto* wsItem = new QTableWidgetItem(formatNumber(ws, 2));
        wsItem->setFlags(wsItem->flags() & ~Qt::ItemIsEditable);
        subPaneAssemblyTable_->setItem(row, 4, wsItem);

        auto* rtItem = new QTableWidgetItem(formatNumber(rt, 2));
        rtItem->setFlags(rtItem->flags() & ~Qt::ItemIsEditable);
        subPaneAssemblyTable_->setItem(row, 5, rtItem);
    }
    if (subPaneAsmRemoveBtn_) {
        subPaneAsmRemoveBtn_->setEnabled(subPaneAssemblyTable_->rowCount() > 0);
    }
}

void CatalogEditorWindow::onSubPaneAssemblyCellChanged(int row, int column) {
    if (column != 3 || !subPaneAssemblyTable_ ||
        row < 0 || row >= subPaneAssemblyTable_->rowCount()) {
        return;
    }
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    const Section section = currentSection();
    if (!optIdx.has_value() || !isComponentGroupSection(section)) {
        return;
    }
    const QTableWidgetItem* grpItem = subPaneAssemblyTable_->item(row, 0);
    const QTableWidgetItem* qtyItem = subPaneAssemblyTable_->item(row, 3);
    if (!grpItem || !qtyItem) {
        return;
    }
    const auto parsedQty = parseNumber(qtyItem->text());
    const bool ok = parsedQty.has_value();
    const double newQty = parsedQty.value_or(0.0);
    if (!ok || !std::isfinite(newQty) || newQty <= 0.0) {
        setError(ErrorCode::InvalidArgument,
                 tr("Assembly member quantity must be a positive number."));
        refreshSubPane();
        return;
    }
    const auto memberIdx = static_cast<std::size_t>(grpItem->data(Qt::UserRole).toInt());
    const CatalogGroup parentGroup = sectionToGroup(section);
    const CatalogItemBase* parentBase =
        getBaseForSection(session_->currentCatalog(), section, *optIdx);
    if (!parentBase) {
        return;
    }
    const std::string parentId = parentBase->id;

    const Status st = session_->applyMutation(
        "Update assembly member quantity",
        [parentGroup, parentId, memberIdx, newQty](CatalogSnapshot& cat) -> Status {
            CatalogItemBase* pBase = findBaseMut(cat, parentGroup, parentId);
            if (!pBase || memberIdx >= pBase->assemblyMembers.size()) {
                return Status::failure(ErrorCode::NotFound, "Assembly member not found.");
            }
            pBase->assemblyMembers[memberIdx].quantity = newQty;
            return Status::success();
        });
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to update quantity.")));
        refreshSubPane();
        return;
    }
    clearError();
    refreshAssemblyEditor();
    refreshSubPane();
    refreshActionStates();
    emit catalogChanged();
}

void CatalogEditorWindow::loadSavedQueries() {
    savedQueries_.clear();
    // Built-in read-only preset queries
    // 15 built-in read-only presets (bulk-update templates are previews of affected rows;
    // the in-memory SQL engine is SELECT-only by design).
    const std::pair<const char*, const char*> kBuiltIns[] = {
        // Bulk supplier price updates (preview of affected rows) - 4
        {"Retail Price - all tables (preview)",
         "SELECT group, id, description, supplier_code, retail_price FROM catalog_items ORDER BY group ASC"},
        {"Retail Price - one Supplier Cost Code (preview)",
         "SELECT group, id, description, retail_price FROM catalog_items WHERE supplier_code = 'SUP1'"},
        {"Wholesale Price - all tables (preview)",
         "SELECT group, id, description, supplier_code, wholesale_cost FROM catalog_items ORDER BY group ASC"},
        {"Wholesale Price - one Supplier Cost Code (preview)",
         "SELECT group, id, description, wholesale_cost FROM catalog_items WHERE supplier_code = 'SUP1'"},
        // Supplier code & usage maintenance - 3
        {"Supplier Cost Code - replace candidates",
         "SELECT group, id, description, supplier_code FROM catalog_items ORDER BY supplier_code ASC"},
        {"Usage flags by Supplier Cost Code",
         "SELECT group, id, description, supplier_code, usage_code FROM catalog_items ORDER BY supplier_code ASC"},
        {"Usage flags by Pipe Type (pipes)",
         "SELECT pipe_type, id, description, usage_code, nominal_diameter_mm FROM pipes ORDER BY pipe_type ASC"},
        // Catalog QA & hygiene audits - 5
        {"QA: blank Warehouse Code",
         "SELECT group, id, description FROM catalog_items WHERE warehouse_code = ''"},
        {"QA: zero Wholesale Price",
         "SELECT group, id, description FROM catalog_items WHERE wholesale_cost <= 0"},
        {"QA: zero Retail Price",
         "SELECT group, id, description FROM catalog_items WHERE retail_price <= 0"},
        {"QA: duplicate Description + Warehouse Code candidates",
         "SELECT group, id, description, warehouse_code FROM catalog_items ORDER BY description ASC"},
        {"QA: pipes with zero roughness or zero ID",
         "SELECT id, description, actual_diameter_mm, roughness_c FROM pipes WHERE actual_diameter_mm <= 0"},
        // Hydraulic coefficient inspection - 3
        {"Valves & Other Hydraulics coefficients",
         "SELECT id, description, headloss_k, headloss_n, headloss_c FROM valves ORDER BY id ASC"},
        {"Nozzle flow & radius equations",
         "SELECT id, description, flow_k, flow_n, radius_eq_a, radius_eq_b FROM nozzles ORDER BY id ASC"},
        {"Pump quadratic curve coefficients",
         "SELECT id, description, curve_a, curve_b, curve_c FROM pumps ORDER BY id ASC"},
    };
    for (const auto& [name, sql] : kBuiltIns) {
        savedQueries_.emplace_back(tr(name), QString::fromLatin1(sql));
    }

    QSettings settings(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
    const QVariantList userList = settings.value(QStringLiteral("catalog/savedQueries")).toList();
    for (const QVariant& entry : userList) {
        const QVariantMap map = entry.toMap();
        const QString name = map.value(QStringLiteral("name")).toString().trimmed();
        const QString sql = map.value(QStringLiteral("sql")).toString().trimmed();
        if (!name.isEmpty() && !sql.isEmpty()) {
            savedQueries_.emplace_back(name, sql);
        }
    }
}

void CatalogEditorWindow::saveSavedQueries() const {
    constexpr std::size_t kBuiltInCount = 15;
    QVariantList userList;
    for (std::size_t i = kBuiltInCount; i < savedQueries_.size(); ++i) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), savedQueries_[i].first);
        map.insert(QStringLiteral("sql"), savedQueries_[i].second);
        userList.push_back(map);
    }
    QSettings settings(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
    settings.setValue(QStringLiteral("catalog/savedQueries"), userList);
}

void CatalogEditorWindow::populateQueryPresetCombo() {
    if (!subPaneQueryPresetCombo_) {
        return;
    }
    QSignalBlocker blocker(subPaneQueryPresetCombo_);
    subPaneQueryPresetCombo_->clear();
    for (const auto& [name, sql] : savedQueries_) {
        subPaneQueryPresetCombo_->addItem(name, sql);
    }
}

void CatalogEditorWindow::onSubPaneQueryPresetChanged(int index) {
    if (!subPaneQueryPresetCombo_ || !subPaneQueryEdit_ || index < 0) {
        return;
    }
    const QString sql = subPaneQueryPresetCombo_->itemData(index).toString();
    if (!sql.isEmpty()) {
        subPaneQueryEdit_->setPlainText(sql);
    }
}

void CatalogEditorWindow::executeSubPaneQuery() {
    if (!subPaneQueryEdit_ || !subPaneQueryResultsTable_ || !subPaneQueryStatusLabel_) {
        return;
    }
    if (subPaneTabs_ && showQueryTab_) {
        subPaneTabs_->setCurrentIndex(1);
    }
    const SqlQueryResult res = evaluateReadOnlySql(session_->currentCatalog(),
                                                   subPaneQueryEdit_->toPlainText());
    if (!res.ok) {
        subPaneQueryResultsTable_->setRowCount(0);
        subPaneQueryResultsTable_->setColumnCount(0);
        subPaneQueryStatusLabel_->setText(tr("Error: %1").arg(res.error));
        return;
    }
    subPaneQueryResultsTable_->setColumnCount(static_cast<int>(res.columns.size()));
    subPaneQueryResultsTable_->setHorizontalHeaderLabels(res.columns);
    subPaneQueryResultsTable_->setRowCount(static_cast<int>(res.rows.size()));
    for (std::size_t r = 0; r < res.rows.size(); ++r) {
        const auto& rowData = res.rows[r];
        for (std::size_t c = 0; c < rowData.size(); ++c) {
            subPaneQueryResultsTable_->setItem(static_cast<int>(r),
                                               static_cast<int>(c),
                                               new QTableWidgetItem(rowData[c]));
        }
    }
    subPaneQueryStatusLabel_->setText(
        tr("%1 row(s) returned.").arg(static_cast<qulonglong>(res.rows.size())));
}

void CatalogEditorWindow::onQueryExecuteTriggered() {
    executeSubPaneQuery();
}

void CatalogEditorWindow::onQuerySaveTriggered() {
    if (!subPaneQueryEdit_) {
        return;
    }
    const QString sql = subPaneQueryEdit_->toPlainText().trimmed();
    if (sql.isEmpty()) {
        statusBar()->showMessage(tr("Query editor is empty."), kDefaultStatusMessageMs);
        return;
    }
    bool ok = false;
    const QString name = QInputDialog::getText(
        this, tr("Save Query"), tr("Query name:"), QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty()) {
        return;
    }
    savedQueries_.emplace_back(name, sql);
    saveSavedQueries();
    populateQueryPresetCombo();
    subPaneQueryPresetCombo_->setCurrentIndex(subPaneQueryPresetCombo_->count() - 1);
    statusBar()->showMessage(tr("Saved query '%1'.").arg(name), kDefaultStatusMessageMs);
}

void CatalogEditorWindow::onQueryDeleteTriggered() {
    if (!subPaneQueryPresetCombo_) {
        return;
    }
    const int idx = subPaneQueryPresetCombo_->currentIndex();
    constexpr int kBuiltInCount = 15;
    if (idx < kBuiltInCount || static_cast<std::size_t>(idx) >= savedQueries_.size()) {
        statusBar()->showMessage(tr("Built-in preset queries cannot be deleted."),
                                 kDefaultStatusMessageMs);
        return;
    }
    savedQueries_.erase(savedQueries_.begin() + idx);
    saveSavedQueries();
    populateQueryPresetCombo();
    statusBar()->showMessage(tr("Deleted saved query."), kDefaultStatusMessageMs);
}

void CatalogEditorWindow::onQueryReloadTriggered() {
    loadSavedQueries();
    populateQueryPresetCombo();
    statusBar()->showMessage(tr("Reloaded saved queries."), kDefaultStatusMessageMs);
}

// ---------- Window Menu ----------

void CatalogEditorWindow::updateWindowMenu() {
    if (!windowSelfAction_) {
        return;
    }
    const std::optional<std::filesystem::path> fp = session_->filePath();
    const QString fileName =
        fp.has_value() ? QFileInfo(QString::fromStdWString(fp->wstring())).fileName()
                       : tr("Untitled Catalog");
    windowSelfAction_->setText(QStringLiteral("&1 %1").arg(fileName));
}

void CatalogEditorWindow::onWindowCascadeTriggered() {
    showNormal();
    raise();
    activateWindow();
    statusBar()->showMessage(tr("Single active catalog window arranged (Cascade)."),
                             kDefaultStatusMessageMs);
}

void CatalogEditorWindow::onWindowTileTriggered() {
    showNormal();
    raise();
    activateWindow();
    statusBar()->showMessage(tr("Single active catalog window arranged (Tile)."),
                             kDefaultStatusMessageMs);
}

void CatalogEditorWindow::onWindowArrangeIconsTriggered() {
    statusBar()->showMessage(tr("Window icons arranged."), kDefaultStatusMessageMs);
}

// ---------- Tools -> Options & Customize ----------

void CatalogEditorWindow::onToolsOptionsTriggered() {
    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("catalogOptionsDialog"));
    dlg.setWindowTitle(tr("Catalog Editor Options"));
    dlg.resize(400, 210);

    auto* layout = new QVBoxLayout(&dlg);
    auto* warnBox = new QGroupBox(tr("Warnings and Errors"), &dlg);
    auto* warnLayout = new QVBoxLayout(warnBox);
    auto* warnDelCheck = new QCheckBox(tr("Warn before deleting a component"), warnBox);
    warnDelCheck->setChecked(warnBeforeDelete_);
    auto* showErrCheck = new QCheckBox(
        tr("Show errors in internal structure when noticed"), warnBox);
    showErrCheck->setChecked(showInternalErrors_);
    warnLayout->addWidget(warnDelCheck);
    warnLayout->addWidget(showErrCheck);
    layout->addWidget(warnBox);

    auto* appBox = new QGroupBox(tr("Application"), &dlg);
    auto* appLayout = new QVBoxLayout(appBox);
    auto* showQueryCheck = new QCheckBox(tr("Show Query tab"), appBox);
    showQueryCheck->setChecked(showQueryTab_);
    appLayout->addWidget(showQueryCheck);
    layout->addWidget(appBox);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(buttons);

    if (dlg.exec() == QDialog::Accepted) {
        warnBeforeDelete_ = warnDelCheck->isChecked();
        showInternalErrors_ = showErrCheck->isChecked();
        showQueryTab_ = showQueryCheck->isChecked();
        if (subPaneTabs_) {
            subPaneTabs_->setTabVisible(1, showQueryTab_);
        if (queryToolBar_) { queryToolBar_->setVisible(showQueryTab_); }
        }
        QSettings settings(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
        settings.setValue(QStringLiteral("catalog/warnBeforeDelete"), warnBeforeDelete_);
        settings.setValue(QStringLiteral("catalog/showInternalErrors"), showInternalErrors_);
        settings.setValue(QStringLiteral("catalog/showQueryTab"), showQueryTab_);
    }
}

void CatalogEditorWindow::onToolsCustomizeTriggered() {
    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("catalogCustomizeDialog"));
    dlg.setWindowTitle(tr("Customize Toolbars"));
    dlg.resize(400, 260);

    auto* layout = new QVBoxLayout(&dlg);
    auto* tabs = new QTabWidget(&dlg);

    auto* tbPage = new QWidget(tabs);
    auto* tbLayout = new QVBoxLayout(tbPage);
    auto* tbVisCheck = new QCheckBox(tr("Catalog Toolbar"), tbPage);
    tbVisCheck->setChecked(toolBar_ && toolBar_->isVisible());
    auto* largeIconsCheck = new QCheckBox(tr("Large Buttons"), tbPage);
    largeIconsCheck->setChecked(toolBar_ && toolBar_->iconSize().width() >= 24);
    auto* showTextCheck = new QCheckBox(tr("Show Text Labels"), tbPage);
    showTextCheck->setChecked(toolBar_ && toolBar_->toolButtonStyle() != Qt::ToolButtonIconOnly);
    tbLayout->addWidget(tbVisCheck);
    tbLayout->addWidget(largeIconsCheck);
    tbLayout->addWidget(showTextCheck);
    tbLayout->addStretch(1);
    tabs->addTab(tbPage, tr("Toolbars"));

    auto* cmdPage = new QWidget(tabs);
    auto* cmdLayout = new QVBoxLayout(cmdPage);
    auto* cmdList = new QListWidget(cmdPage);
    if (toolBar_) {
        for (QAction* act : toolBar_->actions()) {
            if (act && !act->isSeparator() && !act->text().isEmpty()) {
                cmdList->addItem(act->text().remove(QLatin1Char('&')));
            }
        }
    }
    cmdLayout->addWidget(cmdList);
    tabs->addTab(cmdPage, tr("Commands"));

    layout->addWidget(tabs, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(buttons);

    if (dlg.exec() == QDialog::Accepted && toolBar_) {
        toolBar_->setVisible(tbVisCheck->isChecked());
        const int sz = largeIconsCheck->isChecked() ? 24 : 18;
        toolBar_->setIconSize(QSize(sz, sz));
        toolBar_->setToolButtonStyle(
            showTextCheck->isChecked() ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
    }
}

// ---------- Help Menu ----------

void CatalogEditorWindow::onHelpContentsTriggered() {
    QMessageBox::information(
        this,
        tr("Component Catalog Editor Help"),
        tr("Component Catalog Editor Shortcuts:\n"
           "  Ctrl+N / Ctrl+O / Ctrl+S : New / Open / Save Copy As\n"
           "  Ctrl+M                   : Merge Catalog\n"
           "  Ctrl+Z / Ctrl+R          : Undo / Redo\n"
           "  Ctrl+Shift+C / V         : Copy / Paste Component\n"
           "  Ctrl+F / Ctrl+H          : Find / Replace\n"
           "  F3 / Shift+F3            : Find Next / Find Previous\n"
           "  Ctrl+T                   : Toggle Curve Fit Dock\n"
           "  Shift+Enter / Enter      : Add Item / Edit Item\n"
           "  F1                       : Help Contents"));
}

void CatalogEditorWindow::onHelpAboutTriggered() {
    auto about = irrigation::ui::style::createAboutDialog(this, themeMode_);
    if (about) {
        about->exec();
    }
}

// ---------- Curve Fit Panel Sync & Transfer ----------

void CatalogEditorWindow::syncCurveFitPanel() {
    if (!curveFitPanel_) {
        return;
    }
    const Section section = currentSection();
    const std::optional<std::size_t> optIdx = selectedItemIndex();
    const CatalogSnapshot& cat = session_->currentCatalog();

    // A fitted result belongs to the item that was selected when it was computed:
    // drop it as soon as another item (or none) is selected so [=>] cannot overwrite
    // a different item.
    QString itemKey;
    if (optIdx.has_value()) {
        const CatalogItemBase* kb =
            isComponentGroupSection(section) ? getBaseForSection(cat, section, *optIdx) : nullptr;
        itemKey = QStringLiteral("%1:%2")
                      .arg(static_cast<int>(section))
                      .arg(kb ? QString::fromStdString(kb->id) : QString::number(*optIdx));
    }
    if (curveFitPanel_->property("fitItemKey").toString() != itemKey) {
        curveFitPanel_->clearFitResult();
        curveFitPanel_->setProperty("fitItemKey", itemKey);
    }

    if (!optIdx.has_value()) {
        curveFitPanel_->clearCurrentCoefficients();
        return;
    }
    const std::size_t idx = *optIdx;

    switch (section) {
        case Section::Nozzles:
            if (idx < cat.nozzles.size()) {
                const auto& nz = cat.nozzles[idx];
                if (curveFitPanel_->currentModel() == CurveFitPanel::CurveFitModel::OutletRadius) {
                    curveFitPanel_->setCurrentCoefficients(
                        CurveFitKind::OutletRadius,
                        {{QStringLiteral("K"), nz.radiusEqA},
                         {QStringLiteral("n"), nz.radiusEqB}});
                } else {
                    curveFitPanel_->setModel(CurveFitPanel::CurveFitModel::OutletFlow);
                    curveFitPanel_->setCurrentCoefficients(
                        CurveFitKind::OutletFlow,
                        {{QStringLiteral("K"), nz.flowConstant},
                         {QStringLiteral("n"), nz.flowIndex}});
                }
            }
            break;
        case Section::Outlets:
            if (idx < cat.outlets.size()) {
                const std::string& defNzId = cat.outlets[idx].defaultNozzleId;
                bool found = false;
                for (const auto& nz : cat.nozzles) {
                    if (nz.base.id == defNzId) {
                        curveFitPanel_->setModel(CurveFitPanel::CurveFitModel::OutletFlow);
                        curveFitPanel_->setCurrentCoefficients(
                            CurveFitKind::OutletFlow,
                            {{QStringLiteral("K"), nz.flowConstant},
                             {QStringLiteral("n"), nz.flowIndex}});
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    curveFitPanel_->clearCurrentCoefficients();
                }
            }
            break;
        case Section::Valves:
            if (idx < cat.valves.size()) {
                const auto& v = cat.valves[idx];
                const auto m = curveFitPanel_->currentModel();
                if (m != CurveFitPanel::CurveFitModel::ValveLoss &&
                    m != CurveFitPanel::CurveFitModel::ValveLossWithIntercept) {
                    curveFitPanel_->setModel(CurveFitPanel::CurveFitModel::ValveLoss);
                }
                curveFitPanel_->setCurrentCoefficients(
                    curveFitPanel_->currentCurveKind(),
                    {{QStringLiteral("K"), v.headlossConstant},
                     {QStringLiteral("n"), v.headlossIndex},
                     {QStringLiteral("C"), v.headlossIntercept}});
            }
            break;
        case Section::OtherHydraulics:
            if (idx < cat.otherHydraulics.size()) {
                const auto& h = cat.otherHydraulics[idx];
                curveFitPanel_->setModel(CurveFitPanel::CurveFitModel::MiscLoss);
                curveFitPanel_->setCurrentCoefficients(
                    CurveFitKind::ValveHeadlossWithIntercept,
                    {{QStringLiteral("K"), h.headlossConstant},
                     {QStringLiteral("n"), h.headlossIndex},
                     {QStringLiteral("C"), h.headlossIntercept}});
            }
            break;
        case Section::Pumps:
            if (idx < cat.pumps.size()) {
                const auto& p = cat.pumps[idx];
                curveFitPanel_->setModel(CurveFitPanel::CurveFitModel::PumpHead);
                curveFitPanel_->setCurrentCoefficients(
                    CurveFitKind::PumpHeadFlow,
                    {{QStringLiteral("A"), p.curveA},
                     {QStringLiteral("B"), p.curveB},
                     {QStringLiteral("C"), p.curveC}});
            }
            break;
        case Section::Pipes:
            curveFitPanel_->clearCurrentCoefficients();
            break;
        default:
            curveFitPanel_->clearCurrentCoefficients();
            break;
    }
}

void CatalogEditorWindow::onCurveFitTransferRequested(CurveFitKind /*kind*/,
                                                      const CurveFitResult& result) {
    applyFittedCurveToSelected(result);
}

}  // namespace irrigation::ui
