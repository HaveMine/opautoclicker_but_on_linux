#include "input_backend.hpp"

#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <errno.h>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <linux/uinput.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

#ifdef HAVE_X11
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#undef Bool
#undef CursorShape
#undef Expose
#undef KeyPress
#undef KeyRelease
#undef FocusIn
#undef FocusOut
#undef FontChange
#undef None
#undef Status
#undef Unsorted
#endif

namespace autoclicker {

namespace {

int mouseButtonToLinuxCode(MouseButton button) {
    switch (button) {
        case MouseButton::Left:   return BTN_LEFT;
        case MouseButton::Right:  return BTN_RIGHT;
        case MouseButton::Middle: return BTN_MIDDLE;
    }
    return BTN_LEFT;
}

QString mouseButtonToYdotoolHex(MouseButton button) {

    switch (button) {
        case MouseButton::Left:   return QStringLiteral("0xC0");
        case MouseButton::Right:  return QStringLiteral("0xC1");
        case MouseButton::Middle: return QStringLiteral("0xC2");
    }
    return QStringLiteral("0xC0");
}

QString hyprlandSocketPath() {
    const QByteArray sig = qgetenv("HYPRLAND_INSTANCE_SIGNATURE");
    if (sig.isEmpty()) {
        return {};
    }
    QByteArray runtimeDir = qgetenv("XDG_RUNTIME_DIR");
    if (runtimeDir.isEmpty()) {
        runtimeDir = "/tmp";
    }
    const QString candidate = QString::fromLocal8Bit(runtimeDir) +
                              QStringLiteral("/hypr/") +
                              QString::fromLocal8Bit(sig) +
                              QStringLiteral("/.socket.sock");
    if (QFileInfo::exists(candidate)) {
        return candidate;
    }
    const QString legacy = QStringLiteral("/tmp/hypr/") +
                           QString::fromLocal8Bit(sig) +
                           QStringLiteral("/.socket.sock");
    if (QFileInfo::exists(legacy)) {
        return legacy;
    }
    return {};
}

bool sendHyprlandCommand(const std::string &cmd) {
    const QString sockPath = hyprlandSocketPath();
    if (sockPath.isEmpty()) {
        return false;
    }
    const std::string pathStr = sockPath.toStdString();
    if (pathStr.size() >= sizeof(sockaddr_un::sun_path)) {
        return false;
    }

    int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return false;
    }

    timeval tv{};
    tv.tv_sec = 0;
    tv.tv_usec = 200000;
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path, pathStr.c_str(), pathStr.size() + 1);

    if (::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return false;
    }

    const ssize_t written = ::send(fd, cmd.data(), cmd.size(), MSG_NOSIGNAL);
    if (written != static_cast<ssize_t>(cmd.size())) {
        ::close(fd);
        return false;
    }

    char buf[64];
    (void)::recv(fd, buf, sizeof(buf), 0);
    ::close(fd);
    return true;
}

bool isUnixSocketConnectable(const QString &path) {
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        return false;
    }
    const std::string pathStr = path.toStdString();
    if (pathStr.size() >= sizeof(sockaddr_un::sun_path)) {
        return false;
    }
    int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return false;
    }
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path, pathStr.c_str(), pathStr.size() + 1);
    const bool ok = (::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == 0);
    ::close(fd);
    return ok;
}

class UInputBackend final : public IInputBackend {
public:
    UInputBackend() {
        fd_ = ::open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd_ < 0) {
            detail_ = QStringLiteral("Cannot open /dev/uinput (%1). Add user to 'input' group or set udev rule.")
                          .arg(QString::fromLocal8Bit(std::strerror(errno)));
            return;
        }

        auto fail = [this](const char *step) {
            detail_ = QStringLiteral("uinput setup failed at %1 (%2)")
                          .arg(QString::fromLatin1(step),
                               QString::fromLocal8Bit(std::strerror(errno)));
            ::close(fd_);
            fd_ = -1;
        };

        if (::ioctl(fd_, UI_SET_EVBIT, EV_KEY) < 0 ||
            ::ioctl(fd_, UI_SET_KEYBIT, BTN_LEFT) < 0 ||
            ::ioctl(fd_, UI_SET_KEYBIT, BTN_RIGHT) < 0 ||
            ::ioctl(fd_, UI_SET_KEYBIT, BTN_MIDDLE) < 0 ||
            ::ioctl(fd_, UI_SET_EVBIT, EV_REL) < 0 ||
            ::ioctl(fd_, UI_SET_RELBIT, REL_X) < 0 ||
            ::ioctl(fd_, UI_SET_RELBIT, REL_Y) < 0 ||
            ::ioctl(fd_, UI_SET_EVBIT, EV_SYN) < 0) {
            fail("ioctl");
            return;
        }

        uinput_setup usetup{};
        usetup.id.bustype = BUS_USB;
        usetup.id.vendor = 0x1234;
        usetup.id.product = 0x5678;
        usetup.id.version = 1;
        std::snprintf(usetup.name, UINPUT_MAX_NAME_SIZE, "OP Auto Clicker Virtual Mouse");

        if (::ioctl(fd_, UI_DEV_SETUP, &usetup) < 0) {
            fail("UI_DEV_SETUP");
            return;
        }
        if (::ioctl(fd_, UI_DEV_CREATE) < 0) {
            fail("UI_DEV_CREATE");
            return;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        ready_ = true;
        if (isHyprlandIpcAvailable()) {
            detail_ = QStringLiteral("Direct /dev/uinput virtual mouse + Hyprland IPC cursor move");
        } else {
            detail_ = QStringLiteral("Direct /dev/uinput virtual mouse (kernel-level, low latency)");
        }
    }

    ~UInputBackend() override {
        if (fd_ >= 0) {
            releaseAll();
            ::ioctl(fd_, UI_DEV_DESTROY);
            ::close(fd_);
            fd_ = -1;
        }
    }

    QString name() const override { return QStringLiteral("Linux uinput"); }
    QString detail() const override { return detail_; }
    bool isReady() const override { return ready_; }

    bool moveCursor(int x, int y) override {
        if (moveCursorHyprlandIpc(x, y)) {
            return true;
        }
#ifdef HAVE_X11
        if (!qgetenv("DISPLAY").isEmpty()) {
            if (Display *dpy = XOpenDisplay(nullptr)) {
                XTestFakeMotionEvent(dpy, -1, x, y, CurrentTime);
                XFlush(dpy);
                XCloseDisplay(dpy);
                return true;
            }
        }
#endif
        const QString ydo = QStandardPaths::findExecutable(QStringLiteral("ydotool"));
        if (!ydo.isEmpty() && !findYdotoolSocket().isEmpty()) {
            QProcess proc;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("YDOTOOL_SOCKET"), findYdotoolSocket());
            proc.setProcessEnvironment(env);
            proc.start(ydo, {QStringLiteral("mousemove"),
                             QStringLiteral("--absolute"),
                             QStringLiteral("-x"), QString::number(x),
                             QStringLiteral("-y"), QString::number(y)});
            if (proc.waitForFinished(500) && proc.exitCode() == 0) {
                return true;
            }
        }
        return false;
    }

    bool pressButton(MouseButton button) override {
        return emitButton(mouseButtonToLinuxCode(button), 1);
    }

    bool releaseButton(MouseButton button) override {
        return emitButton(mouseButtonToLinuxCode(button), 0);
    }

private:
    bool emitEvent(uint16_t type, uint16_t code, int32_t value) {
        if (fd_ < 0) return false;
        input_event ev{};
        ev.type = type;
        ev.code = code;
        ev.value = value;
        return ::write(fd_, &ev, sizeof(ev)) == static_cast<ssize_t>(sizeof(ev));
    }

    bool emitButton(int code, int value) {
        if (!emitEvent(EV_KEY, static_cast<uint16_t>(code), value)) {
            return false;
        }
        return emitEvent(EV_SYN, SYN_REPORT, 0);
    }

    int fd_ = -1;
    bool ready_ = false;
    QString detail_;
};

class YdotoolBackend final : public IInputBackend {
public:
    YdotoolBackend() {
        ydotoolPath_ = QStandardPaths::findExecutable(QStringLiteral("ydotool"));
        if (ydotoolPath_.isEmpty()) {
            detail_ = QStringLiteral("ydotool is not installed.");
            return;
        }
        socketPath_ = findYdotoolSocket();
        if (socketPath_.isEmpty()) {
            detail_ = QStringLiteral("ydotool found, but ydotoold daemon socket is not running.");
            return;
        }
        ready_ = true;
        detail_ = QStringLiteral("ydotool via %1").arg(socketPath_);
    }

    QString name() const override { return QStringLiteral("ydotool"); }
    QString detail() const override { return detail_; }
    bool isReady() const override { return ready_; }

    bool moveCursor(int x, int y) override {
        if (moveCursorHyprlandIpc(x, y)) {
            return true;
        }
        return runYdotool({QStringLiteral("mousemove"),
                           QStringLiteral("--absolute"),
                           QStringLiteral("-x"), QString::number(x),
                           QStringLiteral("-y"), QString::number(y)});
    }

    bool pressButton(MouseButton button) override {
        const int code = 0x40 | static_cast<int>(button);
        return runYdotool({QStringLiteral("click"),
                           QStringLiteral("-d"), QStringLiteral("1"),
                           QStringLiteral("0x%1").arg(code, 2, 16, QLatin1Char('0'))});
    }

    bool releaseButton(MouseButton button) override {
        const int code = 0x80 | static_cast<int>(button);
        return runYdotool({QStringLiteral("click"),
                           QStringLiteral("-d"), QStringLiteral("1"),
                           QStringLiteral("0x%1").arg(code, 2, 16, QLatin1Char('0'))});
    }

    bool click(MouseButton button, ClickType type, bool useFixedPos, int x, int y,
               int64_t ) override {
        if (!ready_) return false;
        if (useFixedPos) {
            moveCursor(x, y);
        }
        const QString hex = mouseButtonToYdotoolHex(button);
        if (type == ClickType::Double) {
            return runYdotool({QStringLiteral("click"),
                               QStringLiteral("-d"), QStringLiteral("5"),
                               QStringLiteral("-r"), QStringLiteral("2"),
                               hex});
        }
        return runYdotool({QStringLiteral("click"),
                           QStringLiteral("-d"), QStringLiteral("2"),
                           hex});
    }

private:
    bool runYdotool(const QStringList &args) {
        if (!ready_) return false;
        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        if (!socketPath_.isEmpty()) {
            env.insert(QStringLiteral("YDOTOOL_SOCKET"), socketPath_);
        }
        proc.setProcessEnvironment(env);
        proc.start(ydotoolPath_, args);
        return proc.waitForFinished(1000) && proc.exitCode() == 0;
    }

    QString ydotoolPath_;
    QString socketPath_;
    QString detail_;
    bool ready_ = false;
};

#ifdef HAVE_X11
class X11Backend final : public IInputBackend {
public:
    X11Backend() {
        if (qgetenv("DISPLAY").isEmpty()) {
            detail_ = QStringLiteral("DISPLAY is not set (Wayland-only session).");
            return;
        }
        display_ = XOpenDisplay(nullptr);
        if (!display_) {
            detail_ = QStringLiteral("Failed to open X11 display.");
            return;
        }
        int eventBase = 0, errorBase = 0, major = 0, minor = 0;
        if (!XTestQueryExtension(display_, &eventBase, &errorBase, &major, &minor)) {
            XCloseDisplay(display_);
            display_ = nullptr;
            detail_ = QStringLiteral("X11 XTest extension not available.");
            return;
        }
        ready_ = true;
        detail_ = QStringLiteral("Native X11 XTest (%1.%2)").arg(major).arg(minor);
    }

    ~X11Backend() override {
        if (display_) {
            releaseAll();
            XCloseDisplay(display_);
            display_ = nullptr;
        }
    }

    QString name() const override { return QStringLiteral("X11 XTest"); }
    QString detail() const override { return detail_; }
    bool isReady() const override { return ready_; }

    bool moveCursor(int x, int y) override {
        if (!display_) return false;
        XTestFakeMotionEvent(display_, -1, x, y, CurrentTime);
        XFlush(display_);
        return true;
    }

    bool pressButton(MouseButton button) override {
        if (!display_) return false;
        XTestFakeButtonEvent(display_, toX11Button(button), 1, CurrentTime);
        XFlush(display_);
        return true;
    }

    bool releaseButton(MouseButton button) override {
        if (!display_) return false;
        XTestFakeButtonEvent(display_, toX11Button(button), 0, CurrentTime);
        XFlush(display_);
        return true;
    }

private:
    static unsigned int toX11Button(MouseButton button) {
        switch (button) {
            case MouseButton::Left:   return 1;
            case MouseButton::Middle: return 2;
            case MouseButton::Right:  return 3;
        }
        return 1;
    }

    Display *display_ = nullptr;
    bool ready_ = false;
    QString detail_;
};
#endif

class UnavailableBackend final : public IInputBackend {
public:
    explicit UnavailableBackend(QString reason) : detail_(std::move(reason)) {}
    QString name() const override { return QStringLiteral("Unavailable"); }
    QString detail() const override { return detail_; }
    bool isReady() const override { return false; }
    bool moveCursor(int, int) override { return false; }
    bool pressButton(MouseButton) override { return false; }
    bool releaseButton(MouseButton) override { return false; }

private:
    QString detail_;
};

}

bool IInputBackend::click(MouseButton button, ClickType type, bool useFixedPos, int x, int y,
                          int64_t intervalMs) {
    if (!isReady()) return false;

    if (useFixedPos) {
        moveCursor(x, y);

        std::this_thread::sleep_for(std::chrono::microseconds(500));
    }

    const int64_t holdUs = std::clamp<int64_t>(intervalMs * 100, 300, 2000);
    auto doSingle = [&]() -> bool {
        if (!pressButton(button)) return false;
        std::this_thread::sleep_for(std::chrono::microseconds(holdUs));
        return releaseButton(button);
    };

    if (!doSingle()) {
        return false;
    }

    if (type == ClickType::Double) {
        const int64_t gapMs = std::clamp<int64_t>(intervalMs / 3, 5, 35);
        std::this_thread::sleep_for(std::chrono::milliseconds(gapMs));
        return doSingle();
    }
    return true;
}

void IInputBackend::releaseAll() {
    if (!isReady()) return;
    releaseButton(MouseButton::Left);
    releaseButton(MouseButton::Right);
    releaseButton(MouseButton::Middle);
}

bool isHyprlandIpcAvailable() {
    return !hyprlandSocketPath().isEmpty();
}

bool dispatchHyprlandIpc(const QString &dispatchArgs) {
    const std::string cmd = "dispatch " + dispatchArgs.toStdString();
    if (sendHyprlandCommand(cmd)) {
        return true;
    }
    if (!qgetenv("HYPRLAND_INSTANCE_SIGNATURE").isEmpty()) {
        const QString hyprctl = QStandardPaths::findExecutable(QStringLiteral("hyprctl"));
        if (!hyprctl.isEmpty()) {
            QStringList args = {QStringLiteral("dispatch")};
            args.append(dispatchArgs.split(QLatin1Char(' '), Qt::SkipEmptyParts));
            QProcess proc;
            proc.start(hyprctl, args);
            return proc.waitForFinished(300) && proc.exitCode() == 0;
        }
    }
    return false;
}

bool moveCursorHyprlandIpc(int x, int y) {
    return dispatchHyprlandIpc(QStringLiteral("movecursor %1 %2").arg(x).arg(y));
}

QString findYdotoolSocket() {
    const QByteArray envSock = qgetenv("YDOTOOL_SOCKET");
    if (!envSock.isEmpty()) {
        const QString p = QString::fromLocal8Bit(envSock);
        if (isUnixSocketConnectable(p)) return p;
    }
    const QByteArray runtimeDir = qgetenv("XDG_RUNTIME_DIR");
    QStringList candidates;
    if (!runtimeDir.isEmpty()) {
        candidates << QString::fromLocal8Bit(runtimeDir) + QStringLiteral("/.ydotool_socket");
    }
    candidates << QStringLiteral("/tmp/.ydotool_socket");
    candidates << QStringLiteral("/run/ydotoold/socket");
    for (const QString &c : candidates) {
        if (isUnixSocketConnectable(c)) {
            return c;
        }
    }
    return {};
}

std::unique_ptr<IInputBackend> createInputBackend(BackendPreference pref) {
    if (pref == BackendPreference::UInput) {
        return std::make_unique<UInputBackend>();
    }
    if (pref == BackendPreference::Ydotool) {
        return std::make_unique<YdotoolBackend>();
    }
#ifdef HAVE_X11
    if (pref == BackendPreference::X11) {
        return std::make_unique<X11Backend>();
    }
#endif

    const QString session = QString::fromLocal8Bit(qgetenv("XDG_SESSION_TYPE")).toLower();
    const bool isWayland = (session == QStringLiteral("wayland")) ||
                           !qgetenv("WAYLAND_DISPLAY").isEmpty();

#ifdef HAVE_X11
    if (!isWayland) {
        auto x11 = std::make_unique<X11Backend>();
        if (x11->isReady()) return x11;
    }
#endif

    auto uinput = std::make_unique<UInputBackend>();
    if (uinput->isReady()) return uinput;

    auto ydo = std::make_unique<YdotoolBackend>();
    if (ydo->isReady()) return ydo;

#ifdef HAVE_X11
    if (isWayland) {
        auto x11 = std::make_unique<X11Backend>();
        if (x11->isReady()) return x11;
    }
#endif

    return std::make_unique<UnavailableBackend>(
        QStringLiteral("No input backend available. Grant /dev/uinput access or start ydotoold."));
}

BackendDiagnostics probeEnvironmentDiagnostics() {
    BackendDiagnostics d;
    d.sessionType = QString::fromLocal8Bit(qgetenv("XDG_SESSION_TYPE"));
    if (d.sessionType.isEmpty()) {
        d.sessionType = !qgetenv("WAYLAND_DISPLAY").isEmpty() ? QStringLiteral("wayland")
                        : !qgetenv("DISPLAY").isEmpty()       ? QStringLiteral("x11")
                                                              : QStringLiteral("unknown");
    }
    d.desktopEnv = QString::fromLocal8Bit(qgetenv("XDG_CURRENT_DESKTOP"));
    if (d.desktopEnv.isEmpty()) {
        d.desktopEnv = QStringLiteral("Unknown");
    }

    d.hasUInputAccess = (::access("/dev/uinput", W_OK) == 0);
    d.hasYdotool = !QStandardPaths::findExecutable(QStringLiteral("ydotool")).isEmpty();
    d.hasYdotoolSocket = !findYdotoolSocket().isEmpty();
    d.hasHyprlandIpc = isHyprlandIpcAvailable();
    d.hasSlurp = !QStandardPaths::findExecutable(QStringLiteral("slurp")).isEmpty();

    d.hasEvdevAccess = false;
    for (int i = 0; i < 64; ++i) {
        const std::string path = "/dev/input/event" + std::to_string(i);
        if (::access(path.c_str(), R_OK) == 0) {
            d.hasEvdevAccess = true;
            break;
        }
    }

    return d;
}

}
