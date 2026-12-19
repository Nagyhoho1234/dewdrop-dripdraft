// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "plan_viewport_widget.hpp"
#include "path_utils.hpp"
#include "number_locale.hpp"
#include "raster_codec.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>

#include <QBrush>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFocusEvent>
#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPaintDevice>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QRectF>
#include <QResizeEvent>
#include <QScrollBar>
#include <QWheelEvent>

#include "irrigation/contracts/entities.hpp"
#include "irrigation/contracts/layers.hpp"
#include "irrigation/contracts/project.hpp"
#include "irrigation/contracts/units.hpp"

namespace irrigation::ui {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kMinPixelsPerMeter = 0.05;
constexpr double kMaxPixelsPerMeter = 2000.0;
constexpr std::size_t kMaxViewHistory = 32;
constexpr double kDragThresholdPx = 5.0;

QColor toQColor(const irrigation::core::ColorRgba& c) {
    return QColor(c.r, c.g, c.b, c.a);
}

bool isFinitePoint(const irrigation::core::Point2D& p) {
    return std::isfinite(p.x) && std::isfinite(p.y);
}

double distance2D(const irrigation::core::Point2D& a,
                  const irrigation::core::Point2D& b) {
    return std::hypot(b.x - a.x, b.y - a.y);
}

double angleDeg2D(const irrigation::core::Point2D& from,
                  const irrigation::core::Point2D& to) {
    const double dx = to.x - from.x;
    const double dy = to.y - from.y;
    if (std::abs(dx) < 1e-12 && std::abs(dy) < 1e-12) {
        return 0.0;
    }
    double deg = std::atan2(dy, dx) * 180.0 / kPi;
    if (deg < 0.0) {
        deg += 360.0;
    }
    return deg;
}

double niceGridStep(double rawStep) {
    if (rawStep <= 0.0 || !std::isfinite(rawStep)) {
        return 1.0;
    }
    const double exponent = std::floor(std::log10(rawStep));
    const double base = std::pow(10.0, exponent);
    const double frac = rawStep / base;
    if (frac <= 1.0) return base;
    if (frac <= 2.0) return 2.0 * base;
    if (frac <= 5.0) return 5.0 * base;
    return 10.0 * base;
}

QString snapModeLabel(irrigation::core::SnapMode mode) {
    using irrigation::core::SnapMode;
    switch (mode) {
        case SnapMode::Midpoint: return QStringLiteral("Midpoint");
        case SnapMode::Endpoint: return QStringLiteral("Endpoint");
        case SnapMode::Perpendicular: return QStringLiteral("Perpendicular");
        case SnapMode::Percent: return QStringLiteral("Percent");
        case SnapMode::Object: return QStringLiteral("Object");
        case SnapMode::Intersection: return QStringLiteral("Intersection");
        case SnapMode::Tangent: return QStringLiteral("Tangent");
        case SnapMode::Closest: return QStringLiteral("Closest");
        case SnapMode::Center: return QStringLiteral("Center");
        case SnapMode::Quadrant: return QStringLiteral("Quadrant");
        case SnapMode::Parallel: return QStringLiteral("Parallel");
    }
    return QStringLiteral("Snap");
}

bool isHydraulicEntityType(irrigation::core::EntityType type) {
    using irrigation::core::EntityType;
    switch (type) {
        case EntityType::WaterSupply:
        case EntityType::Pipe:
        case EntityType::Tape:
        case EntityType::ControlValve:
        case EntityType::Outlet:
        case EntityType::Pump:
        case EntityType::MiscHydraulic:
        case EntityType::HydraulicJunction:
            return true;
        default:
            return false;
    }
}

QString entityTypeLabel(irrigation::core::EntityType type) {
    using irrigation::core::EntityType;
    switch (type) {
        case EntityType::WaterSupply: return QStringLiteral("Water Supply");
        case EntityType::Pipe: return QStringLiteral("Pipe");
        case EntityType::Tape: return QStringLiteral("Tape");
        case EntityType::ControlValve: return QStringLiteral("Control Valve");
        case EntityType::Outlet: return QStringLiteral("Outlet");
        case EntityType::Pump: return QStringLiteral("Pump");
        case EntityType::MiscHydraulic: return QStringLiteral("Misc Hydraulic");
        case EntityType::HydraulicJunction: return QStringLiteral("Hydraulic Junction");
        case EntityType::IrrigationArea: return QStringLiteral("Irrigation Area");
        case EntityType::Contour: return QStringLiteral("Contour");
        case EntityType::SpotHeight: return QStringLiteral("Spot Height");
        case EntityType::Wire: return QStringLiteral("Wire");
        case EntityType::Controller: return QStringLiteral("Controller");
        case EntityType::Light: return QStringLiteral("Light");
        case EntityType::MiscElectrical: return QStringLiteral("Misc Electrical");
        case EntityType::ElectricalJunction: return QStringLiteral("Electrical Junction");
        case EntityType::GeometricPrimitive: return QStringLiteral("Geometry");
        case EntityType::RasterImage: return QStringLiteral("Raster Image");
    }
    return QStringLiteral("Entity");
}

QString geometricKindLabel(irrigation::core::GeometricPrimitiveKind kind) {
    using irrigation::core::GeometricPrimitiveKind;
    switch (kind) {
        case GeometricPrimitiveKind::Point: return QStringLiteral("Point");
        case GeometricPrimitiveKind::SingleLine: return QStringLiteral("Line");
        case GeometricPrimitiveKind::DoubleLine: return QStringLiteral("Double Line");
        case GeometricPrimitiveKind::Polyline: return QStringLiteral("Polyline");
        case GeometricPrimitiveKind::Rectangle: return QStringLiteral("Rectangle");
        case GeometricPrimitiveKind::Polygon: return QStringLiteral("Polygon");
        case GeometricPrimitiveKind::Circle: return QStringLiteral("Circle");
        case GeometricPrimitiveKind::Ellipse: return QStringLiteral("Ellipse");
        case GeometricPrimitiveKind::BezierCurve: return QStringLiteral("Bezier Curve");
        case GeometricPrimitiveKind::SplineCurve: return QStringLiteral("Spline Curve");
        case GeometricPrimitiveKind::Arc: return QStringLiteral("Arc");
        case GeometricPrimitiveKind::Hatch: return QStringLiteral("Hatch");
        case GeometricPrimitiveKind::Fill: return QStringLiteral("Fill");
        case GeometricPrimitiveKind::Text: return QStringLiteral("Text");
        case GeometricPrimitiveKind::Symbol: return QStringLiteral("Symbol");
        case GeometricPrimitiveKind::Dimension: return QStringLiteral("Dimension");
    }
    return QStringLiteral("Primitive");
}

std::optional<irrigation::core::Point2D> nodeWorldPosition(
    const irrigation::core::Project& project,
    irrigation::core::EntityId nodeId) {
    const auto* ent = project.findEntity(nodeId);
    if (!ent) {
        return std::nullopt;
    }
    if (const auto* ws = std::get_if<irrigation::core::WaterSupplyEntity>(ent)) return ws->position;
    if (const auto* cv = std::get_if<irrigation::core::ControlValveEntity>(ent)) return cv->position;
    if (const auto* out = std::get_if<irrigation::core::OutletEntity>(ent)) return out->position;
    if (const auto* p = std::get_if<irrigation::core::PumpEntity>(ent)) return p->position;
    if (const auto* mh = std::get_if<irrigation::core::MiscHydraulicEntity>(ent)) return mh->position;
    if (const auto* hj = std::get_if<irrigation::core::HydraulicJunctionEntity>(ent)) return hj->position;
    if (const auto* ctrl = std::get_if<irrigation::core::ControllerEntity>(ent)) return ctrl->position;
    if (const auto* lt = std::get_if<irrigation::core::LightEntity>(ent)) return lt->position;
    if (const auto* me = std::get_if<irrigation::core::MiscElectricalEntity>(ent)) return me->position;
    if (const auto* ej = std::get_if<irrigation::core::ElectricalJunctionEntity>(ent)) return ej->position;
    return std::nullopt;
}

bool computeArcFrom3Points(const irrigation::core::Point2D& p1,
                           const irrigation::core::Point2D& p2,
                           const irrigation::core::Point2D& p3,
                           irrigation::core::Point2D& outCenter,
                           double& outRadius,
                           double& outStartDeg,
                           double& outSpanDeg) {
    const double d = 2.0 * (p1.x * (p2.y - p3.y) + p2.x * (p3.y - p1.y) + p3.x * (p1.y - p2.y));
    if (std::abs(d) < 1e-10) {
        return false;
    }
    const double p1sq = p1.x * p1.x + p1.y * p1.y;
    const double p2sq = p2.x * p2.x + p2.y * p2.y;
    const double p3sq = p3.x * p3.x + p3.y * p3.y;
    outCenter.x = (p1sq * (p2.y - p3.y) + p2sq * (p3.y - p1.y) + p3sq * (p1.y - p2.y)) / d;
    outCenter.y = (p1sq * (p3.x - p2.x) + p2sq * (p1.x - p3.x) + p3sq * (p2.x - p1.x)) / d;
    outRadius = distance2D(outCenter, p1);
    if (outRadius < 1e-9 || !std::isfinite(outRadius)) {
        return false;
    }

    auto norm360 = [](double a) {
        double r = std::fmod(a, 360.0);
        if (r < 0.0) r += 360.0;
        return r;
    };
    const double a1 = norm360(std::atan2(p1.y - outCenter.y, p1.x - outCenter.x) * 180.0 / kPi);
    const double a2 = norm360(std::atan2(p2.y - outCenter.y, p2.x - outCenter.x) * 180.0 / kPi);
    const double a3 = norm360(std::atan2(p3.y - outCenter.y, p3.x - outCenter.x) * 180.0 / kPi);

    const double ccwMid = norm360(a2 - a1);
    const double ccwEnd = norm360(a3 - a1);
    outStartDeg = a1;
    if (ccwMid <= ccwEnd) {
        outSpanDeg = ccwEnd;
    } else {
        outSpanDeg = ccwEnd - 360.0;
    }
    return true;
}

bool isHydraulicOrElectricalPlacementTool(PlanTool tool) {
    switch (tool) {
        case PlanTool::PlaceWaterSupply:
        case PlanTool::PlacePipe:
        case PlanTool::PlaceTape:
        case PlanTool::PlaceControlValve:
        case PlanTool::PlaceOutlet:
        case PlanTool::PlacePump:
        case PlanTool::PlaceMiscHydraulic:
        case PlanTool::PlaceHydraulicJunction:
        case PlanTool::PlaceSprayline:
        case PlanTool::PlaceWire:
        case PlanTool::PlaceController:
        case PlanTool::PlaceLight:
        case PlanTool::PlaceMiscElectrical:
        case PlanTool::PlaceElectricalJunction:
            return true;
        default:
            return false;
    }
}

bool isSelectionOrIdleTool(PlanTool tool) {
    switch (tool) {
        case PlanTool::Select:
        case PlanTool::SelectWindow:
        case PlanTool::SelectCrossing:
        case PlanTool::SelectLasso:
        case PlanTool::Pan:
        case PlanTool::DynamicPan:
        case PlanTool::ZoomWindow:
            return true;
        default:
            return false;
    }
}

bool isMultiPointChainCommitOnEsc(PlanTool tool) {
    switch (tool) {
        case PlanTool::DoubleLine:
        case PlanTool::ContinuousLine:
        case PlanTool::BezierContinuous:
        case PlanTool::Spline:
            return true;
        default:
            return false;
    }
}

bool pointInPolygon2D(const irrigation::core::Point2D& pt,
                      const std::vector<irrigation::core::Point2D>& poly) {
    if (poly.size() < 3) {
        return false;
    }
    bool inside = false;
    for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const double yi = poly[i].y;
        const double yj = poly[j].y;
        const bool straddles = (yi > pt.y) != (yj > pt.y);
        if (!straddles) {
            continue;
        }
        const double xIntersect =
            (poly[j].x - poly[i].x) * (pt.y - yi) / (yj - yi) + poly[i].x;
        if (pt.x < xIntersect) {
            inside = !inside;
        }
    }
    return inside;
}

double polygonAbsArea2D(const std::vector<irrigation::core::Point2D>& poly) {
    if (poly.size() < 3) {
        return 0.0;
    }
    double sum = 0.0;
    for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        sum += poly[j].x * poly[i].y - poly[i].x * poly[j].y;
    }
    return 0.5 * std::abs(sum);
}

bool computeEllipseFrom3Points(const irrigation::core::Point2D& p0,
                               const irrigation::core::Point2D& p1,
                               const irrigation::core::Point2D& p2,
                               irrigation::core::Point2D& outCenter,
                               double& outRx,
                               double& outRy,
                               double& outRotDeg) {
    const double majorLen = distance2D(p0, p1);
    if (majorLen < 1e-6) {
        return false;
    }
    outCenter = {0.5 * (p0.x + p1.x), 0.5 * (p0.y + p1.y)};
    outRx = 0.5 * majorLen;
    outRotDeg = angleDeg2D(p0, p1);
    const double ux = (p1.x - p0.x) / majorLen;
    const double uy = (p1.y - p0.y) / majorLen;
    const double dx = p2.x - outCenter.x;
    const double dy = p2.y - outCenter.y;
    outRy = std::abs(-uy * dx + ux * dy);
    return outRy > 1e-6;
}

bool computePolygonFromSide(const irrigation::core::Point2D& p0,
                            const irrigation::core::Point2D& p1,
                            const irrigation::core::Point2D& sideHint,
                            int sides,
                            irrigation::core::Point2D& outCenter,
                            double& outRadius,
                            double& outRotDeg) {
    const int n = std::max(3, sides);
    const double edgeLen = distance2D(p0, p1);
    if (edgeLen < 1e-6) {
        return false;
    }
    const double sinHalf = std::sin(kPi / static_cast<double>(n));
    const double tanHalf = std::tan(kPi / static_cast<double>(n));
    if (std::abs(sinHalf) < 1e-9 || std::abs(tanHalf) < 1e-9) {
        return false;
    }
    outRadius = edgeLen / (2.0 * sinHalf);
    const double apothem = edgeLen / (2.0 * tanHalf);
    const double ux = (p1.x - p0.x) / edgeLen;
    const double uy = (p1.y - p0.y) / edgeLen;
    const double cross = ux * (sideHint.y - p0.y) - uy * (sideHint.x - p0.x);
    const double sign = (cross >= 0.0) ? 1.0 : -1.0;
    const double nx = -uy * sign;
    const double ny = ux * sign;
    const irrigation::core::Point2D mid{0.5 * (p0.x + p1.x), 0.5 * (p0.y + p1.y)};
    outCenter = {mid.x + nx * apothem, mid.y + ny * apothem};
    outRotDeg = angleDeg2D(outCenter, p0);
    return true;
}

double normalizeAngle360(double deg) {
    double r = std::fmod(deg, 360.0);
    if (r < 0.0) {
        r += 360.0;
    }
    return r;
}

}  // namespace

PlanViewportWidget::PlanViewportWidget(irrigation::core::IProjectService* projectService,
                                       QWidget* parent)
    : QWidget(parent),
      projectService_(projectService),
      snapEngine_(irrigation::core::createSnapEngine()),
      selectionEngine_(irrigation::core::createSelectionEngine()),
      geometryEditor_(irrigation::core::createGeometryEditor()),
      networkEngine_(irrigation::core::createNetworkLayoutEngine()),
      terrainEngine_(irrigation::core::createTerrainEngine()),
      areaEngine_(irrigation::core::createIrrigationAreaEngine()),
      themeMode_(irrigation::ui::style::currentTheme()) {
    setObjectName(QStringLiteral("planViewport"));
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumSize(320, 240);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    runningSnaps_ = {
        irrigation::core::SnapMode::Endpoint,
        irrigation::core::SnapMode::Midpoint,
        irrigation::core::SnapMode::Intersection,
        irrigation::core::SnapMode::Center,
        irrigation::core::SnapMode::Closest
    };

    hScrollBar_ = new QScrollBar(Qt::Horizontal, this);
    hScrollBar_->setObjectName(QStringLiteral("planHScrollBar"));
    hScrollBar_->setRange(-1000, 1000);
    hScrollBar_->setValue(0);
    hScrollBar_->installEventFilter(this);
    connect(hScrollBar_, &QScrollBar::valueChanged, this, [this](int value) {
        if (syncingScrollBars_) return;
        viewCenter_.x = static_cast<double>(value) * 0.1;
        emit viewChanged();
        update();
    });

    vScrollBar_ = new QScrollBar(Qt::Vertical, this);
    vScrollBar_->setObjectName(QStringLiteral("planVScrollBar"));
    vScrollBar_->setRange(-1000, 1000);
    vScrollBar_->setValue(0);
    vScrollBar_->installEventFilter(this);
    connect(vScrollBar_, &QScrollBar::valueChanged, this, [this](int value) {
        if (syncingScrollBars_) return;
        viewCenter_.y = -static_cast<double>(value) * 0.1;
        emit viewChanged();
        update();
    });

    hScrollBar_->setVisible(showScrollBars_);
    vScrollBar_->setVisible(showScrollBars_);
    updateScrollBarGeometry();

    refreshFromProject();
}

PlanViewportWidget::ViewportPalette PlanViewportWidget::paletteForTheme(
    irrigation::ui::style::ThemeMode mode) const {
    ViewportPalette pal = (mode == irrigation::ui::style::ThemeMode::Dark)
        ? ViewportPalette{
            QColor(QStringLiteral("#171C22")),       // background
            QColor(QStringLiteral("#222933")),       // gridMinor
            QColor(QStringLiteral("#2E3744")),       // gridMajor
            QColor(QStringLiteral("#3B4757")),       // axisLine
            QColor(QStringLiteral("#D5DCE4")),       // defaultStroke
            QColor(QStringLiteral("#4FA3C2")),       // accent
            QColor(79, 163, 194, 42),                // accentFill
            QColor(QStringLiteral("#64B4D1")),       // selectionStroke
            QColor(79, 163, 194, 52),                // selectionFill
            QColor(QStringLiteral("#4EA882")),       // crossingStroke
            QColor(78, 168, 130, 42),                // crossingFill
            QColor(QStringLiteral("#DCA04A")),       // snapStroke
            QColor(QStringLiteral("#E2E8EF")),       // textPrimary
            QColor(QStringLiteral("#7E8C9C"))        // textMuted
        }
        : ViewportPalette{
            QColor(QStringLiteral("#F7F9FB")),       // background
            QColor(QStringLiteral("#E4EAF0")),       // gridMinor
            QColor(QStringLiteral("#CFD8E3")),       // gridMajor
            QColor(QStringLiteral("#B9C6D4")),       // axisLine
            QColor(QStringLiteral("#1E2833")),       // defaultStroke
            QColor(QStringLiteral("#1F6F8B")),       // accent
            QColor(31, 111, 139, 32),                // accentFill
            QColor(QStringLiteral("#1F6F8B")),       // selectionStroke
            QColor(31, 111, 139, 44),                // selectionFill
            QColor(QStringLiteral("#2E7D5B")),       // crossingStroke
            QColor(46, 125, 91, 32),                 // crossingFill
            QColor(QStringLiteral("#B36B16")),       // snapStroke
            QColor(QStringLiteral("#1E2833")),       // textPrimary
            QColor(QStringLiteral("#6E7D8C"))        // textMuted
        };

    if (hasCustomCanvasColors_) {
        if (customBgColor_.isValid()) {
            pal.background = customBgColor_;
        }
        if (customRubberbandColor_.isValid()) {
            pal.accent = customRubberbandColor_;
            QColor af = customRubberbandColor_;
            af.setAlpha(38);
            pal.accentFill = af;
        }
        if (customSelectionColor_.isValid()) {
            pal.selectionStroke = customSelectionColor_;
            QColor sf = customSelectionColor_;
            sf.setAlpha(44);
            pal.selectionFill = sf;
        }
    }
    return pal;
}

PlanViewportWidget::ViewportPalette PlanViewportWidget::paletteForCurrentTheme() const {
    return paletteForTheme(themeMode_);
}

PlanViewportWidget::RenderTarget PlanViewportWidget::screenRenderTarget() const {
    RenderTarget target;
    target.rect = QRectF(0.0,
                         0.0,
                         static_cast<double>(std::max(1, width())),
                         static_cast<double>(std::max(1, height())));
    target.worldCenter = viewCenter_;
    target.pixelsPerMeter = pixelsPerMeter_;
    target.printing = false;
    target.allColorsToBlack = false;
    target.penScale = 1.0;
    target.themeMode = themeMode_;
    return target;
}

void PlanViewportWidget::setProjectService(irrigation::core::IProjectService* projectService) {
    projectService_ = projectService;
    refreshFromProject();
}

void PlanViewportWidget::setProjectFilePath(const QString& path) {
    const QString cleaned = path.trimmed().isEmpty() ? QString() : QDir::cleanPath(path);
    if (projectFilePath_ != cleaned) {
        // Save As to another folder: every image visible under the old path
        // (next to the old project or approved) stays visible. Approve the
        // resolved files before the base folder changes.
        if (projectService_ && !projectFilePath_.isEmpty()) {
            QStringList stillTrusted;
            for (const auto& [uid, ent] : projectService_->currentProject().entities) {
                Q_UNUSED(uid);
                const auto* raster = std::get_if<irrigation::core::RasterImageEntity>(&ent);
                if (!raster) {
                    continue;
                }
                const QString resolved = resolvedRasterPath(*raster);
                if (!resolved.isEmpty() && isRasterPathTrusted(resolved)) {
                    stillTrusted.push_back(resolved);
                }
            }
            approveRasterPaths(stillTrusted);
        }
        projectFilePath_ = cleaned;
        rasterCache_.clear();
        update();
    }
}

QString PlanViewportWidget::projectFilePath() const {
    return projectFilePath_;
}

QString PlanViewportWidget::resolvedRasterPath(
    const irrigation::core::RasterImageEntity& raster) const {
    // Core stores raster paths as UTF-8.
    const QString raw = QString::fromUtf8(raster.filePath).trimmed();
    if (raw.isEmpty()) {
        return {};
    }
    // Pure string manipulation only: never probe the file system here.
    const QString native = QDir::fromNativeSeparators(raw);
    const bool relative = raster.relativePath || QDir::isRelativePath(native);
    if (relative && !isUncOrDevicePath(native)) {
        if (!projectFilePath_.isEmpty()) {
            const QString baseDir = QFileInfo(projectFilePath_).absolutePath();
            return QDir::cleanPath(baseDir + QLatin1Char('/') + native);
        }
        return QDir::cleanPath(QDir::currentPath() + QLatin1Char('/') + native);
    }
    return QDir::cleanPath(native);
}

bool PlanViewportWidget::isRasterPathTrusted(const QString& resolvedPath) const {
    if (resolvedPath.isEmpty()) {
        return false;
    }
    const QString normalized = normalizedAbsolutePath(resolvedPath);
    for (const QString& approved : approvedRasterPaths_) {
#if defined(_WIN32)
        if (approved.compare(normalized, Qt::CaseInsensitive) == 0) return true;
#else
        if (approved == normalized) return true;
#endif
    }
    if (projectFilePath_.isEmpty()) {
        return false;
    }
    const QString projectDir = QFileInfo(projectFilePath_).absolutePath();
    // A project opened from a share is trusted for files next to it (the user
    // already connected to that host by opening the project); anything else on
    // a UNC path, or outside the project folder, needs explicit approval.
    return isPathInsideDirectory(normalized, projectDir);
}

QStringList PlanViewportWidget::untrustedRasterPaths() const {
    QStringList out;
    if (!projectService_) {
        return out;
    }
    for (const auto& [uid, ent] : projectService_->currentProject().entities) {
        Q_UNUSED(uid);
        const auto* raster = std::get_if<irrigation::core::RasterImageEntity>(&ent);
        if (!raster || !raster->showImage) {
            continue;
        }
        const QString resolved = resolvedRasterPath(*raster);
        if (!resolved.isEmpty() && !isRasterPathTrusted(resolved) && !out.contains(resolved)) {
            out.push_back(resolved);
        }
    }
    return out;
}

void PlanViewportWidget::approveRasterPaths(const QStringList& resolvedPaths) {
    bool changed = false;
    for (const QString& p : resolvedPaths) {
        const QString normalized = normalizedAbsolutePath(p);
        if (!normalized.isEmpty() && !approvedRasterPaths_.contains(normalized)) {
            approvedRasterPaths_.push_back(normalized);
            changed = true;
        }
    }
    if (changed) {
        update();
    }
}

void PlanViewportWidget::resetForNewProject() {
    draftPoints_.clear();
    selectedIds_.clear();
    viewHistory_.clear();
    isBoxSelecting_ = false;
    boxSelectPending_ = false;
    isPanning_ = false;
    escPressedOnce_ = false;
    disambigHighlightId_ = irrigation::core::kInvalidEntityId;
    oneShotSnap_.reset();
    placeSnapOverride_ = false;
    lastSnap_ = irrigation::core::SnapResult{};
    basePoint_ = {0.0, 0.0};
    currentAngleDeg_ = 0.0;
    lastEmittedElevationM_.reset();
    lastElevSamplePt_ = {std::numeric_limits<double>::quiet_NaN(),
                         std::numeric_limits<double>::quiet_NaN()};
    clearLayoutError();

    // Hydraulic overlays belong to the previous project's results.
    zeroFlowPipeIds_.clear();
    zeroFlowPipeSet_.clear();
    connectivityMarks_.clear();
    pressureLimitMarkers_.clear();

    // Placement prototypes may reference catalog ids / node ids of the
    // previous project.
    wsPrototype_ = {};
    pipePrototype_ = {};
    tapePrototype_ = {};
    cvPrototype_ = {};
    outletPrototype_ = {};
    pumpPrototype_ = {};
    miscHydraulicPrototype_ = {};
    controllerPrototype_ = {};
    lightPrototype_ = {};
    miscElectricalPrototype_ = {};
    electricalJunctionPrototype_ = irrigation::core::ElectricalJunctionEntity{{}, {}, true};
    spraylineTemplate_ = {};
    pendingWireCatalogId_ = {};
    contourPrototype_ = {};
    contourSimplificationToleranceM_ = 0.0;
    spotHeightPrototype_ = {};
    irrigationAreaPrototype_ = {};
    dimensionStyle_.layer.clear();

    approvedRasterPaths_.clear();
    rasterCache_.clear();
    // The next project's folder is set right after; the old folder must not
    // carry trust over to the new project's images.
    projectFilePath_.clear();

    if (activeTool_ != PlanTool::Select) {
        activeTool_ = PlanTool::Select;
        setCursor(Qt::ArrowCursor);
        emit toolChanged(activeTool_);
    }
    emit selectionChanged(selectedIds_);
    update();
}

irrigation::core::BoundingBox2D PlanViewportWidget::entityWorldBounds(
    const irrigation::core::Project& project,
    const irrigation::core::EntityVariant& entity) {
    irrigation::core::BoundingBox2D box;
    auto expandNode = [&](irrigation::core::EntityId nodeId) {
        if (const auto p = nodeWorldPosition(project, nodeId)) {
            box.expand(*p);
        }
    };
    if (const auto* pipe = std::get_if<irrigation::core::PipeEntity>(&entity)) {
        expandNode(pipe->startNodeId);
        expandNode(pipe->endNodeId);
        return box;
    }
    if (const auto* wire = std::get_if<irrigation::core::WireEntity>(&entity)) {
        expandNode(wire->startNodeId);
        expandNode(wire->endNodeId);
        return box;
    }
    return irrigation::core::computeEntityBounds(entity);
}

irrigation::core::BoundingBox2D PlanViewportWidget::selectionWorldBounds() const {
    irrigation::core::BoundingBox2D bounds;
    if (!projectService_) {
        return bounds;
    }
    const auto& project = projectService_->currentProject();
    for (const auto id : selectedIds_) {
        if (const auto* ent = project.findEntity(id)) {
            bounds.expand(entityWorldBounds(project, *ent));
        }
    }
    return bounds;
}

void PlanViewportWidget::setDimensionStyle(const DimensionStyle& style) {
    dimensionStyle_ = style;
}

const PlanViewportWidget::DimensionStyle& PlanViewportWidget::dimensionStyle() const {
    return dimensionStyle_;
}

void PlanViewportWidget::setLeaderDatumStyle(const LeaderDatumStyle& style) {
    leaderDatumStyle_ = style;
}

const PlanViewportWidget::LeaderDatumStyle& PlanViewportWidget::leaderDatumStyle() const {
    return leaderDatumStyle_;
}

QString PlanViewportWidget::formatDimensionLength(double meters) const {
    irrigation::core::LengthUnit unit = irrigation::core::LengthUnit::Meter;
    if (projectService_) {
        unit = projectService_->currentProject().units.distance;
    }
    const double value = irrigation::core::convertLength(
        meters, irrigation::core::LengthUnit::Meter, unit);
    return QStringLiteral("%1 %2")
        .arg(formatNumber(value, 2), QString::fromUtf8(irrigation::core::lengthUnitSymbol(unit)));
}

QString PlanViewportWidget::decorateDimensionLabel(const QString& measured) const {
    const QString body = (dimensionStyle_.textOverwrite &&
                          !dimensionStyle_.textOverwriteValue.isEmpty())
                             ? dimensionStyle_.textOverwriteValue
                             : measured;
    return dimensionStyle_.textPrefix + body + dimensionStyle_.textSuffix;
}

std::string PlanViewportWidget::dimensionLayer(const std::string& fallback) const {
    const std::string wanted = dimensionStyle_.layer.trimmed().toStdString();
    if (wanted.empty() || !projectService_) {
        return fallback;
    }
    for (const auto& layer : projectService_->currentProject().layers) {
        if (layer.name == wanted) {
            return wanted;
        }
    }
    return fallback;
}

QImage PlanViewportWidget::loadCachedRasterImage(const QString& resolvedPath) const {
    if (resolvedPath.isEmpty() || !isRasterPathTrusted(resolvedPath)) {
        // Never probe untrusted locations (UNC shares leak credentials).
        return {};
    }
    const QFileInfo fi(resolvedPath);
    if (!fi.exists() || !fi.isFile()) {
        rasterCache_.remove(resolvedPath);
        return {};
    }
    const qint64 mtimeMs = fi.lastModified().toMSecsSinceEpoch();
    const qint64 fileSize = fi.size();

    const auto it = rasterCache_.constFind(resolvedPath);
    if (it != rasterCache_.constEnd() &&
        it->lastModifiedMs == mtimeMs &&
        it->fileSize == fileSize) {
        return it->image;
    }

    QImage img = loadRasterImageFile(resolvedPath);
    if (img.isNull()) {
        rasterCache_.remove(resolvedPath);
        return {};
    }
    CachedRasterImage entry;
    entry.image = img;
    entry.lastModifiedMs = mtimeMs;
    entry.fileSize = fileSize;
    rasterCache_.insert(resolvedPath, entry);
    return img;
}

void PlanViewportWidget::setThemeMode(irrigation::ui::style::ThemeMode mode) {
    themeMode_ = mode;
    update();
}

void PlanViewportWidget::setBasePoint(const irrigation::core::Point2D& pt) {
    if (!isFinitePoint(pt)) {
        return;
    }
    basePoint_ = pt;
    emitCursorReadout(cursorWorld_);
    update();
}

irrigation::core::Point2D PlanViewportWidget::basePoint() const {
    return basePoint_;
}

const irrigation::core::IGeometryEditor* PlanViewportWidget::geometryEditor() const {
    return geometryEditor_.get();
}

const irrigation::core::INetworkLayoutEngine* PlanViewportWidget::networkLayoutEngine() const {
    return networkEngine_.get();
}

const irrigation::core::ITerrainEngine* PlanViewportWidget::terrainEngine() const {
    return terrainEngine_.get();
}

const irrigation::core::IIrrigationAreaEngine* PlanViewportWidget::irrigationAreaEngine() const {
    return areaEngine_.get();
}

double PlanViewportWidget::pixelsPerMeter() const {
    return pixelsPerMeter_;
}

void PlanViewportWidget::setDefaultSnapBehavior(
    irrigation::core::DefaultSnapBehavior behavior) {
    if (defaultSnapBehavior_ == behavior) {
        return;
    }
    defaultSnapBehavior_ = behavior;
    emit defaultSnapBehaviorChanged(defaultSnapBehavior_);
    update();
}

irrigation::core::DefaultSnapBehavior PlanViewportWidget::defaultSnapBehavior() const {
    return defaultSnapBehavior_;
}

void PlanViewportWidget::cycleDefaultSnapBehavior() {
    using irrigation::core::DefaultSnapBehavior;
    switch (defaultSnapBehavior_) {
        case DefaultSnapBehavior::Connect:
            setDefaultSnapBehavior(DefaultSnapBehavior::Place);
            break;
        case DefaultSnapBehavior::Place:
            setDefaultSnapBehavior(DefaultSnapBehavior::SnapToGrid);
            break;
        case DefaultSnapBehavior::SnapToGrid:
            setDefaultSnapBehavior(DefaultSnapBehavior::Connect);
            break;
    }
}

void PlanViewportWidget::setShowWettedRadii(bool show) {
    if (showWettedRadii_ == show) {
        return;
    }
    showWettedRadii_ = show;
    emit wettedRadiiVisibilityChanged(showWettedRadii_);
    update();
}

bool PlanViewportWidget::showWettedRadii() const {
    return showWettedRadii_;
}

irrigation::core::LiveFlowSummary PlanViewportWidget::liveFlowSummary() const {
    if (!projectService_ || !networkEngine_) {
        return {};
    }
    std::optional<irrigation::core::EntityId> seed;
    if (!selectedIds_.empty()) {
        seed = selectedIds_.front();
    }
    return networkEngine_->computeLiveFlow(projectService_->currentProject(), seed);
}

QString PlanViewportWidget::lastLayoutError() const {
    return lastLayoutError_;
}

irrigation::core::ErrorCode PlanViewportWidget::lastLayoutErrorCode() const {
    return lastLayoutErrorCode_;
}

void PlanViewportWidget::setLayoutError(irrigation::core::ErrorCode code,
                                        const QString& message) {
    lastLayoutErrorCode_ = code;
    lastLayoutError_ = message;
    emit statusMessage(message);
}

void PlanViewportWidget::clearLayoutError() {
    lastLayoutErrorCode_ = irrigation::core::ErrorCode::Ok;
    lastLayoutError_.clear();
}

void PlanViewportWidget::emitLiveFlow() {
    emit liveFlowChanged(liveFlowSummary());
}

void PlanViewportWidget::setWaterSupplyPrototype(
    const irrigation::core::WaterSupplyEntity& proto) {
    wsPrototype_ = proto;
}

void PlanViewportWidget::setPipePrototype(const irrigation::core::PipeEntity& proto) {
    pipePrototype_ = proto;
}

void PlanViewportWidget::setTapePrototype(const irrigation::core::TapeEntity& proto) {
    tapePrototype_ = proto;
}

void PlanViewportWidget::setControlValvePrototype(
    const irrigation::core::ControlValveEntity& proto) {
    cvPrototype_ = proto;
}

void PlanViewportWidget::setOutletPrototype(const irrigation::core::OutletEntity& proto) {
    outletPrototype_ = proto;
}

void PlanViewportWidget::setPumpPrototype(const irrigation::core::PumpEntity& proto) {
    pumpPrototype_ = proto;
}

void PlanViewportWidget::setMiscHydraulicPrototype(
    const irrigation::core::MiscHydraulicEntity& proto) {
    miscHydraulicPrototype_ = proto;
}

void PlanViewportWidget::setControllerPrototype(
    const irrigation::core::ControllerEntity& proto) {
    controllerPrototype_ = proto;
}

void PlanViewportWidget::setLightPrototype(const irrigation::core::LightEntity& proto) {
    lightPrototype_ = proto;
}

void PlanViewportWidget::setMiscElectricalPrototype(
    const irrigation::core::MiscElectricalEntity& proto) {
    miscElectricalPrototype_ = proto;
}

void PlanViewportWidget::setElectricalJunctionPrototype(
    const irrigation::core::ElectricalJunctionEntity& proto) {
    electricalJunctionPrototype_ = proto;
}

void PlanViewportWidget::setSpraylineParamsTemplate(
    const irrigation::core::SpraylineParams& params) {
    spraylineTemplate_ = params;
}

void PlanViewportWidget::setPendingWireCatalogId(
    const irrigation::core::CatalogItemId& wireId) {
    pendingWireCatalogId_ = wireId;
}

void PlanViewportWidget::setContourPrototype(
    const irrigation::core::ContourEntity& proto,
    double simplificationToleranceM) {
    contourPrototype_ = proto;
    contourSimplificationToleranceM_ = std::max(0.0, simplificationToleranceM);
}

void PlanViewportWidget::setSpotHeightPrototype(
    const irrigation::core::SpotHeightEntity& proto) {
    spotHeightPrototype_ = proto;
}

void PlanViewportWidget::setIrrigationAreaPrototype(
    const irrigation::core::IrrigationAreaEntity& proto) {
    irrigationAreaPrototype_ = proto;
}

void PlanViewportWidget::setZeroFlowPipeIds(
    const std::vector<irrigation::core::EntityId>& ids) {
    zeroFlowPipeIds_ = ids;
    zeroFlowPipeSet_.clear();
    zeroFlowPipeSet_.reserve(ids.size());
    for (const auto id : ids) {
        zeroFlowPipeSet_.insert(id);
    }
    update();
}

void PlanViewportWidget::clearZeroFlowPipeIds() {
    if (!zeroFlowPipeIds_.empty() || !zeroFlowPipeSet_.empty()) {
        zeroFlowPipeIds_.clear();
        zeroFlowPipeSet_.clear();
        update();
    }
}

const std::vector<irrigation::core::EntityId>&
PlanViewportWidget::zeroFlowPipeIds() const {
    return zeroFlowPipeIds_;
}

void PlanViewportWidget::setConnectivityMarks(
    const std::vector<irrigation::core::Point2D>& points) {
    connectivityMarks_ = points;
    update();
}

void PlanViewportWidget::clearConnectivityMarks() {
    if (!connectivityMarks_.empty()) {
        connectivityMarks_.clear();
        update();
    }
}

const std::vector<irrigation::core::Point2D>&
PlanViewportWidget::connectivityMarks() const {
    return connectivityMarks_;
}

void PlanViewportWidget::setPressureLimitMarkers(
    const std::vector<irrigation::core::ZonePressureMarker>& markers) {
    pressureLimitMarkers_ = markers;
    update();
}

void PlanViewportWidget::clearPressureLimitMarkers() {
    if (!pressureLimitMarkers_.empty()) {
        pressureLimitMarkers_.clear();
        update();
    }
}

const std::vector<irrigation::core::ZonePressureMarker>&
PlanViewportWidget::pressureLimitMarkers() const {
    return pressureLimitMarkers_;
}

void PlanViewportWidget::setPressureLimitMarkerSettings(
    const irrigation::core::PressureLimitMarkerSettings& settings) {
    pressureLimitMarkerSettings_ = settings;
    update();
}

const irrigation::core::PressureLimitMarkerSettings&
PlanViewportWidget::pressureLimitMarkerSettings() const {
    return pressureLimitMarkerSettings_;
}

irrigation::core::EntityId PlanViewportWidget::addContour(
    const irrigation::core::ContourEntity& contour,
    double simplificationToleranceM) {
    if (!projectService_ || !terrainEngine_) {
        setLayoutError(irrigation::core::ErrorCode::InvalidArgument,
                       tr("No active project."));
        return irrigation::core::kInvalidEntityId;
    }
    irrigation::core::EntityId createdId = irrigation::core::kInvalidEntityId;
    const auto status = projectService_->applyMutation(
        "Add Contour",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            const auto res = terrainEngine_->addContour(
                proj, contour, simplificationToleranceM);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
            }
            if (res.value.has_value()) {
                createdId = *res.value;
            }
            return irrigation::core::Status::success(res.diagnostics);
        });
    if (!status.ok()) {
        setLayoutError(status.error,
                       status.message.empty() ? tr("Failed to add contour.")
                                              : QString::fromStdString(status.message));
        return irrigation::core::kInvalidEntityId;
    }
    clearLayoutError();
    if (!contour.vertices.empty()) {
        basePoint_ = contour.vertices.back();
    }
    hasTerrainEntities_ = true;
    emit projectMutated();
    update();
    return createdId;
}

irrigation::core::EntityId PlanViewportWidget::addSpotHeight(
    const irrigation::core::SpotHeightEntity& spot) {
    if (!projectService_ || !terrainEngine_) {
        setLayoutError(irrigation::core::ErrorCode::InvalidArgument,
                       tr("No active project."));
        return irrigation::core::kInvalidEntityId;
    }
    irrigation::core::EntityId createdId = irrigation::core::kInvalidEntityId;
    const auto status = projectService_->applyMutation(
        "Add Spot Height",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            const auto res = terrainEngine_->addSpotHeight(proj, spot);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
            }
            if (res.value.has_value()) {
                createdId = *res.value;
            }
            return irrigation::core::Status::success(res.diagnostics);
        });
    if (!status.ok()) {
        setLayoutError(status.error,
                       status.message.empty() ? tr("Failed to add spot height.")
                                              : QString::fromStdString(status.message));
        return irrigation::core::kInvalidEntityId;
    }
    clearLayoutError();
    basePoint_ = spot.position;
    hasTerrainEntities_ = true;
    emit projectMutated();
    update();
    return createdId;
}

irrigation::core::EntityId PlanViewportWidget::addIrrigationArea(
    const irrigation::core::IrrigationAreaEntity& area,
    bool alignEnclosedOutlets) {
    if (!projectService_ || !areaEngine_) {
        setLayoutError(irrigation::core::ErrorCode::InvalidArgument,
                       tr("No active project."));
        return irrigation::core::kInvalidEntityId;
    }
    irrigation::core::EntityId createdId = irrigation::core::kInvalidEntityId;
    const auto status = projectService_->applyMutation(
        "Add Irrigation Area",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            const auto res = areaEngine_->addIrrigationArea(
                proj, area, alignEnclosedOutlets);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
            }
            if (res.value.has_value()) {
                createdId = *res.value;
            }
            return irrigation::core::Status::success(res.diagnostics);
        });
    if (!status.ok()) {
        setLayoutError(status.error,
                       status.message.empty() ? tr("Failed to add irrigation area.")
                                              : QString::fromStdString(status.message));
        return irrigation::core::kInvalidEntityId;
    }
    clearLayoutError();
    if (!area.vertices.empty()) {
        basePoint_ = area.vertices.back();
    }
    emitLiveFlow();
    emit projectMutated();
    update();
    return createdId;
}

irrigation::core::ShowFlowSummary PlanViewportWidget::evaluateShowFlowLasso(
    const std::vector<irrigation::core::Point2D>& lassoPolygon) const {
    if (!projectService_ || !areaEngine_) {
        return {};
    }
    return areaEngine_->computeShowFlowLasso(
        projectService_->currentProject(), lassoPolygon);
}

irrigation::core::NodeElevationUpdateSummary PlanViewportWidget::interpolateElevations() {
    irrigation::core::NodeElevationUpdateSummary summary;
    if (!projectService_ || !terrainEngine_) {
        setLayoutError(irrigation::core::ErrorCode::InvalidArgument,
                       tr("No active project."));
        return summary;
    }
    const auto status = projectService_->applyMutation(
        "Interpolate Node Elevations",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            summary = terrainEngine_->interpolateProjectNodeElevations(proj);
            return irrigation::core::Status::success(summary.diagnostics);
        });
    if (!status.ok()) {
        setLayoutError(status.error,
                       status.message.empty()
                           ? tr("Failed to interpolate node elevations.")
                           : QString::fromStdString(status.message));
        return summary;
    }
    clearLayoutError();
    emit projectMutated();
    update();
    return summary;
}

bool PlanViewportWidget::placeWaterSupply(const irrigation::core::WaterSupplyEntity& ws) {
    if (!projectService_ || !networkEngine_) {
        setLayoutError(irrigation::core::ErrorCode::InvalidArgument,
                       tr("No active project."));
        return false;
    }
    irrigation::core::PlacementOptions opts;
    opts.snapBehavior = defaultSnapBehavior_;
    opts.autoCreateWettedRadius = showWettedRadii_;
    const auto status = projectService_->applyMutation(
        "Place Water Supply",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            const auto res = networkEngine_->placeWaterSupply(proj, ws, opts);
            return res.ok()
                       ? irrigation::core::Status::success(res.diagnostics)
                       : irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
        });
    if (!status.ok()) {
        setLayoutError(status.error,
                       status.message.empty() ? tr("Failed to place water supply.")
                                              : QString::fromStdString(status.message));
        return false;
    }
    clearLayoutError();
    basePoint_ = ws.position;
    emitLiveFlow();
    emit projectMutated();
    update();
    return true;
}

irrigation::core::EntityId PlanViewportWidget::placePipeSegment(
    const irrigation::core::Point2D& a,
    const irrigation::core::Point2D& b,
    const irrigation::core::PipeEntity& proto) {
    if (!projectService_ || !networkEngine_) {
        setLayoutError(irrigation::core::ErrorCode::InvalidArgument,
                       tr("No active project."));
        return irrigation::core::kInvalidEntityId;
    }
    irrigation::core::PlacementOptions opts;
    opts.snapBehavior = defaultSnapBehavior_;
    opts.autoCreateWettedRadius = showWettedRadii_;
    irrigation::core::EntityId placedId = irrigation::core::kInvalidEntityId;
    const auto status = projectService_->applyMutation(
        "Place Pipe Segment",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            const auto res = networkEngine_->placePipeSegment(proj, a, b, proto, opts);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
            }
            if (res.value.has_value()) {
                placedId = !res.value->createdPipeIds.empty()
                               ? res.value->createdPipeIds.front()
                               : res.value->placedId;
            }
            return irrigation::core::Status::success(res.diagnostics);
        });
    if (!status.ok()) {
        setLayoutError(status.error,
                       status.message.empty() ? tr("Failed to place pipe segment.")
                                              : QString::fromStdString(status.message));
        return irrigation::core::kInvalidEntityId;
    }
    clearLayoutError();
    basePoint_ = b;
    emitLiveFlow();
    emit projectMutated();
    update();
    return placedId;
}

irrigation::core::EntityId PlanViewportWidget::placeTape(
    const irrigation::core::TapeEntity& tape) {
    if (!projectService_) {
        return irrigation::core::kInvalidEntityId;
    }
    irrigation::core::EntityId createdId = irrigation::core::kInvalidEntityId;
    const auto st = projectService_->applyMutation(
        "Place Tape",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            using irrigation::core::ErrorCode;
            using irrigation::core::Status;
            irrigation::core::TapeEntity copy = tape;
            // Always allocate a fresh uid: a stale prototype uid would make
            // addEntity() silently overwrite an existing entity.
            copy.base.uid = irrigation::core::kInvalidEntityId;
            copy.hydraulicResult.reset();
            if (copy.vertices.size() < 2) {
                return Status::failure(ErrorCode::InvalidArgument,
                                       "Tape requires at least 2 vertices.");
            }
            for (const auto& v : copy.vertices) {
                if (!isFinitePoint(v)) {
                    return Status::failure(ErrorCode::InvalidArgument,
                                           "Tape vertices must be finite coordinates.");
                }
            }
            if (copy.startNodeId != irrigation::core::kInvalidEntityId) {
                const auto* node = proj.findEntity(copy.startNodeId);
                if (!node || !nodeWorldPosition(proj, copy.startNodeId).has_value()) {
                    // Node from another project / deleted: place unconnected.
                    copy.startNodeId = irrigation::core::kInvalidEntityId;
                }
            }
            if (!copy.catalogTapeId.empty()) {
                const bool known = std::any_of(
                    proj.catalog.tapes.begin(), proj.catalog.tapes.end(),
                    [&](const auto& t) { return t.base.id == copy.catalogTapeId; });
                if (!known) {
                    return Status::failure(
                        ErrorCode::NotFound,
                        "Tape catalog item not found in this project: " + copy.catalogTapeId);
                }
            }
            if (copy.base.layer.empty()) {
                copy.base.layer = irrigation::core::defaultLayerForEntityType(
                    irrigation::core::EntityType::Tape);
            }
            createdId = proj.addEntity(copy);
            return Status::success();
        });
    if (!st.ok()) {
        setLayoutError(st.error, QString::fromStdString(st.message));
        return irrigation::core::kInvalidEntityId;
    }
    clearLayoutError();
    emitLiveFlow();
    emit projectMutated();
    update();
    return createdId;
}

bool PlanViewportWidget::placeControlValve(const irrigation::core::ControlValveEntity& cv) {
    if (!projectService_ || !networkEngine_) {
        setLayoutError(irrigation::core::ErrorCode::InvalidArgument,
                       tr("No active project."));
        return false;
    }
    irrigation::core::PlacementOptions opts;
    opts.snapBehavior = defaultSnapBehavior_;
    opts.autoCreateWettedRadius = showWettedRadii_;
    const auto status = projectService_->applyMutation(
        "Place Control Valve",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            const auto res = networkEngine_->placeControlValve(proj, cv, opts);
            return res.ok()
                       ? irrigation::core::Status::success(res.diagnostics)
                       : irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
        });
    if (!status.ok()) {
        setLayoutError(status.error,
                       status.message.empty() ? tr("Failed to place control valve.")
                                              : QString::fromStdString(status.message));
        return false;
    }
    clearLayoutError();
    basePoint_ = cv.position;
    emitLiveFlow();
    emit projectMutated();
    update();
    return true;
}

irrigation::core::EntityId PlanViewportWidget::placeOutlet(
    const irrigation::core::OutletEntity& outlet) {
    if (!projectService_ || !networkEngine_) {
        setLayoutError(irrigation::core::ErrorCode::InvalidArgument,
                       tr("No active project."));
        return irrigation::core::kInvalidEntityId;
    }
    irrigation::core::PlacementOptions opts;
    opts.snapBehavior = defaultSnapBehavior_;
    opts.autoCreateWettedRadius = showWettedRadii_;
    irrigation::core::EntityId placedId = irrigation::core::kInvalidEntityId;
    const auto status = projectService_->applyMutation(
        "Place Outlet",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            const auto res = networkEngine_->placeOutlet(proj, outlet, opts);
            if (!res.ok()) {
                return irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
            }
            if (res.value.has_value()) {
                placedId = res.value->placedId;
            }
            return irrigation::core::Status::success(res.diagnostics);
        });
    if (!status.ok()) {
        setLayoutError(status.error,
                       status.message.empty() ? tr("Failed to place outlet.")
                                              : QString::fromStdString(status.message));
        return irrigation::core::kInvalidEntityId;
    }
    clearLayoutError();
    basePoint_ = outlet.position;
    emitLiveFlow();
    emit projectMutated();
    update();
    return placedId;
}

bool PlanViewportWidget::updateOutletWettedArc(irrigation::core::EntityId outletId,
                                               double startAngleDeg,
                                               double includedAngleDeg) {
    if (!projectService_ || !networkEngine_) {
        setLayoutError(irrigation::core::ErrorCode::InvalidArgument,
                       tr("No active project."));
        return false;
    }
    const auto status = projectService_->applyMutation(
        "Update Wetted Arc",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            return networkEngine_->updateOutletWettedArc(
                proj, outletId, startAngleDeg, includedAngleDeg);
        });
    if (!status.ok()) {
        setLayoutError(status.error,
                       status.message.empty() ? tr("Failed to update wetted arc.")
                                              : QString::fromStdString(status.message));
        return false;
    }
    clearLayoutError();
    emitLiveFlow();
    emit projectMutated();
    update();
    return true;
}

void PlanViewportWidget::selectConnectedFromSelection() {
    if (!projectService_ || !networkEngine_ || selectedIds_.empty()) {
        emit statusMessage(tr("Select a hydraulic or electrical entity first."));
        return;
    }
    const auto& project = projectService_->currentProject();
    std::vector<irrigation::core::EntityId> merged;
    std::unordered_set<irrigation::core::EntityId> seen;
    for (const auto seed : selectedIds_) {
        const auto connected = networkEngine_->selectConnected(project, seed);
        for (const auto id : connected) {
            if (seen.insert(id).second) {
                merged.push_back(id);
            }
        }
    }
    if (merged.empty()) {
        emit statusMessage(tr("No connected entities found."));
        return;
    }
    selectEntities(merged);
    emit statusMessage(tr("Selected %1 connected entity(ies).")
                           .arg(static_cast<qulonglong>(merged.size())));
}

void PlanViewportWidget::setActiveTool(PlanTool tool) {
    if (activeTool_ == tool && draftPoints_.empty()) {
        return;
    }
    activeTool_ = tool;
    draftPoints_.clear();
    isBoxSelecting_ = false;
    boxSelectPending_ = false;
    isPanning_ = false;

    if (tool == PlanTool::Pan || tool == PlanTool::DynamicPan) {
        setCursor(Qt::OpenHandCursor);
    } else if (tool == PlanTool::Select) {
        setCursor(Qt::ArrowCursor);
    } else {
        setCursor(Qt::CrossCursor);
    }

    emit toolChanged(activeTool_);
    update();
}

PlanTool PlanViewportWidget::activeTool() const {
    return activeTool_;
}

bool PlanViewportWidget::effectiveOrtho() const {
    return orthoEnabled_ ^ ctrlTempOrtho_;
}

double PlanViewportWidget::effectiveSnapToleranceM() const {
    double paperMm = 2.0;
    double minM = 0.05;
    double maxM = 2.0;
    if (projectService_) {
        const auto& ws = projectService_->currentProject().workspace;
        paperMm = ws.snapTolerancePaperMm;
        minM = ws.minSnapToleranceM;
        maxM = ws.maxSnapToleranceM;
    }
    // Assume ~96 dpi => 1 mm ~ 3.7795 px.
    const double metersPerPx = (pixelsPerMeter_ > 1e-9) ? (1.0 / pixelsPerMeter_) : 0.1;
    const double metersPerPaperMm = metersPerPx * 3.779527559;
    return irrigation::core::computeEffectiveSnapToleranceM(
        paperMm, metersPerPaperMm, minM, maxM);
}

std::string PlanViewportWidget::activeDrawingLayer() const {
    if (projectService_) {
        const auto& ov = projectService_->currentProject().currentLayerOverrides;
        if (ov.drawing.has_value() && !ov.drawing->empty()) {
            return *ov.drawing;
        }
    }
    return irrigation::core::defaultLayerForEntityType(
        irrigation::core::EntityType::GeometricPrimitive);
}

irrigation::core::Point2D PlanViewportWidget::resolveCursorWorld(
    const QPointF& screenPos,
    bool applySnap,
    bool applyOrtho) {
    irrigation::core::Point2D world = screenToWorld(screenPos);
    lastSnap_ = {};

    const bool effectiveSnap = applySnap && !altSuspendSnaps_;
    if (effectiveSnap && !oneShotSnap_.has_value() &&
        defaultSnapBehavior_ == irrigation::core::DefaultSnapBehavior::SnapToGrid) {
        double spacingX = 1.0;
        double spacingY = 1.0;
        irrigation::core::Point2D origin{0.0, 0.0};
        if (projectService_) {
            const auto& ws = projectService_->currentProject().workspace;
            if (ws.gridSpacingX > 1e-6) spacingX = ws.gridSpacingX;
            if (ws.gridSpacingY > 1e-6) spacingY = ws.gridSpacingY;
            origin = ws.gridOrigin;
        }
        world = irrigation::core::snapToGrid(world, spacingX, spacingY, origin);
    }

    const bool hasSnapModes = oneShotSnap_.has_value() || !runningSnaps_.empty();
    const bool allowGeomSnap = effectiveSnap && snapEngine_ && projectService_ && hasSnapModes &&
                               (oneShotSnap_.has_value() ||
                                defaultSnapBehavior_ != irrigation::core::DefaultSnapBehavior::SnapToGrid);
    if (allowGeomSnap) {
        irrigation::core::SnapQuery query;
        query.cursor = world;
        if (!draftPoints_.empty()) {
            query.referencePoint = draftPoints_.back();
        }
        query.toleranceM = effectiveSnapToleranceM();
        query.percentValue = percentSnapValue_;
        if (oneShotSnap_.has_value()) {
            query.activeModes = {*oneShotSnap_};
        } else {
            query.activeModes = runningSnaps_;
        }
        query.visibleLayersOnly = true;
        lastSnap_ = snapEngine_->findSnap(projectService_->currentProject(), query);
        if (lastSnap_.found && isFinitePoint(lastSnap_.point)) {
            world = lastSnap_.point;
        }
    }

    if (applyOrtho && effectiveOrtho() && !draftPoints_.empty() && !lastSnap_.found) {
        double orthoAngle = 0.0;
        if (projectService_) {
            orthoAngle = projectService_->currentProject().workspace.orthoAngleDeg;
        }
        world = irrigation::core::constrainOrtho(draftPoints_.back(), world, orthoAngle);
    }

    return world;
}

QPointF PlanViewportWidget::worldToScreen(const irrigation::core::Point2D& world) const {
    const double cx = 0.5 * static_cast<double>(std::max(1, width()));
    const double cy = 0.5 * static_cast<double>(std::max(1, height()));
    const double sx = cx + (world.x - viewCenter_.x) * pixelsPerMeter_;
    const double sy = cy - (world.y - viewCenter_.y) * pixelsPerMeter_;
    return QPointF(sx, sy);
}

irrigation::core::Point2D PlanViewportWidget::screenToWorld(const QPointF& screen) const {
    const double cx = 0.5 * static_cast<double>(std::max(1, width()));
    const double cy = 0.5 * static_cast<double>(std::max(1, height()));
    const double invScale = (pixelsPerMeter_ > 1e-9) ? (1.0 / pixelsPerMeter_) : 1.0;
    return irrigation::core::Point2D{
        viewCenter_.x + (screen.x() - cx) * invScale,
        viewCenter_.y - (screen.y() - cy) * invScale
    };
}

irrigation::core::BoundingBox2D PlanViewportWidget::currentViewBounds() const {
    const double halfW = 0.5 * static_cast<double>(std::max(1, width())) / std::max(pixelsPerMeter_, 1e-9);
    const double halfH = 0.5 * static_cast<double>(std::max(1, height())) / std::max(pixelsPerMeter_, 1e-9);
    irrigation::core::BoundingBox2D box;
    box.min = {viewCenter_.x - halfW, viewCenter_.y - halfH};
    box.max = {viewCenter_.x + halfW, viewCenter_.y + halfH};
    box.valid = true;
    return box;
}

void PlanViewportWidget::pushViewHistory() {
    const auto cur = currentViewBounds();
    if (!cur.valid) {
        return;
    }
    if (!viewHistory_.empty() && viewHistory_.back() == cur) {
        return;
    }
    viewHistory_.push_back(cur);
    if (viewHistory_.size() > kMaxViewHistory) {
        viewHistory_.erase(viewHistory_.begin());
    }
}

void PlanViewportWidget::zoomToBounds(const irrigation::core::BoundingBox2D& bounds,
                                      double marginFraction) {
    if (!bounds.valid) {
        return;
    }
    pushViewHistory();

    const double wPx = static_cast<double>(std::max(1, width()));
    const double hPx = static_cast<double>(std::max(1, height()));
    const double bw = std::max(bounds.width(), 1e-3);
    const double bh = std::max(bounds.height(), 1e-3);
    const double scaleFactor = std::max(0.0, 1.0 - 2.0 * marginFraction);
    const double effW = std::max(1.0, wPx * scaleFactor);
    const double effH = std::max(1.0, hPx * scaleFactor);

    viewCenter_ = bounds.center();
    pixelsPerMeter_ = std::clamp(std::min(effW / bw, effH / bh),
                                 kMinPixelsPerMeter, kMaxPixelsPerMeter);
    syncScrollBarsFromView();
    emit viewChanged();
    update();
}

void PlanViewportWidget::zoomAll() {
    if (!projectService_) {
        return;
    }
    const auto bounds = irrigation::core::computeProjectBounds(
        projectService_->currentProject(), true);
    if (!bounds.valid || (bounds.width() < 1e-6 && bounds.height() < 1e-6)) {
        irrigation::core::BoundingBox2D fallback;
        if (bounds.valid) {
            fallback.expand(irrigation::core::Point2D{bounds.center().x - 10.0, bounds.center().y - 10.0});
            fallback.expand(irrigation::core::Point2D{bounds.center().x + 10.0, bounds.center().y + 10.0});
        } else {
            fallback.expand(irrigation::core::Point2D{0.0, 0.0});
            fallback.expand(irrigation::core::Point2D{100.0, 100.0});
        }
        zoomToBounds(fallback, 0.05);
        return;
    }
    zoomToBounds(bounds, 0.08);
}

void PlanViewportWidget::zoomIn() {
    pushViewHistory();
    const double zf = std::clamp(mouseZoomFactor_, 1.01, 10.0);
    pixelsPerMeter_ = std::clamp(pixelsPerMeter_ * zf,
                                 kMinPixelsPerMeter, kMaxPixelsPerMeter);
    syncScrollBarsFromView();
    emit viewChanged();
    update();
}

void PlanViewportWidget::zoomOut() {
    pushViewHistory();
    const double zf = std::clamp(mouseZoomFactor_, 1.01, 10.0);
    pixelsPerMeter_ = std::clamp(pixelsPerMeter_ / zf,
                                 kMinPixelsPerMeter, kMaxPixelsPerMeter);
    syncScrollBarsFromView();
    emit viewChanged();
    update();
}

void PlanViewportWidget::zoomPrevious() {
    if (viewHistory_.empty()) {
        return;
    }
    const auto prev = viewHistory_.back();
    viewHistory_.pop_back();
    const double wPx = static_cast<double>(std::max(1, width()));
    const double hPx = static_cast<double>(std::max(1, height()));
    const double bw = std::max(prev.width(), 1e-3);
    const double bh = std::max(prev.height(), 1e-3);
    viewCenter_ = prev.center();
    pixelsPerMeter_ = std::clamp(std::min(wPx / bw, hPx / bh),
                                 kMinPixelsPerMeter, kMaxPixelsPerMeter);
    syncScrollBarsFromView();
    emit viewChanged();
    update();
}

void PlanViewportWidget::zoomSelected() {
    if (!projectService_ || selectedIds_.empty()) {
        return;
    }
    irrigation::core::BoundingBox2D bounds = selectionWorldBounds();
    if (!bounds.valid) {
        return;
    }
    if (bounds.width() < 1e-3 && bounds.height() < 1e-3) {
        const auto c = bounds.center();
        bounds.expand(irrigation::core::Point2D{c.x - 2.0, c.y - 2.0});
        bounds.expand(irrigation::core::Point2D{c.x + 2.0, c.y + 2.0});
    }
    zoomToBounds(bounds, 0.12);
}

void PlanViewportWidget::gotoWorldCoords(const irrigation::core::Point2D& worldPt) {
    if (!isFinitePoint(worldPt)) {
        return;
    }
    pushViewHistory();
    viewCenter_ = worldPt;
    cursorWorld_ = worldPt;
    syncScrollBarsFromView();
    emitCursorReadout(worldPt);
    emit viewChanged();
    update();
}

void PlanViewportWidget::setSelectionFilter(const irrigation::core::SelectionFilter& filter) {
    selectionFilter_ = filter;
    update();
}

const irrigation::core::SelectionFilter& PlanViewportWidget::selectionFilter() const {
    return selectionFilter_;
}

void PlanViewportWidget::selectEntities(const std::vector<irrigation::core::EntityId>& ids) {
    std::vector<irrigation::core::EntityId> uniqueIds;
    std::unordered_set<irrigation::core::EntityId> seen;
    uniqueIds.reserve(ids.size());
    for (const auto id : ids) {
        if (id == irrigation::core::kInvalidEntityId) {
            continue;
        }
        if (projectService_ && !projectService_->currentProject().findEntity(id)) {
            continue;
        }
        if (seen.insert(id).second) {
            uniqueIds.push_back(id);
        }
    }
    selectedIds_ = std::move(uniqueIds);
    emit selectionChanged(selectedIds_);
    emitLiveFlow();
    update();
}

const std::vector<irrigation::core::EntityId>& PlanViewportWidget::selectedEntityIds() const {
    return selectedIds_;
}

void PlanViewportWidget::setRunningSnaps(const std::vector<irrigation::core::SnapMode>& modes) {
    runningSnaps_ = modes;
    update();
}

const std::vector<irrigation::core::SnapMode>& PlanViewportWidget::runningSnaps() const {
    return runningSnaps_;
}

void PlanViewportWidget::setGridEnabled(bool enabled) {
    gridEnabled_ = enabled;
    update();
}

bool PlanViewportWidget::isGridEnabled() const {
    return gridEnabled_;
}

void PlanViewportWidget::setOrthoEnabled(bool enabled) {
    orthoEnabled_ = enabled;
    update();
}

bool PlanViewportWidget::isOrthoEnabled() const {
    return orthoEnabled_;
}

void PlanViewportWidget::setCircularCursorRadiusM(double radiusM) {
    circularCursorRadiusM_ = std::max(0.0, radiusM);
    update();
}

double PlanViewportWidget::circularCursorRadiusM() const {
    return circularCursorRadiusM_;
}

void PlanViewportWidget::setPendingText(const QString& text, double heightM) {
    pendingText_ = text.isEmpty() ? QStringLiteral("Text") : text;
    pendingTextHeightM_ = std::max(0.05, heightM);
}

void PlanViewportWidget::setDoubleLineParams(double leftOffsetM, double rightOffsetM, bool solidFill) {
    doubleLineLeftOffsetM_ = std::max(0.0, leftOffsetM);
    doubleLineRightOffsetM_ = std::max(0.0, rightOffsetM);
    doubleLineSolidFill_ = solidFill;
}

void PlanViewportWidget::setPolygonParams(int sides, bool circumscribe) {
    polygonSides_ = std::max(3, sides);
    polygonCircumscribe_ = circumscribe;
}

void PlanViewportWidget::setHatchParams(const QString& patternName,
                                        double scale,
                                        double angleDeg,
                                        bool showBoundary) {
    hatchPattern_ = patternName.isEmpty() ? QStringLiteral("ANSI31") : patternName;
    hatchScale_ = std::max(0.01, scale);
    hatchAngleDeg_ = angleDeg;
    hatchShowBoundary_ = showBoundary;
}

void PlanViewportWidget::setSymbolParams(const QString& symbolName,
                                         double widthM,
                                         double heightM,
                                         double orientationDeg) {
    symbolName_ = symbolName.isEmpty() ? QStringLiteral("Symbol") : symbolName;
    symbolWidthM_ = std::max(0.01, widthM);
    symbolHeightM_ = std::max(0.01, heightM);
    symbolOrientationDeg_ = orientationDeg;
}

void PlanViewportWidget::setShowScrollBars(bool show) {
    if (showScrollBars_ == show) {
        return;
    }
    showScrollBars_ = show;
    if (hScrollBar_) {
        hScrollBar_->setVisible(showScrollBars_);
    }
    if (vScrollBar_) {
        vScrollBar_->setVisible(showScrollBars_);
    }
    updateScrollBarGeometry();
    syncScrollBarsFromView();
    update();
}

bool PlanViewportWidget::showScrollBars() const {
    return showScrollBars_;
}

std::vector<irrigation::core::EntityId> PlanViewportWidget::hitTestAllAt(
    const irrigation::core::Point2D& worldPt) const {
    std::vector<irrigation::core::EntityId> ids;
    if (!selectionEngine_ || !projectService_) {
        return ids;
    }
    const double hitTolM = std::max(0.05, 8.0 / std::max(pixelsPerMeter_, 1e-6));
    const auto hits = selectionEngine_->hitTest(
        projectService_->currentProject(),
        worldPt,
        hitTolM,
        selectionFilter_,
        true);
    ids.reserve(hits.size());
    for (const auto& hit : hits) {
        ids.push_back(hit.id);
    }
    return ids;
}

void PlanViewportWidget::setShowSnapAperture(bool show) {
    showSnapAperture_ = show;
    update();
}

bool PlanViewportWidget::showSnapAperture() const {
    return showSnapAperture_;
}

void PlanViewportWidget::setShowSnapPreview(bool show, const QColor& color) {
    showSnapPreview_ = show;
    if (color.isValid()) {
        snapPreviewColor_ = color;
    }
    update();
}

bool PlanViewportWidget::showSnapPreview() const {
    return showSnapPreview_;
}

void PlanViewportWidget::setCrosshairStyle(bool fullCrosshairs, const QColor& color) {
    fullCrosshairs_ = fullCrosshairs;
    if (color.isValid()) {
        crosshairColor_ = color;
        hasCustomCrosshairColor_ = true;
    } else {
        hasCustomCrosshairColor_ = false;
    }
    update();
}

bool PlanViewportWidget::fullCrosshairs() const {
    return fullCrosshairs_;
}

void PlanViewportWidget::setCanvasColors(const QColor& bg,
                                         const QColor& rubberband,
                                         const QColor& selection) {
    hasCustomCanvasColors_ = true;
    if (bg.isValid()) customBgColor_ = bg;
    if (rubberband.isValid()) customRubberbandColor_ = rubberband;
    if (selection.isValid()) customSelectionColor_ = selection;
    update();
}

void PlanViewportWidget::setMouseSettings(double zoomFactor,
                                          bool multiselect,
                                          bool showBars) {
    mouseZoomFactor_ = std::clamp(zoomFactor, 1.01, 10.0);
    multiselectEnabled_ = multiselect;
    setShowScrollBars(showBars);
}

double PlanViewportWidget::mouseZoomFactor() const {
    return mouseZoomFactor_;
}

bool PlanViewportWidget::multiselectEnabled() const {
    return multiselectEnabled_;
}

void PlanViewportWidget::setOneShotSnap(std::optional<irrigation::core::SnapMode> mode) {
    oneShotSnap_ = mode;
    update();
}

void PlanViewportWidget::setPercentSnapValue(double pct) {
    if (std::isfinite(pct)) {
        percentSnapValue_ = std::clamp(pct, -500.0, 500.0);
    }
}

double PlanViewportWidget::percentSnapValue() const noexcept {
    return percentSnapValue_;
}

std::optional<irrigation::core::SnapMode> PlanViewportWidget::oneShotSnap() const {
    return oneShotSnap_;
}

void PlanViewportWidget::setPlaceSnapOverride(bool active) {
    placeSnapOverride_ = active;
    update();
}

bool PlanViewportWidget::placeSnapOverride() const {
    return placeSnapOverride_;
}

void PlanViewportWidget::updateScrollBarGeometry() {
    if (!hScrollBar_ || !vScrollBar_) {
        return;
    }
    const int sbW = showScrollBars_ ? vScrollBar_->sizeHint().width() : 0;
    const int sbH = showScrollBars_ ? hScrollBar_->sizeHint().height() : 0;
    hScrollBar_->setGeometry(0, std::max(0, height() - sbH), std::max(0, width() - sbW), sbH);
    vScrollBar_->setGeometry(std::max(0, width() - sbW), 0, sbW, std::max(0, height() - sbH));
}

void PlanViewportWidget::syncScrollBarsFromView() {
    if (!hScrollBar_ || !vScrollBar_ || syncingScrollBars_) {
        return;
    }
    syncingScrollBars_ = true;
    irrigation::core::BoundingBox2D worldBounds;
    if (projectService_) {
        worldBounds = irrigation::core::computeProjectBounds(
            projectService_->currentProject(), true);
    }
    const auto viewBounds = currentViewBounds();
    worldBounds.expand(viewBounds);
    if (!worldBounds.valid) {
        worldBounds.min = {-50.0, -50.0};
        worldBounds.max = {150.0, 150.0};
        worldBounds.valid = true;
    }
    const double padX = std::max(20.0, worldBounds.width() * 0.5);
    const double padY = std::max(20.0, worldBounds.height() * 0.5);

    const int minX = static_cast<int>(std::llround((worldBounds.min.x - padX) * 10.0));
    const int maxX = static_cast<int>(std::llround((worldBounds.max.x + padX) * 10.0));
    const int curX = static_cast<int>(std::llround(viewCenter_.x * 10.0));
    hScrollBar_->setRange(minX, std::max(minX + 1, maxX));
    hScrollBar_->setPageStep(std::max(1, static_cast<int>(std::llround(viewBounds.width() * 10.0))));
    hScrollBar_->setValue(std::clamp(curX, hScrollBar_->minimum(), hScrollBar_->maximum()));

    const int minY = static_cast<int>(std::llround(-(worldBounds.max.y + padY) * 10.0));
    const int maxY = static_cast<int>(std::llround(-(worldBounds.min.y - padY) * 10.0));
    const int curY = static_cast<int>(std::llround(-viewCenter_.y * 10.0));
    vScrollBar_->setRange(minY, std::max(minY + 1, maxY));
    vScrollBar_->setPageStep(std::max(1, static_cast<int>(std::llround(viewBounds.height() * 10.0))));
    vScrollBar_->setValue(std::clamp(curY, vScrollBar_->minimum(), vScrollBar_->maximum()));

    syncingScrollBars_ = false;
}

void PlanViewportWidget::updateTerrainPresenceCache() {
    hasTerrainEntities_ = false;
    lastElevSamplePt_ = {
        std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::quiet_NaN()};
    if (!projectService_) {
        return;
    }
    const auto& proj = projectService_->currentProject();
    for (const auto& [uid, ent] : proj.entities) {
        Q_UNUSED(uid);
        if (std::holds_alternative<irrigation::core::ContourEntity>(ent) ||
            std::holds_alternative<irrigation::core::SpotHeightEntity>(ent)) {
            hasTerrainEntities_ = true;
            return;
        }
    }
}

void PlanViewportWidget::sampleAndEmitElevation(const irrigation::core::Point2D& worldPt) {
    if (!hasTerrainEntities_ || !projectService_ || !terrainEngine_) {
        if (lastEmittedElevationM_.has_value()) {
            lastEmittedElevationM_.reset();
            emit cursorElevationChanged(std::nullopt);
        }
        return;
    }
    if (std::isfinite(lastElevSamplePt_.x) && std::isfinite(lastElevSamplePt_.y) &&
        distance2D(lastElevSamplePt_, worldPt) < 1e-6) {
        return;
    }
    lastElevSamplePt_ = worldPt;
    const auto res = terrainEngine_->sampleElevation(projectService_->currentProject(), worldPt);
    const bool changed = (res.elevationM.has_value() != lastEmittedElevationM_.has_value()) ||
                         (res.elevationM.has_value() && lastEmittedElevationM_.has_value() &&
                          std::abs(*res.elevationM - *lastEmittedElevationM_) > 1e-6);
    if (changed) {
        lastEmittedElevationM_ = res.elevationM;
        emit cursorElevationChanged(res.elevationM);
    }
}

void PlanViewportWidget::pruneSelection() {
    if (!projectService_) {
        if (!selectedIds_.empty()) {
            selectedIds_.clear();
            emit selectionChanged(selectedIds_);
        }
        return;
    }
    const auto& project = projectService_->currentProject();
    std::vector<irrigation::core::EntityId> kept;
    kept.reserve(selectedIds_.size());
    for (const auto id : selectedIds_) {
        if (project.findEntity(id) != nullptr) {
            kept.push_back(id);
        }
    }
    if (kept.size() != selectedIds_.size()) {
        selectedIds_ = std::move(kept);
        emit selectionChanged(selectedIds_);
    }
}

void PlanViewportWidget::refreshFromProject() {
    pruneSelection();
    updateTerrainPresenceCache();
    syncScrollBarsFromView();
    emitLiveFlow();
    update();
}

bool PlanViewportWidget::submitDirectEntry(const QString& text) {
    if (!projectService_) {
        emit statusMessage(tr("No active project."));
        return false;
    }
    const auto& project = projectService_->currentProject();
    const auto parsed = irrigation::core::parseDirectEntry(
        text.trimmed().toStdString(),
        basePoint_,
        currentAngleDeg_,
        project.units,
        project.workspace.userOriginEnabled,
        project.workspace.userOrigin);

    if (!parsed.ok) {
        emit statusMessage(parsed.errorMessage.empty()
                               ? tr("Invalid direct entry.")
                               : QString::fromStdString(parsed.errorMessage));
        return false;
    }

    currentAngleDeg_ = angleDeg2D(basePoint_, parsed.worldPoint);
    cursorWorld_ = parsed.worldPoint;
    if (activeTool_ == PlanTool::Select || activeTool_ == PlanTool::Pan) {
        basePoint_ = parsed.worldPoint;
        gotoWorldCoords(parsed.worldPoint);
    } else {
        handleToolClick(parsed.worldPoint, Qt::NoModifier);
    }
    emitCursorReadout(parsed.worldPoint);
    update();
    return true;
}

irrigation::core::EntityId PlanViewportWidget::commitRectangle2Point(
    const irrigation::core::Point2D& a,
    const irrigation::core::Point2D& b) {
    if (!projectService_) {
        return irrigation::core::kInvalidEntityId;
    }
    irrigation::core::EntityId createdId = irrigation::core::kInvalidEntityId;
    const std::string layer = activeDrawingLayer();
    const auto status = projectService_->applyMutation(
        "Draw Rectangle",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            auto rect = irrigation::core::makeRectangle2Point(a, b, layer);
            createdId = proj.addEntity(std::move(rect));
            return irrigation::core::Status::success();
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        return irrigation::core::kInvalidEntityId;
    }
    basePoint_ = b;
    emit projectMutated();
    emit statusMessage(tr("Rectangle created."));
    update();
    return createdId;
}

bool PlanViewportWidget::resizeSelectedRectangle(
    double widthM,
    double heightM,
    std::optional<irrigation::core::Point2D> lowerLeft) {
    if (!projectService_ || !geometryEditor_ || selectedIds_.empty()) {
        return false;
    }
    irrigation::core::EntityId targetId = irrigation::core::kInvalidEntityId;
    const auto& proj = projectService_->currentProject();
    for (const auto id : selectedIds_) {
        if (const auto* ent = proj.findEntity(id)) {
            if (const auto* prim = std::get_if<irrigation::core::GeometricPrimitiveEntity>(ent)) {
                if (prim->kind == irrigation::core::GeometricPrimitiveKind::Rectangle) {
                    targetId = id;
                    break;
                }
            }
        }
    }
    if (targetId == irrigation::core::kInvalidEntityId) {
        emit statusMessage(tr("No rectangle selected."));
        return false;
    }

    irrigation::core::RectangleResizeParams params;
    params.lowerLeft = lowerLeft;
    params.widthM = widthM;
    params.heightM = heightM;
    const auto status = projectService_->applyMutation(
        "Resize Rectangle",
        [&](irrigation::core::Project& mutableProj) -> irrigation::core::Status {
            return geometryEditor_->resizeRectangle(mutableProj, targetId, params);
        });
    if (!status.ok()) {
        emit statusMessage(status.message.empty()
                               ? tr("Failed to resize rectangle.")
                               : QString::fromStdString(status.message));
        return false;
    }
    emit projectMutated();
    update();
    return true;
}

bool PlanViewportWidget::deleteSelectedEntities() {
    if (!projectService_ || selectedIds_.empty()) {
        return false;
    }
    const auto toDelete = selectedIds_;
    const auto status = projectService_->applyMutation(
        "Delete Entities",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            // The selection is one set: a node that feeds a tape may only go
            // together with every tape it feeds (otherwise the tape would point
            // at nothing). Checked before anything is deleted, independent of
            // the selection order.
            const std::unordered_set<irrigation::core::EntityId> deleting(toDelete.begin(), toDelete.end());
            for (const auto& [tapeId, ent] : proj.entities) {
                const auto* tape = std::get_if<irrigation::core::TapeEntity>(&ent);
                if (!tape || tape->startNodeId == irrigation::core::kInvalidEntityId ||
                    deleting.count(tapeId) != 0 || deleting.count(tape->startNodeId) == 0) {
                    continue;
                }
                return irrigation::core::Status::failure(
                    irrigation::core::ErrorCode::ValidationFailed,
                    tr("The selected node %1 feeds tape %2. Delete the tape together with "
                       "the node, or move the tape first.")
                        .arg(static_cast<qulonglong>(tape->startNodeId))
                        .arg(static_cast<qulonglong>(tapeId))
                        .toStdString());
            }
            std::vector<irrigation::core::EntityId> nonHydraulicIds;
            nonHydraulicIds.reserve(toDelete.size());
            for (const auto id : toDelete) {
                const auto* ent = proj.findEntity(id);
                if (!ent) {
                    continue;
                }
                const auto type = irrigation::core::getEntityType(*ent);
                // Tapes are not network nodes/edges: the network engine refuses
                // them, the generic delete removes them.
                if (isHydraulicEntityType(type) && type != irrigation::core::EntityType::Tape &&
                    networkEngine_) {
                    const auto st = networkEngine_->deleteHydraulicEntity(proj, id);
                    if (!st.ok()) {
                        return st;
                    }
                } else {
                    nonHydraulicIds.push_back(id);
                }
            }
            if (!nonHydraulicIds.empty() && geometryEditor_) {
                return geometryEditor_->deleteEntities(proj, nonHydraulicIds);
            }
            return irrigation::core::Status::success();
        });
    if (!status.ok()) {
        setLayoutError(status.error,
                       status.message.empty()
                           ? tr("Failed to delete entities.")
                           : QString::fromStdString(status.message));
        return false;
    }
    clearLayoutError();
    selectedIds_.clear();
    emit selectionChanged(selectedIds_);
    emitLiveFlow();
    emit projectMutated();
    update();
    return true;
}

bool PlanViewportWidget::selectAllVisible() {
    if (!projectService_ || !selectionEngine_) {
        return false;
    }
    const auto ids = selectionEngine_->selectAll(
        projectService_->currentProject(), selectionFilter_, true);
    selectEntities(ids);
    return true;
}

bool PlanViewportWidget::invertCurrentSelection() {
    if (!projectService_ || !selectionEngine_) {
        return false;
    }
    const auto ids = selectionEngine_->invertSelection(
        projectService_->currentProject(), selectedIds_, selectionFilter_, true);
    selectEntities(ids);
    return true;
}

void PlanViewportWidget::clearSelection() {
    if (!selectedIds_.empty()) {
        selectedIds_.clear();
        emit selectionChanged(selectedIds_);
        update();
    }
}

bool PlanViewportWidget::bringSelectedToFront() {
    if (!projectService_ || !geometryEditor_ || selectedIds_.empty()) {
        return false;
    }
    const auto ids = selectedIds_;
    const auto st = projectService_->applyMutation(
        "Bring to Front",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->bringToFront(proj, ids);
        });
    if (!st.ok()) {
        emit statusMessage(QString::fromStdString(st.message));
        return false;
    }
    emit projectMutated();
    update();
    return true;
}

bool PlanViewportWidget::sendSelectedToBack() {
    if (!projectService_ || !geometryEditor_ || selectedIds_.empty()) {
        return false;
    }
    const auto ids = selectedIds_;
    const auto st = projectService_->applyMutation(
        "Send to Back",
        [&](irrigation::core::Project& proj) {
            return geometryEditor_->sendToBack(proj, ids);
        });
    if (!st.ok()) {
        emit statusMessage(QString::fromStdString(st.message));
        return false;
    }
    emit projectMutated();
    update();
    return true;
}

void PlanViewportWidget::commitGeometricEntity(
    irrigation::core::GeometricPrimitiveEntity entity,
    const QString& label) {
    if (!projectService_) {
        return;
    }
    if (entity.kind == irrigation::core::GeometricPrimitiveKind::Dimension &&
        std::isfinite(dimensionStyle_.textHeight) && dimensionStyle_.textHeight > 0.0) {
        // Draw > Dimension > Settings: text height of new dimensions.
        entity.textHeightM = dimensionStyle_.textHeight;
    }
    irrigation::core::EntityId createdId = irrigation::core::kInvalidEntityId;
    const auto status = projectService_->applyMutation(
        label.toStdString(),
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            createdId = proj.addEntity(std::move(entity));
            return irrigation::core::Status::success();
        });
    if (!status.ok()) {
        emit statusMessage(status.message.empty()
                               ? tr("Operation failed.")
                               : QString::fromStdString(status.message));
        return;
    }
    Q_UNUSED(createdId);
    emit projectMutated();
    update();
}

void PlanViewportWidget::commitPolyline(bool closed) {
    if (draftPoints_.size() < 2) {
        draftPoints_.clear();
        update();
        return;
    }
    auto poly = irrigation::core::makePolyline(draftPoints_, closed, activeDrawingLayer());
    basePoint_ = draftPoints_.back();
    draftPoints_.clear();
    commitGeometricEntity(std::move(poly), tr("Draw Polyline"));
}

void PlanViewportWidget::commitDoubleLineDraft(bool closed) {
    if (draftPoints_.size() < 2 || !projectService_) {
        draftPoints_.clear();
        update();
        return;
    }
    const std::string layer = activeDrawingLayer();
    const auto pts = draftPoints_;
    basePoint_ = pts.back();
    draftPoints_.clear();
    const auto status = projectService_->applyMutation(
        "Draw Double Line",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
                auto seg = irrigation::core::makeDoubleLine(
                    pts[i], pts[i + 1], doubleLineLeftOffsetM_, doubleLineRightOffsetM_,
                    doubleLineSolidFill_, layer);
                proj.addEntity(std::move(seg));
            }
            if (closed && pts.size() >= 3) {
                auto closing = irrigation::core::makeDoubleLine(
                    pts.back(), pts.front(), doubleLineLeftOffsetM_, doubleLineRightOffsetM_,
                    doubleLineSolidFill_, layer);
                proj.addEntity(std::move(closing));
            }
            return irrigation::core::Status::success();
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        return;
    }
    emit projectMutated();
    emit statusMessage(tr("Double line created."));
    update();
}

void PlanViewportWidget::commitContinuousLineDraft(bool closed) {
    if (draftPoints_.size() < 2 || !projectService_) {
        draftPoints_.clear();
        update();
        return;
    }
    const std::string layer = activeDrawingLayer();
    const auto pts = draftPoints_;
    basePoint_ = pts.back();
    draftPoints_.clear();
    const auto status = projectService_->applyMutation(
        "Draw Continuous Line",
        [&](irrigation::core::Project& proj) -> irrigation::core::Status {
            for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
                proj.addEntity(irrigation::core::makeSingleLine(pts[i], pts[i + 1], layer));
            }
            if (closed && pts.size() >= 3) {
                proj.addEntity(irrigation::core::makeSingleLine(pts.back(), pts.front(), layer));
            }
            return irrigation::core::Status::success();
        });
    if (!status.ok()) {
        emit statusMessage(QString::fromStdString(status.message));
        return;
    }
    emit projectMutated();
    emit statusMessage(tr("Continuous line created."));
    update();
}

void PlanViewportWidget::commitPolygonIrregularDraft() {
    if (draftPoints_.size() < 3) {
        emit statusMessage(tr("Polygon requires at least 3 vertices."));
        draftPoints_.clear();
        update();
        return;
    }
    auto poly = irrigation::core::makePolyline(draftPoints_, true, activeDrawingLayer());
    poly.kind = irrigation::core::GeometricPrimitiveKind::Polygon;
    poly.closed = true;
    basePoint_ = draftPoints_.back();
    draftPoints_.clear();
    commitGeometricEntity(std::move(poly), tr("Draw Polygon"));
}

void PlanViewportWidget::commitBezierContinuousDraft(bool closed) {
    if (draftPoints_.size() < 2) {
        draftPoints_.clear();
        update();
        return;
    }
    auto pts = draftPoints_;
    if (closed && pts.size() >= 3) {
        pts.push_back(pts.front());
    }
    auto curve = irrigation::core::makeCurve(
        pts, irrigation::core::GeometricPrimitiveKind::BezierCurve, activeDrawingLayer());
    curve.closed = closed && draftPoints_.size() >= 3;
    basePoint_ = draftPoints_.back();
    draftPoints_.clear();
    commitGeometricEntity(std::move(curve), tr("Draw Bezier Curve"));
}

void PlanViewportWidget::commitSplineDraft(bool closed) {
    if (draftPoints_.size() < 2) {
        draftPoints_.clear();
        update();
        return;
    }
    auto pts = draftPoints_;
    if (closed && pts.size() >= 3) {
        pts.push_back(pts.front());
    }
    auto curve = irrigation::core::makeCurve(
        pts, irrigation::core::GeometricPrimitiveKind::SplineCurve, activeDrawingLayer());
    curve.closed = closed && draftPoints_.size() >= 3;
    basePoint_ = draftPoints_.back();
    draftPoints_.clear();
    commitGeometricEntity(std::move(curve), tr("Draw Spline"));
}

void PlanViewportWidget::commitHatchOrFillBoundaryDraft(bool isFill) {
    if (draftPoints_.size() < 3) {
        emit statusMessage(isFill ? tr("Fill boundary requires at least 3 vertices.")
                                  : tr("Hatch boundary requires at least 3 vertices."));
        draftPoints_.clear();
        update();
        return;
    }
    auto ent = irrigation::core::makeHatchOrFill(
        draftPoints_, isFill, isFill ? std::string() : hatchPattern_.toStdString(),
        activeDrawingLayer());
    if (!isFill) {
        ent.radiusA = hatchScale_;
        ent.rotationDeg = hatchAngleDeg_;
    }
    ent.closed = isFill ? true : hatchShowBoundary_;
    basePoint_ = draftPoints_.back();
    draftPoints_.clear();
    commitGeometricEntity(std::move(ent), isFill ? tr("Draw Fill") : tr("Draw Hatch"));
}

void PlanViewportWidget::commitHatchOrFillSeed(
    const irrigation::core::Point2D& seedPt,
    bool isFill) {
    if (!projectService_) {
        return;
    }
    const auto& proj = projectService_->currentProject();

    // METHODS_AND_ALGORITHMS.md §12 #1: Seed Hatch/Fill aborts when >= 100
    // visible objects intersect the current screen viewport.
    const auto viewBounds = currentViewBounds();
    int visibleOnScreenCount = 0;
    for (const auto& [uid, ent] : proj.entities) {
        Q_UNUSED(uid);
        if (!isEntityLayerVisible(ent)) {
            continue;
        }
        if (viewBounds.valid) {
            const auto eb = entityWorldBounds(proj, ent);
            if (!eb.valid || eb.max.x < viewBounds.min.x || eb.min.x > viewBounds.max.x ||
                eb.max.y < viewBounds.min.y || eb.min.y > viewBounds.max.y) {
                continue;
            }
        }
        ++visibleOnScreenCount;
    }
    if (visibleOnScreenCount >= 100) {
        emit statusMessage(
            tr("Too many objects on screen (%1 >= 100) for Seed Hatch/Fill. Zoom in and try again.")
                .arg(visibleOnScreenCount));
        return;
    }

    double bestArea = std::numeric_limits<double>::infinity();
    std::vector<irrigation::core::Point2D> bestBoundary;

    for (const auto& [uid, ent] : proj.entities) {
        Q_UNUSED(uid);
        if (!isEntityLayerVisible(ent)) {
            continue;
        }
        const auto* prim = std::get_if<irrigation::core::GeometricPrimitiveEntity>(&ent);
        if (!prim) {
            continue;
        }
        std::vector<irrigation::core::Point2D> candidate;
        if (prim->kind == irrigation::core::GeometricPrimitiveKind::Rectangle &&
            prim->points.size() == 2) {
            const auto& a = prim->points[0];
            const auto& b = prim->points[1];
            candidate = {{a.x, a.y}, {b.x, a.y}, {b.x, b.y}, {a.x, b.y}};
        } else if ((prim->kind == irrigation::core::GeometricPrimitiveKind::Polygon ||
                    (prim->kind == irrigation::core::GeometricPrimitiveKind::Polyline && prim->closed)) &&
                   prim->points.size() >= 3) {
            candidate = prim->points;
        } else if (prim->kind == irrigation::core::GeometricPrimitiveKind::Circle &&
                   !prim->points.empty() && prim->radiusA > 1e-6) {
            const double d = distance2D(seedPt, prim->points[0]);
            if (d <= prim->radiusA) {
                const double area = kPi * prim->radiusA * prim->radiusA;
                if (area < bestArea) {
                    bestArea = area;
                    bestBoundary.clear();
                    constexpr int kSegs = 36;
                    bestBoundary.reserve(kSegs);
                    for (int i = 0; i < kSegs; ++i) {
                        const double a = (2.0 * kPi * i) / kSegs;
                        bestBoundary.push_back({
                            prim->points[0].x + prim->radiusA * std::cos(a),
                            prim->points[0].y + prim->radiusA * std::sin(a)});
                    }
                }
            }
            continue;
        } else {
            continue;
        }

        if (pointInPolygon2D(seedPt, candidate)) {
            const double area = polygonAbsArea2D(candidate);
            if (area > 1e-9 && area < bestArea) {
                bestArea = area;
                bestBoundary = std::move(candidate);
            }
        }
    }

    if (bestBoundary.size() < 3) {
        emit statusMessage(tr("No enclosing closed boundary found at seed point."));
        return;
    }

    auto ent = irrigation::core::makeHatchOrFill(
        bestBoundary, isFill, isFill ? std::string() : hatchPattern_.toStdString(),
        activeDrawingLayer());
    if (!isFill) {
        ent.radiusA = hatchScale_;
        ent.rotationDeg = hatchAngleDeg_;
    }
    basePoint_ = seedPt;
    commitGeometricEntity(std::move(ent), isFill ? tr("Seed Fill") : tr("Seed Hatch"));
}

void PlanViewportWidget::applySelectionResult(
    const std::vector<irrigation::core::EntityId>& ids,
    Qt::KeyboardModifiers mods) {
    if (mods.testFlag(Qt::ControlModifier)) {
        std::vector<irrigation::core::EntityId> remaining;
        remaining.reserve(selectedIds_.size());
        for (const auto existing : selectedIds_) {
            if (std::find(ids.begin(), ids.end(), existing) == ids.end()) {
                remaining.push_back(existing);
            }
        }
        selectEntities(remaining);
    } else if (mods.testFlag(Qt::ShiftModifier)) {
        auto merged = selectedIds_;
        merged.insert(merged.end(), ids.begin(), ids.end());
        selectEntities(merged);
    } else {
        selectEntities(ids);
    }
}

void PlanViewportWidget::commitSelectLassoDraft() {
    if (draftPoints_.size() < 3 || !selectionEngine_ || !projectService_) {
        draftPoints_.clear();
        update();
        return;
    }
    const auto poly = draftPoints_;
    draftPoints_.clear();
    const auto ids = selectionEngine_->selectLasso(
        projectService_->currentProject(), poly, selectionFilter_, true);
    applySelectionResult(ids, QGuiApplication::keyboardModifiers());
    emit statusMessage(tr("Lasso selected %1 entity(ies).")
                           .arg(static_cast<qulonglong>(ids.size())));
    update();
}

void PlanViewportWidget::commitDimensionLeaderDraft() {
    if (draftPoints_.size() < 2) {
        draftPoints_.clear();
        update();
        return;
    }
    const QString leaderText = leaderDatumStyle_.leaderText.isEmpty()
                                   ? pendingText_
                                   : leaderDatumStyle_.leaderText;
    auto dim = irrigation::core::makeDimensionEntity(
        draftPoints_, "leader", leaderText.toStdString(), leaderDatumStyle_.offset,
        dimensionLayer(activeDrawingLayer()));
    basePoint_ = draftPoints_.back();
    draftPoints_.clear();
    commitGeometricEntity(std::move(dim), tr("Draw Leader"));
}

void PlanViewportWidget::commitDimensionDatumDraft() {
    if (draftPoints_.empty()) {
        update();
        return;
    }
    auto pts = draftPoints_;
    const auto tip = pts.front();
    QString label;
    switch (leaderDatumStyle_.datumMode) {
        case LeaderDatumStyle::DatumMode::X:
            label = QStringLiteral("X %1").arg(formatDimensionLength(tip.x));
            break;
        case LeaderDatumStyle::DatumMode::Y:
            label = QStringLiteral("Y %1").arg(formatDimensionLength(tip.y));
            break;
        case LeaderDatumStyle::DatumMode::XY:
            label = QStringLiteral("(%1%2 %3)")
                        .arg(formatDimensionLength(tip.x), QString(listSeparator()),
                             formatDimensionLength(tip.y));
            break;
    }
    if (pts.size() >= 2) {
        const auto& prev = pts[pts.size() - 2];
        const auto& last = pts.back();
        const double dx = (last.x >= prev.x) ? 0.5 : -0.5;
        pts.push_back(irrigation::core::Point2D{last.x + dx, last.y});
    }
    basePoint_ = pts.back();
    draftPoints_.clear();
    auto ent = irrigation::core::makeDimensionEntity(
        std::move(pts), "datum", label.toStdString(), leaderDatumStyle_.offset,
        dimensionLayer(activeDrawingLayer()));
    commitGeometricEntity(std::move(ent), tr("Place Datum"));
}

void PlanViewportWidget::commitActiveDraft(bool closed) {
    switch (activeTool_) {
        case PlanTool::Polyline:
            commitPolyline(closed);
            break;
        case PlanTool::DoubleLine:
            commitDoubleLineDraft(closed);
            break;
        case PlanTool::ContinuousLine:
            commitContinuousLineDraft(closed);
            break;
        case PlanTool::PolygonIrregular:
            commitPolygonIrregularDraft();
            break;
        case PlanTool::BezierContinuous:
            commitBezierContinuousDraft(closed);
            break;
        case PlanTool::Spline:
            commitSplineDraft(closed);
            break;
        case PlanTool::HatchBoundary:
            commitHatchOrFillBoundaryDraft(false);
            break;
        case PlanTool::FillBoundary:
            commitHatchOrFillBoundaryDraft(true);
            break;
        case PlanTool::SelectLasso:
            commitSelectLassoDraft();
            break;
        case PlanTool::DimensionLeader:
            commitDimensionLeaderDraft();
            break;
        case PlanTool::DimensionDatum:
            commitDimensionDatumDraft();
            break;
        case PlanTool::PlaceTape:
            commitTapeDraft();
            break;
        case PlanTool::DrawContour:
            commitContourDraft();
            break;
        case PlanTool::DrawIrrigationArea:
            commitIrrigationAreaDraft();
            break;
        case PlanTool::ShowFlowLasso:
            commitShowFlowLassoDraft();
            break;
        default:
            draftPoints_.clear();
            update();
            break;
    }
}

void PlanViewportWidget::restartActiveDraft() {
    if (draftPoints_.size() >= 2 && isMultiPointChainCommitOnEsc(activeTool_)) {
        commitActiveDraft(false);
    } else if (activeTool_ == PlanTool::PlaceTape && draftPoints_.size() >= 2) {
        commitTapeDraft();
    } else {
        draftPoints_.clear();
    }
    emit statusMessage(tr("Restarted chain."));
    update();
}

void PlanViewportWidget::undoLastDraftVertex() {
    if (!draftPoints_.empty()) {
        draftPoints_.pop_back();
        if (!draftPoints_.empty()) {
            basePoint_ = draftPoints_.back();
        }
        emit statusMessage(tr("Undid last vertex (%1 remaining).")
                               .arg(static_cast<qulonglong>(draftPoints_.size())));
        update();
    }
}

void PlanViewportWidget::commitTapeDraft() {
    if (draftPoints_.size() < 2) {
        emit statusMessage(tr("Tape requires at least 2 vertices."));
        draftPoints_.clear();
        update();
        return;
    }
    auto tape = tapePrototype_;
    tape.vertices = draftPoints_;
    if (tape.startNodeId == irrigation::core::kInvalidEntityId && projectService_) {
        const double tolM = std::max(0.05, effectiveSnapToleranceM());
        const auto& startPt = tape.vertices.front();
        const auto& proj = projectService_->currentProject();
        for (const auto& [eid, ent] : proj.entities) {
            if (const auto* j = std::get_if<irrigation::core::HydraulicJunctionEntity>(&ent)) {
                if (distance2D(j->position, startPt) <= tolM) {
                    tape.startNodeId = eid;
                    tape.vertices.front() = j->position;
                    break;
                }
            }
        }
    }
    basePoint_ = draftPoints_.back();
    draftPoints_.clear();
    const auto id = placeTape(tape);
    if (id != irrigation::core::kInvalidEntityId) {
        emit statusMessage(tr("Tape placed (%1 vertices).").arg(tape.vertices.size()));
    } else if (!lastLayoutError_.isEmpty()) {
        emit statusMessage(lastLayoutError_);
    }
}

void PlanViewportWidget::commitContourDraft() {
    if (draftPoints_.size() < 2) {
        emit statusMessage(tr("Contour requires at least 2 vertices."));
        draftPoints_.clear();
        update();
        return;
    }
    auto contour = contourPrototype_;
    contour.vertices = draftPoints_;
    if (contour.base.layer.empty()) {
        contour.base.layer = irrigation::core::defaultLayerForEntityType(
            irrigation::core::EntityType::Contour);
    }
    draftPoints_.clear();
    const auto id = addContour(contour, contourSimplificationToleranceM_);
    if (id != irrigation::core::kInvalidEntityId) {
        emit statusMessage(tr("Contour created."));
    }
}

void PlanViewportWidget::commitIrrigationAreaDraft() {
    if (draftPoints_.size() < 3) {
        emit statusMessage(tr("Irrigation area requires at least 3 vertices."));
        draftPoints_.clear();
        update();
        return;
    }
    auto area = irrigationAreaPrototype_;
    area.vertices = draftPoints_;
    if (area.base.layer.empty()) {
        area.base.layer = irrigation::core::defaultLayerForEntityType(
            irrigation::core::EntityType::IrrigationArea);
    }
    draftPoints_.clear();
    const auto id = addIrrigationArea(area, area.setArcOrientationUsingArea);
    if (id != irrigation::core::kInvalidEntityId) {
        emit statusMessage(tr("Irrigation area created."));
    }
}

void PlanViewportWidget::commitShowFlowLassoDraft() {
    if (draftPoints_.size() < 3) {
        emit statusMessage(tr("Show Flow lasso requires at least 3 vertices."));
        draftPoints_.clear();
        update();
        return;
    }
    const auto lasso = draftPoints_;
    draftPoints_.clear();
    const auto summary = evaluateShowFlowLasso(lasso);
    emit showFlowComputed(summary);
    emit statusMessage(tr("Show Flow computed (%1 outlet(s)).").arg(summary.outletCount));
    update();
}

void PlanViewportWidget::handleToolClick(const irrigation::core::Point2D& worldPt,
                                         Qt::KeyboardModifiers mods) {
    if (!projectService_) {
        return;
    }
    const std::string layer = activeDrawingLayer();
    if (!draftPoints_.empty()) {
        currentAngleDeg_ = angleDeg2D(draftPoints_.back(), worldPt);
    }

    switch (activeTool_) {
        case PlanTool::Point: {
            auto ent = irrigation::core::makePointEntity(worldPt, layer);
            basePoint_ = worldPt;
            commitGeometricEntity(std::move(ent), tr("Draw Point"));
            break;
        }
        case PlanTool::SingleLine: {
            if (draftPoints_.empty()) {
                draftPoints_.push_back(worldPt);
                basePoint_ = worldPt;
                emit statusMessage(tr("Click end point or enter distance / polar coords."));
            } else if (distance2D(draftPoints_[0], worldPt) < 1e-9) {
                emit statusMessage(tr("End point equals start point; click a different end point."));
            } else {
                auto ent = irrigation::core::makeSingleLine(draftPoints_[0], worldPt, layer);
                basePoint_ = worldPt;
                draftPoints_.clear();
                commitGeometricEntity(std::move(ent), tr("Draw Line"));
            }
            break;
        }
        case PlanTool::Polyline: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(tr("Click next vertex; Enter or right-click to finish."));
            break;
        }
        case PlanTool::Rectangle2Point: {
            if (draftPoints_.empty()) {
                draftPoints_.push_back(worldPt);
                basePoint_ = worldPt;
                emit statusMessage(tr("Click opposite corner of rectangle."));
            } else {
                const auto a = draftPoints_[0];
                draftPoints_.clear();
                (void)commitRectangle2Point(a, worldPt);
            }
            break;
        }
        case PlanTool::Circle: {
            if (draftPoints_.empty()) {
                draftPoints_.push_back(worldPt);
                basePoint_ = worldPt;
                emit statusMessage(tr("Click perimeter point to set radius."));
            } else {
                const double r = distance2D(draftPoints_[0], worldPt);
                const auto center = draftPoints_[0];
                draftPoints_.clear();
                if (r > 1e-6) {
                    auto ent = irrigation::core::makeCircleCenterRadius(center, r, layer);
                    basePoint_ = center;
                    commitGeometricEntity(std::move(ent), tr("Draw Circle"));
                }
            }
            break;
        }
        case PlanTool::Arc: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            if (draftPoints_.size() == 1) {
                emit statusMessage(tr("Click midpoint along arc."));
            } else if (draftPoints_.size() == 2) {
                emit statusMessage(tr("Click end point of arc."));
            } else {
                auto ent = irrigation::core::makeArcStartMidEnd(
                    draftPoints_[0], draftPoints_[1], draftPoints_[2], layer);
                draftPoints_.clear();
                commitGeometricEntity(std::move(ent), tr("Draw Arc"));
            }
            break;
        }
        case PlanTool::Text: {
            auto ent = irrigation::core::makeTextEntity(
                worldPt, pendingText_.toStdString(), pendingTextHeightM_, 0.0, layer);
            basePoint_ = worldPt;
            commitGeometricEntity(std::move(ent), tr("Draw Text"));
            break;
        }
        case PlanTool::ZoomWindow: {
            if (draftPoints_.empty()) {
                draftPoints_.push_back(worldPt);
                emit statusMessage(tr("Click opposite corner for Zoom Window."));
            } else {
                irrigation::core::BoundingBox2D box;
                box.expand(draftPoints_[0]);
                box.expand(worldPt);
                draftPoints_.clear();
                if (box.width() > 1e-4 && box.height() > 1e-4) {
                    zoomToBounds(box, 0.0);
                }
                setActiveTool(PlanTool::Select);
            }
            break;
        }
        case PlanTool::PlaceWaterSupply: {
            auto ws = wsPrototype_;
            ws.position = worldPt;
            (void)placeWaterSupply(ws);
            break;
        }
        case PlanTool::PlacePipe: {
            if (draftPoints_.empty()) {
                draftPoints_.push_back(worldPt);
                basePoint_ = worldPt;
                emit statusMessage(tr("Click pipe end point or enter distance / polar coords."));
            } else {
                const auto a = draftPoints_[0];
                draftPoints_.clear();
                (void)placePipeSegment(a, worldPt, pipePrototype_);
            }
            break;
        }
        case PlanTool::PlaceTape: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(
                tr("Click next tape vertex; Enter or right-click to finish, Esc to cancel."));
            break;
        }
        case PlanTool::PlaceControlValve: {
            auto cv = cvPrototype_;
            cv.position = worldPt;
            (void)placeControlValve(cv);
            break;
        }
        case PlanTool::PlaceOutlet: {
            auto out = outletPrototype_;
            out.position = worldPt;
            (void)placeOutlet(out);
            break;
        }
        case PlanTool::PlacePump: {
            if (!networkEngine_) break;
            irrigation::core::PumpEntity pump = pumpPrototype_;
            pump.position = worldPt;
            irrigation::core::PlacementOptions opts;
            opts.snapBehavior = defaultSnapBehavior_;
            opts.autoCreateWettedRadius = showWettedRadii_;
            const auto status = projectService_->applyMutation(
                "Place Pump",
                [&](irrigation::core::Project& proj) -> irrigation::core::Status {
                    const auto res = networkEngine_->placePump(proj, pump, opts);
                    return res.ok()
                               ? irrigation::core::Status::success(res.diagnostics)
                               : irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
                });
            if (!status.ok()) {
                setLayoutError(status.error, QString::fromStdString(status.message));
            } else {
                clearLayoutError();
                basePoint_ = worldPt;
                emitLiveFlow();
                emit projectMutated();
            }
            break;
        }
        case PlanTool::PlaceMiscHydraulic: {
            if (!networkEngine_) break;
            irrigation::core::MiscHydraulicEntity mh = miscHydraulicPrototype_;
            mh.position = worldPt;
            irrigation::core::PlacementOptions opts;
            opts.snapBehavior = defaultSnapBehavior_;
            opts.autoCreateWettedRadius = showWettedRadii_;
            const auto status = projectService_->applyMutation(
                "Place Misc Hydraulic",
                [&](irrigation::core::Project& proj) -> irrigation::core::Status {
                    const auto res = networkEngine_->placeMiscHydraulic(proj, mh, opts);
                    return res.ok()
                               ? irrigation::core::Status::success(res.diagnostics)
                               : irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
                });
            if (!status.ok()) {
                setLayoutError(status.error, QString::fromStdString(status.message));
            } else {
                clearLayoutError();
                basePoint_ = worldPt;
                emitLiveFlow();
                emit projectMutated();
            }
            break;
        }
        case PlanTool::PlaceHydraulicJunction: {
            if (!networkEngine_) break;
            irrigation::core::HydraulicJunctionEntity hj;
            hj.position = worldPt;
            hj.permanent = true;
            irrigation::core::PlacementOptions opts;
            opts.snapBehavior = defaultSnapBehavior_;
            opts.autoCreateWettedRadius = showWettedRadii_;
            const auto status = projectService_->applyMutation(
                "Place Hydraulic Junction",
                [&](irrigation::core::Project& proj) -> irrigation::core::Status {
                    const auto res = networkEngine_->placeHydraulicJunction(proj, hj, opts);
                    return res.ok()
                               ? irrigation::core::Status::success(res.diagnostics)
                               : irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
                });
            if (!status.ok()) {
                setLayoutError(status.error, QString::fromStdString(status.message));
            } else {
                clearLayoutError();
                basePoint_ = worldPt;
                emitLiveFlow();
                emit projectMutated();
            }
            break;
        }
        case PlanTool::PlaceSprayline: {
            if (!networkEngine_) break;
            if (draftPoints_.empty()) {
                draftPoints_.push_back(worldPt);
                basePoint_ = worldPt;
                emit statusMessage(tr("Click sprayline end point."));
            } else {
                auto params = spraylineTemplate_;
                params.start = draftPoints_[0];
                params.end = worldPt;
                params.placement.snapBehavior = defaultSnapBehavior_;
                params.placement.autoCreateWettedRadius = showWettedRadii_;
                draftPoints_.clear();
                QString warnMsg;
                const auto status = projectService_->applyMutation(
                    "Place Sprayline",
                    [&](irrigation::core::Project& proj) -> irrigation::core::Status {
                        const auto res = networkEngine_->placeSprayline(proj, params);
                        if (!res.ok()) {
                            return irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
                        }
                        if (res.value.has_value() && res.value->spacingExceeds120PctRadiusWarning) {
                            warnMsg = res.value->warningMessage.empty()
                                          ? tr("Sprayline outlet spacing exceeds 120% of wetted radius.")
                                          : QString::fromStdString(res.value->warningMessage);
                        }
                        return irrigation::core::Status::success(res.diagnostics);
                    });
                if (!status.ok()) {
                    setLayoutError(status.error, QString::fromStdString(status.message));
                } else {
                    clearLayoutError();
                    basePoint_ = worldPt;
                    if (!warnMsg.isEmpty()) {
                        emit statusMessage(warnMsg);
                    }
                    emitLiveFlow();
                    emit projectMutated();
                }
            }
            break;
        }
        case PlanTool::PlaceWire: {
            if (!networkEngine_) break;
            if (draftPoints_.empty()) {
                draftPoints_.push_back(worldPt);
                basePoint_ = worldPt;
                emit statusMessage(tr("Click wire end point."));
            } else {
                const auto a = draftPoints_[0];
                draftPoints_.clear();
                irrigation::core::PlacementOptions opts;
                opts.snapBehavior = defaultSnapBehavior_;
                const auto status = projectService_->applyMutation(
                    "Place Wire",
                    [&](irrigation::core::Project& proj) -> irrigation::core::Status {
                        const auto res = networkEngine_->placeWireSegment(
                            proj, a, worldPt, pendingWireCatalogId_, opts);
                        return res.ok()
                                   ? irrigation::core::Status::success(res.diagnostics)
                                   : irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
                    });
                if (!status.ok()) {
                    setLayoutError(status.error, QString::fromStdString(status.message));
                } else {
                    clearLayoutError();
                    basePoint_ = worldPt;
                    emit projectMutated();
                }
            }
            break;
        }
        case PlanTool::PlaceController:
        case PlanTool::PlaceLight:
        case PlanTool::PlaceMiscElectrical:
        case PlanTool::PlaceElectricalJunction: {
            if (!networkEngine_) break;
            irrigation::core::EntityVariant node;
            if (activeTool_ == PlanTool::PlaceController) {
                irrigation::core::ControllerEntity c = controllerPrototype_;
                c.position = worldPt;
                node = c;
            } else if (activeTool_ == PlanTool::PlaceLight) {
                irrigation::core::LightEntity l = lightPrototype_;
                l.position = worldPt;
                node = l;
            } else if (activeTool_ == PlanTool::PlaceMiscElectrical) {
                irrigation::core::MiscElectricalEntity m = miscElectricalPrototype_;
                m.position = worldPt;
                node = m;
            } else {
                irrigation::core::ElectricalJunctionEntity ej = electricalJunctionPrototype_;
                ej.position = worldPt;
                node = ej;
            }
            irrigation::core::PlacementOptions opts;
            opts.snapBehavior = defaultSnapBehavior_;
            const auto status = projectService_->applyMutation(
                "Place Electrical Node",
                [&](irrigation::core::Project& proj) -> irrigation::core::Status {
                    const auto res = networkEngine_->placeElectricalNode(proj, node, opts);
                    return res.ok()
                               ? irrigation::core::Status::success(res.diagnostics)
                               : irrigation::core::Status::failure(res.error, res.message, res.diagnostics);
                });
            if (!status.ok()) {
                setLayoutError(status.error, QString::fromStdString(status.message));
            } else {
                clearLayoutError();
                basePoint_ = worldPt;
                emit projectMutated();
            }
            break;
        }
        case PlanTool::DrawContour: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(tr("Click next contour vertex; Enter or right-click to finish."));
            break;
        }
        case PlanTool::DrawSpotHeight: {
            auto spot = spotHeightPrototype_;
            spot.position = worldPt;
            if (spot.base.layer.empty()) {
                spot.base.layer = irrigation::core::defaultLayerForEntityType(
                    irrigation::core::EntityType::SpotHeight);
            }
            const auto id = addSpotHeight(spot);
            if (id != irrigation::core::kInvalidEntityId) {
                emit statusMessage(tr("Spot height placed."));
            }
            break;
        }
        case PlanTool::DrawIrrigationArea: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(tr("Click next area vertex (3+); Enter or right-click to finish."));
            break;
        }
        case PlanTool::ShowFlowLasso: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(tr("Click next lasso vertex (3+); Enter or right-click to compute."));
            break;
        }
        case PlanTool::SelectWindow:
        case PlanTool::SelectCrossing: {
            if (draftPoints_.empty()) {
                draftPoints_.push_back(worldPt);
                emit statusMessage(activeTool_ == PlanTool::SelectWindow
                                       ? tr("Click opposite corner for Window Selection.")
                                       : tr("Click opposite corner for Crossing Selection."));
            } else {
                irrigation::core::BoundingBox2D box;
                box.expand(draftPoints_[0]);
                box.expand(worldPt);
                draftPoints_.clear();
                if (selectionEngine_) {
                    const auto ids = (activeTool_ == PlanTool::SelectWindow)
                                         ? selectionEngine_->selectWindow(
                                               projectService_->currentProject(), box, selectionFilter_, true)
                                         : selectionEngine_->selectCrossing(
                                               projectService_->currentProject(), box, selectionFilter_, true);
                    applySelectionResult(ids, mods);
                    emit statusMessage(tr("Selected %1 entity(ies).")
                                           .arg(static_cast<qulonglong>(ids.size())));
                }
            }
            break;
        }
        case PlanTool::SelectLasso: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(tr("Click next lasso vertex (3+); right-click Close/Done or Enter."));
            break;
        }
        case PlanTool::DoubleLine: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(tr("Click next double-line vertex; right-click Done/Close/Restart or Enter."));
            break;
        }
        case PlanTool::ContinuousLine: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(tr("Click next line vertex; right-click Done/Close/Restart, double-click, or Enter."));
            break;
        }
        case PlanTool::Rectangle3Point: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            if (draftPoints_.size() == 1) {
                emit statusMessage(tr("Click base end point for 3-point rectangle."));
            } else if (draftPoints_.size() == 2) {
                emit statusMessage(tr("Click third point to set perpendicular height."));
            } else {
                auto ent = irrigation::core::makeRectangle3Point(
                    draftPoints_[0], draftPoints_[1], draftPoints_[2], layer);
                draftPoints_.clear();
                commitGeometricEntity(std::move(ent), tr("Draw 3-Point Rectangle"));
            }
            break;
        }
        case PlanTool::PolygonCenter: {
            if (draftPoints_.empty()) {
                draftPoints_.push_back(worldPt);
                basePoint_ = worldPt;
                emit statusMessage(tr("Click radius/orientation point for polygon."));
            } else {
                const auto center = draftPoints_[0];
                double r = distance2D(center, worldPt);
                const double rot = angleDeg2D(center, worldPt);
                draftPoints_.clear();
                if (r > 1e-6) {
                    if (polygonCircumscribe_) {
                        const double c = std::cos(kPi / static_cast<double>(std::max(3, polygonSides_)));
                        if (std::abs(c) > 1e-6) {
                            r /= c;
                        }
                    }
                    auto ent = irrigation::core::makeRegularPolygon(
                        center, r, polygonSides_, rot, layer);
                    basePoint_ = center;
                    commitGeometricEntity(std::move(ent), tr("Draw Polygon"));
                }
            }
            break;
        }
        case PlanTool::PolygonSide: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            if (draftPoints_.size() == 1) {
                emit statusMessage(tr("Click second endpoint of polygon side."));
            } else if (draftPoints_.size() == 2) {
                emit statusMessage(tr("Click side of edge to place polygon."));
            } else {
                irrigation::core::Point2D center;
                double radius = 0.0;
                double rotDeg = 0.0;
                const auto p0 = draftPoints_[0];
                const auto p1 = draftPoints_[1];
                const auto p2 = draftPoints_[2];
                draftPoints_.clear();
                if (computePolygonFromSide(p0, p1, p2, polygonSides_, center, radius, rotDeg)) {
                    auto ent = irrigation::core::makeRegularPolygon(
                        center, radius, polygonSides_, rotDeg, layer);
                    basePoint_ = center;
                    commitGeometricEntity(std::move(ent), tr("Draw Side Polygon"));
                }
            }
            break;
        }
        case PlanTool::PolygonIrregular: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(tr("Click next polygon vertex (3+); right-click Done/Close or Enter."));
            break;
        }
        case PlanTool::Circle3Point: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            if (draftPoints_.size() == 1) {
                emit statusMessage(tr("Click second perimeter point."));
            } else if (draftPoints_.size() == 2) {
                emit statusMessage(tr("Click third perimeter point."));
            } else {
                auto ent = irrigation::core::makeCircle3Point(
                    draftPoints_[0], draftPoints_[1], draftPoints_[2], layer);
                draftPoints_.clear();
                commitGeometricEntity(std::move(ent), tr("Draw 3-Point Circle"));
            }
            break;
        }
        case PlanTool::CircleDiameter: {
            if (draftPoints_.empty()) {
                draftPoints_.push_back(worldPt);
                basePoint_ = worldPt;
                emit statusMessage(tr("Click opposite diameter endpoint."));
            } else {
                const auto a = draftPoints_[0];
                draftPoints_.clear();
                if (distance2D(a, worldPt) > 1e-6) {
                    auto ent = irrigation::core::makeCircleDiameter(a, worldPt, layer);
                    basePoint_ = worldPt;
                    commitGeometricEntity(std::move(ent), tr("Draw Diameter Circle"));
                }
            }
            break;
        }
        case PlanTool::Ellipse: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            if (draftPoints_.size() == 1) {
                emit statusMessage(tr("Click major-axis end point."));
            } else if (draftPoints_.size() == 2) {
                emit statusMessage(tr("Click minor-axis half-width point."));
            } else {
                irrigation::core::Point2D center;
                double rx = 0.0;
                double ry = 0.0;
                double rotDeg = 0.0;
                const auto p0 = draftPoints_[0];
                const auto p1 = draftPoints_[1];
                const auto p2 = draftPoints_[2];
                draftPoints_.clear();
                if (computeEllipseFrom3Points(p0, p1, p2, center, rx, ry, rotDeg)) {
                    auto ent = irrigation::core::makeEllipse(center, rx, ry, rotDeg, layer);
                    basePoint_ = center;
                    commitGeometricEntity(std::move(ent), tr("Draw Ellipse"));
                }
            }
            break;
        }
        case PlanTool::ArcStartMidEnd: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            if (draftPoints_.size() == 1) {
                emit statusMessage(tr("Click midpoint along arc."));
            } else if (draftPoints_.size() == 2) {
                emit statusMessage(tr("Click end point of arc."));
            } else {
                auto ent = irrigation::core::makeArcStartMidEnd(
                    draftPoints_[0], draftPoints_[1], draftPoints_[2], layer);
                draftPoints_.clear();
                commitGeometricEntity(std::move(ent), tr("Draw Arc"));
            }
            break;
        }
        case PlanTool::ArcCenterStartEnd: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            if (draftPoints_.size() == 1) {
                emit statusMessage(tr("Click start point of arc."));
            } else if (draftPoints_.size() == 2) {
                emit statusMessage(tr("Click end-angle ray point of arc."));
            } else {
                auto ent = irrigation::core::makeArcCenterStartEnd(
                    draftPoints_[0], draftPoints_[1], draftPoints_[2], layer);
                draftPoints_.clear();
                commitGeometricEntity(std::move(ent), tr("Draw Arc"));
            }
            break;
        }
        case PlanTool::ArcElliptical: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            if (draftPoints_.size() == 1) {
                emit statusMessage(tr("Click major-axis end point."));
            } else if (draftPoints_.size() == 2) {
                emit statusMessage(tr("Click minor-axis half-width point."));
            } else if (draftPoints_.size() == 3) {
                emit statusMessage(tr("Click start-angle ray point."));
            } else if (draftPoints_.size() == 4) {
                emit statusMessage(tr("Click end-angle ray point."));
            } else {
                irrigation::core::Point2D center;
                double rx = 0.0;
                double ry = 0.0;
                double rotDeg = 0.0;
                const auto p0 = draftPoints_[0];
                const auto p1 = draftPoints_[1];
                const auto p2 = draftPoints_[2];
                const auto p3 = draftPoints_[3];
                const auto p4 = draftPoints_[4];
                draftPoints_.clear();
                if (computeEllipseFrom3Points(p0, p1, p2, center, rx, ry, rotDeg)) {
                    const double startLocal = normalizeAngle360(angleDeg2D(center, p3) - rotDeg);
                    const double endLocal = normalizeAngle360(angleDeg2D(center, p4) - rotDeg);
                    double sweep = normalizeAngle360(endLocal - startLocal);
                    if (sweep < 1e-6) {
                        sweep = 360.0;
                    }
                    irrigation::core::GeometricPrimitiveEntity ent;
                    ent.base.layer = layer;
                    ent.kind = irrigation::core::GeometricPrimitiveKind::Arc;
                    ent.points = {center};
                    ent.radiusA = rx;
                    ent.radiusB = ry;
                    ent.rotationDeg = rotDeg;
                    ent.startAngleDeg = startLocal;
                    ent.includedAngleDeg = sweep;
                    basePoint_ = center;
                    commitGeometricEntity(std::move(ent), tr("Draw Elliptical Arc"));
                }
            }
            break;
        }
        case PlanTool::BezierSingle: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            if (draftPoints_.size() == 1) {
                emit statusMessage(tr("Click end point of Bezier curve."));
            } else if (draftPoints_.size() == 2) {
                emit statusMessage(tr("Click first control handle."));
            } else if (draftPoints_.size() == 3) {
                emit statusMessage(tr("Click second control handle."));
            } else {
                auto ent = irrigation::core::makeCurve(
                    {draftPoints_[0], draftPoints_[2], draftPoints_[3], draftPoints_[1]},
                    irrigation::core::GeometricPrimitiveKind::BezierCurve,
                    layer);
                draftPoints_.clear();
                commitGeometricEntity(std::move(ent), tr("Draw Bezier Curve"));
            }
            break;
        }
        case PlanTool::BezierContinuous: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(tr("Click next Bezier vertex; right-click Done/Close or Enter."));
            break;
        }
        case PlanTool::Spline: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(tr("Click next spline vertex; right-click Done/Close or Enter."));
            break;
        }
        case PlanTool::HatchBoundary: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(tr("Click next hatch boundary vertex (3+); right-click Done/Close or Enter."));
            break;
        }
        case PlanTool::HatchSeed: {
            commitHatchOrFillSeed(worldPt, false);
            break;
        }
        case PlanTool::FillBoundary: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(tr("Click next fill boundary vertex (3+); right-click Done/Close or Enter."));
            break;
        }
        case PlanTool::FillSeed: {
            commitHatchOrFillSeed(worldPt, true);
            break;
        }
        case PlanTool::PlaceSymbol: {
            auto ent = irrigation::core::makeSymbolEntity(
                worldPt, symbolName_.toStdString(), symbolWidthM_, symbolHeightM_,
                symbolOrientationDeg_, layer);
            basePoint_ = worldPt;
            commitGeometricEntity(std::move(ent), tr("Place Symbol"));
            break;
        }
        case PlanTool::DimensionLinear: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            if (draftPoints_.size() == 1) {
                emit statusMessage(tr("Click second witness point."));
            } else if (draftPoints_.size() == 2) {
                emit statusMessage(tr("Click dimension line offset position."));
            } else {
                const auto p0 = draftPoints_[0];
                const auto p1 = draftPoints_[1];
                const auto p2 = draftPoints_[2];
                const double len = distance2D(p0, p1);
                double offset = 0.0;
                if (len > 1e-9) {
                    const double ux = (p1.x - p0.x) / len;
                    const double uy = (p1.y - p0.y) / len;
                    offset = -uy * (p2.x - p0.x) + ux * (p2.y - p0.y);
                }
                const QString label = decorateDimensionLabel(formatDimensionLength(len));
                auto ent = irrigation::core::makeDimensionEntity(
                    {p0, p1, p2}, "linear", label.toStdString(), offset, dimensionLayer(layer));
                draftPoints_.clear();
                commitGeometricEntity(std::move(ent), tr("Draw Linear Dimension"));
            }
            break;
        }
        case PlanTool::DimensionAngular: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            if (draftPoints_.size() == 1) {
                emit statusMessage(tr("Click first ray point."));
            } else if (draftPoints_.size() == 2) {
                emit statusMessage(tr("Click second ray point."));
            } else {
                const double a1 = angleDeg2D(draftPoints_[0], draftPoints_[1]);
                const double a2 = angleDeg2D(draftPoints_[0], draftPoints_[2]);
                double diff = normalizeAngle360(a2 - a1);
                if (diff > 180.0) {
                    diff = 360.0 - diff;
                }
                const QString label =
                    decorateDimensionLabel(QStringLiteral("%1\u00B0").arg(formatNumber(diff, 1)));
                auto ent = irrigation::core::makeDimensionEntity(
                    {draftPoints_[0], draftPoints_[1], draftPoints_[2]},
                    "angular", label.toStdString(), 0.0, dimensionLayer(layer));
                draftPoints_.clear();
                commitGeometricEntity(std::move(ent), tr("Draw Angular Dimension"));
            }
            break;
        }
        case PlanTool::DimensionRadial: {
            if (draftPoints_.empty()) {
                draftPoints_.push_back(worldPt);
                basePoint_ = worldPt;
                emit statusMessage(tr("Click dimension label position."));
            } else {
                const double r = distance2D(draftPoints_[0], worldPt);
                const QString label = decorateDimensionLabel(
                    QStringLiteral("R %1").arg(formatDimensionLength(r)));
                auto ent = irrigation::core::makeDimensionEntity(
                    {draftPoints_[0], worldPt}, "radial", label.toStdString(), 0.0,
                    dimensionLayer(layer));
                draftPoints_.clear();
                commitGeometricEntity(std::move(ent), tr("Draw Radial Dimension"));
            }
            break;
        }
        case PlanTool::DimensionDiameter: {
            if (draftPoints_.empty()) {
                draftPoints_.push_back(worldPt);
                basePoint_ = worldPt;
                emit statusMessage(tr("Click opposite point on circle/arc."));
            } else {
                const double d = distance2D(draftPoints_[0], worldPt);
                const QString label = decorateDimensionLabel(
                    QStringLiteral("\u00D8 %1").arg(formatDimensionLength(d)));
                auto ent = irrigation::core::makeDimensionEntity(
                    {draftPoints_[0], worldPt}, "diameter", label.toStdString(), 0.0,
                    dimensionLayer(layer));
                draftPoints_.clear();
                commitGeometricEntity(std::move(ent), tr("Draw Diameter Dimension"));
            }
            break;
        }
        case PlanTool::DimensionOrdinate: {
            if (draftPoints_.empty()) {
                draftPoints_.push_back(worldPt);
                basePoint_ = worldPt;
                emit statusMessage(tr("Click feature point for ordinate dimension."));
            } else {
                const double dx = worldPt.x - draftPoints_[0].x;
                const double dy = worldPt.y - draftPoints_[0].y;
                const QString label = decorateDimensionLabel(
                    QStringLiteral("(%1%2 %3)")
                        .arg(formatDimensionLength(dx), QString(listSeparator()),
                             formatDimensionLength(dy)));
                auto ent = irrigation::core::makeDimensionEntity(
                    {draftPoints_[0], worldPt}, "ordinate", label.toStdString(), 0.0,
                    dimensionLayer(layer));
                draftPoints_.clear();
                commitGeometricEntity(std::move(ent), tr("Draw Ordinate Dimension"));
            }
            break;
        }
        case PlanTool::DimensionLeader: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(tr("Click next leader vertex; right-click Done or Enter."));
            break;
        }
        case PlanTool::DimensionDatum: {
            draftPoints_.push_back(worldPt);
            basePoint_ = worldPt;
            emit statusMessage(tr("Click next datum leader vertex; right-click Done, double-click, or Enter to finish."));
            break;
        }
        case PlanTool::Select:
        case PlanTool::Pan:
        case PlanTool::DynamicPan:
            break;
    }
    update();
}

void PlanViewportWidget::emitCursorReadout(const irrigation::core::Point2D& worldPt) {
    const double relDist = distance2D(basePoint_, worldPt);
    const double relAngle = angleDeg2D(basePoint_, worldPt);
    emit cursorWorldChanged(worldPt.x, worldPt.y, relDist, relAngle);
}

void PlanViewportWidget::cancelDraftOrTool() {
    if (!draftPoints_.empty()) {
        draftPoints_.clear();
        emit statusMessage(tr("Draft cancelled."));
        update();
        return;
    }
    if (activeTool_ != PlanTool::Select) {
        setActiveTool(PlanTool::Select);
        emit statusMessage(tr("Select tool active."));
        return;
    }
    if (!selectedIds_.empty()) {
        clearSelection();
        emit statusMessage(tr("Selection cleared."));
    }
}

void PlanViewportWidget::showDisambiguationMenu(
    const std::vector<irrigation::core::SelectionHit>& hits,
    const QPoint& globalPos,
    bool additive) {
    if (!projectService_) {
        return;
    }
    QMenu menu(this);
    menu.setObjectName(QStringLiteral("overlappingObjectMenu"));
    const auto& project = projectService_->currentProject();

    for (const auto& hit : hits) {
        const auto* ent = project.findEntity(hit.id);
        if (!ent) {
            continue;
        }
        QString label = entityTypeLabel(irrigation::core::getEntityType(*ent));
        if (const auto* prim = std::get_if<irrigation::core::GeometricPrimitiveEntity>(ent)) {
            label = geometricKindLabel(prim->kind);
        } else if (std::holds_alternative<irrigation::core::HydraulicJunctionEntity>(*ent)) {
            label = QStringLiteral("Junction");
        }
        const std::string layer = irrigation::core::getEntityBase(*ent).layer;
        const QString text = tr("%1 #%2 [%3]")
                                 .arg(label)
                                 .arg(static_cast<qulonglong>(hit.id))
                                 .arg(QString::fromStdString(layer));
        QAction* act = menu.addAction(text);
        const auto targetId = hit.id;
        act->setData(static_cast<qulonglong>(targetId));
        connect(act, &QAction::triggered, this, [this, targetId, additive]() {
            if (additive) {
                auto next = selectedIds_;
                const auto it = std::find(next.begin(), next.end(), targetId);
                if (it == next.end()) {
                    next.push_back(targetId);
                } else {
                    next.erase(it);
                }
                selectEntities(next);
            } else {
                selectEntities({targetId});
            }
        });
    }

    connect(&menu, &QMenu::hovered, this, [this](QAction* act) {
        if (act && act->data().isValid()) {
            disambigHighlightId_ = static_cast<irrigation::core::EntityId>(act->data().toULongLong());
        } else {
            disambigHighlightId_ = irrigation::core::kInvalidEntityId;
        }
        update();
    });

    if (!menu.isEmpty()) {
        menu.exec(globalPos);
    }
    if (disambigHighlightId_ != irrigation::core::kInvalidEntityId) {
        disambigHighlightId_ = irrigation::core::kInvalidEntityId;
        update();
    }
}

void PlanViewportWidget::addSnapsSubmenu(QMenu* parentMenu) {
    QMenu* snapsMenu = parentMenu->addMenu(tr("Snaps"));
    snapsMenu->setObjectName(QStringLiteral("contextSnapsSubmenu"));

    QAction* placeAct = snapsMenu->addAction(tr("Place"));
    connect(placeAct, &QAction::triggered, this, [this]() {
        setPlaceSnapOverride(true);
        emit statusMessage(tr("One-shot Place snap active for next click."));
    });

    using irrigation::core::SnapMode;
    const std::vector<std::pair<QString, SnapMode>> snapItems = {
        {tr("Midpoint"), SnapMode::Midpoint},
        {tr("Endpoint"), SnapMode::Endpoint},
        {tr("Perpendicular"), SnapMode::Perpendicular},
        {tr("Percent"), SnapMode::Percent},
        {tr("Object"), SnapMode::Object},
        {tr("Intersection"), SnapMode::Intersection},
        {tr("Tangent"), SnapMode::Tangent},
        {tr("Closest"), SnapMode::Closest},
        {tr("Center"), SnapMode::Center},
        {tr("Quadrant"), SnapMode::Quadrant},
        {tr("Parallel"), SnapMode::Parallel}
    };
    for (const auto& [label, mode] : snapItems) {
        QAction* act = snapsMenu->addAction(label);
        connect(act, &QAction::triggered, this, [this, mode, label]() {
            if (mode == SnapMode::Percent) {
                bool ok = false;
                const double val = QInputDialog::getDouble(
                    this, tr("Percent Snap"), tr("Percent along segment (-500 to 500 %):"),
                    percentSnapValue_, -500.0, 500.0, 1, &ok);
                if (!ok) {
                    return;
                }
                setPercentSnapValue(val);
            }
            setOneShotSnap(mode);
            emit statusMessage(tr("One-shot %1 snap active for next click.").arg(label));
        });
    }
}

void PlanViewportWidget::addZoomsSubmenu(QMenu* parentMenu) {
    QMenu* zoomsMenu = parentMenu->addMenu(tr("Zooms"));
    zoomsMenu->setObjectName(QStringLiteral("contextZoomsSubmenu"));

    QAction* redrawAct = zoomsMenu->addAction(tr("Redraw"));
    connect(redrawAct, &QAction::triggered, this, [this]() { update(); });
    zoomsMenu->addSeparator();
    QAction* zoomAllAct = zoomsMenu->addAction(tr("Zoom All"));
    connect(zoomAllAct, &QAction::triggered, this, &PlanViewportWidget::zoomAll);
    QAction* zoomInAct = zoomsMenu->addAction(tr("Zoom In"));
    connect(zoomInAct, &QAction::triggered, this, &PlanViewportWidget::zoomIn);
    QAction* zoomOutAct = zoomsMenu->addAction(tr("Zoom Out"));
    connect(zoomOutAct, &QAction::triggered, this, &PlanViewportWidget::zoomOut);
    QAction* zoomPrevAct = zoomsMenu->addAction(tr("Zoom Previous"));
    zoomPrevAct->setEnabled(!viewHistory_.empty());
    connect(zoomPrevAct, &QAction::triggered, this, &PlanViewportWidget::zoomPrevious);
    QAction* zoomWinAct = zoomsMenu->addAction(tr("Zoom Window"));
    connect(zoomWinAct, &QAction::triggered, this, [this]() {
        setActiveTool(PlanTool::ZoomWindow);
    });
    QAction* zoomSelAct = zoomsMenu->addAction(tr("Zoom Selected"));
    zoomSelAct->setEnabled(!selectedIds_.empty());
    connect(zoomSelAct, &QAction::triggered, this, &PlanViewportWidget::zoomSelected);
    zoomsMenu->addSeparator();
    QAction* panAct = zoomsMenu->addAction(tr("Pan"));
    connect(panAct, &QAction::triggered, this, [this]() {
        setActiveTool(PlanTool::Pan);
    });
    QAction* dynPanAct = zoomsMenu->addAction(tr("Dynamic Pan"));
    connect(dynPanAct, &QAction::triggered, this, [this]() {
        setActiveTool(PlanTool::DynamicPan);
    });
}

void PlanViewportWidget::showCanvasContextMenu(const QPoint& globalPos) {
    QMenu menu(this);
    menu.setObjectName(QStringLiteral("canvasContextMenu"));

    if (!isSelectionOrIdleTool(activeTool_)) {
        const bool isHydElec = isHydraulicOrElectricalPlacementTool(activeTool_);
        const bool canClose = (activeTool_ == PlanTool::Polyline && draftPoints_.size() >= 2) ||
                              (activeTool_ == PlanTool::DoubleLine && draftPoints_.size() >= 2) ||
                              (activeTool_ == PlanTool::ContinuousLine && draftPoints_.size() >= 2) ||
                              (activeTool_ == PlanTool::PolygonIrregular && draftPoints_.size() >= 3) ||
                              (activeTool_ == PlanTool::BezierContinuous && draftPoints_.size() >= 2) ||
                              (activeTool_ == PlanTool::Spline && draftPoints_.size() >= 2) ||
                              (activeTool_ == PlanTool::HatchBoundary && draftPoints_.size() >= 3) ||
                              (activeTool_ == PlanTool::FillBoundary && draftPoints_.size() >= 3) ||
                              (activeTool_ == PlanTool::DrawIrrigationArea && draftPoints_.size() >= 3) ||
                              (activeTool_ == PlanTool::ShowFlowLasso && draftPoints_.size() >= 3);
        const bool canDone = !draftPoints_.empty();

        QAction* doneAct = menu.addAction(tr("Done"));
        doneAct->setEnabled(canDone);
        connect(doneAct, &QAction::triggered, this, [this]() {
            commitActiveDraft(false);
        });

        QAction* restartAct = menu.addAction(tr("Restart"));
        connect(restartAct, &QAction::triggered, this, &PlanViewportWidget::restartActiveDraft);

        addSnapsSubmenu(&menu);

        QAction* runSnapsAct = menu.addAction(tr("Running Snaps..."));
        connect(runSnapsAct, &QAction::triggered, this, [this]() {
            emit contextCommandRequested(QStringLiteral("running_snaps"));
        });

        addZoomsSubmenu(&menu);

        {
            // MENUS_AND_COMMANDS 3.1 / 3.2: Default Name is item #6 in both modes, disabled in Drawing mode.
            QAction* defNameAct = menu.addAction(tr("Default Name"));
            const bool allowDefaultName =
                isHydElec && (activeTool_ == PlanTool::PlaceControlValve ||
                              activeTool_ == PlanTool::PlaceWaterSupply ||
                              activeTool_ == PlanTool::DrawIrrigationArea ||
                              activeTool_ == PlanTool::PlaceOutlet ||
                              activeTool_ == PlanTool::PlaceSprayline);
            defNameAct->setEnabled(allowDefaultName);
            connect(defNameAct, &QAction::triggered, this, [this]() {
                emit contextCommandRequested(QStringLiteral("default_name"));
            });
        }

        QAction* undoVtxAct = menu.addAction(tr("Undo Vertex"));
        undoVtxAct->setEnabled(!draftPoints_.empty());
        connect(undoVtxAct, &QAction::triggered, this, &PlanViewportWidget::undoLastDraftVertex);

        QAction* closeAct = menu.addAction(tr("Close"));
        closeAct->setEnabled(canClose);
        connect(closeAct, &QAction::triggered, this, [this]() {
            commitActiveDraft(true);
        });

        QAction* stopAct = menu.addAction(tr("Stop"));
        stopAct->setEnabled(!draftPoints_.empty() || activeTool_ != PlanTool::Select);
        connect(stopAct, &QAction::triggered, this, &PlanViewportWidget::cancelDraftOrTool);

        menu.exec(globalPos);
        return;
    }

    // Selection / Idle Mode context menu (MENUS_AND_COMMANDS.md §3.3)
    QAction* selObjAct = menu.addAction(tr("Select Object"));
    connect(selObjAct, &QAction::triggered, this, [this]() {
        setActiveTool(PlanTool::Select);
    });
    QAction* clearSelAct = menu.addAction(tr("Clear Selection"));
    clearSelAct->setEnabled(!selectedIds_.empty());
    connect(clearSelAct, &QAction::triggered, this, &PlanViewportWidget::clearSelection);
    QAction* invertSelAct = menu.addAction(tr("Invert Selection"));
    connect(invertSelAct, &QAction::triggered, this, &PlanViewportWidget::invertCurrentSelection);
    QAction* selFilterAct = menu.addAction(tr("Selection Filter"));
    connect(selFilterAct, &QAction::triggered, this, [this]() {
        emit contextCommandRequested(QStringLiteral("selection_filter"));
    });

    QMenu* selectSub = menu.addMenu(tr("Select"));
    selectSub->setObjectName(QStringLiteral("contextSelectSubmenu"));
    connect(selectSub->addAction(tr("Window")), &QAction::triggered, this, [this]() {
        setActiveTool(PlanTool::SelectWindow);
    });
    connect(selectSub->addAction(tr("Crossing")), &QAction::triggered, this, [this]() {
        setActiveTool(PlanTool::SelectCrossing);
    });
    connect(selectSub->addAction(tr("Lasso")), &QAction::triggered, this, [this]() {
        setActiveTool(PlanTool::SelectLasso);
    });
    connect(selectSub->addAction(tr("Last Object")), &QAction::triggered, this, [this]() {
        emit contextCommandRequested(QStringLiteral("select_last"));
    });
    connect(selectSub->addAction(tr("Adjoining")), &QAction::triggered, this, [this]() {
        emit contextCommandRequested(QStringLiteral("select_adjoining"));
    });
    connect(selectSub->addAction(tr("Connected")), &QAction::triggered, this,
            &PlanViewportWidget::selectConnectedFromSelection);
    connect(selectSub->addAction(tr("Screen")), &QAction::triggered, this, [this]() {
        emit contextCommandRequested(QStringLiteral("select_screen"));
    });
    connect(selectSub->addAction(tr("All")), &QAction::triggered, this,
            &PlanViewportWidget::selectAllVisible);

    menu.addSeparator();

    QMenu* layersSub = menu.addMenu(tr("Layers"));
    layersSub->setObjectName(QStringLiteral("contextLayersSubmenu"));
    QString selLayerLabel = tr("Hide Layer");
    bool canHideLayer = false;
    if (projectService_ && selectedIds_.size() == 1) {
        if (const auto* ent = projectService_->currentProject().findEntity(selectedIds_.front())) {
            const std::string lyr = irrigation::core::getEntityBase(*ent).layer;
            if (!lyr.empty()) {
                selLayerLabel = tr("Hide %1 Layer").arg(QString::fromStdString(lyr));
                canHideLayer = true;
            }
        }
    }
    QAction* hideLayerAct = layersSub->addAction(selLayerLabel);
    hideLayerAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_H));
    hideLayerAct->setEnabled(canHideLayer);
    connect(hideLayerAct, &QAction::triggered, this, [this]() {
        emit contextCommandRequested(QStringLiteral("hide_selected_layer"));
    });
    QAction* showLayerAct = layersSub->addAction(tr("Show Layer"));
    showLayerAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L));
    connect(showLayerAct, &QAction::triggered, this, [this]() {
        emit contextCommandRequested(QStringLiteral("show_layer"));
    });
    layersSub->addSeparator();
    QAction* layerBarAct = layersSub->addAction(tr("Layer Bar"));
    layerBarAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    connect(layerBarAct, &QAction::triggered, this, [this]() {
        emit contextCommandRequested(QStringLiteral("layer_bar"));
    });

    menu.addSeparator();

    QAction* objInfoAct = menu.addAction(tr("Object Info"));
    objInfoAct->setEnabled(!selectedIds_.empty());
    connect(objInfoAct, &QAction::triggered, this, [this]() {
        emit contextCommandRequested(QStringLiteral("object_info"));
    });
    QAction* closeAct = menu.addAction(tr("Close"));
    const bool canCloseLasso = (activeTool_ == PlanTool::SelectLasso && draftPoints_.size() >= 3);
    closeAct->setEnabled(canCloseLasso);
    connect(closeAct, &QAction::triggered, this, [this]() {
        commitActiveDraft(true);
    });
    QAction* restartAct = menu.addAction(tr("Restart"));
    restartAct->setEnabled(activeTool_ == PlanTool::SelectLasso && !draftPoints_.empty());
    connect(restartAct, &QAction::triggered, this, &PlanViewportWidget::restartActiveDraft);

    menu.addSeparator();

    QMenu* modSub = menu.addMenu(tr("Modify"));
    modSub->setObjectName(QStringLiteral("contextModifySubmenu"));
    auto addMod = [this](QMenu* m, const QString& label, const QString& cmdId) {
        QAction* act = m->addAction(label);
        connect(act, &QAction::triggered, this, [this, cmdId]() {
            emit contextCommandRequested(cmdId);
        });
    };
    addMod(modSub, tr("Delete"), QStringLiteral("modify_delete"));
    addMod(modSub, tr("Delete Type"), QStringLiteral("modify_delete_type"));
    addMod(modSub, tr("Change"), QStringLiteral("modify_change"));
    addMod(modSub, tr("Change Type"), QStringLiteral("modify_change_type"));
    addMod(modSub, tr("Move"), QStringLiteral("modify_move"));
    addMod(modSub, tr("Move Point"), QStringLiteral("modify_move_point"));
    QMenu* copySub = modSub->addMenu(tr("Copy"));
    addMod(copySub, tr("Linear"), QStringLiteral("modify_copy_linear"));
    addMod(copySub, tr("Radial"), QStringLiteral("modify_copy_radial"));
    addMod(copySub, tr("Array"), QStringLiteral("modify_copy_array"));
    addMod(copySub, tr("Multiple"), QStringLiteral("modify_copy_multiple"));
    addMod(copySub, tr("Mirror"), QStringLiteral("modify_copy_mirror"));
    addMod(copySub, tr("Offset"), QStringLiteral("modify_copy_offset"));
    addMod(modSub, tr("Rotate"), QStringLiteral("modify_rotate"));
    addMod(modSub, tr("Explode"), QStringLiteral("modify_explode"));
    addMod(modSub, tr("Resize"), QStringLiteral("modify_resize"));
    addMod(modSub, tr("Break"), QStringLiteral("modify_break"));
    addMod(modSub, tr("Adjust Image"), QStringLiteral("modify_scale_image"));
    QMenu* zSub = modSub->addMenu(tr("Z-Order"));
    addMod(zSub, tr("Move To Front"), QStringLiteral("modify_z_front"));
    addMod(zSub, tr("Move To Back"), QStringLiteral("modify_z_back"));
    addMod(modSub, tr("Trim"), QStringLiteral("modify_trim"));
    addMod(modSub, tr("Extend"), QStringLiteral("modify_extend"));

    menu.addSeparator();
    addZoomsSubmenu(&menu);

    menu.exec(globalPos);
}

void PlanViewportWidget::mousePressEvent(QMouseEvent* event) {
    setFocus(Qt::MouseFocusReason);

    if (event->button() == Qt::MiddleButton ||
        (event->button() == Qt::LeftButton &&
         (activeTool_ == PlanTool::Pan || activeTool_ == PlanTool::DynamicPan))) {
        isPanning_ = true;
        panLastScreen_ = event->position();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }

    if (event->button() == Qt::RightButton) {
        showCanvasContextMenu(event->globalPosition().toPoint());
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton) {
        if (activeTool_ == PlanTool::Select) {
            const auto worldPt = screenToWorld(event->position());
            cursorWorld_ = worldPt;
            basePoint_ = worldPt;
            emitCursorReadout(worldPt);

            const bool ctrl = event->modifiers().testFlag(Qt::ControlModifier);
            const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);
            const bool additive = shift || multiselectEnabled_;
            const double hitTolM = std::max(0.05, 8.0 / std::max(pixelsPerMeter_, 1e-6));

            if (selectionEngine_ && projectService_) {
                const auto hits = selectionEngine_->hitTest(
                    projectService_->currentProject(),
                    worldPt,
                    hitTolM,
                    selectionFilter_,
                    true);

                if (ctrl && !hits.empty()) {
                    showDisambiguationMenu(hits, event->globalPosition().toPoint(), additive);
                    event->accept();
                    return;
                }

                if (!hits.empty()) {
                    const auto id = hits.front().id;
                    if (additive) {
                        auto next = selectedIds_;
                        const auto it = std::find(next.begin(), next.end(), id);
                        if (it == next.end()) {
                            next.push_back(id);
                        } else {
                            next.erase(it);
                        }
                        selectEntities(next);
                    } else {
                        selectEntities({id});
                    }
                    event->accept();
                    return;
                }
            }

            // No entity hit -> start potential selection box drag.
            boxSelectPending_ = true;
            isBoxSelecting_ = false;
            selectBoxStartScreen_ = event->position();
            selectBoxEndScreen_ = event->position();
            event->accept();
            return;
        }

        ctrlTempOrtho_ = event->modifiers().testFlag(Qt::ControlModifier);
        altSuspendSnaps_ = event->modifiers().testFlag(Qt::AltModifier);
        const bool useSnap = (activeTool_ != PlanTool::ZoomWindow &&
                              activeTool_ != PlanTool::SelectWindow &&
                              activeTool_ != PlanTool::SelectCrossing);
        const bool useOrtho = useSnap;
        const auto worldPt = resolveCursorWorld(event->position(), useSnap, useOrtho);
        const auto savedBehavior = defaultSnapBehavior_;
        if (placeSnapOverride_) {
            defaultSnapBehavior_ = irrigation::core::DefaultSnapBehavior::Place;
        }
        cursorWorld_ = worldPt;
        emitCursorReadout(worldPt);
        handleToolClick(worldPt, event->modifiers());
        if (placeSnapOverride_) {
            defaultSnapBehavior_ = savedBehavior;
            placeSnapOverride_ = false;
        }
        if (oneShotSnap_.has_value()) {
            oneShotSnap_.reset();
        }
        event->accept();
        return;
    }

    QWidget::mousePressEvent(event);
}

void PlanViewportWidget::mouseMoveEvent(QMouseEvent* event) {
    if (isPanning_) {
        const QPointF delta = event->position() - panLastScreen_;
        panLastScreen_ = event->position();
        const double inv = (pixelsPerMeter_ > 1e-9) ? (1.0 / pixelsPerMeter_) : 1.0;
        viewCenter_.x -= delta.x() * inv;
        viewCenter_.y += delta.y() * inv;
        syncScrollBarsFromView();
        emit viewChanged();
        update();
        event->accept();
        return;
    }

    if (boxSelectPending_) {
        selectBoxEndScreen_ = event->position();
        if (!isBoxSelecting_) {
            const QPointF d = selectBoxEndScreen_ - selectBoxStartScreen_;
            if (std::hypot(d.x(), d.y()) >= kDragThresholdPx) {
                isBoxSelecting_ = true;
            }
        }
        update();
    }

    ctrlTempOrtho_ = event->modifiers().testFlag(Qt::ControlModifier);
    altSuspendSnaps_ = event->modifiers().testFlag(Qt::AltModifier);
    const bool useSnap = (activeTool_ != PlanTool::Select &&
                          activeTool_ != PlanTool::Pan &&
                          activeTool_ != PlanTool::DynamicPan &&
                          activeTool_ != PlanTool::ZoomWindow &&
                          activeTool_ != PlanTool::SelectWindow &&
                          activeTool_ != PlanTool::SelectCrossing);
    const bool useOrtho = useSnap;
    const auto worldPt = resolveCursorWorld(event->position(), useSnap, useOrtho);
    if (!draftPoints_.empty()) {
        currentAngleDeg_ = angleDeg2D(draftPoints_.back(), worldPt);
    }
    cursorWorld_ = worldPt;
    emitCursorReadout(worldPt);
    sampleAndEmitElevation(worldPt);
    update();
    QWidget::mouseMoveEvent(event);
}

void PlanViewportWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (isPanning_ && (event->button() == Qt::MiddleButton || event->button() == Qt::LeftButton)) {
        isPanning_ = false;
        setCursor((activeTool_ == PlanTool::Pan || activeTool_ == PlanTool::DynamicPan)
                      ? Qt::OpenHandCursor
                  : activeTool_ == PlanTool::Select ? Qt::ArrowCursor
                                                    : Qt::CrossCursor);
        event->accept();
        return;
    }

    if (boxSelectPending_ && event->button() == Qt::LeftButton) {
        const bool wasBox = isBoxSelecting_;
        boxSelectPending_ = false;
        isBoxSelecting_ = false;

        if (wasBox && selectionEngine_ && projectService_) {
            const auto pA = screenToWorld(selectBoxStartScreen_);
            const auto pB = screenToWorld(selectBoxEndScreen_);
            irrigation::core::BoundingBox2D box;
            box.expand(pA);
            box.expand(pB);
            const bool isCrossing = (selectBoxEndScreen_.x() < selectBoxStartScreen_.x());
            const auto ids = isCrossing
                                 ? selectionEngine_->selectCrossing(
                                       projectService_->currentProject(), box, selectionFilter_, true)
                                 : selectionEngine_->selectWindow(
                                       projectService_->currentProject(), box, selectionFilter_, true);
            applySelectionResult(ids, event->modifiers());
        } else if (!event->modifiers().testFlag(Qt::ShiftModifier)) {
            clearSelection();
        }
        update();
        event->accept();
        return;
    }

    QWidget::mouseReleaseEvent(event);
}

void PlanViewportWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        const bool isOpenChain =
            activeTool_ == PlanTool::ContinuousLine ||
            activeTool_ == PlanTool::Polyline ||
            activeTool_ == PlanTool::DoubleLine ||
            activeTool_ == PlanTool::BezierContinuous ||
            activeTool_ == PlanTool::Spline ||
            activeTool_ == PlanTool::DrawContour ||
            activeTool_ == PlanTool::PlaceTape ||
            activeTool_ == PlanTool::DimensionLeader ||
            activeTool_ == PlanTool::DimensionDatum;
        const bool isClosedPoly =
            activeTool_ == PlanTool::PolygonIrregular ||
            activeTool_ == PlanTool::HatchBoundary ||
            activeTool_ == PlanTool::FillBoundary ||
            activeTool_ == PlanTool::DrawIrrigationArea ||
            activeTool_ == PlanTool::SelectLasso;
        if (isOpenChain && draftPoints_.size() >= 2) {
            commitActiveDraft(false);
            event->accept();
            return;
        }
        if (isClosedPoly && draftPoints_.size() >= 3) {
            commitActiveDraft(true);
            event->accept();
            return;
        }
    }
    if (event->button() == Qt::LeftButton && activeTool_ == PlanTool::Select &&
        selectionEngine_ && projectService_) {
        const auto worldPt = screenToWorld(event->position());
        const double hitTolM = std::max(0.05, 8.0 / std::max(pixelsPerMeter_, 1e-6));
        const auto hits = selectionEngine_->hitTest(
            projectService_->currentProject(), worldPt, hitTolM, selectionFilter_, true);
        if (!hits.empty()) {
            selectEntities({hits.front().id});
            emit entityPropertiesRequested(hits.front().id);
            event->accept();
            return;
        }
    }
    if (event->button() == Qt::LeftButton && activeTool_ != PlanTool::Select &&
        activeTool_ != PlanTool::Pan && activeTool_ != PlanTool::DynamicPan) {
        // The first click of the double-click was already handled by
        // mousePressEvent; QWidget's default would re-dispatch this event as a
        // second press and place a duplicate Point/Outlet/Text or commit a
        // zero-length line.
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void PlanViewportWidget::wheelEvent(QWheelEvent* event) {
    const int deltaY = event->angleDelta().y();
    if (deltaY == 0) {
        QWidget::wheelEvent(event);
        return;
    }

    pushViewHistory();
    const QPointF cursorScreen = event->position();
    const auto worldBefore = screenToWorld(cursorScreen);
    const double zf = std::clamp(mouseZoomFactor_, 1.01, 10.0);
    const double factor = (deltaY > 0) ? zf : (1.0 / zf);
    pixelsPerMeter_ = std::clamp(pixelsPerMeter_ * factor,
                                 kMinPixelsPerMeter, kMaxPixelsPerMeter);
    const auto worldAfter = screenToWorld(cursorScreen);
    viewCenter_.x += (worldBefore.x - worldAfter.x);
    viewCenter_.y += (worldBefore.y - worldAfter.y);

    syncScrollBarsFromView();
    emit viewChanged();
    update();
    event->accept();
}

void PlanViewportWidget::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Control && !event->isAutoRepeat()) {
        ctrlTempOrtho_ = true;
        update();
    } else if (event->key() == Qt::Key_Alt && !event->isAutoRepeat()) {
        altSuspendSnaps_ = true;
        update();
    } else if (event->key() == Qt::Key_Escape &&
               (boxSelectPending_ || isBoxSelecting_)) {
        boxSelectPending_ = false;
        isBoxSelecting_ = false;
        escPressedOnce_ = false;
        emit statusMessage(tr("Box selection cancelled."));
        update();
        event->accept();
        return;
    } else if (event->key() == Qt::Key_Escape) {
        const bool isDoubleEsc = escPressedOnce_ && lastEscTimer_.isValid() &&
                                 lastEscTimer_.elapsed() < 500;
        if (isDoubleEsc) {
            escPressedOnce_ = false;
            draftPoints_.clear();
            clearSelection();
            setActiveTool(PlanTool::Select);
            emit statusMessage(tr("Selection cleared; Select tool active."));
        } else {
            escPressedOnce_ = true;
            lastEscTimer_.restart();
            if (!draftPoints_.empty() && isMultiPointChainCommitOnEsc(activeTool_)) {
                if (draftPoints_.size() >= 2) {
                    commitActiveDraft(false);
                } else {
                    draftPoints_.clear();
                }
            } else {
                cancelDraftOrTool();
            }
        }
        event->accept();
        return;
    } else if (event->key() == Qt::Key_F9) {
        basePoint_ = cursorWorld_;
        emitCursorReadout(cursorWorld_);
        emit statusMessage(tr("Relative base point reset to (%1).")
                               .arg(formatPair(basePoint_.x, basePoint_.y, 2)));
        update();
        event->accept();
        return;
    } else if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        if (!draftPoints_.empty()) {
            commitActiveDraft(false);
            event->accept();
            return;
        }
    } else if (event->key() == Qt::Key_Delete) {
        if (!selectedIds_.empty()) {
            (void)deleteSelectedEntities();
            event->accept();
            return;
        }
    }
    QWidget::keyPressEvent(event);
}

void PlanViewportWidget::keyReleaseEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Control && !event->isAutoRepeat()) {
        ctrlTempOrtho_ = false;
        update();
    } else if (event->key() == Qt::Key_Alt && !event->isAutoRepeat()) {
        altSuspendSnaps_ = false;
        update();
    }
    QWidget::keyReleaseEvent(event);
}

void PlanViewportWidget::focusOutEvent(QFocusEvent* event) {
    ctrlTempOrtho_ = false;
    altSuspendSnaps_ = false;
    QWidget::focusOutEvent(event);
}

bool PlanViewportWidget::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::Wheel &&
        (watched == hScrollBar_ || watched == vScrollBar_)) {
        auto* we = static_cast<QWheelEvent*>(event);
        const int delta = (we->angleDelta().y() != 0) ? we->angleDelta().y()
                                                      : we->angleDelta().x();
        if (delta != 0) {
            QScrollBar* sb = static_cast<QScrollBar*>(watched);
            const int step = std::max(1, sb->singleStep() * 3);
            sb->setValue(sb->value() - (delta > 0 ? step : -step));
        }
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void PlanViewportWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    updateScrollBarGeometry();
    syncScrollBarsFromView();
    emit viewChanged();
}

bool PlanViewportWidget::isEntityLayerVisible(
    const irrigation::core::EntityVariant& entity) const {
    if (!projectService_) {
        return true;
    }
    const std::string& layerName = irrigation::core::getEntityBase(entity).layer;
    const auto& layers = projectService_->currentProject().layers;
    for (const auto& layer : layers) {
        if (layer.name == layerName) {
            return layer.show;
        }
    }
    return true;
}

QColor PlanViewportWidget::resolveEntityColor(
    const irrigation::core::EntityVariant& entity,
    const irrigation::core::ColorRgba& entityColor,
    const ViewportPalette& pal) const {
    // If entity color is opaque pure black in Dark mode, lift it to readable foreground.
    const bool isDefaultBlack = (entityColor.r == 0 && entityColor.g == 0 &&
                                 entityColor.b == 0 && entityColor.a == 255);
    if (isDefaultBlack && projectService_) {
        const std::string& layerName = irrigation::core::getEntityBase(entity).layer;
        for (const auto& layer : projectService_->currentProject().layers) {
            if (layer.name == layerName) {
                const bool layerIsBlack = (layer.color.r == 0 && layer.color.g == 0 &&
                                           layer.color.b == 0);
                if (!layerIsBlack) {
                    return toQColor(layer.color);
                }
                break;
            }
        }
        return pal.defaultStroke;
    }
    return toQColor(entityColor);
}

void PlanViewportWidget::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const ViewportPalette pal = paletteForCurrentTheme();
    const RenderTarget target = screenRenderTarget();
    painter.fillRect(rect(), pal.background);

    if (gridEnabled_) {
        drawGrid(painter, pal);
    }
    drawAxes(painter, pal);

    if (projectService_) {
        const auto& project = projectService_->currentProject();

        std::unordered_map<std::string, bool> layerVisible;
        layerVisible.reserve(project.layers.size());
        for (const auto& layer : project.layers) {
            layerVisible.emplace(layer.name, layer.show);
        }
        auto isVisible = [&](const irrigation::core::EntityVariant& ent) -> bool {
            const std::string& name = irrigation::core::getEntityBase(ent).layer;
            const auto it = layerVisible.find(name);
            return (it == layerVisible.end()) ? true : it->second;
        };

        std::unordered_set<irrigation::core::EntityId> selectedSet(
            selectedIds_.begin(), selectedIds_.end());

        std::vector<const irrigation::core::GeometricPrimitiveEntity*> geomEntities;
        std::vector<const irrigation::core::EntityVariant*> otherEntities;
        geomEntities.reserve(project.entities.size());

        for (const auto& [uid, ent] : project.entities) {
            Q_UNUSED(uid);
            if (!isVisible(ent)) {
                continue;
            }
            if (const auto* prim = std::get_if<irrigation::core::GeometricPrimitiveEntity>(&ent)) {
                geomEntities.push_back(prim);
            } else {
                otherEntities.push_back(&ent);
            }
        }

        std::sort(geomEntities.begin(), geomEntities.end(),
                  [](const irrigation::core::GeometricPrimitiveEntity* a,
                     const irrigation::core::GeometricPrimitiveEntity* b) {
                      if (a->zOrder != b->zOrder) {
                          return a->zOrder < b->zOrder;
                      }
                      return a->base.uid < b->base.uid;
                  });

        const auto snapTargetId =
            (showSnapPreview_ && lastSnap_.found &&
             activeTool_ != PlanTool::Select &&
             activeTool_ != PlanTool::Pan &&
             activeTool_ != PlanTool::DynamicPan)
                ? lastSnap_.targetEntityId
                : irrigation::core::kInvalidEntityId;
        const QColor snapHighlight =
            snapPreviewColor_.isValid() ? snapPreviewColor_ : pal.snapStroke;
        ViewportPalette snapPal = pal;
        snapPal.selectionStroke = snapHighlight;

        // Draw background/non-geometric entities first (areas, contours, pipes, symbols).
        for (const auto* ent : otherEntities) {
            const auto eid = irrigation::core::getEntityId(*ent);
            const bool isSel = selectedSet.contains(eid) || (eid == disambigHighlightId_);
            const bool isSnapTarget = (!isSel && eid == snapTargetId);
            drawNonGeometricEntity(painter, *ent,
                                   isSnapTarget ? snapPal : pal,
                                   isSel || isSnapTarget, target);
        }

        // Draw geometric primitives sorted by zOrder.
        for (const auto* prim : geomEntities) {
            const bool isSel = selectedSet.contains(prim->base.uid) ||
                               (prim->base.uid == disambigHighlightId_);
            const bool isSnapTarget = (!isSel && prim->base.uid == snapTargetId);
            const irrigation::core::EntityVariant wrapper = *prim;
            const QColor color = resolveEntityColor(wrapper, prim->color, pal);
            drawGeometricPrimitive(painter, *prim, color, isSel || isSnapTarget, target,
                                   isSnapTarget ? snapHighlight : QColor());
        }

        // Draw selection grip handles on top.
        for (const auto id : selectedIds_) {
            if (const auto* ent = project.findEntity(id)) {
                if (isVisible(*ent)) {
                    drawSelectionGrips(painter, *ent, pal);
                }
            }
        }
    }

    drawPressureLimitMarkers(painter, target);
    drawConnectivityMarks(painter, target);
    drawOrthoGuide(painter, pal);
    drawDraftRubberband(painter, pal);
    if (isBoxSelecting_) {
        drawSelectionBox(painter, pal);
    }
    drawCircularCursor(painter, pal);
    drawSnapAperture(painter, pal);
    drawCrosshairCursor(painter, pal);
    drawSnapReticle(painter, pal);
}

void PlanViewportWidget::drawGrid(QPainter& painter, const ViewportPalette& pal) const {
    double spacingX = 1.0;
    double spacingY = 1.0;
    irrigation::core::Point2D origin{0.0, 0.0};
    if (projectService_) {
        const auto& ws = projectService_->currentProject().workspace;
        if (ws.gridSpacingX > 1e-6) spacingX = ws.gridSpacingX;
        if (ws.gridSpacingY > 1e-6) spacingY = ws.gridSpacingY;
        origin = ws.gridOrigin;
    }

    constexpr double kMinPixelSpacing = 14.0;
    const double rawStepX = kMinPixelSpacing / std::max(pixelsPerMeter_, 1e-9);
    const double rawStepY = kMinPixelSpacing / std::max(pixelsPerMeter_, 1e-9);

    if (spacingX * pixelsPerMeter_ < kMinPixelSpacing) {
        spacingX = niceGridStep(rawStepX);
    }
    if (spacingY * pixelsPerMeter_ < kMinPixelSpacing) {
        spacingY = niceGridStep(rawStepY);
    }

    const auto bounds = currentViewBounds();
    if (!bounds.valid || !std::isfinite(bounds.width()) || !std::isfinite(bounds.height())) {
        return;
    }
    // Large viewports would need too many dots: step up to a coarser grid
    // level (a 1/2/5 x 10^n multiple of the base spacing) instead of hiding
    // the grid altogether.
    constexpr double kMaxGridPoints = 8000.0;
    auto pointCount = [&](double sx, double sy) {
        return (std::ceil(bounds.width() / sx) + 2.0) * (std::ceil(bounds.height() / sy) + 2.0);
    };
    for (int guard = 0; guard < 64 && pointCount(spacingX, spacingY) > kMaxGridPoints; ++guard) {
        const double factor = niceGridStep(
            std::sqrt(pointCount(spacingX, spacingY) / kMaxGridPoints) * 1.0001);
        spacingX *= std::max(2.0, factor);
        spacingY *= std::max(2.0, factor);
    }
    if (pointCount(spacingX, spacingY) > kMaxGridPoints) {
        return;
    }

    const double startX = origin.x + std::floor((bounds.min.x - origin.x) / spacingX) * spacingX;
    const double startY = origin.y + std::floor((bounds.min.y - origin.y) / spacingY) * spacingY;

    const int countX = static_cast<int>(std::ceil((bounds.max.x - startX) / spacingX)) + 1;
    const int countY = static_cast<int>(std::ceil((bounds.max.y - startY) / spacingY)) + 1;
    if (countX <= 0 || countY <= 0) {
        return;
    }

    painter.setPen(QPen(pal.gridMajor, 1.5));
    for (int ix = 0; ix < countX; ++ix) {
        const double wx = startX + ix * spacingX;
        for (int iy = 0; iy < countY; ++iy) {
            const double wy = startY + iy * spacingY;
            painter.drawPoint(worldToScreen({wx, wy}));
        }
    }
}

void PlanViewportWidget::drawAxes(QPainter& painter, const ViewportPalette& pal) const {
    const auto bounds = currentViewBounds();
    QPen axisPen(pal.axisLine, 1.0, Qt::DashLine);
    painter.setPen(axisPen);
    if (bounds.min.y <= 0.0 && bounds.max.y >= 0.0) {
        painter.drawLine(worldToScreen({bounds.min.x, 0.0}),
                         worldToScreen({bounds.max.x, 0.0}));
    }
    if (bounds.min.x <= 0.0 && bounds.max.x >= 0.0) {
        painter.drawLine(worldToScreen({0.0, bounds.min.y}),
                         worldToScreen({0.0, bounds.max.y}));
    }
}

void PlanViewportWidget::drawGeometricPrimitive(
    QPainter& painter,
    const irrigation::core::GeometricPrimitiveEntity& prim,
    const QColor& color,
    bool highlight,
    const RenderTarget& target,
    const QColor& overrideHighlightColor) const {
    using irrigation::core::GeometricPrimitiveKind;

    const QColor effectiveColor = target.mapColor(color);
    const double baseWidth = target.scaledPen(std::clamp(prim.lineWidth, 0.8, 6.0));
    Qt::PenStyle penStyle = Qt::SolidLine;
    if (prim.lineType == 2) penStyle = Qt::DashLine;
    else if (prim.lineType == 3) penStyle = Qt::DotLine;
    else if (prim.lineType == 4) penStyle = Qt::DashDotLine;

    QPen strokePen(highlight ? target.mapColor(QColor(QStringLiteral("#1F6F8B"))) : effectiveColor,
                   baseWidth,
                   penStyle);
    if (highlight && overrideHighlightColor.isValid()) {
        strokePen.setColor(target.mapColor(overrideHighlightColor));
    } else if (highlight && target.themeMode == irrigation::ui::style::ThemeMode::Dark) {
        strokePen.setColor(target.mapColor(QColor(QStringLiteral("#64B4D1"))));
    }
    if (highlight) {
        strokePen.setWidthF(baseWidth + target.scaledPen(1.8));
    }

    painter.setPen(strokePen);
    painter.setBrush(Qt::NoBrush);

    auto drawPoly = [&](const std::vector<irrigation::core::Point2D>& pts,
                        bool closed,
                        bool fill,
                        Qt::BrushStyle brushStyle = Qt::SolidPattern) {
        if (pts.empty()) {
            return;
        }
        QPolygonF poly;
        poly.reserve(static_cast<int>(pts.size()));
        for (const auto& pt : pts) {
            if (isFinitePoint(pt)) {
                poly.append(target.toScreen(pt));
            }
        }
        if (poly.isEmpty()) {
            return;
        }
        if (fill && poly.size() >= 3) {
            QColor fc = highlight ? strokePen.color() : effectiveColor;
            fc.setAlpha(60);
            painter.setBrush(QBrush(fc, brushStyle));
        } else {
            painter.setBrush(Qt::NoBrush);
        }
        if (closed && poly.size() >= 3) {
            painter.drawPolygon(poly);
        } else if (poly.size() >= 2) {
            painter.drawPolyline(poly);
        }
    };

    switch (prim.kind) {
        case GeometricPrimitiveKind::Point: {
            if (prim.points.empty()) break;
            const QPointF p = target.toScreen(prim.points[0]);
            const double d = target.scaledPen(3.5);
            const double arm = target.scaledPen(6.0);
            painter.setBrush(strokePen.color());
            painter.drawEllipse(p, d, d);
            painter.drawLine(p + QPointF(-arm, 0), p + QPointF(arm, 0));
            painter.drawLine(p + QPointF(0, -arm), p + QPointF(0, arm));
            break;
        }
        case GeometricPrimitiveKind::SingleLine: {
            drawPoly(prim.points, false, false);
            break;
        }
        case GeometricPrimitiveKind::DoubleLine: {
            if (prim.points.size() < 2) break;
            const auto& a = prim.points[0];
            const auto& b = prim.points[1];
            const double len = distance2D(a, b);
            if (len < 1e-9) break;
            const double nx = -(b.y - a.y) / len;
            const double ny = (b.x - a.x) / len;
            const double offL = (prim.radiusA != 0.0) ? prim.radiusA : 0.1;
            const double offR = (prim.radiusB != 0.0) ? prim.radiusB : 0.1;
            const QPointF l1 = target.toScreen({a.x + nx * offL, a.y + ny * offL});
            const QPointF l2 = target.toScreen({b.x + nx * offL, b.y + ny * offL});
            const QPointF r1 = target.toScreen({a.x - nx * offR, a.y - ny * offR});
            const QPointF r2 = target.toScreen({b.x - nx * offR, b.y - ny * offR});
            if (prim.filled) {
                QPolygonF strip;
                strip << l1 << l2 << r2 << r1;
                QColor fc = strokePen.color();
                fc.setAlpha(45);
                painter.setBrush(fc);
                painter.drawPolygon(strip);
            }
            painter.drawLine(l1, l2);
            painter.drawLine(r1, r2);
            break;
        }
        case GeometricPrimitiveKind::Polyline: {
            drawPoly(prim.points, prim.closed, prim.filled);
            break;
        }
        case GeometricPrimitiveKind::Rectangle: {
            if (prim.points.size() == 2) {
                const auto& a = prim.points[0];
                const auto& b = prim.points[1];
                std::vector<irrigation::core::Point2D> corners = {
                    {a.x, a.y}, {b.x, a.y}, {b.x, b.y}, {a.x, b.y}
                };
                drawPoly(corners, true, prim.filled);
            } else {
                drawPoly(prim.points, true, prim.filled);
            }
            break;
        }
        case GeometricPrimitiveKind::Polygon: {
            drawPoly(prim.points, true, prim.filled);
            break;
        }
        case GeometricPrimitiveKind::Circle: {
            if (prim.points.empty()) break;
            double r = prim.radiusA;
            if (r <= 1e-9 && prim.points.size() >= 2) {
                r = distance2D(prim.points[0], prim.points[1]);
            }
            if (r <= 1e-9) break;
            const QPointF c = target.toScreen(prim.points[0]);
            const double rPx = r * target.pixelsPerMeter;
            if (prim.filled) {
                QColor fc = strokePen.color();
                fc.setAlpha(50);
                painter.setBrush(fc);
            }
            painter.drawEllipse(c, rPx, rPx);
            break;
        }
        case GeometricPrimitiveKind::Ellipse: {
            if (prim.points.empty() || prim.radiusA <= 1e-9 || prim.radiusB <= 1e-9) break;
            const QPointF c = target.toScreen(prim.points[0]);
            painter.save();
            painter.translate(c);
            painter.rotate(-prim.rotationDeg);
            if (prim.filled) {
                QColor fc = strokePen.color();
                fc.setAlpha(50);
                painter.setBrush(fc);
            }
            painter.drawEllipse(QPointF(0, 0),
                                prim.radiusA * target.pixelsPerMeter,
                                prim.radiusB * target.pixelsPerMeter);
            painter.restore();
            break;
        }
        case GeometricPrimitiveKind::BezierCurve: {
            if (prim.points.size() < 2) break;
            QPainterPath path(target.toScreen(prim.points[0]));
            if (prim.points.size() == 3) {
                path.quadTo(target.toScreen(prim.points[1]), target.toScreen(prim.points[2]));
            } else if (prim.points.size() == 4) {
                path.cubicTo(target.toScreen(prim.points[1]),
                             target.toScreen(prim.points[2]),
                             target.toScreen(prim.points[3]));
            } else {
                for (std::size_t i = 1; i < prim.points.size(); ++i) {
                    path.lineTo(target.toScreen(prim.points[i]));
                }
            }
            painter.drawPath(path);
            break;
        }
        case GeometricPrimitiveKind::SplineCurve: {
            if (prim.points.size() < 2) break;
            QPainterPath path(target.toScreen(prim.points[0]));
            if (prim.points.size() >= 3) {
                for (std::size_t i = 1; i + 1 < prim.points.size(); ++i) {
                    const QPointF pCurr = target.toScreen(prim.points[i]);
                    const QPointF pNext = target.toScreen(prim.points[i + 1]);
                    const QPointF mid = 0.5 * (pCurr + pNext);
                    path.quadTo(pCurr, mid);
                }
                path.lineTo(target.toScreen(prim.points.back()));
            } else {
                path.lineTo(target.toScreen(prim.points[1]));
            }
            painter.drawPath(path);
            break;
        }
        case GeometricPrimitiveKind::Arc: {
            if (prim.points.empty() || prim.radiusA <= 1e-9) break;
            const QPointF c = target.toScreen(prim.points[0]);
            const double rxPx = prim.radiusA * target.pixelsPerMeter;
            const int startAngle16 = static_cast<int>(std::llround(prim.startAngleDeg * 16.0));
            const int spanAngle16 = static_cast<int>(std::llround(prim.includedAngleDeg * 16.0));
            if (prim.radiusB > 1e-6) {
                const double ryPx = prim.radiusB * target.pixelsPerMeter;
                painter.save();
                painter.translate(c);
                painter.rotate(-prim.rotationDeg);
                painter.drawArc(QRectF(-rxPx, -ryPx, 2.0 * rxPx, 2.0 * ryPx),
                                startAngle16, spanAngle16);
                painter.restore();
            } else {
                const QRectF rect(c.x() - rxPx, c.y() - rxPx, 2.0 * rxPx, 2.0 * rxPx);
                painter.drawArc(rect, startAngle16, spanAngle16);
            }
            break;
        }
        case GeometricPrimitiveKind::Hatch: {
            drawPoly(prim.points, true, true, Qt::BDiagPattern);
            break;
        }
        case GeometricPrimitiveKind::Fill: {
            drawPoly(prim.points, true, true, Qt::SolidPattern);
            break;
        }
        case GeometricPrimitiveKind::Text: {
            if (prim.points.empty()) break;
            const QPointF p = target.toScreen(prim.points[0]);
            QFont font = painter.font();
            const double minPx = target.scaledPen(8.0);
            const double maxPx = target.scaledPen(96.0);
            const double pxHeight = std::clamp(prim.textHeightM * target.pixelsPerMeter, minPx, maxPx);
            font.setPixelSize(std::max(1, static_cast<int>(std::llround(pxHeight))));
            painter.save();
            painter.setFont(font);
            painter.setPen(strokePen.color());
            painter.translate(p);
            painter.rotate(-prim.rotationDeg);
            painter.drawText(QPointF(0, 0), QString::fromStdString(prim.text));
            painter.restore();
            break;
        }
        case GeometricPrimitiveKind::Symbol: {
            if (prim.points.empty()) break;
            const QPointF p = target.toScreen(prim.points[0]);
            const double s = std::clamp(0.5 * std::max(prim.radiusA, 0.5) * target.pixelsPerMeter,
                                        target.scaledPen(6.0),
                                        target.scaledPen(24.0));
            painter.drawRect(QRectF(p.x() - s, p.y() - s, 2.0 * s, 2.0 * s));
            painter.drawLine(p + QPointF(-s, -s), p + QPointF(s, s));
            painter.drawLine(p + QPointF(-s, s), p + QPointF(s, -s));
            if (!prim.styleName.empty()) {
                painter.drawText(p + QPointF(s + target.scaledPen(3.0), target.scaledPen(4.0)),
                                 QString::fromStdString(prim.styleName));
            }
            break;
        }
        case GeometricPrimitiveKind::Dimension: {
            if (prim.points.size() < 2) break;
            const QPointF p1 = target.toScreen(prim.points[0]);
            const QPointF p2 = target.toScreen(prim.points[1]);
            painter.drawLine(p1, p2);
            const QPointF tick(0.0, target.scaledPen(5.0));
            painter.drawLine(p1 - tick, p1 + tick);
            painter.drawLine(p2 - tick, p2 + tick);
            const QString label = prim.text.empty()
                                      ? formatDimensionLength(distance2D(prim.points[0], prim.points[1]))
                                      : QString::fromStdString(prim.text);
            painter.drawText(0.5 * (p1 + p2) + QPointF(target.scaledPen(4.0), -target.scaledPen(4.0)),
                             label);
            break;
        }
    }
}

void PlanViewportWidget::drawNonGeometricEntity(
    QPainter& painter,
    const irrigation::core::EntityVariant& entity,
    const ViewportPalette& pal,
    bool highlight,
    const RenderTarget& target) const {
    const QColor selColor = target.mapColor(pal.selectionStroke);
    auto setStyle = [&](const QColor& base, double width, Qt::PenStyle style = Qt::SolidLine) {
        const QColor mappedBase = target.mapColor(base);
        const double scaledW = target.scaledPen(width);
        QPen pen(highlight ? selColor : mappedBase,
                 highlight ? scaledW + target.scaledPen(1.8) : scaledW,
                 style);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
    };

    if (const auto* ws = std::get_if<irrigation::core::WaterSupplyEntity>(&entity)) {
        const QPointF p = target.toScreen(ws->position);
        const QColor c = target.mapColor(toQColor(ws->color));
        const double half = target.scaledPen(7.0);
        setStyle(c, 1.8);
        painter.setBrush(QColor(c.red(), c.green(), c.blue(), 60));
        painter.drawRect(QRectF(p.x() - half, p.y() - half, 2.0 * half, 2.0 * half));
        if (!ws->name.empty()) {
            painter.drawText(p + QPointF(target.scaledPen(10.0), target.scaledPen(4.0)),
                             QString::fromStdString(ws->name));
        }
        return;
    }

    if (const auto* pipe = std::get_if<irrigation::core::PipeEntity>(&entity)) {
        if (!projectService_) return;
        const auto& proj = projectService_->currentProject();
        const auto pA = nodeWorldPosition(proj, pipe->startNodeId);
        const auto pB = nodeWorldPosition(proj, pipe->endNodeId);
        if (!pA.has_value() || !pB.has_value()) return;
        const bool isDark = (target.themeMode == irrigation::ui::style::ThemeMode::Dark);
        const QPointF sA = target.toScreen(*pA);
        const QPointF sB = target.toScreen(*pB);

        const bool isZeroFlow = zeroFlowPipeSet_.contains(pipe->base.uid);
        if (isZeroFlow) {
            const QColor warnYellow = target.mapColor(QColor(QStringLiteral("#E6B800")));
            const double w = std::max(2.6, pipe->lineWidth + 1.0);
            setStyle(warnYellow, w, Qt::SolidLine);
            painter.drawLine(sA, sB);

            const QString label = QStringLiteral("NO PIPE SELECTED");
            QFont labelFont = painter.font();
            labelFont.setPointSizeF(std::max(7.5, labelFont.pointSizeF() - 0.5));
            labelFont.setBold(true);
            painter.save();
            painter.setFont(labelFont);
            const QFontMetricsF fm(labelFont);
            const QPointF mid = 0.5 * (sA + sB);
            const double padX = target.scaledPen(4.0);
            const double padY = target.scaledPen(2.0);
            const QRectF textRect = fm.boundingRect(label).adjusted(-padX, -padY, padX, padY);
            const QRectF boxRect(mid.x() - textRect.width() * 0.5,
                                 mid.y() - textRect.height() - padX,
                                 textRect.width(),
                                 textRect.height());
            painter.setPen(QPen(warnYellow, target.scaledPen(1.2)));
            painter.setBrush(target.allColorsToBlack ? QColor(255, 255, 255, 235)
                                                     : QColor(255, 248, 200, 235));
            painter.drawRoundedRect(boxRect, target.scaledPen(2.0), target.scaledPen(2.0));
            painter.setPen(target.mapColor(QColor(QStringLiteral("#3B2F00"))));
            painter.drawText(boxRect, Qt::AlignCenter, label);
            painter.restore();
            return;
        }

        QColor base;
        double w = 1.4;
        Qt::PenStyle pStyle = Qt::SolidLine;
        switch (pipe->networkRole) {
            case irrigation::core::PipeNetworkRole::Mainline:
                base = isDark ? QColor(QStringLiteral("#60A5FA"))
                              : QColor(QStringLiteral("#1D4ED8"));
                w = std::max(2.6, pipe->lineWidth + 1.0);
                break;
            case irrigation::core::PipeNetworkRole::Zone:
                base = isDark ? QColor(QStringLiteral("#38BDF8"))
                              : QColor(QStringLiteral("#0284C7"));
                w = std::max(1.4, pipe->lineWidth);
                break;
            case irrigation::core::PipeNetworkRole::Unclassified:
                base = isDark ? QColor(QStringLiteral("#94A3B8"))
                              : QColor(QStringLiteral("#64748B"));
                w = std::max(1.2, pipe->lineWidth);
                pStyle = Qt::DashLine;
                break;
        }

        if (!pipe->catalogPipeId.empty()) {
            for (const auto& item : proj.catalog.pipes) {
                if (item.base.id == pipe->catalogPipeId) {
                    const auto& vc = item.base.visual.plottingColor;
                    const bool isPureBlack = (vc.r == 0 && vc.g == 0 && vc.b == 0 && vc.a == 255);
                    if (!(isDark && isPureBlack)) {
                        base = toQColor(vc);
                    }
                    pStyle = Qt::SolidLine;
                    break;
                }
            }
        }

        setStyle(base, w, pStyle);
        painter.drawLine(sA, sB);
        return;
    }

    if (const auto* tape = std::get_if<irrigation::core::TapeEntity>(&entity)) {
        if (!projectService_ || tape->vertices.size() < 2) return;
        const auto& proj = projectService_->currentProject();
        const bool isDark = (target.themeMode == irrigation::ui::style::ThemeMode::Dark);
        QColor base = isDark ? QColor(QStringLiteral("#10B981"))
                             : QColor(QStringLiteral("#059669"));
        Qt::PenStyle pStyle = Qt::DashDotLine;
        const double w = 1.8;

        if (!tape->catalogTapeId.empty()) {
            for (const auto& item : proj.catalog.tapes) {
                if (item.base.id == tape->catalogTapeId) {
                    const auto& vc = item.base.visual.plottingColor;
                    const bool isPureBlack = (vc.r == 0 && vc.g == 0 && vc.b == 0 && vc.a == 255);
                    if (!(isDark && isPureBlack)) {
                        base = toQColor(vc);
                    }
                    pStyle = Qt::SolidLine;
                    break;
                }
            }
        }

        QPolygonF poly;
        poly.reserve(static_cast<qsizetype>(tape->vertices.size()));
        for (const auto& v : tape->vertices) {
            poly.append(target.toScreen(v));
        }
        setStyle(base, w, pStyle);
        painter.drawPolyline(poly);
        return;
    }

    if (const auto* cv = std::get_if<irrigation::core::ControlValveEntity>(&entity)) {
        const QPointF p = target.toScreen(cv->position);
        const double sx = target.scaledPen(7.0);
        const double sy = target.scaledPen(5.0);
        setStyle(QColor(QStringLiteral("#D97706")), 1.6);
        QPolygonF bowtie;
        bowtie << (p + QPointF(-sx, -sy)) << (p + QPointF(-sx, sy))
               << (p + QPointF(sx, -sy)) << (p + QPointF(sx, sy));
        painter.drawPolygon(bowtie);
        if (!cv->zoneName.empty()) {
            painter.drawText(p + QPointF(target.scaledPen(9.0), target.scaledPen(4.0)),
                             QString::fromStdString(cv->zoneName));
        }
        return;
    }

    if (const auto* out = std::get_if<irrigation::core::OutletEntity>(&entity)) {
        const QPointF p = target.toScreen(out->position);
        const QColor headColor = target.mapColor(
            (target.themeMode == irrigation::ui::style::ThemeMode::Dark)
                ? QColor(QStringLiteral("#56A8C7"))
                : QColor(QStringLiteral("#1F6F8B")));
        if (showWettedRadii_ && out->wettedRadius.has_value() &&
            out->wettedRadius->radiusM > 1e-6) {
            const double rPx = out->wettedRadius->radiusM * target.pixelsPerMeter;
            QColor stroke = headColor;
            stroke.setAlpha(highlight ? 210 : 140);
            QColor fill = headColor;
            fill.setAlpha(highlight ? 48 : 26);
            painter.setPen(QPen(highlight ? selColor : stroke,
                                target.scaledPen(1.0),
                                Qt::DashLine));
            painter.setBrush(fill);
            const QRectF arcRect(p.x() - rPx, p.y() - rPx, 2.0 * rPx, 2.0 * rPx);
            const double sweep = out->wettedRadius->includedAngleDeg;
            if (std::abs(sweep) >= 359.999) {
                painter.drawEllipse(arcRect);
            } else {
                const int start16 = static_cast<int>(
                    std::llround(out->wettedRadius->startAngleDeg * 16.0));
                const int span16 = static_cast<int>(std::llround(sweep * 16.0));
                painter.drawPie(arcRect, start16, span16);
            }
        }
        setStyle(headColor, 1.5);
        QColor bodyFill = headColor;
        bodyFill.setAlpha(110);
        painter.setBrush(bodyFill);
        const double rBody = target.scaledPen(4.0);
        painter.drawEllipse(p, rBody, rBody);
        return;
    }

    if (const auto* pump = std::get_if<irrigation::core::PumpEntity>(&entity)) {
        const QPointF p = target.toScreen(pump->position);
        const double r = target.scaledPen(7.0);
        setStyle(QColor(QStringLiteral("#7C3AED")), 1.6);
        painter.drawEllipse(p, r, r);
        QPolygonF tri;
        tri << (p + QPointF(-target.scaledPen(3.0), -target.scaledPen(4.0)))
            << (p + QPointF(-target.scaledPen(3.0), target.scaledPen(4.0)))
            << (p + QPointF(target.scaledPen(5.0), 0));
        painter.drawPolygon(tri);
        return;
    }

    if (const auto* mh = std::get_if<irrigation::core::MiscHydraulicEntity>(&entity)) {
        const QPointF p = target.toScreen(mh->position);
        const double d = target.scaledPen(6.0);
        setStyle(QColor(QStringLiteral("#0D9488")), 1.5);
        QPolygonF diamond;
        diamond << (p + QPointF(0, -d)) << (p + QPointF(d, 0))
                << (p + QPointF(0, d)) << (p + QPointF(-d, 0));
        painter.drawPolygon(diamond);
        return;
    }

    if (const auto* hj = std::get_if<irrigation::core::HydraulicJunctionEntity>(&entity)) {
        // Junction visibility invariant: draw square symbol only while this entity exists.
        const QPointF p = target.toScreen(hj->position);
        const QColor c = target.mapColor(resolveEntityColor(entity, hj->color, pal));
        const double half = target.scaledPen(3.0);
        setStyle(c, 1.3);
        painter.setBrush(c);
        painter.drawRect(QRectF(p.x() - half, p.y() - half, 2.0 * half, 2.0 * half));
        return;
    }

    if (const auto* area = std::get_if<irrigation::core::IrrigationAreaEntity>(&entity)) {
        if (area->vertices.size() < 2) return;
        const QColor c = target.mapColor(toQColor(area->color));
        setStyle(c, std::max(1.2, area->lineWidth));
        painter.setBrush(QColor(c.red(), c.green(), c.blue(), target.allColorsToBlack ? 24 : 48));
        QPolygonF poly;
        poly.reserve(static_cast<int>(area->vertices.size()));
        double sumX = 0.0;
        double sumY = 0.0;
        for (const auto& v : area->vertices) {
            poly.append(target.toScreen(v));
            sumX += v.x;
            sumY += v.y;
        }
        painter.drawPolygon(poly);
        if (!area->name.empty()) {
            const double inv = 1.0 / static_cast<double>(area->vertices.size());
            const QPointF center = target.toScreen({sumX * inv, sumY * inv});
            painter.setPen(target.mapColor(pal.textPrimary));
            painter.drawText(center, QString::fromStdString(area->name));
        }
        return;
    }

    if (const auto* contour = std::get_if<irrigation::core::ContourEntity>(&entity)) {
        if (contour->vertices.size() < 2) return;
        const QColor contourColor = target.mapColor(
            (target.themeMode == irrigation::ui::style::ThemeMode::Dark)
                ? QColor(QStringLiteral("#D99B52"))
                : QColor(QStringLiteral("#92400E")));
        setStyle(contourColor, 1.2);
        QPolygonF poly;
        poly.reserve(static_cast<int>(contour->vertices.size()));
        for (const auto& v : contour->vertices) {
            poly.append(target.toScreen(v));
        }
        painter.drawPolyline(poly);

        double elevDisplay = contour->heightM;
        QString unitSym = QStringLiteral("m");
        if (projectService_) {
            const auto& u = projectService_->currentProject().units;
            elevDisplay = irrigation::core::convertLength(
                contour->heightM, irrigation::core::LengthUnit::Meter, u.distance);
            unitSym = QString::fromStdString(irrigation::core::lengthUnitSymbol(u.distance));
        }
        const std::size_t midIdx = contour->vertices.size() / 2;
        const QPointF labelPt = target.toScreen(contour->vertices[midIdx]) +
                                QPointF(target.scaledPen(4.0), -target.scaledPen(4.0));
        painter.setPen(highlight ? selColor : contourColor);
        painter.drawText(labelPt,
                         QStringLiteral("%1 %2").arg(formatNumber(elevDisplay, 2)).arg(unitSym));
        return;
    }

    if (const auto* spot = std::get_if<irrigation::core::SpotHeightEntity>(&entity)) {
        const QPointF p = target.toScreen(spot->position);
        const QColor spotColor = target.mapColor(
            (target.themeMode == irrigation::ui::style::ThemeMode::Dark)
                ? QColor(QStringLiteral("#E5A95C"))
                : QColor(QStringLiteral("#B45309")));
        const double arm = target.scaledPen(5.0);
        setStyle(spotColor, 1.4);
        painter.drawLine(p + QPointF(-arm, 0), p + QPointF(arm, 0));
        painter.drawLine(p + QPointF(0, -arm), p + QPointF(0, arm));

        double elevDisplay = spot->heightM;
        QString unitSym = QStringLiteral("m");
        if (projectService_) {
            const auto& u = projectService_->currentProject().units;
            elevDisplay = irrigation::core::convertLength(
                spot->heightM, irrigation::core::LengthUnit::Meter, u.distance);
            unitSym = QString::fromStdString(irrigation::core::lengthUnitSymbol(u.distance));
        }
        painter.setPen(highlight ? selColor : spotColor);
        painter.drawText(p + QPointF(target.scaledPen(7.0), target.scaledPen(4.0)),
                         QStringLiteral("%1 %2").arg(formatNumber(elevDisplay, 2)).arg(unitSym));
        return;
    }

    if (const auto* wire = std::get_if<irrigation::core::WireEntity>(&entity)) {
        if (!projectService_) return;
        const auto& proj = projectService_->currentProject();
        const auto pA = nodeWorldPosition(proj, wire->startNodeId);
        const auto pB = nodeWorldPosition(proj, wire->endNodeId);
        if (!pA.has_value() || !pB.has_value()) return;
        setStyle(QColor(QStringLiteral("#DC2626")), 1.2, Qt::DashLine);
        painter.drawLine(target.toScreen(*pA), target.toScreen(*pB));
        return;
    }

    if (const auto* ctrl = std::get_if<irrigation::core::ControllerEntity>(&entity)) {
        const QPointF p = target.toScreen(ctrl->position);
        const double sx = target.scaledPen(6.0);
        const double sy = target.scaledPen(5.0);
        setStyle(QColor(QStringLiteral("#DC2626")), 1.5);
        painter.drawRoundedRect(QRectF(p.x() - sx, p.y() - sy, 2.0 * sx, 2.0 * sy),
                                target.scaledPen(2.0),
                                target.scaledPen(2.0));
        return;
    }

    if (const auto* light = std::get_if<irrigation::core::LightEntity>(&entity)) {
        const QPointF p = target.toScreen(light->position);
        const double r = target.scaledPen(4.5);
        setStyle(QColor(QStringLiteral("#EAB308")), 1.4);
        painter.drawEllipse(p, r, r);
        return;
    }

    if (const auto* me = std::get_if<irrigation::core::MiscElectricalEntity>(&entity)) {
        const QPointF p = target.toScreen(me->position);
        setStyle(QColor(QStringLiteral("#DC2626")), 1.4);
        QPolygonF tri;
        tri << (p + QPointF(0, -target.scaledPen(5.0)))
            << (p + QPointF(target.scaledPen(5.0), target.scaledPen(4.0)))
            << (p + QPointF(-target.scaledPen(5.0), target.scaledPen(4.0)));
        painter.drawPolygon(tri);
        return;
    }

    if (const auto* ej = std::get_if<irrigation::core::ElectricalJunctionEntity>(&entity)) {
        const QPointF p = target.toScreen(ej->position);
        const double r = target.scaledPen(2.5);
        setStyle(QColor(QStringLiteral("#DC2626")), 1.3);
        painter.drawEllipse(p, r, r);
        return;
    }

    if (const auto* raster = std::get_if<irrigation::core::RasterImageEntity>(&entity)) {
        if (!raster->showBorder && !raster->showImage) {
            return;
        }
        if (raster->widthM <= 0.0 || raster->heightM <= 0.0) {
            return;
        }

        // Core rotates the image rectangle about its origin (lower-left
        // corner); the centre is therefore the rotated half-diagonal.
        const double rotRad = raster->rotationDeg * kPi / 180.0;
        const double halfW = raster->widthM * 0.5;
        const double halfH = raster->heightM * 0.5;
        const irrigation::core::Point2D centerWorld{
            raster->origin.x + halfW * std::cos(rotRad) - halfH * std::sin(rotRad),
            raster->origin.y + halfW * std::sin(rotRad) + halfH * std::cos(rotRad)};
        const QPointF centerScreen = target.toScreen(centerWorld);
        const double wPx = raster->widthM * target.pixelsPerMeter;
        const double hPx = raster->heightM * target.pixelsPerMeter;
        const QRectF localRect(-wPx * 0.5, -hPx * 0.5, wPx, hPx);

        painter.save();
        painter.translate(centerScreen);
        if (std::abs(raster->rotationDeg) > 1e-9) {
            // World rotation is CCW; screen Y points down.
            painter.rotate(-raster->rotationDeg);
        }

        bool imageMissing = false;
        if (raster->showImage) {
            const QString resolvedPath = resolvedRasterPath(*raster);
            const bool trusted = isRasterPathTrusted(resolvedPath);
            const QImage img = trusted ? loadCachedRasterImage(resolvedPath) : QImage();
            if (!img.isNull()) {
                painter.save();
                if (raster->flipHorizontal || raster->flipVertical) {
                    painter.scale(raster->flipHorizontal ? -1.0 : 1.0,
                                  raster->flipVertical ? -1.0 : 1.0);
                }
                painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
                painter.drawImage(localRect, img);
                painter.restore();
            } else {
                imageMissing = true;
                setStyle(pal.textMuted, 1.0, Qt::DashLine);
                painter.drawRect(localRect);
                painter.drawLine(localRect.topLeft(), localRect.bottomRight());
                painter.drawLine(localRect.topRight(), localRect.bottomLeft());
                if (wPx >= 48.0 && hPx >= 24.0) {
                    const QString rawName =
                        QFileInfo(QString::fromUtf8(raster->filePath)).fileName();
                    QString label;
                    if (rawName.isEmpty()) {
                        label = QStringLiteral("Missing Image");
                    } else if (!trusted) {
                        label = tr("Not loaded (outside project folder): %1\n"
                                   "Open Properties and press OK to load it.")
                                    .arg(rawName);
                    } else {
                        label = QStringLiteral("Missing: %1").arg(rawName);
                    }
                    painter.setPen(target.mapColor(pal.textMuted));
                    painter.drawText(localRect.adjusted(4.0, 4.0, -4.0, -4.0),
                                     Qt::AlignCenter | Qt::TextWordWrap,
                                     label);
                }
            }
        }

        if (raster->showBorder && (!imageMissing || highlight)) {
            setStyle(pal.textMuted, 1.0, imageMissing ? Qt::DashLine : Qt::SolidLine);
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(localRect);
        }

        painter.restore();
    }
}

void PlanViewportWidget::drawSelectionGrips(
    QPainter& painter,
    const irrigation::core::EntityVariant& entity,
    const ViewportPalette& pal) const {
    painter.setPen(QPen(pal.selectionStroke, 1.0));
    painter.setBrush(Qt::white);

    auto drawGrip = [&](const irrigation::core::Point2D& wp) {
        const QPointF sp = worldToScreen(wp);
        painter.drawRect(QRectF(sp.x() - 3.0, sp.y() - 3.0, 6.0, 6.0));
    };

    if (const auto* prim = std::get_if<irrigation::core::GeometricPrimitiveEntity>(&entity)) {
        for (const auto& pt : prim->points) {
            drawGrip(pt);
        }
    } else if (const auto* ws = std::get_if<irrigation::core::WaterSupplyEntity>(&entity)) {
        drawGrip(ws->position);
    } else if (const auto* cv = std::get_if<irrigation::core::ControlValveEntity>(&entity)) {
        drawGrip(cv->position);
    } else if (const auto* out = std::get_if<irrigation::core::OutletEntity>(&entity)) {
        drawGrip(out->position);
    } else if (const auto* p = std::get_if<irrigation::core::PumpEntity>(&entity)) {
        drawGrip(p->position);
    } else if (const auto* mh = std::get_if<irrigation::core::MiscHydraulicEntity>(&entity)) {
        drawGrip(mh->position);
    } else if (const auto* hj = std::get_if<irrigation::core::HydraulicJunctionEntity>(&entity)) {
        drawGrip(hj->position);
    } else if (const auto* ctrl = std::get_if<irrigation::core::ControllerEntity>(&entity)) {
        drawGrip(ctrl->position);
    } else if (const auto* lt = std::get_if<irrigation::core::LightEntity>(&entity)) {
        drawGrip(lt->position);
    } else if (const auto* me = std::get_if<irrigation::core::MiscElectricalEntity>(&entity)) {
        drawGrip(me->position);
    } else if (const auto* ej = std::get_if<irrigation::core::ElectricalJunctionEntity>(&entity)) {
        drawGrip(ej->position);
    } else if (const auto* area = std::get_if<irrigation::core::IrrigationAreaEntity>(&entity)) {
        for (const auto& v : area->vertices) {
            drawGrip(v);
        }
    } else if (const auto* contour = std::get_if<irrigation::core::ContourEntity>(&entity)) {
        for (const auto& v : contour->vertices) {
            drawGrip(v);
        }
    } else if (const auto* tape = std::get_if<irrigation::core::TapeEntity>(&entity)) {
        for (const auto& v : tape->vertices) {
            drawGrip(v);
        }
    } else if (const auto* spot = std::get_if<irrigation::core::SpotHeightEntity>(&entity)) {
        drawGrip(spot->position);
    }
}

void PlanViewportWidget::drawDraftRubberband(QPainter& painter, const ViewportPalette& pal) const {
    if (draftPoints_.empty()) {
        return;
    }

    QPen rbPen(pal.accent, 1.5, Qt::DashLine);
    painter.setPen(rbPen);
    painter.setBrush(Qt::NoBrush);

    switch (activeTool_) {
        case PlanTool::SingleLine:
        case PlanTool::PlacePipe:
        case PlanTool::PlaceSprayline:
        case PlanTool::PlaceWire:
        case PlanTool::DimensionRadial:
        case PlanTool::DimensionDiameter:
        case PlanTool::DimensionOrdinate: {
            painter.drawLine(worldToScreen(draftPoints_[0]), worldToScreen(cursorWorld_));
            break;
        }
        case PlanTool::Polyline:
        case PlanTool::DoubleLine:
        case PlanTool::ContinuousLine:
        case PlanTool::BezierContinuous:
        case PlanTool::Spline:
        case PlanTool::DimensionLeader:
        case PlanTool::DimensionDatum:
        case PlanTool::PlaceTape:
        case PlanTool::DrawContour: {
            QPolygonF poly;
            for (const auto& pt : draftPoints_) {
                poly.append(worldToScreen(pt));
            }
            poly.append(worldToScreen(cursorWorld_));
            painter.drawPolyline(poly);
            break;
        }
        case PlanTool::DrawIrrigationArea:
        case PlanTool::ShowFlowLasso:
        case PlanTool::SelectLasso:
        case PlanTool::PolygonIrregular:
        case PlanTool::HatchBoundary:
        case PlanTool::FillBoundary: {
            QPolygonF poly;
            for (const auto& pt : draftPoints_) {
                poly.append(worldToScreen(pt));
            }
            poly.append(worldToScreen(cursorWorld_));
            if (activeTool_ == PlanTool::ShowFlowLasso || activeTool_ == PlanTool::SelectLasso) {
                painter.setPen(QPen(pal.crossingStroke, 1.5, Qt::DashLine));
                painter.setBrush(pal.crossingFill);
            } else {
                painter.setBrush(pal.accentFill);
            }
            if (poly.size() >= 3) {
                painter.drawPolygon(poly);
            } else {
                painter.drawPolyline(poly);
            }
            break;
        }
        case PlanTool::Rectangle2Point:
        case PlanTool::ZoomWindow:
        case PlanTool::SelectWindow:
        case PlanTool::SelectCrossing: {
            const QPointF a = worldToScreen(draftPoints_[0]);
            const QPointF b = worldToScreen(cursorWorld_);
            const QRectF r = QRectF(a, b).normalized();
            if (activeTool_ == PlanTool::SelectCrossing) {
                painter.setPen(QPen(pal.crossingStroke, 1.5, Qt::DashLine));
                painter.setBrush(pal.crossingFill);
            } else {
                painter.setBrush(pal.accentFill);
            }
            painter.drawRect(r);
            break;
        }
        case PlanTool::Rectangle3Point: {
            if (draftPoints_.size() == 1) {
                painter.drawLine(worldToScreen(draftPoints_[0]), worldToScreen(cursorWorld_));
            } else if (draftPoints_.size() == 2) {
                const auto preview = irrigation::core::makeRectangle3Point(
                    draftPoints_[0], draftPoints_[1], cursorWorld_);
                QPolygonF poly;
                for (const auto& pt : preview.points) {
                    poly.append(worldToScreen(pt));
                }
                if (poly.size() >= 3) {
                    painter.setBrush(pal.accentFill);
                    painter.drawPolygon(poly);
                }
            }
            break;
        }
        case PlanTool::PolygonCenter: {
            const auto center = draftPoints_[0];
            double r = distance2D(center, cursorWorld_);
            const double rot = angleDeg2D(center, cursorWorld_);
            if (r > 1e-6) {
                if (polygonCircumscribe_) {
                    const double c = std::cos(kPi / static_cast<double>(std::max(3, polygonSides_)));
                    if (std::abs(c) > 1e-6) r /= c;
                }
                const auto preview = irrigation::core::makeRegularPolygon(
                    center, r, polygonSides_, rot);
                QPolygonF poly;
                for (const auto& pt : preview.points) {
                    poly.append(worldToScreen(pt));
                }
                painter.setBrush(pal.accentFill);
                painter.drawPolygon(poly);
            }
            break;
        }
        case PlanTool::PolygonSide: {
            if (draftPoints_.size() == 1) {
                painter.drawLine(worldToScreen(draftPoints_[0]), worldToScreen(cursorWorld_));
            } else if (draftPoints_.size() == 2) {
                irrigation::core::Point2D center;
                double radius = 0.0;
                double rotDeg = 0.0;
                if (computePolygonFromSide(draftPoints_[0], draftPoints_[1], cursorWorld_,
                                           polygonSides_, center, radius, rotDeg)) {
                    const auto preview = irrigation::core::makeRegularPolygon(
                        center, radius, polygonSides_, rotDeg);
                    QPolygonF poly;
                    for (const auto& pt : preview.points) {
                        poly.append(worldToScreen(pt));
                    }
                    painter.setBrush(pal.accentFill);
                    painter.drawPolygon(poly);
                }
            }
            break;
        }
        case PlanTool::Circle: {
            const QPointF c = worldToScreen(draftPoints_[0]);
            const double rPx = distance2D(draftPoints_[0], cursorWorld_) * pixelsPerMeter_;
            painter.setBrush(pal.accentFill);
            painter.drawEllipse(c, rPx, rPx);
            break;
        }
        case PlanTool::CircleDiameter: {
            const irrigation::core::Point2D center{
                0.5 * (draftPoints_[0].x + cursorWorld_.x),
                0.5 * (draftPoints_[0].y + cursorWorld_.y)};
            const double rPx = 0.5 * distance2D(draftPoints_[0], cursorWorld_) * pixelsPerMeter_;
            painter.setBrush(pal.accentFill);
            painter.drawEllipse(worldToScreen(center), rPx, rPx);
            break;
        }
        case PlanTool::Circle3Point: {
            if (draftPoints_.size() == 1) {
                painter.drawLine(worldToScreen(draftPoints_[0]), worldToScreen(cursorWorld_));
            } else if (draftPoints_.size() == 2) {
                irrigation::core::Point2D center;
                double radius = 0.0;
                double s = 0.0;
                double sw = 0.0;
                if (computeArcFrom3Points(draftPoints_[0], draftPoints_[1], cursorWorld_,
                                          center, radius, s, sw)) {
                    const double rPx = radius * pixelsPerMeter_;
                    painter.setBrush(pal.accentFill);
                    painter.drawEllipse(worldToScreen(center), rPx, rPx);
                }
            }
            break;
        }
        case PlanTool::Ellipse:
        case PlanTool::ArcElliptical: {
            if (draftPoints_.size() == 1) {
                painter.drawLine(worldToScreen(draftPoints_[0]), worldToScreen(cursorWorld_));
            } else if (draftPoints_.size() >= 2) {
                irrigation::core::Point2D center;
                double rx = 0.0;
                double ry = 0.0;
                double rotDeg = 0.0;
                const auto& ryHint = (draftPoints_.size() == 2) ? cursorWorld_ : draftPoints_[2];
                if (computeEllipseFrom3Points(draftPoints_[0], draftPoints_[1], ryHint,
                                              center, rx, ry, rotDeg)) {
                    painter.save();
                    painter.translate(worldToScreen(center));
                    painter.rotate(-rotDeg);
                    if (activeTool_ == PlanTool::Ellipse) {
                        painter.setBrush(pal.accentFill);
                    }
                    painter.drawEllipse(QPointF(0, 0), rx * pixelsPerMeter_, ry * pixelsPerMeter_);
                    painter.restore();
                }
            }
            break;
        }
        case PlanTool::Arc:
        case PlanTool::ArcStartMidEnd: {
            if (draftPoints_.size() == 1) {
                painter.drawLine(worldToScreen(draftPoints_[0]), worldToScreen(cursorWorld_));
            } else if (draftPoints_.size() == 2) {
                irrigation::core::Point2D center;
                double radius = 0.0;
                double startDeg = 0.0;
                double spanDeg = 0.0;
                if (computeArcFrom3Points(draftPoints_[0], draftPoints_[1], cursorWorld_,
                                          center, radius, startDeg, spanDeg)) {
                    const QPointF c = worldToScreen(center);
                    const double rPx = radius * pixelsPerMeter_;
                    painter.drawArc(QRectF(c.x() - rPx, c.y() - rPx, 2.0 * rPx, 2.0 * rPx),
                                    static_cast<int>(std::llround(startDeg * 16.0)),
                                    static_cast<int>(std::llround(spanDeg * 16.0)));
                } else {
                    painter.drawLine(worldToScreen(draftPoints_[0]), worldToScreen(draftPoints_[1]));
                    painter.drawLine(worldToScreen(draftPoints_[1]), worldToScreen(cursorWorld_));
                }
            }
            break;
        }
        case PlanTool::ArcCenterStartEnd: {
            if (draftPoints_.size() == 1) {
                painter.drawLine(worldToScreen(draftPoints_[0]), worldToScreen(cursorWorld_));
            } else if (draftPoints_.size() == 2) {
                const auto center = draftPoints_[0];
                const double r = distance2D(center, draftPoints_[1]);
                const double startDeg = angleDeg2D(center, draftPoints_[1]);
                const double endDeg = angleDeg2D(center, cursorWorld_);
                const double sweep = normalizeAngle360(endDeg - startDeg);
                const QPointF c = worldToScreen(center);
                const double rPx = r * pixelsPerMeter_;
                painter.drawArc(QRectF(c.x() - rPx, c.y() - rPx, 2.0 * rPx, 2.0 * rPx),
                                static_cast<int>(std::llround(startDeg * 16.0)),
                                static_cast<int>(std::llround(sweep * 16.0)));
            }
            break;
        }
        case PlanTool::BezierSingle: {
            if (draftPoints_.size() == 1) {
                painter.drawLine(worldToScreen(draftPoints_[0]), worldToScreen(cursorWorld_));
            } else if (draftPoints_.size() == 2) {
                QPainterPath path(worldToScreen(draftPoints_[0]));
                path.quadTo(worldToScreen(cursorWorld_), worldToScreen(draftPoints_[1]));
                painter.drawPath(path);
            } else if (draftPoints_.size() == 3) {
                QPainterPath path(worldToScreen(draftPoints_[0]));
                path.cubicTo(worldToScreen(draftPoints_[2]),
                             worldToScreen(cursorWorld_),
                             worldToScreen(draftPoints_[1]));
                painter.drawPath(path);
            }
            break;
        }
        case PlanTool::DimensionLinear:
        case PlanTool::DimensionAngular: {
            QPolygonF poly;
            for (const auto& pt : draftPoints_) {
                poly.append(worldToScreen(pt));
            }
            poly.append(worldToScreen(cursorWorld_));
            painter.drawPolyline(poly);
            break;
        }
        default:
            break;
    }
}

void PlanViewportWidget::drawSelectionBox(QPainter& painter, const ViewportPalette& pal) const {
    const QRectF r = QRectF(selectBoxStartScreen_, selectBoxEndScreen_).normalized();
    const bool isCrossing = (selectBoxEndScreen_.x() < selectBoxStartScreen_.x());
    QPen pen(isCrossing ? pal.crossingStroke : pal.selectionStroke,
             1.2,
             isCrossing ? Qt::DashLine : Qt::SolidLine);
    painter.setPen(pen);
    painter.setBrush(isCrossing ? pal.crossingFill : pal.selectionFill);
    painter.drawRect(r);
}

void PlanViewportWidget::drawOrthoGuide(QPainter& painter, const ViewportPalette& pal) const {
    if (!effectiveOrtho() || draftPoints_.empty() ||
        activeTool_ == PlanTool::Select || activeTool_ == PlanTool::Pan) {
        return;
    }
    double orthoAngle = 0.0;
    if (projectService_) {
        orthoAngle = projectService_->currentProject().workspace.orthoAngleDeg;
    }
    const double rad = orthoAngle * kPi / 180.0;
    const auto bounds = currentViewBounds();
    const double reach = std::hypot(bounds.width(), bounds.height());
    const auto& anchor = draftPoints_.back();

    QPen guidePen(pal.textMuted, 0.8, Qt::DotLine);
    painter.setPen(guidePen);
    painter.drawLine(
        worldToScreen({anchor.x - std::cos(rad) * reach, anchor.y - std::sin(rad) * reach}),
        worldToScreen({anchor.x + std::cos(rad) * reach, anchor.y + std::sin(rad) * reach}));
    painter.drawLine(
        worldToScreen({anchor.x + std::sin(rad) * reach, anchor.y - std::cos(rad) * reach}),
        worldToScreen({anchor.x - std::sin(rad) * reach, anchor.y + std::cos(rad) * reach}));
}

void PlanViewportWidget::drawCircularCursor(QPainter& painter, const ViewportPalette& pal) const {
    if (circularCursorRadiusM_ <= 1e-6) {
        return;
    }
    if (defaultSnapBehavior_ == irrigation::core::DefaultSnapBehavior::SnapToGrid) {
        return;
    }
    const QPointF p = worldToScreen(cursorWorld_);
    const double rPx = circularCursorRadiusM_ * pixelsPerMeter_;
    painter.setPen(QPen(pal.accent, 1.0, Qt::DashDotLine));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(p, rPx, rPx);
}

void PlanViewportWidget::drawCrosshairCursor(QPainter& painter, const ViewportPalette& pal) const {
    if (!fullCrosshairs_ && !hasCustomCrosshairColor_) {
        return;
    }
    const QColor chColor = hasCustomCrosshairColor_ ? crosshairColor_ : pal.textMuted;
    const QPointF p = worldToScreen(cursorWorld_);
    painter.save();
    painter.setPen(QPen(chColor, 1.0, Qt::SolidLine));
    if (fullCrosshairs_) {
        painter.drawLine(QPointF(0.0, p.y()), QPointF(static_cast<double>(width()), p.y()));
        painter.drawLine(QPointF(p.x(), 0.0), QPointF(p.x(), static_cast<double>(height())));
    } else {
        constexpr double kSmallArm = 8.0;
        painter.drawLine(p + QPointF(-kSmallArm, 0.0), p + QPointF(kSmallArm, 0.0));
        painter.drawLine(p + QPointF(0.0, -kSmallArm), p + QPointF(0.0, kSmallArm));
    }
    painter.restore();
}

void PlanViewportWidget::drawSnapAperture(QPainter& painter, const ViewportPalette& pal) const {
    if (!showSnapAperture_) {
        return;
    }
    const QPointF p = worldToScreen(cursorWorld_);
    const double tolPx = std::clamp(effectiveSnapToleranceM() * pixelsPerMeter_, 6.0, 60.0);
    painter.save();
    painter.setPen(QPen(pal.snapStroke, 1.0, Qt::DotLine));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(p, tolPx, tolPx);
    painter.restore();
}

void PlanViewportWidget::drawSnapReticle(QPainter& painter, const ViewportPalette& pal) const {
    if (!showSnapPreview_ || !lastSnap_.found ||
        activeTool_ == PlanTool::Select ||
        activeTool_ == PlanTool::Pan ||
        activeTool_ == PlanTool::DynamicPan) {
        return;
    }
    const QPointF p = worldToScreen(lastSnap_.point);
    const QColor badgeColor = snapPreviewColor_.isValid() ? snapPreviewColor_ : pal.snapStroke;
    painter.setPen(QPen(badgeColor, 1.8));
    painter.setBrush(Qt::NoBrush);
    const double s = 6.0;

    switch (lastSnap_.mode) {
        case irrigation::core::SnapMode::Endpoint:
            painter.drawRect(QRectF(p.x() - s, p.y() - s, 2.0 * s, 2.0 * s));
            break;
        case irrigation::core::SnapMode::Midpoint: {
            QPolygonF tri;
            tri << (p + QPointF(0, -s)) << (p + QPointF(s, s)) << (p + QPointF(-s, s));
            painter.drawPolygon(tri);
            break;
        }
        case irrigation::core::SnapMode::Center:
            painter.drawEllipse(p, s, s);
            break;
        case irrigation::core::SnapMode::Intersection:
            painter.drawLine(p + QPointF(-s, -s), p + QPointF(s, s));
            painter.drawLine(p + QPointF(-s, s), p + QPointF(s, -s));
            break;
        case irrigation::core::SnapMode::Quadrant: {
            QPolygonF d;
            d << (p + QPointF(0, -s)) << (p + QPointF(s, 0))
              << (p + QPointF(0, s)) << (p + QPointF(-s, 0));
            painter.drawPolygon(d);
            break;
        }
        default:
            painter.drawEllipse(p, s * 0.85, s * 0.85);
            painter.drawLine(p + QPointF(-s, 0), p + QPointF(s, 0));
            painter.drawLine(p + QPointF(0, -s), p + QPointF(0, s));
            break;
    }

    painter.drawText(p + QPointF(s + 4.0, -s), snapModeLabel(lastSnap_.mode));
}

void PlanViewportWidget::drawConnectivityMarks(
    QPainter& painter,
    const RenderTarget& target) const {
    if (connectivityMarks_.empty()) {
        return;
    }
    const QColor markRed = target.mapColor(QColor(QStringLiteral("#DC2828")));
    QColor fillRed = markRed;
    fillRed.setAlpha(40);

    painter.save();
    painter.setPen(QPen(markRed, target.scaledPen(2.2)));
    painter.setBrush(fillRed);

    const double radius = target.scaledPen(10.0);
    const double d = radius * 0.70710678;

    for (const auto& worldPt : connectivityMarks_) {
        if (!isFinitePoint(worldPt)) {
            continue;
        }
        const QPointF p = target.toScreen(worldPt);
        painter.drawEllipse(p, radius, radius);
        painter.drawLine(p + QPointF(-d, -d), p + QPointF(d, d));
        painter.drawLine(p + QPointF(-d, d), p + QPointF(d, -d));
    }
    painter.restore();
}

void PlanViewportWidget::drawPressureLimitMarkers(
    QPainter& painter,
    const RenderTarget& target) const {
    if (pressureLimitMarkers_.empty()) {
        return;
    }
    if (projectService_ && !pressureLimitMarkerSettings_.targetLayer.empty()) {
        for (const auto& layer : projectService_->currentProject().layers) {
            if (layer.name == pressureLimitMarkerSettings_.targetLayer) {
                if (!layer.show || (target.printing && !layer.print)) {
                    return;
                }
                break;
            }
        }
    }

    const QColor minColor = target.mapColor(toQColor(pressureLimitMarkerSettings_.minMarkerColor));
    const QColor maxColor = target.mapColor(toQColor(pressureLimitMarkerSettings_.maxMarkerColor));
    const QColor bgColor = target.allColorsToBlack
                               ? Qt::white
                               : toQColor(pressureLimitMarkerSettings_.backgroundColor);

    painter.save();
    QFont markerFont = painter.font();
    markerFont.setPointSizeF(std::max(7.5, markerFont.pointSizeF() - 0.5));
    markerFont.setBold(true);
    painter.setFont(markerFont);
    const QFontMetricsF fm(markerFont);

    for (const auto& marker : pressureLimitMarkers_) {
        if (!isFinitePoint(marker.position)) {
            continue;
        }
        const QPointF anchor = target.toScreen(marker.position);
        const QColor accent = marker.isMaxPressure ? maxColor : minColor;

        QString text = QString::fromStdString(marker.formattedLabel);
        if (text.isEmpty()) {
            text = QStringLiteral("%1 %2")
                       .arg(marker.isMaxPressure ? QStringLiteral("MAX") : QStringLiteral("MIN"))
                       .arg(formatNumber(marker.pressureM, 1));
        }

        const double padX = target.scaledPen(5.0);
        const double padY = target.scaledPen(3.0);
        const QRectF textRect = fm.boundingRect(text).adjusted(-padX, -padY, padX, padY);
        const double x = anchor.x() + target.scaledPen(10.0);
        const double gap = target.scaledPen(6.0);
        const double y = marker.isMaxPressure
                             ? (anchor.y() - textRect.height() - gap)
                             : (anchor.y() + gap);
        const QRectF boxRect(x, y, textRect.width(), textRect.height());

        const QPointF leaderTarget = marker.isMaxPressure
                                         ? QPointF(boxRect.left(), boxRect.bottom())
                                         : QPointF(boxRect.left(), boxRect.top());
        // Black tethering leader line behind the pressure-gauge symbol (GUI_LAYOUT_AND_TOOLBARS 2.5).
        painter.setPen(QPen(target.mapColor(Qt::black), target.scaledPen(1.2)));
        painter.drawLine(anchor, leaderTarget);
        // Pressure-gauge circular symbol at anchor (dark blue = Min, dark red/maroon = Max).
        const int sz = std::clamp(pressureLimitMarkerSettings_.symbolSize, 1, 10);
        const double gaugeR = target.scaledPen(2.0 + 0.5 * static_cast<double>(sz));
        painter.setPen(QPen(accent, target.scaledPen(1.5)));
        painter.setBrush(target.allColorsToBlack ? Qt::white : QColor(255, 255, 255, 240));
        painter.drawEllipse(anchor, gaugeR, gaugeR);
        painter.drawLine(anchor, anchor + QPointF(gaugeR * 0.65, -gaugeR * 0.65));

        painter.setBrush(pressureLimitMarkerSettings_.fillBackground
                             ? QBrush(bgColor)
                             : QBrush(Qt::NoBrush));
        painter.setPen(pressureLimitMarkerSettings_.showBorder
                           ? QPen(accent, target.scaledPen(1.5))
                           : QPen(Qt::NoPen));
        painter.drawRoundedRect(boxRect, target.scaledPen(2.0), target.scaledPen(2.0));

        painter.setPen(accent);
        painter.drawText(boxRect, Qt::AlignCenter, text);
    }
    painter.restore();
}

void PlanViewportWidget::drawPlotLayoutOverlay(
    QPainter& painter,
    const QRectF& paperRect,
    const irrigation::core::PlotLayoutInstance& plotLayout,
    const irrigation::core::PrintExportOptions& options,
    double penScale) const {
    const auto paperDims = irrigation::core::paperDimensionsMm(
        plotLayout.paperSize, plotLayout.orientation);
    const double pwMm = (paperDims.widthMm > 1e-3) ? paperDims.widthMm : 420.0;
    const double phMm = (paperDims.heightMm > 1e-3) ? paperDims.heightMm : 297.0;

    auto mmToRect = [&](const irrigation::core::PlotRectMm& r) -> QRectF {
        const double sx = paperRect.width() / pwMm;
        const double sy = paperRect.height() / phMm;
        // Paper origin bottom-left -> Qt top-left
        const double left = paperRect.left() + r.xMm * sx;
        const double top = paperRect.bottom() - (r.yMm + r.heightMm) * sy;
        return QRectF(left, top, r.widthMm * sx, r.heightMm * sy);
    };

    const QColor borderColor = options.allColorsToBlack
                                   ? Qt::black
                                   : QColor(QStringLiteral("#1E2833"));

    painter.save();
    painter.setPen(QPen(borderColor, 1.4 * penScale));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(paperRect);

    const auto& tpl = plotLayout.resolvedTemplate;
    if (tpl.keepFills) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::white);
        for (const auto& fillMm : tpl.maskingFillsMm) {
            if (fillMm.widthMm > 0.0 && fillMm.heightMm > 0.0) {
                painter.drawRect(mmToRect(fillMm));
            }
        }
    }

    if (tpl.activeAreaMm.widthMm > 0.0 && tpl.activeAreaMm.heightMm > 0.0) {
        painter.setPen(QPen(borderColor, 1.1 * penScale));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(mmToRect(tpl.activeAreaMm));
    }

    irrigation::core::PlotContext ctx;
    ctx.printScaleDenominator = plotLayout.printScaleDenominator > 0.0
                                    ? plotLayout.printScaleDenominator
                                    : options.printScaleDenominator;
    ctx.currentDateIso = QDate::currentDate().toString(Qt::ISODate).toStdString();
    if (projectService_) {
        ctx.projectFileName = projectService_->sessionState().displayName;
    }

    // Title block fields
    QFont titleFont = painter.font();
    titleFont.setFamily(QStringLiteral("Sans Serif"));
    for (const auto& field : tpl.titleBlockFields) {
        if (field.boundsMm.widthMm <= 0.0 || field.boundsMm.heightMm <= 0.0) {
            continue;
        }
        const QRectF fr = mmToRect(field.boundsMm);
        painter.setPen(QPen(borderColor, 0.8 * penScale));
        painter.setBrush(QColor(255, 255, 255, 235));
        painter.drawRect(fr);

        std::string resolved = field.templateText;
        if (projectService_) {
            resolved = irrigation::core::evaluateTitleBlockTemplate(
                field.templateText, projectService_->currentProject(), ctx);
        }
        const double pxH = std::max(
            6.0 * penScale,
            (field.fontHeightMm > 0.0 ? field.fontHeightMm : 3.5) * (paperRect.height() / phMm));
        titleFont.setPixelSize(std::max(1, static_cast<int>(std::llround(pxH))));
        painter.setFont(titleFont);
        painter.setPen(borderColor);
        painter.drawText(fr.adjusted(2.0 * penScale, 1.0 * penScale, -2.0 * penScale, -1.0 * penScale),
                         Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap,
                         QString::fromStdString(resolved));
    }

    // Legends
    QFont legFont = painter.font();
    legFont.setPixelSize(std::max(1, static_cast<int>(std::llround(8.0 * penScale))));
    const QFontMetricsF fm(legFont);

    for (const auto& leg : tpl.legends) {
        if (leg.boundsMm.widthMm <= 0.0 || leg.boundsMm.heightMm <= 0.0) {
            continue;
        }
        const QRectF lr = mmToRect(leg.boundsMm);
        painter.setPen(QPen(borderColor, 0.9 * penScale));
        painter.setBrush(QColor(255, 255, 255, 240));
        painter.drawRect(lr);

        QFont headerFont = legFont;
        headerFont.setBold(true);
        painter.setFont(headerFont);
        painter.setPen(borderColor);
        const double pad = 4.0 * penScale;
        const double headerH = fm.height() + 4.0 * penScale;
        const QRectF headerRect(lr.left() + pad, lr.top() + pad * 0.5,
                                std::max(1.0, lr.width() - 2.0 * pad), headerH);
        painter.drawText(headerRect,
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QString::fromStdString(leg.title.empty() ? "Legend" : leg.title));

        std::vector<irrigation::core::LegendEntry> entries;
        if (leg.kind == irrigation::core::LegendKind::Pipe ||
            leg.kind == irrigation::core::LegendKind::Combined) {
            entries.insert(entries.end(),
                           plotLayout.pipeLegendEntries.begin(),
                           plotLayout.pipeLegendEntries.end());
        }
        if (leg.kind == irrigation::core::LegendKind::Symbol ||
            leg.kind == irrigation::core::LegendKind::Combined) {
            entries.insert(entries.end(),
                           plotLayout.symbolLegendEntries.begin(),
                           plotLayout.symbolLegendEntries.end());
        }

        painter.setFont(legFont);
        const double spacingFactor = std::clamp(leg.betweenLineSpacingPct / 100.0, 0.8, 3.0);
        const double rowH = std::max(10.0 * penScale, fm.height() * spacingFactor);
        double y = headerRect.bottom() + 2.0 * penScale;
        const double swatchW = 18.0 * penScale;

        for (const auto& entry : entries) {
            if (y + rowH > lr.bottom() - 2.0 * penScale) {
                break;
            }
            const QColor entryColor = options.allColorsToBlack
                                          ? Qt::black
                                          : toQColor(entry.color);
            const double midY = y + rowH * 0.5;
            if (entry.isPipe) {
                Qt::PenStyle ps = Qt::SolidLine;
                if (entry.lineType == 2) ps = Qt::DashLine;
                else if (entry.lineType == 3) ps = Qt::DotLine;
                painter.setPen(QPen(entryColor, 1.8 * penScale, ps));
                painter.drawLine(QPointF(lr.left() + pad, midY),
                                 QPointF(lr.left() + pad + swatchW, midY));
            } else {
                const double r = 3.5 * penScale;
                painter.setPen(QPen(entryColor, 1.2 * penScale));
                painter.setBrush(QColor(entryColor.red(), entryColor.green(), entryColor.blue(), 120));
                painter.drawEllipse(QPointF(lr.left() + pad + swatchW * 0.5, midY), r, r);
            }

            QString txt = QString::fromStdString(entry.label);
            if (!entry.detail.empty()) {
                txt += QStringLiteral("  ") + QString::fromStdString(entry.detail);
            }
            const QRectF textRect(lr.left() + pad + swatchW + 4.0 * penScale,
                                  y,
                                  std::max(1.0, lr.width() - 2.0 * pad - swatchW - 4.0 * penScale),
                                  rowH);
            painter.setPen(borderColor);
            painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, txt);
            y += rowH;
        }
    }

    painter.restore();
}

void PlanViewportWidget::drawPrintWatermarkAndStamp(
    QPainter& painter,
    const QRectF& targetRect,
    const irrigation::core::PrintExportOptions& options,
    double penScale) const {
    if (!options.watermarkText.empty()) {
        painter.save();
        const QString wm = QString::fromStdString(options.watermarkText);
        QFont wmFont = painter.font();
        wmFont.setBold(true);
        const double pxSize = std::clamp(
            std::min(targetRect.width(), targetRect.height()) * 0.11,
            14.0 * penScale,
            180.0 * penScale);
        wmFont.setPixelSize(std::max(1, static_cast<int>(std::llround(pxSize))));
        painter.setFont(wmFont);
        const QColor wmColor = options.allColorsToBlack
                                   ? QColor(0, 0, 0, 38)
                                   : QColor(120, 128, 138, 60);
        painter.setPen(wmColor);
        painter.translate(targetRect.center());
        painter.rotate(-35.0);
        const QRectF box(-targetRect.width(), -targetRect.height() * 0.5,
                         targetRect.width() * 2.0, targetRect.height());
        painter.drawText(box, Qt::AlignCenter, wm);
        painter.restore();
    }

    if (options.includeFileStamp) {
        QString stamp = QString::fromStdString(options.fileStampText);
        if (stamp.trimmed().isEmpty()) {
            const QString projName = projectService_
                                         ? QString::fromStdString(projectService_->sessionState().displayName)
                                         : tr("Untitled");
            stamp = QStringLiteral("%1  |  %2")
                        .arg(projName, QDate::currentDate().toString(Qt::ISODate));
        }
        painter.save();
        QFont stampFont = painter.font();
        stampFont.setPixelSize(std::max(1, static_cast<int>(std::llround(8.0 * penScale))));
        painter.setFont(stampFont);
        painter.setPen(options.allColorsToBlack ? Qt::black : QColor(QStringLiteral("#475569")));
        const double margin = 6.0 * penScale;
        const QRectF stampRect(targetRect.left() + margin,
                               targetRect.bottom() - margin - 14.0 * penScale,
                               std::max(1.0, targetRect.width() - 2.0 * margin),
                               14.0 * penScale);
        painter.drawText(stampRect, Qt::AlignLeft | Qt::AlignBottom, stamp);
        painter.restore();
    }
}

void PlanViewportWidget::renderPlanToPainter(
    QPainter& painter,
    const QRectF& targetRect,
    const irrigation::core::BoundingBox2D& worldBounds,
    const irrigation::core::PrintExportOptions& options,
    const irrigation::core::PlotLayoutInstance* plotLayout) const {
    if (targetRect.width() <= 1.0 || targetRect.height() <= 1.0) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setClipRect(targetRect);
    painter.fillRect(targetRect, Qt::white);

    double penScale = 1.0;
    if (const QPaintDevice* dev = painter.device()) {
        const int dpi = dev->logicalDpiX();
        if (dpi > 0) {
            penScale = std::clamp(static_cast<double>(dpi) / 96.0, 1.0, 8.0);
        }
    }

    const ViewportPalette printPal = paletteForTheme(irrigation::ui::style::ThemeMode::Light);

    // Determine paper rect and plan draw rect.
    QRectF paperRect = targetRect;
    QRectF planRect = targetRect;
    irrigation::core::BoundingBox2D effectiveBounds = worldBounds;

    const auto paperSize = plotLayout ? plotLayout->paperSize : options.paperSize;
    const auto orientation = plotLayout ? plotLayout->orientation : options.orientation;
    const auto paperDims = irrigation::core::paperDimensionsMm(paperSize, orientation);
    const double pwMm = (paperDims.widthMm > 1e-3) ? paperDims.widthMm : 420.0;
    const double phMm = (paperDims.heightMm > 1e-3) ? paperDims.heightMm : 297.0;

    if (plotLayout != nullptr) {
        // Fit paper aspect ratio into targetRect.
        const double sx = targetRect.width() / pwMm;
        const double sy = targetRect.height() / phMm;
        const double s = std::min(sx, sy);
        const double rw = pwMm * s;
        const double rh = phMm * s;
        paperRect = QRectF(targetRect.center().x() - rw * 0.5,
                           targetRect.center().y() - rh * 0.5,
                           rw,
                           rh);

        const auto& aa = plotLayout->resolvedTemplate.activeAreaMm;
        if (aa.widthMm > 0.0 && aa.heightMm > 0.0) {
            planRect = QRectF(paperRect.left() + aa.xMm * s,
                              paperRect.bottom() - (aa.yMm + aa.heightMm) * s,
                              aa.widthMm * s,
                              aa.heightMm * s);
        } else {
            const double pad = 0.04 * std::min(rw, rh);
            planRect = paperRect.adjusted(pad, pad, -pad, -pad);
        }

        if (!effectiveBounds.valid && plotLayout->worldWidthM > 1e-6 && plotLayout->worldHeightM > 1e-6) {
            effectiveBounds.expand(plotLayout->worldOrigin);
            effectiveBounds.expand(irrigation::core::Point2D{
                plotLayout->worldOrigin.x + plotLayout->worldWidthM,
                plotLayout->worldOrigin.y + plotLayout->worldHeightM});
        }
    }

    if (!effectiveBounds.valid && projectService_) {
        effectiveBounds = irrigation::core::computeProjectBounds(
            projectService_->currentProject(), true);
    }
    if (!effectiveBounds.valid) {
        effectiveBounds = currentViewBounds();
    }
    if (!effectiveBounds.valid || (effectiveBounds.width() < 1e-6 && effectiveBounds.height() < 1e-6)) {
        const auto c = effectiveBounds.valid ? effectiveBounds.center()
                                             : irrigation::core::Point2D{50.0, 50.0};
        effectiveBounds = {};
        effectiveBounds.expand(irrigation::core::Point2D{c.x - 10.0, c.y - 10.0});
        effectiveBounds.expand(irrigation::core::Point2D{c.x + 10.0, c.y + 10.0});
    }

    double ppm = 1.0;
    const double bw = std::max(effectiveBounds.width(), 1e-3);
    const double bh = std::max(effectiveBounds.height(), 1e-3);
    if (!options.fitToPage && options.printScaleDenominator > 1e-6 && !plotLayout) {
        const double worldWidthOnPaperM = (pwMm * 0.001) * options.printScaleDenominator;
        if (worldWidthOnPaperM > 1e-6) {
            ppm = planRect.width() / worldWidthOnPaperM;
        }
    } else if (plotLayout && plotLayout->printScaleDenominator > 1e-6 &&
               plotLayout->resolvedTemplate.activeAreaMm.widthMm > 1e-3 &&
               !worldBounds.valid) {
        const double aaWidthMm = plotLayout->resolvedTemplate.activeAreaMm.widthMm;
        const double worldWidthM = (aaWidthMm * 0.001) * plotLayout->printScaleDenominator;
        if (worldWidthM > 1e-6) {
            ppm = planRect.width() / worldWidthM;
        }
    } else {
        const double margin = plotLayout ? 0.02 : 0.06;
        const double availW = std::max(1.0, planRect.width() * (1.0 - 2.0 * margin));
        const double availH = std::max(1.0, planRect.height() * (1.0 - 2.0 * margin));
        ppm = std::min(availW / bw, availH / bh);
    }

    RenderTarget target;
    target.rect = planRect;
    target.worldCenter = effectiveBounds.center();
    target.pixelsPerMeter = std::max(1e-6, ppm);
    target.printing = true;
    target.allColorsToBlack = options.allColorsToBlack;
    target.penScale = penScale;
    target.themeMode = irrigation::ui::style::ThemeMode::Light;

    painter.save();
    painter.setClipRect(planRect);

    if (projectService_) {
        const auto& project = projectService_->currentProject();

        std::unordered_map<std::string, bool> layerPrintable;
        layerPrintable.reserve(project.layers.size());
        for (const auto& layer : project.layers) {
            layerPrintable.emplace(layer.name, layer.show && layer.print);
        }
        auto isPrintable = [&](const irrigation::core::EntityVariant& ent) -> bool {
            const std::string& name = irrigation::core::getEntityBase(ent).layer;
            const auto it = layerPrintable.find(name);
            return (it == layerPrintable.end()) ? true : it->second;
        };

        const bool filterSelection = options.selectionOnly && !selectedIds_.empty();
        std::unordered_set<irrigation::core::EntityId> selectedSet;
        if (filterSelection) {
            selectedSet.insert(selectedIds_.begin(), selectedIds_.end());
        }

        std::vector<const irrigation::core::GeometricPrimitiveEntity*> geomEntities;
        std::vector<const irrigation::core::EntityVariant*> otherEntities;
        geomEntities.reserve(project.entities.size());

        for (const auto& [uid, ent] : project.entities) {
            if (!isPrintable(ent)) {
                continue;
            }
            if (filterSelection && !selectedSet.contains(uid)) {
                continue;
            }
            if (const auto* prim = std::get_if<irrigation::core::GeometricPrimitiveEntity>(&ent)) {
                geomEntities.push_back(prim);
            } else {
                otherEntities.push_back(&ent);
            }
        }

        std::sort(geomEntities.begin(), geomEntities.end(),
                  [](const irrigation::core::GeometricPrimitiveEntity* a,
                     const irrigation::core::GeometricPrimitiveEntity* b) {
                      if (a->zOrder != b->zOrder) {
                          return a->zOrder < b->zOrder;
                      }
                      return a->base.uid < b->base.uid;
                  });

        for (const auto* ent : otherEntities) {
            drawNonGeometricEntity(painter, *ent, printPal, false, target);
        }

        for (const auto* prim : geomEntities) {
            const irrigation::core::EntityVariant wrapper = *prim;
            const QColor baseColor = resolveEntityColor(wrapper, prim->color, printPal);
            const QColor color = target.mapColor(baseColor);
            drawGeometricPrimitive(painter, *prim, color, false, target);
        }
    }

    drawPressureLimitMarkers(painter, target);
    drawConnectivityMarks(painter, target);

    painter.restore();  // restore planRect clip

    if (plotLayout != nullptr) {
        drawPlotLayoutOverlay(painter, paperRect, *plotLayout, options, penScale);
    }

    drawPrintWatermarkAndStamp(painter, plotLayout ? paperRect : targetRect, options, penScale);

    painter.restore();
}

}  // namespace irrigation::ui
