#pragma once

#include <QSize>
#include <QString>

class QCommandLineParser;
class QQmlApplicationEngine;

// Command-line options for running the window unattended: taking the
// README's screenshot, or checking a change by eye in light and dark mode.
// A normal launch passes none of them.
//
//   <app>.exe --color-scheme light --size 1280x800 --screenshot shot.png
struct LaunchOptions {
    QString screenshot;
    QSize size;
    int settleMs = 2000;

    // Declares the options (and --help and --version) on the parser.
    static void declare(QCommandLineParser &parser);
    // Reads them from a processed parser. --color-scheme takes effect here,
    // before any window is made.
    static LaunchOptions read(const QCommandLineParser &parser);

    // Once the window exists: size it, and with --screenshot, save it once it
    // has settled and quit.
    void apply(QQmlApplicationEngine &engine) const;
};
