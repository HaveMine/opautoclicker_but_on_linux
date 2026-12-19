#include "click_engine.hpp"
#include "input_backend.hpp"
#include "types.hpp"

#include <QCoreApplication>
#include <atomic>
#include <chrono>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

using namespace autoclicker;

namespace {

int g_failures = 0;

#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        if (!(cond)) {                                                        \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " — "   \
                      << (msg) << "\n";                                       \
            ++g_failures;                                                     \
        }                                                                     \
    } while (0)

class MockBackend final : public IInputBackend {
public:
    explicit MockBackend(bool ready = true) : ready_(ready) {}

    QString name() const override { return QStringLiteral("Mock"); }
    QString detail() const override { return QStringLiteral("In-memory mock backend"); }
    bool isReady() const override { return ready_; }

    bool moveCursor(int x, int y) override {
        std::lock_guard<std::mutex> lock(mu_);
        moves_.push_back({x, y});
        return true;
    }

    bool pressButton(MouseButton button) override {
        std::lock_guard<std::mutex> lock(mu_);
        presses_.push_back(button);
        return true;
    }

    bool releaseButton(MouseButton button) override {
        std::lock_guard<std::mutex> lock(mu_);
        releases_.push_back(button);
        return true;
    }

    void releaseAll() override {
        ++releaseAllCount_;
    }

    size_t pressCount() const {
        std::lock_guard<std::mutex> lock(mu_);
        return presses_.size();
    }

    size_t releaseCount() const {
        std::lock_guard<std::mutex> lock(mu_);
        return releases_.size();
    }

    std::vector<MouseButton> presses() const {
        std::lock_guard<std::mutex> lock(mu_);
        return presses_;
    }

    std::vector<std::pair<int, int>> moves() const {
        std::lock_guard<std::mutex> lock(mu_);
        return moves_;
    }

    int releaseAllCount() const { return releaseAllCount_.load(); }

private:
    bool ready_;
    mutable std::mutex mu_;
    std::vector<MouseButton> presses_;
    std::vector<MouseButton> releases_;
    std::vector<std::pair<int, int>> moves_;
    std::atomic<int> releaseAllCount_{0};
};

void testIntervalMath() {
    ClickConfig cfg;
    cfg.hours = 1;
    cfg.minutes = 2;
    cfg.seconds = 3;
    cfg.milliseconds = 456;
    CHECK(cfg.baseIntervalMs() == 3723456LL, "baseIntervalMs calculation mismatch");
}

void testKeyMappings() {
    CHECK(qtKeyToEvdev(Qt::Key_F6) == 64, "Qt::Key_F6 should map to KEY_F6 (64)");
    CHECK(evdevToQtKey(64) == Qt::Key_F6, "KEY_F6 should map back to Qt::Key_F6");
    CHECK(qtKeyToEvdev(Qt::Key_A) > 0, "Qt::Key_A should map to non-zero evdev code");
    CHECK(evdevToQtKey(qtKeyToEvdev(Qt::Key_A)) == Qt::Key_A, "A roundtrip failed");

    HotkeyBinding b;
    b.qtKey = Qt::Key_F6;
    b.modifiers = Qt::NoModifier;
    CHECK(b.displayString() == QStringLiteral("F6"), "F6 displayString mismatch");

    b.modifiers = Qt::ControlModifier | Qt::ShiftModifier;
    b.qtKey = Qt::Key_X;
    CHECK(b.displayString() == QStringLiteral("Ctrl+Shift+X"), "Ctrl+Shift+X displayString mismatch");
}

void testRepeatSingleClick() {
    auto mock = std::make_shared<MockBackend>(true);
    ClickEngine engine(mock);

    ClickConfig cfg;
    cfg.milliseconds = 5;
    cfg.button = MouseButton::Right;
    cfg.clickType = ClickType::Single;
    cfg.repeatMode = RepeatMode::Count;
    cfg.repeatCount = 5;
    cfg.positionMode = PositionMode::CurrentLocation;

    CHECK(engine.start(cfg), "Engine should start");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (engine.isRunning() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    engine.stop();

    CHECK(!engine.isRunning(), "Engine should finish automatically after repeatCount");
    CHECK(engine.totalClicks() == 5, "totalClicks should be 5");
    CHECK(mock->pressCount() == 5, "pressCount should be 5");
    CHECK(mock->releaseCount() == 5, "releaseCount should be 5");
    CHECK(mock->moves().empty(), "CurrentLocation should not move cursor");
    CHECK(mock->releaseAllCount() >= 1, "releaseAll should be called on stop");
    for (auto btn : mock->presses()) {
        CHECK(btn == MouseButton::Right, "Expected MouseButton::Right");
    }
}

void testDoubleClickAndFixedPosition() {
    auto mock = std::make_shared<MockBackend>(true);
    ClickEngine engine(mock);

    ClickConfig cfg;
    cfg.milliseconds = 15;
    cfg.button = MouseButton::Middle;
    cfg.clickType = ClickType::Double;
    cfg.repeatMode = RepeatMode::Count;
    cfg.repeatCount = 3;
    cfg.positionMode = PositionMode::FixedLocation;
    cfg.posX = 420;
    cfg.posY = 777;

    CHECK(engine.start(cfg), "Engine should start for double click");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (engine.isRunning() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    engine.stop();

    CHECK(engine.totalClicks() == 3, "3 double-click cycles should be counted");
    CHECK(mock->pressCount() == 6, "3 double clicks should emit 6 button presses");
    CHECK(mock->releaseCount() == 6, "3 double clicks should emit 6 button releases");
    CHECK(mock->moves().size() == 3, "FixedLocation should move cursor once per cycle");
    for (const auto &pt : mock->moves()) {
        CHECK(pt.first == 420 && pt.second == 777, "Cursor move coordinates mismatch");
    }
}

void testInstantStopDuringLongInterval() {
    auto mock = std::make_shared<MockBackend>(true);
    ClickEngine engine(mock);

    ClickConfig cfg;
    cfg.seconds = 10;
    cfg.milliseconds = 0;
    cfg.repeatMode = RepeatMode::UntilStopped;

    CHECK(engine.start(cfg), "Engine should start");
    std::this_thread::sleep_for(std::chrono::milliseconds(30));

    const auto t0 = std::chrono::steady_clock::now();
    engine.stop();
    const auto elapsedMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0)
            .count();

    CHECK(!engine.isRunning(), "Engine should be stopped");
    CHECK(elapsedMs < 200, "Stop should interrupt long sleep almost instantaneously");
    CHECK(engine.totalClicks() >= 1, "At least the initial click should have occurred");
}

void testUnavailableBackendFailsGracefully() {
    auto mock = std::make_shared<MockBackend>(false);
    ClickEngine engine(mock);

    bool gotError = false;
    QObject::connect(&engine, &ClickEngine::errorOccurred, [&](const QString &) {
        gotError = true;
    });

    ClickConfig cfg;
    cfg.milliseconds = 10;
    CHECK(!engine.start(cfg), "Start should return false when backend is not ready");
    CHECK(gotError, "errorOccurred signal should have been emitted");
}

}

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);

    testIntervalMath();
    testKeyMappings();
    testRepeatSingleClick();
    testDoubleClickAndFixedPosition();
    testInstantStopDuringLongInterval();
    testUnavailableBackendFailsGracefully();

    if (g_failures == 0) {
        std::cout << "ALL TESTS PASSED!\n";
        return 0;
    }
    std::cerr << g_failures << " test assertion(s) failed.\n";
    return 1;
}
