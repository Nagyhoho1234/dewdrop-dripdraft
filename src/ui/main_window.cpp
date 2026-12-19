// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "main_window.hpp"
#include "path_utils.hpp"
#include "number_locale.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <functional>
#include <limits>
#include <map>
#include <new>
#include <utility>

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMetaType>
#include <QPageLayout>
#include <QPageSetupDialog>
#include <QPageSize>
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSize>
#include <QSpinBox>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

#include "irrigation/contracts/catalog_store.hpp"
#include "birds_eye_widget.hpp"
#include "cad_dialogs.hpp"
#include "catalog_editor_window.hpp"
#include "design_dialogs.hpp"
#include "drawing_dialogs.hpp"
#include "fittings_bom_dialogs.hpp"
#include "hydraulic_dialogs.hpp"
#include "import_repair_dialogs.hpp"
#include "layer_manager_dialog.hpp"
#include "match_change_dialog.hpp"
#include "object_info_dialog.hpp"
#include "plan_viewport_widget.hpp"
#include "plot_dialogs.hpp"
#include "settings_sheet_dialog.hpp"
#include "terrain_area_dialogs.hpp"
#include "toolbar_customize_dialog.hpp"

namespace irrigation::ui {

namespace {

constexpr int kDefaultStatusMessageMs = 5000;

QString formatUnitPresetShort(irrigation::core::UnitPreset preset) {
    return preset == irrigation::core::UnitPreset::US ? QStringLiteral("US")
                                                      : QStringLiteral("Metric");
}

QString projectFileFilter() {
    const QString ext = QString::fromUtf8(irrigation::core::kProjectFileExtension);
    return QStringLiteral("Irrigation Projects (*%1);;All Files (*)").arg(ext);
}

QString formatStatusMessage(const irrigation::core::Status& status,
                            const QString& fallback) {
    if (!status.message.empty()) {
        return QString::fromStdString(status.message);
    }
    return fallback;
}

// Suppresses result invalidation while the design / fitting engines write
// their own results into the project.
class ScopedFlag {
public:
    explicit ScopedFlag(bool& flag) : flag_(flag), previous_(flag) { flag_ = true; }
    ~ScopedFlag() { flag_ = previous_; }
    ScopedFlag(const ScopedFlag&) = delete;
    ScopedFlag& operator=(const ScopedFlag&) = delete;

private:
    bool& flag_;
    bool previous_;
};

// Applies the Settings sheet's Layers tab to the project without the lossy
// "replace all layers" of the past: matching layers keep every field the user
// did not change (unknown data, alpha, exact line width), renames go through
// the core rename so entities, groups and overrides follow the layer.
// Rows are matched through originalIndex (the dialog's row -> original layer
// index, -1 for a new row) when available; otherwise by index when the row
// count is unchanged (edits/renames), else by name (no rename inference).
irrigation::core::Status mergeSettingsLayers(irrigation::core::Project& project,
                                             const std::vector<irrigation::core::Layer>& edited,
                                             const std::vector<int>* originalIndex,
                                             const irrigation::core::IGeometryEditor* editor,
                                             std::vector<std::string>& warnings) {
    using irrigation::core::Layer;
    if (edited.empty()) {
        return irrigation::core::Status::success();
    }
    auto mergeFields = [](Layer& target, const Layer& in) {
        target.show = in.show;
        target.print = in.print;
        // The dialog cannot edit alpha (and may report 255): keep the
        // original alpha unless the RGB colour itself changed.
        if (in.color.r != target.color.r || in.color.g != target.color.g ||
            in.color.b != target.color.b) {
            const auto alpha = target.color.a;
            target.color = in.color;
            target.color.a = alpha;
        }
        target.lineType = in.lineType;
        // The dialog returns the exact stored width for untouched rows, so any
        // difference is a real user edit.
        if (std::abs(in.lineWidth - target.lineWidth) > 1e-9) {
            target.lineWidth = in.lineWidth;
        }
    };
    auto findLayer = [&project](const std::string& name) -> Layer* {
        for (auto& l : project.layers) {
            if (l.name == name) return &l;
        }
        return nullptr;
    };
    // Renames every (current name -> wanted name) pair in two phases: each
    // layer first moves to a unique temporary name, then to its target, so
    // swaps (A <-> B) and chains (A -> B, B -> C) work. `names` is updated to
    // the resulting layer names.
    auto renameAll = [&](std::vector<std::string>& names,
                         const std::vector<std::string>& wanted) {
        std::vector<std::string> originalNames = names;
        std::vector<bool> pending(names.size(), false);
        int tempCounter = 0;
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (wanted[i].empty() || wanted[i] == names[i]) {
                continue;
            }
            if (!editor) {
                warnings.push_back("Layer \"" + names[i] + "\" could not be renamed.");
                continue;
            }
            std::string temp;
            do {
                temp = "~rename~" + std::to_string(++tempCounter);
            } while (findLayer(temp) != nullptr);
            if (auto st = editor->renameUserLayer(project, names[i], temp); st.ok()) {
                names[i] = temp;
                pending[i] = true;
            } else {
                warnings.push_back(st.message);
            }
        }
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (!pending[i]) {
                continue;
            }
            if (auto st = editor->renameUserLayer(project, names[i], wanted[i]); st.ok()) {
                names[i] = wanted[i];
                continue;
            } else {
                warnings.push_back(st.message);
            }
            // Target refused (e.g. still in use): restore the original name.
            if (editor->renameUserLayer(project, names[i], originalNames[i]).ok()) {
                names[i] = originalNames[i];
            }
        }
    };

    const std::vector<Layer> original = project.layers;
    if (originalIndex && originalIndex->size() == edited.size()) {
        std::vector<bool> kept(original.size(), false);
        std::vector<std::size_t> newRows;
        std::vector<std::size_t> keptRows;
        for (std::size_t i = 0; i < edited.size(); ++i) {
            const int idx = (*originalIndex)[i];
            if (idx < 0 || static_cast<std::size_t>(idx) >= original.size()) {
                newRows.push_back(i);
                continue;
            }
            kept[static_cast<std::size_t>(idx)] = true;
            keptRows.push_back(i);
        }
        // Pass 1: removed layers first, so their names can be reused by a
        // rename or a new layer in the same OK.
        for (std::size_t k = 0; k < original.size(); ++k) {
            if (kept[k]) {
                continue;
            }
            if (!editor) {
                warnings.push_back("Layer \"" + original[k].name + "\" could not be removed.");
            } else if (auto st = editor->deleteUserLayer(project, original[k].name); !st.ok()) {
                warnings.push_back(st.message);
            }
        }
        // Pass 2: renames and field edits of existing layers.
        std::vector<std::string> names;
        std::vector<std::string> wanted;
        for (const std::size_t i : keptRows) {
            names.push_back(original[static_cast<std::size_t>((*originalIndex)[i])].name);
            wanted.push_back(edited[i].name);
        }
        renameAll(names, wanted);
        for (std::size_t r = 0; r < keptRows.size(); ++r) {
            if (Layer* target = findLayer(names[r])) {
                mergeFields(*target, edited[keptRows[r]]);
            }
        }
        // Pass 3: new layers.
        for (const std::size_t i : newRows) {
            if (!editor) {
                warnings.push_back("Layer \"" + edited[i].name + "\" could not be added.");
                continue;
            }
            Layer fresh = edited[i];
            fresh.isBuiltIn = false;
            if (auto st = editor->addUserLayer(project, fresh); !st.ok()) {
                warnings.push_back(st.message);
            }
        }
        return irrigation::core::Status::success();
    }
    if (edited.size() == original.size()) {
        std::vector<std::string> names;
        std::vector<std::string> wanted;
        for (std::size_t i = 0; i < edited.size(); ++i) {
            names.push_back(original[i].name);
            wanted.push_back(edited[i].name);
        }
        renameAll(names, wanted);
        for (std::size_t i = 0; i < edited.size(); ++i) {
            if (Layer* target = findLayer(names[i])) {
                mergeFields(*target, edited[i]);
            }
        }
        return irrigation::core::Status::success();
    }

    for (const auto& in : edited) {
        if (Layer* target = findLayer(in.name)) {
            mergeFields(*target, in);
        } else if (editor) {
            Layer fresh = in;
            fresh.isBuiltIn = false;
            if (auto st = editor->addUserLayer(project, fresh); !st.ok()) {
                warnings.push_back(st.message);
            }
        }
    }
    for (const auto& orig : original) {
        const bool kept = std::any_of(edited.begin(), edited.end(),
                                      [&](const Layer& l) { return l.name == orig.name; });
        if (kept) {
            continue;
        }
        if (!editor) {
            warnings.push_back("Layer \"" + orig.name + "\" could not be removed.");
        } else if (auto st = editor->deleteUserLayer(project, orig.name); !st.ok()) {
            warnings.push_back(st.message);
        }
    }
    return irrigation::core::Status::success();
}

// Shows warning / error diagnostics of a successful import (skipped rows,
// clamped values ...) so they are not silently lost.
void showImportDiagnostics(QWidget* parent,
                           const QString& title,
                           const std::vector<irrigation::core::Diagnostic>& diagnostics) {
    QStringList lines;
    int hidden = 0;
    for (const auto& d : diagnostics) {
        if (d.severity == irrigation::core::DiagnosticSeverity::Info) {
            continue;
        }
        if (lines.size() >= 15) {
            ++hidden;
            continue;
        }
        lines.push_back(QString::fromUtf8(d.message));
    }
    if (lines.isEmpty()) {
        return;
    }
    if (hidden > 0) {
        lines.push_back(QObject::tr("... and %1 more").arg(hidden));
    }
    QMessageBox::warning(parent, title,
                         QObject::tr("The import completed with warnings:\n\n%1")
                             .arg(lines.join(QLatin1Char('\n'))));
}

constexpr int kMaxRecentFiles = 10;
const QString kRecentFilesKey = QStringLiteral("RecentFiles");
// Must match the group SettingsSheetDialog::loadSavedUiPreferences() reads.
const QString kSettingsSheetUiGroup = QStringLiteral("SettingsSheetUiDefaults");

std::string describeException(const std::exception& e) {
    const char* what = e.what();
    return (what != nullptr && *what != '\0') ? std::string(what) : std::string("unknown error");
}

// Runs a core call that returns Status and converts any escaping C++
// exception into a failed Status (UI -> core entry points must never let an
// exception unwind through Qt).
template <typename Fn>
irrigation::core::Status guardCoreCall(const char* what,
                                       irrigation::core::ErrorCode code,
                                       Fn&& fn) {
    try {
        return fn();
    } catch (const std::bad_alloc&) {
        return irrigation::core::Status::failure(
            irrigation::core::ErrorCode::LimitExceeded,
            std::string("Out of memory while trying to ") + what + ".");
    } catch (const std::exception& e) {
        return irrigation::core::Status::failure(
            code, std::string("Unexpected error while trying to ") + what + ": " +
                      describeException(e));
    } catch (...) {
        return irrigation::core::Status::failure(
            code, std::string("Unexpected error while trying to ") + what + ".");
    }
}

// Decorates the project service so that no C++ exception thrown by core code
// (persistence, geometry, mutators passed in by any widget) can escape into a
// Qt slot / event handler, where it would terminate the application and lose
// the user's work. Exceptions become failed Status values instead; a throwing
// mutator is converted into a failed mutation so the service rolls the
// project back to its pre-mutation snapshot.
class GuardedProjectService final : public irrigation::core::IProjectService {
public:
    explicit GuardedProjectService(std::unique_ptr<irrigation::core::IProjectService> inner)
        : inner_(std::move(inner)) {}

    // Invoked after every successful change of the current project's content
    // (mutation, undo, redo, undelete, unit preset change).
    void setContentChangedObserver(std::function<void()> observer) {
        contentChanged_ = std::move(observer);
    }

    irrigation::core::Status newProject(irrigation::core::UnitPreset preset,
                                        irrigation::core::DesignSize size) override {
        auto st = guard("create a new project", irrigation::core::ErrorCode::InvalidArgument,
                        [&] { return inner_->newProject(preset, size); });
        if (st.ok()) {
            trackedPath_.reset();
        }
        return st;
    }

    irrigation::core::Status openProject(const std::filesystem::path& filePath,
                                         const irrigation::core::LoadOptions& options) override {
        auto st = guard("open the project", irrigation::core::ErrorCode::IoError,
                        [&] { return inner_->openProject(filePath, options); });
        if (st.ok()) {
            trackedPath_ = filePath;
        }
        return st;
    }

    irrigation::core::Status saveProject(const irrigation::core::SaveOptions& options) override {
        return guard("save the project", irrigation::core::ErrorCode::IoError,
                     [&] { return inner_->saveProject(options); });
    }

    irrigation::core::Status saveProjectAs(const std::filesystem::path& filePath,
                                           const irrigation::core::SaveOptions& options) override {
        auto st = guard("save the project", irrigation::core::ErrorCode::IoError,
                        [&] { return inner_->saveProjectAs(filePath, options); });
        if (st.ok()) {
            trackedPath_ = filePath;
        }
        return st;
    }

    irrigation::core::Status setUnitPreset(irrigation::core::UnitPreset preset) override {
        return guardChange("change the unit preset", [&] { return inner_->setUnitPreset(preset); });
    }

    [[nodiscard]] irrigation::core::ValidationReport validateCurrentProject() const override {
        // A validator failure must not look like a clean project: report it.
        auto failed = [](std::string message) {
            irrigation::core::ValidationReport report;
            irrigation::core::Diagnostic d;
            d.severity = irrigation::core::DiagnosticSeverity::Error;
            d.code = irrigation::core::ErrorCode::ValidationFailed;
            d.ruleId = "validation.exception";
            d.message = std::move(message);
            report.diagnostics.push_back(std::move(d));
            return report;
        };
        try {
            return inner_->validateCurrentProject();
        } catch (const std::bad_alloc&) {
            return failed("Out of memory while validating the project; "
                          "the validation results are incomplete.");
        } catch (const std::exception& e) {
            return failed("Unexpected error while validating the project: " +
                          describeException(e) + " The validation results are incomplete.");
        } catch (...) {
            return failed("Unexpected error while validating the project; "
                          "the validation results are incomplete.");
        }
    }

    irrigation::core::Result<irrigation::core::BackupResult> triggerAutoBackup() const override {
        try {
            return inner_->triggerAutoBackup();
        } catch (const std::exception& e) {
            return irrigation::core::Result<irrigation::core::BackupResult>::failure(
                irrigation::core::ErrorCode::IoError,
                "Unexpected error while writing the backup: " + describeException(e));
        } catch (...) {
            return irrigation::core::Result<irrigation::core::BackupResult>::failure(
                irrigation::core::ErrorCode::IoError,
                "Unexpected error while writing the backup.");
        }
    }

    [[nodiscard]] const irrigation::core::Project& currentProject() const override {
        return inner_->currentProject();
    }

    [[nodiscard]] irrigation::core::ProjectSessionState sessionState() const override {
        try {
            lastState_ = inner_->sessionState();
            return lastState_;
        } catch (...) {
            // Best effort (e.g. a file name the narrow code page cannot
            // represent). Report dirty so the user is still asked to save.
            irrigation::core::ProjectSessionState st = lastState_;
            const auto& proj = inner_->currentProject();
            st.filePath = trackedPath_;
            st.displayName = trackedPath_.has_value()
                                 ? fromFileSystemPath(trackedPath_->filename()).toStdString()
                                 : proj.metadata.projectName;
            st.unitPreset = proj.units.preset;
            st.designSize = proj.metadata.designSize;
            st.entityCount = proj.entities.size();
            st.isBackupSession = proj.isBackupSession;
            st.dirty = true;
            return st;
        }
    }

    void markDirty() override { inner_->markDirty(); }

    irrigation::core::Status applyMutation(
        const std::string& label,
        const std::function<irrigation::core::Status(irrigation::core::Project&)>& mutator) override {
        if (!mutator) {
            return inner_->applyMutation(label, mutator);
        }
        auto safeMutator = [&mutator, &label](irrigation::core::Project& p) -> irrigation::core::Status {
            try {
                return mutator(p);
            } catch (const std::bad_alloc&) {
                return irrigation::core::Status::failure(
                    irrigation::core::ErrorCode::LimitExceeded,
                    "Out of memory during \"" + label + "\"; the change was not applied.");
            } catch (const std::exception& e) {
                return irrigation::core::Status::failure(
                    irrigation::core::ErrorCode::ValidationFailed,
                    "Unexpected error during \"" + label + "\": " + describeException(e) +
                        " The change was not applied.");
            } catch (...) {
                return irrigation::core::Status::failure(
                    irrigation::core::ErrorCode::ValidationFailed,
                    "Unexpected error during \"" + label + "\"; the change was not applied.");
            }
        };
        return guardChange("apply the change",
                           [&] { return inner_->applyMutation(label, safeMutator); });
    }

    [[nodiscard]] bool canUndo() const override { return inner_->canUndo(); }
    [[nodiscard]] bool canRedo() const override { return inner_->canRedo(); }
    irrigation::core::Status undo() override {
        return guardChange("undo", [&] { return inner_->undo(); });
    }
    irrigation::core::Status redo() override {
        return guardChange("redo", [&] { return inner_->redo(); });
    }
    irrigation::core::Status undelete() override {
        return guardChange("undelete", [&] { return inner_->undelete(); });
    }
    [[nodiscard]] std::string undoLabel() const override { return inner_->undoLabel(); }
    [[nodiscard]] std::string redoLabel() const override { return inner_->redoLabel(); }

private:
    template <typename Fn>
    static irrigation::core::Status guard(const char* what,
                                          irrigation::core::ErrorCode code,
                                          Fn&& fn) {
        return guardCoreCall(what, code, std::forward<Fn>(fn));
    }

    template <typename Fn>
    irrigation::core::Status guardChange(const char* what, Fn&& fn) {
        auto st = guard(what, irrigation::core::ErrorCode::ValidationFailed, std::forward<Fn>(fn));
        if (st.ok() && contentChanged_) {
            contentChanged_();
        }
        return st;
    }

    std::unique_ptr<irrigation::core::IProjectService> inner_;
    std::function<void()> contentChanged_;
    std::optional<std::filesystem::path> trackedPath_;
    mutable irrigation::core::ProjectSessionState lastState_;
};

// Project content that hydraulic design / fitting-selection results depend
// on. Drawing primitives (labels, dimensions, plot layout), raster images,
// UI settings and manually chosen fittings do not invalidate the results.
struct HydraulicStateSnapshotData {
    std::map<irrigation::core::EntityId, irrigation::core::EntityVariant> entities;
    irrigation::core::CatalogSnapshot catalog;
    irrigation::core::DesignParameters designParameters;
    irrigation::core::UnitSettings units;

    bool operator==(const HydraulicStateSnapshotData& other) const = default;
};

HydraulicStateSnapshotData captureHydraulicState(const irrigation::core::Project& project) {
    HydraulicStateSnapshotData snap;
    snap.catalog = project.catalog;
    snap.designParameters = project.designParameters;
    snap.units = project.units;
    for (const auto& [id, ent] : project.entities) {
        if (std::holds_alternative<irrigation::core::GeometricPrimitiveEntity>(ent) ||
            std::holds_alternative<irrigation::core::RasterImageEntity>(ent)) {
            continue;
        }
        irrigation::core::EntityVariant copy = ent;
        std::visit(
            [](auto& e) {
                if constexpr (requires { e.selectedFittings; }) {
                    e.selectedFittings.clear();
                }
            },
            copy);
        snap.entities.emplace(id, std::move(copy));
    }
    return snap;
}

}  // namespace

struct MainWindow::HydraulicStateSnapshot {
    HydraulicStateSnapshotData data;
};

namespace {

std::vector<irrigation::core::Point2D> collectConnectivityMarkPoints(
    const irrigation::core::Project& project,
    const irrigation::core::HydraulicDesignReport& report) {
    std::vector<irrigation::core::Point2D> points;
    auto addUnique = [&](const irrigation::core::Point2D& pt) {
        for (const auto& existing : points) {
            if (std::abs(existing.x - pt.x) < 1e-9 &&
                std::abs(existing.y - pt.y) < 1e-9) {
                return;
            }
        }
        points.push_back(pt);
    };

    for (const auto id : report.unconnectedOutletIds) {
        if (const auto* ent = project.findEntity(id)) {
            if (const auto* out = std::get_if<irrigation::core::OutletEntity>(ent)) {
                addUnique(out->position);
            }
        }
    }

    for (const auto& diag : report.diagnostics) {
        const bool isConnectivityRule =
            diag.ruleId.rfind("AT-03a", 0) == 0 ||
            diag.ruleId.rfind("AT-03b", 0) == 0;
        if (isConnectivityRule && diag.location.has_value()) {
            addUnique(*diag.location);
        }
    }

    return points;
}

}  // namespace

MainWindow::MainWindow(std::unique_ptr<irrigation::core::IProjectService> service,
                       QWidget* parent)
    : QMainWindow(parent),
      service_(std::make_unique<GuardedProjectService>(
          service ? std::move(service) : irrigation::core::createProjectService())),
      designEngine_(irrigation::core::createHydraulicDesignEngine()),
      reportGenerator_(irrigation::core::createHydraulicReportGenerator()),
      fittingEngine_(irrigation::core::createFittingSelectionEngine()),
      bomEngine_(irrigation::core::createBomCostingEngine()),
      labelingEngine_(irrigation::core::createLabelingEngine()),
      plotLayoutEngine_(irrigation::core::createPlotLayoutEngine()),
      cadImportExportEngine_(irrigation::core::createCadImportExportEngine()),
      maintenanceEngine_(irrigation::core::createProjectMaintenanceEngine()),
      userTools_(UserToolsDialog::loadSavedTools()),
      themeMode_(irrigation::ui::style::currentTheme()) {
    if (plotLayoutEngine_) {
        activePlotTemplate_ = plotLayoutEngine_->createDefaultTemplate(
            irrigation::core::PaperSize::A3,
            irrigation::core::PageOrientation::Landscape);
    }
    static_cast<GuardedProjectService*>(service_.get())
        ->setContentChangedObserver([this]() { onProjectContentChanged(); });
    qRegisterMetaType<irrigation::core::ErrorCode>("irrigation::core::ErrorCode");
    qRegisterMetaType<irrigation::core::EntityId>("irrigation::core::EntityId");
    qRegisterMetaType<irrigation::core::DefaultSnapBehavior>(
        "irrigation::core::DefaultSnapBehavior");
    qRegisterMetaType<irrigation::core::LiveFlowSummary>(
        "irrigation::core::LiveFlowSummary");
    qRegisterMetaType<irrigation::core::ShowFlowSummary>(
        "irrigation::core::ShowFlowSummary");
    qRegisterMetaType<irrigation::core::NodeElevationUpdateSummary>(
        "irrigation::core::NodeElevationUpdateSummary");
    qRegisterMetaType<PlanTool>("irrigation::ui::PlanTool");

    setObjectName(QStringLiteral("mainWindow"));
    resize(1280, 800);

    planViewport_ = new PlanViewportWidget(service_.get(), this);
    setCentralWidget(planViewport_);

    createActions();
    createDocks();
    createMenus();
    createToolBars();
    createStatusBar();

    connect(planViewport_, &PlanViewportWidget::cursorWorldChanged,
            this, &MainWindow::onCursorWorldChanged);
    connect(planViewport_, &PlanViewportWidget::cursorElevationChanged,
            this, &MainWindow::onCursorElevationChanged);
    connect(planViewport_, &PlanViewportWidget::contextCommandRequested,
            this, &MainWindow::handleCanvasContextCommand);
    connect(planViewport_, &PlanViewportWidget::toolChanged,
            this, &MainWindow::onViewportToolChanged);
    connect(planViewport_, &PlanViewportWidget::projectMutated,
            this, &MainWindow::onProjectMutated);
    connect(planViewport_, &PlanViewportWidget::statusMessage,
            this, [this](const QString& msg) {
                statusBar()->showMessage(msg, kDefaultStatusMessageMs);
            });
    connect(planViewport_, &PlanViewportWidget::entityPropertiesRequested,
            this, &MainWindow::onEntityPropertiesRequested);
    connect(planViewport_, &PlanViewportWidget::liveFlowChanged,
            this, &MainWindow::onLiveFlowChanged);
    connect(planViewport_, &PlanViewportWidget::showFlowComputed,
            this, &MainWindow::onShowFlowComputed);
    connect(planViewport_, &PlanViewportWidget::viewChanged,
            this, [this]() {
                if (layerBar_ && planViewport_) {
                    layerBar_->setCurrentViewBounds(planViewport_->currentViewBounds());
                }
            });
    connect(planViewport_, &PlanViewportWidget::selectionChanged,
            this, [this](const std::vector<irrigation::core::EntityId>&) {
                refreshInfoPanelButton();
            });
    connect(planViewport_, &PlanViewportWidget::defaultSnapBehaviorChanged,
            this, [this](irrigation::core::DefaultSnapBehavior) {
                refreshStatusBadges();
            });
    connect(planViewport_, &PlanViewportWidget::wettedRadiiVisibilityChanged,
            this, [this](bool show) {
                if (wettedRadiiAction_) {
                    QSignalBlocker b(wettedRadiiAction_);
                    wettedRadiiAction_->setChecked(show);
                }
            });

    autoBackupTimer_ = new QTimer(this);
    autoBackupTimer_->setSingleShot(false);
    connect(autoBackupTimer_, &QTimer::timeout, this, &MainWindow::onAutoBackupTimeout);

    loadSettingsSheetUiPreferences();
    if (planViewport_) {
        planViewport_->setCrosshairStyle(uiPrefs_.fullCrosshairs, uiPrefs_.cursorColor);
        planViewport_->setShowSnapAperture(uiPrefs_.showSnapAperture);
        planViewport_->setShowSnapPreview(uiPrefs_.showSnapPreview, uiPrefs_.snapPreviewColor);
        planViewport_->setCanvasColors(
            uiPrefs_.backgroundColor, uiPrefs_.rubberbandColor, uiPrefs_.selectionColor);
        planViewport_->setMouseSettings(
            uiPrefs_.zoomFactor, uiPrefs_.multiselect, uiPrefs_.showScrollBars);
        planViewport_->setShowScrollBars(uiPrefs_.showScrollBars);
        planViewport_->setPercentSnapValue(uiPrefs_.percentSnapValue);
        if (uiPrefs_.runningSnapsEnabled) {
            planViewport_->setRunningSnaps(uiPrefs_.runningSnapModes);
        }
    }
    loadToolbarPreferences();
    if (layerBar_) {
        layerBar_->setThemeMode(themeMode_);
        if (planViewport_) {
            layerBar_->setCurrentViewBounds(planViewport_->currentViewBounds());
        }
    }

    adoptProjectUiSettings();
    refreshIcons();
    refreshSessionUi();
    statusBar()->showMessage(QStringLiteral("Ready"));
}

MainWindow::~MainWindow() {
    static_cast<GuardedProjectService*>(service_.get())->setContentChangedObserver({});
    if (autoBackupTimer_) {
        autoBackupTimer_->stop();
    }
    if (planViewport_) {
        planViewport_->setProjectService(nullptr);
    }
    if (birdsEye_) {
        birdsEye_->setViewport(nullptr);
        birdsEye_->setProjectService(nullptr);
    }
    if (layerBar_) {
        layerBar_->setProjectService(nullptr);
    }
}

void MainWindow::createActions() {
    // File actions
    newAction_ = new QAction(tr("&New"), this);
    newAction_->setObjectName(QStringLiteral("actionFileNew"));
    newAction_->setShortcut(QKeySequence::New);
    newAction_->setStatusTip(tr("Create a new irrigation project"));
    connect(newAction_, &QAction::triggered, this, &MainWindow::onNewTriggered);

    openAction_ = new QAction(tr("&Open..."), this);
    openAction_->setObjectName(QStringLiteral("actionFileOpen"));
    openAction_->setShortcut(QKeySequence::Open);
    openAction_->setStatusTip(tr("Open an existing project file"));
    connect(openAction_, &QAction::triggered, this, &MainWindow::onOpenTriggered);

    saveAction_ = new QAction(tr("&Save"), this);
    saveAction_->setObjectName(QStringLiteral("actionFileSave"));
    saveAction_->setShortcut(QKeySequence::Save);
    saveAction_->setStatusTip(tr("Save the current project"));
    connect(saveAction_, &QAction::triggered, this, &MainWindow::onSaveTriggered);

    saveAsAction_ = new QAction(tr("Save &As..."), this);
    saveAsAction_->setObjectName(QStringLiteral("actionFileSaveAs"));
    // Use Ctrl+Alt+S so Ctrl+Shift+S is unambiguously reserved for cycling DefaultSnapBehavior.
    saveAsAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_S));
    saveAsAction_->setStatusTip(tr("Save the current project to a new file"));
    connect(saveAsAction_, &QAction::triggered, this, &MainWindow::onSaveAsTriggered);

    printAction_ = new QAction(tr("&Print..."), this);
    printAction_->setObjectName(QStringLiteral("actionFilePrint"));
    printAction_->setShortcut(QKeySequence::Print);
    printAction_->setStatusTip(tr("Print the current irrigation plan"));
    connect(printAction_, &QAction::triggered, this, &MainWindow::onPrintTriggered);

    reportsPrintSetupAction_ = new QAction(tr("Reports Print Set&up..."), this);
    reportsPrintSetupAction_->setObjectName(QStringLiteral("actionFileReportsPrintSetup"));
    reportsPrintSetupAction_->setStatusTip(tr("Configure paper size and orientation for reports"));
    connect(reportsPrintSetupAction_, &QAction::triggered,
            this, &MainWindow::onReportsPrintSetupTriggered);

    exportPdfAction_ = new QAction(tr("Export P&DF File..."), this);
    exportPdfAction_->setObjectName(QStringLiteral("actionFileExportPdf"));
    exportPdfAction_->setStatusTip(tr("Export the current plan to a PDF file"));
    connect(exportPdfAction_, &QAction::triggered, this, &MainWindow::onExportPdfTriggered);

    exportImageAction_ = new QAction(tr("Export &Image File..."), this);
    exportImageAction_->setObjectName(QStringLiteral("actionFileExportImage"));
    exportImageAction_->setStatusTip(tr("Export the current plan to a raster image file"));
    connect(exportImageAction_, &QAction::triggered, this, &MainWindow::onExportImageTriggered);

    exitAction_ = new QAction(tr("E&xit"), this);
    exitAction_->setObjectName(QStringLiteral("actionFileExit"));
    exitAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));
    exitAction_->setMenuRole(QAction::QuitRole);
    exitAction_->setStatusTip(tr("Exit Dewdrop DripDraft"));
    connect(exitAction_, &QAction::triggered, this, &QWidget::close);

    // Edit actions
    undoAction_ = new QAction(tr("&Undo"), this);
    undoAction_->setObjectName(QStringLiteral("actionEditUndo"));
    undoAction_->setShortcut(QKeySequence::Undo);
    connect(undoAction_, &QAction::triggered, this, &MainWindow::onUndoTriggered);

    redoAction_ = new QAction(tr("&Redo"), this);
    redoAction_->setObjectName(QStringLiteral("actionEditRedo"));
    redoAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Y));
    connect(redoAction_, &QAction::triggered, this, &MainWindow::onRedoTriggered);

    cutAction_ = new QAction(tr("Cu&t"), this);
    cutAction_->setObjectName(QStringLiteral("actionEditCut"));
    cutAction_->setShortcut(QKeySequence::Cut);
    cutAction_->setEnabled(false);

    copyAction_ = new QAction(tr("&Copy"), this);
    copyAction_->setObjectName(QStringLiteral("actionEditCopy"));
    copyAction_->setShortcut(QKeySequence::Copy);
    copyAction_->setEnabled(false);

    pasteAction_ = new QAction(tr("&Paste"), this);
    pasteAction_->setObjectName(QStringLiteral("actionEditPaste"));
    pasteAction_->setShortcut(QKeySequence::Paste);
    pasteAction_->setEnabled(false);

    deleteAction_ = new QAction(tr("&Delete"), this);
    deleteAction_->setObjectName(QStringLiteral("actionEditDelete"));
    deleteAction_->setShortcut(QKeySequence::Delete);
    connect(deleteAction_, &QAction::triggered, this, &MainWindow::onDeleteTriggered);

    undeleteAction_ = new QAction(tr("U&ndelete"), this);
    undeleteAction_->setObjectName(QStringLiteral("actionEditUndelete"));
    connect(undeleteAction_, &QAction::triggered, this, &MainWindow::onUndeleteTriggered);

    selectAllAction_ = new QAction(tr("Select &All"), this);
    selectAllAction_->setObjectName(QStringLiteral("actionEditSelectAll"));
    selectAllAction_->setShortcut(QKeySequence::SelectAll);
    connect(selectAllAction_, &QAction::triggered, this, &MainWindow::onSelectAllTriggered);

    selectConnectedAction_ = new QAction(tr("Select &Connected"), this);
    selectConnectedAction_->setObjectName(QStringLiteral("actionEditSelectConnected"));
    selectConnectedAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    connect(selectConnectedAction_, &QAction::triggered,
            this, &MainWindow::onSelectConnectedTriggered);

    invertSelectionAction_ = new QAction(tr("&Invert Selection"), this);
    invertSelectionAction_->setObjectName(QStringLiteral("actionEditInvertSelection"));
    connect(invertSelectionAction_, &QAction::triggered,
            this, &MainWindow::onInvertSelectionTriggered);

    clearSelectionAction_ = new QAction(tr("&Clear Selection"), this);
    clearSelectionAction_->setObjectName(QStringLiteral("actionEditClearSelection"));
    clearSelectionAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A));
    connect(clearSelectionAction_, &QAction::triggered,
            this, &MainWindow::onClearSelectionTriggered);

    selectionFilterAction_ = new QAction(tr("Selection &Filter..."), this);
    selectionFilterAction_->setObjectName(QStringLiteral("actionEditSelectionFilter"));
    connect(selectionFilterAction_, &QAction::triggered,
            this, &MainWindow::onSelectionFilterTriggered);

    toggleSelectionFilterAction_ = new QAction(tr("Toggle Selection Filter"), this);
    toggleSelectionFilterAction_->setObjectName(QStringLiteral("actionToggleSelectionFilter"));
    toggleSelectionFilterAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F));
    connect(toggleSelectionFilterAction_, &QAction::triggered,
            this, &MainWindow::onToggleSelectionFilterTriggered);
    addAction(toggleSelectionFilterAction_);

    cycleInfoPanelAction_ = new QAction(tr("Cycle Info Panel"), this);
    cycleInfoPanelAction_->setObjectName(QStringLiteral("actionCycleInfoPanel"));
    cycleInfoPanelAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));
    connect(cycleInfoPanelAction_, &QAction::triggered,
            this, &MainWindow::onCycleInfoPanelTriggered);
    addAction(cycleInfoPanelAction_);

    propertiesAction_ = new QAction(tr("&Change"), this);
    propertiesAction_->setObjectName(QStringLiteral("actionEditProperties"));
    connect(propertiesAction_, &QAction::triggered, this, &MainWindow::onPropertiesTriggered);

    bringToFrontAction_ = new QAction(tr("Move To &Front"), this);
    bringToFrontAction_->setObjectName(QStringLiteral("actionEditBringToFront"));
    connect(bringToFrontAction_, &QAction::triggered,
            this, &MainWindow::onBringToFrontTriggered);

    sendToBackAction_ = new QAction(tr("Move To &Back"), this);
    sendToBackAction_->setObjectName(QStringLiteral("actionEditSendToBack"));
    connect(sendToBackAction_, &QAction::triggered, this, &MainWindow::onSendToBackTriggered);

    // View actions
    redrawAction_ = new QAction(tr("&Redraw"), this);
    redrawAction_->setObjectName(QStringLiteral("actionViewRedraw"));
    redrawAction_->setShortcut(QKeySequence(Qt::Key_F5));
    connect(redrawAction_, &QAction::triggered, this, &MainWindow::onRedrawTriggered);

    zoomAllAction_ = new QAction(tr("Zoom &All"), this);
    zoomAllAction_->setObjectName(QStringLiteral("actionViewZoomAll"));
    connect(zoomAllAction_, &QAction::triggered, this, &MainWindow::onZoomAllTriggered);

    zoomInAction_ = new QAction(tr("Zoom &In"), this);
    zoomInAction_->setObjectName(QStringLiteral("actionViewZoomIn"));
    zoomInAction_->setShortcuts({QKeySequence(Qt::Key_PageUp), QKeySequence::ZoomIn});
    connect(zoomInAction_, &QAction::triggered, this, &MainWindow::onZoomInTriggered);

    zoomOutAction_ = new QAction(tr("Zoom &Out"), this);
    zoomOutAction_->setObjectName(QStringLiteral("actionViewZoomOut"));
    zoomOutAction_->setShortcuts({QKeySequence(Qt::Key_PageDown), QKeySequence::ZoomOut});
    connect(zoomOutAction_, &QAction::triggered, this, &MainWindow::onZoomOutTriggered);

    zoomWindowAction_ = new QAction(tr("Zoom &Window"), this);
    zoomWindowAction_->setObjectName(QStringLiteral("actionViewZoomWindow"));
    zoomWindowAction_->setCheckable(true);
    connect(zoomWindowAction_, &QAction::triggered, this, &MainWindow::onZoomWindowTriggered);

    zoomSelectedAction_ = new QAction(tr("Zoom &Selected"), this);
    zoomSelectedAction_->setObjectName(QStringLiteral("actionViewZoomSelected"));
    connect(zoomSelectedAction_, &QAction::triggered,
            this, &MainWindow::onZoomSelectedTriggered);

    zoomPreviousAction_ = new QAction(tr("Zoom &Previous"), this);
    zoomPreviousAction_->setObjectName(QStringLiteral("actionViewZoomPrevious"));
    connect(zoomPreviousAction_, &QAction::triggered,
            this, &MainWindow::onZoomPreviousTriggered);

    panAction_ = new QAction(tr("&Pan"), this);
    panAction_->setObjectName(QStringLiteral("actionViewPan"));
    panAction_->setCheckable(true);
    connect(panAction_, &QAction::triggered, this, &MainWindow::onPanToolTriggered);

    dynamicPanAction_ = new QAction(tr("&Dynamic Pan"), this);
    dynamicPanAction_->setObjectName(QStringLiteral("actionViewDynamicPan"));
    dynamicPanAction_->setCheckable(true);
    connect(dynamicPanAction_, &QAction::triggered, this, &MainWindow::onDynamicPanTriggered);

    gotoCoordsAction_ = new QAction(tr("&Goto Coords..."), this);
    gotoCoordsAction_->setObjectName(QStringLiteral("actionViewGotoCoords"));
    gotoCoordsAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_G));
    connect(gotoCoordsAction_, &QAction::triggered, this, &MainWindow::onGotoCoordsTriggered);

    toolbarsCustomizeAction_ = new QAction(tr("&Toolbars..."), this);
    toolbarsCustomizeAction_->setObjectName(QStringLiteral("actionViewToolbars"));
    connect(toolbarsCustomizeAction_, &QAction::triggered,
            this, &MainWindow::openToolbarCustomizeDialog);

    statusBarToggleAction_ = new QAction(tr("&Status Bar"), this);
    statusBarToggleAction_->setObjectName(QStringLiteral("actionViewStatusBar"));
    statusBarToggleAction_->setCheckable(true);
    statusBarToggleAction_->setChecked(true);
    connect(statusBarToggleAction_, &QAction::toggled,
            this, [this](bool checked) {
                statusBar()->setVisible(checked);
            });

    tileWindowsAction_ = new QAction(tr("&Tile Windows"), this);
    tileWindowsAction_->setObjectName(QStringLiteral("actionViewTileWindows"));
    connect(tileWindowsAction_, &QAction::triggered,
            this, &MainWindow::onTileWindowsTriggered);

    runningSnapsDialogAction_ = new QAction(tr("&Running Snaps..."), this);
    runningSnapsDialogAction_->setObjectName(QStringLiteral("actionViewRunningSnapsDialog"));
    connect(runningSnapsDialogAction_, &QAction::triggered,
            this, &MainWindow::onOpenRunningSnapsDialogTriggered);

    gridToggleAction_ = new QAction(tr("G&rid"), this);
    gridToggleAction_->setObjectName(QStringLiteral("actionViewGrid"));
    gridToggleAction_->setCheckable(true);
    gridToggleAction_->setChecked(planViewport_->isGridEnabled());
    connect(gridToggleAction_, &QAction::toggled, this, &MainWindow::onGridToggled);

    orthoToggleAction_ = new QAction(tr("&Ortho"), this);
    orthoToggleAction_->setObjectName(QStringLiteral("actionViewOrtho"));
    orthoToggleAction_->setCheckable(true);
    orthoToggleAction_->setChecked(planViewport_->isOrthoEnabled());
    connect(orthoToggleAction_, &QAction::toggled, this, &MainWindow::onOrthoToggled);

    circularCursorAction_ = new QAction(tr("&Circular Cursor"), this);
    circularCursorAction_->setObjectName(QStringLiteral("actionViewCircularCursor"));
    circularCursorAction_->setCheckable(true);
    circularCursorAction_->setChecked(false);
    connect(circularCursorAction_, &QAction::toggled,
            this, &MainWindow::onCircularCursorToggled);

    wettedRadiiAction_ = new QAction(tr("&Wetted Radii"), this);
    wettedRadiiAction_->setObjectName(QStringLiteral("actionViewWettedRadii"));
    wettedRadiiAction_->setCheckable(true);
    wettedRadiiAction_->setChecked(planViewport_->showWettedRadii());
    connect(wettedRadiiAction_, &QAction::toggled,
            this, &MainWindow::onWettedRadiiToggled);

    cycleSnapBehaviorAction_ = new QAction(tr("Cycle &Snap Behavior"), this);
    cycleSnapBehaviorAction_->setObjectName(QStringLiteral("actionCycleSnapBehavior"));
    cycleSnapBehaviorAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    connect(cycleSnapBehaviorAction_, &QAction::triggered,
            this, &MainWindow::onCycleSnapBehaviorTriggered);
    addAction(cycleSnapBehaviorAction_);

    hideSelectedLayerAction_ = new QAction(tr("Hide Selected Entity Layer"), this);
    hideSelectedLayerAction_->setObjectName(QStringLiteral("actionHideSelectedLayer"));
    hideSelectedLayerAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_H));
    connect(hideSelectedLayerAction_, &QAction::triggered, this, [this]() {
        if (planViewport_ && service_ && !planViewport_->selectedEntityIds().empty()) {
            const auto id = planViewport_->selectedEntityIds().front();
            if (const auto* ent = service_->currentProject().findEntity(id)) {
                (void)toggleLayerVisibility(
                    QString::fromStdString(irrigation::core::getEntityBase(*ent).layer), false);
            }
        }
    });
    addAction(hideSelectedLayerAction_);

    showHiddenLayerAction_ = new QAction(tr("Show Hidden Layer..."), this);
    showHiddenLayerAction_->setObjectName(QStringLiteral("actionShowHiddenLayer"));
    showHiddenLayerAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L));
    connect(showHiddenLayerAction_, &QAction::triggered, this, [this]() {
        if (!service_) {
            return;
        }
        ShowLayerDialog dlg(service_->currentProject().layers, this);
        if (dlg.exec() == QDialog::Accepted) {
            for (const QString& name : dlg.selectedLayerNames()) {
                (void)toggleLayerVisibility(name, true);
            }
        }
    });
    addAction(showHiddenLayerAction_);

    // Draw / interactive tool actions
    toolActionGroup_ = new QActionGroup(this);
    toolActionGroup_->setExclusive(true);

    auto makeToolAction = [&](const QString& text, const QString& objName, PlanTool tool) {
        auto* act = new QAction(text, this);
        act->setObjectName(objName);
        act->setCheckable(true);
        act->setData(static_cast<int>(tool));
        toolActionGroup_->addAction(act);
        connect(act, &QAction::triggered, this, &MainWindow::onDrawToolTriggered);
        return act;
    };

    selectToolAction_ = makeToolAction(
        tr("&Select Object"), QStringLiteral("actionDrawSelect"), PlanTool::Select);
    selectWindowAction_ = makeToolAction(
        tr("&Window"), QStringLiteral("actionSelectWindow"), PlanTool::SelectWindow);
    selectCrossingAction_ = makeToolAction(
        tr("&Crossing"), QStringLiteral("actionSelectCrossing"), PlanTool::SelectCrossing);
    selectLassoAction_ = makeToolAction(
        tr("&Lasso"), QStringLiteral("actionSelectLasso"), PlanTool::SelectLasso);
    drawPointAction_ = makeToolAction(
        tr("&Point"), QStringLiteral("actionDrawPoint"), PlanTool::Point);
    drawLineAction_ = makeToolAction(
        tr("&Single"), QStringLiteral("actionDrawLine"), PlanTool::SingleLine);
    drawContinuousLineAction_ = makeToolAction(
        tr("&Continuous"), QStringLiteral("actionDrawContinuousLine"), PlanTool::ContinuousLine);
    drawPolylineAction_ = makeToolAction(
        tr("P&olyline"), QStringLiteral("actionDrawPolyline"), PlanTool::Polyline);
    drawRectangleAction_ = makeToolAction(
        tr("&2 Point"), QStringLiteral("actionDrawRectangle"), PlanTool::Rectangle2Point);
    drawRectangle3PointAction_ = makeToolAction(
        tr("&3 Point"), QStringLiteral("actionDrawRectangle3Point"), PlanTool::Rectangle3Point);
    drawPolygonIrregularAction_ = makeToolAction(
        tr("&Irregular"), QStringLiteral("actionDrawPolygonIrregular"), PlanTool::PolygonIrregular);
    drawCircle3PointAction_ = makeToolAction(
        tr("&3 Point"), QStringLiteral("actionDrawCircle3Point"), PlanTool::Circle3Point);
    drawCircleDiameterAction_ = makeToolAction(
        tr("&Diameter"), QStringLiteral("actionDrawCircleDiameter"), PlanTool::CircleDiameter);
    drawCircleAction_ = makeToolAction(
        tr("&Center Radius"), QStringLiteral("actionDrawCircle"), PlanTool::Circle);
    drawEllipseAction_ = makeToolAction(
        tr("&Ellipse"), QStringLiteral("actionDrawEllipse"), PlanTool::Ellipse);
    drawBezierSingleAction_ = makeToolAction(
        tr("&Single Bezier"), QStringLiteral("actionDrawBezierSingle"), PlanTool::BezierSingle);
    drawBezierContinuousAction_ = makeToolAction(
        tr("&Continuous Bezier"), QStringLiteral("actionDrawBezierContinuous"), PlanTool::BezierContinuous);
    drawSplineAction_ = makeToolAction(
        tr("S&pline"), QStringLiteral("actionDrawSpline"), PlanTool::Spline);
    drawArcStartMidEndAction_ = makeToolAction(
        tr("&Start Mid End"), QStringLiteral("actionDrawArcStartMidEnd"), PlanTool::ArcStartMidEnd);
    drawArcAction_ = makeToolAction(
        tr("&Center Start End"), QStringLiteral("actionDrawArc"), PlanTool::ArcCenterStartEnd);
    drawArcEllipticalAction_ = makeToolAction(
        tr("&Elliptical"), QStringLiteral("actionDrawArcElliptical"), PlanTool::ArcElliptical);
    drawTextAction_ = makeToolAction(
        tr("&Text..."), QStringLiteral("actionDrawText"), PlanTool::Text);

    // MENUS_AND_COMMANDS 2.4 #12: dimension actions auto-open their settings dialog as Step 1.
    auto makeDimAction = [&](const QString& text, const QString& objName, PlanTool tool, bool leaderDatum) {
        auto* act = new QAction(text, this);
        act->setObjectName(objName);
        act->setCheckable(true);
        act->setData(static_cast<int>(tool));
        toolActionGroup_->addAction(act);
        connect(act, &QAction::triggered, this, [this, tool, leaderDatum]() {
            bool accepted = false;
            if (leaderDatum) {
                LeaderDatumSettingsDialog dlg(this);
                accepted = (dlg.exec() == QDialog::Accepted);
            } else {
                QStringList layers;
                if (service_) {
                    for (const auto& l : service_->currentProject().layers) {
                        layers.push_back(QString::fromStdString(l.name));
                    }
                }
                DimensionSettingsDialog dlg(
                    layers.isEmpty() ? QStringList{QStringLiteral("DRAWING")} : layers, this);
                accepted = (dlg.exec() == QDialog::Accepted);
            }
            if (planViewport_) {
                planViewport_->setActiveTool(accepted ? tool : PlanTool::Select);
            }
            if (!accepted && selectToolAction_) {
                selectToolAction_->setChecked(true);
            }
        });
        return act;
    };

    dimLinearAction_ = makeDimAction(
        tr("&Linear"), QStringLiteral("actionDimLinear"), PlanTool::DimensionLinear, false);
    dimAngularAction_ = makeDimAction(
        tr("&Angular"), QStringLiteral("actionDimAngular"), PlanTool::DimensionAngular, false);
    dimRadialAction_ = makeDimAction(
        tr("&Radial"), QStringLiteral("actionDimRadial"), PlanTool::DimensionRadial, false);
    dimDiameterAction_ = makeDimAction(
        tr("Dia&meter"), QStringLiteral("actionDimDiameter"), PlanTool::DimensionDiameter, false);
    dimOrdinateAction_ = makeDimAction(
        tr("&Ordinate"), QStringLiteral("actionDimOrdinate"), PlanTool::DimensionOrdinate, false);
    dimLeaderAction_ = makeDimAction(
        tr("Lea&der"), QStringLiteral("actionDimLeader"), PlanTool::DimensionLeader, true);
    dimDatumAction_ = makeDimAction(
        tr("Da&tum"), QStringLiteral("actionDimDatum"), PlanTool::DimensionDatum, true);

    drawDoubleLineAction_ = new QAction(tr("&Double"), this);
    drawDoubleLineAction_->setObjectName(QStringLiteral("actionDrawDoubleLine"));
    drawDoubleLineAction_->setCheckable(true);
    drawDoubleLineAction_->setData(static_cast<int>(PlanTool::DoubleLine));
    toolActionGroup_->addAction(drawDoubleLineAction_);
    connect(drawDoubleLineAction_, &QAction::triggered, this, &MainWindow::onDoubleLineTriggered);

    drawPolygonCenterAction_ = new QAction(tr("&Center"), this);
    drawPolygonCenterAction_->setObjectName(QStringLiteral("actionDrawPolygonCenter"));
    drawPolygonCenterAction_->setCheckable(true);
    drawPolygonCenterAction_->setData(static_cast<int>(PlanTool::PolygonCenter));
    toolActionGroup_->addAction(drawPolygonCenterAction_);
    connect(drawPolygonCenterAction_, &QAction::triggered, this, &MainWindow::onPolygonCenterTriggered);

    drawPolygonSideAction_ = new QAction(tr("&Side"), this);
    drawPolygonSideAction_->setObjectName(QStringLiteral("actionDrawPolygonSide"));
    drawPolygonSideAction_->setCheckable(true);
    drawPolygonSideAction_->setData(static_cast<int>(PlanTool::PolygonSide));
    toolActionGroup_->addAction(drawPolygonSideAction_);
    connect(drawPolygonSideAction_, &QAction::triggered, this, &MainWindow::onPolygonSideTriggered);

    drawHatchSelectionAction_ = new QAction(tr("&Selection"), this);
    drawHatchSelectionAction_->setObjectName(QStringLiteral("actionDrawHatchSelection"));
    connect(drawHatchSelectionAction_, &QAction::triggered, this, &MainWindow::onHatchSelectionTriggered);

    drawHatchBoundaryAction_ = new QAction(tr("&Boundary"), this);
    drawHatchBoundaryAction_->setObjectName(QStringLiteral("actionDrawHatchBoundary"));
    drawHatchBoundaryAction_->setCheckable(true);
    drawHatchBoundaryAction_->setData(static_cast<int>(PlanTool::HatchBoundary));
    toolActionGroup_->addAction(drawHatchBoundaryAction_);
    connect(drawHatchBoundaryAction_, &QAction::triggered, this, &MainWindow::onHatchBoundaryTriggered);

    drawHatchSeedAction_ = new QAction(tr("S&eed"), this);
    drawHatchSeedAction_->setObjectName(QStringLiteral("actionDrawHatchSeed"));
    drawHatchSeedAction_->setCheckable(true);
    drawHatchSeedAction_->setData(static_cast<int>(PlanTool::HatchSeed));
    toolActionGroup_->addAction(drawHatchSeedAction_);
    connect(drawHatchSeedAction_, &QAction::triggered, this, &MainWindow::onHatchSeedTriggered);

    drawFillSelectionAction_ = new QAction(tr("&Selection"), this);
    drawFillSelectionAction_->setObjectName(QStringLiteral("actionDrawFillSelection"));
    connect(drawFillSelectionAction_, &QAction::triggered, this, &MainWindow::onFillSelectionTriggered);

    drawFillBoundaryAction_ = new QAction(tr("&Boundary"), this);
    drawFillBoundaryAction_->setObjectName(QStringLiteral("actionDrawFillBoundary"));
    drawFillBoundaryAction_->setCheckable(true);
    drawFillBoundaryAction_->setData(static_cast<int>(PlanTool::FillBoundary));
    toolActionGroup_->addAction(drawFillBoundaryAction_);
    connect(drawFillBoundaryAction_, &QAction::triggered, this, &MainWindow::onFillBoundaryTriggered);

    drawFillSeedAction_ = new QAction(tr("S&eed"), this);
    drawFillSeedAction_->setObjectName(QStringLiteral("actionDrawFillSeed"));
    drawFillSeedAction_->setCheckable(true);
    drawFillSeedAction_->setData(static_cast<int>(PlanTool::FillSeed));
    toolActionGroup_->addAction(drawFillSeedAction_);
    connect(drawFillSeedAction_, &QAction::triggered, this, &MainWindow::onFillSeedTriggered);

    dimSettingsAction_ = new QAction(tr("Dimension &Settings..."), this);
    dimSettingsAction_->setObjectName(QStringLiteral("actionDimSettings"));
    connect(dimSettingsAction_, &QAction::triggered, this, &MainWindow::onDimensionSettingsTriggered);

    leaderDatumSettingsAction_ = new QAction(tr("Leader / Datum S&ettings..."), this);
    leaderDatumSettingsAction_->setObjectName(QStringLiteral("actionDimLeaderDatumSettings"));
    connect(leaderDatumSettingsAction_, &QAction::triggered, this, &MainWindow::onLeaderDatumSettingsTriggered);

    drawSymbolAction_ = new QAction(tr("&Symbol..."), this);
    drawSymbolAction_->setObjectName(QStringLiteral("actionDrawSymbol"));
    drawSymbolAction_->setCheckable(true);
    drawSymbolAction_->setData(static_cast<int>(PlanTool::PlaceSymbol));
    toolActionGroup_->addAction(drawSymbolAction_);
    connect(drawSymbolAction_, &QAction::triggered, this, &MainWindow::onSymbolToolTriggered);

    createWettedRadiiAction_ = new QAction(tr("Create &Wetted Radii"), this);
    createWettedRadiiAction_->setObjectName(QStringLiteral("actionToolsCreateWettedRadii"));
    connect(createWettedRadiiAction_, &QAction::triggered, this, &MainWindow::onCreateWettedRadiiTriggered);

    createSymbolAction_ = new QAction(tr("Create Sym&bol..."), this);
    createSymbolAction_->setObjectName(QStringLiteral("actionToolsCreateSymbol"));
    connect(createSymbolAction_, &QAction::triggered, this, &MainWindow::onCreateSymbolTriggered);

    plotTemplateEditAction_ = new QAction(tr("&Edit Template..."), this);
    plotTemplateEditAction_->setObjectName(QStringLiteral("actionPlotTemplateEdit"));
    connect(plotTemplateEditAction_, &QAction::triggered, this, &MainWindow::onEditPlotTemplateFileTriggered);

    plotTemplateMakeActiveAreaAction_ = new QAction(tr("Make &Active Area"), this);
    plotTemplateMakeActiveAreaAction_->setObjectName(QStringLiteral("actionPlotTemplateMakeActiveArea"));
    connect(plotTemplateMakeActiveAreaAction_, &QAction::triggered, this, &MainWindow::onMakeActiveAreaTriggered);

    plotTemplateMakeLegendAction_ = new QAction(tr("Make &Legend..."), this);
    plotTemplateMakeLegendAction_->setObjectName(QStringLiteral("actionPlotTemplateMakeLegend"));
    connect(plotTemplateMakeLegendAction_, &QAction::triggered, this, &MainWindow::onMakeLegendTriggered);

    plotTemplateMoveFillsToBackAction_ = new QAction(tr("&Move Fills to Back"), this);
    plotTemplateMoveFillsToBackAction_->setObjectName(QStringLiteral("actionPlotTemplateMoveFillsToBack"));
    connect(plotTemplateMoveFillsToBackAction_, &QAction::triggered, this, &MainWindow::onMoveFillsToBackTriggered);

    plotTemplateSaveAction_ = new QAction(tr("&Save Template..."), this);
    plotTemplateSaveAction_->setObjectName(QStringLiteral("actionPlotTemplateSave"));
    connect(plotTemplateSaveAction_, &QAction::triggered, this, &MainWindow::onSavePlotTemplateFileTriggered);

    helpTopicsAction_ = new QAction(tr("&Help Topics"), this);
    helpTopicsAction_->setObjectName(QStringLiteral("actionHelpTopics"));
    helpTopicsAction_->setShortcut(QKeySequence(Qt::Key_F1));
    connect(helpTopicsAction_, &QAction::triggered, this, &MainWindow::onHelpTopicsTriggered);

    supportHelpAction_ = new QAction(tr("Support / Documentation"), this);
    supportHelpAction_->setObjectName(QStringLiteral("actionHelpSupport"));
    supportHelpAction_->setToolTip(tr("Support / Documentation Help"));
    connect(supportHelpAction_, &QAction::triggered, this, &MainWindow::onHelpTopicsTriggered);

    webPortalAction_ = new QAction(tr("Online Documentation Portal"), this);
    webPortalAction_->setObjectName(QStringLiteral("actionHelpWebPortal"));
    webPortalAction_->setToolTip(tr("Documentation Portal (offline help viewer)"));
    connect(webPortalAction_, &QAction::triggered, this, &MainWindow::onHelpTopicsTriggered);

    toolActionGroup_->addAction(zoomWindowAction_);
    toolActionGroup_->addAction(panAction_);
    toolActionGroup_->addAction(dynamicPanAction_);

    // Hydraulic & Electrical placement tool actions
    auto makeHydToolAction = [&](const QString& text, const QString& objName, PlanTool tool) {
        auto* act = new QAction(text, this);
        act->setObjectName(objName);
        act->setCheckable(true);
        act->setData(static_cast<int>(tool));
        toolActionGroup_->addAction(act);
        connect(act, &QAction::triggered, this, &MainWindow::onHydraulicToolTriggered);
        return act;
    };

    placeWaterSupplyAction_ = makeHydToolAction(
        tr("&Water Supply"), QStringLiteral("actionHydraulicWaterSupply"),
        PlanTool::PlaceWaterSupply);
    placePipeAction_ = makeHydToolAction(
        tr("&Pipe"), QStringLiteral("actionHydraulicPipe"),
        PlanTool::PlacePipe);
    placeControlValveAction_ = makeHydToolAction(
        tr("&Control Valve"), QStringLiteral("actionHydraulicControlValve"),
        PlanTool::PlaceControlValve);
    placeOutletAction_ = makeHydToolAction(
        tr("&Outlet"), QStringLiteral("actionHydraulicOutlet"),
        PlanTool::PlaceOutlet);
    placePumpAction_ = makeHydToolAction(
        tr("P&ump"), QStringLiteral("actionHydraulicPump"),
        PlanTool::PlacePump);
    placeMiscHydraulicAction_ = makeHydToolAction(
        tr("&Misc. Hydraulic"), QStringLiteral("actionHydraulicMiscHydraulic"),
        PlanTool::PlaceMiscHydraulic);
    placeHydraulicJunctionAction_ = makeHydToolAction(
        tr("Hydraulic &Junction"), QStringLiteral("actionHydraulicJunction"),
        PlanTool::PlaceHydraulicJunction);

    spraylineAction_ = new QAction(tr("&Sprayline..."), this);
    spraylineAction_->setObjectName(QStringLiteral("actionHydraulicSprayline"));
    connect(spraylineAction_, &QAction::triggered,
            this, &MainWindow::onSpraylineTriggered);

    autoheadAction_ = new QAction(tr("&Autohead..."), this);
    autoheadAction_->setObjectName(QStringLiteral("actionHydraulicAutohead"));
    connect(autoheadAction_, &QAction::triggered,
            this, &MainWindow::onAutoheadTriggered);

    placeWireAction_ = makeHydToolAction(
        tr("&Wire"), QStringLiteral("actionElectricalWire"),
        PlanTool::PlaceWire);
    placeControllerAction_ = makeHydToolAction(
        tr("&Controller"), QStringLiteral("actionElectricalController"),
        PlanTool::PlaceController);
    placeLightAction_ = makeHydToolAction(
        tr("&Light"), QStringLiteral("actionElectricalLight"),
        PlanTool::PlaceLight);
    placeMiscElectricalAction_ = makeHydToolAction(
        tr("&Misc. Electrical"), QStringLiteral("actionElectricalMiscElectrical"),
        PlanTool::PlaceMiscElectrical);
    placeElectricalJunctionAction_ = makeHydToolAction(
        tr("Electrical &Junction"), QStringLiteral("actionElectricalJunction"),
        PlanTool::PlaceElectricalJunction);

    // Terrain elevations & irrigation areas (M5)
    drawContourAction_ = new QAction(tr("C&ontour..."), this);
    drawContourAction_->setObjectName(QStringLiteral("actionDrawContour"));
    drawContourAction_->setCheckable(true);
    drawContourAction_->setData(static_cast<int>(PlanTool::DrawContour));
    toolActionGroup_->addAction(drawContourAction_);
    connect(drawContourAction_, &QAction::triggered,
            this, &MainWindow::onContourToolTriggered);

    drawSpotHeightAction_ = new QAction(tr("Spot &Height..."), this);
    drawSpotHeightAction_->setObjectName(QStringLiteral("actionDrawSpotHeight"));
    drawSpotHeightAction_->setCheckable(true);
    drawSpotHeightAction_->setData(static_cast<int>(PlanTool::DrawSpotHeight));
    toolActionGroup_->addAction(drawSpotHeightAction_);
    connect(drawSpotHeightAction_, &QAction::triggered,
            this, &MainWindow::onSpotHeightToolTriggered);

    drawIrrigationAreaAction_ = new QAction(tr("&Area..."), this);
    drawIrrigationAreaAction_->setObjectName(QStringLiteral("actionHydraulicArea"));
    drawIrrigationAreaAction_->setCheckable(true);
    drawIrrigationAreaAction_->setData(static_cast<int>(PlanTool::DrawIrrigationArea));
    toolActionGroup_->addAction(drawIrrigationAreaAction_);
    connect(drawIrrigationAreaAction_, &QAction::triggered,
            this, &MainWindow::onIrrigationAreaToolTriggered);

    showFlowAction_ = new QAction(tr("Show &Flow"), this);
    showFlowAction_->setObjectName(QStringLiteral("actionReportsShowFlow"));
    showFlowAction_->setCheckable(true);
    showFlowAction_->setData(static_cast<int>(PlanTool::ShowFlowLasso));
    toolActionGroup_->addAction(showFlowAction_);
    connect(showFlowAction_, &QAction::triggered,
            this, &MainWindow::onShowFlowTriggered);

    convertElevationsAction_ = new QAction(tr("Convert to &Elevations..."), this);
    convertElevationsAction_->setObjectName(QStringLiteral("actionToolsConvertElevations"));
    connect(convertElevationsAction_, &QAction::triggered,
            this, &MainWindow::onConvertToElevationsTriggered);

    selectToolAction_->setChecked(true);

    // Settings / Tools / Reports / Help actions
    layerManagerAction_ = new QAction(tr("&Layer Manager..."), this);
    layerManagerAction_->setObjectName(QStringLiteral("actionSettingsLayerManager"));
    connect(layerManagerAction_, &QAction::triggered,
            this, &MainWindow::onOpenLayerManagerTriggered);

    designDetailsAction_ = new QAction(tr("Project &Details..."), this);
    designDetailsAction_->setObjectName(QStringLiteral("actionSettingsProjectDetails"));
    connect(designDetailsAction_, &QAction::triggered,
            this, &MainWindow::onDesignDetailsTriggered);

    unitSettingsAction_ = new QAction(tr("&Units && Precision..."), this);
    unitSettingsAction_->setObjectName(QStringLiteral("actionSettingsUnits"));
    connect(unitSettingsAction_, &QAction::triggered,
            this, &MainWindow::onUnitSettingsTriggered);

    workspaceSettingsAction_ = new QAction(tr("&Workspace, Grid && Snaps..."), this);
    workspaceSettingsAction_->setObjectName(QStringLiteral("actionSettingsWorkspace"));
    connect(workspaceSettingsAction_, &QAction::triggered,
            this, &MainWindow::onWorkspaceSettingsTriggered);

    autoBackupSettingsAction_ = new QAction(tr("Auto-&Backup..."), this);
    autoBackupSettingsAction_->setObjectName(QStringLiteral("actionSettingsAutoBackup"));
    connect(autoBackupSettingsAction_, &QAction::triggered,
            this, &MainWindow::onAutoBackupSettingsTriggered);

    miscSettingsAction_ = new QAction(tr("&Miscellaneous..."), this);
    miscSettingsAction_->setObjectName(QStringLiteral("actionSettingsMiscellaneous"));
    connect(miscSettingsAction_, &QAction::triggered,
            this, &MainWindow::onMiscSettingsTriggered);

    connectOutletsAction_ = new QAction(tr("Connect &Outlets..."), this);
    connectOutletsAction_->setObjectName(QStringLiteral("actionToolsConnectOutlets"));
    connect(connectOutletsAction_, &QAction::triggered,
            this, &MainWindow::onConnectOutletsTriggered);

    convertToWaterSupplyAction_ = new QAction(tr("Convert to &Water Supply"), this);
    convertToWaterSupplyAction_->setObjectName(QStringLiteral("actionToolsConvertToWaterSupply"));
    connect(convertToWaterSupplyAction_, &QAction::triggered,
            this, &MainWindow::onConvertToWaterSupplyTriggered);

    objectInfoAction_ = new QAction(tr("&Object Info..."), this);
    objectInfoAction_->setObjectName(QStringLiteral("actionReportsObjectInfo"));
    objectInfoAction_->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Return));
    connect(objectInfoAction_, &QAction::triggered,
            this, &MainWindow::onObjectInfoTriggered);

    // Design & Reports actions (M7)
    runDesignAction_ = new QAction(tr("&Design..."), this);
    runDesignAction_->setObjectName(QStringLiteral("actionDesignRun"));
    runDesignAction_->setStatusTip(tr("Run hydraulic verification, pipe sizing, and analysis"));
    connect(runDesignAction_, &QAction::triggered,
            this, &MainWindow::onRunDesignTriggered);

    designParamsAction_ = new QAction(tr("Design &Parameters..."), this);
    designParamsAction_->setObjectName(QStringLiteral("actionDesignParameters"));
    designParamsAction_->setStatusTip(tr("Configure hydraulic, economic, and analysis parameters"));
    connect(designParamsAction_, &QAction::triggered,
            this, &MainWindow::onDesignParametersTriggered);

    clearConnectivityMarksAction_ = new QAction(tr("&Clear Connectivity Marks"), this);
    clearConnectivityMarksAction_->setObjectName(
        QStringLiteral("actionDesignClearConnectivityMarks"));
    clearConnectivityMarksAction_->setStatusTip(
        tr("Remove unconnected-entity markers from the plan viewport"));
    connect(clearConnectivityMarksAction_, &QAction::triggered,
            this, &MainWindow::onClearConnectivityMarksTriggered);

    fittingSelectionAction_ =
        new QAction(tr("Computer Selection of &Fittings"), this);
    fittingSelectionAction_->setObjectName(
        QStringLiteral("actionDesignFittingSelection"));
    fittingSelectionAction_->setStatusTip(
        tr("Automatically select minimum-cost catalog fittings for all junctions"));
    connect(fittingSelectionAction_, &QAction::triggered,
            this, &MainWindow::onRunFittingSelectionTriggered);

    pipeFittingTableAction_ =
        new QAction(tr("Pipe Fitting &Matching Table..."), this);
    pipeFittingTableAction_->setObjectName(
        QStringLiteral("actionDesignPipeFittingTable"));
    pipeFittingTableAction_->setStatusTip(
        tr("Edit pipe-to-fitting matching rules, deflection angles, and BOM takeoff settings"));
    connect(pipeFittingTableAction_, &QAction::triggered,
            this, &MainWindow::onPipeFittingTableTriggered);

    showFittingsAction_ = new QAction(tr("Show &Fittings..."), this);
    showFittingsAction_->setObjectName(QStringLiteral("actionDesignShowFittings"));
    showFittingsAction_->setStatusTip(
        tr("Inspect or manually override fittings on the selected hydraulic entity"));
    connect(showFittingsAction_, &QAction::triggered,
            this, &MainWindow::onShowFittingsTriggered);

    batchChangeFittingsAction_ = new QAction(tr("&Batch Change Fittings..."), this);
    batchChangeFittingsAction_->setObjectName(
        QStringLiteral("actionDesignBatchChangeFittings"));
    batchChangeFittingsAction_->setStatusTip(
        tr("Apply batch fitting overrides by filter"));
    connect(batchChangeFittingsAction_, &QAction::triggered,
            this, &MainWindow::onBatchChangeFittingsTriggered);

    auto makeReportAction = [&](const QString& text,
                                const QString& objName,
                                irrigation::core::HydraulicReportKind kind) {
        auto* act = new QAction(text, this);
        act->setObjectName(objName);
        act->setData(static_cast<int>(kind));
        connect(act, &QAction::triggered, this, &MainWindow::onReportActionTriggered);
        return act;
    };

    reportDesignSummaryAction_ = makeReportAction(
        tr("Design &Summary..."),
        QStringLiteral("actionReportDesignSummary"),
        irrigation::core::HydraulicReportKind::DesignSummary);
    reportSystemDutyAction_ = makeReportAction(
        tr("System &Duty Report..."),
        QStringLiteral("actionReportSystemDuty"),
        irrigation::core::HydraulicReportKind::SystemDuty);
    reportZoneFlowAction_ = makeReportAction(
        tr("&Zone Flow Report..."),
        QStringLiteral("actionReportZoneFlow"),
        irrigation::core::HydraulicReportKind::ZoneFlow);
    reportWaterRequirementsAction_ = makeReportAction(
        tr("&Water Requirements..."),
        QStringLiteral("actionReportWaterRequirements"),
        irrigation::core::HydraulicReportKind::WaterRequirements);

    auto makeBomReportAction = [&](const QString& text,
                                   const QString& objName,
                                   irrigation::core::BomReportKind kind) {
        auto* act = new QAction(text, this);
        act->setObjectName(objName);
        act->setData(static_cast<int>(kind));
        connect(act, &QAction::triggered, this, &MainWindow::onBomReportActionTriggered);
        return act;
    };

    reportBomAction_ = makeBomReportAction(
        tr("&BOM..."),
        QStringLiteral("actionReportBom"),
        irrigation::core::BomReportKind::Bom);
    reportZoneMainlineBomAction_ = makeBomReportAction(
        tr("Zone / &Mainline BOM..."),
        QStringLiteral("actionReportZoneMainlineBom"),
        irrigation::core::BomReportKind::ZoneMainlineBom);
    reportBomBySupplierAction_ = makeBomReportAction(
        tr("BOM by &Supplier..."),
        QStringLiteral("actionReportBomBySupplier"),
        irrigation::core::BomReportKind::BomBySupplier);
    reportJunctionBomAction_ = makeBomReportAction(
        tr("&Junction BOM..."),
        QStringLiteral("actionReportJunctionBom"),
        irrigation::core::BomReportKind::JunctionBom);
    reportBomWithCostsAction_ = makeBomReportAction(
        tr("BOM with &Costs..."),
        QStringLiteral("actionReportBomWithCosts"),
        irrigation::core::BomReportKind::BomWithCosts);

    supplierMultipliersAction_ = new QAction(tr("Supplier Code &Multipliers..."), this);
    supplierMultipliersAction_->setObjectName(
        QStringLiteral("actionReportsSupplierMultipliers"));
    supplierMultipliersAction_->setStatusTip(
        tr("Edit supplier multiplier pricing rules (up to 260 codes)"));
    connect(supplierMultipliersAction_, &QAction::triggered,
            this, &MainWindow::onSupplierMultipliersTriggered);

    costingReportOptionsAction_ = new QAction(tr("Costing Report &Options..."), this);
    costingReportOptionsAction_->setObjectName(
        QStringLiteral("actionReportsCostingOptions"));
    costingReportOptionsAction_->setStatusTip(
        tr("Configure component group inclusions and Usage X assembly expansion"));
    connect(costingReportOptionsAction_, &QAction::triggered,
            this, &MainWindow::onCostingReportOptionsTriggered);

    viewErrorsAction_ = new QAction(tr("View &Errors..."), this);
    viewErrorsAction_->setObjectName(QStringLiteral("actionReportsViewErrors"));
    viewErrorsAction_->setStatusTip(tr("View diagnostics from the latest design run"));
    connect(viewErrorsAction_, &QAction::triggered,
            this, &MainWindow::onViewErrorsTriggered);

    pressureLimitsAllAction_ = new QAction(tr("&All Valves"), this);
    pressureLimitsAllAction_->setObjectName(
        QStringLiteral("actionReportsPressureLimitsAll"));
    connect(pressureLimitsAllAction_, &QAction::triggered,
            this, &MainWindow::onShowPressureLimitsAllTriggered);

    pressureLimitsSelectedAction_ = new QAction(tr("&Selected Valves"), this);
    pressureLimitsSelectedAction_->setObjectName(
        QStringLiteral("actionReportsPressureLimitsSelected"));
    connect(pressureLimitsSelectedAction_, &QAction::triggered,
            this, &MainWindow::onShowPressureLimitsSelectedTriggered);

    pressureLimitsClearAction_ = new QAction(tr("&Clear Markers"), this);
    pressureLimitsClearAction_->setObjectName(
        QStringLiteral("actionReportsPressureLimitsClear"));
    connect(pressureLimitsClearAction_, &QAction::triggered,
            this, &MainWindow::onClearPressureLimitsTriggered);

    reportSettingsAction_ = new QAction(tr("Report &Settings..."), this);
    reportSettingsAction_->setObjectName(QStringLiteral("actionReportsSettings"));
    connect(reportSettingsAction_, &QAction::triggered,
            this, &MainWindow::onReportSettingsTriggered);

    unitPresetGroup_ = new QActionGroup(this);
    unitPresetGroup_->setExclusive(true);

    unitMetricAction_ = new QAction(tr("&Metric Preset"), this);
    unitMetricAction_->setObjectName(QStringLiteral("actionUnitsMetric"));
    unitMetricAction_->setCheckable(true);
    unitPresetGroup_->addAction(unitMetricAction_);
    connect(unitMetricAction_, &QAction::triggered,
            this, &MainWindow::onUnitPresetTriggered);

    unitUsAction_ = new QAction(tr("&US Preset"), this);
    unitUsAction_->setObjectName(QStringLiteral("actionUnitsUs"));
    unitUsAction_->setCheckable(true);
    unitPresetGroup_->addAction(unitUsAction_);
    connect(unitUsAction_, &QAction::triggered,
            this, &MainWindow::onUnitPresetTriggered);

    themeGroup_ = new QActionGroup(this);
    themeGroup_->setExclusive(true);

    themeLightAction_ = new QAction(tr("&Light"), this);
    themeLightAction_->setObjectName(QStringLiteral("actionThemeLight"));
    themeLightAction_->setCheckable(true);
    themeLightAction_->setChecked(themeMode_ == irrigation::ui::style::ThemeMode::Light);
    themeGroup_->addAction(themeLightAction_);
    connect(themeLightAction_, &QAction::triggered,
            this, &MainWindow::onThemeTriggered);

    themeDarkAction_ = new QAction(tr("&Dark"), this);
    themeDarkAction_->setObjectName(QStringLiteral("actionThemeDark"));
    themeDarkAction_->setCheckable(true);
    themeDarkAction_->setChecked(themeMode_ == irrigation::ui::style::ThemeMode::Dark);
    themeGroup_->addAction(themeDarkAction_);
    connect(themeDarkAction_, &QAction::triggered,
            this, &MainWindow::onThemeTriggered);

    aboutAction_ = new QAction(tr("&About Dewdrop DripDraft"), this);
    aboutAction_->setObjectName(QStringLiteral("actionHelpAbout"));
    aboutAction_->setMenuRole(QAction::AboutRole);
    aboutAction_->setStatusTip(tr("About Dewdrop DripDraft"));
    connect(aboutAction_, &QAction::triggered, this, &MainWindow::onAboutTriggered);

    catalogEditorAction_ = new QAction(tr("Component &Catalog Editor..."), this);
    catalogEditorAction_->setObjectName(QStringLiteral("actionToolsCatalogEditor"));
    catalogEditorAction_->setStatusTip(tr("Open the component catalog editor"));
    connect(catalogEditorAction_, &QAction::triggered,
            this, &MainWindow::onOpenCatalogEditorTriggered);

    // Labeling, plot templates & output actions (M9)
    pipeReductionsAction_ = new QAction(tr("Pipe &Reductions"), this);
    pipeReductionsAction_->setObjectName(QStringLiteral("actionDrawPipeReductions"));
    pipeReductionsAction_->setStatusTip(tr("Create pipe diameter reduction symbols on the plan"));
    connect(pipeReductionsAction_, &QAction::triggered,
            this, &MainWindow::onPipeReductionsTriggered);

    plotLayoutAction_ = new QAction(tr("Plot &Layout..."), this);
    plotLayoutAction_->setObjectName(QStringLiteral("actionDrawPlotLayout"));
    plotLayoutAction_->setStatusTip(tr("Place a scaled plot template layout onto the plan"));
    connect(plotLayoutAction_, &QAction::triggered,
            this, &MainWindow::onPlotLayoutTriggered);

    createLabelsAction_ = new QAction(tr("Create &Labels"), this);
    createLabelsAction_->setObjectName(QStringLiteral("actionToolsCreateLabels"));
    createLabelsAction_->setStatusTip(tr("Generate automatic plan labels"));
    connect(createLabelsAction_, &QAction::triggered,
            this, &MainWindow::onCreateLabelsTriggered);

    updateLabelsAction_ = new QAction(tr("&Update Labels"), this);
    updateLabelsAction_->setObjectName(QStringLiteral("actionToolsUpdateLabels"));
    updateLabelsAction_->setStatusTip(tr("Update existing automatic plan labels"));
    connect(updateLabelsAction_, &QAction::triggered,
            this, &MainWindow::onUpdateLabelsTriggered);

    plotTemplateEditorAction_ = new QAction(tr("Plot &Template Editor..."), this);
    plotTemplateEditorAction_->setObjectName(QStringLiteral("actionToolsPlotTemplateEditor"));
    plotTemplateEditorAction_->setStatusTip(tr("Edit plot template layout, legend, and masking fills"));
    connect(plotTemplateEditorAction_, &QAction::triggered,
            this, &MainWindow::onPlotTemplateEditorTriggered);

    labelSettingsAction_ = new QAction(tr("&Labels..."), this);
    labelSettingsAction_->setObjectName(QStringLiteral("actionSettingsLabels"));
    labelSettingsAction_->setStatusTip(tr("Configure automatic label rules and tolerances"));
    connect(labelSettingsAction_, &QAction::triggered,
            this, &MainWindow::onLabelSettingsTriggered);

    // Import/export, image calibration, repair & user tools actions (M10)
    importVectorAction_ = new QAction(tr("&Import..."), this);
    importVectorAction_->setObjectName(QStringLiteral("actionFileImportVector"));
    importVectorAction_->setStatusTip(tr("Import CAD/GIS/CSV vector geometry into the plan"));
    connect(importVectorAction_, &QAction::triggered,
            this, &MainWindow::onImportVectorTriggered);

    importContoursAction_ = new QAction(tr("Import &Contours..."), this);
    importContoursAction_->setObjectName(QStringLiteral("actionFileImportContours"));
    importContoursAction_->setStatusTip(tr("Import terrain contour elevations from vector or CSV files"));
    connect(importContoursAction_, &QAction::triggered,
            this, &MainWindow::onImportContoursTriggered);

    importImageAction_ = new QAction(tr("Import I&mage..."), this);
    importImageAction_->setObjectName(QStringLiteral("actionFileImportImage"));
    importImageAction_->setStatusTip(tr("Import a referenced raster image onto the plan"));
    connect(importImageAction_, &QAction::triggered,
            this, &MainWindow::onImportImageTriggered);

    exportVectorAction_ = new QAction(tr("Export &CAD / GIS..."), this);
    exportVectorAction_->setObjectName(QStringLiteral("actionFileExportVector"));
    exportVectorAction_->setStatusTip(tr("Export plan geometry to DXF, DWG, SHP, or CSV"));
    connect(exportVectorAction_, &QAction::triggered,
            this, &MainWindow::onExportVectorTriggered);

    repairProjectAction_ = new QAction(tr("Re&pair..."), this);
    repairProjectAction_->setObjectName(QStringLiteral("actionFileRepairProject"));
    repairProjectAction_->setStatusTip(tr("Audit and repair the current project or a file on disk"));
    connect(repairProjectAction_, &QAction::triggered,
            this, &MainWindow::onRepairProjectTriggered);

    compressProjectAction_ = new QAction(tr("Co&mpress"), this);
    compressProjectAction_->setObjectName(QStringLiteral("actionFileCompressProject"));
    compressProjectAction_->setStatusTip(tr("Compact project entity ID tables"));
    connect(compressProjectAction_, &QAction::triggered,
            this, &MainWindow::onCompressProjectTriggered);

    scaleImageAction_ = new QAction(tr("Scale &Image..."), this);
    scaleImageAction_->setObjectName(QStringLiteral("actionEditScaleImage"));
    scaleImageAction_->setStatusTip(tr("Calibrate selected raster image scale using two points"));
    connect(scaleImageAction_, &QAction::triggered,
            this, &MainWindow::onScaleImageTriggered);

    convertLinesToPipesAction_ = new QAction(tr("Convert Lines to &Pipes"), this);
    convertLinesToPipesAction_->setObjectName(QStringLiteral("actionToolsConvertLinesToPipes"));
    convertLinesToPipesAction_->setStatusTip(tr("Convert selected line primitives into hydraulic pipes"));
    connect(convertLinesToPipesAction_, &QAction::triggered,
            this, &MainWindow::onConvertLinesToPipesTriggered);

    convertSymbolsToOutletsAction_ = new QAction(tr("Convert Symbols to &Outlets"), this);
    convertSymbolsToOutletsAction_->setObjectName(QStringLiteral("actionToolsConvertSymbolsToOutlets"));
    convertSymbolsToOutletsAction_->setStatusTip(tr("Convert selected point/symbol primitives into sprinkler outlets"));
    connect(convertSymbolsToOutletsAction_, &QAction::triggered,
            this, &MainWindow::onConvertSymbolsToOutletsTriggered);

    importExportSettingsAction_ = new QAction(tr("&Import/Export Settings..."), this);
    importExportSettingsAction_->setObjectName(QStringLiteral("actionSettingsImportExport"));
    importExportSettingsAction_->setStatusTip(tr("Configure default vector/GIS import units, projection, and field mappings"));
    connect(importExportSettingsAction_, &QAction::triggered,
            this, &MainWindow::onImportExportSettingsTriggered);

    customizeUserToolsAction_ = new QAction(tr("&Customize..."), this);
    customizeUserToolsAction_->setObjectName(QStringLiteral("actionUserToolsCustomize"));
    customizeUserToolsAction_->setStatusTip(tr("Add or edit external user tool shortcuts"));
    connect(customizeUserToolsAction_, &QAction::triggered,
            this, &MainWindow::onCustomizeUserToolsTriggered);
}

void MainWindow::createDocks() {
    layerBarDock_ = new QDockWidget(tr("Layer Bar"), this);
    layerBarDock_->setObjectName(QStringLiteral("layerBarDock"));
    layerBarDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    layerBarDock_->toggleViewAction()->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    layerBarDock_->toggleViewAction()->setObjectName(QStringLiteral("actionViewLayerBar"));
    layerBar_ = new LayerBarWidget(service_.get(), layerBarDock_);
    layerBarDock_->setWidget(layerBar_);
    addDockWidget(Qt::RightDockWidgetArea, layerBarDock_);

    connect(layerBar_, &LayerBarWidget::layerChanged, this, &MainWindow::onProjectMutated);
    connect(layerBar_, &LayerBarWidget::manageRequested,
            this, &MainWindow::onOpenLayerManagerTriggered);
    connect(layerBar_, &LayerBarWidget::statusMessage,
            this, [this](const QString& msg) {
                statusBar()->showMessage(msg, kDefaultStatusMessageMs);
            });
    connect(layerBar_, &LayerBarWidget::selectEntitiesOnLayerRequested,
            this, &MainWindow::onSelectEntitiesOnLayer);
    connect(layerBar_, &LayerBarWidget::moveSelectionToLayerRequested,
            this, &MainWindow::onMoveSelectionToLayer);
    connect(layerBar_, &LayerBarWidget::savedViewApplied,
            this, [this](const irrigation::core::SavedView& view) {
                irrigation::core::BoundingBox2D box;
                box.expand(view.minCorner);
                box.expand(view.maxCorner);
                if (planViewport_) {
                    planViewport_->zoomToBounds(box, 0.0);
                }
            });
    connect(layerBar_, &LayerBarWidget::updateViewRequested,
            this, &MainWindow::onUpdateSavedView);

    birdsEyeDock_ = new QDockWidget(tr("Bird's Eye View"), this);
    birdsEyeDock_->setObjectName(QStringLiteral("birdsEyeDock"));
    birdsEyeDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea |
                                   Qt::BottomDockWidgetArea);
    birdsEyeDock_->toggleViewAction()->setObjectName(QStringLiteral("actionViewBirdsEye"));
    birdsEye_ = new BirdsEyeWidget(service_.get(), planViewport_, birdsEyeDock_);
    birdsEyeDock_->setWidget(birdsEye_);
    addDockWidget(Qt::RightDockWidgetArea, birdsEyeDock_);
    birdsEyeDock_->hide();

    connect(birdsEyeDock_, &QDockWidget::visibilityChanged,
            this, [this](bool visible) {
                if (visible && !birdsEyeShownOnce_) {
                    birdsEyeShownOnce_ = true;
                    birdsEyeDock_->setFloating(true);
                    birdsEyeDock_->resize(260, 200);
                }
                if (visible && birdsEye_) {
                    birdsEye_->refreshFromProject();
                }
            });
    connect(birdsEye_, &BirdsEyeWidget::zoomCommandRequested,
            this, [this](const QString& cmd) {
                // BirdsEyeWidget directly calls zoomIn/zoomOut/zoomAll/etc. on viewport_;
                // handle only commands that require MainWindow tool synchronization.
                if (cmd == QStringLiteral("Dynamic Pan")) {
                    onDynamicPanTriggered();
                }
            });
}

void MainWindow::createMenus() {
    QMenuBar* bar = menuBar();

    auto requireEditorAndSel = [this]() -> bool {
        if (!planViewport_ || !service_ || !planViewport_->geometryEditor()) {
            return false;
        }
        if (planViewport_->selectedEntityIds().empty()) {
            statusBar()->showMessage(tr("No entities selected."), kDefaultStatusMessageMs);
            return false;
        }
        return true;
    };

    // ------------------------------------------------------------------------
    // 1. &File
    // ------------------------------------------------------------------------
    fileMenu_ = bar->addMenu(tr("&File"));
    fileMenu_->setObjectName(QStringLiteral("menuFile"));
    fileMenu_->addAction(newAction_);
    fileMenu_->addAction(openAction_);
    fileMenu_->addAction(saveAction_);
    fileMenu_->addAction(saveAsAction_);
    QMenu* recentMenu = fileMenu_->addMenu(tr("Recent &Files"));
    recentMenu->setObjectName(QStringLiteral("menuFileRecent"));
    auto populateRecent = [this, recentMenu]() {
        recentMenu->clear();
        const QStringList files = recentFiles();
        if (files.isEmpty()) {
            QAction* none = recentMenu->addAction(tr("(No Recent Files)"));
            none->setEnabled(false);
            return;
        }
        for (const QString& path : files) {
            QAction* act = recentMenu->addAction(QFileInfo(path).fileName());
            act->setToolTip(path);
            act->setData(path);
            connect(act, &QAction::triggered, this, [this, path]() {
                (void)openRecentProject(path);
            });
        }
    };
    connect(recentMenu, &QMenu::aboutToShow, this, populateRecent);
    populateRecent();
    fileMenu_->addSeparator();
    fileMenu_->addAction(importVectorAction_);
    fileMenu_->addAction(importContoursAction_);
    fileMenu_->addAction(importImageAction_);
    fileMenu_->addAction(exportVectorAction_);
    fileMenu_->addAction(exportPdfAction_);
    fileMenu_->addAction(exportImageAction_);
    fileMenu_->addSeparator();
    fileMenu_->addAction(repairProjectAction_);
    fileMenu_->addAction(compressProjectAction_);
    fileMenu_->addSeparator();
    fileMenu_->addAction(printAction_);
    fileMenu_->addAction(reportsPrintSetupAction_);
    fileMenu_->addSeparator();
    fileMenu_->addAction(exitAction_);

    // ------------------------------------------------------------------------
    // 2. &Edit
    // ------------------------------------------------------------------------
    editMenu_ = bar->addMenu(tr("&Edit"));
    editMenu_->setObjectName(QStringLiteral("menuEdit"));
    editMenu_->addAction(undoAction_);
    editMenu_->addAction(redoAction_);
    editMenu_->addAction(undeleteAction_);
    editMenu_->addSeparator();
    editMenu_->addAction(cutAction_);
    editMenu_->addAction(copyAction_);
    editMenu_->addAction(pasteAction_);

    // ------------------------------------------------------------------------
    // 3. &View
    // ------------------------------------------------------------------------
    viewMenu_ = bar->addMenu(tr("&View"));
    viewMenu_->setObjectName(QStringLiteral("menuView"));
    viewMenu_->addAction(redrawAction_);
    viewMenu_->addSeparator();
    viewMenu_->addAction(zoomAllAction_);
    viewMenu_->addAction(zoomInAction_);
    viewMenu_->addAction(zoomOutAction_);
    viewMenu_->addAction(zoomPreviousAction_);
    viewMenu_->addAction(zoomWindowAction_);
    viewMenu_->addAction(zoomSelectedAction_);
    viewMenu_->addSeparator();
    viewMenu_->addAction(panAction_);
    viewMenu_->addAction(dynamicPanAction_);
    viewMenu_->addAction(gotoCoordsAction_);
    if (birdsEyeDock_) {
        QAction* birdsToggle = birdsEyeDock_->toggleViewAction();
        birdsToggle->setText(tr("&Birds Eye View"));
        viewMenu_->addAction(birdsToggle);
    }
    viewMenu_->addSeparator();
    viewMenu_->addAction(toolbarsCustomizeAction_);
    viewMenu_->addAction(statusBarToggleAction_);
    viewMenu_->addAction(tileWindowsAction_);
    if (layerBarDock_) {
        QAction* layerToggle = layerBarDock_->toggleViewAction();
        layerToggle->setText(tr("&Layer Bar"));
        viewMenu_->addAction(layerToggle);
    }
    viewMenu_->addSeparator();
    viewMenu_->addAction(wettedRadiiAction_);
    themeMenu_ = viewMenu_->addMenu(tr("&Theme"));
    themeMenu_->setObjectName(QStringLiteral("menuTheme"));
    themeMenu_->addAction(themeLightAction_);
    themeMenu_->addAction(themeDarkAction_);
    viewMenu_->addAction(runningSnapsDialogAction_);
    // Preserve menuRunningSnaps with exact 11 checkable snap actions for test_ui_interactive.cpp
    runningSnapsMenu_ = viewMenu_->addMenu(tr("Running Snaps &Toggles"));
    runningSnapsMenu_->setObjectName(QStringLiteral("menuRunningSnaps"));
    const std::vector<std::pair<QString, irrigation::core::SnapMode>> snapDefs = {
        {tr("Endpoint"), irrigation::core::SnapMode::Endpoint},
        {tr("Midpoint"), irrigation::core::SnapMode::Midpoint},
        {tr("Center"), irrigation::core::SnapMode::Center},
        {tr("Intersection"), irrigation::core::SnapMode::Intersection},
        {tr("Perpendicular"), irrigation::core::SnapMode::Perpendicular},
        {tr("Tangent"), irrigation::core::SnapMode::Tangent},
        {tr("Quadrant"), irrigation::core::SnapMode::Quadrant},
        {tr("Closest"), irrigation::core::SnapMode::Closest},
        {tr("Object"), irrigation::core::SnapMode::Object},
        {tr("Parallel"), irrigation::core::SnapMode::Parallel},
        {tr("Percent"), irrigation::core::SnapMode::Percent},
    };
    runningSnapMenuActions_.clear();
    for (const auto& [label, mode] : snapDefs) {
        QAction* act = runningSnapsMenu_->addAction(label);
        act->setCheckable(true);
        act->setChecked(mode == irrigation::core::SnapMode::Endpoint ||
                        mode == irrigation::core::SnapMode::Midpoint ||
                        mode == irrigation::core::SnapMode::Center ||
                        mode == irrigation::core::SnapMode::Intersection);
        act->setData(static_cast<int>(mode));
        runningSnapMenuActions_.push_back(act);
    }
    for (QAction* act : runningSnapMenuActions_) {
        connect(act, &QAction::toggled, this, [this](bool) {
            if (!planViewport_) {
                return;
            }
            std::vector<irrigation::core::SnapMode> active;
            for (QAction* sa : runningSnapMenuActions_) {
                if (sa->isChecked()) {
                    active.push_back(static_cast<irrigation::core::SnapMode>(sa->data().toInt()));
                }
            }
            uiPrefs_.runningSnapModes = active;
            planViewport_->setRunningSnaps(active);
        });
    }
    viewMenu_->addSeparator();
    viewMenu_->addAction(gridToggleAction_);
    viewMenu_->addAction(orthoToggleAction_);
    viewMenu_->addAction(circularCursorAction_);

    // ------------------------------------------------------------------------
    // 4. &Draw
    // ------------------------------------------------------------------------
    drawMenu_ = bar->addMenu(tr("&Draw"));
    drawMenu_->setObjectName(QStringLiteral("menuDraw"));
    drawMenu_->addAction(drawPointAction_);
    QMenu* lineSub = drawMenu_->addMenu(tr("&Line"));
    lineSub->setObjectName(QStringLiteral("menuDrawLine"));
    lineSub->addAction(drawLineAction_);
    lineSub->addAction(drawDoubleLineAction_);
    lineSub->addAction(drawContinuousLineAction_);
    drawMenu_->addAction(drawPolylineAction_);
    QMenu* rectSub = drawMenu_->addMenu(tr("&Rectangle"));
    rectSub->setObjectName(QStringLiteral("menuDrawRectangle"));
    rectSub->addAction(drawRectangleAction_);
    rectSub->addAction(drawRectangle3PointAction_);
    QMenu* polySub = drawMenu_->addMenu(tr("Pol&ygon"));
    polySub->setObjectName(QStringLiteral("menuDrawPolygon"));
    polySub->addAction(drawPolygonCenterAction_);
    polySub->addAction(drawPolygonSideAction_);
    polySub->addAction(drawPolygonIrregularAction_);
    QMenu* circleSub = drawMenu_->addMenu(tr("&Circle"));
    circleSub->setObjectName(QStringLiteral("menuDrawCircle"));
    circleSub->addAction(drawCircle3PointAction_);
    circleSub->addAction(drawCircleDiameterAction_);
    circleSub->addAction(drawCircleAction_);
    circleSub->addAction(drawEllipseAction_);
    QMenu* curveSub = drawMenu_->addMenu(tr("Cur&ve"));
    curveSub->setObjectName(QStringLiteral("menuDrawCurve"));
    curveSub->addAction(drawBezierSingleAction_);
    curveSub->addAction(drawBezierContinuousAction_);
    curveSub->addAction(drawSplineAction_);
    QMenu* arcSub = drawMenu_->addMenu(tr("&Arc"));
    arcSub->setObjectName(QStringLiteral("menuDrawArc"));
    arcSub->addAction(drawArcStartMidEndAction_);
    arcSub->addAction(drawArcAction_);
    arcSub->addAction(drawArcEllipticalAction_);
    drawMenu_->addSeparator();
    QMenu* hatchSub = drawMenu_->addMenu(tr("&Hatch"));
    hatchSub->setObjectName(QStringLiteral("menuDrawHatch"));
    hatchSub->addAction(drawHatchSelectionAction_);
    hatchSub->addAction(drawHatchBoundaryAction_);
    hatchSub->addAction(drawHatchSeedAction_);
    QMenu* fillSub = drawMenu_->addMenu(tr("&Fill"));
    fillSub->setObjectName(QStringLiteral("menuDrawFill"));
    fillSub->addAction(drawFillSelectionAction_);
    fillSub->addAction(drawFillBoundaryAction_);
    fillSub->addAction(drawFillSeedAction_);
    QMenu* dimSub = drawMenu_->addMenu(tr("&Dimension"));
    dimSub->setObjectName(QStringLiteral("menuDrawDimension"));
    dimSub->addAction(dimLinearAction_);
    dimSub->addAction(dimAngularAction_);
    dimSub->addAction(dimRadialAction_);
    dimSub->addAction(dimDiameterAction_);
    dimSub->addAction(dimOrdinateAction_);
    dimSub->addAction(dimLeaderAction_);
    dimSub->addAction(dimDatumAction_);
    drawMenu_->addSeparator();
    drawMenu_->addAction(drawSymbolAction_);
    drawMenu_->addAction(drawTextAction_);
    drawMenu_->addAction(plotLayoutAction_);
    drawMenu_->addAction(pipeReductionsAction_);
    drawMenu_->addSeparator();
    drawMenu_->addAction(drawContourAction_);
    drawMenu_->addAction(drawSpotHeightAction_);

    // ------------------------------------------------------------------------
    // 5. &Hydraulic
    // ------------------------------------------------------------------------
    hydraulicMenu_ = bar->addMenu(tr("&Hydraulic"));
    hydraulicMenu_->setObjectName(QStringLiteral("menuHydraulic"));
    hydraulicMenu_->addAction(placeWaterSupplyAction_);
    hydraulicMenu_->addAction(placePumpAction_);
    hydraulicMenu_->addAction(placeControlValveAction_);
    hydraulicMenu_->addAction(placePipeAction_);
    hydraulicMenu_->addAction(spraylineAction_);
    placeTapeAction_ = hydraulicMenu_->addAction(tr("&Tape..."));
    placeTapeAction_->setObjectName(QStringLiteral("actionHydraulicPlaceTape"));
    connect(placeTapeAction_, &QAction::triggered, this, [this]() {
        if (!planViewport_ || !service_) {
            return;
        }
        const auto& proj = service_->currentProject();
        if (proj.catalog.tapes.empty()) {
            showInteractiveError(
                tr("Place Tape"),
                tr("No tapes exist in the active catalog. Use Tools -> Seed Reference Catalog first."));
            return;
        }

        irrigation::core::TapeEntity initial;
        initial.catalogTapeId = proj.catalog.tapes.front().base.id;
        initial.inletPressureM = proj.catalog.tapes.front().defaultInletPressureM;
        initial.useIterationMethod = proj.catalog.tapes.front().useIterationMethod;

        TapeDialog dlg(proj.catalog, proj.units, initial, this);
        if (dlg.exec() != QDialog::Accepted) {
            onViewportToolChanged(planViewport_->activeTool());
            return;
        }
        planViewport_->setTapePrototype(dlg.tapeEntity());
        planViewport_->setActiveTool(PlanTool::PlaceTape);
        statusBar()->showMessage(
            tr("Tape placement active: click 2+ polyline vertices; Enter or right-click to finish, Esc to cancel."),
            kDefaultStatusMessageMs);
    });
    hydraulicMenu_->addAction(drawIrrigationAreaAction_);
    hydraulicMenu_->addAction(autoheadAction_);
    hydraulicMenu_->addAction(placeHydraulicJunctionAction_);
    hydraulicMenu_->addAction(placeOutletAction_);
    hydraulicMenu_->addAction(placeMiscHydraulicAction_);

    // ------------------------------------------------------------------------
    // 6. E&lectrical (top-level!)
    // ------------------------------------------------------------------------
    electricalMenu_ = bar->addMenu(tr("E&lectrical"));
    electricalMenu_->setObjectName(QStringLiteral("menuElectrical"));
    electricalMenu_->addAction(placeLightAction_);
    electricalMenu_->addAction(placeWireAction_);
    electricalMenu_->addAction(placeControllerAction_);
    electricalMenu_->addAction(placeMiscElectricalAction_);
    electricalMenu_->addAction(placeElectricalJunctionAction_);

    // ------------------------------------------------------------------------
    // 7. &Settings (unified 14-tab SettingsSheetDialog + legacy compat items)
    // ------------------------------------------------------------------------
    settingsMenu_ = bar->addMenu(tr("&Settings"));
    settingsMenu_->setObjectName(QStringLiteral("menuSettings"));
    auto addSheetAction = [this](const QString& text, const QString& objName, SettingsTab tab) {
        QAction* act = settingsMenu_->addAction(text);
        act->setObjectName(objName);
        connect(act, &QAction::triggered, this, [this, tab]() {
            openSettingsSheet(tab);
        });
        return act;
    };
    addSheetAction(tr("Clien&t"), QStringLiteral("actionSettingsClient"), SettingsTab::Client);
    addSheetAction(tr("C&ompany"), QStringLiteral("actionSettingsCompany"), SettingsTab::Company);
    addSheetAction(tr("&Cursor"), QStringLiteral("actionSettingsCursor"), SettingsTab::Drawing);
    addSheetAction(tr("Design Det&ails"), QStringLiteral("actionSettingsSheetDesignDetails"), SettingsTab::DesignDetails);
    addSheetAction(tr("&Drawing Items"), QStringLiteral("actionSettingsDrawingItems"), SettingsTab::Drawing);
    addSheetAction(tr("&Grid / Origin"), QStringLiteral("actionSettingsGridOrigin"), SettingsTab::GridOrigin);
    settingsMenu_->addAction(importExportSettingsAction_);
    addSheetAction(tr("I&rrigation - Design Specific"), QStringLiteral("actionSettingsIrrigationDesign"), SettingsTab::IrrigationDesignSpecific);
    addSheetAction(tr("&Irrigation Items"), QStringLiteral("actionSettingsIrrigationItems"), SettingsTab::IrrigationItems);
    addSheetAction(tr("La&bels..."), QStringLiteral("actionSettingsLabels"), SettingsTab::Labels);
    addSheetAction(tr("&Layers"), QStringLiteral("actionSettingsLayers"), SettingsTab::Layers);
    addSheetAction(tr("Misc&ellaneous..."), QStringLiteral("actionSettingsMiscellaneous"), SettingsTab::Misc);
    addSheetAction(tr("&Mouse"), QStringLiteral("actionSettingsMouse"), SettingsTab::Mouse);
    addSheetAction(tr("&Names"), QStringLiteral("actionSettingsNames"), SettingsTab::Names);
    addSheetAction(tr("&Snap"), QStringLiteral("actionSettingsSnap"), SettingsTab::Snap);
    addSheetAction(tr("&Units..."), QStringLiteral("actionSettingsSheetUnits"), SettingsTab::Units);
    settingsMenu_->addSeparator();
    unitsMenu_ = settingsMenu_->addMenu(tr("Units &Preset"));
    unitsMenu_->setObjectName(QStringLiteral("menuUnits"));
    unitsMenu_->addAction(unitMetricAction_);
    unitsMenu_->addAction(unitUsAction_);
    settingsMenu_->addAction(autoBackupSettingsAction_);
    settingsMenu_->addAction(workspaceSettingsAction_);
    settingsMenu_->addAction(designDetailsAction_);
    settingsMenu_->addAction(unitSettingsAction_);
    settingsMenu_->addAction(layerManagerAction_);

    // ------------------------------------------------------------------------
    // 8. &Modify
    // ------------------------------------------------------------------------
    modifyMenu_ = bar->addMenu(tr("&Modify"));
    modifyMenu_->setObjectName(QStringLiteral("menuModify"));
    modifyMenu_->addAction(selectToolAction_);
    modifyMenu_->addAction(clearSelectionAction_);
    modifyMenu_->addAction(invertSelectionAction_);
    modifyMenu_->addAction(selectionFilterAction_);

    QMenu* selectSub = modifyMenu_->addMenu(tr("&Select"));
    selectSub->setObjectName(QStringLiteral("menuModifySelect"));
    selectSub->addAction(selectWindowAction_);
    selectSub->addAction(selectCrossingAction_);
    selectSub->addAction(selectLassoAction_);
    selectLastAction_ = selectSub->addAction(tr("L&ast Object"));
    selectLastAction_->setObjectName(QStringLiteral("actionEditSelectLast"));
    connect(selectLastAction_, &QAction::triggered, this, [this]() {
        if (!planViewport_ || !service_) {
            return;
        }
        const auto& ents = service_->currentProject().entities;
        if (!ents.empty()) {
            planViewport_->selectEntities({ents.rbegin()->first});
        }
    });
    selectAdjoiningAction_ = selectSub->addAction(tr("Ad&joining"));
    selectAdjoiningAction_->setObjectName(QStringLiteral("actionEditSelectAdjoining"));
    connect(selectAdjoiningAction_, &QAction::triggered, this, [this]() {
        if (!planViewport_ || !service_) {
            return;
        }
        const auto& sel = planViewport_->selectedEntityIds();
        if (sel.empty()) {
            return;
        }
        auto selEng = irrigation::core::createSelectionEngine();
        planViewport_->selectEntities(
            selEng->selectAdjoining(service_->currentProject(), sel.front()));
    });
    selectSub->addAction(selectConnectedAction_);
    selectScreenAction_ = selectSub->addAction(tr("&Screen"));
    selectScreenAction_->setObjectName(QStringLiteral("actionEditSelectScreen"));
    connect(selectScreenAction_, &QAction::triggered, this, [this]() {
        if (planViewport_) {
            (void)planViewport_->selectAllVisible();
        }
    });
    selectSub->addAction(selectAllAction_);

    modifyMenu_->addSeparator();
    modifyMenu_->addAction(deleteAction_);

    // Delete Type: preserves modifyDeleteTypeDialog / deleteTypeKindCombo for test_ui_interactive.cpp
    modifyDeleteTypeAction_ = modifyMenu_->addAction(tr("Delete T&ype..."));
    modifyDeleteTypeAction_->setObjectName(QStringLiteral("actionModifyDeleteType"));
    connect(modifyDeleteTypeAction_, &QAction::triggered, this, [this, requireEditorAndSel]() {
        if (!requireEditorAndSel()) {
            return;
        }
        const auto& proj = service_->currentProject();
        QDialog dlg(this);
        dlg.setObjectName(QStringLiteral("modifyDeleteTypeDialog"));
        dlg.setWindowTitle(tr("Delete Type"));
        auto* root = new QVBoxLayout(&dlg);
        auto* form = new QFormLayout();
        auto* layerCombo = new QComboBox(&dlg);
        layerCombo->setObjectName(QStringLiteral("deleteTypeLayerCombo"));
        layerCombo->addItem(tr("(Any Layer)"), QString());
        for (const auto& l : proj.layers) {
            const QString ln = QString::fromStdString(l.name);
            layerCombo->addItem(ln, ln);
        }
        auto* ltCheck = new QCheckBox(tr("Match line type"), &dlg);
        ltCheck->setObjectName(QStringLiteral("deleteTypeLineTypeCheck"));
        auto* ltSpin = new QSpinBox(&dlg);
        ltSpin->setObjectName(QStringLiteral("deleteTypeLineTypeSpin"));
        ltSpin->setRange(1, 20);
        ltSpin->setEnabled(false);
        connect(ltCheck, &QCheckBox::toggled, ltSpin, &QWidget::setEnabled);
        auto* lwCheck = new QCheckBox(tr("Match line width"), &dlg);
        lwCheck->setObjectName(QStringLiteral("deleteTypeLineWidthCheck"));
        auto* lwSpin = new QDoubleSpinBox(&dlg);
        lwSpin->setObjectName(QStringLiteral("deleteTypeLineWidthSpin"));
        lwSpin->setRange(0.1, 20.0);
        lwSpin->setValue(1.0);
        lwSpin->setEnabled(false);
        connect(lwCheck, &QCheckBox::toggled, lwSpin, &QWidget::setEnabled);
        auto* kindCombo = new QComboBox(&dlg);
        kindCombo->setObjectName(QStringLiteral("deleteTypeKindCombo"));
        kindCombo->addItem(tr("(Any Geometry Kind)"), -1);
        kindCombo->addItem(tr("Single Line"), static_cast<int>(irrigation::core::GeometricPrimitiveKind::SingleLine));
        kindCombo->addItem(tr("Polyline"), static_cast<int>(irrigation::core::GeometricPrimitiveKind::Polyline));
        kindCombo->addItem(tr("Rectangle"), static_cast<int>(irrigation::core::GeometricPrimitiveKind::Rectangle));
        kindCombo->addItem(tr("Circle"), static_cast<int>(irrigation::core::GeometricPrimitiveKind::Circle));
        kindCombo->addItem(tr("Arc"), static_cast<int>(irrigation::core::GeometricPrimitiveKind::Arc));
        kindCombo->addItem(tr("Text"), static_cast<int>(irrigation::core::GeometricPrimitiveKind::Text));
        kindCombo->addItem(tr("Point"), static_cast<int>(irrigation::core::GeometricPrimitiveKind::Point));
        form->addRow(tr("Match Layer:"), layerCombo);
        form->addRow(ltCheck, ltSpin);
        form->addRow(lwCheck, lwSpin);
        form->addRow(tr("Geometry Kind:"), kindCombo);
        root->addLayout(form);
        auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        root->addWidget(btns);
        if (dlg.exec() != QDialog::Accepted) {
            return;
        }

        irrigation::core::ChangeTypeMatchSpec match;
        const QString layerName = layerCombo->currentData().toString();
        if (!layerName.isEmpty()) match.layerName = layerName.toStdString();
        if (ltCheck->isChecked()) match.lineType = ltSpin->value();
        if (lwCheck->isChecked()) match.lineWidth = lwSpin->value();
        const int kindVal = kindCombo->currentData().toInt();
        if (kindVal >= 0) match.geometricKind = static_cast<irrigation::core::GeometricPrimitiveKind>(kindVal);

        const auto ids = planViewport_->selectedEntityIds();
        int deletedCount = 0;
        const auto st = service_->applyMutation("Delete Type", [&](irrigation::core::Project& p) {
            auto r = planViewport_->geometryEditor()->deleteType(p, ids, match);
            if (!r.ok()) return irrigation::core::Status::failure(r.error, r.message);
            deletedCount = *r.value;
            return irrigation::core::Status::success();
        });
        if (!st.ok()) {
            showInteractiveError(tr("Delete Type"), QString::fromStdString(st.message));
        } else {
            statusBar()->showMessage(tr("Deleted %1 entity(ies).").arg(deletedCount), kDefaultStatusMessageMs);
        }
        refreshSessionUi();
        refreshUndoRedoActions();
    });

    modifyMenu_->addAction(propertiesAction_);

    modifyChangeTypeAction_ = modifyMenu_->addAction(tr("Change Typ&e..."));
    modifyChangeTypeAction_->setObjectName(QStringLiteral("actionModifyChangeType"));
    connect(modifyChangeTypeAction_, &QAction::triggered,
            this, &MainWindow::onModifyChangeTypeTriggered);

    modifyMoveAction_ = modifyMenu_->addAction(tr("&Move..."));
    modifyMoveAction_->setObjectName(QStringLiteral("actionModifyMove"));
    connect(modifyMoveAction_, &QAction::triggered, this, [this, requireEditorAndSel]() {
        if (!requireEditorAndSel()) {
            return;
        }
        bool ok = false;
        const QString text = QInputDialog::getText(
            this, tr("Move Entities"), tr("Delta X%2Y (%1):").arg(lengthUnitSymbolText(), QString(listSeparator())), QLineEdit::Normal,
            formatNumber(1.0, 1) + listSeparator() + formatNumber(0.0, 1), &ok);
        if (!ok) {
            return;
        }
        const auto pt = irrigation::core::parseCoordinatePair(
            text.toStdString(), service_->currentProject().units);
        if (!pt.has_value()) {
            showInteractiveError(tr("Move"), tr("Invalid X,Y delta."));
            return;
        }
        const auto ids = planViewport_->selectedEntityIds();
        const auto st = service_->applyMutation("Move Entities", [&](irrigation::core::Project& p) {
            return planViewport_->geometryEditor()->moveEntities(p, ids, *pt);
        });
        if (!st.ok()) showInteractiveError(tr("Move"), QString::fromStdString(st.message));
        refreshSessionUi();
        refreshUndoRedoActions();
    });

    modifyMovePointAction_ = modifyMenu_->addAction(tr("Mo&ve Point..."));
    modifyMovePointAction_->setObjectName(QStringLiteral("actionModifyMovePoint"));
    connect(modifyMovePointAction_, &QAction::triggered, this, [this, requireEditorAndSel]() {
        if (!requireEditorAndSel()) {
            return;
        }
        bool ok = false;
        const int idx = QInputDialog::getInt(this, tr("Move Vertex"), tr("Vertex index:"), 0, 0, 10000, 1, &ok);
        if (!ok) {
            return;
        }
        const QString text = QInputDialog::getText(
            this, tr("Move Vertex"), tr("New X%2Y (%1):").arg(lengthUnitSymbolText(), QString(listSeparator())), QLineEdit::Normal,
            formatNumber(0.0, 1) + listSeparator() + formatNumber(0.0, 1), &ok);
        if (!ok) {
            return;
        }
        const auto pt = irrigation::core::parseCoordinatePair(
            text.toStdString(), service_->currentProject().units);
        if (!pt.has_value()) {
            showInteractiveError(tr("Move Point"), tr("Invalid X,Y."));
            return;
        }
        const auto id = planViewport_->selectedEntityIds().front();
        const auto st = service_->applyMutation("Move Vertex", [&](irrigation::core::Project& p) {
            return planViewport_->geometryEditor()->moveVertex(p, id, static_cast<std::size_t>(idx), *pt);
        });
        if (!st.ok()) showInteractiveError(tr("Move Point"), QString::fromStdString(st.message));
        refreshSessionUi();
        refreshUndoRedoActions();
    });

    QMenu* copySub = modifyMenu_->addMenu(tr("C&opy"));
    copySub->setObjectName(QStringLiteral("menuModifyCopy"));
    modifyCopyLinearAction_ = copySub->addAction(tr("&Linear..."));
    modifyCopyLinearAction_->setObjectName(QStringLiteral("actionModifyCopyLinear"));
    connect(modifyCopyLinearAction_, &QAction::triggered, this, &MainWindow::onLinearCopyTriggered);

    modifyCopyRadialAction_ = copySub->addAction(tr("&Radial..."));
    modifyCopyRadialAction_->setObjectName(QStringLiteral("actionModifyCopyRadial"));
    connect(modifyCopyRadialAction_, &QAction::triggered, this, &MainWindow::onRadialCopyTriggered);

    modifyCopyArrayAction_ = copySub->addAction(tr("&Array..."));
    modifyCopyArrayAction_->setObjectName(QStringLiteral("actionModifyCopyArray"));
    connect(modifyCopyArrayAction_, &QAction::triggered, this, [this, requireEditorAndSel]() {
        if (!requireEditorAndSel()) {
            return;
        }
        const auto& units = service_->currentProject().units;
        const QString dSym = QString::fromStdString(
            irrigation::core::lengthUnitSymbol(units.distance));
        auto toDisp = [&](double m) {
            return irrigation::core::convertLength(
                m, irrigation::core::LengthUnit::Meter, units.distance);
        };
        auto toM = [&](double d) {
            return irrigation::core::convertLength(
                d, units.distance, irrigation::core::LengthUnit::Meter);
        };

        QDialog dlg(this);
        dlg.setObjectName(QStringLiteral("modifyCopyArrayDialog"));
        dlg.setWindowTitle(tr("Copy Array"));
        auto* root = new QVBoxLayout(&dlg);
        auto* form = new QFormLayout();
        auto* colsSpin = new QSpinBox(&dlg);
        colsSpin->setObjectName(QStringLiteral("arrayColsSpin"));
        colsSpin->setRange(1, 200);
        colsSpin->setValue(2);
        auto* rowsSpin = new QSpinBox(&dlg);
        rowsSpin->setObjectName(QStringLiteral("arrayRowsSpin"));
        rowsSpin->setRange(1, 200);
        rowsSpin->setValue(2);
        auto* dxSpin = new QDoubleSpinBox(&dlg);
        dxSpin->setObjectName(QStringLiteral("arrayDxSpin"));
        dxSpin->setRange(-1e6, 1e6);
        dxSpin->setDecimals(3);
        dxSpin->setSuffix(QStringLiteral(" %1").arg(dSym));
        dxSpin->setValue(toDisp(2.0));
        auto* dySpin = new QDoubleSpinBox(&dlg);
        dySpin->setObjectName(QStringLiteral("arrayDySpin"));
        dySpin->setRange(-1e6, 1e6);
        dySpin->setDecimals(3);
        dySpin->setSuffix(QStringLiteral(" %1").arg(dSym));
        dySpin->setValue(toDisp(2.0));
        form->addRow(tr("Columns:"), colsSpin);
        form->addRow(tr("Rows:"), rowsSpin);
        form->addRow(tr("Column Step (dX):"), dxSpin);
        form->addRow(tr("Row Step (dY):"), dySpin);
        root->addLayout(form);
        auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        root->addWidget(btns);
        if (dlg.exec() != QDialog::Accepted) {
            return;
        }

        const int cols = colsSpin->value();
        const int rows = rowsSpin->value();
        const double dxM = toM(dxSpin->value());
        const double dyM = toM(dySpin->value());
        const auto ids = planViewport_->selectedEntityIds();
        const auto st = service_->applyMutation("Copy Array", [&](irrigation::core::Project& p) {
            auto r = planViewport_->geometryEditor()->copyArray(p, ids, cols, rows, dxM, dyM);
            return r.ok() ? irrigation::core::Status::success()
                          : irrigation::core::Status::failure(r.error, r.message);
        });
        if (!st.ok()) showInteractiveError(tr("Copy Array"), QString::fromStdString(st.message));
        refreshSessionUi();
        refreshUndoRedoActions();
    });

    modifyCopyMultipleAction_ = copySub->addAction(tr("&Multiple..."));
    modifyCopyMultipleAction_->setObjectName(QStringLiteral("actionModifyCopyMultiple"));
    connect(modifyCopyMultipleAction_, &QAction::triggered, this, &MainWindow::onMultipleCopyTriggered);

    modifyCopyMirrorAction_ = copySub->addAction(tr("M&irror..."));
    modifyCopyMirrorAction_->setObjectName(QStringLiteral("actionModifyCopyMirror"));
    connect(modifyCopyMirrorAction_, &QAction::triggered, this, [this, requireEditorAndSel]() {
        if (!requireEditorAndSel()) {
            return;
        }
        const auto& units = service_->currentProject().units;
        const QString dSym = QString::fromStdString(
            irrigation::core::lengthUnitSymbol(units.distance));
        auto toDisp = [&](double m) {
            return irrigation::core::convertLength(
                m, irrigation::core::LengthUnit::Meter, units.distance);
        };
        auto toM = [&](double d) {
            return irrigation::core::convertLength(
                d, units.distance, irrigation::core::LengthUnit::Meter);
        };

        QDialog dlg(this);
        dlg.setObjectName(QStringLiteral("modifyCopyMirrorDialog"));
        dlg.setWindowTitle(tr("Mirror Entities"));
        auto* root = new QVBoxLayout(&dlg);
        auto* form = new QFormLayout();
        auto makeCoord = [&](const QString& obj, double valM) {
            auto* s = new QDoubleSpinBox(&dlg);
            s->setObjectName(obj);
            s->setRange(-1e7, 1e7);
            s->setDecimals(3);
            s->setSuffix(QStringLiteral(" %1").arg(dSym));
            s->setValue(toDisp(valM));
            return s;
        };
        auto* axSpin = makeCoord(QStringLiteral("mirrorAxSpin"), 0.0);
        auto* aySpin = makeCoord(QStringLiteral("mirrorAySpin"), 0.0);
        auto* bxSpin = makeCoord(QStringLiteral("mirrorBxSpin"), 0.0);
        auto* bySpin = makeCoord(QStringLiteral("mirrorBySpin"), 1.0);
        auto* keepCheck = new QCheckBox(tr("Keep original entities"), &dlg);
        keepCheck->setObjectName(QStringLiteral("mirrorKeepOrigCheck"));
        keepCheck->setChecked(true);
        form->addRow(tr("Axis Point A - X:"), axSpin);
        form->addRow(tr("Axis Point A - Y:"), aySpin);
        form->addRow(tr("Axis Point B - X:"), bxSpin);
        form->addRow(tr("Axis Point B - Y:"), bySpin);
        form->addRow(QString(), keepCheck);
        root->addLayout(form);
        auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        root->addWidget(btns);
        if (dlg.exec() != QDialog::Accepted) {
            return;
        }

        const irrigation::core::Point2D axisA{toM(axSpin->value()), toM(aySpin->value())};
        const irrigation::core::Point2D axisB{toM(bxSpin->value()), toM(bySpin->value())};
        const bool keepOrig = keepCheck->isChecked();
        const auto ids = planViewport_->selectedEntityIds();
        const auto st = service_->applyMutation("Copy Mirror", [&](irrigation::core::Project& p) {
            auto r = planViewport_->geometryEditor()->copyMirror(p, ids, axisA, axisB, keepOrig);
            return r.ok() ? irrigation::core::Status::success()
                          : irrigation::core::Status::failure(r.error, r.message);
        });
        if (!st.ok()) showInteractiveError(tr("Copy Mirror"), QString::fromStdString(st.message));
        refreshSessionUi();
        refreshUndoRedoActions();
    });

    modifyCopyOffsetAction_ = copySub->addAction(tr("&Offset..."));
    modifyCopyOffsetAction_->setObjectName(QStringLiteral("actionModifyCopyOffset"));
    connect(modifyCopyOffsetAction_, &QAction::triggered, this, [this, requireEditorAndSel]() {
        if (!requireEditorAndSel()) {
            return;
        }
        const auto& units = service_->currentProject().units;
        const QString dSym = QString::fromStdString(
            irrigation::core::lengthUnitSymbol(units.distance));
        auto toDisp = [&](double m) {
            return irrigation::core::convertLength(
                m, irrigation::core::LengthUnit::Meter, units.distance);
        };
        auto toM = [&](double d) {
            return irrigation::core::convertLength(
                d, units.distance, irrigation::core::LengthUnit::Meter);
        };

        QDialog dlg(this);
        dlg.setObjectName(QStringLiteral("modifyCopyOffsetDialog"));
        dlg.setWindowTitle(tr("Copy Offset"));
        auto* root = new QVBoxLayout(&dlg);
        auto* form = new QFormLayout();
        auto* distSpin = new QDoubleSpinBox(&dlg);
        distSpin->setObjectName(QStringLiteral("offsetDistSpin"));
        distSpin->setRange(0.001, 1e6);
        distSpin->setDecimals(3);
        distSpin->setSuffix(QStringLiteral(" %1").arg(dSym));
        distSpin->setValue(toDisp(1.0));
        auto* sideCombo = new QComboBox(&dlg);
        sideCombo->setObjectName(QStringLiteral("offsetSideCombo"));
        sideCombo->addItem(tr("Left"), true);
        sideCombo->addItem(tr("Right"), false);
        form->addRow(tr("Offset Distance:"), distSpin);
        form->addRow(tr("Side:"), sideCombo);
        root->addLayout(form);
        auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        root->addWidget(btns);
        if (dlg.exec() != QDialog::Accepted) {
            return;
        }

        const double distM = toM(distSpin->value());
        const bool leftSide = sideCombo->currentData().toBool();
        const auto id = planViewport_->selectedEntityIds().front();
        const auto st = service_->applyMutation("Copy Offset", [&](irrigation::core::Project& p) {
            auto r = planViewport_->geometryEditor()->copyOffset(p, id, distM, leftSide);
            return r.ok() ? irrigation::core::Status::success()
                          : irrigation::core::Status::failure(r.error, r.message);
        });
        if (!st.ok()) showInteractiveError(tr("Copy Offset"), QString::fromStdString(st.message));
        refreshSessionUi();
        refreshUndoRedoActions();
    });

    modifyRotateAction_ = modifyMenu_->addAction(tr("&Rotate..."));
    modifyRotateAction_->setObjectName(QStringLiteral("actionModifyRotate"));
    connect(modifyRotateAction_, &QAction::triggered, this, [this, requireEditorAndSel]() {
        if (!requireEditorAndSel()) {
            return;
        }
        const auto& proj = service_->currentProject();
        const auto& units = proj.units;
        const QString dSym = QString::fromStdString(
            irrigation::core::lengthUnitSymbol(units.distance));
        const auto ids = planViewport_->selectedEntityIds();
        irrigation::core::Point2D defaultPivot{0.0, 0.0};
        if (const auto* ent = proj.findEntity(ids.front())) {
            const auto b = PlanViewportWidget::entityWorldBounds(proj, *ent);
            if (b.valid) {
                defaultPivot = {(b.min.x + b.max.x) * 0.5, (b.min.y + b.max.y) * 0.5};
            }
        }
        auto toDisp = [&](double m) {
            return irrigation::core::convertLength(
                m, irrigation::core::LengthUnit::Meter, units.distance);
        };
        auto toM = [&](double d) {
            return irrigation::core::convertLength(
                d, units.distance, irrigation::core::LengthUnit::Meter);
        };

        QDialog dlg(this);
        dlg.setObjectName(QStringLiteral("modifyRotateDialog"));
        dlg.setWindowTitle(tr("Rotate Entities"));
        auto* root = new QVBoxLayout(&dlg);
        auto* form = new QFormLayout();
        auto* pivotXSpin = new QDoubleSpinBox(&dlg);
        pivotXSpin->setObjectName(QStringLiteral("rotatePivotXSpin"));
        pivotXSpin->setRange(-1e7, 1e7);
        pivotXSpin->setDecimals(3);
        pivotXSpin->setSuffix(QStringLiteral(" %1").arg(dSym));
        pivotXSpin->setValue(toDisp(defaultPivot.x));
        auto* pivotYSpin = new QDoubleSpinBox(&dlg);
        pivotYSpin->setObjectName(QStringLiteral("rotatePivotYSpin"));
        pivotYSpin->setRange(-1e7, 1e7);
        pivotYSpin->setDecimals(3);
        pivotYSpin->setSuffix(QStringLiteral(" %1").arg(dSym));
        pivotYSpin->setValue(toDisp(defaultPivot.y));
        auto* angleSpin = new QDoubleSpinBox(&dlg);
        angleSpin->setObjectName(QStringLiteral("rotateAngleSpin"));
        angleSpin->setRange(-3600.0, 3600.0);
        angleSpin->setDecimals(2);
        angleSpin->setSuffix(QStringLiteral("\u00B0"));
        angleSpin->setValue(90.0);
        form->addRow(tr("Pivot X:"), pivotXSpin);
        form->addRow(tr("Pivot Y:"), pivotYSpin);
        form->addRow(tr("Angle (CCW):"), angleSpin);
        root->addLayout(form);
        auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        root->addWidget(btns);
        if (dlg.exec() != QDialog::Accepted) {
            return;
        }

        const irrigation::core::Point2D pivot{toM(pivotXSpin->value()), toM(pivotYSpin->value())};
        const double ang = angleSpin->value();
        const auto st = service_->applyMutation("Rotate Entities", [&](irrigation::core::Project& p) {
            return planViewport_->geometryEditor()->rotateEntities(p, ids, pivot, ang);
        });
        if (!st.ok()) showInteractiveError(tr("Rotate"), QString::fromStdString(st.message));
        refreshSessionUi();
        refreshUndoRedoActions();
    });

    modifyExplodeAction_ = modifyMenu_->addAction(tr("E&xplode"));
    modifyExplodeAction_->setObjectName(QStringLiteral("actionModifyExplode"));
    connect(modifyExplodeAction_, &QAction::triggered, this, [this, requireEditorAndSel]() {
        if (!requireEditorAndSel()) {
            return;
        }
        const auto id = planViewport_->selectedEntityIds().front();
        const auto st = service_->applyMutation("Explode Entity", [&](irrigation::core::Project& p) {
            auto r = planViewport_->geometryEditor()->explodeEntity(p, id);
            return r.ok() ? irrigation::core::Status::success()
                          : irrigation::core::Status::failure(r.error, r.message);
        });
        if (!st.ok()) showInteractiveError(tr("Explode"), QString::fromStdString(st.message));
        refreshSessionUi();
        refreshUndoRedoActions();
    });

    modifyResizeAction_ = modifyMenu_->addAction(tr("Resi&ze..."));
    modifyResizeAction_->setObjectName(QStringLiteral("actionModifyResize"));
    connect(modifyResizeAction_, &QAction::triggered, this, &MainWindow::onResizeDialogTriggered);

    modifyMenu_->addAction(scaleImageAction_);

    modifyBreakAction_ = modifyMenu_->addAction(tr("Brea&k..."));
    modifyBreakAction_->setObjectName(QStringLiteral("actionModifyBreak"));
    connect(modifyBreakAction_, &QAction::triggered, this, [this, requireEditorAndSel]() {
        if (!requireEditorAndSel()) {
            return;
        }
        const auto& proj = service_->currentProject();
        const auto& units = proj.units;
        const QString dSym = QString::fromStdString(
            irrigation::core::lengthUnitSymbol(units.distance));
        const auto id = planViewport_->selectedEntityIds().front();
        irrigation::core::Point2D defaultPt{0.0, 0.0};
        if (const auto* ent = proj.findEntity(id)) {
            const auto b = PlanViewportWidget::entityWorldBounds(proj, *ent);
            if (b.valid) {
                defaultPt = {(b.min.x + b.max.x) * 0.5, (b.min.y + b.max.y) * 0.5};
            }
        }
        auto toDisp = [&](double m) {
            return irrigation::core::convertLength(
                m, irrigation::core::LengthUnit::Meter, units.distance);
        };
        auto toM = [&](double d) {
            return irrigation::core::convertLength(
                d, units.distance, irrigation::core::LengthUnit::Meter);
        };
        QDialog dlg(this);
        dlg.setObjectName(QStringLiteral("modifyBreakDialog"));
        dlg.setWindowTitle(tr("Break Segment"));
        auto* root = new QVBoxLayout(&dlg);
        auto* form = new QFormLayout();
        auto* xSpin = new QDoubleSpinBox(&dlg);
        xSpin->setObjectName(QStringLiteral("breakXSpin"));
        xSpin->setRange(-1e7, 1e7);
        xSpin->setDecimals(3);
        xSpin->setSuffix(QStringLiteral(" %1").arg(dSym));
        xSpin->setValue(toDisp(defaultPt.x));
        auto* ySpin = new QDoubleSpinBox(&dlg);
        ySpin->setObjectName(QStringLiteral("breakYSpin"));
        ySpin->setRange(-1e7, 1e7);
        ySpin->setDecimals(3);
        ySpin->setSuffix(QStringLiteral(" %1").arg(dSym));
        ySpin->setValue(toDisp(defaultPt.y));
        form->addRow(tr("Break Point X:"), xSpin);
        form->addRow(tr("Break Point Y:"), ySpin);
        root->addLayout(form);
        auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        root->addWidget(btns);
        if (dlg.exec() != QDialog::Accepted) {
            return;
        }

        const irrigation::core::Point2D bp{toM(xSpin->value()), toM(ySpin->value())};
        const auto st = service_->applyMutation("Break Segment", [&](irrigation::core::Project& p) {
            auto r = planViewport_->geometryEditor()->breakSegment(p, id, bp);
            return r.ok() ? irrigation::core::Status::success()
                          : irrigation::core::Status::failure(r.error, r.message);
        });
        if (!st.ok()) showInteractiveError(tr("Break"), QString::fromStdString(st.message));
        refreshSessionUi();
        refreshUndoRedoActions();
    });

    QMenu* zSub = modifyMenu_->addMenu(tr("&Z-Order"));
    zSub->setObjectName(QStringLiteral("menuModifyZOrder"));
    zSub->addAction(bringToFrontAction_);
    zSub->addAction(sendToBackAction_);

    modifyTrimAction_ = modifyMenu_->addAction(tr("&Trim..."));
    modifyTrimAction_->setObjectName(QStringLiteral("actionModifyTrim"));
    connect(modifyTrimAction_, &QAction::triggered, this, [this, requireEditorAndSel]() {
        if (!requireEditorAndSel()) {
            return;
        }
        const auto& proj = service_->currentProject();
        const auto& units = proj.units;
        const QString dSym = QString::fromStdString(
            irrigation::core::lengthUnitSymbol(units.distance));
        const auto ids = planViewport_->selectedEntityIds();
        const auto targetId = ids.front();
        const auto defaultEdgeId = (ids.size() >= 2) ? ids[1] : irrigation::core::kInvalidEntityId;
        auto toDisp = [&](double m) {
            return irrigation::core::convertLength(
                m, irrigation::core::LengthUnit::Meter, units.distance);
        };
        auto toM = [&](double d) {
            return irrigation::core::convertLength(
                d, units.distance, irrigation::core::LengthUnit::Meter);
        };
        QDialog dlg(this);
        dlg.setObjectName(QStringLiteral("modifyTrimDialog"));
        dlg.setWindowTitle(tr("Trim Segment"));
        auto* root = new QVBoxLayout(&dlg);
        auto* form = new QFormLayout();
        auto* edgeCombo = new QComboBox(&dlg);
        edgeCombo->setObjectName(QStringLiteral("trimEdgeCombo"));
        for (const auto& [eid, ent] : proj.entities) {
            Q_UNUSED(ent);
            if (eid != targetId) {
                edgeCombo->addItem(QStringLiteral("Entity %1").arg(static_cast<qulonglong>(eid)),
                                   QVariant::fromValue(static_cast<qulonglong>(eid)));
            }
        }
        if (defaultEdgeId != irrigation::core::kInvalidEntityId) {
            const int idx = edgeCombo->findData(QVariant::fromValue(static_cast<qulonglong>(defaultEdgeId)));
            if (idx >= 0) edgeCombo->setCurrentIndex(idx);
        }
        auto* keepXSpin = new QDoubleSpinBox(&dlg);
        keepXSpin->setObjectName(QStringLiteral("trimKeepXSpin"));
        keepXSpin->setRange(-1e7, 1e7);
        keepXSpin->setDecimals(3);
        keepXSpin->setSuffix(QStringLiteral(" %1").arg(dSym));
        auto* keepYSpin = new QDoubleSpinBox(&dlg);
        keepYSpin->setObjectName(QStringLiteral("trimKeepYSpin"));
        keepYSpin->setRange(-1e7, 1e7);
        keepYSpin->setDecimals(3);
        keepYSpin->setSuffix(QStringLiteral(" %1").arg(dSym));
        if (const auto* ent = proj.findEntity(targetId)) {
            const auto b = PlanViewportWidget::entityWorldBounds(proj, *ent);
            if (b.valid) {
                keepXSpin->setValue(toDisp(b.min.x));
                keepYSpin->setValue(toDisp(b.min.y));
            }
        }
        form->addRow(tr("Cutting Edge Entity:"), edgeCombo);
        form->addRow(tr("Keep Side Hint X:"), keepXSpin);
        form->addRow(tr("Keep Side Hint Y:"), keepYSpin);
        root->addLayout(form);
        auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        root->addWidget(btns);
        if (dlg.exec() != QDialog::Accepted) {
            return;
        }
        if (edgeCombo->count() == 0) {
            showInteractiveError(tr("Trim"), tr("No cutting edge entity available."));
            return;
        }
        const auto cuttingEdgeId = static_cast<irrigation::core::EntityId>(edgeCombo->currentData().toULongLong());
        const irrigation::core::Point2D keepHint{toM(keepXSpin->value()), toM(keepYSpin->value())};
        const auto st = service_->applyMutation("Trim Segment", [&](irrigation::core::Project& p) {
            return planViewport_->geometryEditor()->trimSegment(p, targetId, cuttingEdgeId, keepHint);
        });
        if (!st.ok()) showInteractiveError(tr("Trim"), QString::fromStdString(st.message));
        refreshSessionUi();
        refreshUndoRedoActions();
    });

    modifyExtendAction_ = modifyMenu_->addAction(tr("Exte&nd..."));
    modifyExtendAction_->setObjectName(QStringLiteral("actionModifyExtend"));
    connect(modifyExtendAction_, &QAction::triggered, this, [this, requireEditorAndSel]() {
        if (!requireEditorAndSel()) {
            return;
        }
        const auto& proj = service_->currentProject();
        const auto ids = planViewport_->selectedEntityIds();
        const auto targetId = ids.front();
        const auto defaultBoundId = (ids.size() >= 2) ? ids[1] : irrigation::core::kInvalidEntityId;
        QDialog dlg(this);
        dlg.setObjectName(QStringLiteral("modifyExtendDialog"));
        dlg.setWindowTitle(tr("Extend Segment"));
        auto* root = new QVBoxLayout(&dlg);
        auto* form = new QFormLayout();
        auto* boundCombo = new QComboBox(&dlg);
        boundCombo->setObjectName(QStringLiteral("extendBoundaryCombo"));
        for (const auto& [eid, ent] : proj.entities) {
            Q_UNUSED(ent);
            if (eid != targetId) {
                boundCombo->addItem(QStringLiteral("Entity %1").arg(static_cast<qulonglong>(eid)),
                                    QVariant::fromValue(static_cast<qulonglong>(eid)));
            }
        }
        if (defaultBoundId != irrigation::core::kInvalidEntityId) {
            const int idx = boundCombo->findData(QVariant::fromValue(static_cast<qulonglong>(defaultBoundId)));
            if (idx >= 0) boundCombo->setCurrentIndex(idx);
        }
        auto* endCombo = new QComboBox(&dlg);
        endCombo->setObjectName(QStringLiteral("extendEndCombo"));
        endCombo->addItem(tr("End vertex"), true);
        endCombo->addItem(tr("Start vertex"), false);
        form->addRow(tr("Boundary Entity:"), boundCombo);
        form->addRow(tr("Extend:"), endCombo);
        root->addLayout(form);
        auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        root->addWidget(btns);
        if (dlg.exec() != QDialog::Accepted) {
            return;
        }
        if (boundCombo->count() == 0) {
            showInteractiveError(tr("Extend"), tr("No boundary entity available."));
            return;
        }
        const auto boundaryId = static_cast<irrigation::core::EntityId>(boundCombo->currentData().toULongLong());
        const bool extendEnd = endCombo->currentData().toBool();
        const auto st = service_->applyMutation("Extend Segment", [&](irrigation::core::Project& p) {
            return planViewport_->geometryEditor()->extendSegment(p, targetId, boundaryId, extendEnd);
        });
        if (!st.ok()) showInteractiveError(tr("Extend"), QString::fromStdString(st.message));
        refreshSessionUi();
        refreshUndoRedoActions();
    });

    // ------------------------------------------------------------------------
    // 9. &Tools
    // ------------------------------------------------------------------------
    toolsMenu_ = bar->addMenu(tr("&Tools"));
    toolsMenu_->setObjectName(QStringLiteral("menuTools"));
    toolsMenu_->addAction(createWettedRadiiAction_);
    toolsMenu_->addAction(createSymbolAction_);
    toolsMenu_->addAction(convertElevationsAction_);
    toolsMenu_->addAction(createLabelsAction_);
    toolsMenu_->addAction(updateLabelsAction_);
    toolsMenu_->addSeparator();
    toolsMenu_->addAction(objectInfoAction_);
    toolsMenu_->addAction(connectOutletsAction_);
    toolsMenu_->addAction(convertLinesToPipesAction_);
    toolsMenu_->addAction(convertSymbolsToOutletsAction_);
    toolsMenu_->addAction(convertToWaterSupplyAction_);
    toolsMenu_->addSeparator();
    toolsMenu_->addAction(plotTemplateEditorAction_);
    toolsMenu_->addAction(catalogEditorAction_);

    seedCatalogAction_ = toolsMenu_->addAction(tr("Seed Reference Catalog into Project"));
    seedCatalogAction_->setObjectName(QStringLiteral("actionToolsSeedCatalog"));
    seedCatalogAction_->setStatusTip(tr("Sync the built-in reference component catalog into the active project"));
    connect(seedCatalogAction_, &QAction::triggered, this, [this]() {
        if (!service_) {
            return;
        }
        auto session = irrigation::core::createCatalogSession();
        auto seedStatus = guardCoreCall(
            "seed the reference catalog", irrigation::core::ErrorCode::IoError,
            [&] { return session->seedReferenceCatalog(); });
        if (!seedStatus.ok()) {
            showInteractiveError(
                tr("Seed Reference Catalog"),
                seedStatus.message.empty() ? tr("Failed to seed reference catalog.")
                                           : QString::fromStdString(seedStatus.message));
            return;
        }
        auto manager = irrigation::core::createCatalogManager();
        irrigation::core::CatalogSyncReport syncReport;
        bool seededFromEmpty = false;
        std::size_t seededItemCount = 0;
        auto status = service_->applyMutation(
            "Seed Reference Catalog",
            [&](irrigation::core::Project& proj) -> irrigation::core::Status {
                const auto& refCat = session->currentCatalog();
                if (proj.catalog.pipes.empty() && proj.catalog.outlets.empty() &&
                    proj.catalog.valves.empty() && proj.catalog.tapes.empty()) {
                    proj.catalog = refCat;
                    seededFromEmpty = true;
                    seededItemCount = refCat.pipes.size() + refCat.tapes.size() +
                                      refCat.valves.size() + refCat.outlets.size() +
                                      refCat.nozzles.size();
                    return irrigation::core::Status::success();
                }
                auto res = manager->syncEmbeddedCatalog(proj, refCat);
                if (!res.ok()) {
                    return irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
                }
                syncReport = *res.value;
                for (const auto& refTape : refCat.tapes) {
                    const bool exists = std::any_of(
                        proj.catalog.tapes.begin(), proj.catalog.tapes.end(),
                        [&](const auto& t) { return t.base.id == refTape.base.id; });
                    if (!exists) {
                        proj.catalog.tapes.push_back(refTape);
                        ++syncReport.itemsRefreshed;
                    }
                }
                return irrigation::core::Status::success();
            });
        if (!status.ok()) {
            showInteractiveError(
                tr("Seed Reference Catalog"),
                status.message.empty() ? tr("Failed to apply reference catalog to project.")
                                       : QString::fromStdString(status.message));
            return;
        }
        statusBar()->showMessage(
            seededFromEmpty
                ? tr("Reference catalog seeded (%1 core items).").arg(seededItemCount)
                : tr("Reference catalog synced: %1 refreshed, %2 missing.")
                      .arg(syncReport.itemsRefreshed)
                      .arg(syncReport.missingItems),
            kDefaultStatusMessageMs);
        refreshSessionUi();
        refreshUndoRedoActions();
    });

    syncCatalogAction_ = toolsMenu_->addAction(tr("Sync Embedded Catalog from File..."));
    syncCatalogAction_->setObjectName(QStringLiteral("actionToolsSyncCatalog"));
    syncCatalogAction_->setStatusTip(tr("Refresh the active project's embedded catalog from an external .irrcat file"));
    connect(syncCatalogAction_, &QAction::triggered, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            this,
            tr("Sync Embedded Catalog from File"),
            QString(),
            tr("Irrigation Catalogs (*.irrcat);;All Files (*.*)"));
        if (path.isEmpty() || !service_) {
            return;
        }
        auto repo = irrigation::core::createCatalogRepository();
        decltype(repo->loadFromFile(std::filesystem::path{})) loaded;
        const auto loadStatus = guardCoreCall(
            "read the catalog file", irrigation::core::ErrorCode::IoError, [&] {
                loaded = repo->loadFromFile(irrigation::ui::toFileSystemPath(path));
                return irrigation::core::Status::success();
            });
        if (!loadStatus.ok()) {
            showInteractiveError(tr("Sync Catalog"), QString::fromStdString(loadStatus.message));
            return;
        }
        if (!loaded.ok()) {
            showInteractiveError(
                tr("Sync Catalog"),
                loaded.message.empty() ? tr("Failed to open catalog file.")
                                       : QString::fromStdString(loaded.message));
            return;
        }
        auto manager = irrigation::core::createCatalogManager();
        irrigation::core::CatalogSyncReport syncReport;
        auto status = service_->applyMutation(
            "Sync Embedded Catalog",
            [&](irrigation::core::Project& proj) -> irrigation::core::Status {
                auto res = manager->syncEmbeddedCatalog(proj, *loaded.value);
                if (!res.ok()) {
                    return irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
                }
                syncReport = *res.value;
                return irrigation::core::Status::success();
            });
        if (!status.ok()) {
            showInteractiveError(
                tr("Sync Catalog"),
                status.message.empty() ? tr("Failed to sync embedded catalog.")
                                       : QString::fromStdString(status.message));
            return;
        }
        statusBar()->showMessage(
            tr("Catalog synced: %1 refreshed, %2 missing.")
                .arg(syncReport.itemsRefreshed)
                .arg(syncReport.missingItems),
            kDefaultStatusMessageMs);
        refreshSessionUi();
        refreshUndoRedoActions();
    });

    // ------------------------------------------------------------------------
    // 10. Desi&gn
    // ------------------------------------------------------------------------
    designMenu_ = bar->addMenu(tr("Desi&gn"));
    designMenu_->setObjectName(QStringLiteral("menuDesign"));
    designMenu_->addAction(designParamsAction_);
    designMenu_->addSeparator();
    designMenu_->addAction(runDesignAction_);
    checkConnectivityAction_ = designMenu_->addAction(tr("Check Outlet &Connectivity"));
    checkConnectivityAction_->setObjectName(QStringLiteral("actionDesignCheckConnectivity"));
    connect(checkConnectivityAction_, &QAction::triggered, this, [this]() {
        if (!service_ || !designEngine_) {
            return;
        }
        irrigation::core::Project scratchCopy = service_->currentProject();
        irrigation::core::DesignRunOptions opts;
        opts.continueWithUnconnectedOutlets = false;
        opts.applyResultsToProject = false;
        const auto res = designEngine_->runDesign(scratchCopy, opts);
        if (res.ok() && res.value->abortedDueToUnconnectedOutlets) {
            statusBar()->showMessage(
                tr("%1 unconnected outlet(s) detected.").arg(res.value->unconnectedOutletIds.size()),
                kDefaultStatusMessageMs);
        } else if (res.ok()) {
            statusBar()->showMessage(tr("All outlets connected."), kDefaultStatusMessageMs);
        } else {
            statusBar()->showMessage(QString::fromStdString(res.message), kDefaultStatusMessageMs);
        }
    });
    designMenu_->addAction(clearConnectivityMarksAction_);
    designMenu_->addSeparator();
    designMenu_->addAction(fittingSelectionAction_);
    designMenu_->addAction(pipeFittingTableAction_);
    designMenu_->addAction(showFittingsAction_);
    designMenu_->addAction(batchChangeFittingsAction_);

    // ------------------------------------------------------------------------
    // 11. &Reports
    // ------------------------------------------------------------------------
    reportsMenu_ = bar->addMenu(tr("&Reports"));
    reportsMenu_->setObjectName(QStringLiteral("menuReports"));
    reportsMenu_->addAction(reportSettingsAction_);
    reportsMenu_->addAction(showFlowAction_);
    reportsMenu_->addAction(viewErrorsAction_);
    reportsMenu_->addAction(objectInfoAction_);
    designReportsMenu_ = reportsMenu_->addMenu(tr("&Design / Costing Reports"));
    designReportsMenu_->setObjectName(QStringLiteral("menuDesignCostingReports"));
    designReportsMenu_->addAction(reportWaterRequirementsAction_);
    designReportsMenu_->addAction(reportZoneFlowAction_);
    designReportsMenu_->addAction(reportDesignSummaryAction_);
    designReportsMenu_->addAction(reportSystemDutyAction_);
    designReportsMenu_->addSeparator();
    auto addExtraReportAction = [&](const QString& text,
                                    const QString& objName,
                                    irrigation::core::HydraulicReportKind kind) {
        auto* act = designReportsMenu_->addAction(text);
        act->setObjectName(objName);
        act->setData(static_cast<int>(kind));
        connect(act, &QAction::triggered, this, &MainWindow::onReportActionTriggered);
    };
    addExtraReportAction(
        tr("Zone Design &Full"),
        QStringLiteral("actionReportZoneDesignFull"),
        irrigation::core::HydraulicReportKind::ZoneDesignFull);
    addExtraReportAction(
        tr("Zone Design &Pipe"),
        QStringLiteral("actionReportZoneDesignPipe"),
        irrigation::core::HydraulicReportKind::ZoneDesignPipe);
    addExtraReportAction(
        tr("Mainline Design F&ull"),
        QStringLiteral("actionReportMainlineDesignFull"),
        irrigation::core::HydraulicReportKind::MainlineDesignFull);
    addExtraReportAction(
        tr("Mainline Design P&ipe"),
        QStringLiteral("actionReportMainlineDesignPipe"),
        irrigation::core::HydraulicReportKind::MainlineDesignPipe);
    designReportsMenu_->addSeparator();
    designReportsMenu_->addAction(reportBomAction_);
    designReportsMenu_->addAction(reportZoneMainlineBomAction_);
    designReportsMenu_->addAction(reportBomBySupplierAction_);
    designReportsMenu_->addAction(reportJunctionBomAction_);
    designReportsMenu_->addAction(reportBomWithCostsAction_);
    pressureLimitsMenu_ = reportsMenu_->addMenu(tr("Show Zone Pressure &Limits"));
    pressureLimitsMenu_->setObjectName(QStringLiteral("menuShowZonePressureLimits"));
    pressureLimitsMenu_->addAction(pressureLimitsAllAction_);
    pressureLimitsMenu_->addAction(pressureLimitsSelectedAction_);
    pressureLimitsMenu_->addAction(pressureLimitsClearAction_);
    reportsMenu_->addAction(supplierMultipliersAction_);
    reportsMenu_->addAction(costingReportOptionsAction_);

    // ------------------------------------------------------------------------
    // 12. &Plot Template
    // ------------------------------------------------------------------------
    plotTemplateMenu_ = bar->addMenu(tr("&Plot Template"));
    plotTemplateMenu_->setObjectName(QStringLiteral("menuPlotTemplate"));
    plotTemplateMenu_->addAction(plotTemplateEditAction_);
    plotTemplateMenu_->addAction(plotTemplateMakeActiveAreaAction_);
    plotTemplateMenu_->addAction(plotTemplateMakeLegendAction_);
    plotTemplateMenu_->addAction(plotTemplateMoveFillsToBackAction_);
    plotTemplateMenu_->addAction(plotTemplateSaveAction_);

    // ------------------------------------------------------------------------
    // 13. &User Tools
    // ------------------------------------------------------------------------
    userToolsMenu_ = bar->addMenu(tr("&User Tools"));
    userToolsMenu_->setObjectName(QStringLiteral("menuUserTools"));
    rebuildUserToolsMenu();

    // ------------------------------------------------------------------------
    // 14. &Help
    // ------------------------------------------------------------------------
    helpMenu_ = bar->addMenu(tr("&Help"));
    helpMenu_->setObjectName(QStringLiteral("menuHelp"));
    helpMenu_->addAction(helpTopicsAction_);
    helpMenu_->addAction(aboutAction_);
}

void MainWindow::createToolBars() {
    toolbarEntries_.clear();

    auto makeBar = [this](const QString& objName, const QString& title, Qt::ToolBarArea area, bool defaultVisible) {
        auto* tb = new QToolBar(title, this);
        tb->setObjectName(objName);
        tb->setMovable(true);
        tb->setFloatable(true);
        tb->setToolButtonStyle(Qt::ToolButtonIconOnly);
        tb->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(tb, &QWidget::customContextMenuRequested, this, [this](const QPoint&) {
            openToolbarCustomizeDialog();
        });
        addToolBar(area, tb);
        registerBuiltInToolbar(tb, objName, title, defaultVisible);
        if (!defaultVisible) {
            tb->hide();
        }
        return tb;
    };

    // Top Row (4 visible by default)
    toolbarFile_ = makeBar(QStringLiteral("toolbarFile"), tr("File"), Qt::TopToolBarArea, true);
    toolbarFile_->addAction(newAction_);
    toolbarFile_->addAction(openAction_);
    toolbarFile_->addAction(saveAction_);
    toolbarFile_->addSeparator();
    toolbarFile_->addAction(cutAction_);
    toolbarFile_->addAction(copyAction_);
    toolbarFile_->addAction(pasteAction_);
    toolbarFile_->addSeparator();
    toolbarFile_->addAction(printAction_);
    toolbarFile_->addAction(helpTopicsAction_);
    toolbarFile_->addAction(supportHelpAction_);
    toolbarFile_->addAction(webPortalAction_);

    toolbarElectric_ = makeBar(QStringLiteral("toolbarElectric"), tr("Electric"), Qt::TopToolBarArea, true);
    toolbarElectric_->addAction(placeLightAction_);
    toolbarElectric_->addAction(placeWireAction_);
    toolbarElectric_->addAction(placeControllerAction_);
    toolbarElectric_->addAction(placeMiscElectricalAction_);
    toolbarElectric_->addAction(placeElectricalJunctionAction_);

    toolbarHydraulic_ = makeBar(QStringLiteral("toolbarHydraulic"), tr("Hydraulic"), Qt::TopToolBarArea, true);
    toolbarHydraulic_->addAction(placeWaterSupplyAction_);
    toolbarHydraulic_->addAction(placePumpAction_);
    toolbarHydraulic_->addAction(placeControlValveAction_);
    toolbarHydraulic_->addAction(placePipeAction_);
    toolbarHydraulic_->addAction(spraylineAction_);
    if (placeTapeAction_) toolbarHydraulic_->addAction(placeTapeAction_);
    toolbarHydraulic_->addAction(drawIrrigationAreaAction_);
    toolbarHydraulic_->addAction(autoheadAction_);
    toolbarHydraulic_->addAction(placeHydraulicJunctionAction_);
    toolbarHydraulic_->addAction(placeOutletAction_);
    toolbarHydraulic_->addAction(placeMiscHydraulicAction_);

    // GUI_LAYOUT_AND_TOOLBARS 2.2.2 D: default Tool toolbar has Create Labels & Update Labels
    // (Insert OLE is WONT_FIX_LEGACY per DEC-14). Remaining 5 commands live in Tools menu & Customize.
    toolbarTool_ = makeBar(QStringLiteral("toolbarTool"), tr("Tool"), Qt::TopToolBarArea, true);
    toolbarTool_->addAction(createLabelsAction_);
    toolbarTool_->addAction(updateLabelsAction_);

    // Optional Top Toolbars (hidden by default)
    addToolBarBreak(Qt::TopToolBarArea);

    toolbarDesign_ = makeBar(QStringLiteral("toolbarDesign"), tr("Design"), Qt::TopToolBarArea, false);
    toolbarDesign_->addAction(designParamsAction_);
    toolbarDesign_->addAction(runDesignAction_);
    toolbarDesign_->addAction(clearConnectivityMarksAction_);
    toolbarDesign_->addAction(fittingSelectionAction_);
    toolbarDesign_->addAction(pipeFittingTableAction_);

    toolbarDimension_ = makeBar(QStringLiteral("toolbarDimension"), tr("Dimension"), Qt::TopToolBarArea, false);
    toolbarDimension_->addAction(dimLinearAction_);
    toolbarDimension_->addAction(dimAngularAction_);
    toolbarDimension_->addAction(dimRadialAction_);
    toolbarDimension_->addAction(dimDiameterAction_);
    toolbarDimension_->addAction(dimOrdinateAction_);
    toolbarDimension_->addAction(dimLeaderAction_);
    toolbarDimension_->addAction(dimDatumAction_);

    toolbarSnap_ = makeBar(QStringLiteral("toolbarSnap"), tr("Snap"), Qt::TopToolBarArea, false);
    oneShotSnapActions_.clear();
    struct OneShotDef {
        const char* label;
        const char* objName;
        bool isPlace;
        irrigation::core::SnapMode mode;
    };
    const OneShotDef oneShots[] = {
        {"Place", "actionOneShotSnapPlace", true, irrigation::core::SnapMode::Endpoint},
        {"Midpoint", "actionOneShotSnapMidpoint", false, irrigation::core::SnapMode::Midpoint},
        {"Endpoint", "actionOneShotSnapEndpoint", false, irrigation::core::SnapMode::Endpoint},
        {"Perpendicular", "actionOneShotSnapPerpendicular", false, irrigation::core::SnapMode::Perpendicular},
        {"Percent", "actionOneShotSnapPercent", false, irrigation::core::SnapMode::Percent},
        {"Object", "actionOneShotSnapObject", false, irrigation::core::SnapMode::Object},
        {"Intersection", "actionOneShotSnapIntersection", false, irrigation::core::SnapMode::Intersection},
        {"Tangent", "actionOneShotSnapTangent", false, irrigation::core::SnapMode::Tangent},
        {"Closest", "actionOneShotSnapClosest", false, irrigation::core::SnapMode::Closest},
        {"Center", "actionOneShotSnapCenter", false, irrigation::core::SnapMode::Center},
        {"Quadrant", "actionOneShotSnapQuadrant", false, irrigation::core::SnapMode::Quadrant},
        {"Parallel", "actionOneShotSnapParallel", false, irrigation::core::SnapMode::Parallel},
    };
    for (const auto& def : oneShots) {
        auto* act = new QAction(tr(def.label), this);
        act->setObjectName(QString::fromLatin1(def.objName));
        act->setToolTip(tr("One-shot snap: %1").arg(tr(def.label)));
        if (def.isPlace) {
            connect(act, &QAction::triggered, this, [this]() {
                if (planViewport_) {
                    planViewport_->setPlaceSnapOverride(true);
                    statusBar()->showMessage(tr("One-shot snap: Place"), kDefaultStatusMessageMs);
                }
            });
        } else {
            const auto snapMode = def.mode;
            connect(act, &QAction::triggered, this, [this, snapMode, lbl = QString::fromLatin1(def.label)]() {
                if (!planViewport_) {
                    return;
                }
                if (snapMode == irrigation::core::SnapMode::Percent) {
                    bool ok = false;
                    const double val = QInputDialog::getDouble(
                        this, tr("Percent Snap"), tr("Percent along segment (-500 to 500 %):"),
                        uiPrefs_.percentSnapValue, -500.0, 500.0, 1, &ok);
                    if (!ok) {
                        return;
                    }
                    uiPrefs_.percentSnapValue = val;
                    planViewport_->setPercentSnapValue(val);
                    saveSettingsSheetUiPreferences();
                }
                planViewport_->setOneShotSnap(snapMode);
                statusBar()->showMessage(tr("One-shot snap: %1").arg(lbl), kDefaultStatusMessageMs);
            });
        }
        toolbarSnap_->addAction(act);
        oneShotSnapActions_.push_back(act);
    }
    toolbarSnap_->addSeparator();
    toolbarSnap_->addAction(runningSnapsDialogAction_);

    // Left Outer Column: Zoom + Select
    toolbarZoom_ = makeBar(QStringLiteral("toolbarZoom"), tr("Zoom"), Qt::LeftToolBarArea, true);
    toolbarZoom_->addAction(zoomInAction_);
    toolbarZoom_->addAction(zoomOutAction_);
    toolbarZoom_->addAction(redrawAction_);
    toolbarZoom_->addAction(zoomAllAction_);
    toolbarZoom_->addAction(zoomPreviousAction_);
    toolbarZoom_->addAction(zoomWindowAction_);
    toolbarZoom_->addAction(zoomSelectedAction_);
    toolbarZoom_->addAction(panAction_);
    toolbarZoom_->addAction(dynamicPanAction_);
    toolbarZoom_->addAction(gotoCoordsAction_);
    if (birdsEyeDock_) {
        toolbarZoom_->addAction(birdsEyeDock_->toggleViewAction());
    }

    toolbarSelect_ = makeBar(QStringLiteral("toolbarSelect"), tr("Select"), Qt::LeftToolBarArea, true);
    toolbarSelect_->addAction(selectToolAction_);
    toolbarSelect_->addAction(selectWindowAction_);
    toolbarSelect_->addAction(selectCrossingAction_);
    toolbarSelect_->addAction(selectLassoAction_);
    toolbarSelect_->addAction(selectLastAction_);
    toolbarSelect_->addAction(selectAdjoiningAction_);
    toolbarSelect_->addAction(selectScreenAction_);
    toolbarSelect_->addAction(selectAllAction_);
    toolbarSelect_->addAction(invertSelectionAction_);
    toolbarSelect_->addAction(clearSelectionAction_);

    // Left Inner Column: Modify (21 buttons)
    addToolBarBreak(Qt::LeftToolBarArea);

    toolbarModify_ = makeBar(QStringLiteral("toolbarModify"), tr("Modify"), Qt::LeftToolBarArea, true);
    toolbarModify_->addAction(propertiesAction_);
    toolbarModify_->addAction(modifyChangeTypeAction_);
    toolbarModify_->addAction(deleteAction_);
    toolbarModify_->addAction(modifyDeleteTypeAction_);
    toolbarModify_->addAction(modifyMoveAction_);
    toolbarModify_->addAction(modifyMovePointAction_);
    toolbarModify_->addAction(modifyCopyLinearAction_);
    toolbarModify_->addAction(modifyCopyRadialAction_);
    toolbarModify_->addAction(modifyCopyArrayAction_);
    toolbarModify_->addAction(modifyCopyMultipleAction_);
    toolbarModify_->addAction(modifyCopyMirrorAction_);
    toolbarModify_->addAction(modifyCopyOffsetAction_);
    toolbarModify_->addAction(modifyRotateAction_);
    toolbarModify_->addAction(modifyExplodeAction_);
    toolbarModify_->addAction(modifyResizeAction_);
    // GUI_LAYOUT_AND_TOOLBARS 2.3.3 #16-21 order.
    toolbarModify_->addAction(scaleImageAction_);
    toolbarModify_->addAction(modifyBreakAction_);
    toolbarModify_->addAction(bringToFrontAction_);
    toolbarModify_->addAction(sendToBackAction_);
    toolbarModify_->addAction(modifyTrimAction_);
    toolbarModify_->addAction(modifyExtendAction_);

    // Right Inner Column: Drawing (31 buttons)
    // GUI_LAYOUT_AND_TOOLBARS 2.4.1: exact 30 default buttons (Double Line optional via Draw menu;
    // Curves #14-16 above Arcs #17-19).
    toolbarDrawing_ = makeBar(QStringLiteral("toolbarDrawing"), tr("Drawing"), Qt::RightToolBarArea, true);
    toolbarDrawing_->addAction(drawPointAction_);
    toolbarDrawing_->addAction(drawLineAction_);
    toolbarDrawing_->addAction(drawPolylineAction_);
    toolbarDrawing_->addAction(drawContinuousLineAction_);
    toolbarDrawing_->addAction(drawRectangleAction_);
    toolbarDrawing_->addAction(drawRectangle3PointAction_);
    toolbarDrawing_->addAction(drawPolygonCenterAction_);
    toolbarDrawing_->addAction(drawPolygonSideAction_);
    toolbarDrawing_->addAction(drawPolygonIrregularAction_);
    toolbarDrawing_->addAction(drawCircle3PointAction_);
    toolbarDrawing_->addAction(drawCircleDiameterAction_);
    toolbarDrawing_->addAction(drawCircleAction_);
    toolbarDrawing_->addAction(drawEllipseAction_);
    toolbarDrawing_->addAction(drawBezierSingleAction_);
    toolbarDrawing_->addAction(drawBezierContinuousAction_);
    toolbarDrawing_->addAction(drawSplineAction_);
    toolbarDrawing_->addAction(drawArcStartMidEndAction_);
    toolbarDrawing_->addAction(drawArcAction_);
    toolbarDrawing_->addAction(drawArcEllipticalAction_);
    toolbarDrawing_->addAction(drawHatchSelectionAction_);
    toolbarDrawing_->addAction(drawHatchBoundaryAction_);
    toolbarDrawing_->addAction(drawHatchSeedAction_);
    toolbarDrawing_->addAction(drawFillSelectionAction_);
    toolbarDrawing_->addAction(drawFillBoundaryAction_);
    toolbarDrawing_->addAction(drawFillSeedAction_);
    toolbarDrawing_->addAction(drawSymbolAction_);
    toolbarDrawing_->addAction(drawTextAction_);
    toolbarDrawing_->addAction(drawContourAction_);
    toolbarDrawing_->addAction(drawSpotHeightAction_);
    toolbarDrawing_->addAction(plotLayoutAction_);

    // Capture base tooltips before applying appearance options
    for (QToolBar* tb : findChildren<QToolBar*>()) {
        for (QAction* act : tb->actions()) {
            if (!act->isSeparator() && !act->property("baseToolTip").isValid()) {
                act->setProperty("baseToolTip", act->toolTip());
            }
        }
    }

    // Apply persisted toolbar appearance & visibility
    applyToolbarAppearance(toolbarAppearance_);
    QSettings settings(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
    settings.beginGroup(QStringLiteral("Toolbars/Visibility"));
    for (auto& entry : toolbarEntries_) {
        if (settings.contains(entry.objectName)) {
            entry.visible = settings.value(entry.objectName, entry.visible).toBool();
            if (auto* tb = findChild<QToolBar*>(entry.objectName)) {
                tb->setVisible(entry.visible);
            }
        }
    }
    settings.endGroup();
}

void MainWindow::createStatusBar() {
    auto* sb = statusBar();

    // Compartment 1: Direct Entry / Live Flow Check alongside status message
    directEntryEdit_ = new QLineEdit(this);
    directEntryEdit_->setObjectName(QStringLiteral("directEntryEdit"));
    directEntryEdit_->setPlaceholderText(tr("Entry (d, d%1<a, X%1Y)").arg(QString(listSeparator())));
    directEntryEdit_->setFixedWidth(160);
    connect(directEntryEdit_, &QLineEdit::returnPressed,
            this, &MainWindow::onDirectEntryReturnPressed);

    flowStatusLabel_ = new QLabel(QStringLiteral("f=0.00 m=0.00"), this);
    flowStatusLabel_->setObjectName(QStringLiteral("statusFlowLabel"));
    flowStatusLabel_->setContentsMargins(6, 0, 6, 0);
    flowStatusLabel_->setProperty("role", QStringLiteral("mono"));
    flowStatusLabel_->setProperty("exceeded", false);

    // Compartment 2: Live Cursor Coordinates
    coordsStatusLabel_ = new QLabel(QStringLiteral("x,y = 0.00m %1 0.00m").arg(QString(listSeparator())).replace(QLatin1Char('.'), decimalSeparator()), this);
    coordsStatusLabel_->setObjectName(QStringLiteral("statusCoordsLabel"));
    coordsStatusLabel_->setContentsMargins(6, 0, 6, 0);
    coordsStatusLabel_->setProperty("role", QStringLiteral("mono"));

    // Compartment 3: Relative Distance & Angle
    relDistAngleStatusLabel_ = new QLabel(QStringLiteral("d = 0.00m  a = 0.0\u00B0"), this);
    relDistAngleStatusLabel_->setObjectName(QStringLiteral("statusRelDistAngleLabel"));
    relDistAngleStatusLabel_->setContentsMargins(6, 0, 6, 0);
    relDistAngleStatusLabel_->setProperty("role", QStringLiteral("mono"));

    // Compartment 4: Interactive Info Panel (Ctrl+Shift+I)
    infoStatusPanel_ = new QPushButton(tr("None"), this);
    infoStatusPanel_->setObjectName(QStringLiteral("statusInfoPanel"));
    infoStatusPanel_->setFlat(true);
    infoStatusPanel_->setFocusPolicy(Qt::NoFocus);
    infoStatusPanel_->setCursor(Qt::PointingHandCursor);
    infoStatusPanel_->setMinimumWidth(115);
    infoStatusPanel_->setContextMenuPolicy(Qt::CustomContextMenu);
    infoStatusPanel_->setToolTip(tr("Info Panel (Ctrl+Shift+I): Left-click to cycle 8 modes, right-click for all values"));
    connect(infoStatusPanel_, &QPushButton::clicked, this, &MainWindow::cycleInfoPanelMode);
    connect(infoStatusPanel_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        if (infoStatusPanel_) {
            showInfoPanelMenu(infoStatusPanel_->mapToGlobal(pos));
        }
    });

    // Compartment 5: Interactive Snap Panel (Ctrl+Shift+S)
    snapStatusPanel_ = new QPushButton(tr("Connect"), this);
    snapStatusPanel_->setObjectName(QStringLiteral("statusSnapPanel"));
    snapStatusPanel_->setFlat(true);
    snapStatusPanel_->setFocusPolicy(Qt::NoFocus);
    snapStatusPanel_->setCursor(Qt::PointingHandCursor);
    snapStatusPanel_->setMinimumWidth(72);
    snapStatusPanel_->setContextMenuPolicy(Qt::CustomContextMenu);
    snapStatusPanel_->setToolTip(tr("Snap Panel (Ctrl+Shift+S): Left-click to cycle Connect / Place / Grid"));
    connect(snapStatusPanel_, &QPushButton::clicked, this, &MainWindow::onCycleSnapBehaviorTriggered);
    connect(snapStatusPanel_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        if (snapStatusPanel_) {
            showSnapPanelMenu(snapStatusPanel_->mapToGlobal(pos));
        }
    });

    // Compartment 6: Interactive Selection Filter Panel (Ctrl+Shift+F)
    filterStatusPanel_ = new QPushButton(tr("Filter"), this);
    filterStatusPanel_->setObjectName(QStringLiteral("statusFilterPanel"));
    filterStatusPanel_->setFlat(false);
    filterStatusPanel_->setFocusPolicy(Qt::NoFocus);
    filterStatusPanel_->setCursor(Qt::PointingHandCursor);
    filterStatusPanel_->setMinimumWidth(68);
    filterStatusPanel_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(filterStatusPanel_, &QPushButton::clicked, this, &MainWindow::onToggleSelectionFilterTriggered);
    connect(filterStatusPanel_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        if (filterStatusPanel_) {
            showFilterPanelMenu(filterStatusPanel_->mapToGlobal(pos));
        }
    });

    sb->addPermanentWidget(directEntryEdit_);
    sb->addPermanentWidget(flowStatusLabel_);
    sb->addPermanentWidget(coordsStatusLabel_);
    sb->addPermanentWidget(relDistAngleStatusLabel_);
    sb->addPermanentWidget(infoStatusPanel_);
    sb->addPermanentWidget(snapStatusPanel_);
    sb->addPermanentWidget(filterStatusPanel_);
}

void MainWindow::refreshIcons() {
    using irrigation::ui::style::IconId;
    using irrigation::ui::style::loadIcon;

    newAction_->setIcon(loadIcon(IconId::FileNew, themeMode_));
    openAction_->setIcon(loadIcon(IconId::FileOpen, themeMode_));
    saveAction_->setIcon(loadIcon(IconId::FileSave, themeMode_));
    saveAsAction_->setIcon(loadIcon(IconId::FileSaveAs, themeMode_));
    exitAction_->setIcon(loadIcon(IconId::FileExit, themeMode_));

    undoAction_->setIcon(loadIcon(IconId::Undo, themeMode_));
    redoAction_->setIcon(loadIcon(IconId::Redo, themeMode_));
    deleteAction_->setIcon(loadIcon(IconId::DeleteItem, themeMode_));

    selectToolAction_->setIcon(loadIcon(IconId::SelectObject, themeMode_));
    drawLineAction_->setIcon(loadIcon(IconId::DrawLine, themeMode_));
    drawPolylineAction_->setIcon(loadIcon(IconId::DrawPolyline, themeMode_));
    drawRectangleAction_->setIcon(loadIcon(IconId::DrawRectangle, themeMode_));
    drawCircleAction_->setIcon(loadIcon(IconId::DrawCircle, themeMode_));
    drawArcAction_->setIcon(loadIcon(IconId::DrawArc, themeMode_));
    drawTextAction_->setIcon(loadIcon(IconId::DrawText, themeMode_));

    zoomInAction_->setIcon(loadIcon(IconId::ZoomIn, themeMode_));
    zoomOutAction_->setIcon(loadIcon(IconId::ZoomOut, themeMode_));
    zoomWindowAction_->setIcon(loadIcon(IconId::ZoomWindow, themeMode_));
    zoomAllAction_->setIcon(loadIcon(IconId::ZoomAll, themeMode_));
    panAction_->setIcon(loadIcon(IconId::Pan, themeMode_));
    gridToggleAction_->setIcon(loadIcon(IconId::GridToggle, themeMode_));
    orthoToggleAction_->setIcon(loadIcon(IconId::OrthoToggle, themeMode_));

    layerManagerAction_->setIcon(loadIcon(IconId::Layers, themeMode_));
    unitsMenu_->setIcon(loadIcon(IconId::SettingsUnits, themeMode_));
    themeLightAction_->setIcon(loadIcon(IconId::ThemeLight, themeMode_));
    themeDarkAction_->setIcon(loadIcon(IconId::ThemeDark, themeMode_));
    aboutAction_->setIcon(loadIcon(IconId::HelpAbout, themeMode_));
    catalogEditorAction_->setIcon(loadIcon(IconId::CatalogEditor, themeMode_));

    // Hydraulic & Electrical (M4) icons
    placeWaterSupplyAction_->setIcon(loadIcon(IconId::WaterSupply, themeMode_));
    placePipeAction_->setIcon(loadIcon(IconId::Pipe, themeMode_));
    placeControlValveAction_->setIcon(loadIcon(IconId::ControlValve, themeMode_));
    placeOutletAction_->setIcon(loadIcon(IconId::OutletSprinkler, themeMode_));
    placePumpAction_->setIcon(loadIcon(IconId::Pump, themeMode_));
    placeMiscHydraulicAction_->setIcon(loadIcon(IconId::MiscHydraulic, themeMode_));
    placeHydraulicJunctionAction_->setIcon(loadIcon(IconId::HydraulicJunction, themeMode_));
    spraylineAction_->setIcon(loadIcon(IconId::Sprayline, themeMode_));
    autoheadAction_->setIcon(loadIcon(IconId::Autohead, themeMode_));
    placeWireAction_->setIcon(loadIcon(IconId::ElectricalWire, themeMode_));
    wettedRadiiAction_->setIcon(loadIcon(IconId::WettedRadii, themeMode_));
    objectInfoAction_->setIcon(loadIcon(IconId::Reports, themeMode_));

    // Terrain elevations & irrigation areas (M5) icons
    drawContourAction_->setIcon(loadIcon(IconId::DrawContour, themeMode_));
    drawSpotHeightAction_->setIcon(loadIcon(IconId::DrawSpotHeight, themeMode_));
    drawIrrigationAreaAction_->setIcon(loadIcon(IconId::IrrigationArea, themeMode_));
    showFlowAction_->setIcon(loadIcon(IconId::ShowFlowLasso, themeMode_));
    convertElevationsAction_->setIcon(loadIcon(IconId::ConvertElevations, themeMode_));

    // Design workflow, diagnostics & reports (M7) icons
    runDesignAction_->setIcon(loadIcon(IconId::RunDesign, themeMode_));
    designParamsAction_->setIcon(loadIcon(IconId::DesignParameters, themeMode_));
    clearConnectivityMarksAction_->setIcon(
        loadIcon(IconId::ClearConnectivityMarks, themeMode_));
    viewErrorsAction_->setIcon(loadIcon(IconId::ViewErrors, themeMode_));
    pressureLimitsMenu_->setIcon(loadIcon(IconId::PressureLimits, themeMode_));
    pressureLimitsAllAction_->setIcon(loadIcon(IconId::PressureLimits, themeMode_));
    designReportsMenu_->setIcon(loadIcon(IconId::Reports, themeMode_));
    reportDesignSummaryAction_->setIcon(loadIcon(IconId::ReportPrint, themeMode_));
    reportSystemDutyAction_->setIcon(loadIcon(IconId::ReportExport, themeMode_));
    reportZoneFlowAction_->setIcon(loadIcon(IconId::ReportExport, themeMode_));
    reportWaterRequirementsAction_->setIcon(loadIcon(IconId::ReportExport, themeMode_));

    // Fitting selection, overrides & BOM reports (M8) icons
    fittingSelectionAction_->setIcon(loadIcon(IconId::FittingSelection, themeMode_));
    pipeFittingTableAction_->setIcon(loadIcon(IconId::PipeMatchingTable, themeMode_));
    showFittingsAction_->setIcon(loadIcon(IconId::ShowFittings, themeMode_));
    batchChangeFittingsAction_->setIcon(loadIcon(IconId::ShowFittings, themeMode_));
    supplierMultipliersAction_->setIcon(loadIcon(IconId::SupplierMultipliers, themeMode_));
    reportBomAction_->setIcon(loadIcon(IconId::BomReport, themeMode_));
    reportZoneMainlineBomAction_->setIcon(loadIcon(IconId::BomReport, themeMode_));
    reportBomBySupplierAction_->setIcon(loadIcon(IconId::BomReport, themeMode_));
    reportJunctionBomAction_->setIcon(loadIcon(IconId::BomReport, themeMode_));
    reportBomWithCostsAction_->setIcon(loadIcon(IconId::BomReport, themeMode_));

    // Labeling, plot templates & output (M9) icons
    printAction_->setIcon(loadIcon(IconId::ReportPrint, themeMode_));
    exportPdfAction_->setIcon(loadIcon(IconId::ExportPdf, themeMode_));
    exportImageAction_->setIcon(loadIcon(IconId::ExportImage, themeMode_));
    createLabelsAction_->setIcon(loadIcon(IconId::CreateLabels, themeMode_));
    pipeReductionsAction_->setIcon(loadIcon(IconId::PipeReductions, themeMode_));
    plotLayoutAction_->setIcon(loadIcon(IconId::PlotLayout, themeMode_));

    // Import/export, image calibration & repair (M10) icons
    importVectorAction_->setIcon(loadIcon(IconId::ImportVector, themeMode_));
    exportVectorAction_->setIcon(loadIcon(IconId::ExportVector, themeMode_));
    importImageAction_->setIcon(loadIcon(IconId::ImportImage, themeMode_));
    scaleImageAction_->setIcon(loadIcon(IconId::ScaleImage, themeMode_));
    repairProjectAction_->setIcon(loadIcon(IconId::RepairProject, themeMode_));

    // Expanded 14-menu / 11-toolbar icons
    cutAction_->setIcon(loadIcon(IconId::Cut, themeMode_));
    copyAction_->setIcon(loadIcon(IconId::Copy, themeMode_));
    pasteAction_->setIcon(loadIcon(IconId::Paste, themeMode_));
    helpTopicsAction_->setIcon(loadIcon(IconId::HelpTopics, themeMode_));
    if (supportHelpAction_) supportHelpAction_->setIcon(loadIcon(IconId::HelpAbout, themeMode_));
    if (webPortalAction_) webPortalAction_->setIcon(loadIcon(IconId::HelpTopics, themeMode_));
    placeLightAction_->setIcon(loadIcon(IconId::ElectricalLight, themeMode_));
    placeControllerAction_->setIcon(loadIcon(IconId::ElectricalController, themeMode_));
    placeMiscElectricalAction_->setIcon(loadIcon(IconId::MiscElectrical, themeMode_));
    placeElectricalJunctionAction_->setIcon(loadIcon(IconId::ElectricalJunction, themeMode_));
    if (placeTapeAction_) placeTapeAction_->setIcon(loadIcon(IconId::Tape, themeMode_));
    updateLabelsAction_->setIcon(loadIcon(IconId::UpdateLabels, themeMode_));
    createWettedRadiiAction_->setIcon(loadIcon(IconId::WettedRadii, themeMode_));
    createSymbolAction_->setIcon(loadIcon(IconId::CreateSymbol, themeMode_));
    connectOutletsAction_->setIcon(loadIcon(IconId::ConnectOutlets, themeMode_));

    redrawAction_->setIcon(loadIcon(IconId::Redraw, themeMode_));
    zoomPreviousAction_->setIcon(loadIcon(IconId::ZoomPrevious, themeMode_));
    zoomSelectedAction_->setIcon(loadIcon(IconId::ZoomSelected, themeMode_));
    dynamicPanAction_->setIcon(loadIcon(IconId::DynamicPan, themeMode_));
    gotoCoordsAction_->setIcon(loadIcon(IconId::GotoCoords, themeMode_));
    if (birdsEyeDock_) birdsEyeDock_->toggleViewAction()->setIcon(loadIcon(IconId::BirdsEye, themeMode_));

    selectWindowAction_->setIcon(loadIcon(IconId::SelectWindow, themeMode_));
    selectCrossingAction_->setIcon(loadIcon(IconId::SelectCrossing, themeMode_));
    selectLassoAction_->setIcon(loadIcon(IconId::SelectLasso, themeMode_));
    if (selectLastAction_) selectLastAction_->setIcon(loadIcon(IconId::SelectLast, themeMode_));
    if (selectAdjoiningAction_) selectAdjoiningAction_->setIcon(loadIcon(IconId::SelectAdjoining, themeMode_));
    selectConnectedAction_->setIcon(loadIcon(IconId::SelectConnected, themeMode_));
    if (selectScreenAction_) selectScreenAction_->setIcon(loadIcon(IconId::SelectScreen, themeMode_));
    selectAllAction_->setIcon(loadIcon(IconId::SelectAll, themeMode_));
    invertSelectionAction_->setIcon(loadIcon(IconId::InvertSelection, themeMode_));
    clearSelectionAction_->setIcon(loadIcon(IconId::ClearSelection, themeMode_));
    selectionFilterAction_->setIcon(loadIcon(IconId::SelectionFilter, themeMode_));

    propertiesAction_->setIcon(loadIcon(IconId::ChangeItem, themeMode_));
    if (modifyChangeTypeAction_) modifyChangeTypeAction_->setIcon(loadIcon(IconId::ChangeType, themeMode_));
    if (modifyDeleteTypeAction_) modifyDeleteTypeAction_->setIcon(loadIcon(IconId::DeleteType, themeMode_));
    if (modifyMoveAction_) modifyMoveAction_->setIcon(loadIcon(IconId::MoveItem, themeMode_));
    if (modifyMovePointAction_) modifyMovePointAction_->setIcon(loadIcon(IconId::MovePoint, themeMode_));
    if (modifyCopyLinearAction_) modifyCopyLinearAction_->setIcon(loadIcon(IconId::CopyLinear, themeMode_));
    if (modifyCopyRadialAction_) modifyCopyRadialAction_->setIcon(loadIcon(IconId::CopyRadial, themeMode_));
    if (modifyCopyArrayAction_) modifyCopyArrayAction_->setIcon(loadIcon(IconId::CopyArray, themeMode_));
    if (modifyCopyMultipleAction_) modifyCopyMultipleAction_->setIcon(loadIcon(IconId::CopyMultiple, themeMode_));
    if (modifyCopyMirrorAction_) modifyCopyMirrorAction_->setIcon(loadIcon(IconId::CopyMirror, themeMode_));
    if (modifyCopyOffsetAction_) modifyCopyOffsetAction_->setIcon(loadIcon(IconId::CopyOffset, themeMode_));
    if (modifyRotateAction_) modifyRotateAction_->setIcon(loadIcon(IconId::RotateItem, themeMode_));
    if (modifyExplodeAction_) modifyExplodeAction_->setIcon(loadIcon(IconId::ExplodeItem, themeMode_));
    if (modifyResizeAction_) modifyResizeAction_->setIcon(loadIcon(IconId::ResizeItem, themeMode_));
    if (modifyBreakAction_) modifyBreakAction_->setIcon(loadIcon(IconId::BreakItem, themeMode_));
    if (modifyTrimAction_) modifyTrimAction_->setIcon(loadIcon(IconId::TrimItem, themeMode_));
    if (modifyExtendAction_) modifyExtendAction_->setIcon(loadIcon(IconId::ExtendItem, themeMode_));
    bringToFrontAction_->setIcon(loadIcon(IconId::MoveToFront, themeMode_));
    sendToBackAction_->setIcon(loadIcon(IconId::MoveToBack, themeMode_));

    drawPointAction_->setIcon(loadIcon(IconId::DrawPoint, themeMode_));
    drawDoubleLineAction_->setIcon(loadIcon(IconId::DrawDoubleLine, themeMode_));
    drawContinuousLineAction_->setIcon(loadIcon(IconId::DrawContinuousLine, themeMode_));
    drawRectangle3PointAction_->setIcon(loadIcon(IconId::DrawRectangle, themeMode_));
    drawPolygonCenterAction_->setIcon(loadIcon(IconId::DrawPolygon, themeMode_));
    drawPolygonSideAction_->setIcon(loadIcon(IconId::DrawPolygon, themeMode_));
    drawPolygonIrregularAction_->setIcon(loadIcon(IconId::DrawPolygon, themeMode_));
    drawCircle3PointAction_->setIcon(loadIcon(IconId::DrawCircle, themeMode_));
    drawCircleDiameterAction_->setIcon(loadIcon(IconId::DrawCircle, themeMode_));
    drawEllipseAction_->setIcon(loadIcon(IconId::DrawEllipse, themeMode_));
    drawArcStartMidEndAction_->setIcon(loadIcon(IconId::DrawArc, themeMode_));
    drawArcEllipticalAction_->setIcon(loadIcon(IconId::DrawArc, themeMode_));
    drawBezierSingleAction_->setIcon(loadIcon(IconId::DrawCurve, themeMode_));
    drawBezierContinuousAction_->setIcon(loadIcon(IconId::DrawCurve, themeMode_));
    drawSplineAction_->setIcon(loadIcon(IconId::DrawSpline, themeMode_));
    drawHatchSelectionAction_->setIcon(loadIcon(IconId::DrawHatch, themeMode_));
    drawHatchBoundaryAction_->setIcon(loadIcon(IconId::DrawHatch, themeMode_));
    drawHatchSeedAction_->setIcon(loadIcon(IconId::DrawHatch, themeMode_));
    drawFillSelectionAction_->setIcon(loadIcon(IconId::DrawFill, themeMode_));
    drawFillBoundaryAction_->setIcon(loadIcon(IconId::DrawFill, themeMode_));
    drawFillSeedAction_->setIcon(loadIcon(IconId::DrawFill, themeMode_));
    drawSymbolAction_->setIcon(loadIcon(IconId::DrawSymbol, themeMode_));
    dimSettingsAction_->setIcon(loadIcon(IconId::DrawDimension, themeMode_));
    leaderDatumSettingsAction_->setIcon(loadIcon(IconId::DrawDimension, themeMode_));
    dimLinearAction_->setIcon(loadIcon(IconId::DrawDimension, themeMode_));
    dimAngularAction_->setIcon(loadIcon(IconId::DrawDimension, themeMode_));
    dimRadialAction_->setIcon(loadIcon(IconId::DrawDimension, themeMode_));
    dimDiameterAction_->setIcon(loadIcon(IconId::DrawDimension, themeMode_));
    dimOrdinateAction_->setIcon(loadIcon(IconId::DrawDimension, themeMode_));
    dimLeaderAction_->setIcon(loadIcon(IconId::DrawDimension, themeMode_));
    dimDatumAction_->setIcon(loadIcon(IconId::DrawDimension, themeMode_));
    runningSnapsDialogAction_->setIcon(loadIcon(IconId::SettingsUnits, themeMode_));

    setWindowIcon(irrigation::ui::style::appIcon());
}

void MainWindow::refreshUndoRedoActions() {
    const bool canUndo = service_->canUndo();
    const bool canRedo = service_->canRedo();
    undoAction_->setEnabled(canUndo);
    redoAction_->setEnabled(canRedo);

    const std::string undoLbl = service_->undoLabel();
    undoAction_->setText(undoLbl.empty()
                             ? tr("&Undo")
                             : tr("&Undo %1").arg(QString::fromStdString(undoLbl)));

    const std::string redoLbl = service_->redoLabel();
    redoAction_->setText(redoLbl.empty()
                             ? tr("&Redo")
                             : tr("&Redo %1").arg(QString::fromStdString(redoLbl)));
}

void MainWindow::refreshStatusBadges() {
    if (!planViewport_) {
        return;
    }
    using irrigation::core::DefaultSnapBehavior;
    QString snapText;
    switch (planViewport_->defaultSnapBehavior()) {
        case DefaultSnapBehavior::Connect:
            snapText = tr("Connect");
            break;
        case DefaultSnapBehavior::Place:
            snapText = tr("Place");
            break;
        case DefaultSnapBehavior::SnapToGrid:
            snapText = tr("Grid");
            break;
    }
    if (snapStatusPanel_) {
        snapStatusPanel_->setText(snapText);
    }

    const bool hasFilter = planViewport_->selectionFilter().isActive();
    if (filterStatusPanel_) {
        filterStatusPanel_->setText(hasFilter ? tr("Filter ON") : tr("Filter"));
        filterStatusPanel_->setProperty("filterActive", hasFilter);
        if (hasFilter) {
            filterStatusPanel_->setStyleSheet(
                QStringLiteral("QPushButton { background-color: #D92626; color: #FFFFFF; "
                               "border: 1px solid #991B1B; padding: 1px 6px; font-weight: 600; }"));
        } else {
            filterStatusPanel_->setStyleSheet(
                QStringLiteral("QPushButton { background-color: #D0D5DD; color: #1D2939; "
                               "border: 1px solid #98A2B3; padding: 1px 6px; }"));
        }
        filterStatusPanel_->setToolTip(computeFilterTooltip());
    }

    refreshInfoPanelButton();
}

void MainWindow::refreshLiveFlowLabel(const irrigation::core::LiveFlowSummary& summary) {
    if (!flowStatusLabel_) {
        return;
    }
    const auto& units = service_->currentProject().units;
    const double flowVal = irrigation::core::convertFlow(
        summary.connectedZoneFlowLs,
        irrigation::core::FlowUnit::LitersPerSecond,
        units.flow);
    const double maxVal = irrigation::core::convertFlow(
        summary.supplyMaxFlowLs,
        irrigation::core::FlowUnit::LitersPerSecond,
        units.flow);
    flowStatusLabel_->setText(
        QStringLiteral("f=%1 m=%2").arg(formatNumber(flowVal, 2), formatNumber(maxVal, 2)));
    flowStatusLabel_->setToolTip(
        tr("Zone flow / Supply max (%1) \u00B7 %2 connected outlet(s)")
            .arg(QString::fromStdString(irrigation::core::flowUnitSymbol(units.flow)))
            .arg(static_cast<qulonglong>(summary.connectedOutletCount)));

    const bool prevExceeded = flowStatusLabel_->property("exceeded").toBool();
    if (prevExceeded != summary.exceedsSupply) {
        flowStatusLabel_->setProperty("exceeded", summary.exceedsSupply);
        flowStatusLabel_->style()->unpolish(flowStatusLabel_);
        flowStatusLabel_->style()->polish(flowStatusLabel_);
        flowStatusLabel_->update();
    }
}

void MainWindow::refreshSessionUi() {
    const irrigation::core::ProjectSessionState state = service_->sessionState();
    const QString displayName = sessionDisplayName();

    QString title = QStringLiteral("%1[*] - Dewdrop DripDraft").arg(displayName);
    if (state.isBackupSession) {
        title += QStringLiteral(" [Backup]");
    }
    setWindowTitle(title);
    setWindowModified(state.dirty);

    {
        QSignalBlocker blockMetric(unitMetricAction_);
        QSignalBlocker blockUs(unitUsAction_);
        unitMetricAction_->setChecked(state.unitPreset == irrigation::core::UnitPreset::Metric);
        unitUsAction_->setChecked(state.unitPreset == irrigation::core::UnitPreset::US);
    }

    refreshUndoRedoActions();
    refreshStatusBadges();

    if (planViewport_) {
        const QString projPath = state.filePath.has_value()
                                     ? fromFileSystemPath(*state.filePath)
                                     : QString();
        planViewport_->setProjectFilePath(projPath);
        planViewport_->refreshFromProject();
        refreshLiveFlowLabel(planViewport_->liveFlowSummary());
    }
    if (layerBar_) {
        layerBar_->refreshFromProject();
        if (planViewport_) {
            layerBar_->setCurrentViewBounds(planViewport_->currentViewBounds());
        }
    }
    if (birdsEye_) {
        birdsEye_->refreshFromProject();
    }
    if (catalogEditorWindow_) {
        catalogEditorWindow_->setUnitPreset(state.unitPreset);
    }
    syncAutoBackupTimer();
    emit sessionStateChanged();
}

void MainWindow::syncAutoBackupTimer() {
    if (!autoBackupTimer_) {
        return;
    }

    const irrigation::core::ProjectSessionState state = service_->sessionState();
    const auto& backupSettings = service_->currentProject().autoBackup;
    const bool shouldRun = backupSettings.enabled &&
                           state.filePath.has_value() &&
                           !state.isBackupSession;

    if (!shouldRun) {
        if (autoBackupTimer_->isActive()) {
            autoBackupTimer_->stop();
        }
        return;
    }

    const int intervalMinutes = std::max(1, backupSettings.intervalMinutes);
    const qint64 intervalMs64 = static_cast<qint64>(intervalMinutes) * 60LL * 1000LL;
    const int intervalMs = static_cast<int>(
        std::min<qint64>(intervalMs64, std::numeric_limits<int>::max()));

    if (!autoBackupTimer_->isActive() || autoBackupTimer_->interval() != intervalMs) {
        autoBackupTimer_->start(intervalMs);
    }
}

void MainWindow::setError(irrigation::core::ErrorCode code, const QString& message) {
    lastErrorCode_ = code;
    lastError_ = message;
    statusBar()->showMessage(message, kDefaultStatusMessageMs);
    emit errorOccurred(code, message);
}

void MainWindow::clearError() {
    lastErrorCode_ = irrigation::core::ErrorCode::Ok;
    lastError_.clear();
}

void MainWindow::showInteractiveError(const QString& title,
                                      const QString& fallbackMessage) {
    const QString detail = lastError_.isEmpty() ? fallbackMessage : lastError_;
    QMessageBox::warning(this, title, detail);
}

bool MainWindow::newProjectAction(irrigation::core::UnitPreset preset) {
    const irrigation::core::Status status = service_->newProject(preset);
    if (!status.ok()) {
        setError(status.error,
                 formatStatusMessage(status, tr("Failed to create a new project.")));
        return false;
    }

    resetSessionStateForNewProject();
    refreshSessionUi();
    planViewport_->zoomAll();
    statusBar()->showMessage(tr("Ready"), kDefaultStatusMessageMs);
    return true;
}

void MainWindow::resetSessionStateForNewProject() {
    clearError();
    // Nothing interactive from the previous project may survive: selection,
    // drafts, view history, prototypes (catalog ids), raster approvals.
    if (planViewport_) {
        planViewport_->resetForNewProject();
    }
    adoptProjectUiSettings();
    invalidateHydraulicResults();
    lastPlotLayout_.reset();
    declinedRasterPaths_.clear();
    // Modeless viewers hold data (BOM: a project copy) of the old project.
    if (bomReportViewerDialog_) {
        bomReportViewerDialog_->close();
    }
    if (reportViewerDialog_) {
        reportViewerDialog_->close();
    }
    if (showFlowDialog_) {
        showFlowDialog_->close();
    }
}

bool MainWindow::openProjectFile(const QString& filePath,
                                 const irrigation::core::LoadOptions& options) {
    if (filePath.trimmed().isEmpty()) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("No project file path specified."));
        return false;
    }

    const irrigation::core::Status status =
        service_->openProject(toFileSystemPath(filePath), options);
    if (!status.ok()) {
        setError(status.error,
                 formatStatusMessage(status, tr("Failed to open project file.")));
        return false;
    }

    resetSessionStateForNewProject();
    refreshSessionUi();
    planViewport_->zoomAll();
    const QString fileName = QFileInfo(filePath).fileName();
    statusBar()->showMessage(tr("Opened %1").arg(fileName), kDefaultStatusMessageMs);
    return true;
}

bool MainWindow::saveCurrentProject() {
    const irrigation::core::ProjectSessionState state = service_->sessionState();
    if (!state.filePath.has_value()) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("No file path is assigned to the current project. Use Save As."));
        return false;
    }

    syncPersistedUiSettingsToProject();
    const irrigation::core::Status status = service_->saveProject();
    if (!status.ok()) {
        setError(status.error,
                 formatStatusMessage(status, tr("Failed to save project file.")));
        return false;
    }

    clearError();
    refreshSessionUi();
    const auto savedPath = service_->sessionState().filePath;
    const QString fileName =
        savedPath.has_value() ? fromFileSystemPath(savedPath->filename()) : QString();
    statusBar()->showMessage(tr("Saved %1").arg(fileName), kDefaultStatusMessageMs);
    return true;
}

bool MainWindow::saveProjectToFile(const QString& filePath) {
    if (filePath.trimmed().isEmpty()) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("No destination file path specified."));
        return false;
    }

    syncPersistedUiSettingsToProject();
    const irrigation::core::Status status =
        service_->saveProjectAs(toFileSystemPath(filePath));
    if (!status.ok()) {
        setError(status.error,
                 formatStatusMessage(status, tr("Failed to save project file.")));
        return false;
    }

    clearError();
    refreshSessionUi();
    const QString fileName = QFileInfo(filePath).fileName();
    statusBar()->showMessage(tr("Saved %1").arg(fileName), kDefaultStatusMessageMs);
    return true;
}

void MainWindow::setThemeMode(irrigation::ui::style::ThemeMode mode) {
    themeMode_ = mode;

    {
        QSignalBlocker blockLight(themeLightAction_);
        QSignalBlocker blockDark(themeDarkAction_);
        themeLightAction_->setChecked(mode == irrigation::ui::style::ThemeMode::Light);
        themeDarkAction_->setChecked(mode == irrigation::ui::style::ThemeMode::Dark);
    }

    if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance())) {
        irrigation::ui::style::applyTheme(*app, mode);
    }

    refreshIcons();
    if (planViewport_) {
        planViewport_->setThemeMode(mode);
    }
    if (layerBar_) {
        layerBar_->setThemeMode(mode);
    }
    if (birdsEye_) {
        birdsEye_->setThemeMode(mode);
    }
    if (catalogEditorWindow_) {
        catalogEditorWindow_->setThemeMode(mode);
    }
    refreshStatusBadges();
    const QString label = mode == irrigation::ui::style::ThemeMode::Dark
                              ? tr("Dark")
                              : tr("Light");
    statusBar()->showMessage(tr("Theme set to %1").arg(label), kDefaultStatusMessageMs);
}

CatalogEditorWindow* MainWindow::openCatalogEditor() {
    if (!catalogEditorWindow_) {
        catalogEditorWindow_ =
            new CatalogEditorWindow(irrigation::core::createCatalogSession(), this);
    }
    catalogEditorWindow_->setUnitPreset(service_->sessionState().unitPreset);
    catalogEditorWindow_->setThemeMode(themeMode_);
    catalogEditorWindow_->show();
    catalogEditorWindow_->raise();
    catalogEditorWindow_->activateWindow();
    return catalogEditorWindow_;
}

PlanViewportWidget* MainWindow::planViewport() const {
    return planViewport_;
}

LayerBarWidget* MainWindow::layerBar() const {
    return layerBar_;
}

QAction* MainWindow::undoAction() const {
    return undoAction_;
}

QAction* MainWindow::redoAction() const {
    return redoAction_;
}

void MainWindow::applySelectionFilter(const irrigation::core::SelectionFilter& filter) {
    if (planViewport_) {
        planViewport_->setSelectionFilter(filter);
    }
    refreshStatusBadges();
}

bool MainWindow::toggleLayerVisibility(const QString& layerName, bool show) {
    if (!layerBar_) {
        return false;
    }
    const bool ok = layerBar_->setLayerVisibility(layerName, show);
    if (ok) {
        layerBar_->refreshFromProject();
        refreshSessionUi();
    }
    return ok;
}

bool MainWindow::applySavedView(const QString& viewName) {
    if (!planViewport_ || !planViewport_->geometryEditor()) {
        return false;
    }
    irrigation::core::Result<irrigation::core::SavedView> res;
    const auto st = service_->applyMutation(
        "Apply Saved View",
        [&](irrigation::core::Project& proj) {
            res = planViewport_->geometryEditor()->applySavedView(proj, viewName.toStdString());
            return res.ok()
                       ? irrigation::core::Status::success(res.diagnostics)
                       : irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
        });
    if (!st.ok() || !res.value.has_value()) {
        setError(st.error,
                 formatStatusMessage(st, tr("Failed to apply saved view.")));
        return false;
    }

    irrigation::core::BoundingBox2D box;
    box.expand(res.value->minCorner);
    box.expand(res.value->maxCorner);
    planViewport_->zoomToBounds(box, 0.0);
    clearError();
    refreshSessionUi();
    return true;
}

bool MainWindow::runHydraulicDesign(const irrigation::core::DesignRunOptions& options) {
    if (!designEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("Hydraulic design engine is unavailable."));
        emit designCompleted(false);
        return false;
    }

    ScopedFlag applyingResults(suppressHydraulicInvalidation_);
    irrigation::core::Project working = service_->currentProject();
    const auto res = designEngine_->runDesign(working, options);
    if (!res.ok() || !res.value.has_value()) {
        const auto errCode = res.ok() ? irrigation::core::ErrorCode::ValidationFailed : res.error;
        setError(errCode,
                 res.message.empty() ? tr("Hydraulic design failed.")
                                     : QString::fromStdString(res.message));
        emit designCompleted(false);
        return false;
    }

    const irrigation::core::HydraulicDesignReport report = *res.value;
    lastDesignReport_ = report;

    const auto marks = collectConnectivityMarkPoints(working, report);
    if (planViewport_) {
        planViewport_->setConnectivityMarks(marks);
        planViewport_->setZeroFlowPipeIds(report.zeroFlowPipeIds);
    }

    if (report.abortedDueToUnconnectedOutlets || report.abortedDueToValidation) {
        (void)service_->applyMutation(
            "Record Design Diagnostics",
            [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
                mutableProj.lastDesignDiagnostics = report.diagnostics;
                return irrigation::core::Status::success();
            });
        const QString msg = report.abortedDueToUnconnectedOutlets
                                ? tr("Hydraulic design stopped: unconnected outlet(s) detected (AT-03a).")
                                : tr("Hydraulic design stopped: validation failed (AT-03b).");
        setError(irrigation::core::ErrorCode::ValidationFailed, msg);
        captureHydraulicSnapshot();
        refreshSessionUi();
        emit designCompleted(false);
        return false;
    }

    working.lastDesignDiagnostics = report.diagnostics;
    const auto st = service_->applyMutation(
        "Run Hydraulic Design",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            const bool wasBackup = mutableProj.isBackupSession;
            mutableProj = working;
            mutableProj.isBackupSession = wasBackup;
            return irrigation::core::Status::success(report.diagnostics);
        });
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to apply design results.")));
        emit designCompleted(false);
        return false;
    }

    captureHydraulicSnapshot();
    clearError();
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Hydraulic design completed: %1 zone(s), %2 iteration(s), %3 diagnostic(s).")
            .arg(static_cast<qulonglong>(report.zones.size()))
            .arg(report.totalIterations)
            .arg(static_cast<qulonglong>(report.diagnostics.size())),
        kDefaultStatusMessageMs);
    emit designCompleted(true);
    return true;
}

void MainWindow::clearConnectivityMarks() {
    if (planViewport_) {
        planViewport_->clearConnectivityMarks();
    }
    statusBar()->showMessage(tr("Connectivity marks cleared."), kDefaultStatusMessageMs);
}

bool MainWindow::applyDesignParameters(const irrigation::core::DesignParameters& params) {
    if (params.maxZonePipeVelocityMs <= 0.0 ||
        params.maxMainlinePipeVelocityMs <= 0.0 ||
        params.maxVelocityIterations < 1 ||
        params.autoheadMinSpacingPct > params.autoheadMaxSpacingPct) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("Invalid design parameters."));
        return false;
    }

    const auto st = service_->applyMutation(
        "Update Design Parameters",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            mutableProj.designParameters = params;
            return irrigation::core::Status::success();
        });
    if (!st.ok()) {
        setError(st.error,
                 formatStatusMessage(st, tr("Failed to apply design parameters.")));
        return false;
    }

    clearError();
    refreshSessionUi();
    return true;
}

int MainWindow::showZonePressureLimitsAll() {
    if (!planViewport_ || !reportGenerator_ || !lastDesignReport_.has_value()) {
        return 0;
    }
    const auto markers = reportGenerator_->buildZonePressureMarkers(
        service_->currentProject(),
        *lastDesignReport_,
        {},
        pressureMarkerSettings_);
    planViewport_->setPressureLimitMarkerSettings(pressureMarkerSettings_);
    planViewport_->setPressureLimitMarkers(markers);
    return static_cast<int>(markers.size());
}

int MainWindow::showZonePressureLimitsSelected() {
    if (!planViewport_ || !reportGenerator_ || !lastDesignReport_.has_value()) {
        return 0;
    }
    const auto& proj = service_->currentProject();
    std::vector<irrigation::core::EntityId> selectedValveIds;
    for (const auto id : planViewport_->selectedEntityIds()) {
        if (const auto* ent = proj.findEntity(id)) {
            if (std::holds_alternative<irrigation::core::ControlValveEntity>(*ent)) {
                selectedValveIds.push_back(id);
            }
        }
    }
    if (selectedValveIds.empty()) {
        planViewport_->clearPressureLimitMarkers();
        return 0;
    }
    const auto markers = reportGenerator_->buildZonePressureMarkers(
        proj,
        *lastDesignReport_,
        selectedValveIds,
        pressureMarkerSettings_);
    planViewport_->setPressureLimitMarkerSettings(pressureMarkerSettings_);
    planViewport_->setPressureLimitMarkers(markers);
    return static_cast<int>(markers.size());
}

void MainWindow::clearZonePressureLimits() {
    if (planViewport_) {
        planViewport_->clearPressureLimitMarkers();
    }
}

std::optional<irrigation::core::GeneratedReport> MainWindow::generateHydraulicReport(
    irrigation::core::HydraulicReportKind kind) const {
    if (!reportGenerator_ || !lastDesignReport_.has_value()) {
        return std::nullopt;
    }
    return reportGenerator_->generateReport(
        kind, service_->currentProject(), *lastDesignReport_);
}

bool MainWindow::exportHydraulicReport(
    irrigation::core::HydraulicReportKind kind,
    irrigation::core::ReportExportFormat format,
    const QString& filePath) {
    if (filePath.trimmed().isEmpty()) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("No report export path specified."));
        return false;
    }
    const auto report = generateHydraulicReport(kind);
    if (!report.has_value()) {
        setError(irrigation::core::ErrorCode::ValidationFailed,
                 tr("Run hydraulic design before exporting reports."));
        return false;
    }
    const auto status = reportGenerator_->exportReportToFile(
        *report, format, toFileSystemPath(filePath));
    if (!status.ok()) {
        setError(status.error,
                 formatStatusMessage(status, tr("Failed to export hydraulic report.")));
        return false;
    }
    clearError();
    return true;
}

const std::optional<irrigation::core::HydraulicDesignReport>&
MainWindow::lastDesignReport() const {
    return lastDesignReport_;
}

bool MainWindow::runFittingSelection(
    const irrigation::core::FittingSelectionOptions& options) {
    if (!fittingEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("Fitting selection engine is unavailable."));
        emit fittingSelectionCompleted(false);
        return false;
    }

    ScopedFlag applyingResults(suppressHydraulicInvalidation_);
    irrigation::core::Project working = service_->currentProject();
    const auto res = fittingEngine_->selectFittings(working, options);
    if (!res.ok() || !res.value.has_value()) {
        const auto errCode = res.ok() ? irrigation::core::ErrorCode::ValidationFailed : res.error;
        setError(errCode,
                 res.message.empty() ? tr("Automatic fitting selection failed.")
                                     : QString::fromStdString(res.message));
        emit fittingSelectionCompleted(false);
        return false;
    }

    const irrigation::core::FittingSelectionReport report = *res.value;
    lastFittingReport_ = report;

    if (options.applyResultsToProject) {
        const auto st = service_->applyMutation(
            "Computer Selection of Fittings",
            [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
                const bool wasBackup = mutableProj.isBackupSession;
                mutableProj = working;
                mutableProj.isBackupSession = wasBackup;
                return irrigation::core::Status::success(report.diagnostics);
            });
        if (!st.ok()) {
            setError(st.error,
                     formatStatusMessage(st, tr("Failed to apply fitting selection results.")));
            emit fittingSelectionCompleted(false);
            return false;
        }
    }

    captureHydraulicSnapshot();
    clearError();
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Fitting selection completed: %1 processed, %2 solved, %3 unsolved, %4 stripped.")
            .arg(report.junctionsProcessed)
            .arg(report.junctionsSolved)
            .arg(report.junctionsUnsolved)
            .arg(report.collinearJunctionsStripped),
        kDefaultStatusMessageMs);
    emit fittingSelectionCompleted(true);
    return true;
}

const std::optional<irrigation::core::FittingSelectionReport>&
MainWindow::lastFittingReport() const {
    return lastFittingReport_;
}

std::optional<irrigation::core::BomReportResult> MainWindow::generateBomReport(
    irrigation::core::BomReportKind kind,
    const irrigation::core::CostingReportOptions& options) const {
    if (!bomEngine_) {
        return std::nullopt;
    }
    const irrigation::core::FittingSelectionReport* fitPtr =
        lastFittingReport_.has_value() ? &(*lastFittingReport_) : nullptr;
    const auto res = bomEngine_->generateBomReport(
        kind, service_->currentProject(), options, fitPtr);
    if (!res.ok() || !res.value.has_value()) {
        return std::nullopt;
    }
    return *res.value;
}

bool MainWindow::exportBomReport(
    irrigation::core::BomReportKind kind,
    irrigation::core::ReportExportFormat format,
    const QString& filePath,
    const irrigation::core::CostingReportOptions& options) {
    if (filePath.trimmed().isEmpty()) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("No BOM report export path specified."));
        return false;
    }
    if (!bomEngine_ || !reportGenerator_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("BOM costing or report generator engine is unavailable."));
        return false;
    }
    const irrigation::core::FittingSelectionReport* fitPtr =
        lastFittingReport_.has_value() ? &(*lastFittingReport_) : nullptr;
    const auto bomRes = bomEngine_->generateBomReport(
        kind, service_->currentProject(), options, fitPtr);
    if (!bomRes.ok() || !bomRes.value.has_value()) {
        const auto errCode =
            bomRes.ok() ? irrigation::core::ErrorCode::ValidationFailed : bomRes.error;
        setError(errCode,
                 bomRes.message.empty() ? tr("Failed to generate BOM report.")
                                        : QString::fromStdString(bomRes.message));
        return false;
    }
    const auto status = reportGenerator_->exportReportToFile(
        bomRes.value->report, format, toFileSystemPath(filePath));
    if (!status.ok()) {
        setError(status.error,
                 formatStatusMessage(status, tr("Failed to export BOM report.")));
        return false;
    }
    clearError();
    return true;
}

bool MainWindow::setEntityFittings(
    irrigation::core::EntityId entityId,
    const std::vector<irrigation::core::SelectedFittingRecord>& fittings) {
    if (!fittingEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("Fitting selection engine is unavailable."));
        return false;
    }
    const auto st = service_->applyMutation(
        "Set Entity Fittings",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            return fittingEngine_->setEntityFittings(mutableProj, entityId, fittings);
        });
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to update entity fittings.")));
        return false;
    }
    clearError();
    refreshSessionUi();
    return true;
}

int MainWindow::applyBatchFittingOverride(
    const irrigation::core::BatchFittingFilter& filter,
    const std::vector<irrigation::core::SelectedFittingRecord>& fittings) {
    if (!fittingEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("Fitting selection engine is unavailable."));
        return 0;
    }
    int updatedCount = 0;
    const irrigation::core::FittingSelectionReport* fitPtr =
        lastFittingReport_.has_value() ? &(*lastFittingReport_) : nullptr;
    const auto st = service_->applyMutation(
        "Batch Change Fittings",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            const auto res = fittingEngine_->applyBatchFittingOverride(
                mutableProj, filter, fittings, fitPtr);
            if (!res.ok()) {
                return irrigation::core::Status::failure(
                    res.error, res.message, res.diagnostics);
            }
            updatedCount = res.value.value_or(0);
            return irrigation::core::Status::success(res.diagnostics);
        });
    if (!st.ok()) {
        setError(st.error,
                 formatStatusMessage(st, tr("Failed to apply batch fitting override.")));
        return 0;
    }
    clearError();
    refreshSessionUi();
    return updatedCount;
}

std::optional<irrigation::core::LabelGenerationResult> MainWindow::createAutoLabels(
    const irrigation::core::LabelSettings& settings) {
    if (!labelingEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("Labeling engine is unavailable."));
        return std::nullopt;
    }

    std::optional<irrigation::core::LabelGenerationResult> outResult;
    const irrigation::core::HydraulicDesignReport* designPtr =
        lastDesignReport_.has_value() ? &(*lastDesignReport_) : nullptr;

    const auto st = service_->applyMutation(
        "Create Labels",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            const auto res = labelingEngine_->createLabels(mutableProj, settings, designPtr);
            if (!res.ok() || !res.value.has_value()) {
                const auto err =
                    res.ok() ? irrigation::core::ErrorCode::ValidationFailed : res.error;
                return irrigation::core::Status::failure(err, res.message, res.diagnostics);
            }
            outResult = *res.value;
            return irrigation::core::Status::success(res.diagnostics);
        });
    if (!st.ok() || !outResult.has_value()) {
        setError(st.ok() ? irrigation::core::ErrorCode::ValidationFailed : st.error,
                 formatStatusMessage(st, tr("Failed to create automatic labels.")));
        return std::nullopt;
    }

    clearError();
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Created %1 label(s) (%2 combined group(s)).")
            .arg(outResult->labelsCreated)
            .arg(outResult->combinedPipeGroups),
        kDefaultStatusMessageMs);
    return outResult;
}

std::optional<irrigation::core::LabelGenerationResult> MainWindow::updateAutoLabels(
    const irrigation::core::LabelSettings& settings) {
    if (!labelingEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("Labeling engine is unavailable."));
        return std::nullopt;
    }

    std::optional<irrigation::core::LabelGenerationResult> outResult;
    const irrigation::core::HydraulicDesignReport* designPtr =
        lastDesignReport_.has_value() ? &(*lastDesignReport_) : nullptr;

    const auto st = service_->applyMutation(
        "Update Labels",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            const auto res = labelingEngine_->updateLabels(mutableProj, settings, designPtr);
            if (!res.ok() || !res.value.has_value()) {
                const auto err =
                    res.ok() ? irrigation::core::ErrorCode::ValidationFailed : res.error;
                return irrigation::core::Status::failure(err, res.message, res.diagnostics);
            }
            outResult = *res.value;
            return irrigation::core::Status::success(res.diagnostics);
        });
    if (!st.ok() || !outResult.has_value()) {
        setError(st.ok() ? irrigation::core::ErrorCode::ValidationFailed : st.error,
                 formatStatusMessage(st, tr("Failed to update automatic labels.")));
        return std::nullopt;
    }

    clearError();
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Updated %1 label(s), created %2, preserved %3.")
            .arg(outResult->labelsUpdated)
            .arg(outResult->labelsCreated)
            .arg(outResult->labelsPreservedByMoveTolerance),
        kDefaultStatusMessageMs);
    return outResult;
}

std::optional<irrigation::core::PipeReductionResult> MainWindow::createPipeReductions() {
    if (!labelingEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("Labeling engine is unavailable."));
        return std::nullopt;
    }

    std::optional<irrigation::core::PipeReductionResult> outResult;
    const auto st = service_->applyMutation(
        "Create Pipe Reductions",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            const auto res = labelingEngine_->createPipeReductions(mutableProj);
            if (!res.ok() || !res.value.has_value()) {
                const auto err =
                    res.ok() ? irrigation::core::ErrorCode::ValidationFailed : res.error;
                return irrigation::core::Status::failure(err, res.message, res.diagnostics);
            }
            outResult = *res.value;
            return irrigation::core::Status::success(res.diagnostics);
        });
    if (!st.ok() || !outResult.has_value()) {
        setError(st.ok() ? irrigation::core::ErrorCode::ValidationFailed : st.error,
                 formatStatusMessage(st, tr("Failed to create pipe reductions.")));
        return std::nullopt;
    }

    clearError();
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Created %1 pipe reduction symbol(s).").arg(outResult->reductionsCreated),
        kDefaultStatusMessageMs);
    return outResult;
}

std::optional<irrigation::core::PlotLayoutInstance> MainWindow::placePlotLayout(
    const irrigation::core::PlotTemplate& tpl,
    const irrigation::core::PlotContext& ctx,
    const irrigation::core::Point2D& origin) {
    if (!plotLayoutEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("Plot layout engine is unavailable."));
        return std::nullopt;
    }

    std::optional<irrigation::core::PlotLayoutInstance> outInstance;
    const auto st = service_->applyMutation(
        "Place Plot Layout",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            const auto res =
                plotLayoutEngine_->placePlotLayout(mutableProj, tpl, ctx, origin, true);
            if (!res.ok() || !res.value.has_value()) {
                const auto err =
                    res.ok() ? irrigation::core::ErrorCode::ValidationFailed : res.error;
                return irrigation::core::Status::failure(err, res.message, res.diagnostics);
            }
            outInstance = *res.value;
            return irrigation::core::Status::success(res.diagnostics);
        });
    if (!st.ok() || !outInstance.has_value()) {
        setError(st.ok() ? irrigation::core::ErrorCode::ValidationFailed : st.error,
                 formatStatusMessage(st, tr("Failed to place plot layout.")));
        return std::nullopt;
    }

    lastPlotLayout_ = outInstance;
    clearError();
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Placed plot layout \"%1\" (scale 1:%2).")
            .arg(QString::fromStdString(outInstance->templateName))
            .arg(formatNumber(outInstance->printScaleDenominator, 1)),
        kDefaultStatusMessageMs);
    return outInstance;
}

bool MainWindow::exportPdfFile(
    const QString& filePath,
    const irrigation::core::PrintExportOptions& options) {
    if (!planViewport_) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("Plan viewport is unavailable."));
        return false;
    }
    QString err;
    const irrigation::core::PlotLayoutInstance* layoutPtr =
        lastPlotLayout_.has_value() ? &(*lastPlotLayout_) : nullptr;
    if (!exportPlanToPdf(*planViewport_, filePath, options, layoutPtr, &err)) {
        setError(irrigation::core::ErrorCode::IoError,
                 err.isEmpty() ? tr("Failed to export PDF file.") : err);
        return false;
    }
    clearError();
    statusBar()->showMessage(
        tr("Exported PDF: %1").arg(QFileInfo(filePath).fileName()),
        kDefaultStatusMessageMs);
    return true;
}

bool MainWindow::exportImageFile(
    const QString& filePath,
    irrigation::core::RasterImageFormat format,
    const irrigation::core::PrintExportOptions& options) {
    if (!planViewport_) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("Plan viewport is unavailable."));
        return false;
    }
    QString err;
    const irrigation::core::PlotLayoutInstance* layoutPtr =
        lastPlotLayout_.has_value() ? &(*lastPlotLayout_) : nullptr;
    if (!exportPlanToImage(*planViewport_, filePath, format, options, layoutPtr, &err)) {
        setError(irrigation::core::ErrorCode::IoError,
                 err.isEmpty() ? tr("Failed to export image file.") : err);
        return false;
    }
    clearError();
    statusBar()->showMessage(
        tr("Exported image: %1").arg(QFileInfo(filePath).fileName()),
        kDefaultStatusMessageMs);
    return true;
}

const std::optional<irrigation::core::PlotLayoutInstance>&
MainWindow::lastPlotLayout() const {
    return lastPlotLayout_;
}

std::optional<irrigation::core::VectorImportResult> MainWindow::importVectorFile(
    const QString& filePath,
    const irrigation::core::ImportExportSettings& settings) {
    if (filePath.trimmed().isEmpty()) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("No vector file path specified."));
        return std::nullopt;
    }
    if (!cadImportExportEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("CAD import/export engine is unavailable."));
        return std::nullopt;
    }
    irrigation::core::Result<irrigation::core::VectorImportResult> res;
    const auto st = service_->applyMutation(
        "Import Vector File",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            res = cadImportExportEngine_->importVectorFile(
                mutableProj, toFileSystemPath(filePath), settings);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
            }
            return irrigation::core::Status::success();
        });
    if (!st.ok() || !res.ok() || !res.value.has_value()) {
        const auto errCode = !st.ok() ? st.error : res.error;
        const std::string errMsg = !st.ok() ? st.message : res.message;
        QString message = errMsg.empty() ? tr("Failed to import vector file.")
                                         : QString::fromUtf8(errMsg);
        int shown = 0;
        for (const auto& d : st.diagnostics) {
            if (d.severity == irrigation::core::DiagnosticSeverity::Info || shown >= 5) {
                continue;
            }
            message += QStringLiteral("\n") + QString::fromUtf8(d.message);
            ++shown;
        }
        setError(errCode, message);
        return std::nullopt;
    }
    clearError();
    refreshSessionUi();
    if (planViewport_) {
        planViewport_->zoomAll();
    }
    statusBar()->showMessage(
        tr("Imported %1 entity(ies)").arg(res.value->entitiesImported),
        kDefaultStatusMessageMs);
    return *res.value;
}

bool MainWindow::exportVectorFile(
    const QString& filePath,
    const irrigation::core::VectorExportOptions& options) {
    if (filePath.trimmed().isEmpty()) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("No vector export file path specified."));
        return false;
    }
    if (!cadImportExportEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("CAD import/export engine is unavailable."));
        return false;
    }
    const auto st = guardCoreCall(
        "export the vector file", irrigation::core::ErrorCode::IoError, [&] {
            return cadImportExportEngine_->exportVectorFile(
                service_->currentProject(), toFileSystemPath(filePath), options);
        });
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to export vector file.")));
        return false;
    }
    clearError();
    statusBar()->showMessage(
        tr("Exported %1").arg(QFileInfo(filePath).fileName()),
        kDefaultStatusMessageMs);
    return true;
}

irrigation::core::EntityId MainWindow::importRasterImage(
    const QString& imagePath,
    const irrigation::core::RasterImportOptions& options) {
    if (imagePath.trimmed().isEmpty()) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("No raster image path specified."));
        return irrigation::core::kInvalidEntityId;
    }
    if (!cadImportExportEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("CAD import/export engine is unavailable."));
        return irrigation::core::kInvalidEntityId;
    }

    irrigation::core::RasterImportOptions effectiveOpts = options;
    if (effectiveOpts.relativePath && effectiveOpts.projectFilePath.empty()) {
        const auto state = service_->sessionState();
        if (state.filePath.has_value()) {
            effectiveOpts.projectFilePath = *state.filePath;
        }
    }

    irrigation::core::Result<irrigation::core::EntityId> res;
    const auto st = service_->applyMutation(
        "Import Raster Image",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            res = cadImportExportEngine_->importRasterImage(
                mutableProj, toFileSystemPath(imagePath), effectiveOpts);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message);
            }
            return irrigation::core::Status::success();
        });
    if (!st.ok() || !res.ok() || !res.value.has_value()) {
        const auto errCode = !st.ok() ? st.error : res.error;
        const std::string errMsg = !st.ok() ? st.message : res.message;
        setError(errCode, errMsg.empty() ? tr("Failed to import raster image.")
                                         : QString::fromStdString(errMsg));
        return irrigation::core::kInvalidEntityId;
    }
    clearError();
    // The caller picked this file explicitly: it may be rendered even when it
    // lies outside the project folder.
    if (planViewport_) {
        if (const auto* ent = service_->currentProject().findEntity(*res.value)) {
            if (const auto* raster = std::get_if<irrigation::core::RasterImageEntity>(ent)) {
                planViewport_->approveRasterPaths({planViewport_->resolvedRasterPath(*raster)});
            }
        }
    }
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Imported image %1").arg(QFileInfo(imagePath).fileName()),
        kDefaultStatusMessageMs);
    return *res.value;
}

std::optional<irrigation::core::ImageScaleResult> MainWindow::scaleRasterImageByTwoPoints(
    irrigation::core::EntityId imageId,
    const irrigation::core::Point2D& p1,
    const irrigation::core::Point2D& p2,
    double targetDistanceM) {
    if (imageId == irrigation::core::kInvalidEntityId) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("No raster image entity specified."));
        return std::nullopt;
    }
    if (!cadImportExportEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("CAD import/export engine is unavailable."));
        return std::nullopt;
    }
    irrigation::core::Result<irrigation::core::ImageScaleResult> res;
    const auto st = service_->applyMutation(
        "Scale Raster Image",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            res = cadImportExportEngine_->scaleImageByTwoPoints(
                mutableProj, imageId, p1, p2, targetDistanceM);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message);
            }
            return irrigation::core::Status::success();
        });
    if (!st.ok() || !res.ok() || !res.value.has_value()) {
        const auto errCode = !st.ok() ? st.error : res.error;
        const std::string errMsg = !st.ok() ? st.message : res.message;
        setError(errCode, errMsg.empty() ? tr("Failed to scale raster image.")
                                         : QString::fromStdString(errMsg));
        return std::nullopt;
    }
    clearError();
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Scaled raster image (%1x)").arg(formatNumber(res.value->scaleFactor, 4)),
        kDefaultStatusMessageMs);
    return *res.value;
}

std::optional<irrigation::core::RepairReport> MainWindow::repairCurrentProject(
    const irrigation::core::RepairOptions& options) {
    if (!maintenanceEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("Project maintenance engine is unavailable."));
        return std::nullopt;
    }
    irrigation::core::Result<irrigation::core::RepairReport> res;
    const auto st = service_->applyMutation(
        "Repair Project",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            res = maintenanceEngine_->repairProject(mutableProj, options);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message);
            }
            return irrigation::core::Status::success();
        });
    if (!st.ok() || !res.ok() || !res.value.has_value()) {
        const auto errCode = !st.ok() ? st.error : res.error;
        const std::string errMsg = !st.ok() ? st.message : res.message;
        setError(errCode, errMsg.empty() ? tr("Failed to repair project.")
                                         : QString::fromStdString(errMsg));
        return std::nullopt;
    }
    clearError();
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Repair complete: %1 fix(es)").arg(res.value->totalFixes()),
        kDefaultStatusMessageMs);
    return *res.value;
}

std::optional<irrigation::core::RepairReport> MainWindow::repairProjectFileOnDisk(
    const QString& filePath,
    const irrigation::core::RepairOptions& options) {
    if (filePath.trimmed().isEmpty()) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("No project file path specified for repair."));
        return std::nullopt;
    }
    if (!maintenanceEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("Project maintenance engine is unavailable."));
        return std::nullopt;
    }
    const auto res = maintenanceEngine_->repairProjectFile(
        toFileSystemPath(filePath), options);
    if (!res.ok() || !res.value.has_value()) {
        setError(res.error, res.message.empty() ? tr("Failed to repair project file.")
                                                : QString::fromStdString(res.message));
        return std::nullopt;
    }
    clearError();
    statusBar()->showMessage(
        tr("Repaired %1: %2 fix(es)")
            .arg(QFileInfo(filePath).fileName())
            .arg(res.value->totalFixes()),
        kDefaultStatusMessageMs);
    return *res.value;
}

std::optional<irrigation::core::CompressReport> MainWindow::compressCurrentProject() {
    if (!maintenanceEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("Project maintenance engine is unavailable."));
        return std::nullopt;
    }
    irrigation::core::Result<irrigation::core::CompressReport> res;
    const auto st = service_->applyMutation(
        "Compress Project",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            res = maintenanceEngine_->compressProject(mutableProj);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message);
            }
            return irrigation::core::Status::success();
        });
    if (!st.ok() || !res.ok() || !res.value.has_value()) {
        const auto errCode = !st.ok() ? st.error : res.error;
        const std::string errMsg = !st.ok() ? st.message : res.message;
        setError(errCode, errMsg.empty() ? tr("Failed to compress project.")
                                         : QString::fromStdString(errMsg));
        return std::nullopt;
    }
    clearError();
    if (planViewport_) {
        planViewport_->clearSelection();
    }
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Compressed %1 entity ID(s)").arg(res.value->entitiesCompacted),
        kDefaultStatusMessageMs);
    return *res.value;
}

std::optional<irrigation::core::GeometryConversionResult>
MainWindow::convertSelectedLinesToPipes(
    const irrigation::core::GeometryConversionOptions& options) {
    if (!cadImportExportEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("CAD import/export engine is unavailable."));
        return std::nullopt;
    }
    const std::vector<irrigation::core::EntityId> selectedIds =
        planViewport_ ? planViewport_->selectedEntityIds()
                      : std::vector<irrigation::core::EntityId>{};
    if (selectedIds.empty()) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("Select one or more line entities to convert to pipes."));
        return std::nullopt;
    }
    irrigation::core::Result<irrigation::core::GeometryConversionResult> res;
    const auto st = service_->applyMutation(
        "Convert Lines to Pipes",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            res = cadImportExportEngine_->convertLinesToPipes(
                mutableProj, selectedIds, options);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message);
            }
            return irrigation::core::Status::success();
        });
    if (!st.ok() || !res.ok() || !res.value.has_value()) {
        const auto errCode = !st.ok() ? st.error : res.error;
        const std::string errMsg = !st.ok() ? st.message : res.message;
        setError(errCode, errMsg.empty() ? tr("Failed to convert lines to pipes.")
                                         : QString::fromStdString(errMsg));
        return std::nullopt;
    }
    clearError();
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Converted %1 line(s) to pipes (%2 skipped)")
            .arg(res.value->convertedCount)
            .arg(res.value->skippedCount),
        kDefaultStatusMessageMs);
    return *res.value;
}

std::optional<irrigation::core::GeometryConversionResult>
MainWindow::convertSelectedSymbolsToOutlets(
    const irrigation::core::GeometryConversionOptions& options) {
    if (!cadImportExportEngine_) {
        setError(irrigation::core::ErrorCode::NotImplemented,
                 tr("CAD import/export engine is unavailable."));
        return std::nullopt;
    }
    const std::vector<irrigation::core::EntityId> selectedIds =
        planViewport_ ? planViewport_->selectedEntityIds()
                      : std::vector<irrigation::core::EntityId>{};
    if (selectedIds.empty()) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("Select one or more point or symbol entities to convert to outlets."));
        return std::nullopt;
    }
    irrigation::core::Result<irrigation::core::GeometryConversionResult> res;
    const auto st = service_->applyMutation(
        "Convert Symbols to Outlets",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            res = cadImportExportEngine_->convertSymbolsToOutlets(
                mutableProj, selectedIds, options);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message);
            }
            return irrigation::core::Status::success();
        });
    if (!st.ok() || !res.ok() || !res.value.has_value()) {
        const auto errCode = !st.ok() ? st.error : res.error;
        const std::string errMsg = !st.ok() ? st.message : res.message;
        setError(errCode, errMsg.empty() ? tr("Failed to convert symbols to outlets.")
                                         : QString::fromStdString(errMsg));
        return std::nullopt;
    }
    clearError();
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Converted %1 symbol(s) to outlets (%2 skipped)")
            .arg(res.value->convertedCount)
            .arg(res.value->skippedCount),
        kDefaultStatusMessageMs);
    return *res.value;
}

CatalogEditorWindow* MainWindow::catalogEditorWindow() const {
    return catalogEditorWindow_;
}

QString MainWindow::lastError() const {
    return lastError_;
}

irrigation::core::ErrorCode MainWindow::lastErrorCode() const {
    return lastErrorCode_;
}

const irrigation::core::IProjectService& MainWindow::projectService() const {
    return *service_;
}

irrigation::ui::style::ThemeMode MainWindow::themeMode() const {
    return themeMode_;
}

bool MainWindow::maybeSave() {
    if (!service_->sessionState().dirty) {
        return true;
    }

    const QString displayName = sessionDisplayName();
    const QMessageBox::StandardButton choice = QMessageBox::warning(
        this,
        tr("Unsaved Changes"),
        tr("The project \"%1\" has unsaved changes.\nDo you want to save your changes?")
            .arg(displayName),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);

    if (choice == QMessageBox::Save) {
        onSaveTriggered();
        return !service_->sessionState().dirty;
    }
    if (choice == QMessageBox::Discard) {
        return true;
    }
    return false;
}

void MainWindow::closeEvent(QCloseEvent* event) {
    // The catalog editor is a child window with its own unsaved-changes
    // prompt; give it the chance to save (or veto the exit) first.
    if (catalogEditorWindow_ && catalogEditorWindow_->isVisible() &&
        !catalogEditorWindow_->close()) {
        event->ignore();
        return;
    }
    if (maybeSave()) {
        event->accept();
    } else {
        event->ignore();
    }
}

QString MainWindow::sessionDisplayName() const {
    const irrigation::core::ProjectSessionState state = service_->sessionState();
    if (state.filePath.has_value()) {
        // Decode from the native path (UTF-16 on Windows) rather than trusting
        // the narrow displayName string's encoding.
        const QString name = fromFileSystemPath(state.filePath->filename());
        if (!name.isEmpty()) {
            return name;
        }
    }
    return QString::fromUtf8(state.displayName);
}

QString MainWindow::lengthUnitSymbolText() const {
    return QString::fromUtf8(irrigation::core::lengthUnitSymbol(
        service_->currentProject().units.distance));
}

QStringList MainWindow::recentFiles() {
    QSettings settings(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
    return settings.value(kRecentFilesKey).toStringList();
}

void MainWindow::addRecentFile(const QString& filePath) {
    if (filePath.trimmed().isEmpty()) {
        return;
    }
    const QString absolute = QDir::cleanPath(QFileInfo(filePath).absoluteFilePath());
    QSettings settings(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
    QStringList files = settings.value(kRecentFilesKey).toStringList();
    files.erase(std::remove_if(files.begin(), files.end(),
                               [&](const QString& p) {
#if defined(_WIN32)
                                   return p.compare(absolute, Qt::CaseInsensitive) == 0;
#else
                                   return p == absolute;
#endif
                               }),
                files.end());
    files.prepend(absolute);
    while (files.size() > kMaxRecentFiles) {
        files.removeLast();
    }
    settings.setValue(kRecentFilesKey, files);
}

bool MainWindow::openRecentProject(const QString& filePath) {
    if (!maybeSave()) {
        return false;
    }
    if (!openProjectFile(filePath, irrigation::core::LoadOptions{})) {
        showInteractiveError(tr("Open Recent"), tr("Failed to open: %1").arg(filePath));
        return false;
    }
    addRecentFile(filePath);
    confirmUntrustedRasterPaths();
    return true;
}

void MainWindow::confirmUntrustedRasterPaths() {
    if (!planViewport_) {
        return;
    }
    QStringList paths;
    for (const QString& p : planViewport_->untrustedRasterPaths()) {
        if (!declinedRasterPaths_.contains(p)) {
            paths.push_back(p);
        }
    }
    if (paths.isEmpty()) {
        return;
    }
    if (askToLoadExternalImages(paths)) {
        planViewport_->approveRasterPaths(paths);
    } else {
        declinedRasterPaths_.append(paths);
    }
}

bool MainWindow::requestRasterImageApproval(irrigation::core::EntityId imageId) {
    if (!planViewport_) {
        return false;
    }
    const auto* ent = service_->currentProject().findEntity(imageId);
    const auto* raster = ent ? std::get_if<irrigation::core::RasterImageEntity>(ent) : nullptr;
    if (!raster) {
        return false;
    }
    const QString resolved = planViewport_->resolvedRasterPath(*raster);
    if (resolved.isEmpty()) {
        return false;
    }
    if (planViewport_->isRasterPathTrusted(resolved)) {
        return true;
    }
    if (!askToLoadExternalImages({resolved})) {
        if (!declinedRasterPaths_.contains(resolved)) {
            declinedRasterPaths_.push_back(resolved);
        }
        return false;
    }
    declinedRasterPaths_.removeAll(resolved);
    planViewport_->approveRasterPaths({resolved});
    return true;
}

bool MainWindow::askToLoadExternalImages(const QStringList& paths) {
    QStringList shown;
    for (const QString& p : paths) {
        shown.push_back(QDir::toNativeSeparators(p));
        if (shown.size() >= 10) {
            shown.push_back(tr("... and %1 more").arg(paths.size() - 10));
            break;
        }
    }
    const QMessageBox::StandardButton choice = QMessageBox::warning(
        this,
        tr("Load External Images?"),
        tr("This project references image files outside its project folder "
           "(network shares or other locations):\n\n%1\n\n"
           "Opening files on a network share can send your Windows credentials to "
           "that computer. Only load them if you trust where this project came from.\n\n"
           "Load these images?")
            .arg(shown.join(QLatin1Char('\n'))),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    return choice == QMessageBox::Yes;
}

void MainWindow::onNewTriggered() {
    if (!maybeSave()) {
        return;
    }

    const irrigation::core::UnitPreset preset = service_->sessionState().unitPreset;
    if (!newProjectAction(preset)) {
        showInteractiveError(tr("New Project Error"),
                             tr("Unable to create a new project."));
    }
}

void MainWindow::onOpenTriggered() {
    if (!maybeSave()) {
        return;
    }

    const QString filePath = QFileDialog::getOpenFileName(
        this, tr("Open Project"), QString(), projectFileFilter());
    if (filePath.isEmpty()) {
        return;
    }

    if (openProjectFile(filePath)) {
        addRecentFile(filePath);
        confirmUntrustedRasterPaths();
        return;
    }

    if (lastErrorCode_ == irrigation::core::ErrorCode::ReadOnlyFile) {
        const QMessageBox::StandardButton choice = QMessageBox::question(
            this,
            tr("Read-Only Project File"),
            tr("The file is read-only. Open it in read-only mode?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (choice == QMessageBox::Yes) {
            irrigation::core::LoadOptions readOnlyOptions;
            readOnlyOptions.allowReadOnlyOpen = true;
            if (!openProjectFile(filePath, readOnlyOptions)) {
                showInteractiveError(tr("Open Project Error"),
                                     tr("Unable to open the project file."));
            } else {
                addRecentFile(filePath);
                confirmUntrustedRasterPaths();
            }
        }
        return;
    }

    showInteractiveError(tr("Open Project Error"),
                         tr("Unable to open the project file."));
}

void MainWindow::onSaveTriggered() {
    if (!service_->sessionState().filePath.has_value()) {
        onSaveAsTriggered();
        return;
    }

    if (!saveCurrentProject()) {
        showInteractiveError(tr("Save Project Error"),
                             tr("Unable to save the project file."));
    }
}

void MainWindow::onSaveAsTriggered() {
    const QString ext = QString::fromUtf8(irrigation::core::kProjectFileExtension);
    QString defaultName = sessionDisplayName();
    if (!defaultName.endsWith(ext, Qt::CaseInsensitive)) {
        defaultName += ext;
    }

    QString filePath = QFileDialog::getSaveFileName(
        this, tr("Save Project As"), defaultName, projectFileFilter());
    if (filePath.isEmpty()) {
        return;
    }

    if (QFileInfo(filePath).suffix().isEmpty()) {
        filePath += ext;
    }

    if (!saveProjectToFile(filePath)) {
        showInteractiveError(tr("Save Project Error"),
                             tr("Unable to save the project file."));
        return;
    }
    addRecentFile(filePath);
    // Images that were visible stay approved across the folder change; ask
    // about anything that only became external through the new location.
    confirmUntrustedRasterPaths();
}

void MainWindow::invalidateHydraulicResults() {
    hydraulicSnapshot_.reset();
    lastDesignReport_.reset();
    lastFittingReport_.reset();
    if (planViewport_) {
        planViewport_->clearConnectivityMarks();
        planViewport_->clearZeroFlowPipeIds();
        planViewport_->clearPressureLimitMarkers();
    }
}

void MainWindow::resetUiSettingsToDefaults() {
    labelSettings_ = irrigation::core::LabelSettings::createDefaults();
    if (plotLayoutEngine_) {
        activePlotTemplate_ = plotLayoutEngine_->createDefaultTemplate(
            irrigation::core::PaperSize::A3,
            irrigation::core::PageOrientation::Landscape);
    } else {
        activePlotTemplate_ = irrigation::core::PlotTemplate{};
    }
    importExportSettings_ = irrigation::core::ImportExportSettings{};
    pressureMarkerSettings_ = irrigation::core::PressureLimitMarkerSettings{};
    costingReportOptions_ = irrigation::core::CostingReportOptions{};
    if (planViewport_) {
        planViewport_->setPressureLimitMarkerSettings(pressureMarkerSettings_);
    }
}

namespace {

QJsonObject colorToJson(const irrigation::core::ColorRgba& c) {
    QJsonObject o;
    o.insert(QStringLiteral("a"), c.a);
    o.insert(QStringLiteral("b"), c.b);
    o.insert(QStringLiteral("g"), c.g);
    o.insert(QStringLiteral("r"), c.r);
    return o;
}

irrigation::core::ColorRgba colorFromJson(const QJsonValue& v,
                                          const irrigation::core::ColorRgba& fallback) {
    if (!v.isObject()) return fallback;
    const QJsonObject o = v.toObject();
    irrigation::core::ColorRgba c = fallback;
    if (o.contains(QStringLiteral("r"))) c.r = static_cast<std::uint8_t>(std::clamp(o.value(QStringLiteral("r")).toInt(c.r), 0, 255));
    if (o.contains(QStringLiteral("g"))) c.g = static_cast<std::uint8_t>(std::clamp(o.value(QStringLiteral("g")).toInt(c.g), 0, 255));
    if (o.contains(QStringLiteral("b"))) c.b = static_cast<std::uint8_t>(std::clamp(o.value(QStringLiteral("b")).toInt(c.b), 0, 255));
    if (o.contains(QStringLiteral("a"))) c.a = static_cast<std::uint8_t>(std::clamp(o.value(QStringLiteral("a")).toInt(c.a), 0, 255));
    return c;
}

QJsonObject plotRectToJson(const irrigation::core::PlotRectMm& r) {
    QJsonObject o;
    o.insert(QStringLiteral("heightMm"), r.heightMm);
    o.insert(QStringLiteral("widthMm"), r.widthMm);
    o.insert(QStringLiteral("xMm"), r.xMm);
    o.insert(QStringLiteral("yMm"), r.yMm);
    return o;
}

irrigation::core::PlotRectMm plotRectFromJson(const QJsonValue& v,
                                              const irrigation::core::PlotRectMm& fallback) {
    if (!v.isObject()) return fallback;
    const QJsonObject o = v.toObject();
    irrigation::core::PlotRectMm r = fallback;
    r.xMm = o.value(QStringLiteral("xMm")).toDouble(r.xMm);
    r.yMm = o.value(QStringLiteral("yMm")).toDouble(r.yMm);
    r.widthMm = o.value(QStringLiteral("widthMm")).toDouble(r.widthMm);
    r.heightMm = o.value(QStringLiteral("heightMm")).toDouble(r.heightMm);
    return r;
}

}  // namespace

QString MainWindow::serializeUiSettingsJson() const {
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);

    // labelSettings
    {
        QJsonObject ls;
        ls.insert(QStringLiteral("checkLabelLength"), labelSettings_.checkLabelLength);
        ls.insert(QStringLiteral("combineAngleToleranceDeg"), labelSettings_.combineAngleToleranceDeg);
        ls.insert(QStringLiteral("combinePipeLabels"), labelSettings_.combinePipeLabels);
        ls.insert(QStringLiteral("moveToleranceM"), labelSettings_.moveToleranceM);
        QJsonArray rulesArr;
        for (const auto& rule : labelSettings_.rules) {
            QJsonObject ro;
            ro.insert(QStringLiteral("backgroundFill"), rule.backgroundFill);
            ro.insert(QStringLiteral("border"), rule.border);
            ro.insert(QStringLiteral("color"), colorToJson(rule.color));
            ro.insert(QStringLiteral("enabled"), rule.enabled);
            ro.insert(QStringLiteral("layer"), QString::fromStdString(rule.layer));
            ro.insert(QStringLiteral("targetType"), static_cast<int>(rule.targetType));
            ro.insert(QStringLiteral("templateText"), QString::fromStdString(rule.templateText));
            ro.insert(QStringLiteral("textHeightM"), rule.textHeightM);
            rulesArr.append(ro);
        }
        ls.insert(QStringLiteral("rules"), rulesArr);
        root.insert(QStringLiteral("labelSettings"), ls);
    }

    // activePlotTemplate
    {
        QJsonObject pt;
        pt.insert(QStringLiteral("activeAreaMm"), plotRectToJson(activePlotTemplate_.activeAreaMm));
        pt.insert(QStringLiteral("keepFills"), activePlotTemplate_.keepFills);
        pt.insert(QStringLiteral("name"), QString::fromStdString(activePlotTemplate_.name));
        pt.insert(QStringLiteral("orientation"), static_cast<int>(activePlotTemplate_.orientation));
        pt.insert(QStringLiteral("paperSize"), static_cast<int>(activePlotTemplate_.paperSize));
        QJsonArray legendsArr;
        for (const auto& lg : activePlotTemplate_.legends) {
            QJsonObject lo;
            lo.insert(QStringLiteral("betweenLineSpacingPct"), lg.betweenLineSpacingPct);
            lo.insert(QStringLiteral("boundsMm"), plotRectToJson(lg.boundsMm));
            lo.insert(QStringLiteral("kind"), static_cast<int>(lg.kind));
            lo.insert(QStringLiteral("order"), static_cast<int>(lg.order));
            lo.insert(QStringLiteral("title"), QString::fromStdString(lg.title));
            legendsArr.append(lo);
        }
        pt.insert(QStringLiteral("legends"), legendsArr);
        QJsonArray tbArr;
        for (const auto& tf : activePlotTemplate_.titleBlockFields) {
            QJsonObject to;
            to.insert(QStringLiteral("boundsMm"), plotRectToJson(tf.boundsMm));
            to.insert(QStringLiteral("fontHeightMm"), tf.fontHeightMm);
            to.insert(QStringLiteral("key"), QString::fromStdString(tf.key));
            to.insert(QStringLiteral("templateText"), QString::fromStdString(tf.templateText));
            tbArr.append(to);
        }
        pt.insert(QStringLiteral("titleBlockFields"), tbArr);
        QJsonArray fillsArr;
        for (const auto& f : activePlotTemplate_.maskingFillsMm) {
            fillsArr.append(plotRectToJson(f));
        }
        pt.insert(QStringLiteral("maskingFillsMm"), fillsArr);
        root.insert(QStringLiteral("activePlotTemplate"), pt);
    }

    // importExportSettings
    {
        QJsonObject ie;
        ie.insert(QStringLiteral("csvGroupedById"), importExportSettings_.csvGroupedById);
        ie.insert(QStringLiteral("defaultContourHeightM"), importExportSettings_.defaultContourHeightM);
        ie.insert(QStringLiteral("contourSimplifyToleranceM"), importExportSettings_.contourSimplifyToleranceM);
        ie.insert(QStringLiteral("defaultLayer"), QString::fromStdString(importExportSettings_.defaultLayer));
        ie.insert(QStringLiteral("elevationAttributeField"), QString::fromStdString(importExportSettings_.elevationAttributeField));
        ie.insert(QStringLiteral("forcedUtmZone"), importExportSettings_.forcedUtmZone);
        ie.insert(QStringLiteral("importAsContours"), importExportSettings_.importAsContours);
        ie.insert(QStringLiteral("isGeographicLatLon"), importExportSettings_.isGeographicLatLon);
        ie.insert(QStringLiteral("labelAttributeField"), QString::fromStdString(importExportSettings_.labelAttributeField));
        ie.insert(QStringLiteral("layerAttributeField"), QString::fromStdString(importExportSettings_.layerAttributeField));
        ie.insert(QStringLiteral("sourceUnit"), static_cast<int>(importExportSettings_.sourceUnit));
        ie.insert(QStringLiteral("xrefConvertToNative"), importExportSettings_.xrefConvertToNative);
        ie.insert(QStringLiteral("symbolScalePlacement"), importExportSettings_.symbolScalePlacement);
        ie.insert(QStringLiteral("importIgnoreFontMap"), importExportSettings_.importIgnoreFontMap);
        ie.insert(QStringLiteral("importDefaultFont"), QString::fromStdString(importExportSettings_.importDefaultFont));
        ie.insert(QStringLiteral("importPaperSpace"), importExportSettings_.importPaperSpace);
        ie.insert(QStringLiteral("exportUnit"), static_cast<int>(importExportSettings_.exportUnit));
        ie.insert(QStringLiteral("exportCadVersion"), importExportSettings_.exportCadVersion);
        ie.insert(QStringLiteral("exportIgnoreFontMap"), importExportSettings_.exportIgnoreFontMap);
        ie.insert(QStringLiteral("exportDefaultFont"), QString::fromStdString(importExportSettings_.exportDefaultFont));
        ie.insert(QStringLiteral("importColorCustom"), importExportSettings_.importColorCustom);
        ie.insert(QStringLiteral("importColorMapName"), QString::fromStdString(importExportSettings_.importColorMapName));
        ie.insert(QStringLiteral("importUseLinewidthMapping"), importExportSettings_.importUseLinewidthMapping);
        ie.insert(QStringLiteral("importSingleColor"), importExportSettings_.importSingleColor);
        ie.insert(QStringLiteral("importSingleColorIndex"), importExportSettings_.importSingleColorIndex);
        ie.insert(QStringLiteral("exportColorCustom"), importExportSettings_.exportColorCustom);
        ie.insert(QStringLiteral("exportColorMapName"), QString::fromStdString(importExportSettings_.exportColorMapName));
        ie.insert(QStringLiteral("exportLinewidthToColorOnly"), importExportSettings_.exportLinewidthToColorOnly);
        {
            QJsonObject efm;
            for (const auto& [k, v] : importExportSettings_.exportFontMap) {
                efm.insert(QString::fromStdString(k), QString::fromStdString(v));
            }
            ie.insert(QStringLiteral("exportFontMap"), efm);
        }
        QJsonObject fm;
        for (const auto& [k, v] : importExportSettings_.fontMap) {
            fm.insert(QString::fromStdString(k), QString::fromStdString(v));
        }
        ie.insert(QStringLiteral("fontMap"), fm);
        QJsonObject cm;
        for (const auto& [k, v] : importExportSettings_.colorMap) {
            cm.insert(QString::number(k), colorToJson(v));
        }
        ie.insert(QStringLiteral("colorMap"), cm);
        root.insert(QStringLiteral("importExportSettings"), ie);
    }

    // pressureMarkerSettings
    {
        QJsonObject pm;
        pm.insert(QStringLiteral("backgroundColor"), colorToJson(pressureMarkerSettings_.backgroundColor));
        pm.insert(QStringLiteral("fillBackground"), pressureMarkerSettings_.fillBackground);
        pm.insert(QStringLiteral("maxMarkerColor"), colorToJson(pressureMarkerSettings_.maxMarkerColor));
        pm.insert(QStringLiteral("minMarkerColor"), colorToJson(pressureMarkerSettings_.minMarkerColor));
        pm.insert(QStringLiteral("offsetWorldM"), pressureMarkerSettings_.offsetWorldM);
        pm.insert(QStringLiteral("showBorder"), pressureMarkerSettings_.showBorder);
        pm.insert(QStringLiteral("targetLayer"), QString::fromStdString(pressureMarkerSettings_.targetLayer));
        pm.insert(QStringLiteral("printerPageLength"), pressureMarkerSettings_.printerPageLength);
        pm.insert(QStringLiteral("borderType"), QString::fromStdString(pressureMarkerSettings_.borderType));
        pm.insert(QStringLiteral("showMinPressure"), pressureMarkerSettings_.showMinPressure);
        pm.insert(QStringLiteral("showMaxPressure"), pressureMarkerSettings_.showMaxPressure);
        pm.insert(QStringLiteral("symbolSize"), pressureMarkerSettings_.symbolSize);
        root.insert(QStringLiteral("pressureMarkerSettings"), pm);
    }

    // costingReportOptions
    {
        QJsonObject co;
        co.insert(QStringLiteral("expandUsageXAssemblies"), costingReportOptions_.expandUsageXAssemblies);
        co.insert(QStringLiteral("includeFittingSelectionErrors"), costingReportOptions_.includeFittingSelectionErrors);
        co.insert(QStringLiteral("includeElectrical"), costingReportOptions_.includeElectrical);
        co.insert(QStringLiteral("includeFittings"), costingReportOptions_.includeFittings);
        co.insert(QStringLiteral("includeMiscellaneous"), costingReportOptions_.includeMiscellaneous);
        co.insert(QStringLiteral("includeNozzles"), costingReportOptions_.includeNozzles);
        co.insert(QStringLiteral("includeOtherHydraulics"), costingReportOptions_.includeOtherHydraulics);
        co.insert(QStringLiteral("includeOutletConnectors"), costingReportOptions_.includeOutletConnectors);
        co.insert(QStringLiteral("includeOutlets"), costingReportOptions_.includeOutlets);
        co.insert(QStringLiteral("includePipes"), costingReportOptions_.includePipes);
        co.insert(QStringLiteral("includePumps"), costingReportOptions_.includePumps);
        co.insert(QStringLiteral("includeValves"), costingReportOptions_.includeValves);
        root.insert(QStringLiteral("costingReportOptions"), co);
    }

    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

void MainWindow::restoreUiSettingsJson(const std::string& jsonText) {
    if (jsonText.empty()) {
        return;
    }
    QJsonParseError parseErr{};
    const QJsonDocument doc = QJsonDocument::fromJson(
        QByteArray::fromStdString(jsonText), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        return;
    }
    const QJsonObject root = doc.object();

    if (const QJsonValue v = root.value(QStringLiteral("labelSettings")); v.isObject()) {
        const QJsonObject o = v.toObject();
        labelSettings_.combinePipeLabels =
            o.value(QStringLiteral("combinePipeLabels")).toBool(labelSettings_.combinePipeLabels);
        labelSettings_.combineAngleToleranceDeg =
            o.value(QStringLiteral("combineAngleToleranceDeg")).toDouble(labelSettings_.combineAngleToleranceDeg);
        labelSettings_.checkLabelLength =
            o.value(QStringLiteral("checkLabelLength")).toBool(labelSettings_.checkLabelLength);
        labelSettings_.moveToleranceM =
            o.value(QStringLiteral("moveToleranceM")).toDouble(labelSettings_.moveToleranceM);
        if (const QJsonValue rv = o.value(QStringLiteral("rules")); rv.isArray()) {
            std::vector<irrigation::core::LabelRule> parsedRules;
            for (const QJsonValue& item : rv.toArray()) {
                if (!item.isObject()) continue;
                const QJsonObject ro = item.toObject();
                irrigation::core::LabelRule rule;
                rule.targetType = static_cast<irrigation::core::EntityType>(
                    ro.value(QStringLiteral("targetType")).toInt(static_cast<int>(rule.targetType)));
                rule.enabled = ro.value(QStringLiteral("enabled")).toBool(rule.enabled);
                rule.templateText = ro.value(QStringLiteral("templateText")).toString().toStdString();
                rule.layer = ro.value(QStringLiteral("layer")).toString().toStdString();
                rule.textHeightM = ro.value(QStringLiteral("textHeightM")).toDouble(rule.textHeightM);
                rule.color = colorFromJson(ro.value(QStringLiteral("color")), rule.color);
                rule.backgroundFill = ro.value(QStringLiteral("backgroundFill")).toBool(rule.backgroundFill);
                rule.border = ro.value(QStringLiteral("border")).toBool(rule.border);
                parsedRules.push_back(std::move(rule));
            }
            labelSettings_.rules = std::move(parsedRules);
        }
    }

    if (const QJsonValue v = root.value(QStringLiteral("activePlotTemplate")); v.isObject()) {
        const QJsonObject o = v.toObject();
        activePlotTemplate_.name =
            o.value(QStringLiteral("name")).toString(QString::fromStdString(activePlotTemplate_.name)).toStdString();
        activePlotTemplate_.paperSize = static_cast<irrigation::core::PaperSize>(
            o.value(QStringLiteral("paperSize")).toInt(static_cast<int>(activePlotTemplate_.paperSize)));
        activePlotTemplate_.orientation = static_cast<irrigation::core::PageOrientation>(
            o.value(QStringLiteral("orientation")).toInt(static_cast<int>(activePlotTemplate_.orientation)));
        activePlotTemplate_.activeAreaMm =
            plotRectFromJson(o.value(QStringLiteral("activeAreaMm")), activePlotTemplate_.activeAreaMm);
        activePlotTemplate_.keepFills =
            o.value(QStringLiteral("keepFills")).toBool(activePlotTemplate_.keepFills);
        if (const QJsonValue lv = o.value(QStringLiteral("legends")); lv.isArray()) {
            std::vector<irrigation::core::LegendSpec> legends;
            for (const QJsonValue& item : lv.toArray()) {
                if (!item.isObject()) continue;
                const QJsonObject lo = item.toObject();
                irrigation::core::LegendSpec lg;
                lg.kind = static_cast<irrigation::core::LegendKind>(
                    lo.value(QStringLiteral("kind")).toInt(static_cast<int>(lg.kind)));
                lg.order = static_cast<irrigation::core::LegendOrder>(
                    lo.value(QStringLiteral("order")).toInt(static_cast<int>(lg.order)));
                lg.betweenLineSpacingPct = lo.value(QStringLiteral("betweenLineSpacingPct")).toDouble(lg.betweenLineSpacingPct);
                lg.boundsMm = plotRectFromJson(lo.value(QStringLiteral("boundsMm")), lg.boundsMm);
                lg.title = lo.value(QStringLiteral("title")).toString().toStdString();
                legends.push_back(std::move(lg));
            }
            activePlotTemplate_.legends = std::move(legends);
        }
        if (const QJsonValue tv = o.value(QStringLiteral("titleBlockFields")); tv.isArray()) {
            std::vector<irrigation::core::TitleBlockField> fields;
            for (const QJsonValue& item : tv.toArray()) {
                if (!item.isObject()) continue;
                const QJsonObject to = item.toObject();
                irrigation::core::TitleBlockField tf;
                tf.key = to.value(QStringLiteral("key")).toString().toStdString();
                tf.templateText = to.value(QStringLiteral("templateText")).toString().toStdString();
                tf.boundsMm = plotRectFromJson(to.value(QStringLiteral("boundsMm")), tf.boundsMm);
                tf.fontHeightMm = to.value(QStringLiteral("fontHeightMm")).toDouble(tf.fontHeightMm);
                fields.push_back(std::move(tf));
            }
            activePlotTemplate_.titleBlockFields = std::move(fields);
        }
        if (const QJsonValue fv = o.value(QStringLiteral("maskingFillsMm")); fv.isArray()) {
            std::vector<irrigation::core::PlotRectMm> fills;
            for (const QJsonValue& item : fv.toArray()) {
                if (!item.isObject()) continue;
                fills.push_back(plotRectFromJson(item, {}));
            }
            activePlotTemplate_.maskingFillsMm = std::move(fills);
        }
    }

    if (const QJsonValue v = root.value(QStringLiteral("importExportSettings")); v.isObject()) {
        const QJsonObject o = v.toObject();
        importExportSettings_.sourceUnit = static_cast<irrigation::core::LengthUnit>(
            o.value(QStringLiteral("sourceUnit")).toInt(static_cast<int>(importExportSettings_.sourceUnit)));
        importExportSettings_.importAsContours =
            o.value(QStringLiteral("importAsContours")).toBool(importExportSettings_.importAsContours);
        importExportSettings_.isGeographicLatLon =
            o.value(QStringLiteral("isGeographicLatLon")).toBool(importExportSettings_.isGeographicLatLon);
        importExportSettings_.forcedUtmZone =
            o.value(QStringLiteral("forcedUtmZone")).toInt(importExportSettings_.forcedUtmZone);
        importExportSettings_.defaultLayer =
            o.value(QStringLiteral("defaultLayer")).toString(QString::fromStdString(importExportSettings_.defaultLayer)).toStdString();
        importExportSettings_.elevationAttributeField =
            o.value(QStringLiteral("elevationAttributeField")).toString(QString::fromStdString(importExportSettings_.elevationAttributeField)).toStdString();
        importExportSettings_.layerAttributeField =
            o.value(QStringLiteral("layerAttributeField")).toString(QString::fromStdString(importExportSettings_.layerAttributeField)).toStdString();
        importExportSettings_.labelAttributeField =
            o.value(QStringLiteral("labelAttributeField")).toString(QString::fromStdString(importExportSettings_.labelAttributeField)).toStdString();
        importExportSettings_.csvGroupedById =
            o.value(QStringLiteral("csvGroupedById")).toBool(importExportSettings_.csvGroupedById);
        auto& ies = importExportSettings_;
        ies.xrefConvertToNative = o.value(QStringLiteral("xrefConvertToNative")).toBool(ies.xrefConvertToNative);
        ies.symbolScalePlacement = o.value(QStringLiteral("symbolScalePlacement")).toBool(ies.symbolScalePlacement);
        ies.importIgnoreFontMap = o.value(QStringLiteral("importIgnoreFontMap")).toBool(ies.importIgnoreFontMap);
        ies.importDefaultFont = o.value(QStringLiteral("importDefaultFont")).toString(QString::fromStdString(ies.importDefaultFont)).toStdString();
        ies.importPaperSpace = o.value(QStringLiteral("importPaperSpace")).toBool(ies.importPaperSpace);
        ies.exportUnit = static_cast<irrigation::core::LengthUnit>(
            o.value(QStringLiteral("exportUnit")).toInt(static_cast<int>(ies.exportUnit)));
        ies.exportCadVersion = o.value(QStringLiteral("exportCadVersion")).toInt(ies.exportCadVersion);
        ies.exportIgnoreFontMap = o.value(QStringLiteral("exportIgnoreFontMap")).toBool(ies.exportIgnoreFontMap);
        ies.exportDefaultFont = o.value(QStringLiteral("exportDefaultFont")).toString(QString::fromStdString(ies.exportDefaultFont)).toStdString();
        ies.importColorCustom = o.value(QStringLiteral("importColorCustom")).toBool(ies.importColorCustom);
        ies.importColorMapName = o.value(QStringLiteral("importColorMapName")).toString(QString::fromStdString(ies.importColorMapName)).toStdString();
        ies.importUseLinewidthMapping = o.value(QStringLiteral("importUseLinewidthMapping")).toBool(ies.importUseLinewidthMapping);
        ies.importSingleColor = o.value(QStringLiteral("importSingleColor")).toBool(ies.importSingleColor);
        ies.importSingleColorIndex = o.value(QStringLiteral("importSingleColorIndex")).toInt(ies.importSingleColorIndex);
        ies.exportColorCustom = o.value(QStringLiteral("exportColorCustom")).toBool(ies.exportColorCustom);
        ies.exportColorMapName = o.value(QStringLiteral("exportColorMapName")).toString(QString::fromStdString(ies.exportColorMapName)).toStdString();
        ies.exportLinewidthToColorOnly = o.value(QStringLiteral("exportLinewidthToColorOnly")).toBool(ies.exportLinewidthToColorOnly);
        ies.exportFontMap.clear();
        {
            const QJsonObject efm = o.value(QStringLiteral("exportFontMap")).toObject();
            for (auto it = efm.begin(); it != efm.end(); ++it) {
                ies.exportFontMap[it.key().toStdString()] = it.value().toString().toStdString();
            }
        }
        importExportSettings_.defaultContourHeightM =
            o.value(QStringLiteral("defaultContourHeightM")).toDouble(importExportSettings_.defaultContourHeightM);
        importExportSettings_.contourSimplifyToleranceM = std::max(
            0.0, o.value(QStringLiteral("contourSimplifyToleranceM"))
                     .toDouble(importExportSettings_.contourSimplifyToleranceM));
        if (const QJsonValue fmv = o.value(QStringLiteral("fontMap")); fmv.isObject()) {
            importExportSettings_.fontMap.clear();
            const QJsonObject fmo = fmv.toObject();
            for (auto it = fmo.begin(); it != fmo.end(); ++it) {
                importExportSettings_.fontMap[it.key().toStdString()] = it.value().toString().toStdString();
            }
        }
        if (const QJsonValue cmv = o.value(QStringLiteral("colorMap")); cmv.isObject()) {
            importExportSettings_.colorMap.clear();
            const QJsonObject cmo = cmv.toObject();
            for (auto it = cmo.begin(); it != cmo.end(); ++it) {
                bool ok = false;
                const int key = it.key().toInt(&ok);
                if (ok) {
                    importExportSettings_.colorMap[key] = colorFromJson(it.value(), {});
                }
            }
        }
    }

    if (const QJsonValue v = root.value(QStringLiteral("pressureMarkerSettings")); v.isObject()) {
        const QJsonObject o = v.toObject();
        pressureMarkerSettings_.showBorder =
            o.value(QStringLiteral("showBorder")).toBool(pressureMarkerSettings_.showBorder);
        pressureMarkerSettings_.fillBackground =
            o.value(QStringLiteral("fillBackground")).toBool(pressureMarkerSettings_.fillBackground);
        pressureMarkerSettings_.minMarkerColor =
            colorFromJson(o.value(QStringLiteral("minMarkerColor")), pressureMarkerSettings_.minMarkerColor);
        pressureMarkerSettings_.maxMarkerColor =
            colorFromJson(o.value(QStringLiteral("maxMarkerColor")), pressureMarkerSettings_.maxMarkerColor);
        pressureMarkerSettings_.backgroundColor =
            colorFromJson(o.value(QStringLiteral("backgroundColor")), pressureMarkerSettings_.backgroundColor);
        pressureMarkerSettings_.targetLayer =
            o.value(QStringLiteral("targetLayer")).toString(QString::fromStdString(pressureMarkerSettings_.targetLayer)).toStdString();
        pressureMarkerSettings_.offsetWorldM =
            o.value(QStringLiteral("offsetWorldM")).toDouble(pressureMarkerSettings_.offsetWorldM);
        pressureMarkerSettings_.printerPageLength =
            o.value(QStringLiteral("printerPageLength")).toInt(pressureMarkerSettings_.printerPageLength);
        pressureMarkerSettings_.borderType =
            o.value(QStringLiteral("borderType")).toString(QString::fromStdString(pressureMarkerSettings_.borderType)).toStdString();
        pressureMarkerSettings_.showMinPressure =
            o.value(QStringLiteral("showMinPressure")).toBool(pressureMarkerSettings_.showMinPressure);
        pressureMarkerSettings_.showMaxPressure =
            o.value(QStringLiteral("showMaxPressure")).toBool(pressureMarkerSettings_.showMaxPressure);
        pressureMarkerSettings_.symbolSize =
            o.value(QStringLiteral("symbolSize")).toInt(pressureMarkerSettings_.symbolSize);
        if (planViewport_) {
            planViewport_->setPressureLimitMarkerSettings(pressureMarkerSettings_);
        }
    }

    if (const QJsonValue v = root.value(QStringLiteral("costingReportOptions")); v.isObject()) {
        const QJsonObject o = v.toObject();
        costingReportOptions_.includePipes =
            o.value(QStringLiteral("includePipes")).toBool(costingReportOptions_.includePipes);
        costingReportOptions_.includeValves =
            o.value(QStringLiteral("includeValves")).toBool(costingReportOptions_.includeValves);
        costingReportOptions_.includeOtherHydraulics =
            o.value(QStringLiteral("includeOtherHydraulics")).toBool(costingReportOptions_.includeOtherHydraulics);
        costingReportOptions_.includePumps =
            o.value(QStringLiteral("includePumps")).toBool(costingReportOptions_.includePumps);
        costingReportOptions_.includeOutlets =
            o.value(QStringLiteral("includeOutlets")).toBool(costingReportOptions_.includeOutlets);
        costingReportOptions_.includeNozzles =
            o.value(QStringLiteral("includeNozzles")).toBool(costingReportOptions_.includeNozzles);
        costingReportOptions_.includeOutletConnectors =
            o.value(QStringLiteral("includeOutletConnectors")).toBool(costingReportOptions_.includeOutletConnectors);
        costingReportOptions_.includeFittings =
            o.value(QStringLiteral("includeFittings")).toBool(costingReportOptions_.includeFittings);
        costingReportOptions_.includeElectrical =
            o.value(QStringLiteral("includeElectrical")).toBool(costingReportOptions_.includeElectrical);
        costingReportOptions_.includeMiscellaneous =
            o.value(QStringLiteral("includeMiscellaneous")).toBool(costingReportOptions_.includeMiscellaneous);
        costingReportOptions_.includeFittingSelectionErrors =
            o.value(QStringLiteral("includeFittingSelectionErrors")).toBool(costingReportOptions_.includeFittingSelectionErrors);
        costingReportOptions_.expandUsageXAssemblies =
            o.value(QStringLiteral("expandUsageXAssemblies")).toBool(costingReportOptions_.expandUsageXAssemblies);
    }
}

void MainWindow::syncPersistedUiSettingsToProject() {
    // All setters commit immediately, so at save time there is normally
    // nothing left to write (and in particular no hidden undo entry is
    // created). This only catches a change that bypassed the setters.
    (void)commitUiSettingsChange(tr("Update Project Settings"));
}

bool MainWindow::commitUiSettingsChange(const QString& undoLabel) {
    if (!service_ || adoptingProjectUiSettings_) {
        return true;
    }
    const std::string json = serializeUiSettingsJson().toStdString();
    if (json == syncedUiSettingsJson_) {
        return true;  // Semantically unchanged; keep the project untouched.
    }
    const std::string prevProjectJson = syncedProjectUiJson_;
    const std::string prevUiJson = syncedUiSettingsJson_;
    // Update the trackers first so the content-changed observer does not
    // mistake our own write for an undo/redo of the settings.
    syncedProjectUiJson_ = json;
    syncedUiSettingsJson_ = json;
    const auto st = service_->applyMutation(
        undoLabel.toStdString(),
        [&json](irrigation::core::Project& p) -> irrigation::core::Status {
            p.persistedUiSettingsJson = json;
            return irrigation::core::Status::success();
        });
    if (!st.ok()) {
        syncedProjectUiJson_ = prevProjectJson;
        syncedUiSettingsJson_ = prevUiJson;
        setError(st.error, formatStatusMessage(st, tr("Failed to store the settings in the project.")));
        return false;
    }
    setWindowModified(service_->sessionState().dirty);
    refreshUndoRedoActions();
    return true;
}

void MainWindow::adoptProjectUiSettings() {
    const std::string json = service_ ? service_->currentProject().persistedUiSettingsJson
                                      : std::string{};
    const bool wasAdopting = adoptingProjectUiSettings_;
    adoptingProjectUiSettings_ = true;
    resetUiSettingsToDefaults();
    restoreUiSettingsJson(json);
    adoptingProjectUiSettings_ = wasAdopting;
    syncedProjectUiJson_ = json;
    syncedUiSettingsJson_ = serializeUiSettingsJson().toStdString();
}

void MainWindow::onProjectContentChanged() {
    if (!service_) {
        return;
    }
    const auto& project = service_->currentProject();
    // Undo / redo (or any other mutation) may have swapped the persisted UI
    // settings: bring the in-memory copies back in line with the project.
    if (!adoptingProjectUiSettings_ && project.persistedUiSettingsJson != syncedProjectUiJson_) {
        adoptProjectUiSettings();
    }
    // Design / fitting results describe the network they were computed on.
    if (!suppressHydraulicInvalidation_ && hydraulicSnapshot_ &&
        !(captureHydraulicState(project) == hydraulicSnapshot_->data)) {
        invalidateHydraulicResults();
        statusBar()->showMessage(
            tr("Network changed: hydraulic design results cleared - run the design again."),
            kDefaultStatusMessageMs);
    }
}

void MainWindow::captureHydraulicSnapshot() {
    if (!service_) {
        return;
    }
    hydraulicSnapshot_ = std::make_unique<HydraulicStateSnapshot>();
    hydraulicSnapshot_->data = captureHydraulicState(service_->currentProject());
}

const irrigation::core::LabelSettings& MainWindow::labelSettings() const {
    return labelSettings_;
}

const irrigation::core::PlotTemplate& MainWindow::activePlotTemplate() const {
    return activePlotTemplate_;
}

const irrigation::core::ImportExportSettings& MainWindow::importExportSettings() const {
    return importExportSettings_;
}

const irrigation::core::PressureLimitMarkerSettings& MainWindow::pressureMarkerSettings() const {
    return pressureMarkerSettings_;
}

const irrigation::core::CostingReportOptions& MainWindow::costingReportOptions() const {
    return costingReportOptions_;
}

// The per-project workflow settings live in MainWindow members but are
// persisted in Project::persistedUiSettingsJson. Every change is written to
// the project immediately as a normal, labelled undo step so that the project
// becomes dirty (unsaved-changes prompt) and Undo restores the old values.
void MainWindow::setLabelSettings(const irrigation::core::LabelSettings& settings) {
    labelSettings_ = settings;
    (void)commitUiSettingsChange(tr("Change Label Settings"));
}

void MainWindow::setActivePlotTemplate(const irrigation::core::PlotTemplate& tpl) {
    activePlotTemplate_ = tpl;
    (void)commitUiSettingsChange(tr("Change Plot Template"));
}

void MainWindow::setImportExportSettings(const irrigation::core::ImportExportSettings& settings) {
    importExportSettings_ = settings;
    (void)commitUiSettingsChange(tr("Change Import/Export Settings"));
}

void MainWindow::setPressureMarkerSettings(
    const irrigation::core::PressureLimitMarkerSettings& settings) {
    pressureMarkerSettings_ = settings;
    if (planViewport_) {
        planViewport_->setPressureLimitMarkerSettings(pressureMarkerSettings_);
    }
    (void)commitUiSettingsChange(tr("Change Report Marker Settings"));
}

void MainWindow::setCostingReportOptions(const irrigation::core::CostingReportOptions& options) {
    costingReportOptions_ = options;
    (void)commitUiSettingsChange(tr("Change Costing Report Options"));
}

void MainWindow::onUndoTriggered() {
    const auto st = service_->undo();
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Nothing to undo.")));
        return;
    }
    clearError();
    invalidateHydraulicResults();
    refreshSessionUi();
}

void MainWindow::onRedoTriggered() {
    const auto st = service_->redo();
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Nothing to redo.")));
        return;
    }
    clearError();
    invalidateHydraulicResults();
    refreshSessionUi();
}

void MainWindow::onDeleteTriggered() {
    if (planViewport_) {
        if (!planViewport_->deleteSelectedEntities()) {
            const QString msg = planViewport_->lastLayoutError().isEmpty()
                                    ? tr("Unable to delete the selected entities.")
                                    : planViewport_->lastLayoutError();
            setError(irrigation::core::ErrorCode::ValidationFailed, msg);
            showInteractiveError(tr("Delete Blocked"), msg);
        }
    }
}

void MainWindow::onUndeleteTriggered() {
    const auto st = service_->undelete();
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Nothing to undelete.")));
        return;
    }
    clearError();
    refreshSessionUi();
}

void MainWindow::onSelectAllTriggered() {
    if (planViewport_) {
        (void)planViewport_->selectAllVisible();
    }
}

void MainWindow::onSelectConnectedTriggered() {
    if (planViewport_) {
        planViewport_->selectConnectedFromSelection();
    }
}

void MainWindow::onInvertSelectionTriggered() {
    if (planViewport_) {
        (void)planViewport_->invertCurrentSelection();
    }
}

void MainWindow::onClearSelectionTriggered() {
    if (planViewport_) {
        planViewport_->clearSelection();
    }
}

void MainWindow::onSelectionFilterTriggered() {
    if (!planViewport_) {
        return;
    }
    SelectionFilterDialog dlg(service_->currentProject(),
                              planViewport_->selectionFilter(),
                              this);
    if (dlg.exec() == QDialog::Accepted) {
        applySelectionFilter(dlg.filter());
    }
}

void MainWindow::onPropertiesTriggered() {
    if (!planViewport_ || planViewport_->selectedEntityIds().empty()) {
        statusBar()->showMessage(tr("Select an entity first."), kDefaultStatusMessageMs);
        return;
    }
    onEntityPropertiesRequested(planViewport_->selectedEntityIds().front());
}

void MainWindow::onEntityPropertiesRequested(irrigation::core::EntityId id) {
    EntityPropertiesDialog dlg(service_.get(), id, this);
    if (dlg.exec() == QDialog::Accepted && dlg.wasApplied()) {
        refreshSessionUi();
    }
    if (dlg.result() == QDialog::Accepted) {
        // An image left unloaded (declined at open, outside the project
        // folder) can be approved here: OK with "Show Image" checked asks.
        if (const auto* ent = service_->currentProject().findEntity(id)) {
            if (const auto* raster = std::get_if<irrigation::core::RasterImageEntity>(ent);
                raster && raster->showImage) {
                (void)requestRasterImageApproval(id);
            }
        }
    }
}

void MainWindow::onBringToFrontTriggered() {
    if (planViewport_) {
        (void)planViewport_->bringSelectedToFront();
    }
}

void MainWindow::onSendToBackTriggered() {
    if (planViewport_) {
        (void)planViewport_->sendSelectedToBack();
    }
}

void MainWindow::onZoomAllTriggered() {
    if (planViewport_) {
        planViewport_->zoomAll();
    }
}

void MainWindow::onZoomInTriggered() {
    if (planViewport_) {
        planViewport_->zoomIn();
    }
}

void MainWindow::onZoomOutTriggered() {
    if (planViewport_) {
        planViewport_->zoomOut();
    }
}

void MainWindow::onZoomWindowTriggered() {
    if (planViewport_) {
        planViewport_->setActiveTool(PlanTool::ZoomWindow);
    }
}

void MainWindow::onZoomSelectedTriggered() {
    if (planViewport_) {
        planViewport_->zoomSelected();
    }
}

void MainWindow::onZoomPreviousTriggered() {
    if (planViewport_) {
        planViewport_->zoomPrevious();
    }
}

void MainWindow::onPanToolTriggered() {
    if (planViewport_) {
        planViewport_->setActiveTool(PlanTool::Pan);
    }
}

void MainWindow::onGotoCoordsTriggered() {
    if (!planViewport_) {
        return;
    }
    const auto& proj = service_->currentProject();
    GotoCoordsDialog dlg(proj.units,
                         proj.workspace.userOriginEnabled,
                         proj.workspace.userOrigin,
                         this);
    if (dlg.exec() == QDialog::Accepted && dlg.targetPoint().has_value()) {
        planViewport_->gotoWorldCoords(*dlg.targetPoint());
    }
}

void MainWindow::onGridToggled(bool checked) {
    if (planViewport_) {
        planViewport_->setGridEnabled(checked);
    }
}

void MainWindow::onOrthoToggled(bool checked) {
    if (planViewport_) {
        planViewport_->setOrthoEnabled(checked);
    }
}

void MainWindow::onCircularCursorToggled(bool checked) {
    if (!planViewport_) {
        return;
    }
    if (!checked) {
        planViewport_->setCircularCursorRadiusM(0.0);
        return;
    }
    const auto distUnit = service_->currentProject().units.distance;
    const QString unitSym = QString::fromStdString(irrigation::core::lengthUnitSymbol(distUnit));
    const double defaultDisplayRadius = irrigation::core::convertLength(
        5.0, irrigation::core::LengthUnit::Meter, distUnit);
    bool ok = false;
    const double radiusDisplay = QInputDialog::getDouble(
        this,
        tr("Circular Cursor"),
        tr("Radius (%1):").arg(unitSym),
        defaultDisplayRadius,
        0.01,
        100000.0,
        2,
        &ok);
    if (ok) {
        const double radiusM = irrigation::core::convertLength(
            radiusDisplay, distUnit, irrigation::core::LengthUnit::Meter);
        planViewport_->setCircularCursorRadiusM(radiusM);
    } else {
        QSignalBlocker b(circularCursorAction_);
        circularCursorAction_->setChecked(false);
        planViewport_->setCircularCursorRadiusM(0.0);
    }
}

void MainWindow::onWettedRadiiToggled(bool checked) {
    if (planViewport_) {
        planViewport_->setShowWettedRadii(checked);
    }
}

void MainWindow::onCycleSnapBehaviorTriggered() {
    if (planViewport_) {
        planViewport_->cycleDefaultSnapBehavior();
    }
}

void MainWindow::onHydraulicToolTriggered() {
    auto* act = qobject_cast<QAction*>(sender());
    if (!act || !planViewport_) {
        return;
    }
    const auto tool = static_cast<PlanTool>(act->data().toInt());
    const auto& proj = service_->currentProject();

    switch (tool) {
        case PlanTool::PlaceWaterSupply: {
            WaterSupplyDialog dlg(proj.units, {}, this);
            if (dlg.exec() != QDialog::Accepted) {
                onViewportToolChanged(planViewport_->activeTool());
                return;
            }
            planViewport_->setWaterSupplyPrototype(dlg.waterSupplyEntity());
            break;
        }
        case PlanTool::PlacePipe: {
            PipeDialog dlg(proj.catalog, {}, this);
            if (dlg.exec() != QDialog::Accepted) {
                onViewportToolChanged(planViewport_->activeTool());
                return;
            }
            planViewport_->setPipePrototype(dlg.pipeEntity());
            break;
        }
        case PlanTool::PlaceControlValve: {
            ControlValveDialog dlg(proj.catalog, {}, this);
            if (dlg.exec() != QDialog::Accepted) {
                onViewportToolChanged(planViewport_->activeTool());
                return;
            }
            planViewport_->setControlValvePrototype(dlg.controlValveEntity());
            break;
        }
        case PlanTool::PlaceOutlet: {
            OutletDialog dlg(proj.catalog, proj.units, {}, this);
            if (dlg.exec() != QDialog::Accepted) {
                onViewportToolChanged(planViewport_->activeTool());
                return;
            }
            planViewport_->setOutletPrototype(dlg.outletEntity());
            break;
        }
        case PlanTool::PlacePump: {
            PumpDialog dlg(proj.catalog, {}, this);
            if (dlg.exec() != QDialog::Accepted) {
                onViewportToolChanged(planViewport_->activeTool());
                return;
            }
            planViewport_->setPumpPrototype(dlg.pumpEntity());
            break;
        }
        case PlanTool::PlaceMiscHydraulic: {
            MiscHydraulicDialog dlg(proj.catalog, proj.units, {}, this);
            if (dlg.exec() != QDialog::Accepted) {
                onViewportToolChanged(planViewport_->activeTool());
                return;
            }
            planViewport_->setMiscHydraulicPrototype(dlg.miscHydraulicEntity());
            break;
        }
        case PlanTool::PlaceController: {
            ElectricalEntityDialog dlg(proj.catalog, irrigation::core::ControllerEntity{}, this);
            if (dlg.exec() != QDialog::Accepted) {
                onViewportToolChanged(planViewport_->activeTool());
                return;
            }
            const auto ent = dlg.electricalEntity();
            if (const auto* c = std::get_if<irrigation::core::ControllerEntity>(&ent)) {
                planViewport_->setControllerPrototype(*c);
            }
            break;
        }
        case PlanTool::PlaceLight: {
            ElectricalEntityDialog dlg(proj.catalog, irrigation::core::LightEntity{}, this);
            if (dlg.exec() != QDialog::Accepted) {
                onViewportToolChanged(planViewport_->activeTool());
                return;
            }
            const auto ent = dlg.electricalEntity();
            if (const auto* l = std::get_if<irrigation::core::LightEntity>(&ent)) {
                planViewport_->setLightPrototype(*l);
            }
            break;
        }
        case PlanTool::PlaceMiscElectrical: {
            ElectricalEntityDialog dlg(proj.catalog, irrigation::core::MiscElectricalEntity{}, this);
            if (dlg.exec() != QDialog::Accepted) {
                onViewportToolChanged(planViewport_->activeTool());
                return;
            }
            const auto ent = dlg.electricalEntity();
            if (const auto* me = std::get_if<irrigation::core::MiscElectricalEntity>(&ent)) {
                planViewport_->setMiscElectricalPrototype(*me);
            }
            break;
        }
        case PlanTool::PlaceElectricalJunction: {
            irrigation::core::ElectricalJunctionEntity init;
            init.permanent = true;
            ElectricalEntityDialog dlg(proj.catalog, init, this);
            if (dlg.exec() != QDialog::Accepted) {
                onViewportToolChanged(planViewport_->activeTool());
                return;
            }
            const auto ent = dlg.electricalEntity();
            if (const auto* ej = std::get_if<irrigation::core::ElectricalJunctionEntity>(&ent)) {
                planViewport_->setElectricalJunctionPrototype(*ej);
            }
            break;
        }
        case PlanTool::PlaceWire: {
            ElectricalEntityDialog dlg(proj.catalog, irrigation::core::WireEntity{}, this);
            if (dlg.exec() != QDialog::Accepted) {
                onViewportToolChanged(planViewport_->activeTool());
                return;
            }
            const auto ent = dlg.electricalEntity();
            if (const auto* w = std::get_if<irrigation::core::WireEntity>(&ent)) {
                planViewport_->setPendingWireCatalogId(w->catalogWireId);
            }
            break;
        }
        default:
            break;
    }

    planViewport_->setActiveTool(tool);
    statusBar()->showMessage(
        tr("Placement tool active. Click on canvas or use direct entry (X%1Y / d / d%1<a).").arg(QString(listSeparator())),
        kDefaultStatusMessageMs);
}

void MainWindow::onSpraylineTriggered() {
    if (!planViewport_) {
        return;
    }
    const auto& proj = service_->currentProject();
    SpraylineDialog dlg(proj.catalog, proj.units, {}, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    planViewport_->setSpraylineParamsTemplate(dlg.spraylineParams());
    planViewport_->setActiveTool(PlanTool::PlaceSprayline);
    statusBar()->showMessage(tr("Click sprayline start point."), kDefaultStatusMessageMs);
}

void MainWindow::onAutoheadTriggered() {
    if (!planViewport_ || !planViewport_->networkLayoutEngine()) {
        return;
    }
    const auto& proj = service_->currentProject();
    irrigation::core::AutoheadParams initial;
    for (const auto id : planViewport_->selectedEntityIds()) {
        if (const auto* ent = proj.findEntity(id)) {
            if (const auto* area = std::get_if<irrigation::core::IrrigationAreaEntity>(ent)) {
                initial.polygon = area->vertices;
                break;
            }
        }
    }
    AutoheadDialog dlg(proj.catalog, proj.units, initial, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    auto params = dlg.autoheadParams();
    params.autoCreateWettedRadius = planViewport_->showWettedRadii();
    if (params.polygon.size() < 3) {
        statusBar()->showMessage(
            tr("Select an irrigation area polygon (3+ vertices) before running Autohead."),
            kDefaultStatusMessageMs);
        return;
    }

    QString summary;
    const auto* engine = planViewport_->networkLayoutEngine();
    const auto st = service_->applyMutation(
        "Autohead Layout",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            const auto res = engine->placeAutohead(mutableProj, params);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
            }
            if (res.value.has_value()) {
                summary = QString::fromStdString(res.value->summary);
            }
            return irrigation::core::Status::success(res.diagnostics);
        });
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Autohead failed.")));
        return;
    }
    clearError();
    refreshSessionUi();
    if (!summary.isEmpty()) {
        statusBar()->showMessage(summary, kDefaultStatusMessageMs);
    }
}

void MainWindow::onConnectOutletsTriggered() {
    if (!planViewport_ || !planViewport_->networkLayoutEngine()) {
        return;
    }
    const auto& proj = service_->currentProject();
    ConnectOutletsDialog dlg(proj.catalog, proj.units, {}, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const auto params = dlg.connectOutletsParams();
    const auto* engine = planViewport_->networkLayoutEngine();
    irrigation::core::ConnectOutletsResult result;
    const auto st = service_->applyMutation(
        "Connect Outlets",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            const auto res = engine->connectUnconnectedOutlets(mutableProj, params);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
            }
            if (res.value.has_value()) {
                result = *res.value;
            }
            return irrigation::core::Status::success(res.diagnostics);
        });
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Connect Outlets failed.")));
        return;
    }
    clearError();
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Connected %1 outlet(s), snapped %2 directly, skipped %3 out of range.")
            .arg(result.connectedCount)
            .arg(result.snappedDirectlyCount)
            .arg(result.skippedOutOfRangeCount),
        kDefaultStatusMessageMs);
}

void MainWindow::onConvertToWaterSupplyTriggered() {
    if (!planViewport_ || !planViewport_->networkLayoutEngine()) {
        return;
    }
    const auto selected = planViewport_->selectedEntityIds();
    if (selected.empty()) {
        statusBar()->showMessage(tr("Select a geometric point entity to convert."),
                                 kDefaultStatusMessageMs);
        return;
    }
    const auto& proj = service_->currentProject();
    WaterSupplyDialog dlg(proj.units, {}, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const auto proto = dlg.waterSupplyEntity();
    const auto targetId = selected.front();
    const auto* engine = planViewport_->networkLayoutEngine();
    irrigation::core::EntityId newId = irrigation::core::kInvalidEntityId;
    const auto st = service_->applyMutation(
        "Convert to Water Supply",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            const auto res = engine->convertGeometryToWaterSupply(mutableProj, targetId, proto);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
            }
            if (res.value.has_value()) {
                newId = *res.value;
            }
            return irrigation::core::Status::success(res.diagnostics);
        });
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Conversion to Water Supply failed.")));
        return;
    }
    clearError();
    refreshSessionUi();
    if (newId != irrigation::core::kInvalidEntityId) {
        planViewport_->selectEntities({newId});
    }
    statusBar()->showMessage(tr("Converted entity to Water Supply."), kDefaultStatusMessageMs);
}

void MainWindow::onMiscSettingsTriggered() {
    if (!planViewport_ || !planViewport_->networkLayoutEngine()) {
        return;
    }
    MiscSettingsDialog dlg(service_->currentProject(), this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const auto newDesignSize = dlg.designSize();
    const double newBaseSizeM = dlg.baseDatabaseSymbolSizeM();
    const bool updateExisting = dlg.updateExistingSymbols();
    const auto* engine = planViewport_->networkLayoutEngine();

    const auto st = service_->applyMutation(
        "Miscellaneous Settings",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            mutableProj.metadata.designSize = newDesignSize;
            return engine->updateBaseDatabaseSymbolSize(
                mutableProj, newBaseSizeM, updateExisting);
        });
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to update settings.")));
        return;
    }
    clearError();
    refreshSessionUi();
    statusBar()->showMessage(tr("Miscellaneous settings updated."), kDefaultStatusMessageMs);
}

void MainWindow::onDesignDetailsTriggered() {
    if (!service_) {
        return;
    }
    DesignDetailsDialog dlg(service_->currentProject().metadata, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const auto updatedMeta = dlg.metadata();
    const auto st = service_->applyMutation(
        "Edit Project Details",
        [&](irrigation::core::Project& p) -> irrigation::core::Status {
            p.metadata = updatedMeta;
            return irrigation::core::Status::success();
        });
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to update project details.")));
        return;
    }
    clearError();
    refreshSessionUi();
    statusBar()->showMessage(tr("Project details updated."), kDefaultStatusMessageMs);
}

void MainWindow::onUnitSettingsTriggered() {
    if (!service_) {
        return;
    }
    UnitSettingsDialog dlg(service_->currentProject().units, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const auto updatedUnits = dlg.unitSettings();
    const auto st = service_->applyMutation(
        "Edit Unit Settings",
        [&](irrigation::core::Project& p) -> irrigation::core::Status {
            p.units = updatedUnits;
            return irrigation::core::Status::success();
        });
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to update unit settings.")));
        return;
    }
    clearError();
    refreshSessionUi();
    statusBar()->showMessage(tr("Unit settings updated."), kDefaultStatusMessageMs);
}

void MainWindow::onWorkspaceSettingsTriggered() {
    if (!service_) {
        return;
    }
    const auto& proj = service_->currentProject();
    WorkspaceSettingsDialog dlg(proj.workspace, proj.units, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const auto updatedWs = dlg.workspaceSettings();
    const auto st = service_->applyMutation(
        "Edit Workspace Settings",
        [&](irrigation::core::Project& p) -> irrigation::core::Status {
            p.workspace = updatedWs;
            return irrigation::core::Status::success();
        });
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to update workspace settings.")));
        return;
    }
    clearError();
    refreshSessionUi();
    statusBar()->showMessage(tr("Workspace settings updated."), kDefaultStatusMessageMs);
}

void MainWindow::onAutoBackupSettingsTriggered() {
    if (!service_) {
        return;
    }
    AutoBackupSettingsDialog dlg(service_->currentProject().autoBackup, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const auto updatedAb = dlg.autoBackupSettings();
    const auto st = service_->applyMutation(
        "Edit Auto-Backup Settings",
        [&](irrigation::core::Project& p) -> irrigation::core::Status {
            p.autoBackup = updatedAb;
            return irrigation::core::Status::success();
        });
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Failed to update auto-backup settings.")));
        return;
    }
    clearError();
    syncAutoBackupTimer();
    refreshSessionUi();
    statusBar()->showMessage(tr("Auto-backup settings updated."), kDefaultStatusMessageMs);
}

void MainWindow::onObjectInfoTriggered() {
    if (!planViewport_ || !planViewport_->networkLayoutEngine()) {
        return;
    }
    const auto& proj = service_->currentProject();
    const auto& sel = planViewport_->selectedEntityIds();
    if (sel.size() == 1) {
        const irrigation::core::HydraulicDesignReport* designPtr =
            lastDesignReport_.has_value() ? &(*lastDesignReport_) : nullptr;
        EntityObjectInfoDialog dlg(
            proj,
            sel.front(),
            designPtr,
            uiPrefs_.hydraulicObjectInfo,
            uiPrefs_.debugObjectInfo,
            this);
        dlg.exec();
        return;
    }
    const auto summary = planViewport_->networkLayoutEngine()->computeObjectInfo(proj, sel);
    ObjectInfoDialog dlg(summary, proj.units, this);
    dlg.exec();
}

void MainWindow::onLiveFlowChanged(const irrigation::core::LiveFlowSummary& summary) {
    refreshLiveFlowLabel(summary);
}

void MainWindow::onContourToolTriggered() {
    if (!planViewport_) {
        return;
    }
    ContourDialog dlg(service_->currentProject().units, 0.0, 0.0, this);
    if (dlg.exec() != QDialog::Accepted) {
        onViewportToolChanged(planViewport_->activeTool());
        return;
    }
    irrigation::core::ContourEntity proto;
    proto.heightM = dlg.heightM();
    planViewport_->setContourPrototype(proto, dlg.simplificationToleranceM());
    planViewport_->setActiveTool(PlanTool::DrawContour);
    statusBar()->showMessage(
        tr("Click contour vertices; press Enter or right-click to finish."),
        kDefaultStatusMessageMs);
}

void MainWindow::onSpotHeightToolTriggered() {
    if (!planViewport_) {
        return;
    }
    SpotHeightDialog dlg(service_->currentProject().units, 0.0, this);
    if (dlg.exec() != QDialog::Accepted) {
        onViewportToolChanged(planViewport_->activeTool());
        return;
    }
    irrigation::core::SpotHeightEntity proto;
    proto.heightM = dlg.heightM();
    planViewport_->setSpotHeightPrototype(proto);
    planViewport_->setActiveTool(PlanTool::DrawSpotHeight);
    statusBar()->showMessage(
        tr("Click on the canvas to place spot height."),
        kDefaultStatusMessageMs);
}

void MainWindow::onIrrigationAreaToolTriggered() {
    if (!planViewport_) {
        return;
    }
    IrrigationAreaDialog dlg(service_->currentProject().units, {}, this);
    if (dlg.exec() != QDialog::Accepted) {
        onViewportToolChanged(planViewport_->activeTool());
        return;
    }
    planViewport_->setIrrigationAreaPrototype(dlg.irrigationAreaEntity());
    planViewport_->setActiveTool(PlanTool::DrawIrrigationArea);
    statusBar()->showMessage(
        tr("Click area polygon vertices (3+); press Enter or right-click to finish."),
        kDefaultStatusMessageMs);
}

void MainWindow::onConvertToElevationsTriggered() {
    if (!planViewport_ || !planViewport_->terrainEngine()) {
        return;
    }
    const auto selected = planViewport_->selectedEntityIds();
    if (selected.empty()) {
        statusBar()->showMessage(
            tr("Select geometric entities to convert to elevations."),
            kDefaultStatusMessageMs);
        return;
    }
    ConvertToElevationsDialog dlg(service_->currentProject().units, {}, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const auto params = dlg.params();
    const auto* engine = planViewport_->terrainEngine();
    irrigation::core::ConvertToElevationsResult result;
    const auto st = service_->applyMutation(
        "Convert to Elevations",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            const auto res = engine->convertGeometryToElevations(
                mutableProj, selected, params);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
            }
            if (res.value.has_value()) {
                result = *res.value;
            }
            return irrigation::core::Status::success(res.diagnostics);
        });
    if (!st.ok()) {
        setError(st.error, formatStatusMessage(st, tr("Convert to Elevations failed.")));
        return;
    }
    clearError();
    refreshSessionUi();
    QString msg = tr("Created %1 contour(s) and %2 spot height(s) (%3 -> %4 segments).")
                      .arg(static_cast<qulonglong>(result.createdContourIds.size()))
                      .arg(static_cast<qulonglong>(result.createdSpotHeightIds.size()))
                      .arg(result.originalSegmentCount)
                      .arg(result.simplifiedSegmentCount);
    if (result.exceededSegmentCapWarning && !result.warningMessage.empty()) {
        msg += QStringLiteral(" ") + QString::fromStdString(result.warningMessage);
    }
    statusBar()->showMessage(msg, kDefaultStatusMessageMs);
}

void MainWindow::onShowFlowTriggered() {
    if (!planViewport_) {
        return;
    }
    planViewport_->setActiveTool(PlanTool::ShowFlowLasso);
    statusBar()->showMessage(
        tr("Click Show Flow lasso vertices (3+); press Enter or right-click to compute."),
        kDefaultStatusMessageMs);
}

void MainWindow::onShowFlowComputed(const irrigation::core::ShowFlowSummary& summary) {
    if (showFlowDialog_) {
        showFlowDialog_->close();
    }
    auto* dlg = new ShowFlowDialog(summary, service_->currentProject().units, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose, true);
    showFlowDialog_ = dlg;
    dlg->show();
    dlg->raise();
}

void MainWindow::onRunDesignTriggered() {
    if (!designEngine_) {
        showInteractiveError(tr("Hydraulic Design"),
                             tr("Hydraulic design engine is unavailable."));
        return;
    }

    irrigation::core::DesignRunOptions opts;

    // Pre-check connectivity (AT-03a/b) without mutating the project.
    {
        irrigation::core::Project probe = service_->currentProject();
        irrigation::core::DesignRunOptions preOpts;
        preOpts.continueWithUnconnectedOutlets = false;
        preOpts.applyResultsToProject = false;
        const auto preRes = designEngine_->runDesign(probe, preOpts);
        if (!preRes.ok() || !preRes.value.has_value()) {
            setError(preRes.ok() ? irrigation::core::ErrorCode::ValidationFailed : preRes.error,
                     preRes.message.empty() ? tr("Hydraulic design pre-check failed.")
                                            : QString::fromStdString(preRes.message));
            showInteractiveError(tr("Hydraulic Design"),
                                 tr("Hydraulic design pre-check failed."));
            return;
        }
        const auto& preReport = *preRes.value;
        if (preReport.abortedDueToUnconnectedOutlets) {
            const auto marks = collectConnectivityMarkPoints(probe, preReport);
            if (planViewport_) {
                planViewport_->setConnectivityMarks(marks);
            }
            const auto choice = QMessageBox::warning(
                this,
                tr("Unconnected Outlets"),
                tr("%1 outlet(s) are not connected to any Control Valve.\n"
                   "Red crossed-circle markers have been placed on the plan.\n\n"
                   "Do you want to continue and ignore unconnected outlets?")
                    .arg(static_cast<qulonglong>(preReport.unconnectedOutletIds.size())),
                QMessageBox::Yes | QMessageBox::Cancel,
                QMessageBox::Cancel);
            if (choice != QMessageBox::Yes) {
                return;
            }
            opts.continueWithUnconnectedOutlets = true;
        } else if (preReport.abortedDueToValidation) {
            lastDesignReport_ = preReport;
            const auto marks = collectConnectivityMarkPoints(probe, preReport);
            if (planViewport_) {
                planViewport_->setConnectivityMarks(marks);
            }
            (void)service_->applyMutation(
                "Record Design Diagnostics",
                [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
                    mutableProj.lastDesignDiagnostics = preReport.diagnostics;
                    return irrigation::core::Status::success();
                });
            captureHydraulicSnapshot();
            QMessageBox::warning(
                this,
                tr("Design Validation Failed"),
                tr("Hydraulic design cannot proceed due to connectivity or valve limit errors.\n"
                   "Use Reports -> View Errors to inspect the details."));
            refreshSessionUi();
            return;
        }
    }

    // Build Zone Run Times table pre-populated from IIrrigationAreaEngine recommended times
    // (fallback to existing ControlValveEntity::runTime or 0:00).
    const auto& proj = service_->currentProject();
    std::map<irrigation::core::EntityId, int> recommendedMinutes;
    if (planViewport_ && planViewport_->irrigationAreaEngine()) {
        const auto areaSummaries =
            planViewport_->irrigationAreaEngine()->computeAllAreaSummaries(proj);
        for (const auto& areaSummary : areaSummaries) {
            for (const auto& alloc : areaSummary.zoneAllocations) {
                const int mins = alloc.recommendedRunTime.hours * 60 +
                                 alloc.recommendedRunTime.minutes;
                if (mins > 0) {
                    recommendedMinutes[alloc.controlValveId] += mins;
                }
            }
        }
    }

    std::vector<ZoneRunTimeEntry> entries;
    for (const auto& [uid, ent] : proj.entities) {
        if (const auto* cv = std::get_if<irrigation::core::ControlValveEntity>(&ent)) {
            ZoneRunTimeEntry entry;
            entry.controlValveId = uid;
            entry.zoneName = cv->zoneName.empty()
                                 ? tr("Valve #%1").arg(static_cast<qulonglong>(uid))
                                 : QString::fromStdString(cv->zoneName);
            const auto it = recommendedMinutes.find(uid);
            if (it != recommendedMinutes.end() && it->second > 0) {
                entry.runTime.hours = it->second / 60;
                entry.runTime.minutes = it->second % 60;
            } else {
                entry.runTime = cv->runTime;
            }
            entries.push_back(std::move(entry));
        }
    }

    if (!entries.empty()) {
        ZoneRunTimesDialog runTimesDlg(entries, this);
        if (runTimesDlg.exec() != QDialog::Accepted) {
            return;
        }
        opts.zoneRunTimesOverride = runTimesDlg.zoneRunTimes();
    }

    if (!runHydraulicDesign(opts)) {
        showInteractiveError(tr("Hydraulic Design"),
                             tr("Hydraulic design failed."));
    }
}

void MainWindow::onDesignParametersTriggered() {
    const auto& proj = service_->currentProject();
    DesignParametersDialog dlg(proj.designParameters, proj.units, this);
    if (dlg.exec() == QDialog::Accepted) {
        if (!applyDesignParameters(dlg.designParameters())) {
            showInteractiveError(tr("Design Parameters"),
                                 tr("Failed to update design parameters."));
        } else {
            statusBar()->showMessage(tr("Design parameters updated."),
                                     kDefaultStatusMessageMs);
        }
    }
}

void MainWindow::onClearConnectivityMarksTriggered() {
    clearConnectivityMarks();
}

void MainWindow::onViewErrorsTriggered() {
    const auto& proj = service_->currentProject();
    const auto& diags = lastDesignReport_.has_value()
                            ? lastDesignReport_->diagnostics
                            : proj.lastDesignDiagnostics;
    ViewErrorsDialog dlg(diags,
                         proj.units,
                         proj.workspace.userOriginEnabled,
                         proj.workspace.userOrigin,
                         this);
    connect(&dlg, &ViewErrorsDialog::navigateToLocation,
            this, [this](const irrigation::core::Point2D& worldPt) {
                if (planViewport_) {
                    planViewport_->gotoWorldCoords(worldPt);
                }
            });
    dlg.exec();
}

void MainWindow::onReportActionTriggered() {
    auto* act = qobject_cast<QAction*>(sender());
    if (!act) {
        return;
    }
    if (!lastDesignReport_.has_value()) {
        QMessageBox::information(
            this,
            tr("No Design Results"),
            tr("Run Design -> Design... before opening hydraulic reports."));
        return;
    }
    const auto kind = static_cast<irrigation::core::HydraulicReportKind>(
        act->data().toInt());

    if (reportViewerDialog_) {
        reportViewerDialog_->close();
    }
    auto* dlg = new ReportViewerDialog(service_->currentProject(),
                                       *lastDesignReport_,
                                       kind,
                                       reportGenerator_.get(),
                                       this);
    dlg->setAttribute(Qt::WA_DeleteOnClose, true);
    reportViewerDialog_ = dlg;
    dlg->show();
    dlg->raise();
}

void MainWindow::onShowPressureLimitsAllTriggered() {
    if (!lastDesignReport_.has_value()) {
        QMessageBox::information(
            this,
            tr("No Design Results"),
            tr("Run Design -> Design... before showing zone pressure limits."));
        return;
    }
    const int count = showZonePressureLimitsAll();
    statusBar()->showMessage(
        tr("Displayed %1 pressure-limit marker(s).").arg(count),
        kDefaultStatusMessageMs);
}

void MainWindow::onShowPressureLimitsSelectedTriggered() {
    if (!lastDesignReport_.has_value()) {
        QMessageBox::information(
            this,
            tr("No Design Results"),
            tr("Run Design -> Design... before showing zone pressure limits."));
        return;
    }
    const int count = showZonePressureLimitsSelected();
    statusBar()->showMessage(
        tr("Displayed %1 pressure-limit marker(s) for selected valve(s).").arg(count),
        kDefaultStatusMessageMs);
}

void MainWindow::onClearPressureLimitsTriggered() {
    clearZonePressureLimits();
    statusBar()->showMessage(tr("Zone pressure-limit markers cleared."),
                             kDefaultStatusMessageMs);
}

void MainWindow::onReportSettingsTriggered() {
    ReportSettingsDialog dlg(pressureMarkerSettings_,
                             service_->currentProject().units,
                             this);
    if (dlg.exec() == QDialog::Accepted) {
        setPressureMarkerSettings(dlg.settings());
        statusBar()->showMessage(tr("Report marker settings updated."),
                                 kDefaultStatusMessageMs);
    }
}

void MainWindow::onRunFittingSelectionTriggered() {
    if (!runFittingSelection()) {
        showInteractiveError(tr("Fitting Selection"),
                             tr("Automatic fitting selection failed."));
    }
}

void MainWindow::onPipeFittingTableTriggered() {
    const auto& proj = service_->currentProject();
    PipeFittingMatchDialog dlg(proj.catalog.pipeFittingMatches, proj.units, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const auto updated = dlg.entries();
    const auto st = service_->applyMutation(
        "Update Pipe Fitting Matching Table",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            mutableProj.catalog.pipeFittingMatches = updated;
            return irrigation::core::Status::success();
        });
    if (!st.ok()) {
        setError(st.error,
                 formatStatusMessage(st, tr("Failed to update pipe fitting matching table.")));
        showInteractiveError(tr("Pipe Fitting Matching Table"),
                             tr("Failed to update pipe fitting matching table."));
        return;
    }
    clearError();
    refreshSessionUi();
    statusBar()->showMessage(tr("Pipe fitting matching table updated."),
                             kDefaultStatusMessageMs);
}

void MainWindow::onShowFittingsTriggered() {
    if (!planViewport_ || planViewport_->selectedEntityIds().empty()) {
        statusBar()->showMessage(tr("Select a hydraulic entity first."),
                                 kDefaultStatusMessageMs);
        return;
    }
    const auto entityId = planViewport_->selectedEntityIds().front();
    const auto& proj = service_->currentProject();
    const auto* ent = proj.findEntity(entityId);
    if (!ent) {
        return;
    }

    irrigation::core::EntityType entityType = irrigation::core::getEntityType(*ent);
    const std::vector<irrigation::core::SelectedFittingRecord>* currentFittings = nullptr;
    if (const auto* cv = std::get_if<irrigation::core::ControlValveEntity>(ent)) {
        currentFittings = &cv->selectedFittings;
    } else if (const auto* out = std::get_if<irrigation::core::OutletEntity>(ent)) {
        currentFittings = &out->selectedFittings;
    } else if (const auto* pump = std::get_if<irrigation::core::PumpEntity>(ent)) {
        currentFittings = &pump->selectedFittings;
    } else if (const auto* misc = std::get_if<irrigation::core::MiscHydraulicEntity>(ent)) {
        currentFittings = &misc->selectedFittings;
    } else if (const auto* jn = std::get_if<irrigation::core::HydraulicJunctionEntity>(ent)) {
        currentFittings = &jn->selectedFittings;
    }

    if (!currentFittings) {
        statusBar()->showMessage(
            tr("Selected entity does not support fittings."),
            kDefaultStatusMessageMs);
        return;
    }

    QString fittingError;
    if (lastFittingReport_.has_value()) {
        for (const auto& err : lastFittingReport_->errors) {
            if (err.nodeId == entityId) {
                fittingError = QString::fromStdString(err.reason);
                break;
            }
        }
    }

    ShowFittingsDialog dlg(entityId, entityType, *currentFittings, fittingError, this);
    if (dlg.exec() == QDialog::Accepted) {
        if (!setEntityFittings(entityId, dlg.fittings())) {
            showInteractiveError(tr("Show Fittings"),
                                 tr("Failed to update entity fittings."));
        } else {
            statusBar()->showMessage(tr("Entity fittings updated."),
                                     kDefaultStatusMessageMs);
        }
    }
}

void MainWindow::onBatchChangeFittingsTriggered() {
    BatchChangeFittingsDialog dlg({}, {}, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const int count = applyBatchFittingOverride(dlg.filter(), dlg.replacementFittings());
    if (lastErrorCode_ != irrigation::core::ErrorCode::Ok) {
        showInteractiveError(tr("Batch Change Fittings"),
                             tr("Failed to apply batch fitting override."));
        return;
    }
    statusBar()->showMessage(
        tr("Updated fittings on %1 entity/entities.").arg(count),
        kDefaultStatusMessageMs);
}

void MainWindow::onBomReportActionTriggered() {
    auto* act = qobject_cast<QAction*>(sender());
    if (!act) {
        return;
    }
    const auto kind = static_cast<irrigation::core::BomReportKind>(
        act->data().toInt());

    if (bomReportViewerDialog_) {
        bomReportViewerDialog_->close();
    }
    const irrigation::core::FittingSelectionReport* fitPtr =
        lastFittingReport_.has_value() ? &(*lastFittingReport_) : nullptr;
    auto* dlg = new BomReportViewerDialog(service_->currentProject(),
                                          kind,
                                          costingReportOptions_,
                                          fitPtr,
                                          bomEngine_.get(),
                                          reportGenerator_.get(),
                                          this);
    dlg->setAttribute(Qt::WA_DeleteOnClose, true);
    bomReportViewerDialog_ = dlg;
    dlg->show();
    dlg->raise();
}

void MainWindow::onSupplierMultipliersTriggered() {
    const auto& proj = service_->currentProject();
    SupplierMultipliersDialog dlg(proj.catalog.supplierMultipliers, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const auto updated = dlg.entries();
    const auto st = service_->applyMutation(
        "Update Supplier Code Multipliers",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            mutableProj.catalog.supplierMultipliers = updated;
            return irrigation::core::Status::success();
        });
    if (!st.ok()) {
        setError(st.error,
                 formatStatusMessage(st, tr("Failed to update supplier code multipliers.")));
        showInteractiveError(tr("Supplier Code Multipliers"),
                             tr("Failed to update supplier code multipliers."));
        return;
    }
    clearError();
    refreshSessionUi();
    statusBar()->showMessage(tr("Supplier code multipliers updated."),
                             kDefaultStatusMessageMs);
}

void MainWindow::onCostingReportOptionsTriggered() {
    CostingReportOptionsDialog dlg(costingReportOptions_, this);
    if (dlg.exec() == QDialog::Accepted) {
        setCostingReportOptions(dlg.options());
        statusBar()->showMessage(tr("Costing report options updated."),
                                 kDefaultStatusMessageMs);
    }
}

void MainWindow::onPrintTriggered() {
    if (!planViewport_) {
        return;
    }
    PrintExportDialog optDlg(PrintExportDialog::Mode::Print, {},
                             irrigation::core::RasterImageFormat::Png, this);
    if (optDlg.exec() != QDialog::Accepted) {
        return;
    }
    const auto opts = optDlg.options();

    QPrinter printer(QPrinter::HighResolution);
    QPageSize::PageSizeId sizeId = QPageSize::A3;
    switch (opts.paperSize) {
        case irrigation::core::PaperSize::A4: sizeId = QPageSize::A4; break;
        case irrigation::core::PaperSize::A3: sizeId = QPageSize::A3; break;
        case irrigation::core::PaperSize::A2: sizeId = QPageSize::A2; break;
        case irrigation::core::PaperSize::A1: sizeId = QPageSize::A1; break;
        case irrigation::core::PaperSize::Letter: sizeId = QPageSize::Letter; break;
        case irrigation::core::PaperSize::Legal: sizeId = QPageSize::Legal; break;
        case irrigation::core::PaperSize::Tabloid: sizeId = QPageSize::Tabloid; break;
        case irrigation::core::PaperSize::ArchD: sizeId = QPageSize::Custom; break;
    }
    const QPageSize pageSize =
        (sizeId == QPageSize::Custom)
            ? QPageSize(QSizeF(609.6, 914.4), QPageSize::Millimeter, QStringLiteral("Arch D"))
            : QPageSize(sizeId);
    const QPageLayout::Orientation orient =
        (opts.orientation == irrigation::core::PageOrientation::Portrait)
            ? QPageLayout::Portrait
            : QPageLayout::Landscape;
    printer.setPageLayout(QPageLayout(pageSize, orient, QMarginsF(5, 5, 5, 5)));
    if (opts.dpi > 0) {
        printer.setResolution(opts.dpi);
    }

    QPrintDialog printDlg(&printer, this);
    if (printDlg.exec() != QDialog::Accepted) {
        return;
    }

    QPainter painter(&printer);
    if (!painter.isActive()) {
        QMessageBox::warning(this, tr("Print Error"), tr("Unable to start printing."));
        return;
    }
    const QRectF pageRect = printer.pageRect(QPrinter::DevicePixel);
    const irrigation::core::BoundingBox2D emptyBounds;
    const irrigation::core::PlotLayoutInstance* layoutPtr =
        lastPlotLayout_.has_value() ? &(*lastPlotLayout_) : nullptr;
    planViewport_->renderPlanToPainter(painter, pageRect, emptyBounds, opts, layoutPtr);
    painter.end();
}

void MainWindow::onExportPdfTriggered() {
    PrintExportDialog optDlg(PrintExportDialog::Mode::ExportPdf, {},
                             irrigation::core::RasterImageFormat::Png, this);
    if (optDlg.exec() != QDialog::Accepted) {
        return;
    }
    QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("Export PDF File"),
        QStringLiteral("%1.pdf").arg(
            QString::fromStdString(service_->sessionState().displayName)),
        tr("PDF Files (*.pdf);;All Files (*)"));
    if (filePath.isEmpty()) {
        return;
    }
    if (QFileInfo(filePath).suffix().isEmpty()) {
        filePath += QStringLiteral(".pdf");
    }
    if (!exportPdfFile(filePath, optDlg.options())) {
        showInteractiveError(tr("Export PDF Error"), tr("Failed to export PDF file."));
    }
}

void MainWindow::onExportImageTriggered() {
    PrintExportDialog optDlg(PrintExportDialog::Mode::ExportImage, {},
                             irrigation::core::RasterImageFormat::Png, this);
    if (optDlg.exec() != QDialog::Accepted) {
        return;
    }
    const auto fmt = optDlg.imageFormat();
    QString defaultExt = QStringLiteral(".png");
    QString filter = tr("PNG Image (*.png);;All Files (*)");
    switch (fmt) {
        case irrigation::core::RasterImageFormat::Png:
            defaultExt = QStringLiteral(".png");
            filter = tr("PNG Image (*.png);;All Files (*)");
            break;
        case irrigation::core::RasterImageFormat::Bmp:
            defaultExt = QStringLiteral(".bmp");
            filter = tr("BMP Image (*.bmp);;All Files (*)");
            break;
        case irrigation::core::RasterImageFormat::Jpg:
            defaultExt = QStringLiteral(".jpg");
            filter = tr("JPEG Image (*.jpg *.jpeg);;All Files (*)");
            break;
        case irrigation::core::RasterImageFormat::Tiff:
            defaultExt = QStringLiteral(".tiff");
            filter = tr("TIFF Image (*.tiff *.tif);;All Files (*)");
            break;
        case irrigation::core::RasterImageFormat::Wmf:
            defaultExt = QStringLiteral(".wmf");
            filter = tr("Windows Metafile (*.wmf);;All Files (*)");
            break;
        case irrigation::core::RasterImageFormat::Emf:
            defaultExt = QStringLiteral(".emf");
            filter = tr("Enhanced Metafile (*.emf);;All Files (*)");
            break;
    }
    QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("Export Image File"),
        QString::fromStdString(service_->sessionState().displayName) + defaultExt,
        filter);
    if (filePath.isEmpty()) {
        return;
    }
    if (QFileInfo(filePath).suffix().isEmpty()) {
        filePath += defaultExt;
    }
    if (!exportImageFile(filePath, fmt, optDlg.options())) {
        showInteractiveError(tr("Export Image Error"), tr("Failed to export image file."));
    }
}

void MainWindow::onPipeReductionsTriggered() {
    if (!createPipeReductions().has_value()) {
        showInteractiveError(tr("Pipe Reductions"),
                             tr("Failed to create pipe reductions."));
    }
}

void MainWindow::onPlotLayoutTriggered() {
    const auto& proj = service_->currentProject();
    const auto bounds = irrigation::core::computeProjectBounds(proj, true);
    const irrigation::core::Point2D defaultOrigin = bounds.valid ? bounds.min : irrigation::core::Point2D{0.0, 0.0};
    PlotLayoutDialog dlg(activePlotTemplate_, bounds, proj.units, defaultOrigin, 100.0, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    irrigation::core::PlotTemplate tpl = activePlotTemplate_;
    tpl.paperSize = dlg.paperSize();
    tpl.orientation = dlg.orientation();

    irrigation::core::PlotContext ctx;
    ctx.projectFileName = service_->sessionState().displayName;
    ctx.printScaleDenominator = dlg.printScaleDenominator();
    ctx.currentDateIso = QDate::currentDate().toString(Qt::ISODate).toStdString();
    if (bomEngine_) {
        irrigation::core::CostingReportOptions costOpts;
        const auto bomRes = bomEngine_->generateBomReport(
            irrigation::core::BomReportKind::Bom, proj, costOpts);
        if (bomRes.ok()) {
            ctx.materialCost = bomRes.value->grandTotalCost;
        }
    }

    if (!placePlotLayout(tpl, ctx, dlg.origin()).has_value()) {
        showInteractiveError(tr("Plot Layout"), tr("Failed to place plot layout."));
    } else if (planViewport_) {
        planViewport_->zoomAll();
    }
}

void MainWindow::onCreateLabelsTriggered() {
    if (!createAutoLabels(labelSettings_).has_value()) {
        showInteractiveError(tr("Create Labels"), tr("Failed to create automatic labels."));
    }
}

void MainWindow::onUpdateLabelsTriggered() {
    if (!updateAutoLabels(labelSettings_).has_value()) {
        showInteractiveError(tr("Update Labels"), tr("Failed to update automatic labels."));
    }
}

void MainWindow::onPlotTemplateEditorTriggered() {
    PlotTemplateEditorDialog dlg(activePlotTemplate_, this);
    connect(&dlg, &PlotTemplateEditorDialog::moveFillsToBackTriggered,
            this, [this]() {
                if (!planViewport_ || !planViewport_->geometryEditor()) {
                    return;
                }
                std::vector<irrigation::core::EntityId> fillIds;
                for (const auto& [uid, ent] : service_->currentProject().entities) {
                    if (const auto* prim =
                            std::get_if<irrigation::core::GeometricPrimitiveEntity>(&ent)) {
                        if (prim->kind == irrigation::core::GeometricPrimitiveKind::Fill) {
                            fillIds.push_back(uid);
                        }
                    }
                }
                if (!fillIds.empty()) {
                    const auto* editor = planViewport_->geometryEditor();
                    (void)service_->applyMutation(
                        "Move Fills to Back",
                        [&](irrigation::core::Project& mutableProj) {
                            return editor->sendToBack(mutableProj, fillIds);
                        });
                    refreshSessionUi();
                }
            });
    if (dlg.exec() == QDialog::Accepted) {
        setActivePlotTemplate(dlg.plotTemplate());
        statusBar()->showMessage(
            tr("Plot template \"%1\" updated.")
                .arg(QString::fromStdString(activePlotTemplate_.name)),
            kDefaultStatusMessageMs);
    }
}

void MainWindow::onLabelSettingsTriggered() {
    LabelSettingsDialog dlg(labelSettings_, service_->currentProject().units, this);
    if (dlg.exec() == QDialog::Accepted) {
        setLabelSettings(dlg.labelSettings());
        statusBar()->showMessage(tr("Label settings updated."), kDefaultStatusMessageMs);
    }
}

void MainWindow::onDrawToolTriggered() {
    auto* act = qobject_cast<QAction*>(sender());
    if (!act || !planViewport_) {
        return;
    }
    const auto tool = static_cast<PlanTool>(act->data().toInt());
    if (tool == PlanTool::Text) {
        bool ok = false;
        const QString text = QInputDialog::getText(
            this, tr("Text Annotation"), tr("Text content:"), QLineEdit::Normal,
            QStringLiteral("Label"), &ok);
        if (!ok) {
            onViewportToolChanged(planViewport_->activeTool());
            return;
        }
        planViewport_->setPendingText(text, 0.5);
    }
    planViewport_->setActiveTool(tool);
}

void MainWindow::onViewportToolChanged(PlanTool tool) {
    QAction* target = nullptr;
    switch (tool) {
        case PlanTool::Select: target = selectToolAction_; break;
        case PlanTool::Point: target = drawPointAction_; break;
        case PlanTool::SingleLine: target = drawLineAction_; break;
        case PlanTool::Polyline: target = drawPolylineAction_; break;
        case PlanTool::Rectangle2Point: target = drawRectangleAction_; break;
        case PlanTool::Circle: target = drawCircleAction_; break;
        case PlanTool::Arc: target = drawArcAction_; break;
        case PlanTool::Text: target = drawTextAction_; break;
        case PlanTool::ZoomWindow: target = zoomWindowAction_; break;
        case PlanTool::Pan: target = panAction_; break;
        case PlanTool::PlaceWaterSupply: target = placeWaterSupplyAction_; break;
        case PlanTool::PlacePipe: target = placePipeAction_; break;
        case PlanTool::PlaceTape: target = placeTapeAction_; break;
        case PlanTool::PlaceControlValve: target = placeControlValveAction_; break;
        case PlanTool::PlaceOutlet: target = placeOutletAction_; break;
        case PlanTool::PlacePump: target = placePumpAction_; break;
        case PlanTool::PlaceMiscHydraulic: target = placeMiscHydraulicAction_; break;
        case PlanTool::PlaceHydraulicJunction: target = placeHydraulicJunctionAction_; break;
        case PlanTool::PlaceSprayline: target = spraylineAction_; break;
        case PlanTool::PlaceWire: target = placeWireAction_; break;
        case PlanTool::PlaceController: target = placeControllerAction_; break;
        case PlanTool::PlaceLight: target = placeLightAction_; break;
        case PlanTool::PlaceMiscElectrical: target = placeMiscElectricalAction_; break;
        case PlanTool::PlaceElectricalJunction: target = placeElectricalJunctionAction_; break;
        case PlanTool::DrawContour: target = drawContourAction_; break;
        case PlanTool::DrawSpotHeight: target = drawSpotHeightAction_; break;
        case PlanTool::DrawIrrigationArea: target = drawIrrigationAreaAction_; break;
        case PlanTool::ShowFlowLasso: target = showFlowAction_; break;
        case PlanTool::SelectWindow: target = selectWindowAction_; break;
        case PlanTool::SelectCrossing: target = selectCrossingAction_; break;
        case PlanTool::SelectLasso: target = selectLassoAction_; break;
        case PlanTool::DynamicPan: target = dynamicPanAction_; break;
        case PlanTool::DoubleLine: target = drawDoubleLineAction_; break;
        case PlanTool::ContinuousLine: target = drawContinuousLineAction_; break;
        case PlanTool::Rectangle3Point: target = drawRectangle3PointAction_; break;
        case PlanTool::PolygonCenter: target = drawPolygonCenterAction_; break;
        case PlanTool::PolygonSide: target = drawPolygonSideAction_; break;
        case PlanTool::PolygonIrregular: target = drawPolygonIrregularAction_; break;
        case PlanTool::Circle3Point: target = drawCircle3PointAction_; break;
        case PlanTool::CircleDiameter: target = drawCircleDiameterAction_; break;
        case PlanTool::Ellipse: target = drawEllipseAction_; break;
        case PlanTool::ArcStartMidEnd: target = drawArcStartMidEndAction_; break;
        case PlanTool::ArcCenterStartEnd: target = drawArcAction_; break;
        case PlanTool::ArcElliptical: target = drawArcEllipticalAction_; break;
        case PlanTool::BezierSingle: target = drawBezierSingleAction_; break;
        case PlanTool::BezierContinuous: target = drawBezierContinuousAction_; break;
        case PlanTool::Spline: target = drawSplineAction_; break;
        case PlanTool::HatchBoundary: target = drawHatchBoundaryAction_; break;
        case PlanTool::HatchSeed: target = drawHatchSeedAction_; break;
        case PlanTool::FillBoundary: target = drawFillBoundaryAction_; break;
        case PlanTool::FillSeed: target = drawFillSeedAction_; break;
        case PlanTool::PlaceSymbol: target = drawSymbolAction_; break;
        case PlanTool::DimensionLinear: target = dimLinearAction_; break;
        case PlanTool::DimensionAngular: target = dimAngularAction_; break;
        case PlanTool::DimensionRadial: target = dimRadialAction_; break;
        case PlanTool::DimensionDiameter: target = dimDiameterAction_; break;
        case PlanTool::DimensionOrdinate: target = dimOrdinateAction_; break;
        case PlanTool::DimensionLeader: target = dimLeaderAction_; break;
        case PlanTool::DimensionDatum: target = dimDatumAction_; break;
    }
    if (target && toolActionGroup_->actions().contains(target)) {
        QSignalBlocker b(toolActionGroup_);
        target->setChecked(true);
    }
}

void MainWindow::onCursorWorldChanged(double xM, double yM, double relDistM, double relAngleDeg) {
    const auto& units = service_->currentProject().units;
    const int prec = std::clamp(units.statusBarPrecision, 0, 6);
    const QString dSym = QString::fromStdString(
        irrigation::core::lengthUnitSymbol(units.distance));
    const double dx = irrigation::core::convertLength(
        xM, irrigation::core::LengthUnit::Meter, units.distance);
    const double dy = irrigation::core::convertLength(
        yM, irrigation::core::LengthUnit::Meter, units.distance);
    const double dd = irrigation::core::convertLength(
        relDistM, irrigation::core::LengthUnit::Meter, units.distance);
    if (coordsStatusLabel_) {
        coordsStatusLabel_->setText(
            QStringLiteral("x,y = %1%3 %4 %2%3")
                .arg(formatNumber(dx, prec), formatNumber(dy, prec), dSym, QString(listSeparator())));
    }
    if (relDistAngleStatusLabel_) {
        relDistAngleStatusLabel_->setText(
            QStringLiteral("d = %1%3  a = %2\u00B0")
                .arg(formatNumber(dd, prec), formatNumber(relAngleDeg, 2), dSym));
    }
}

void MainWindow::onCursorElevationChanged(std::optional<double> zM) {
    lastCursorElevationM_ = zM;
    if (infoPanelMode_ == 7) {
        refreshInfoPanelButton();
    }
}

void MainWindow::onDirectEntryReturnPressed() {
    if (!directEntryEdit_ || !planViewport_) {
        return;
    }
    const QString text = directEntryEdit_->text().trimmed();
    if (text.isEmpty()) {
        return;
    }
    if (planViewport_->submitDirectEntry(text)) {
        directEntryEdit_->clear();
    }
}

void MainWindow::onProjectMutated() {
    refreshSessionUi();
}

void MainWindow::onOpenLayerManagerTriggered() {
    if (!planViewport_) {
        return;
    }
    LayerManagerDialog dlg(service_.get(), planViewport_->currentViewBounds(), this);
    // "Save Current View" must store the live view (Restore View zooms while
    // the dialog is open).
    dlg.setCurrentViewBoundsProvider([this]() {
        return planViewport_ ? planViewport_->currentViewBounds()
                             : irrigation::core::BoundingBox2D{};
    });
    connect(&dlg, &LayerManagerDialog::layersModified,
            this, &MainWindow::onProjectMutated);
    connect(&dlg, &LayerManagerDialog::savedViewApplied,
            this, [this](const irrigation::core::SavedView& view) {
                irrigation::core::BoundingBox2D box;
                box.expand(view.minCorner);
                box.expand(view.maxCorner);
                if (planViewport_) {
                    planViewport_->zoomToBounds(box, 0.0);
                }
            });
    dlg.exec();
    refreshSessionUi();
}

void MainWindow::onUnitPresetTriggered(bool checked) {
    if (!checked) {
        return;
    }

    const QObject* src = sender();
    const auto preset = src == unitUsAction_ ? irrigation::core::UnitPreset::US
                                             : irrigation::core::UnitPreset::Metric;

    const irrigation::core::Status status = service_->setUnitPreset(preset);
    if (!status.ok()) {
        setError(status.error,
                 formatStatusMessage(status, tr("Failed to update unit preset.")));
        refreshSessionUi();
        return;
    }

    clearError();
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Units set to %1").arg(formatUnitPresetShort(preset)),
        kDefaultStatusMessageMs);
}

void MainWindow::onThemeTriggered(bool checked) {
    if (!checked) {
        return;
    }

    const auto mode = sender() == themeDarkAction_
                          ? irrigation::ui::style::ThemeMode::Dark
                          : irrigation::ui::style::ThemeMode::Light;
    setThemeMode(mode);
}

void MainWindow::onOpenCatalogEditorTriggered() {
    (void)openCatalogEditor();
}

void MainWindow::onAboutTriggered() {
    auto dialog = irrigation::ui::style::createAboutDialog(this, themeMode_);
    if (dialog) {
        dialog->exec();
    }
}

void MainWindow::onAutoBackupTimeout() {
    const auto& backupSettings = service_->currentProject().autoBackup;
    const irrigation::core::ProjectSessionState state = service_->sessionState();
    if (!backupSettings.enabled || !state.filePath.has_value() || state.isBackupSession) {
        syncAutoBackupTimer();
        return;
    }

    const auto result = service_->triggerAutoBackup();
    if (result.ok()) {
        const QString backupFile =
            QFileInfo(QString::fromStdWString(result.value->backupPath.wstring()))
                .fileName();
        statusBar()->showMessage(
            tr("Auto-backup saved: %1").arg(backupFile), kDefaultStatusMessageMs);
    } else {
        setError(result.error,
                 result.message.empty() ? tr("Auto-backup failed.")
                                        : QString::fromStdString(result.message));
    }
}

void MainWindow::rebuildUserToolsMenu() {
    if (!userToolsMenu_) {
        return;
    }
    userToolsMenu_->clear();
    if (customizeUserToolsAction_) {
        userToolsMenu_->addAction(customizeUserToolsAction_);
    }
    if (!userTools_.empty()) {
        userToolsMenu_->addSeparator();
        for (std::size_t i = 0; i < userTools_.size(); ++i) {
            const auto& entry = userTools_[i];
            const QString label = entry.name.empty()
                                      ? QFileInfo(QString::fromStdString(entry.executablePath))
                                            .fileName()
                                      : QString::fromStdString(entry.name);
            auto* act = new QAction(label.isEmpty() ? tr("Tool %1").arg(i + 1) : label,
                                    userToolsMenu_);
            act->setData(static_cast<int>(i));
            act->setStatusTip(QString::fromStdString(entry.executablePath));
            connect(act, &QAction::triggered, this, &MainWindow::onLaunchUserToolTriggered);
            userToolsMenu_->addAction(act);
        }
    }
}

void MainWindow::onImportVectorTriggered() {
    const QString filePath = QFileDialog::getOpenFileName(
        this,
        tr("Import Vector / GIS File"),
        QString(),
        tr("Vector & Tabular Files (*.dxf *.dwg *.shp *.mif *.csv *.txt *.xyz);;DXF (*.dxf);;DWG (*.dwg);;Shapefile (*.shp);;MapInfo MIF (*.mif);;CSV / XYZ (*.csv *.txt *.xyz);;All Files (*)"));
    if (filePath.isEmpty()) {
        return;
    }
    auto settings = importExportSettings_;
    const auto result = importVectorFile(filePath, settings);
    if (!result.has_value()) {
        showInteractiveError(tr("Import Error"), tr("Failed to import vector file."));
        return;
    }
    showImportDiagnostics(this, tr("Import"), result->diagnostics);
}

void MainWindow::onImportContoursTriggered() {
    const QString filePath = QFileDialog::getOpenFileName(
        this,
        tr("Import Contours"),
        QString(),
        tr("Contour Files (*.dxf *.dwg *.shp *.mif *.csv *.txt *.xyz);;CSV / XYZ (*.csv *.txt *.xyz);;All Files (*)"));
    if (filePath.isEmpty()) {
        return;
    }
    auto settings = importExportSettings_;
    settings.importAsContours = true;
    const QString ext = QFileInfo(filePath).suffix().toLower();
    if (ext == QStringLiteral("csv") || ext == QStringLiteral("txt")) {
        settings.csvGroupedById = true;
    }
    const auto result = importVectorFile(filePath, settings);
    if (!result.has_value()) {
        showInteractiveError(tr("Import Contours Error"),
                             tr("Failed to import contour file."));
        return;
    }
    showImportDiagnostics(this, tr("Import Contours"), result->diagnostics);
}

void MainWindow::onImportImageTriggered() {
    const QString filePath = QFileDialog::getOpenFileName(
        this,
        tr("Import Raster Image"),
        QString(),
        tr("Image Files (*.png *.jpg *.jpeg *.bmp *.gif *.tif *.tiff *.wmf *.pcx);;All Files (*)"));
    if (filePath.isEmpty()) {
        return;
    }
    irrigation::core::RasterImportOptions opts;
    if (service_->sessionState().filePath.has_value()) {
        const auto choice = QMessageBox::question(
            this,
            tr("Image Path Mode"),
            tr("Store a relative path to the image file (relative to the project directory)?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        opts.relativePath = (choice == QMessageBox::Yes);
        if (opts.relativePath) {
            opts.projectFilePath = *service_->sessionState().filePath;
        }
    }
    const auto id = importRasterImage(filePath, opts);
    if (id == irrigation::core::kInvalidEntityId) {
        showInteractiveError(tr("Import Image Error"),
                             tr("Failed to import raster image."));
    } else if (planViewport_) {
        planViewport_->selectEntities({id});
    }
}

void MainWindow::onExportVectorTriggered() {
    const QString defaultName =
        QStringLiteral("%1.dxf").arg(
            QString::fromStdString(service_->sessionState().displayName));
    const QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("Export CAD / GIS File"),
        defaultName,
        tr("DXF (*.dxf);;DWG (*.dwg);;Shapefile (*.shp);;MapInfo MIF (*.mif);;CSV (*.csv);;All Files (*)"));
    if (filePath.isEmpty()) {
        return;
    }
    irrigation::core::VectorExportOptions opts;
    opts.format = irrigation::core::detectVectorFormat(toFileSystemPath(filePath));
    opts.targetUnit = service_->currentProject().units.distance;
    opts.visibleLayersOnly = true;
    if (!exportVectorFile(filePath, opts)) {
        showInteractiveError(tr("Export Vector Error"),
                             tr("Failed to export CAD / GIS file."));
    }
}

void MainWindow::onRepairProjectTriggered() {
    const bool hasEntities = !service_->currentProject().entities.empty();
    const bool hasFile = service_->sessionState().filePath.has_value();

    std::optional<irrigation::core::RepairReport> report;
    if (!hasEntities && !hasFile) {
        const QString filePath = QFileDialog::getOpenFileName(
            this,
            tr("Select Project File to Repair"),
            QString(),
            projectFileFilter());
        if (filePath.isEmpty()) {
            return;
        }
        report = repairProjectFileOnDisk(filePath);
    } else {
        report = repairCurrentProject();
    }

    if (!report.has_value()) {
        showInteractiveError(tr("Repair Error"), tr("Failed to repair project."));
        return;
    }
    RepairSummaryDialog dlg(*report, service_->currentProject().units, this);
    dlg.exec();
}

void MainWindow::onCompressProjectTriggered() {
    const auto report = compressCurrentProject();
    if (!report.has_value()) {
        showInteractiveError(tr("Compress Error"), tr("Failed to compress project."));
        return;
    }
    QMessageBox::information(
        this,
        tr("Compress Project"),
        tr("Compacted %1 entity ID(s).\nNext UID: %2 -> %3")
            .arg(report->entitiesCompacted)
            .arg(static_cast<qulonglong>(report->previousNextUid))
            .arg(static_cast<qulonglong>(report->newNextUid)));
}

void MainWindow::onScaleImageTriggered() {
    if (!planViewport_) {
        return;
    }
    irrigation::core::EntityId targetImageId = irrigation::core::kInvalidEntityId;
    const auto& proj = service_->currentProject();
    for (const auto id : planViewport_->selectedEntityIds()) {
        if (const auto* ent = proj.findEntity(id)) {
            if (std::holds_alternative<irrigation::core::RasterImageEntity>(*ent)) {
                targetImageId = id;
                break;
            }
        }
    }
    if (targetImageId == irrigation::core::kInvalidEntityId) {
        QMessageBox::information(
            this,
            tr("Scale Image"),
            tr("Select a raster image entity on the plan before scaling."));
        return;
    }
    const auto* raster =
        std::get_if<irrigation::core::RasterImageEntity>(proj.findEntity(targetImageId));
    const irrigation::core::Point2D p1 = raster->origin;
    const irrigation::core::Point2D p2{raster->origin.x + raster->widthM, raster->origin.y};

    ScaleImageDialog dlg(proj.units, p1, p2, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    if (!scaleRasterImageByTwoPoints(
             targetImageId, dlg.point1(), dlg.point2(), dlg.targetDistanceM())
             .has_value()) {
        showInteractiveError(tr("Scale Image Error"),
                             tr("Failed to scale raster image."));
    }
}

void MainWindow::onConvertLinesToPipesTriggered() {
    const auto res = convertSelectedLinesToPipes();
    if (!res.has_value()) {
        showInteractiveError(tr("Convert Lines to Pipes"),
                             tr("Failed to convert selected lines to pipes."));
    }
}

void MainWindow::onConvertSymbolsToOutletsTriggered() {
    const auto res = convertSelectedSymbolsToOutlets();
    if (!res.has_value()) {
        showInteractiveError(tr("Convert Symbols to Outlets"),
                             tr("Failed to convert selected symbols to outlets."));
    }
}

void MainWindow::onImportExportSettingsTriggered() {
    ImportExportSettingsDialog dlg(importExportSettings_, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    setImportExportSettings(dlg.settings());
    statusBar()->showMessage(tr("Import/Export settings updated"), kDefaultStatusMessageMs);
}

void MainWindow::onCustomizeUserToolsTriggered() {
    UserToolsDialog dlg(userTools_, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    userTools_ = dlg.tools();
    UserToolsDialog::saveTools(userTools_);
    rebuildUserToolsMenu();
    statusBar()->showMessage(tr("User tools updated"), kDefaultStatusMessageMs);
}

void MainWindow::onLaunchUserToolTriggered() {
    const auto* act = qobject_cast<QAction*>(sender());
    if (!act) {
        return;
    }
    const int idx = act->data().toInt();
    if (idx < 0 || static_cast<std::size_t>(idx) >= userTools_.size()) {
        return;
    }
    const auto& entry = userTools_[static_cast<std::size_t>(idx)];
    const QString exe = QString::fromStdString(entry.executablePath).trimmed();
    if (exe.isEmpty()) {
        setError(irrigation::core::ErrorCode::InvalidArgument,
                 tr("User tool has no executable path configured."));
        showInteractiveError(tr("User Tool Error"), lastError_);
        return;
    }
    const QStringList args = QProcess::splitCommand(QString::fromStdString(entry.arguments));
    const QString workDir = QString::fromStdString(entry.workingDirectory).trimmed();
    if (!QProcess::startDetached(exe, args, workDir)) {
        setError(irrigation::core::ErrorCode::IoError,
                 tr("Failed to launch user tool: %1").arg(exe));
        showInteractiveError(tr("User Tool Error"), lastError_);
        return;
    }
    clearError();
    statusBar()->showMessage(
        tr("Launched %1").arg(QString::fromStdString(entry.name)),
        kDefaultStatusMessageMs);
}

// ============================================================================
// Phase 2B: 14-menu, 11-toolbar, SettingsSheet, 6-panel status bar & helpers
// ============================================================================

void MainWindow::onRedrawTriggered() {
    if (planViewport_) {
        planViewport_->refreshFromProject();
        planViewport_->update();
    }
    if (birdsEye_) {
        birdsEye_->refreshFromProject();
    }
    statusBar()->showMessage(tr("Redrawn."), kDefaultStatusMessageMs);
}

void MainWindow::onDynamicPanTriggered() {
    if (planViewport_) {
        planViewport_->setActiveTool(PlanTool::DynamicPan);
        statusBar()->showMessage(tr("Dynamic Pan active: drag canvas to pan."), kDefaultStatusMessageMs);
    }
}

void MainWindow::onTileWindowsTriggered() {
    if (layerBarDock_) {
        layerBarDock_->setFloating(false);
        layerBarDock_->show();
    }
    if (birdsEyeDock_ && birdsEyeDock_->isVisible()) {
        birdsEyeDock_->setFloating(true);
        birdsEyeDock_->resize(260, 200);
    }
    statusBar()->showMessage(tr("Windows arranged."), kDefaultStatusMessageMs);
}

void MainWindow::onHelpTopicsTriggered() {
    HelpTopicsDialog dlg(this);
    dlg.exec();
}

void MainWindow::onReportsPrintSetupTriggered() {
    QPrinter printer(QPrinter::HighResolution);
    QPageSetupDialog dlg(&printer, this);
    dlg.setWindowTitle(tr("Reports Print Setup"));
    if (dlg.exec() == QDialog::Accepted) {
        statusBar()->showMessage(tr("Reports print setup updated."), kDefaultStatusMessageMs);
    }
}

void MainWindow::onOpenRunningSnapsDialogTriggered() {
    RunningSnapsDialog dlg(
        uiPrefs_.runningSnapsEnabled,
        uiPrefs_.runningSnapModes,
        uiPrefs_.percentSnapValue,
        uiPrefs_.showSnapAperture,
        uiPrefs_.showSnapPreview,
        uiPrefs_.snapPreviewColor,
        this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    uiPrefs_.runningSnapsEnabled = dlg.runningSnapsEnabled();
    uiPrefs_.runningSnapModes = dlg.activeSnapModes();
    uiPrefs_.percentSnapValue = dlg.percentSnapValue();
    uiPrefs_.showSnapAperture = dlg.showAperture();
    uiPrefs_.showSnapPreview = dlg.showPreview();
    uiPrefs_.snapPreviewColor = dlg.previewColor();
    saveSettingsSheetUiPreferences();
    if (planViewport_) {
        planViewport_->setPercentSnapValue(uiPrefs_.percentSnapValue);
        planViewport_->setRunningSnaps(
            uiPrefs_.runningSnapsEnabled ? uiPrefs_.runningSnapModes
                                         : std::vector<irrigation::core::SnapMode>{});
        planViewport_->setShowSnapAperture(uiPrefs_.showSnapAperture);
        planViewport_->setShowSnapPreview(uiPrefs_.showSnapPreview, uiPrefs_.snapPreviewColor);
    }
    statusBar()->showMessage(tr("Running snaps updated."), kDefaultStatusMessageMs);
}

void MainWindow::onCycleInfoPanelTriggered() {
    cycleInfoPanelMode();
}

void MainWindow::onToggleSelectionFilterTriggered() {
    if (!planViewport_) {
        return;
    }
    static irrigation::core::SelectionFilter savedFilter;
    const auto current = planViewport_->selectionFilter();
    if (current.isActive()) {
        savedFilter = current;
        applySelectionFilter({});
        statusBar()->showMessage(tr("Selection filter turned OFF."), kDefaultStatusMessageMs);
    } else if (savedFilter.isActive()) {
        applySelectionFilter(savedFilter);
        statusBar()->showMessage(tr("Selection filter turned ON."), kDefaultStatusMessageMs);
    } else {
        onSelectionFilterTriggered();
    }
}

void MainWindow::onModifyChangeTypeTriggered() {
    if (!planViewport_ || !service_ || !planViewport_->geometryEditor()) {
        return;
    }
    const auto ids = planViewport_->selectedEntityIds();
    if (ids.empty()) {
        statusBar()->showMessage(tr("Select one or more entities first."), kDefaultStatusMessageMs);
        return;
    }
    const auto& proj = service_->currentProject();
    const auto* firstEnt = proj.findEntity(ids.front());
    if (!firstEnt) {
        return;
    }
    const auto entityType = irrigation::core::getEntityType(*firstEnt);
    MatchChangeDialog dlg(MatchChangeDialog::Mode::ChangeType, entityType, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    const QStringList matched = dlg.matchedFieldList();
    const QStringList changed = dlg.changedFieldList();
    if (changed.isEmpty()) {
        statusBar()->showMessage(tr("No change fields selected."), kDefaultStatusMessageMs);
        return;
    }

    irrigation::core::ChangeTypeMatchSpec match;
    irrigation::core::ChangeTypeApplySpec apply;
    const auto& base = irrigation::core::getEntityBase(*firstEnt);
    if (matched.contains(QStringLiteral("Layer"), Qt::CaseInsensitive)) {
        match.layerName = base.layer;
    }
    if (const auto* prim = std::get_if<irrigation::core::GeometricPrimitiveEntity>(firstEnt)) {
        if (matched.contains(QStringLiteral("Line Type"), Qt::CaseInsensitive)) {
            match.lineType = prim->lineType;
        }
        if (matched.contains(QStringLiteral("Line Width"), Qt::CaseInsensitive)) {
            match.lineWidth = prim->lineWidth;
        }
        if (changed.contains(QStringLiteral("Layer"), Qt::CaseInsensitive)) {
            apply.layerName = prim->base.layer;
        }
        if (changed.contains(QStringLiteral("Line Type"), Qt::CaseInsensitive)) {
            apply.lineType = prim->lineType;
        }
        if (changed.contains(QStringLiteral("Line Width"), Qt::CaseInsensitive)) {
            apply.lineWidth = prim->lineWidth;
        }
    }

    int changedCount = 0;
    const auto st = service_->applyMutation("Change Type", [&](irrigation::core::Project& p) {
        auto r = planViewport_->geometryEditor()->changeType(p, ids, match, apply);
        if (!r.ok()) {
            return irrigation::core::Status::failure(r.error, r.message);
        }
        changedCount = *r.value;
        if (changedCount == 0) {
            // Roll back: a no-op must not leave an undo entry / dirty flag.
            return irrigation::core::Status::failure(irrigation::core::ErrorCode::NotFound,
                                                     std::string{});
        }
        return irrigation::core::Status::success();
    });
    if (changedCount == 0 && st.error == irrigation::core::ErrorCode::NotFound &&
        st.message.empty()) {
        statusBar()->showMessage(tr("No matching entities changed."), kDefaultStatusMessageMs);
        return;
    }
    if (!st.ok()) {
        showInteractiveError(tr("Change Type"), QString::fromStdString(st.message));
        return;
    }
    statusBar()->showMessage(tr("Changed %1 entity(ies).").arg(changedCount), kDefaultStatusMessageMs);
    refreshSessionUi();
    refreshUndoRedoActions();
}

void MainWindow::onDoubleLineTriggered() {
    if (!planViewport_) {
        return;
    }
    DoubleLineDialog dlg(0.25, 0.25, false, this);
    if (dlg.exec() != QDialog::Accepted) {
        onViewportToolChanged(planViewport_->activeTool());
        return;
    }
    planViewport_->setDoubleLineParams(dlg.leftOffset(), dlg.rightOffset(), dlg.solidFill());
    planViewport_->setActiveTool(PlanTool::DoubleLine);
    statusBar()->showMessage(tr("Double Line active: click vertices; Enter or Right-click -> Done."),
                             kDefaultStatusMessageMs);
}

void MainWindow::onPolygonCenterTriggered() {
    if (!planViewport_) {
        return;
    }
    PolygonDialog dlg(6, true, true, this);
    if (dlg.exec() != QDialog::Accepted) {
        onViewportToolChanged(planViewport_->activeTool());
        return;
    }
    planViewport_->setPolygonParams(dlg.sides(), dlg.circumscribe());
    planViewport_->setActiveTool(PlanTool::PolygonCenter);
}

void MainWindow::onPolygonSideTriggered() {
    if (!planViewport_) {
        return;
    }
    PolygonDialog dlg(6, false, true, this);
    if (dlg.exec() != QDialog::Accepted) {
        onViewportToolChanged(planViewport_->activeTool());
        return;
    }
    planViewport_->setPolygonParams(dlg.sides(), dlg.circumscribe());
    planViewport_->setActiveTool(PlanTool::PolygonSide);
}

void MainWindow::onHatchSelectionTriggered() {
    if (!planViewport_ || !service_) {
        return;
    }
    const auto ids = planViewport_->selectedEntityIds();
    if (ids.empty()) {
        statusBar()->showMessage(tr("Select one or more closed boundaries to hatch."),
                                 kDefaultStatusMessageMs);
        return;
    }
    QStringList layers;
    for (const auto& l : service_->currentProject().layers) {
        layers.push_back(QString::fromStdString(l.name));
    }
    HatchDialog dlg(layers.isEmpty() ? QStringList{QStringLiteral("DRAWING")} : layers, false, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    int created = 0;
    const auto st = service_->applyMutation("Hatch Selection", [&](irrigation::core::Project& p) {
        for (const auto id : ids) {
            const auto* ent = p.findEntity(id);
            const auto* prim = ent ? std::get_if<irrigation::core::GeometricPrimitiveEntity>(ent) : nullptr;
            if (!prim || prim->points.size() < 2) {
                continue;
            }
            irrigation::core::GeometricPrimitiveEntity hatch;
            hatch.base.layer = dlg.layer().toStdString();
            hatch.kind = irrigation::core::GeometricPrimitiveKind::Hatch;
            hatch.points = prim->points;
            if (prim->kind == irrigation::core::GeometricPrimitiveKind::Rectangle &&
                prim->points.size() == 2) {
                const auto& a = prim->points[0];
                const auto& b = prim->points[1];
                hatch.points = {a, {b.x, a.y}, b, {a.x, b.y}};
            }
            hatch.closed = true;
            const QColor c = dlg.color();
            hatch.color = {static_cast<std::uint8_t>(c.red()),
                           static_cast<std::uint8_t>(c.green()),
                           static_cast<std::uint8_t>(c.blue()),
                           255};
            hatch.lineType = dlg.lineType();
            hatch.lineWidth = dlg.lineWidth();
            hatch.styleName = dlg.patternName().toStdString();
            hatch.radiusA = dlg.scale();
            hatch.rotationDeg = dlg.angleDeg();
            p.addEntity(std::move(hatch));
            ++created;
        }
        return irrigation::core::Status::success();
    });
    if (!st.ok()) {
        showInteractiveError(tr("Hatch Selection"), QString::fromStdString(st.message));
        return;
    }
    statusBar()->showMessage(tr("Created %1 hatch entity(ies).").arg(created), kDefaultStatusMessageMs);
    refreshSessionUi();
}

void MainWindow::onHatchBoundaryTriggered() {
    if (!planViewport_ || !service_) {
        return;
    }
    QStringList layers;
    for (const auto& l : service_->currentProject().layers) {
        layers.push_back(QString::fromStdString(l.name));
    }
    HatchDialog dlg(layers.isEmpty() ? QStringList{QStringLiteral("DRAWING")} : layers, true, this);
    if (dlg.exec() != QDialog::Accepted) {
        onViewportToolChanged(planViewport_->activeTool());
        return;
    }
    planViewport_->setHatchParams(dlg.patternName(), dlg.scale(), dlg.angleDeg(), dlg.showBoundary());
    planViewport_->setActiveTool(PlanTool::HatchBoundary);
}

void MainWindow::onHatchSeedTriggered() {
    if (!planViewport_ || !service_) {
        return;
    }
    QStringList layers;
    for (const auto& l : service_->currentProject().layers) {
        layers.push_back(QString::fromStdString(l.name));
    }
    HatchDialog dlg(layers.isEmpty() ? QStringList{QStringLiteral("DRAWING")} : layers, false, this);
    if (dlg.exec() != QDialog::Accepted) {
        onViewportToolChanged(planViewport_->activeTool());
        return;
    }
    planViewport_->setHatchParams(dlg.patternName(), dlg.scale(), dlg.angleDeg(), dlg.showBoundary());
    planViewport_->setActiveTool(PlanTool::HatchSeed);
}

void MainWindow::onFillSelectionTriggered() {
    if (!planViewport_ || !service_) {
        return;
    }
    const auto ids = planViewport_->selectedEntityIds();
    if (ids.empty()) {
        statusBar()->showMessage(tr("Select one or more closed boundaries to fill."),
                                 kDefaultStatusMessageMs);
        return;
    }
    int created = 0;
    const auto st = service_->applyMutation("Fill Selection", [&](irrigation::core::Project& p) {
        for (const auto id : ids) {
            const auto* ent = p.findEntity(id);
            const auto* prim = ent ? std::get_if<irrigation::core::GeometricPrimitiveEntity>(ent) : nullptr;
            if (!prim || prim->points.size() < 2) {
                continue;
            }
            irrigation::core::GeometricPrimitiveEntity fill;
            fill.base.layer = prim->base.layer;
            fill.kind = irrigation::core::GeometricPrimitiveKind::Fill;
            fill.points = prim->points;
            if (prim->kind == irrigation::core::GeometricPrimitiveKind::Rectangle &&
                prim->points.size() == 2) {
                const auto& a = prim->points[0];
                const auto& b = prim->points[1];
                fill.points = {a, {b.x, a.y}, b, {a.x, b.y}};
            }
            fill.closed = true;
            fill.filled = true;
            fill.color = prim->color;
            p.addEntity(std::move(fill));
            ++created;
        }
        return irrigation::core::Status::success();
    });
    if (!st.ok()) {
        showInteractiveError(tr("Fill Selection"), QString::fromStdString(st.message));
        return;
    }
    statusBar()->showMessage(tr("Created %1 fill entity(ies).").arg(created), kDefaultStatusMessageMs);
    refreshSessionUi();
}

void MainWindow::onFillBoundaryTriggered() {
    if (planViewport_) {
        planViewport_->setActiveTool(PlanTool::FillBoundary);
    }
}

void MainWindow::onFillSeedTriggered() {
    if (planViewport_) {
        planViewport_->setActiveTool(PlanTool::FillSeed);
    }
}

void MainWindow::onDimensionSettingsTriggered() {
    QStringList layers;
    if (service_) {
        for (const auto& l : service_->currentProject().layers) {
            layers.push_back(QString::fromStdString(l.name));
        }
    }
    DimensionSettingsDialog dlg(layers.isEmpty() ? QStringList{QStringLiteral("DRAWING")} : layers, this);
    PlanViewportWidget::DimensionStyle style;
    if (planViewport_) {
        style = planViewport_->dimensionStyle();
    }
    dlg.setLayer(style.layer);
    dlg.setModeIndex(style.modeIndex);
    dlg.setDirectionIndex(style.directionIndex);
    dlg.setAngleDeg(style.angleDeg);
    dlg.setExtensionOffset(style.extensionOffset);
    dlg.setExtensionAbove(style.extensionAbove);
    dlg.setExtensionBelow(style.extensionBelow);
    dlg.setArrowType(style.arrowType);
    dlg.setArrowSize(style.arrowSize);
    dlg.setArrowAngleDeg(style.arrowAngleDeg);
    dlg.setTextPrefix(style.textPrefix);
    dlg.setTextSuffix(style.textSuffix);
    dlg.setTextOverwrite(style.textOverwrite);
    dlg.setTextOverwriteValue(style.textOverwriteValue);
    dlg.setTextHeight(style.textHeight);
    dlg.setCharSpacePct(style.charSpacePct);
    dlg.setSlantAngleDeg(style.slantAngleDeg);
    if (dlg.exec() == QDialog::Accepted) {
        if (planViewport_) {
            style.layer = dlg.layer();
            style.modeIndex = dlg.modeIndex();
            style.directionIndex = dlg.directionIndex();
            style.angleDeg = dlg.angleDeg();
            style.extensionOffset = dlg.extensionOffset();
            style.extensionAbove = dlg.extensionAbove();
            style.extensionBelow = dlg.extensionBelow();
            style.arrowType = dlg.arrowType();
            style.arrowSize = dlg.arrowSize();
            style.arrowAngleDeg = dlg.arrowAngleDeg();
            style.textPrefix = dlg.textPrefix();
            style.textSuffix = dlg.textSuffix();
            style.textOverwrite = dlg.textOverwrite();
            style.textOverwriteValue = dlg.textOverwriteValue();
            style.textHeight = dlg.textHeight();
            style.charSpacePct = dlg.charSpacePct();
            style.slantAngleDeg = dlg.slantAngleDeg();
            planViewport_->setDimensionStyle(style);
        }
        statusBar()->showMessage(tr("Dimension settings updated."), kDefaultStatusMessageMs);
    }
}

void MainWindow::onLeaderDatumSettingsTriggered() {
    using ViewDatumMode = PlanViewportWidget::LeaderDatumStyle::DatumMode;
    using DlgDatumMode = LeaderDatumSettingsDialog::DatumMode;
    LeaderDatumSettingsDialog dlg(this);
    PlanViewportWidget::LeaderDatumStyle style;
    if (planViewport_) {
        style = planViewport_->leaderDatumStyle();
    }
    switch (style.datumMode) {
        case ViewDatumMode::X: dlg.setDatumMode(DlgDatumMode::X); break;
        case ViewDatumMode::Y: dlg.setDatumMode(DlgDatumMode::Y); break;
        case ViewDatumMode::XY: dlg.setDatumMode(DlgDatumMode::XY); break;
    }
    dlg.setText(style.leaderText);
    dlg.setOffset(style.offset);
    dlg.setShoulderLength(style.shoulderLength);
    dlg.setArrowType(style.arrowType);
    dlg.setArrowSize(style.arrowSize);
    dlg.setArrowAngleDeg(style.arrowAngleDeg);
    if (dlg.exec() == QDialog::Accepted) {
        if (planViewport_) {
            switch (dlg.datumMode()) {
                case DlgDatumMode::X: style.datumMode = ViewDatumMode::X; break;
                case DlgDatumMode::Y: style.datumMode = ViewDatumMode::Y; break;
                case DlgDatumMode::XY: style.datumMode = ViewDatumMode::XY; break;
            }
            style.leaderText = dlg.text().trimmed();
            style.offset = dlg.offset();
            style.shoulderLength = dlg.shoulderLength();
            style.arrowType = dlg.arrowType();
            style.arrowSize = dlg.arrowSize();
            style.arrowAngleDeg = dlg.arrowAngleDeg();
            planViewport_->setLeaderDatumStyle(style);
        }
        statusBar()->showMessage(tr("Leader / Datum settings updated."), kDefaultStatusMessageMs);
    }
}

void MainWindow::onSymbolToolTriggered() {
    if (!planViewport_ || !service_) {
        return;
    }
    QStringList layers;
    for (const auto& l : service_->currentProject().layers) {
        layers.push_back(QString::fromStdString(l.name));
    }
    SymbolDialog dlg(layers.isEmpty() ? QStringList{QStringLiteral("DRAWING_SYMBOLS")} : layers, {}, 0, this);
    if (dlg.exec() != QDialog::Accepted) {
        onViewportToolChanged(planViewport_->activeTool());
        return;
    }
    planViewport_->setSymbolParams(dlg.symbolName(), dlg.width(), dlg.height(), dlg.orientationDeg());
    planViewport_->setActiveTool(PlanTool::PlaceSymbol);
}

void MainWindow::onCreateSymbolTriggered() {
    if (!planViewport_ || planViewport_->selectedEntityIds().empty()) {
        statusBar()->showMessage(tr("Select one or more entities to create a symbol."),
                                 kDefaultStatusMessageMs);
        return;
    }
    CreateSymbolDialog dlg(uiPrefs_.drawingSymbolsPath, this);
    if (dlg.exec() == QDialog::Accepted) {
        statusBar()->showMessage(tr("Symbol \"%1\" registered.").arg(dlg.symbolName()),
                                 kDefaultStatusMessageMs);
    }
}

void MainWindow::onCreateWettedRadiiTriggered() {
    if (!service_) {
        return;
    }
    int created = 0;
    const auto st = service_->applyMutation("Create Wetted Radii", [&](irrigation::core::Project& p) {
        for (auto& [id, ent] : p.entities) {
            Q_UNUSED(id);
            if (auto* out = std::get_if<irrigation::core::OutletEntity>(&ent)) {
                if (!out->wettedRadius.has_value()) {
                    irrigation::core::WettedRadiusArc arc;
                    arc.radiusM = out->radiusM > 0.0 ? out->radiusM : 5.0;
                    arc.startAngleDeg = out->orientationDeg;
                    arc.includedAngleDeg = out->arcDeg;
                    out->wettedRadius = arc;
                    ++created;
                }
            }
        }
        return irrigation::core::Status::success();
    });
    if (!st.ok()) {
        showInteractiveError(tr("Create Wetted Radii"), QString::fromStdString(st.message));
        return;
    }
    statusBar()->showMessage(tr("Created %1 wetted radius arc(s).").arg(created), kDefaultStatusMessageMs);
    refreshSessionUi();
}

void MainWindow::onLinearCopyTriggered() {
    if (!planViewport_ || !service_ || !planViewport_->geometryEditor() ||
        planViewport_->selectedEntityIds().empty()) {
        statusBar()->showMessage(tr("No entities selected."), kDefaultStatusMessageMs);
        return;
    }
    LinearCopyDialog dlg(1, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    bool ok = false;
    const QString text = QInputDialog::getText(
        this, tr("Linear Copy"), tr("Step X%2Y (%1):").arg(lengthUnitSymbolText(), QString(listSeparator())), QLineEdit::Normal,
        formatNumber(2.0, 1) + listSeparator() + formatNumber(0.0, 1), &ok);
    if (!ok) {
        return;
    }
    const auto step = irrigation::core::parseCoordinatePair(
        text.toStdString(), service_->currentProject().units);
    if (!step.has_value()) {
        showInteractiveError(tr("Linear Copy"), tr("Invalid X,Y step."));
        return;
    }
    const auto ids = planViewport_->selectedEntityIds();
    const int copies = dlg.copies();
    const auto st = service_->applyMutation("Copy Linear", [&](irrigation::core::Project& p) {
        auto r = planViewport_->geometryEditor()->copyLinear(p, ids, *step, copies);
        return r.ok() ? irrigation::core::Status::success()
                      : irrigation::core::Status::failure(r.error, r.message);
    });
    if (!st.ok()) showInteractiveError(tr("Linear Copy"), QString::fromStdString(st.message));
    refreshSessionUi();
    refreshUndoRedoActions();
}

void MainWindow::onRadialCopyTriggered() {
    if (!planViewport_ || !service_ || !planViewport_->geometryEditor() ||
        planViewport_->selectedEntityIds().empty()) {
        statusBar()->showMessage(tr("No entities selected."), kDefaultStatusMessageMs);
        return;
    }
    // Rotation centre: defaults to the centre of the selection's extents,
    // editable in the dialog.
    irrigation::core::Point2D defaultCentre{0.0, 0.0};
    if (const auto sel = planViewport_->selectionWorldBounds(); sel.valid) {
        defaultCentre = sel.center();
    }
    RadialCopyDialog dlg(4, 360.0, this);
    dlg.setCenter(defaultCentre);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const auto centre = std::optional<irrigation::core::Point2D>(dlg.center().value_or(defaultCentre));
    const auto ids = planViewport_->selectedEntityIds();
    const double span = dlg.spanAngleDeg();
    const int copies = dlg.copies();
    const auto st = service_->applyMutation("Copy Radial", [&](irrigation::core::Project& p) {
        auto r = planViewport_->geometryEditor()->copyRadial(p, ids, *centre, span, copies);
        return r.ok() ? irrigation::core::Status::success()
                      : irrigation::core::Status::failure(r.error, r.message);
    });
    if (!st.ok()) showInteractiveError(tr("Radial Copy"), QString::fromStdString(st.message));
    refreshSessionUi();
    refreshUndoRedoActions();
}

void MainWindow::onMultipleCopyTriggered() {
    if (!planViewport_ || !service_ || !planViewport_->geometryEditor() ||
        planViewport_->selectedEntityIds().empty()) {
        statusBar()->showMessage(tr("No entities selected."), kDefaultStatusMessageMs);
        return;
    }
    bool ok = false;
    const QString text = QInputDialog::getText(
        this, tr("Multiple Copy"), tr("Delta X%2Y (%1):").arg(lengthUnitSymbolText(), QString(listSeparator())), QLineEdit::Normal,
        formatNumber(2.0, 1) + listSeparator() + formatNumber(0.0, 1), &ok);
    if (!ok) {
        return;
    }
    const auto step = irrigation::core::parseCoordinatePair(
        text.toStdString(), service_->currentProject().units);
    if (!step.has_value()) {
        showInteractiveError(tr("Multiple Copy"), tr("Invalid X,Y delta."));
        return;
    }
    const auto ids = planViewport_->selectedEntityIds();
    const auto st = service_->applyMutation("Multiple Copy", [&](irrigation::core::Project& p) {
        auto r = planViewport_->geometryEditor()->copyLinear(p, ids, *step, 1);
        return r.ok() ? irrigation::core::Status::success()
                      : irrigation::core::Status::failure(r.error, r.message);
    });
    if (!st.ok()) showInteractiveError(tr("Multiple Copy"), QString::fromStdString(st.message));
    refreshSessionUi();
    refreshUndoRedoActions();
}

void MainWindow::onResizeDialogTriggered() {
    if (!planViewport_ || !service_ || !planViewport_->geometryEditor() ||
        planViewport_->selectedEntityIds().empty()) {
        statusBar()->showMessage(tr("No entities selected."), kDefaultStatusMessageMs);
        return;
    }
    const auto& proj = service_->currentProject();
    const auto id = planViewport_->selectedEntityIds().front();
    irrigation::core::Point2D defaultAnchor{0.0, 0.0};
    if (const auto* ent = proj.findEntity(id)) {
        const auto b = PlanViewportWidget::entityWorldBounds(proj, *ent);
        if (b.valid) {
            defaultAnchor = {b.min.x, b.min.y};
        }
    }
    ResizeDialog dlg(1.5, false, defaultAnchor.x, defaultAnchor.y, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const double sf = dlg.scaleFactor();
    const irrigation::core::Point2D anchor = dlg.specifyCoordinates()
                                                 ? irrigation::core::Point2D{dlg.anchorX(), dlg.anchorY()}
                                                 : defaultAnchor;
    const auto st = service_->applyMutation("Resize Entity", [&](irrigation::core::Project& p) {
        return planViewport_->geometryEditor()->resizeEntity(p, id, sf, sf, anchor);
    });
    if (!st.ok()) showInteractiveError(tr("Resize"), QString::fromStdString(st.message));
    refreshSessionUi();
    refreshUndoRedoActions();
}

void MainWindow::onEditPlotTemplateFileTriggered() {
    onPlotTemplateEditorTriggered();
}

void MainWindow::onMakeActiveAreaTriggered() {
    if (!planViewport_ || planViewport_->selectedEntityIds().empty()) {
        statusBar()->showMessage(tr("Select entities defining the active plot area."),
                                 kDefaultStatusMessageMs);
        return;
    }
    const auto& proj = service_->currentProject();
    irrigation::core::BoundingBox2D box;
    for (const auto id : planViewport_->selectedEntityIds()) {
        if (const auto* ent = proj.findEntity(id)) {
            const auto b = PlanViewportWidget::entityWorldBounds(proj, *ent);
            if (b.valid) {
                box.expand(b.min);
                box.expand(b.max);
            }
        }
    }
    if (!box.valid) {
        return;
    }
    // The active area is a paper rectangle in millimetres relative to the
    // sheet's lower-left corner. Map the selected world extents through the
    // placed plot layout (its world origin and print scale).
    if (!lastPlotLayout_.has_value() || lastPlotLayout_->printScaleDenominator <= 0.0) {
        statusBar()->showMessage(
            tr("Place a plot layout first (Draw > Plot Layout) so the selection can be "
               "mapped to paper coordinates."),
            kDefaultStatusMessageMs);
        return;
    }
    const auto& layout = *lastPlotLayout_;
    const double mmPerM = 1000.0 / layout.printScaleDenominator;
    const double paperWmm = layout.worldWidthM * mmPerM;
    const double paperHmm = layout.worldHeightM * mmPerM;
    double x0 = (box.min.x - layout.worldOrigin.x) * mmPerM;
    double y0 = (box.min.y - layout.worldOrigin.y) * mmPerM;
    double x1 = (box.max.x - layout.worldOrigin.x) * mmPerM;
    double y1 = (box.max.y - layout.worldOrigin.y) * mmPerM;
    if (paperWmm > 0.0 && paperHmm > 0.0) {
        x0 = std::clamp(x0, 0.0, paperWmm);
        x1 = std::clamp(x1, 0.0, paperWmm);
        y0 = std::clamp(y0, 0.0, paperHmm);
        y1 = std::clamp(y1, 0.0, paperHmm);
    }
    if (x1 - x0 <= 0.0 || y1 - y0 <= 0.0) {
        statusBar()->showMessage(tr("The selection lies outside the plot layout sheet."),
                                 kDefaultStatusMessageMs);
        return;
    }
    irrigation::core::PlotTemplate tpl = activePlotTemplate_;
    tpl.activeAreaMm = {x0, y0, x1 - x0, y1 - y0};
    setActivePlotTemplate(tpl);
    statusBar()->showMessage(tr("Active area updated from selection."), kDefaultStatusMessageMs);
}

void MainWindow::onMakeLegendTriggered() {
    if (!planViewport_ || planViewport_->selectedEntityIds().empty()) {
        statusBar()->showMessage(tr("Select legend placeholder entities first."),
                                 kDefaultStatusMessageMs);
        return;
    }
    onPlotTemplateEditorTriggered();
}

void MainWindow::onMoveFillsToBackTriggered() {
    if (!planViewport_ || !planViewport_->geometryEditor() || !service_) {
        return;
    }
    std::vector<irrigation::core::EntityId> fillIds;
    for (const auto& [uid, ent] : service_->currentProject().entities) {
        if (const auto* prim = std::get_if<irrigation::core::GeometricPrimitiveEntity>(&ent)) {
            if (prim->kind == irrigation::core::GeometricPrimitiveKind::Fill) {
                fillIds.push_back(uid);
            }
        }
    }
    if (fillIds.empty()) {
        statusBar()->showMessage(tr("No fill entities found."), kDefaultStatusMessageMs);
        return;
    }
    const auto* editor = planViewport_->geometryEditor();
    const auto st = service_->applyMutation(
        "Move Fills to Back",
        [&](irrigation::core::Project& p) { return editor->sendToBack(p, fillIds); });
    if (!st.ok()) {
        showInteractiveError(tr("Move Fills to Back"), QString::fromStdString(st.message));
        return;
    }
    refreshSessionUi();
}

void MainWindow::onSavePlotTemplateFileTriggered() {
    // The active template is stored in the project's UI settings; make sure
    // the latest edits are committed there (marks the project dirty) and say
    // so truthfully - it is written to disk with the next project save.
    if (!commitUiSettingsChange(tr("Change Plot Template"))) {
        showInteractiveError(tr("Save Template"), tr("Failed to store the plot template."));
        return;
    }
    statusBar()->showMessage(
        tr("Plot template \"%1\" stored in the project; save the project to keep it.")
            .arg(QString::fromStdString(activePlotTemplate_.name)),
        kDefaultStatusMessageMs);
}

void MainWindow::onSelectEntitiesOnLayer(const QString& layerName) {
    if (!planViewport_ || !service_) {
        return;
    }
    const std::string target = layerName.toStdString();
    std::vector<irrigation::core::EntityId> ids;
    for (const auto& [id, ent] : service_->currentProject().entities) {
        if (irrigation::core::getEntityBase(ent).layer == target) {
            ids.push_back(id);
        }
    }
    planViewport_->selectEntities(ids);
    statusBar()->showMessage(
        tr("Selected %1 entity(ies) on layer \"%2\".").arg(ids.size()).arg(layerName),
        kDefaultStatusMessageMs);
}

void MainWindow::onMoveSelectionToLayer(const QString& layerName) {
    if (!planViewport_ || !service_) {
        return;
    }
    const auto ids = planViewport_->selectedEntityIds();
    if (ids.empty()) {
        statusBar()->showMessage(tr("No entities selected."), kDefaultStatusMessageMs);
        return;
    }
    const std::string target = layerName.toStdString();
    const auto st = service_->applyMutation("Move Selection to Layer", [&](irrigation::core::Project& p) {
        for (const auto id : ids) {
            if (auto* ent = p.findEntityMutable(id)) {
                irrigation::core::getEntityBaseMutable(*ent).layer = target;
            }
        }
        return irrigation::core::Status::success();
    });
    if (!st.ok()) {
        showInteractiveError(tr("Move Selection to Layer"), QString::fromStdString(st.message));
        return;
    }
    refreshSessionUi();
    statusBar()->showMessage(
        tr("Moved %1 entity(ies) to layer \"%2\".").arg(ids.size()).arg(layerName),
        kDefaultStatusMessageMs);
}

void MainWindow::onUpdateSavedView(const QString& viewName) {
    if (!planViewport_ || !service_) {
        return;
    }
    const auto bounds = planViewport_->currentViewBounds();
    if (!bounds.valid) {
        return;
    }
    const std::string target = viewName.toStdString();
    bool updated = false;
    const auto st = service_->applyMutation("Update Saved View", [&](irrigation::core::Project& p) {
        for (auto& sv : p.savedViews) {
            if (sv.name == target) {
                sv.minCorner = bounds.min;
                sv.maxCorner = bounds.max;
                updated = true;
                break;
            }
        }
        return irrigation::core::Status::success();
    });
    if (st.ok() && updated) {
        refreshSessionUi();
        statusBar()->showMessage(tr("Updated view \"%1\".").arg(viewName), kDefaultStatusMessageMs);
    }
}

void MainWindow::handleCanvasContextCommand(const QString& commandId) {
    if (commandId == QStringLiteral("running_snaps")) {
        onOpenRunningSnapsDialogTriggered();
    } else if (commandId == QStringLiteral("default_name")) {
        bool ok = false;
        const QString name = QInputDialog::getText(
            this, tr("Default Name"), tr("Override default name prefix:"),
            QLineEdit::Normal, QString::fromStdString(uiPrefs_.zoneNameTemplate), &ok);
        if (ok && !name.trimmed().isEmpty()) {
            uiPrefs_.zoneNameTemplate = name.trimmed().toStdString();
        }
    } else if (commandId == QStringLiteral("selection_filter")) {
        onSelectionFilterTriggered();
    } else if (commandId == QStringLiteral("select_last") && selectLastAction_) {
        selectLastAction_->trigger();
    } else if (commandId == QStringLiteral("select_adjoining") && selectAdjoiningAction_) {
        selectAdjoiningAction_->trigger();
    } else if (commandId == QStringLiteral("select_screen") && selectScreenAction_) {
        selectScreenAction_->trigger();
    } else if (commandId == QStringLiteral("hide_selected_layer") && hideSelectedLayerAction_) {
        hideSelectedLayerAction_->trigger();
    } else if (commandId == QStringLiteral("show_layer") && showHiddenLayerAction_) {
        showHiddenLayerAction_->trigger();
    } else if (commandId == QStringLiteral("layer_bar") && layerBarDock_) {
        layerBarDock_->setVisible(!layerBarDock_->isVisible());
    } else if (commandId == QStringLiteral("object_info")) {
        onObjectInfoTriggered();
    } else if (commandId == QStringLiteral("modify_delete")) {
        onDeleteTriggered();
    } else if (commandId == QStringLiteral("modify_delete_type") && modifyDeleteTypeAction_) {
        modifyDeleteTypeAction_->trigger();
    } else if (commandId == QStringLiteral("modify_change")) {
        onPropertiesTriggered();
    } else if (commandId == QStringLiteral("modify_change_type")) {
        onModifyChangeTypeTriggered();
    } else if (commandId == QStringLiteral("modify_move") && modifyMoveAction_) {
        modifyMoveAction_->trigger();
    } else if (commandId == QStringLiteral("modify_move_point") && modifyMovePointAction_) {
        modifyMovePointAction_->trigger();
    } else if (commandId == QStringLiteral("modify_copy_linear")) {
        onLinearCopyTriggered();
    } else if (commandId == QStringLiteral("modify_copy_radial")) {
        onRadialCopyTriggered();
    } else if (commandId == QStringLiteral("modify_copy_array") && modifyCopyArrayAction_) {
        modifyCopyArrayAction_->trigger();
    } else if (commandId == QStringLiteral("modify_copy_multiple")) {
        onMultipleCopyTriggered();
    } else if (commandId == QStringLiteral("modify_copy_mirror") && modifyCopyMirrorAction_) {
        modifyCopyMirrorAction_->trigger();
    } else if (commandId == QStringLiteral("modify_copy_offset") && modifyCopyOffsetAction_) {
        modifyCopyOffsetAction_->trigger();
    } else if (commandId == QStringLiteral("modify_rotate") && modifyRotateAction_) {
        modifyRotateAction_->trigger();
    } else if (commandId == QStringLiteral("modify_explode") && modifyExplodeAction_) {
        modifyExplodeAction_->trigger();
    } else if (commandId == QStringLiteral("modify_resize")) {
        onResizeDialogTriggered();
    } else if (commandId == QStringLiteral("modify_break") && modifyBreakAction_) {
        modifyBreakAction_->trigger();
    } else if (commandId == QStringLiteral("modify_scale_image")) {
        onScaleImageTriggered();
    } else if (commandId == QStringLiteral("modify_z_front")) {
        onBringToFrontTriggered();
    } else if (commandId == QStringLiteral("modify_z_back")) {
        onSendToBackTriggered();
    } else if (commandId == QStringLiteral("modify_trim") && modifyTrimAction_) {
        modifyTrimAction_->trigger();
    } else if (commandId == QStringLiteral("modify_extend") && modifyExtendAction_) {
        modifyExtendAction_->trigger();
    }
}

void MainWindow::openSettingsSheet(SettingsTab tab) {
    SettingsSheetState st = buildSettingsSheetState();
    SettingsSheetDialog dlg(st, tab, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    applySettingsSheetState(dlg.state());
    statusBar()->showMessage(tr("Settings updated."), kDefaultStatusMessageMs);
}

SettingsSheetState MainWindow::buildSettingsSheetState() const {
    SettingsSheetState st = uiPrefs_;
    if (service_) {
        const auto& proj = service_->currentProject();
        st.metadata = proj.metadata;
        st.units = proj.units;
        st.workspace = proj.workspace;
        st.autoBackup = proj.autoBackup;
        st.designParameters = proj.designParameters;
        st.layers = proj.layers;
    }
    st.labelSettings = labelSettings_;
    if (planViewport_) {
        st.defaultSnapMode = planViewport_->defaultSnapBehavior();
        st.runningSnapModes = planViewport_->runningSnaps();
        st.orthoEnabled = planViewport_->isOrthoEnabled();
        st.showSnapAperture = planViewport_->showSnapAperture();
        st.showSnapPreview = planViewport_->showSnapPreview();
        st.fullCrosshairs = planViewport_->fullCrosshairs();
        st.showScrollBars = planViewport_->showScrollBars();
        st.zoomFactor = planViewport_->mouseZoomFactor();
        st.multiselect = planViewport_->multiselectEnabled();
    }
    return st;
}

void MainWindow::applySettingsSheetState(const SettingsSheetState& st) {
    uiPrefs_ = st;
    saveSettingsSheetUiPreferences();

    if (service_) {
        const irrigation::core::LabelSettings previousLabels = labelSettings_;
        labelSettings_ = st.labelSettings;
        const std::string uiJson = serializeUiSettingsJson().toStdString();
        const bool uiChanged = uiJson != syncedUiSettingsJson_;
        const std::string prevProjectJson = syncedProjectUiJson_;
        const std::string prevUiJson = syncedUiSettingsJson_;
        if (uiChanged) {
            syncedProjectUiJson_ = uiJson;
            syncedUiSettingsJson_ = uiJson;
        }
        std::vector<std::string> layerWarnings;
        const auto* editor = planViewport_ ? planViewport_->geometryEditor() : nullptr;
        const auto status = service_->applyMutation(
            "Apply Settings", [&](irrigation::core::Project& p) {
                p.metadata = st.metadata;
                p.units = st.units;
                p.workspace = st.workspace;
                p.autoBackup = st.autoBackup;
                p.designParameters = st.designParameters;
                if (uiChanged) {
                    p.persistedUiSettingsJson = uiJson;
                }
                return mergeSettingsLayers(p, st.layers, &st.layerOriginalIndex, editor, layerWarnings);
            });
        if (!status.ok()) {
            labelSettings_ = previousLabels;
            syncedProjectUiJson_ = prevProjectJson;
            syncedUiSettingsJson_ = prevUiJson;
            setError(status.error, formatStatusMessage(status, tr("Failed to apply settings.")));
        } else if (!layerWarnings.empty()) {
            QStringList lines;
            for (const auto& w : layerWarnings) {
                lines.push_back(QString::fromStdString(w));
            }
            setError(irrigation::core::ErrorCode::ValidationFailed,
                     tr("Some layer changes were not applied: %1").arg(lines.join(QStringLiteral("; "))));
        }
    }

    if (planViewport_) {
        planViewport_->setDefaultSnapBehavior(st.defaultSnapMode);
        planViewport_->setPercentSnapValue(st.percentSnapValue);
        planViewport_->setRunningSnaps(
            st.runningSnapsEnabled ? st.runningSnapModes
                                   : std::vector<irrigation::core::SnapMode>{});
        planViewport_->setOrthoEnabled(st.orthoEnabled);
        planViewport_->setCircularCursorRadiusM(
            st.circularCursorEnabled ? st.circularCursorRadiusM : 0.0);
        planViewport_->setCrosshairStyle(st.fullCrosshairs, st.cursorColor);
        planViewport_->setShowSnapAperture(st.showSnapAperture);
        planViewport_->setShowSnapPreview(st.showSnapPreview, st.snapPreviewColor);
        planViewport_->setCanvasColors(st.backgroundColor, st.rubberbandColor, st.selectionColor);
        planViewport_->setMouseSettings(st.zoomFactor, st.multiselect, st.showScrollBars);
        planViewport_->setShowScrollBars(st.showScrollBars);
    }

    syncAutoBackupTimer();
    refreshSessionUi();
}

void MainWindow::loadSettingsSheetUiPreferences() {
    SettingsSheetDialog::loadSavedUiPreferences(uiPrefs_);
}

void MainWindow::saveSettingsSheetUiPreferences() const {
    // Same group and key set the dialog loads from (loadSavedUiPreferences).
    SettingsSheetDialog::saveUiPreferences(uiPrefs_);
}

void MainWindow::registerBuiltInToolbar(QToolBar* tb,
                                        const QString& objectName,
                                        const QString& title,
                                        bool defaultVisible) {
    Q_UNUSED(tb);
    toolbarEntries_.push_back({objectName, title, defaultVisible, false});
}

void MainWindow::applyToolbarAppearance(const ToolbarAppearanceOptions& options) {
    toolbarAppearance_ = options;
    const QSize iconSize = options.largeButtons ? QSize(24, 24) : QSize(16, 16);
    const QString coolStyle = options.coolLook
                                  ? QStringLiteral("QToolButton { border: 1px solid transparent; padding: 2px; } "
                                                   "QToolButton:hover { border: 1px solid #98A2B3; background: rgba(100,116,139,0.12); } "
                                                   "QToolButton:checked { border: 1px solid #2563EB; background: rgba(37,99,235,0.18); }")
                                  : QStringLiteral("QToolButton { border: 1px outset palette(mid); padding: 2px; }");

    for (QToolBar* tb : findChildren<QToolBar*>()) {
        tb->setIconSize(iconSize);
        tb->setProperty("coolLook", options.coolLook);
        tb->setStyleSheet(coolStyle);
        for (QAction* act : tb->actions()) {
            if (act->isSeparator()) {
                continue;
            }
            const QVariant base = act->property("baseToolTip");
            if (base.isValid()) {
                act->setToolTip(options.showToolTips ? base.toString() : QString());
            }
        }
    }
}

void MainWindow::openToolbarCustomizeDialog() {
    for (auto& entry : toolbarEntries_) {
        if (auto* tb = findChild<QToolBar*>(entry.objectName)) {
            entry.visible = tb->isVisible();
        }
    }
    ToolbarCustomizeDialog dlg(toolbarEntries_, toolbarAppearance_, this);
    connect(&dlg, &ToolbarCustomizeDialog::toolbarVisibilityChanged,
            this, [this](const QString& objName, bool visible) {
                if (auto* tb = findChild<QToolBar*>(objName)) {
                    tb->setVisible(visible);
                }
                for (auto& entry : toolbarEntries_) {
                    if (entry.objectName == objName) {
                        entry.visible = visible;
                    }
                }
                saveToolbarPreferences();
            });
    connect(&dlg, &ToolbarCustomizeDialog::appearanceChanged,
            this, [this](ToolbarAppearanceOptions opts) {
                applyToolbarAppearance(opts);
                saveToolbarPreferences();
            });
    connect(&dlg, &ToolbarCustomizeDialog::resetRequested,
            this, [this]() {
                const QStringList defaultHidden = {
                    QStringLiteral("toolbarDesign"),
                    QStringLiteral("toolbarDimension"),
                    QStringLiteral("toolbarSnap")
                };
                for (auto& entry : toolbarEntries_) {
                    const bool vis = !defaultHidden.contains(entry.objectName);
                    entry.visible = vis;
                    if (auto* tb = findChild<QToolBar*>(entry.objectName)) {
                        tb->setVisible(vis);
                    }
                }
                applyToolbarAppearance(ToolbarAppearanceOptions{});
                saveToolbarPreferences();
            });
    dlg.exec();
    toolbarEntries_ = dlg.entries();
    applyToolbarAppearance(dlg.appearanceOptions());
    saveToolbarPreferences();
}

void MainWindow::loadToolbarPreferences() {
    QSettings settings(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
    settings.beginGroup(QStringLiteral("Toolbars/Appearance"));
    toolbarAppearance_.showToolTips =
        settings.value(QStringLiteral("showToolTips"), true).toBool();
    toolbarAppearance_.coolLook =
        settings.value(QStringLiteral("coolLook"), true).toBool();
    toolbarAppearance_.largeButtons =
        settings.value(QStringLiteral("largeButtons"), false).toBool();
    settings.endGroup();
}

void MainWindow::saveToolbarPreferences() const {
    QSettings settings(QStringLiteral("IrrigationApp"), QStringLiteral("IrrigationApp"));
    settings.beginGroup(QStringLiteral("Toolbars/Appearance"));
    settings.setValue(QStringLiteral("showToolTips"), toolbarAppearance_.showToolTips);
    settings.setValue(QStringLiteral("coolLook"), toolbarAppearance_.coolLook);
    settings.setValue(QStringLiteral("largeButtons"), toolbarAppearance_.largeButtons);
    settings.endGroup();

    settings.beginGroup(QStringLiteral("Toolbars/Visibility"));
    for (const auto& entry : toolbarEntries_) {
        settings.setValue(entry.objectName, entry.visible);
    }
    settings.endGroup();
}

QString MainWindow::computeInfoPanelModeText(int mode, bool includeLabel) const {
    if (!planViewport_ || !service_) {
        return tr("None");
    }
    const auto& proj = service_->currentProject();
    const auto& units = proj.units;
    const auto& sel = planViewport_->selectedEntityIds();

    if (mode == 7) {
        if (!lastCursorElevationM_.has_value()) {
            return includeLabel ? tr("Z Coord: N/A") : tr("Z: N/A");
        }
        const double zDisp = irrigation::core::convertLength(
            *lastCursorElevationM_, irrigation::core::LengthUnit::Meter, units.distance);
        const QString dSym = QString::fromStdString(
            irrigation::core::lengthUnitSymbol(units.distance));
        return includeLabel
                   ? tr("Z Coord (%1%2)").arg(formatNumber(zDisp, 2)).arg(dSym)
                   : QStringLiteral("Z: %1%2").arg(formatNumber(zDisp, 2)).arg(dSym);
    }

    if (sel.empty() || !planViewport_->networkLayoutEngine()) {
        static const char* kEmptyLabels[8] = {
            "UID : Handle", "Connections", "Count", "Length",
            "Elevation : Depth", "Area", "Flow", "Z Coord"
        };
        if (includeLabel) {
            return tr("%1 (None)").arg(QString::fromLatin1(kEmptyLabels[std::clamp(mode, 0, 7)]));
        }
        return tr("None");
    }

    const auto summary = planViewport_->networkLayoutEngine()->computeObjectInfo(proj, sel);
    const QString dSym = QString::fromStdString(
        irrigation::core::lengthUnitSymbol(units.distance));
    const QString fSym = QString::fromStdString(
        irrigation::core::flowUnitSymbol(units.flow));

    switch (mode) {
        case 0: {
            const qulonglong uid = static_cast<qulonglong>(summary.uid);
            return includeLabel
                       ? tr("UID : Handle (%1 : %1)").arg(uid)
                       : QStringLiteral("UID:%1").arg(uid);
        }
        case 1: {
            return includeLabel
                       ? tr("Connections (%1)").arg(summary.connectionCount)
                       : QStringLiteral("Conn:%1").arg(summary.connectionCount);
        }
        case 2: {
            return includeLabel
                       ? tr("Count (%1)").arg(static_cast<qulonglong>(summary.selectedCount))
                       : QStringLiteral("Cnt:%1").arg(static_cast<qulonglong>(summary.selectedCount));
        }
        case 3: {
            const double len = irrigation::core::convertLength(
                summary.cumulativeLength2dM, irrigation::core::LengthUnit::Meter, units.distance);
            return includeLabel
                       ? tr("Length (%1%2)").arg(formatNumber(len, 2)).arg(dSym)
                       : QStringLiteral("L:%1%2").arg(formatNumber(len, 2)).arg(dSym);
        }
        case 4: {
            const double elev = summary.elevationM.has_value()
                                    ? irrigation::core::convertLength(
                                          *summary.elevationM, irrigation::core::LengthUnit::Meter, units.distance)
                                    : 0.0;
            return includeLabel
                       ? tr("Elevation : Depth (%1%2 : 0.00%2)").arg(formatNumber(elev, 2)).arg(dSym)
                       : QStringLiteral("E:%1:0.00").arg(formatNumber(elev, 2));
        }
        case 5: {
            return includeLabel
                       ? tr("Area (%1 m\u00B2)").arg(formatNumber(summary.cumulativeAreaM2, 2))
                       : QStringLiteral("A:%1m\u00B2").arg(formatNumber(summary.cumulativeAreaM2, 2));
        }
        case 6: {
            const double flow = irrigation::core::convertFlow(
                summary.cumulativeNominalFlowLs,
                irrigation::core::FlowUnit::LitersPerSecond,
                units.flow);
            return includeLabel
                       ? tr("Flow (%1 %2)").arg(formatNumber(flow, 2)).arg(fSym)
                       : QStringLiteral("Q:%1%2").arg(formatNumber(flow, 2)).arg(fSym);
        }
        default:
            return tr("None");
    }
}

void MainWindow::refreshInfoPanelButton() {
    if (!infoStatusPanel_) {
        return;
    }
    infoStatusPanel_->setText(computeInfoPanelModeText(infoPanelMode_, false));
    infoStatusPanel_->setProperty("infoMode", infoPanelMode_);
}

void MainWindow::cycleInfoPanelMode() {
    infoPanelMode_ = (infoPanelMode_ + 1) % 8;
    refreshInfoPanelButton();
}

void MainWindow::showInfoPanelMenu(const QPoint& globalPos) {
    QMenu menu(this);
    menu.setObjectName(QStringLiteral("infoPanelContextMenu"));
    auto* grp = new QActionGroup(&menu);
    grp->setExclusive(true);
    for (int m = 0; m < 8; ++m) {
        QAction* act = menu.addAction(computeInfoPanelModeText(m, true));
        act->setCheckable(true);
        act->setChecked(m == infoPanelMode_);
        grp->addAction(act);
        connect(act, &QAction::triggered, this, [this, m]() {
            infoPanelMode_ = m;
            refreshInfoPanelButton();
        });
    }
    menu.addSeparator();
    menu.addAction(selectConnectedAction_);
    menu.exec(globalPos);
}

void MainWindow::showSnapPanelMenu(const QPoint& globalPos) {
    if (!planViewport_) {
        return;
    }
    using irrigation::core::DefaultSnapBehavior;
    QMenu menu(this);
    menu.setObjectName(QStringLiteral("snapPanelContextMenu"));
    auto* grp = new QActionGroup(&menu);
    grp->setExclusive(true);
    const auto cur = planViewport_->defaultSnapBehavior();
    auto addSnapMode = [&](const QString& label, DefaultSnapBehavior behavior) {
        QAction* act = menu.addAction(label);
        act->setCheckable(true);
        act->setChecked(cur == behavior);
        grp->addAction(act);
        connect(act, &QAction::triggered, this, [this, behavior]() {
            if (planViewport_) {
                planViewport_->setDefaultSnapBehavior(behavior);
            }
            refreshStatusBadges();
        });
    };
    addSnapMode(tr("Connect"), DefaultSnapBehavior::Connect);
    addSnapMode(tr("Place"), DefaultSnapBehavior::Place);
    addSnapMode(tr("Grid"), DefaultSnapBehavior::SnapToGrid);
    menu.addSeparator();
    QAction* snapSettingsAct = menu.addAction(tr("Snap Settings"));
    connect(snapSettingsAct, &QAction::triggered, this, [this]() {
        openSettingsSheet(SettingsTab::Snap);
    });
    QAction* gridSettingsAct = menu.addAction(tr("Grid Settings"));
    connect(gridSettingsAct, &QAction::triggered, this, [this]() {
        openSettingsSheet(SettingsTab::GridOrigin);
    });
    menu.exec(globalPos);
}

void MainWindow::showFilterPanelMenu(const QPoint& globalPos) {
    QMenu menu(this);
    menu.setObjectName(QStringLiteral("filterPanelContextMenu"));
    auto* grp = new QActionGroup(&menu);
    grp->setExclusive(true);
    const bool active = planViewport_ && planViewport_->selectionFilter().isActive();
    QAction* onAct = menu.addAction(tr("On"));
    onAct->setCheckable(true);
    onAct->setChecked(active);
    grp->addAction(onAct);
    connect(onAct, &QAction::triggered, this, [this, active]() {
        if (!active) onToggleSelectionFilterTriggered();
    });
    QAction* offAct = menu.addAction(tr("Off"));
    offAct->setCheckable(true);
    offAct->setChecked(!active);
    grp->addAction(offAct);
    connect(offAct, &QAction::triggered, this, [this, active]() {
        if (active) onToggleSelectionFilterTriggered();
    });
    menu.addSeparator();
    QAction* filterSettingsAct = menu.addAction(tr("Filter Settings"));
    connect(filterSettingsAct, &QAction::triggered, selectionFilterAction_, &QAction::trigger);
    menu.exec(globalPos);
}

QString MainWindow::computeFilterTooltip() const {
    if (!planViewport_) {
        return tr("Selection Filter (Ctrl+Shift+F)");
    }
    const auto f = planViewport_->selectionFilter();
    if (!f.isActive()) {
        return tr("Selection Filter: Off (Ctrl+Shift+F to toggle)");
    }
    const QString layerStr = f.layerName.has_value()
                                 ? QString::fromStdString(*f.layerName)
                                 : tr("<All>");
    const QString colorStr = f.color.has_value()
                                 ? QStringLiteral("RGB(%1,%2,%3)")
                                       .arg(f.color->r)
                                       .arg(f.color->g)
                                       .arg(f.color->b)
                                 : tr("<All>");
    const QString ltStr = f.lineType.has_value() ? QString::number(*f.lineType) : tr("<All>");
    const QString lwStr = f.lineWidth.has_value()
                              ? formatNumber(*f.lineWidth, 2)
                              : tr("<All>");
    const QString typeStr = f.entityType.has_value()
                                ? QString::number(static_cast<int>(*f.entityType))
                                : tr("<All>");
    const QString grpStr = f.group.has_value()
                               ? QString::number(static_cast<int>(*f.group))
                               : tr("<All>");
    return tr("Layer: %1, Color: %2, Line Type: %3, Line Width: %4, Type: %5, Group: %6")
        .arg(layerStr, colorStr, ltStr, lwStr, typeStr, grpStr);
}

}  // namespace irrigation::ui
