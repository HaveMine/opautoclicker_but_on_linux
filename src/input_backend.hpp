#pragma once

#include "types.hpp"
#include <memory>

namespace autoclicker {

class IInputBackend {
public:
    virtual ~IInputBackend() = default;

    virtual QString name() const = 0;
    virtual QString detail() const = 0;
    virtual bool isReady() const = 0;

    virtual bool moveCursor(int x, int y) = 0;
    virtual bool pressButton(MouseButton button) = 0;
    virtual bool releaseButton(MouseButton button) = 0;
    virtual bool click(MouseButton button, ClickType type, bool useFixedPos, int x, int y,
                       int64_t intervalMs);
    virtual void releaseAll();
};

std::unique_ptr<IInputBackend> createInputBackend(BackendPreference pref);
BackendDiagnostics probeEnvironmentDiagnostics();

bool moveCursorHyprlandIpc(int x, int y);
bool dispatchHyprlandIpc(const QString &dispatchArgs);
bool isHyprlandIpcAvailable();
QString findYdotoolSocket();

}
