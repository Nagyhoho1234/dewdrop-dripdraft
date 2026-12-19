// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 IrrigationApp Contributors

#include <exception>
#include <new>

#include <QApplication>
#include <QMessageBox>
#include <QPointer>
#include <QString>

#include "irrigation/ui/theme_contract.hpp"
#include "main_window.hpp"
#include "number_locale.hpp"

namespace {

// Last line of defence: Qt is not exception safe, so a C++ exception that
// escapes a slot or event handler would otherwise reach the event loop and
// terminate the process, losing all unsaved work. UI -> core entry points
// catch exceptions themselves; anything that still slips through is reported
// here and the event is dropped so the user can save and restart.
class IrrigationApplication final : public QApplication {
public:
    using QApplication::QApplication;

    bool notify(QObject* receiver, QEvent* event) override {
        try {
            return QApplication::notify(receiver, event);
        } catch (const std::bad_alloc&) {
            reportUnexpectedError(QStringLiteral("Out of memory."));
        } catch (const std::exception& e) {
            reportUnexpectedError(QString::fromUtf8(e.what()));
        } catch (...) {
            reportUnexpectedError(QStringLiteral("Unknown error."));
        }
        return false;
    }

private:
    void reportUnexpectedError(const QString& detail) {
        if (reporting_) {
            return;  // Never recurse while the message box is up.
        }
        reporting_ = true;
        QMessageBox::critical(
            activeWindow(),
            QStringLiteral("Unexpected Error"),
            QStringLiteral("An unexpected internal error occurred:\n\n%1\n\n"
                           "The last operation may not have completed. Please save your "
                           "work (preferably with Save As) and restart the application.")
                .arg(detail));
        reporting_ = false;
    }

    bool reporting_ = false;
};

}  // namespace

int main(int argc, char* argv[]) {
    IrrigationApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("IrrigationApp"));
    app.setApplicationName(QStringLiteral("IrrigationApp"));
    app.setApplicationDisplayName(QStringLiteral("Dewdrop DripDraft"));

    // User-facing numbers follow the OS decimal separator; machine I/O stays "C".
    irrigation::ui::installSystemNumberFormat();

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
