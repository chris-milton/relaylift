#include "appearance.h"

#include <QEvent>
#include <QGuiApplication>
#include <QOperatingSystemVersion>
#include <QPalette>
#include <QStyleHints>
#include <cmath>
#include <windows.h>

namespace {

const wchar_t PersonalizeKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
const wchar_t AccentKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent";

// WCAG relative luminance: 0 for black, 1 for white.
double relativeLuminance(const QColor &color) {
    const auto channel = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
    return 0.2126 * channel(color.redF()) + 0.7152 * channel(color.greenF()) + 0.0722 * channel(color.blueF());
}

} // namespace

Appearance::Appearance(QObject *parent) : QObject(parent) {
    if (QOperatingSystemVersion::current() >= QOperatingSystemVersion::Windows11)
        m_cornerRadius = 8;

    m_settle.setSingleShot(true);
    m_settle.setInterval(60);
    connect(&m_settle, &QTimer::timeout, this, &Appearance::refresh);
    if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        connect(app->styleHints(), &QStyleHints::colorSchemeChanged, &m_settle, qOverload<>(&QTimer::start));
        app->installEventFilter(this);
    }
    refresh();
}

Appearance::~Appearance() {
    if (auto *app = QCoreApplication::instance())
        app->removeEventFilter(this);
}

// A new accent arrives as a new application palette; a new mode, as a
// theme change.
bool Appearance::eventFilter(QObject *watched, QEvent *event) {
    if (watched == QCoreApplication::instance()
        && (event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::ThemeChange))
        m_settle.start();
    return QObject::eventFilter(watched, event);
}

void Appearance::refresh() {
    const bool dark = systemDark();
    const Colors colors = colorsFor(dark, systemAccent(dark));
    if (dark == m_dark && colors == m_colors)
        return;
    m_dark = dark;
    m_colors = colors;
    emit changed();
}

bool Appearance::systemDark() {
    // Qt knows the mode, including one the app asked for itself.
    if (qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        const Qt::ColorScheme scheme = QGuiApplication::styleHints()->colorScheme();
        if (scheme != Qt::ColorScheme::Unknown)
            return scheme == Qt::ColorScheme::Dark;
    }
    // Without a window system (the tests), ask the registry.
    DWORD appsUseLight = 1;
    DWORD size = sizeof appsUseLight;
    RegGetValueW(HKEY_CURRENT_USER, PersonalizeKey, L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr,
                 &appsUseLight, &size);
    return appsUseLight == 0;
}

QColor Appearance::systemAccent(bool dark) {
    // AccentPalette holds the accent in seven shades, lightest first, four
    // bytes (RGBA) each. WinUI draws with the second lightest on a dark
    // window and the first darker one on a light window.
    BYTE shades[32] = {};
    DWORD size = sizeof shades;
    if (RegGetValueW(HKEY_CURRENT_USER, AccentKey, L"AccentPalette", RRF_RT_REG_BINARY, nullptr, shades, &size)
            == ERROR_SUCCESS
        && size >= 7 * 4) {
        const BYTE *shade = shades + 4 * (dark ? 1 : 4);
        return QColor(shade[0], shade[1], shade[2]);
    }
    if (qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        const QColor accent = QGuiApplication::palette().color(QPalette::Accent);
        if (accent.isValid())
            return dark ? accent.lighter(160) : accent.darker(120);
    }
    // Windows' own default blue.
    return dark ? QColor(0x60, 0xcd, 0xff) : QColor(0x00, 0x5f, 0xb8);
}

// The window, card and stroke colors are WinUI 3's solid theme resources;
// the signal colors follow its system colors (critical, success, caution)
// and the matching hues from the Windows accent swatches.
Appearance::Colors Appearance::colorsFor(bool dark, const QColor &accent) {
    Colors c;
    c.accent = accent;
    c.onAccent = relativeLuminance(accent) > 0.179 ? QColor(Qt::black) : QColor(Qt::white);
    if (dark) {
        c.window = QColor(0x20, 0x20, 0x20);
        c.card = QColor(0x2b, 0x2b, 0x2b);
        c.sunken = QColor(0x19, 0x19, 0x19);
        c.text = QColor(0xff, 0xff, 0xff);
        c.textSecondary = QColor(0xa0, 0xa0, 0xa0);
        c.stroke = QColor(0x3d, 0x3d, 0x3d);
        c.red = QColor(0xff, 0x99, 0xa4);
        c.orange = QColor(0xf7, 0xa3, 0x5c);
        c.yellow = QColor(0xfc, 0xe1, 0x00);
        c.green = QColor(0x6c, 0xcb, 0x5f);
        c.blue = QColor(0x60, 0xcd, 0xff);
        c.magenta = QColor(0xd6, 0xa8, 0xff);
        c.cyan = QColor(0x5a, 0xd4, 0xd4);
    } else {
        c.window = QColor(0xf3, 0xf3, 0xf3);
        c.card = QColor(0xfb, 0xfb, 0xfb);
        c.sunken = QColor(0xe6, 0xe6, 0xe6);
        c.text = QColor(0x1b, 0x1b, 0x1b);
        c.textSecondary = QColor(0x61, 0x61, 0x61);
        c.stroke = QColor(0xd1, 0xd1, 0xd1);
        c.red = QColor(0xc4, 0x2b, 0x1c);
        c.orange = QColor(0xca, 0x50, 0x10);
        c.yellow = QColor(0x9d, 0x5d, 0x00);
        c.green = QColor(0x0f, 0x7b, 0x0f);
        c.blue = QColor(0x00, 0x5f, 0xb8);
        c.magenta = QColor(0x87, 0x64, 0xb8);
        c.cyan = QColor(0x03, 0x83, 0x87);
    }
    return c;
}
