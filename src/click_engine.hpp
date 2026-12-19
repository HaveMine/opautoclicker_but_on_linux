#pragma once

#include "input_backend.hpp"
#include "types.hpp"

#include <QObject>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace autoclicker {

class ClickEngine : public QObject {
    Q_OBJECT

public:
    explicit ClickEngine(std::shared_ptr<IInputBackend> backend, QObject *parent = nullptr);
    ~ClickEngine() override;

    void setBackend(std::shared_ptr<IInputBackend> backend);
    std::shared_ptr<IInputBackend> backend() const;

    bool start(const ClickConfig &config);
    void stop();
    bool isRunning() const { return running_.load(std::memory_order_acquire); }
    uint64_t totalClicks() const { return clickCount_.load(std::memory_order_relaxed); }

signals:
    void started();
    void stopped(quint64 totalClicks);
    void clickCountUpdated(quint64 count);
    void errorOccurred(const QString &message);

private:
    void workerLoop(ClickConfig config, std::shared_ptr<IInputBackend> backend);

    mutable std::mutex backendMutex_;
    std::shared_ptr<IInputBackend> backend_;

    std::mutex stateMutex_;
    std::condition_variable stopCv_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stopRequested_{false};
    std::atomic<uint64_t> clickCount_{0};
    std::thread worker_;
};

}
