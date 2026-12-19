// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "birds_eye_widget.hpp"

#include <algorithm>
#include <functional>
#include <variant>

#include <QAction>
#include <QColor>
#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPen>
#include <QRectF>

#include "plan_viewport_widget.hpp"

namespace irrigation::ui {

namespace {

constexpr double kDragThresholdPx = 4.0;

}  // namespace

BirdsEyeWidget::BirdsEyeWidget(irrigation::core::IProjectService* projectService,
                               PlanViewportWidget* viewport,
                               QWidget* parent)
    : QWidget(parent),
      projectService_(projectService),
      viewport_(viewport),
      themeMode_(irrigation::ui::style::currentTheme()) {
    setObjectName(QStringLiteral("birdsEyeWidget"));
    setMinimumSize(180, 140);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    if (viewport_) {
        connect(viewport_, &PlanViewportWidget::viewChanged,
                this, qOverload<>(&BirdsEyeWidget::update));
    }
}

void BirdsEyeWidget::setProjectService(irrigation::core::IProjectService* projectService) {
    projectService_ = projectService;
    update();
}

void BirdsEyeWidget::setViewport(PlanViewportWidget* viewport) {
    if (viewport_.data() == viewport) {
        return;
    }
    if (viewport_) {
        disconnect(viewport_, &PlanViewportWidget::viewChanged,
                   this, qOverload<>(&BirdsEyeWidget::update));
    }
    viewport_ = viewport;
    if (viewport_) {
        connect(viewport_, &PlanViewportWidget::viewChanged,
                this, qOverload<>(&BirdsEyeWidget::update));
    }
    update();
}

void BirdsEyeWidget::setThemeMode(irrigation::ui::style::ThemeMode mode) {
    themeMode_ = mode;
    update();
}

void BirdsEyeWidget::refreshFromProject() {
    update();
}

BirdsEyeWidget::Transform BirdsEyeWidget::computeTransform() const {
    Transform tf;
    irrigation::core::BoundingBox2D combined;
    if (projectService_) {
        combined.expand(irrigation::core::computeProjectBounds(
            projectService_->currentProject(), true));
    }
    if (viewport_) {
        combined.expand(viewport_->currentViewBounds());
    }
    if (!combined.valid) {
        combined.expand(irrigation::core::Point2D{0.0, 0.0});
        combined.expand(irrigation::core::Point2D{100.0, 100.0});
    }

    const double padW = std::max(1.0, combined.width() * 0.1);
    const double padH = std::max(1.0, combined.height() * 0.1);
    combined.expand(irrigation::core::Point2D{combined.min.x - padW, combined.min.y - padH});
    combined.expand(irrigation::core::Point2D{combined.max.x + padW, combined.max.y + padH});

    const double w = static_cast<double>(std::max(1, width() - 16));
    const double h = static_cast<double>(std::max(1, height() - 16));
    const double bw = std::max(combined.width(), 1e-3);
    const double bh = std::max(combined.height(), 1e-3);
    tf.scale = std::min(w / bw, h / bh);
    tf.worldBounds = combined;
    tf.offsetX = 0.5 * static_cast<double>(width());
    tf.offsetY = 0.5 * static_cast<double>(height());
    tf.valid = true;
    return tf;
}

QPointF BirdsEyeWidget::worldToMini(const Transform& tf,
                                    const irrigation::core::Point2D& wp) const {
    const auto c = tf.worldBounds.center();
    return QPointF(tf.offsetX + (wp.x - c.x) * tf.scale,
                   tf.offsetY - (wp.y - c.y) * tf.scale);
}

irrigation::core::Point2D BirdsEyeWidget::miniToWorld(const Transform& tf,
                                                      const QPointF& sp) const {
    const auto c = tf.worldBounds.center();
    const double inv = (tf.scale > 1e-9) ? (1.0 / tf.scale) : 1.0;
    return irrigation::core::Point2D{
        c.x + (sp.x() - tf.offsetX) * inv,
        c.y - (sp.y() - tf.offsetY) * inv
    };
}

QRectF BirdsEyeWidget::viewportRectMini(const Transform& tf) const {
    if (!viewport_ || !tf.valid) {
        return {};
    }
    const auto vb = viewport_->currentViewBounds();
    if (!vb.valid) {
        return {};
    }
    return QRectF(worldToMini(tf, vb.min), worldToMini(tf, vb.max)).normalized();
}

void BirdsEyeWidget::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const bool dark = (themeMode_ == irrigation::ui::style::ThemeMode::Dark);
    const QColor bg = dark ? QColor(QStringLiteral("#161A20")) : QColor(QStringLiteral("#EBEEF2"));
    const QColor border = dark ? QColor(QStringLiteral("#394350")) : QColor(QStringLiteral("#CFD7E0"));
    const QColor projOutline = dark ? QColor(QStringLiteral("#7E8C9C")) : QColor(QStringLiteral("#6E7D8C"));
    const QColor entityColor = dark ? QColor(QStringLiteral("#A8B4C2")) : QColor(QStringLiteral("#4D5C6B"));
    const QColor viewRed = dark ? QColor(QStringLiteral("#FF5A5F")) : QColor(QStringLiteral("#D92626"));
    const QColor viewRedFill = dark ? QColor(255, 90, 95, 36) : QColor(217, 38, 38, 26);

    painter.fillRect(rect(), bg);
    painter.setPen(QPen(border, 1.0));
    painter.drawRect(rect().adjusted(0, 0, -1, -1));

    const Transform tf = (dragMode_ == DragMode::PanInsideBox && dragTransformValid_)
                             ? dragTransform_
                             : computeTransform();
    if (!tf.valid) {
        return;
    }

    if (projectService_) {
        const auto& project = projectService_->currentProject();
        const auto pb = irrigation::core::computeProjectBounds(project, true);
        if (pb.valid) {
            const QRectF pr = QRectF(worldToMini(tf, pb.min), worldToMini(tf, pb.max)).normalized();
            painter.setPen(QPen(projOutline, 1.0, Qt::DashLine));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(pr);
        }

        painter.setPen(QPen(entityColor, 1.0));
        for (const auto& [uid, ent] : project.entities) {
            Q_UNUSED(uid);
            const auto eb = irrigation::core::computeEntityBounds(ent);
            if (!eb.valid) {
                continue;
            }
            const QRectF er = QRectF(worldToMini(tf, eb.min), worldToMini(tf, eb.max)).normalized();
            if (er.width() < 2.0 && er.height() < 2.0) {
                painter.drawPoint(er.center());
            } else {
                painter.drawRect(er);
            }
        }
    }

    // Current main canvas viewport (REQ-GUI-021: red rectangle).
    const QRectF vr = viewportRectMini(tf);
    if (vr.isValid()) {
        painter.setPen(QPen(viewRed, 1.8));
        painter.setBrush(viewRedFill);
        painter.drawRect(vr);
    }

    // Active rubberband zoom-window rectangle (drag started outside red box).
    if (dragMode_ == DragMode::RubberbandZoom && dragMoved_) {
        const QRectF rb = QRectF(dragStartPos_, dragCurrentPos_).normalized();
        painter.setPen(QPen(viewRed, 1.5, Qt::DashLine));
        painter.setBrush(QColor(viewRed.red(), viewRed.green(), viewRed.blue(), 42));
        painter.drawRect(rb);
    }
}

void BirdsEyeWidget::panViewportTo(const QPointF& screenPos) {
    if (!viewport_) {
        return;
    }
    const Transform tf = computeTransform();
    if (!tf.valid) {
        return;
    }
    viewport_->gotoWorldCoords(miniToWorld(tf, screenPos));
}

void BirdsEyeWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        dragStartPos_ = event->position();
        dragCurrentPos_ = event->position();
        dragMoved_ = false;
        panOffsetWorld_ = irrigation::core::Point2D{0.0, 0.0};

        const Transform tf = computeTransform();
        const QRectF vr = viewportRectMini(tf);
        if (vr.isValid() && vr.contains(event->position()) && viewport_) {
            dragMode_ = DragMode::PanInsideBox;
            dragTransform_ = tf;
            dragTransformValid_ = true;
            const auto vb = viewport_->currentViewBounds();
            if (vb.valid) {
                const auto cursorWorld = miniToWorld(tf, event->position());
                const auto center = vb.center();
                panOffsetWorld_ = irrigation::core::Point2D{
                    center.x - cursorWorld.x,
                    center.y - cursorWorld.y
                };
            }
            setCursor(Qt::ClosedHandCursor);
        } else {
            dragMode_ = DragMode::RubberbandZoom;
            setCursor(Qt::CrossCursor);
        }
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void BirdsEyeWidget::mouseMoveEvent(QMouseEvent* event) {
    if (event->buttons().testFlag(Qt::LeftButton) && dragMode_ != DragMode::None) {
        dragCurrentPos_ = event->position();
        if (!dragMoved_ && (dragCurrentPos_ - dragStartPos_).manhattanLength() >= kDragThresholdPx) {
            dragMoved_ = true;
        }

        if (dragMode_ == DragMode::PanInsideBox && dragMoved_ && viewport_) {
            const Transform tf = dragTransformValid_ ? dragTransform_ : computeTransform();
            if (tf.valid) {
                const auto cursorWorld = miniToWorld(tf, dragCurrentPos_);
                viewport_->gotoWorldCoords(irrigation::core::Point2D{
                    cursorWorld.x + panOffsetWorld_.x,
                    cursorWorld.y + panOffsetWorld_.y
                });
            }
        } else if (dragMode_ == DragMode::RubberbandZoom && dragMoved_) {
            update();
        }
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void BirdsEyeWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && dragMode_ != DragMode::None) {
        const DragMode mode = dragMode_;
        const bool moved = dragMoved_;
        dragCurrentPos_ = event->position();
        dragMode_ = DragMode::None;
        dragMoved_ = false;
        dragTransformValid_ = false;
        unsetCursor();

        if (viewport_) {
            const Transform tf = computeTransform();
            if (tf.valid) {
                if (!moved) {
                    // Left-click without drag: re-center main canvas at clicked world point.
                    if (mode == DragMode::RubberbandZoom) {
                        viewport_->gotoWorldCoords(miniToWorld(tf, event->position()));
                    }
                } else if (mode == DragMode::RubberbandZoom) {
                    // Left-drag outside red box: zoom main canvas to rubberband bounds.
                    irrigation::core::BoundingBox2D box;
                    box.expand(miniToWorld(tf, dragStartPos_));
                    box.expand(miniToWorld(tf, dragCurrentPos_));
                    if (box.valid && box.width() > 1e-6 && box.height() > 1e-6) {
                        viewport_->zoomToBounds(box, 0.0);
                    }
                }
            }
        }

        update();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void BirdsEyeWidget::contextMenuEvent(QContextMenuEvent* event) {
    showZoomContextMenu(event->globalPos());
    event->accept();
}

void BirdsEyeWidget::showZoomContextMenu(const QPoint& globalPos) {
    using irrigation::ui::style::IconId;

    QMenu menu(this);
    menu.setObjectName(QStringLiteral("birdsEyeZoomsMenu"));

    const auto addZoomAction = [&](IconId iconId, const QString& label, const QString& cmd,
                                   const std::function<void()>& localAction) {
        QAction* act = menu.addAction(
            irrigation::ui::style::loadIcon(iconId, themeMode_), label);
        connect(act, &QAction::triggered, this, [this, cmd, localAction]() {
            if (localAction) {
                localAction();
            }
            emit zoomCommandRequested(cmd);
        });
    };

    // 9-item Zooms context popup (MENUS_AND_COMMANDS.md §3.5 / REQ-GUI-021)
    addZoomAction(IconId::Redraw, tr("Redraw"), QStringLiteral("Redraw"),
                  [this]() {
                      if (viewport_) {
                          viewport_->update();
                      }
                      update();
                  });
    addZoomAction(IconId::ZoomAll, tr("Zoom All"), QStringLiteral("Zoom All"),
                  [this]() {
                      if (viewport_) {
                          viewport_->zoomAll();
                      }
                  });
    addZoomAction(IconId::ZoomIn, tr("Zoom In"), QStringLiteral("Zoom In"),
                  [this]() {
                      if (viewport_) {
                          viewport_->zoomIn();
                      }
                  });
    addZoomAction(IconId::ZoomOut, tr("Zoom Out"), QStringLiteral("Zoom Out"),
                  [this]() {
                      if (viewport_) {
                          viewport_->zoomOut();
                      }
                  });
    addZoomAction(IconId::ZoomPrevious, tr("Zoom Previous"), QStringLiteral("Zoom Previous"),
                  [this]() {
                      if (viewport_) {
                          viewport_->zoomPrevious();
                      }
                  });
    addZoomAction(IconId::ZoomWindow, tr("Zoom Window"), QStringLiteral("Zoom Window"),
                  [this]() {
                      if (viewport_) {
                          viewport_->setActiveTool(PlanTool::ZoomWindow);
                      }
                  });
    addZoomAction(IconId::ZoomSelected, tr("Zoom Selected"), QStringLiteral("Zoom Selected"),
                  [this]() {
                      if (viewport_) {
                          viewport_->zoomSelected();
                      }
                  });
    addZoomAction(IconId::Pan, tr("Pan"), QStringLiteral("Pan"),
                  [this]() {
                      if (viewport_) {
                          viewport_->setActiveTool(PlanTool::Pan);
                      }
                  });
    addZoomAction(IconId::DynamicPan, tr("Dynamic Pan"), QStringLiteral("Dynamic Pan"),
                  {});

    menu.exec(globalPos);
}

}  // namespace irrigation::ui
