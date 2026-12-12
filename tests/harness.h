#pragma once

// For tests of the app's real window: load it from the app's QML module
// with a backend of the test's own, find what's in it by objectName, and
// keep every QML warning raised along the way.

#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QtTest>

#include "appinfo.h"

// The items below root with this objectName, in depth-first order: the order
// the QML declares them. Delegates of a Repeater, ListView or Loader are in
// the item tree but aren't QObject children, so QObject::findChild can't
// reach them. (Popups are the opposite: find those with findChild.)
inline QList<QQuickItem *> findItems(QQuickItem *root, const QString &objectName) {
    QList<QQuickItem *> found;
    QList<QQuickItem *> pending{root};
    while (!pending.isEmpty()) {
        QQuickItem *at = pending.takeLast();
        if (at != root && at->objectName() == objectName)
            found.append(at);
        const QList<QQuickItem *> children = at->childItems();
        for (auto child = children.crbegin(); child != children.crend(); ++child)
            pending.append(*child);
    }
    return found;
}

inline QQuickItem *findItem(QQuickItem *root, const QString &objectName) {
    return findItems(root, objectName).value(0);
}

// The main window, loaded as main() loads it but around the test's backend.
class AppWindow {
public:
    explicit AppWindow(QObject *backend) {
        QObject::connect(&m_engine, &QQmlEngine::warnings, &m_engine, [this](const QList<QQmlError> &errors) {
            for (const QQmlError &error : errors)
                m_warnings.append(error.toString());
        });
        m_engine.rootContext()->setContextProperty("backend", backend);
        m_engine.loadFromModule(APP_NAME, "Main");
        m_window = qobject_cast<QQuickWindow *>(m_engine.rootObjects().value(0));
    }

    // Whether the window loaded, came up and has the keyboard.
    [[nodiscard]] bool show() {
        if (!m_window || !QTest::qWaitForWindowExposed(m_window))
            return false;
        m_window->requestActivate();
        return QTest::qWaitForWindowActive(m_window);
    }

    QQuickWindow *window() const { return m_window; }
    QQmlApplicationEngine &engine() { return m_engine; }
    QQuickItem *item(const QString &objectName) const { return findItem(m_window->contentItem(), objectName); }
    QList<QQuickItem *> items(const QString &objectName) const {
        return findItems(m_window->contentItem(), objectName);
    }

    bool clean() const { return m_warnings.isEmpty(); }
    // The warnings so far, a line each, for a failing check to show.
    QString warnings() const { return m_warnings.join('\n'); }

private:
    QQmlApplicationEngine m_engine;
    QStringList m_warnings;
    QQuickWindow *m_window = nullptr;
};
