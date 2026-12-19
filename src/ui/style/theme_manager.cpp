// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/ui/theme_contract.hpp"

#include <mutex>

#include <QApplication>
#include <QFile>
#include <QPalette>
#include <QStyleFactory>

#include "style_tokens.hpp"

static void initDesignResourcesImpl() {
    Q_INIT_RESOURCE(irrigation_design_assets);
}

namespace irrigation::ui::style {

namespace {

ThemeMode g_currentTheme = ThemeMode::Light;
std::once_flag g_resourcesInitFlag;

void applyColorGroupRoles(QPalette& palette,
                          QPalette::ColorGroup group,
                          const detail::ThemeTokens& t,
                          bool disabled) {
    const QColor textColor = disabled ? t.textDisabled : t.textPrimary;
    const QColor windowBg = t.windowBg;
    const QColor baseBg = disabled ? t.windowBg : t.surface;
    const QColor buttonBg = disabled ? t.surfaceSunken : t.surfaceElevated;
    const QColor highlightBg =
        (group == QPalette::Active) ? t.selectionBg : (disabled ? t.surfaceSunken : t.surfaceHover);
    const QColor highlightedText =
        disabled ? t.textDisabled : ((group == QPalette::Active) ? t.selectionText : t.textPrimary);

    palette.setColor(group, QPalette::Window, windowBg);
    palette.setColor(group, QPalette::WindowText, textColor);
    palette.setColor(group, QPalette::Base, baseBg);
    palette.setColor(group, QPalette::AlternateBase, t.surfaceElevated);
    palette.setColor(group, QPalette::Text, textColor);
    palette.setColor(group, QPalette::PlaceholderText, t.textMuted);
    palette.setColor(group, QPalette::Button, buttonBg);
    palette.setColor(group, QPalette::ButtonText, textColor);
    palette.setColor(group, QPalette::BrightText, t.accentText);
    palette.setColor(group, QPalette::ToolTipBase, t.tooltipBg);
    palette.setColor(group, QPalette::ToolTipText, t.tooltipText);
    palette.setColor(group, QPalette::Highlight, highlightBg);
    palette.setColor(group, QPalette::HighlightedText, highlightedText);
    palette.setColor(group, QPalette::Link, disabled ? t.textDisabled : t.accent);
    palette.setColor(group, QPalette::LinkVisited, disabled ? t.textDisabled : t.accentPressed);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    palette.setColor(group, QPalette::Accent, disabled ? t.borderStrong : t.accent);
#endif

    palette.setColor(group, QPalette::Light, t.surface);
    palette.setColor(group, QPalette::Midlight, t.surfaceElevated);
    palette.setColor(group, QPalette::Mid, t.border);
    palette.setColor(group, QPalette::Dark, t.borderStrong);
    palette.setColor(group, QPalette::Shadow, t.surfaceSunken);
}

}  // namespace

void initStyleResources() {
    std::call_once(g_resourcesInitFlag, &initDesignResourcesImpl);
}

ThemeMode currentTheme() {
    return g_currentTheme;
}

void applyTheme(QApplication& app, ThemeMode mode) {
    initStyleResources();
    g_currentTheme = mode;

    // Ensure consistent cross-platform Fusion base metrics before layering QSS.
    if (QStyleFactory::keys().contains(QStringLiteral("Fusion"))) {
        app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    }

    app.setPalette(buildPalette(mode));
    app.setStyleSheet(loadStyleSheet(mode));
}

QString loadStyleSheet(ThemeMode mode) {
    initStyleResources();
    const QString path = (mode == ThemeMode::Dark)
                             ? QStringLiteral(":/themes/dark.qss")
                             : QStringLiteral(":/themes/light.qss");
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

QPalette buildPalette(ThemeMode mode) {
    const detail::ThemeTokens tokens = detail::tokensFor(mode);
    QPalette palette;
    applyColorGroupRoles(palette, QPalette::Active, tokens, false);
    applyColorGroupRoles(palette, QPalette::Inactive, tokens, false);
    applyColorGroupRoles(palette, QPalette::Disabled, tokens, true);
    return palette;
}

}  // namespace irrigation::ui::style
