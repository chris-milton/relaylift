#pragma once

#include <QColor>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

// The window's colors, as a Windows 11 app has them: the system's light or
// dark mode and accent color, with the Fluent (WinUI 3) palette around them,
// followed live as they change in Settings > Personalization > Colors.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)
    Q_PROPERTY(bool light READ light NOTIFY changed)
    Q_PROPERTY(int radius READ radius CONSTANT)
    // The platform's fixed-pitch font (Cascadia Mono or Consolas on Windows),
    // for tables of figures.
    Q_PROPERTY(QString monoFamily READ monoFamily CONSTANT)

public:
    // Follows the system.
    explicit Theme(QObject *parent = nullptr);
    // Fixed, whatever the system says: for tests.
    Theme(bool light, const QColor &accent, QObject *parent = nullptr);
    ~Theme() override;

    QColor accent() const { return color("accent"); }
    QColor accentForeground() const;
    QColor background() const { return color("background"); }
    QColor foreground() const { return color("foreground"); }
    QVariantMap colors() const;
    bool light() const { return m_light; }
    int radius() const { return m_radius; }
    QString monoFamily() const;

    struct Palette {
        QHash<QString, QColor> colors;
        bool light = false;
    };
    // The Fluent palette for a light or dark window, around this accent.
    static Palette palette(bool light, const QColor &accent);
    // Whether the system asks apps for light mode, and its accent in the
    // shade WinUI uses on that mode.
    static bool systemLight();
    static QColor systemAccent(bool light);

signals:
    void changed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QColor color(const QString &key) const;
    void apply(const Palette &palette);
    void reload();

    bool m_followSystem = false;
    QHash<QString, QColor> m_colors;
    bool m_light = false;
    int m_radius = 8;
    QTimer m_debounce;
};
