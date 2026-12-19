// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/ui/theme_contract.hpp"

#include <QApplication>
#include <QFont>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QRectF>
#include <QScreen>
#include <QSplashScreen>
#include <QSvgRenderer>

#include "style_tokens.hpp"

namespace irrigation::ui::style {

namespace {

constexpr int kSplashWidth = 480;
constexpr int kSplashHeight = 260;

qreal resolveDevicePixelRatio() {
    if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance())) {
        if (QScreen* screen = app->primaryScreen()) {
            return screen->devicePixelRatio();
        }
    }
    return 1.0;
}

QPixmap renderSplashPixmap(ThemeMode mode) {
    const detail::ThemeTokens tokens = detail::tokensFor(mode);
    const qreal dpr = resolveDevicePixelRatio();

    QPixmap pixmap(qRound(kSplashWidth * dpr), qRound(kSplashHeight * dpr));
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(tokens.surface);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    // Subtle top-right architectural drafting grid motif.
    QPen gridPen(tokens.borderSubtle, 1.0);
    painter.setPen(gridPen);
    constexpr int kGridStep = 24;
    for (int x = 288; x < kSplashWidth; x += kGridStep) {
        painter.drawLine(x, 0, x, kSplashHeight);
    }
    for (int y = 0; y < kSplashHeight; y += kGridStep) {
        painter.drawLine(288, y, kSplashWidth, y);
    }

    // Soft fade veil over grid edges for restrained polish.
    QLinearGradient fade(288.0, 0.0, 384.0, 0.0);
    fade.setColorAt(0.0, tokens.surface);
    QColor transparentSurface = tokens.surface;
    transparentSurface.setAlpha(0);
    fade.setColorAt(1.0, transparentSurface);
    painter.fillRect(QRectF(288.0, 0.0, 96.0, kSplashHeight), fade);

    // Crisp left accent bar along top edge.
    painter.fillRect(QRectF(0.0, 0.0, kSplashWidth, 3.0), tokens.accent);

    // Vector wordmark rendered directly from Qt resource.
    const QString wordmarkAsset =
        (mode == ThemeMode::Dark) ? QStringLiteral("wordmark-dark.svg")
                                  : QStringLiteral("wordmark-light.svg");
    QSvgRenderer wordmarkRenderer(brandingResourcePath(wordmarkAsset));
    if (wordmarkRenderer.isValid()) {
        wordmarkRenderer.render(&painter, QRectF(32.0, 44.0, 340.0, 56.0));
    }

    // Thin geometric divider rule.
    painter.setPen(QPen(tokens.border, 1.0));
    painter.drawLine(QPointF(32.0, 128.0), QPointF(kSplashWidth - 32.0, 128.0));
    painter.setPen(QPen(tokens.accent, 2.0));
    painter.drawLine(QPointF(32.0, 128.0), QPointF(96.0, 128.0));

    // Version & milestone line.
    QFont versionFont(QStringLiteral("Segoe UI"));
    versionFont.setPixelSize(12);
    versionFont.setWeight(QFont::DemiBold);
    painter.setFont(versionFont);
    painter.setPen(tokens.textPrimary);
    painter.drawText(QRectF(32.0, 146.0, kSplashWidth - 64.0, 20.0),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("Version 1.0.0  \u00B7  Agricultural Irrigation CAD & Hydraulic Design"));

    // Secondary workspace description.
    QFont subtitleFont(QStringLiteral("Segoe UI"));
    subtitleFont.setPixelSize(11);
    painter.setFont(subtitleFont);
    painter.setPen(tokens.textSecondary);
    painter.drawText(QRectF(32.0, 170.0, kSplashWidth - 64.0, 18.0),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("Cross-Platform Agricultural Irrigation Planning & Hydraulics"));

    // Startup status footer (zero artificial delay).
    QFont statusFont(QStringLiteral("Cascadia Mono"));
    statusFont.setStyleHint(QFont::Monospace);
    statusFont.setPixelSize(11);
    painter.setFont(statusFont);
    painter.setPen(tokens.textMuted);
    painter.drawText(QRectF(32.0, kSplashHeight - 40.0, kSplashWidth - 64.0, 18.0),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("Starting workspace..."));

    // Crisp outer hairline frame.
    painter.setPen(QPen(tokens.border, 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(QRectF(0.5, 0.5, kSplashWidth - 1.0, kSplashHeight - 1.0));

    return pixmap;
}

}  // namespace

std::unique_ptr<QSplashScreen> createSplashScreen(ThemeMode mode) {
    initStyleResources();
    auto splash = std::make_unique<QSplashScreen>(
        renderSplashPixmap(mode), Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint);
    return splash;
}

}  // namespace irrigation::ui::style
