#pragma once

#include <QString>
#include <Qt>
#include <cstdint>

namespace autoclicker {

enum class MouseButton {
    Left = 0,
    Right = 1,
    Middle = 2,
};

enum class ClickType {
    Single = 0,
    Double = 1,
};

enum class RepeatMode {
    Count = 0,
    UntilStopped = 1,
};

enum class PositionMode {
    CurrentLocation = 0,
    FixedLocation = 1,
};

enum class HotkeyMode {
    Toggle = 0,
    Hold = 1,
};

enum class BackendPreference {
    Auto = 0,
    UInput = 1,
    Ydotool = 2,
    X11 = 3,
};

struct HotkeyBinding {
    int qtKey = Qt::Key_F6;
    Qt::KeyboardModifiers modifiers = Qt::NoModifier;
    int evdevCode = 64;
    HotkeyMode mode = HotkeyMode::Toggle;

    QString displayString() const;
    bool isValid() const { return qtKey != 0 || evdevCode > 0; }
};

struct ClickConfig {
    int hours = 0;
    int minutes = 0;
    int seconds = 0;
    int milliseconds = 100;

    bool randomOffsetEnabled = false;
    int randomOffsetMs = 0;

    MouseButton button = MouseButton::Left;
    ClickType clickType = ClickType::Single;

    RepeatMode repeatMode = RepeatMode::UntilStopped;
    int repeatCount = 1;

    PositionMode positionMode = PositionMode::CurrentLocation;
    int posX = 0;
    int posY = 0;

    int64_t baseIntervalMs() const {
        return static_cast<int64_t>(hours) * 3600000LL +
               static_cast<int64_t>(minutes) * 60000LL +
               static_cast<int64_t>(seconds) * 1000LL +
               static_cast<int64_t>(milliseconds);
    }
};

struct BackendDiagnostics {
    QString sessionType;
    QString desktopEnv;
    QString activeClickBackend;
    QString clickBackendDetail;
    bool clickReady = false;

    QString activeHotkeyBackend;
    QString hotkeyBackendDetail;
    bool globalHotkeysReady = false;

    bool hasUInputAccess = false;
    bool hasYdotool = false;
    bool hasYdotoolSocket = false;
    bool hasHyprlandIpc = false;
    bool hasSlurp = false;
    bool hasEvdevAccess = false;
};

int qtKeyToEvdev(int qtKey);
int evdevToQtKey(int evdevCode);
QString qtKeyName(int qtKey);
QString formatHotkey(int qtKey, Qt::KeyboardModifiers modifiers);

}
