// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include <QApplication>

#include "irrigation/ui/theme_contract.hpp"
#include "main_window.hpp"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("IrrigationApp"));
    app.setApplicationName(QStringLiteral("IrrigationApp"));
    app.setApplicationDisplayName(QStringLiteral("Dewdrop DripDraft"));

    constexpr auto kDefaultTheme = irrigation::ui::style::ThemeMode::Light;
    irrigation::ui::style::applyTheme(app, kDefaultTheme);
    app.setWindowIcon(irrigation::ui::style::appIcon());

    auto splash = irrigation::ui::style::createSplashScreen(kDefaultTheme);
    if (splash) {
        splash->show();
        app.processEvents();
    }

    irrigation::ui::MainWindow window;
    window.show();

    if (splash) {
        splash->finish(&window);
    }

    return app.exec();
}
