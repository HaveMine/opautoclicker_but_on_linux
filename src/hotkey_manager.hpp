#pragma once

#include "types.hpp"

#include <QObject>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

namespace autoclicker {

class GlobalHotkeyManager : public QObject {
    Q_OBJECT

public:
    explicit GlobalHotkeyManager(QObject *parent = nullptr);
    ~GlobalHotkeyManager() override;

    bool start();
    void stop();

    void setBinding(const HotkeyBinding &binding);
    HotkeyBinding binding() const;

    void setPaused(bool paused);

    bool isGlobalActive() const { return globalActive_.load(std::memory_order_acquire); }
    QString backendName() const;
    QString backendDetail() const;

signals:
    void hotkeyTriggered();
    void hotkeyPressed();
    void hotkeyReleased();

private:
    bool startEvdev();
    void evdevLoop(std::vector<int> fds);

#ifdef HAVE_X11
    bool startX11();
    void x11Loop();
#endif

    void wakeThread();

    mutable std::mutex bindingMutex_;
    HotkeyBinding binding_;

    mutable std::mutex infoMutex_;
    QString backendName_ = QStringLiteral("In-window only");
    QString backendDetail_;

    std::atomic<bool> running_{false};
    std::atomic<bool> paused_{false};
    std::atomic<bool> globalActive_{false};
    std::atomic<bool> x11Regrab_{false};

    int wakePipe_[2] = {-1, -1};
    std::thread listenerThread_;
};

}
