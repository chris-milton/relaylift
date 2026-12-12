#include "theme.h"

#include <QCoreApplication>
#include <QEvent>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QOperatingSystemVersion>
#include <QPalette>
#include <QStyleHints>
#include <cmath>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {

double luminance(const QColor &c) {
    auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    return .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
}

} // namespace

Theme::Theme(QObject *parent) : QObject(parent), m_followSystem(true) {
    // Windows 11 rounds its windows, flyouts and cards; Windows 10 is square.
#ifdef Q_OS_WIN
    m_radius = QOperatingSystemVersion::current() >= QOperatingSystemVersion::Windows11 ? 8 : 0;
#endif
    // Qt hears a change in Settings as a new color scheme or a new
    // application palette; a burst of them makes one reload.
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);
    if (qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] { m_debounce.start(); });
        QCoreApplication::instance()->installEventFilter(this);
    }
    reload();
}

Theme::Theme(bool light, const QColor &accent, QObject *parent) : QObject(parent) {
    apply(palette(light, accent));
}

Theme::~Theme() {
    if (m_followSystem && QCoreApplication::instance())
        QCoreApplication::instance()->removeEventFilter(this);
}

bool Theme::eventFilter(QObject *watched, QEvent *event) {
    if (watched == QCoreApplication::instance()
        && (event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::ThemeChange))
        m_debounce.start();
    return QObject::eventFilter(watched, event);
}

bool Theme::systemLight() {
    if (qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        if (const auto scheme = QGuiApplication::styleHints()->colorScheme(); scheme != Qt::ColorScheme::Unknown)
            return scheme == Qt::ColorScheme::Light;
    }
#ifdef Q_OS_WIN
    DWORD value = 1, size = sizeof value;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS)
        return value != 0;
#endif
    return true;
}

// Windows keeps seven shades of the user's accent in AccentPalette (light 3,
// 2, 1, the accent, dark 1, 2, 3); WinUI apps use light 2 on dark and dark 1
// on light. Without it, Qt's own accent stands in, shaded alike, and failing
// that Windows' default blue.
QColor Theme::systemAccent(bool light) {
#ifdef Q_OS_WIN
    BYTE shades[32] = {};
    DWORD size = sizeof shades;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent",
                     L"AccentPalette", RRF_RT_REG_BINARY, nullptr, shades, &size) == ERROR_SUCCESS
        && size >= 28) {
        const int i = light ? 4 : 1;
        return QColor(shades[i * 4], shades[i * 4 + 1], shades[i * 4 + 2]);
    }
#endif
    if (qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        const QColor accent = QGuiApplication::palette().color(QPalette::Accent);
        if (accent.isValid())
            return light ? accent.darker(120) : accent.lighter(160);
    }
    return light ? QColor("#005fb8") : QColor("#60cdff");
}

// WinUI 3's theme resources: the Mica base the window sits on, the card
// layer above it, its strokes and secondary text, and the system colors for
// success, caution and critical, in their light and dark variants.
Theme::Palette Theme::palette(bool light, const QColor &accent) {
    Palette palette;
    palette.light = light;
    auto &c = palette.colors;
    c.insert("accent", accent);
    if (light) {
        c.insert("background", QColor("#f3f3f3"));
        c.insert("lighter_background", QColor("#fbfbfb"));
        c.insert("foreground", QColor("#1b1b1b"));
        c.insert("selection", QColor("#e0e0e0"));
        c.insert("muted", QColor("#616161"));
        c.insert("red", QColor("#c42b1c"));
        c.insert("green", QColor("#0f7b0f"));
        c.insert("yellow", QColor("#9d5d00"));
        c.insert("orange", QColor("#ca5010"));
        c.insert("blue", QColor("#005fb8"));
        c.insert("magenta", QColor("#8764b8"));
        c.insert("cyan", QColor("#038387"));
    } else {
        c.insert("background", QColor("#202020"));
        c.insert("lighter_background", QColor("#2b2b2b"));
        c.insert("foreground", QColor("#ffffff"));
        c.insert("selection", QColor("#3d3d3d"));
        c.insert("muted", QColor("#a0a0a0"));
        c.insert("red", QColor("#ff99a4"));
        c.insert("green", QColor("#6ccb5f"));
        c.insert("yellow", QColor("#fce100"));
        c.insert("orange", QColor("#f7a35c"));
        c.insert("blue", QColor("#60cdff"));
        c.insert("magenta", QColor("#d6a8ff"));
        c.insert("cyan", QColor("#5ad4d4"));
    }
    return palette;
}

QColor Theme::color(const QString &key) const {
    return m_colors.value(key, m_colors.value("foreground"));
}

QVariantMap Theme::colors() const {
    QVariantMap colors;
    for (auto it = m_colors.begin(); it != m_colors.end(); ++it)
        colors.insert(it.key(), it.value());
    return colors;
}

// Black or white, whichever reads on the accent (WCAG relative luminance).
QColor Theme::accentForeground() const {
    return luminance(accent()) > .179 ? QColor("black") : QColor("white");
}

QString Theme::monoFamily() const {
    return QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
}

void Theme::apply(const Palette &palette) {
    if (palette.colors != m_colors || palette.light != m_light) {
        m_colors = palette.colors;
        m_light = palette.light;
        emit changed();
    }
}

void Theme::reload() {
    const bool light = systemLight();
    apply(palette(light, systemAccent(light)));
}
