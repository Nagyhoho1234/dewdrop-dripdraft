// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <memory>
#include <optional>
#include <unordered_set>
#include <vector>

#include <QColor>
#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QWidget>

#include "irrigation/contracts/cad_editing.hpp"
#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/hydraulic_reports.hpp"
#include "irrigation/contracts/network_layout.hpp"
#include "irrigation/contracts/plotting.hpp"
#include "irrigation/contracts/project_service.hpp"
#include "irrigation/contracts/terrain_areas.hpp"
#include "irrigation/contracts/types.hpp"
#include "irrigation/ui/theme_contract.hpp"

class QEvent;
class QFocusEvent;
class QKeyEvent;
class QMenu;
class QMouseEvent;
class QPaintEvent;
class QPainter;
class QResizeEvent;
class QScrollBar;
class QWheelEvent;

namespace irrigation::ui {

enum class PlanTool {
    Select,
    Point,
    SingleLine,
    Polyline,
    Rectangle2Point,
    Circle,
    Arc,
    Text,
    ZoomWindow,
    Pan,
    PlaceWaterSupply,
    PlacePipe,
    PlaceTape,
    PlaceControlValve,
    PlaceOutlet,
    PlacePump,
    PlaceMiscHydraulic,
    PlaceHydraulicJunction,
    PlaceSprayline,
    PlaceWire,
    PlaceController,
    PlaceLight,
    PlaceMiscElectrical,
    PlaceElectricalJunction,
    DrawContour,
    DrawSpotHeight,
    DrawIrrigationArea,
    ShowFlowLasso,
    // Appended tools (existing enum values above MUST stay in place)
    SelectWindow,
    SelectCrossing,
    SelectLasso,
    DynamicPan,
    DoubleLine,
    ContinuousLine,
    Rectangle3Point,
    PolygonCenter,
    PolygonSide,
    PolygonIrregular,
    Circle3Point,
    CircleDiameter,
    Ellipse,
    ArcStartMidEnd,
    ArcCenterStartEnd,
    ArcElliptical,
    BezierSingle,
    BezierContinuous,
    Spline,
    HatchBoundary,
    HatchSeed,
    FillBoundary,
    FillSeed,
    PlaceSymbol,
    DimensionLinear,
    DimensionAngular,
    DimensionRadial,
    DimensionDiameter,
    DimensionOrdinate,
    DimensionLeader,
    DimensionDatum
};

class PlanViewportWidget : public QWidget {
    Q_OBJECT

public:
    // Draw > Dimension > Settings values applied to newly drawn dimensions.
    struct DimensionStyle {
        QString layer;          // empty = current drawing layer
        int modeIndex = 0;      // 0=Single, 1=Cumulative, 2=Partitioned
        int directionIndex = 2; // 0=Horizontal, 1=Vertical, 2=Aligned, 3=Angle
        double angleDeg = 0.0;
        double extensionOffset = 0.15;
        double extensionAbove = 0.2;
        double extensionBelow = 0.0;
        QString arrowType = QStringLiteral("Arrow");
        double arrowSize = 0.35;
        double arrowAngleDeg = 20.0;
        QString textPrefix;
        QString textSuffix;
        bool textOverwrite = false;
        QString textOverwriteValue;
        double textHeight = 0.35;   // world metres, stored on new dimensions
        double charSpacePct = 20.0;
        double slantAngleDeg = 0.0;

        bool operator==(const DimensionStyle& other) const = default;
    };

    // Draw > Dimension > Leader / Datum Settings values.
    struct LeaderDatumStyle {
        enum class DatumMode { X, Y, XY };
        DatumMode datumMode = DatumMode::XY;
        QString leaderText;     // empty = use the pending text
        double offset = 0.2;
        double shoulderLength = 0.5;
        QString arrowType = QStringLiteral("Arrow");
        double arrowSize = 0.35;
        double arrowAngleDeg = 20.0;

        bool operator==(const LeaderDatumStyle& other) const = default;
    };

    explicit PlanViewportWidget(irrigation::core::IProjectService* projectService,
                                QWidget* parent = nullptr);
    ~PlanViewportWidget() override = default;

    // Non-modal programmatic API safe for headless Qt6::Test.
    void setActiveTool(PlanTool tool);
    [[nodiscard]] PlanTool activeTool() const;

    bool submitDirectEntry(const QString& text);
    irrigation::core::EntityId commitRectangle2Point(
        const irrigation::core::Point2D& a,
        const irrigation::core::Point2D& b);
    bool resizeSelectedRectangle(
        double widthM,
        double heightM,
        std::optional<irrigation::core::Point2D> lowerLeft = std::nullopt);

    void zoomAll();
    void zoomIn();
    void zoomOut();
    void zoomPrevious();
    void zoomSelected();
    void zoomToBounds(const irrigation::core::BoundingBox2D& bounds,
                      double marginFraction = 0.08);
    void gotoWorldCoords(const irrigation::core::Point2D& worldPt);

    void setSelectionFilter(const irrigation::core::SelectionFilter& filter);
    [[nodiscard]] const irrigation::core::SelectionFilter& selectionFilter() const;
    void selectEntities(const std::vector<irrigation::core::EntityId>& ids);
    [[nodiscard]] const std::vector<irrigation::core::EntityId>& selectedEntityIds() const;

    void setRunningSnaps(const std::vector<irrigation::core::SnapMode>& modes);
    [[nodiscard]] const std::vector<irrigation::core::SnapMode>& runningSnaps() const;

    void setGridEnabled(bool enabled);
    [[nodiscard]] bool isGridEnabled() const;
    void setOrthoEnabled(bool enabled);
    [[nodiscard]] bool isOrthoEnabled() const;
    void setCircularCursorRadiusM(double radiusM);
    [[nodiscard]] double circularCursorRadiusM() const;

    [[nodiscard]] QPointF worldToScreen(const irrigation::core::Point2D& world) const;
    [[nodiscard]] irrigation::core::Point2D screenToWorld(const QPointF& screen) const;

    void refreshFromProject();
    [[nodiscard]] irrigation::core::BoundingBox2D currentViewBounds() const;

    // Drops every piece of per-project interactive state (selection, drafts,
    // box-select, view history, hydraulic overlays, placement prototypes,
    // approved raster paths, raster cache) and returns to the Select tool.
    // User preferences (snaps, grid, ortho, colours) are kept. Call after
    // New / Open so nothing from the previous project leaks into the next one.
    void resetForNewProject();

    // World bounds of an entity, resolving pipe / wire node positions through
    // the project (core computeEntityBounds() returns an invalid box for them).
    [[nodiscard]] static irrigation::core::BoundingBox2D entityWorldBounds(
        const irrigation::core::Project& project,
        const irrigation::core::EntityVariant& entity);
    [[nodiscard]] irrigation::core::BoundingBox2D selectionWorldBounds() const;

    // Raster image path trust. A raster is only read from disk when its
    // resolved path lies inside the project folder or the user approved it
    // (UNC paths would otherwise leak NTLM credentials just by being probed).
    [[nodiscard]] QString resolvedRasterPath(
        const irrigation::core::RasterImageEntity& raster) const;
    [[nodiscard]] bool isRasterPathTrusted(const QString& resolvedPath) const;
    [[nodiscard]] QStringList untrustedRasterPaths() const;
    void approveRasterPaths(const QStringList& resolvedPaths);

    void setDimensionStyle(const DimensionStyle& style);
    [[nodiscard]] const DimensionStyle& dimensionStyle() const;
    void setLeaderDatumStyle(const LeaderDatumStyle& style);
    [[nodiscard]] const LeaderDatumStyle& leaderDatumStyle() const;

    // Additional helpers used by MainWindow and sibling docks/dialogs.
    void setProjectService(irrigation::core::IProjectService* projectService);
    void setProjectFilePath(const QString& path);
    [[nodiscard]] QString projectFilePath() const;
    void setThemeMode(irrigation::ui::style::ThemeMode mode);
    void setBasePoint(const irrigation::core::Point2D& pt);
    [[nodiscard]] irrigation::core::Point2D basePoint() const;
    [[nodiscard]] const irrigation::core::IGeometryEditor* geometryEditor() const;
    [[nodiscard]] const irrigation::core::INetworkLayoutEngine* networkLayoutEngine() const;
    [[nodiscard]] const irrigation::core::ITerrainEngine* terrainEngine() const;
    [[nodiscard]] const irrigation::core::IIrrigationAreaEngine* irrigationAreaEngine() const;
    [[nodiscard]] double pixelsPerMeter() const;

    // Milestone 4 non-modal hydraulic & electrical layout API.
    bool placeWaterSupply(const irrigation::core::WaterSupplyEntity& ws);
    irrigation::core::EntityId placePipeSegment(
        const irrigation::core::Point2D& a,
        const irrigation::core::Point2D& b,
        const irrigation::core::PipeEntity& proto = {});
    bool placeControlValve(const irrigation::core::ControlValveEntity& cv);
    irrigation::core::EntityId placeTape(const irrigation::core::TapeEntity& tape);
    irrigation::core::EntityId placeOutlet(const irrigation::core::OutletEntity& outlet);
    bool updateOutletWettedArc(irrigation::core::EntityId outletId,
                               double startAngleDeg,
                               double includedAngleDeg);
    bool deleteSelectedEntities();
    void selectConnectedFromSelection();
    void setDefaultSnapBehavior(irrigation::core::DefaultSnapBehavior behavior);
    [[nodiscard]] irrigation::core::DefaultSnapBehavior defaultSnapBehavior() const;
    void cycleDefaultSnapBehavior();
    void setShowWettedRadii(bool show);
    [[nodiscard]] bool showWettedRadii() const;
    [[nodiscard]] irrigation::core::LiveFlowSummary liveFlowSummary() const;
    [[nodiscard]] QString lastLayoutError() const;
    [[nodiscard]] irrigation::core::ErrorCode lastLayoutErrorCode() const;

    // Milestone 5 non-modal terrain elevations & irrigation areas API.
    irrigation::core::EntityId addContour(
        const irrigation::core::ContourEntity& contour,
        double simplificationToleranceM = 0.0);
    irrigation::core::EntityId addSpotHeight(
        const irrigation::core::SpotHeightEntity& spot);
    irrigation::core::EntityId addIrrigationArea(
        const irrigation::core::IrrigationAreaEntity& area,
        bool alignEnclosedOutlets = true);
    [[nodiscard]] irrigation::core::ShowFlowSummary evaluateShowFlowLasso(
        const std::vector<irrigation::core::Point2D>& lassoPolygon) const;
    irrigation::core::NodeElevationUpdateSummary interpolateElevations();

    // Milestone 7 hydraulic design overlays (zero-flow pipes, connectivity marks,
    // and zone pressure-limit gauge boxes).
    void setZeroFlowPipeIds(const std::vector<irrigation::core::EntityId>& ids);
    void clearZeroFlowPipeIds();
    [[nodiscard]] const std::vector<irrigation::core::EntityId>& zeroFlowPipeIds() const;

    void setConnectivityMarks(const std::vector<irrigation::core::Point2D>& points);
    void clearConnectivityMarks();
    [[nodiscard]] const std::vector<irrigation::core::Point2D>& connectivityMarks() const;

    void setPressureLimitMarkers(
        const std::vector<irrigation::core::ZonePressureMarker>& markers);
    void clearPressureLimitMarkers();
    [[nodiscard]] const std::vector<irrigation::core::ZonePressureMarker>&
    pressureLimitMarkers() const;

    void setPressureLimitMarkerSettings(
        const irrigation::core::PressureLimitMarkerSettings& settings);
    [[nodiscard]] const irrigation::core::PressureLimitMarkerSettings&
    pressureLimitMarkerSettings() const;

    // Milestone 9 print / PDF / raster export rendering API (const, side-effect-free).
    void renderPlanToPainter(
        QPainter& painter,
        const QRectF& targetRect,
        const irrigation::core::BoundingBox2D& worldBounds,
        const irrigation::core::PrintExportOptions& options,
        const irrigation::core::PlotLayoutInstance* plotLayout = nullptr) const;

    // Prototypes used by interactive placement tools.
    void setWaterSupplyPrototype(const irrigation::core::WaterSupplyEntity& proto);
    void setPipePrototype(const irrigation::core::PipeEntity& proto);
    void setTapePrototype(const irrigation::core::TapeEntity& proto);
    void setControlValvePrototype(const irrigation::core::ControlValveEntity& proto);
    void setOutletPrototype(const irrigation::core::OutletEntity& proto);
    void setPumpPrototype(const irrigation::core::PumpEntity& proto);
    void setMiscHydraulicPrototype(const irrigation::core::MiscHydraulicEntity& proto);
    void setControllerPrototype(const irrigation::core::ControllerEntity& proto);
    void setLightPrototype(const irrigation::core::LightEntity& proto);
    void setMiscElectricalPrototype(const irrigation::core::MiscElectricalEntity& proto);
    void setElectricalJunctionPrototype(const irrigation::core::ElectricalJunctionEntity& proto);
    void setSpraylineParamsTemplate(const irrigation::core::SpraylineParams& params);
    void setPendingWireCatalogId(const irrigation::core::CatalogItemId& wireId);
    void setContourPrototype(const irrigation::core::ContourEntity& proto,
                             double simplificationToleranceM = 0.0);
    void setSpotHeightPrototype(const irrigation::core::SpotHeightEntity& proto);
    void setIrrigationAreaPrototype(const irrigation::core::IrrigationAreaEntity& proto);

    bool selectAllVisible();
    bool invertCurrentSelection();
    void clearSelection();
    bool bringSelectedToFront();
    bool sendSelectedToBack();
    void setPendingText(const QString& text, double heightM = 0.5);

    // Drawing tool parameter setters
    void setDoubleLineParams(double leftOffsetM, double rightOffsetM, bool solidFill);
    void setPolygonParams(int sides, bool circumscribe);
    void setHatchParams(const QString& patternName, double scale, double angleDeg, bool showBoundary);
    void setSymbolParams(const QString& symbolName, double widthM, double heightM, double orientationDeg);

    // Scrollbars (optional horizontal/vertical synced to world bounds)
    void setShowScrollBars(bool show);
    [[nodiscard]] bool showScrollBars() const;

    // Overlapping-entity disambiguation helper
    [[nodiscard]] std::vector<irrigation::core::EntityId> hitTestAllAt(
        const irrigation::core::Point2D& worldPt) const;

    // Cursor, snap, canvas color, and mouse preference API
    void setShowSnapAperture(bool show);
    [[nodiscard]] bool showSnapAperture() const;
    void setShowSnapPreview(bool show, const QColor& color);
    [[nodiscard]] bool showSnapPreview() const;
    void setCrosshairStyle(bool fullCrosshairs, const QColor& color);
    [[nodiscard]] bool fullCrosshairs() const;
    void setCanvasColors(const QColor& bg, const QColor& rubberband, const QColor& selection);
    void setMouseSettings(double zoomFactor, bool multiselect, bool showScrollBars);
    [[nodiscard]] double mouseZoomFactor() const;
    [[nodiscard]] bool multiselectEnabled() const;
    void setOneShotSnap(std::optional<irrigation::core::SnapMode> mode);
    [[nodiscard]] std::optional<irrigation::core::SnapMode> oneShotSnap() const;
    void setPercentSnapValue(double pct);
    [[nodiscard]] double percentSnapValue() const noexcept;
    void setPlaceSnapOverride(bool active);
    [[nodiscard]] bool placeSnapOverride() const;

signals:
    void cursorWorldChanged(double xM, double yM, double relDistM, double relAngleDeg);
    void cursorElevationChanged(std::optional<double> zM);
    void contextCommandRequested(const QString& commandId);
    void selectionChanged(const std::vector<irrigation::core::EntityId>& ids);
    void viewChanged();
    void toolChanged(PlanTool tool);
    void statusMessage(const QString& msg);
    void entityPropertiesRequested(irrigation::core::EntityId id);
    void projectMutated();
    void liveFlowChanged(const irrigation::core::LiveFlowSummary& summary);
    void showFlowComputed(const irrigation::core::ShowFlowSummary& summary);
    void defaultSnapBehaviorChanged(irrigation::core::DefaultSnapBehavior behavior);
    void wettedRadiiVisibilityChanged(bool show);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct ViewportPalette {
        QColor background;
        QColor gridMinor;
        QColor gridMajor;
        QColor axisLine;
        QColor defaultStroke;
        QColor accent;
        QColor accentFill;
        QColor selectionStroke;
        QColor selectionFill;
        QColor crossingStroke;
        QColor crossingFill;
        QColor snapStroke;
        QColor textPrimary;
        QColor textMuted;
    };

    struct RenderTarget {
        QRectF rect;
        irrigation::core::Point2D worldCenter{0.0, 0.0};
        double pixelsPerMeter = 1.0;
        bool printing = false;
        bool allColorsToBlack = false;
        double penScale = 1.0;
        irrigation::ui::style::ThemeMode themeMode = irrigation::ui::style::ThemeMode::Light;

        [[nodiscard]] QPointF toScreen(const irrigation::core::Point2D& world) const {
            const double cx = rect.center().x();
            const double cy = rect.center().y();
            return QPointF(cx + (world.x - worldCenter.x) * pixelsPerMeter,
                           cy - (world.y - worldCenter.y) * pixelsPerMeter);
        }

        [[nodiscard]] QColor mapColor(const QColor& c) const {
            if (allColorsToBlack) {
                return QColor(0, 0, 0, c.alpha());
            }
            return c;
        }

        [[nodiscard]] double scaledPen(double width) const {
            return width * penScale;
        }
    };

    [[nodiscard]] ViewportPalette paletteForCurrentTheme() const;
    [[nodiscard]] ViewportPalette paletteForTheme(irrigation::ui::style::ThemeMode mode) const;
    [[nodiscard]] RenderTarget screenRenderTarget() const;
    [[nodiscard]] bool effectiveOrtho() const;
    [[nodiscard]] irrigation::core::Point2D resolveCursorWorld(
        const QPointF& screenPos,
        bool applySnap,
        bool applyOrtho);
    [[nodiscard]] double effectiveSnapToleranceM() const;
    [[nodiscard]] std::string activeDrawingLayer() const;
    [[nodiscard]] QColor resolveEntityColor(const irrigation::core::EntityVariant& entity,
                                            const irrigation::core::ColorRgba& fallback,
                                            const ViewportPalette& pal) const;
    [[nodiscard]] bool isEntityLayerVisible(const irrigation::core::EntityVariant& entity) const;

    void pushViewHistory();
    void emitCursorReadout(const irrigation::core::Point2D& worldPt);
    void cancelDraftOrTool();
    void handleToolClick(const irrigation::core::Point2D& worldPt, Qt::KeyboardModifiers mods);
    void commitPolyline(bool closed = false);
    void commitDoubleLineDraft(bool closed = false);
    void commitContinuousLineDraft(bool closed = false);
    void commitPolygonIrregularDraft();
    void commitBezierContinuousDraft(bool closed = false);
    void commitSplineDraft(bool closed = false);
    void commitHatchOrFillBoundaryDraft(bool isFill);
    void commitHatchOrFillSeed(const irrigation::core::Point2D& seedPt, bool isFill);
    void commitSelectLassoDraft();
    void applySelectionResult(const std::vector<irrigation::core::EntityId>& ids,
                              Qt::KeyboardModifiers mods);
    void commitDimensionLeaderDraft();
    void commitDimensionDatumDraft();
    void commitTapeDraft();
    void commitContourDraft();
    void commitIrrigationAreaDraft();
    void commitShowFlowLassoDraft();
    void commitActiveDraft(bool closed);
    void restartActiveDraft();
    void undoLastDraftVertex();
    void commitGeometricEntity(irrigation::core::GeometricPrimitiveEntity entity,
                               const QString& label);
    void setLayoutError(irrigation::core::ErrorCode code, const QString& message);
    void clearLayoutError();
    void emitLiveFlow();
    void updateTerrainPresenceCache();
    void sampleAndEmitElevation(const irrigation::core::Point2D& worldPt);
    void updateScrollBarGeometry();
    void syncScrollBarsFromView();
    void showDisambiguationMenu(const std::vector<irrigation::core::SelectionHit>& hits,
                                const QPoint& globalPos,
                                bool additive);
    void showCanvasContextMenu(const QPoint& globalPos);
    void addSnapsSubmenu(QMenu* parentMenu);
    void addZoomsSubmenu(QMenu* parentMenu);
    void pruneSelection();

    // Rendering helpers
    void drawGrid(QPainter& painter, const ViewportPalette& pal) const;
    void drawAxes(QPainter& painter, const ViewportPalette& pal) const;
    void drawGeometricPrimitive(QPainter& painter,
                                const irrigation::core::GeometricPrimitiveEntity& prim,
                                const QColor& color,
                                bool highlight,
                                const RenderTarget& target,
                                const QColor& overrideHighlightColor = QColor()) const;
    void drawNonGeometricEntity(QPainter& painter,
                                const irrigation::core::EntityVariant& entity,
                                const ViewportPalette& pal,
                                bool highlight,
                                const RenderTarget& target) const;
    void drawSelectionGrips(QPainter& painter,
                            const irrigation::core::EntityVariant& entity,
                            const ViewportPalette& pal) const;
    void drawDraftRubberband(QPainter& painter, const ViewportPalette& pal) const;
    void drawSelectionBox(QPainter& painter, const ViewportPalette& pal) const;
    void drawOrthoGuide(QPainter& painter, const ViewportPalette& pal) const;
    void drawCircularCursor(QPainter& painter, const ViewportPalette& pal) const;
    void drawCrosshairCursor(QPainter& painter, const ViewportPalette& pal) const;
    void drawSnapAperture(QPainter& painter, const ViewportPalette& pal) const;
    void drawSnapReticle(QPainter& painter, const ViewportPalette& pal) const;
    void drawConnectivityMarks(QPainter& painter, const RenderTarget& target) const;
    void drawPressureLimitMarkers(QPainter& painter, const RenderTarget& target) const;
    void drawPlotLayoutOverlay(QPainter& painter,
                               const QRectF& paperRect,
                               const irrigation::core::PlotLayoutInstance& plotLayout,
                               const irrigation::core::PrintExportOptions& options,
                               double penScale) const;
    void drawPrintWatermarkAndStamp(QPainter& painter,
                                    const QRectF& targetRect,
                                    const irrigation::core::PrintExportOptions& options,
                                    double penScale) const;

    [[nodiscard]] QImage loadCachedRasterImage(const QString& resolvedPath) const;
    [[nodiscard]] QString formatDimensionLength(double meters) const;
    [[nodiscard]] QString decorateDimensionLabel(const QString& measured) const;
    [[nodiscard]] std::string dimensionLayer(const std::string& fallback) const;

    struct CachedRasterImage {
        QImage image;
        qint64 lastModifiedMs = -1;
        qint64 fileSize = -1;
    };

    irrigation::core::IProjectService* projectService_ = nullptr;
    QString projectFilePath_;
    mutable QHash<QString, CachedRasterImage> rasterCache_;
    QStringList approvedRasterPaths_;
    DimensionStyle dimensionStyle_;
    LeaderDatumStyle leaderDatumStyle_;
    std::unique_ptr<irrigation::core::ISnapEngine> snapEngine_;
    std::unique_ptr<irrigation::core::ISelectionEngine> selectionEngine_;
    std::unique_ptr<irrigation::core::IGeometryEditor> geometryEditor_;
    std::unique_ptr<irrigation::core::INetworkLayoutEngine> networkEngine_;
    std::unique_ptr<irrigation::core::ITerrainEngine> terrainEngine_;
    std::unique_ptr<irrigation::core::IIrrigationAreaEngine> areaEngine_;

    irrigation::ui::style::ThemeMode themeMode_ = irrigation::ui::style::ThemeMode::Light;
    PlanTool activeTool_ = PlanTool::Select;

    irrigation::core::Point2D viewCenter_{50.0, 50.0};
    double pixelsPerMeter_ = 8.0;
    std::vector<irrigation::core::BoundingBox2D> viewHistory_;

    std::vector<irrigation::core::EntityId> selectedIds_;
    irrigation::core::SelectionFilter selectionFilter_;
    std::vector<irrigation::core::SnapMode> runningSnaps_;
    irrigation::core::DefaultSnapBehavior defaultSnapBehavior_ =
        irrigation::core::DefaultSnapBehavior::Connect;
    bool showWettedRadii_ = true;
    QString lastLayoutError_;
    irrigation::core::ErrorCode lastLayoutErrorCode_ = irrigation::core::ErrorCode::Ok;

    // Interactive hydraulic / electrical tool prototypes
    irrigation::core::WaterSupplyEntity wsPrototype_;
    irrigation::core::PipeEntity pipePrototype_;
    irrigation::core::TapeEntity tapePrototype_;
    irrigation::core::ControlValveEntity cvPrototype_;
    irrigation::core::OutletEntity outletPrototype_;
    irrigation::core::PumpEntity pumpPrototype_;
    irrigation::core::MiscHydraulicEntity miscHydraulicPrototype_;
    irrigation::core::ControllerEntity controllerPrototype_;
    irrigation::core::LightEntity lightPrototype_;
    irrigation::core::MiscElectricalEntity miscElectricalPrototype_;
    irrigation::core::ElectricalJunctionEntity electricalJunctionPrototype_{{}, {}, true};
    irrigation::core::SpraylineParams spraylineTemplate_;
    irrigation::core::CatalogItemId pendingWireCatalogId_;
    irrigation::core::ContourEntity contourPrototype_;
    double contourSimplificationToleranceM_ = 0.0;
    irrigation::core::SpotHeightEntity spotHeightPrototype_;
    irrigation::core::IrrigationAreaEntity irrigationAreaPrototype_;

    // Milestone 7 overlay state
    std::vector<irrigation::core::EntityId> zeroFlowPipeIds_;
    std::unordered_set<irrigation::core::EntityId> zeroFlowPipeSet_;
    std::vector<irrigation::core::Point2D> connectivityMarks_;
    std::vector<irrigation::core::ZonePressureMarker> pressureLimitMarkers_;
    irrigation::core::PressureLimitMarkerSettings pressureLimitMarkerSettings_;

    bool gridEnabled_ = true;
    bool orthoEnabled_ = false;
    bool ctrlTempOrtho_ = false;
    bool altSuspendSnaps_ = false;
    double circularCursorRadiusM_ = 0.0;

    // Visual cursor, snap, color, and mouse preferences
    bool showSnapAperture_ = false;
    bool showSnapPreview_ = true;
    QColor snapPreviewColor_{QColor(0, 255, 0)};
    bool fullCrosshairs_ = false;
    QColor crosshairColor_{};
    bool hasCustomCrosshairColor_ = false;
    bool hasCustomCanvasColors_ = false;
    QColor customBgColor_;
    QColor customRubberbandColor_;
    QColor customSelectionColor_;
    double mouseZoomFactor_ = 1.25;
    bool multiselectEnabled_ = false;
    std::optional<irrigation::core::SnapMode> oneShotSnap_;
    bool placeSnapOverride_ = false;
    double percentSnapValue_ = 50.0;

    // Drawing tool parameters
    double doubleLineLeftOffsetM_ = 0.1;
    double doubleLineRightOffsetM_ = 0.1;
    bool doubleLineSolidFill_ = false;
    int polygonSides_ = 6;
    bool polygonCircumscribe_ = true;
    QString hatchPattern_ = QStringLiteral("ANSI31");
    double hatchScale_ = 1.0;
    double hatchAngleDeg_ = 0.0;
    bool hatchShowBoundary_ = true;
    QString symbolName_ = QStringLiteral("Symbol");
    double symbolWidthM_ = 1.0;
    double symbolHeightM_ = 1.0;
    double symbolOrientationDeg_ = 0.0;

    // Scrollbars
    QScrollBar* hScrollBar_ = nullptr;
    QScrollBar* vScrollBar_ = nullptr;
    bool showScrollBars_ = true;
    bool syncingScrollBars_ = false;

    // Disambiguation hover highlight
    irrigation::core::EntityId disambigHighlightId_ = irrigation::core::kInvalidEntityId;

    // Double-Esc detection & terrain elevation sampling cache
    QElapsedTimer lastEscTimer_;
    bool escPressedOnce_ = false;
    bool hasTerrainEntities_ = false;
    irrigation::core::Point2D lastElevSamplePt_{
        std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::quiet_NaN()};
    std::optional<double> lastEmittedElevationM_;

    irrigation::core::Point2D basePoint_{0.0, 0.0};
    double currentAngleDeg_ = 0.0;
    irrigation::core::Point2D cursorWorld_{0.0, 0.0};
    irrigation::core::SnapResult lastSnap_;

    // Interactive drawing / box selection / panning state
    std::vector<irrigation::core::Point2D> draftPoints_;
    bool isPanning_ = false;
    QPointF panLastScreen_;
    bool isBoxSelecting_ = false;
    bool boxSelectPending_ = false;
    QPointF selectBoxStartScreen_;
    QPointF selectBoxEndScreen_;
    QString pendingText_ = QStringLiteral("Text");
    double pendingTextHeightM_ = 0.5;
};

}  // namespace irrigation::ui
