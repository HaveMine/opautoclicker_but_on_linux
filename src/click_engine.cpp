#include "click_engine.hpp"

#include <algorithm>
#include <chrono>
#include <random>

namespace autoclicker {

ClickEngine::ClickEngine(std::shared_ptr<IInputBackend> backend, QObject *parent)
    : QObject(parent), backend_(std::move(backend)) {}

ClickEngine::~ClickEngine() {
    stop();
}

void ClickEngine::setBackend(std::shared_ptr<IInputBackend> backend) {
    stop();
    std::lock_guard<std::mutex> lock(backendMutex_);
    backend_ = std::move(backend);
}

std::shared_ptr<IInputBackend> ClickEngine::backend() const {
    std::lock_guard<std::mutex> lock(backendMutex_);
    return backend_;
}

bool ClickEngine::start(const ClickConfig &config) {
    if (running_.load(std::memory_order_acquire)) {
        return false;
    }

    auto currentBackend = backend();
    if (!currentBackend || !currentBackend->isReady()) {
        const QString reason = currentBackend
                                   ? currentBackend->detail()
                                   : QStringLiteral("No input backend initialized.");
        emit errorOccurred(reason);
        return false;
    }

    if (worker_.joinable()) {
        worker_.join();
    }

    clickCount_.store(0, std::memory_order_relaxed);
    stopRequested_.store(false, std::memory_order_release);
    running_.store(true, std::memory_order_release);

    emit started();
    worker_ = std::thread(&ClickEngine::workerLoop, this, config, std::move(currentBackend));
    return true;
}

void ClickEngine::stop() {
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        stopRequested_.store(true, std::memory_order_release);
    }
    stopCv_.notify_all();

    if (worker_.joinable()) {
        if (worker_.get_id() != std::this_thread::get_id()) {
            worker_.join();
        }
    }
}

void ClickEngine::workerLoop(ClickConfig config, std::shared_ptr<IInputBackend> backend) {
    using Clock = std::chrono::steady_clock;

    const int64_t baseMs = std::max<int64_t>(1, config.baseIntervalMs());
    const bool useFixedPos = (config.positionMode == PositionMode::FixedLocation);
    const int maxRepeats = (config.repeatMode == RepeatMode::Count)
                               ? std::max(1, config.repeatCount)
                               : -1;

    std::mt19937_64 rng(std::random_device{}());
    std::uniform_int_distribution<int64_t> jitterDist(
        config.randomOffsetEnabled && config.randomOffsetMs > 0 ? -config.randomOffsetMs : 0,
        config.randomOffsetEnabled && config.randomOffsetMs > 0 ? config.randomOffsetMs : 0);

    auto nextWake = Clock::now();
    auto lastUiEmit = Clock::now();
    uint64_t performed = 0;
    QString errorMsg;

    while (!stopRequested_.load(std::memory_order_acquire)) {
        const bool ok = backend->click(config.button, config.clickType, useFixedPos,
                                       config.posX, config.posY, baseMs);
        if (!ok) {
            errorMsg = QStringLiteral("Click injection failed on backend '%1'.").arg(backend->name());
            break;
        }

        ++performed;
        clickCount_.store(performed, std::memory_order_relaxed);

        const auto now = Clock::now();
        if (now - lastUiEmit >= std::chrono::milliseconds(50)) {
            lastUiEmit = now;
            emit clickCountUpdated(static_cast<quint64>(performed));
        }

        if (maxRepeats > 0 && static_cast<int>(performed) >= maxRepeats) {
            break;
        }

        int64_t delayMs = baseMs;
        if (config.randomOffsetEnabled && config.randomOffsetMs > 0) {
            delayMs = std::max<int64_t>(1, baseMs + jitterDist(rng));
            nextWake = Clock::now() + std::chrono::milliseconds(delayMs);
        } else {
            nextWake += std::chrono::milliseconds(delayMs);

            const auto afterClick = Clock::now();
            if (nextWake < afterClick) {
                nextWake = afterClick;
            }
        }

        std::unique_lock<std::mutex> lock(stateMutex_);
        if (stopCv_.wait_until(lock, nextWake,
                               [this]() { return stopRequested_.load(std::memory_order_acquire); })) {
            break;
        }
    }

    backend->releaseAll();
    running_.store(false, std::memory_order_release);

    emit clickCountUpdated(static_cast<quint64>(performed));
    if (!errorMsg.isEmpty()) {
        emit errorOccurred(errorMsg);
    }
    emit stopped(static_cast<quint64>(performed));
}

}
