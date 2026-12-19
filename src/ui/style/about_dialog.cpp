// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include "irrigation/ui/theme_contract.hpp"

#include <QDialog>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSvgWidget>
#include <QVBoxLayout>

#include "style_tokens.hpp"

namespace irrigation::ui::style {

std::unique_ptr<QDialog> createAboutDialog(QWidget* parent, ThemeMode mode) {
    initStyleResources();
    const detail::ThemeTokens tokens = detail::tokensFor(mode);

    auto dialog = std::make_unique<QDialog>(parent);
    dialog->setWindowTitle(QStringLiteral("About Dewdrop DripDraft"));
    dialog->setModal(true);
    dialog->setFixedSize(480, 360);
    dialog->setWindowIcon(appIcon());

    auto* root = new QVBoxLayout(dialog.get());
    root->setContentsMargins(24, 24, 24, 20);
    root->setSpacing(12);

    // Header: vector wordmark.
    const QString wordmarkAsset =
        (mode == ThemeMode::Dark) ? QStringLiteral("wordmark-dark.svg")
                                  : QStringLiteral("wordmark-light.svg");
    auto* wordmark = new QSvgWidget(brandingResourcePath(wordmarkAsset), dialog.get());
    wordmark->setFixedSize(340, 56);
    root->addWidget(wordmark, 0, Qt::AlignLeft);

    // Version line.
    auto* versionLabel =
        new QLabel(QStringLiteral("Version 1.0.0  \u00B7  Agricultural Irrigation CAD & Hydraulic Design"), dialog.get());
    QFont versionFont = versionLabel->font();
    versionFont.setPixelSize(12);
    versionFont.setWeight(QFont::DemiBold);
    versionLabel->setFont(versionFont);
    root->addWidget(versionLabel);

    // Thin divider rule.
    auto* dividerTop = new QFrame(dialog.get());
    dividerTop->setObjectName(QStringLiteral("horizontalDivider"));
    dividerTop->setFrameShape(QFrame::HLine);
    root->addWidget(dividerTop);

    // Engineering architecture summary.
    auto* descriptionLabel = new QLabel(
        QStringLiteral(
            "Dewdrop DripDraft is a cross-platform agricultural irrigation "
            "planning and hydraulic CAD application built in C++20 and Qt 6.\n\n"
            "Architecture separates the pure C++20 domain, hydraulic solver, "
            "catalog, and deterministic .irrproj persistence core from the Qt "
            "desktop shell and vector design system."),
        dialog.get());
    descriptionLabel->setWordWrap(true);
    descriptionLabel->setProperty("role", QStringLiteral("secondary"));
    root->addWidget(descriptionLabel);

    // Technical attribution & license card.
    auto* infoCard = new QFrame(dialog.get());
    infoCard->setObjectName(QStringLiteral("surfaceCard"));
    auto* cardLayout = new QVBoxLayout(infoCard);
    cardLayout->setContentsMargins(12, 10, 12, 10);
    cardLayout->setSpacing(4);

    auto* techLabel = new QLabel(
        QStringLiteral("Runtime: C++20  \u00B7  Qt 6.8.3 Widgets & SVG  \u00B7  CMake"), infoCard);
    QFont monoFont(QStringLiteral("Cascadia Mono"));
    monoFont.setStyleHint(QFont::Monospace);
    monoFont.setPixelSize(11);
    techLabel->setFont(monoFont);
    techLabel->setStyleSheet(QStringLiteral("color: %1;").arg(tokens.textSecondary.name()));
    cardLayout->addWidget(techLabel);

    auto* licenseLabel = new QLabel(
        QStringLiteral(
            "License: GNU General Public License v3.0 (GPL-3.0). See LICENSE and "
            "THIRD_PARTY_NOTICES.\n"
            "Visual Assets: Original scalable SVG icons & branding "
            "authored for Dewdrop DripDraft (see resources/icons/LICENSE.md)."),
        infoCard);
    licenseLabel->setWordWrap(true);
    licenseLabel->setProperty("role", QStringLiteral("muted"));
    cardLayout->addWidget(licenseLabel);

    root->addWidget(infoCard);
    root->addStretch(1);

    // Bottom button row.
    auto* buttonRow = new QHBoxLayout();
    buttonRow->setContentsMargins(0, 4, 0, 0);
    auto* noticeLabel =
        new QLabel(QStringLiteral("Dewdrop DripDraft  \u00B7  GPL-3.0"), dialog.get());
    noticeLabel->setProperty("role", QStringLiteral("muted"));
    buttonRow->addWidget(noticeLabel);
    buttonRow->addStretch(1);

    auto* closeButton = new QPushButton(QStringLiteral("Close"), dialog.get());
    closeButton->setProperty("primary", true);
    closeButton->setDefault(true);
    closeButton->setMinimumWidth(84);
    QObject::connect(closeButton, &QPushButton::clicked, dialog.get(), &QDialog::accept);
    buttonRow->addWidget(closeButton);

    root->addLayout(buttonRow);
    return dialog;
}

}  // namespace irrigation::ui::style
