// Relay Lift: vintage relay-logic elevators, every relay with its own coil
// and timing, and the mechanical floor selectors that drove them, simulated.

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QTimer>

#include "appinfo.h"
#include "backend.h"
#include "launchoptions.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    // The window's size and place are kept in the registry, under
    // HKEY_CURRENT_USER\Software\Relay Lift\relaylift.
    QCoreApplication::setOrganizationName(APP_DISPLAY_NAME);
    QCoreApplication::setApplicationName(APP_NAME);
    QCoreApplication::setApplicationVersion(APP_VERSION);
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    QQuickStyle::setStyle("FluentWinUI3");

    QCommandLineParser parser;
    LaunchOptions::declare(parser);
    parser.process(app);
    const LaunchOptions options = LaunchOptions::read(parser);

    Backend backend;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.loadFromModule(APP_NAME, "Main");
    if (engine.rootObjects().isEmpty())
        return EXIT_FAILURE;

    // The machine room is heard as well as seen. Audio starts once the window
    // is up, so opening the sound device never holds it back, and stays off
    // for a screenshot.
    if (options.screenshot.isEmpty())
        QTimer::singleShot(0, &backend, [&backend] { backend.setSoundOn(true); });

    options.apply(engine);
    return app.exec();
}
