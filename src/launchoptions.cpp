#include "launchoptions.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QStyleHints>
#include <QTimer>

void LaunchOptions::declare(QCommandLineParser &parser) {
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOptions({
        {"screenshot", "Save the window to <file> once it has settled, then quit.", "file"},
        {"size", "Size the window to <width>x<height>.", "size"},
        {"settle", "With --screenshot, wait <ms> milliseconds first (2000 if not given).", "ms"},
        {"color-scheme", "Draw in <mode> (light or dark), whatever Windows is set to.", "mode"},
    });
}

LaunchOptions LaunchOptions::read(const QCommandLineParser &parser) {
    LaunchOptions options;
    options.screenshot = parser.value("screenshot");
    const auto size = QRegularExpression("^(\\d+)x(\\d+)$").match(parser.value("size"));
    if (size.hasMatch())
        options.size = QSize(size.captured(1).toInt(), size.captured(2).toInt());
    if (parser.isSet("settle"))
        options.settleMs = parser.value("settle").toInt();

    const QString mode = parser.value("color-scheme").toLower();
    if (mode == "light")
        QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
    else if (mode == "dark")
        QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
    return options;
}

void LaunchOptions::apply(QQmlApplicationEngine &engine) const {
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (!window)
        return;
    if (size.isValid())
        window->resize(size);
    if (screenshot.isEmpty())
        return;
    QTimer::singleShot(settleMs, window, [window, file = screenshot] {
        QCoreApplication::exit(window->grabWindow().save(file) ? EXIT_SUCCESS : EXIT_FAILURE);
    });
}
