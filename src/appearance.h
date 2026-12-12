#pragma once

#include <QColor>
#include <QObject>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

// What Windows asks of an app's looks, for QML to bind to as the Appearance
// singleton: light or dark mode and the accent color from Settings >
// Personalization > Colors, and around them the color roles a WinUI 3 app
// draws with. It follows Settings while the app runs.
class Appearance : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool dark READ dark NOTIFY changed)
    // The accent, in the shade that reads on this mode, and the text on it.
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor onAccent READ onAccent NOTIFY changed)
    // The window behind everything, a card raised on it, and a well sunk
    // into it (gauges, shafts, tracks).
    Q_PROPERTY(QColor window READ window NOTIFY changed)
    Q_PROPERTY(QColor card READ card NOTIFY changed)
    Q_PROPERTY(QColor sunken READ sunken NOTIFY changed)
    Q_PROPERTY(QColor text READ text NOTIFY changed)
    Q_PROPERTY(QColor textSecondary READ textSecondary NOTIFY changed)
    // Borders, dividers, and controls at rest.
    Q_PROPERTY(QColor stroke READ stroke NOTIFY changed)
    // Signal colors for lamps, faults and drawings, tuned to read on the window.
    Q_PROPERTY(QColor red READ red NOTIFY changed)
    Q_PROPERTY(QColor orange READ orange NOTIFY changed)
    Q_PROPERTY(QColor yellow READ yellow NOTIFY changed)
    Q_PROPERTY(QColor green READ green NOTIFY changed)
    Q_PROPERTY(QColor blue READ blue NOTIFY changed)
    Q_PROPERTY(QColor magenta READ magenta NOTIFY changed)
    Q_PROPERTY(QColor cyan READ cyan NOTIFY changed)
    // Windows 11 rounds its cards and flyouts; Windows 10 leaves them square.
    Q_PROPERTY(int cornerRadius READ cornerRadius CONSTANT)

public:
    struct Colors {
        QColor accent, onAccent;
        QColor window, card, sunken;
        QColor text, textSecondary, stroke;
        QColor red, orange, yellow, green, blue, magenta, cyan;
        bool operator==(const Colors &) const = default;
    };

    // The full set of roles for a dark or light window around an accent.
    static Colors colorsFor(bool dark, const QColor &accent);
    // What Settings asks for now: dark mode, and the accent shaded for it.
    static bool systemDark();
    static QColor systemAccent(bool dark);

    explicit Appearance(QObject *parent = nullptr);
    ~Appearance() override;

    bool dark() const { return m_dark; }
    QColor accent() const { return m_colors.accent; }
    QColor onAccent() const { return m_colors.onAccent; }
    QColor window() const { return m_colors.window; }
    QColor card() const { return m_colors.card; }
    QColor sunken() const { return m_colors.sunken; }
    QColor text() const { return m_colors.text; }
    QColor textSecondary() const { return m_colors.textSecondary; }
    QColor stroke() const { return m_colors.stroke; }
    QColor red() const { return m_colors.red; }
    QColor orange() const { return m_colors.orange; }
    QColor yellow() const { return m_colors.yellow; }
    QColor green() const { return m_colors.green; }
    QColor blue() const { return m_colors.blue; }
    QColor magenta() const { return m_colors.magenta; }
    QColor cyan() const { return m_colors.cyan; }
    int cornerRadius() const { return m_cornerRadius; }

signals:
    void changed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refresh();

    bool m_dark = false;
    Colors m_colors;
    int m_cornerRadius = 0;
    // Changing a setting sends Qt several events in a row; they're gathered
    // into one refresh.
    QTimer m_settle;
};
