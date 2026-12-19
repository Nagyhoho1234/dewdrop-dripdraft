// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#pragma once

#include <QPointer>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QWidget>

#include "irrigation/contracts/geometry_cad.hpp"
#include "irrigation/contracts/project_service.hpp"
#include "irrigation/ui/theme_contract.hpp"

class QContextMenuEvent;
class QMouseEvent;
class QPaintEvent;

namespace irrigation::ui {

class PlanViewportWidget;

class BirdsEyeWidget : public QWidget {
    Q_OBJECT

public:
    explicit BirdsEyeWidget(irrigation::core::IProjectService* projectService,
                            PlanViewportWidget* viewport,
                            QWidget* parent = nullptr);
    ~BirdsEyeWidget() override = default;

    void setProjectService(irrigation::core::IProjectService* projectService);
    void setViewport(PlanViewportWidget* viewport);
    void setThemeMode(irrigation::ui::style::ThemeMode mode);
    void refreshFromProject();

signals:
    void zoomCommandRequested(const QString& cmd);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    enum class DragMode {
        None,
        PanInsideBox,
        RubberbandZoom
    };

    struct Transform {
        irrigation::core::BoundingBox2D worldBounds;
        double scale = 1.0;
        double offsetX = 0.0;
        double offsetY = 0.0;
        bool valid = false;
    };

    [[nodiscard]] Transform computeTransform() const;
    [[nodiscard]] QPointF worldToMini(const Transform& tf,
                                      const irrigation::core::Point2D& wp) const;
    [[nodiscard]] irrigation::core::Point2D miniToWorld(const Transform& tf,
                                                        const QPointF& sp) const;
    [[nodiscard]] QRectF viewportRectMini(const Transform& tf) const;
    void panViewportTo(const QPointF& screenPos);
    void showZoomContextMenu(const QPoint& globalPos);

    irrigation::core::IProjectService* projectService_ = nullptr;
    QPointer<PlanViewportWidget> viewport_;
    irrigation::ui::style::ThemeMode themeMode_ = irrigation::ui::style::ThemeMode::Light;

    DragMode dragMode_ = DragMode::None;
    bool dragMoved_ = false;
    QPointF dragStartPos_;
    // Minimap transform frozen at press for PanInsideBox: the live transform includes the
    // main view bounds, so it rescales while the view moves and the drag would drift.
    Transform dragTransform_;
    bool dragTransformValid_ = false;
    QPointF dragCurrentPos_;
    irrigation::core::Point2D panOffsetWorld_{0.0, 0.0};
};

}  // namespace irrigation::ui
