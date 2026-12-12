// relaylift — a relay-logic elevator and its mechanical floor selector, simulated.

#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "theme.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("relaylift");
    app.setApplicationVersion("0.2.0");

    // Settings (the window's size and place) live in the registry, under
    // HKEY_CURRENT_USER\Software\Relay Lift.
    app.setOrganizationName("Relay Lift");

    // On Windows the title bar and taskbar take the icon the .exe carries; on
    // Linux the .desktop file names it, and the compiled-in SVG covers a run
    // from the build folder.
    app.setDesktopFileName("relaylift");
#ifndef Q_OS_WIN
    app.setWindowIcon(QIcon::fromTheme("relaylift", QIcon(":/relaylift.svg")));
#endif

    // Fluent (WinUI 3) controls, which follow the system's light or dark mode
    // and accent as the Theme does. QT_QUICK_CONTROLS_STYLE still overrides it.
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
        QQuickStyle::setStyle("FluentWinUI3");

    // US English throughout, numbers included.
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));

    Theme theme;
    Backend backend;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/relaylift/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // The machine room is heard as well as seen. The audio output starts once
    // the window is up, so it never delays it, and not at all when the window
    // is only being drawn offscreen.
    if (qEnvironmentVariableIsEmpty("LOOK_SCREENSHOT"))
        QTimer::singleShot(0, &backend, [&backend] { backend.setSoundOn(true); });

    // For screenshots with nobody at the keyboard (the README's, or to check a
    // change): with LOOK_SCREENSHOT set, size the window to LOOK_SIZE when given,
    // press the keys in LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
