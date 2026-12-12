import QtCore
import QtQuick

// Remembers the window's place and size, and whether it was maximized, as a
// Windows app does: in the registry, under HKEY_CURRENT_USER\Software\<the
// app's organization name>\<app>\Window. They come back on the next start,
// as long as that place is still on one of the screens.
QtObject {
    id: state
    required property Window window

    readonly property Settings settings: Settings { category: "Window" }

    // Enough of the title bar on some screen to grab it by.
    function onScreen(x, y, width) {
        const screens = Qt.application.screens
        for (let i = 0; i < screens.length; ++i) {
            const s = screens[i]
            if (x + width - 80 > s.virtualX && x + 80 < s.virtualX + s.width
                    && y >= s.virtualY - 8 && y + 40 < s.virtualY + s.height)
                return true
        }
        return false
    }

    Component.onCompleted: {
        const x = Number(settings.value("x", 0)), y = Number(settings.value("y", 0))
        const width = Number(settings.value("width", 0)), height = Number(settings.value("height", 0))
        if (width >= window.minimumWidth && height >= window.minimumHeight && onScreen(x, y, width)) {
            window.x = x
            window.y = y
            window.width = width
            window.height = height
        }
        // The registry gives back a bool as the text "true".
        const maximized = settings.value("maximized", false)
        if (maximized === true || maximized === "true")
            window.visibility = Window.Maximized
    }

    property Connections saver: Connections {
        target: state.window
        function onClosing() {
            const maximized = state.window.visibility === Window.Maximized
            state.settings.setValue("maximized", maximized)
            // A maximized window keeps the size it will go back to.
            if (!maximized && state.window.visibility !== Window.Minimized) {
                state.settings.setValue("x", state.window.x)
                state.settings.setValue("y", state.window.y)
                state.settings.setValue("width", state.window.width)
                state.settings.setValue("height", state.window.height)
            }
            state.settings.sync()
        }
    }
}
