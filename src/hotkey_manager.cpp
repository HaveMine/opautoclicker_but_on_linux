#include "hotkey_manager.hpp"

#include <QKeySequence>

#include <cstring>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <linux/input.h>
#include <poll.h>
#include <string>
#include <sys/ioctl.h>
#include <unistd.h>

#ifdef HAVE_X11
#include <X11/Xlib.h>
#include <X11/keysym.h>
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

struct KeyMapEntry {
    int qtKey;
    int evdevCode;
    const char *name;
};

constexpr KeyMapEntry kKeyMap[] = {
    {Qt::Key_F1, KEY_F1, "F1"},
    {Qt::Key_F2, KEY_F2, "F2"},
    {Qt::Key_F3, KEY_F3, "F3"},
    {Qt::Key_F4, KEY_F4, "F4"},
    {Qt::Key_F5, KEY_F5, "F5"},
    {Qt::Key_F6, KEY_F6, "F6"},
    {Qt::Key_F7, KEY_F7, "F7"},
    {Qt::Key_F8, KEY_F8, "F8"},
    {Qt::Key_F9, KEY_F9, "F9"},
    {Qt::Key_F10, KEY_F10, "F10"},
    {Qt::Key_F11, KEY_F11, "F11"},
    {Qt::Key_F12, KEY_F12, "F12"},

    {Qt::Key_A, KEY_A, "A"},
    {Qt::Key_B, KEY_B, "B"},
    {Qt::Key_C, KEY_C, "C"},
    {Qt::Key_D, KEY_D, "D"},
    {Qt::Key_E, KEY_E, "E"},
    {Qt::Key_F, KEY_F, "F"},
    {Qt::Key_G, KEY_G, "G"},
    {Qt::Key_H, KEY_H, "H"},
    {Qt::Key_I, KEY_I, "I"},
    {Qt::Key_J, KEY_J, "J"},
    {Qt::Key_K, KEY_K, "K"},
    {Qt::Key_L, KEY_L, "L"},
    {Qt::Key_M, KEY_M, "M"},
    {Qt::Key_N, KEY_N, "N"},
    {Qt::Key_O, KEY_O, "O"},
    {Qt::Key_P, KEY_P, "P"},
    {Qt::Key_Q, KEY_Q, "Q"},
    {Qt::Key_R, KEY_R, "R"},
    {Qt::Key_S, KEY_S, "S"},
    {Qt::Key_T, KEY_T, "T"},
    {Qt::Key_U, KEY_U, "U"},
    {Qt::Key_V, KEY_V, "V"},
    {Qt::Key_W, KEY_W, "W"},
    {Qt::Key_X, KEY_X, "X"},
    {Qt::Key_Y, KEY_Y, "Y"},
    {Qt::Key_Z, KEY_Z, "Z"},

    {Qt::Key_0, KEY_0, "0"},
    {Qt::Key_1, KEY_1, "1"},
    {Qt::Key_2, KEY_2, "2"},
    {Qt::Key_3, KEY_3, "3"},
    {Qt::Key_4, KEY_4, "4"},
    {Qt::Key_5, KEY_5, "5"},
    {Qt::Key_6, KEY_6, "6"},
    {Qt::Key_7, KEY_7, "7"},
    {Qt::Key_8, KEY_8, "8"},
    {Qt::Key_9, KEY_9, "9"},

    {Qt::Key_Space, KEY_SPACE, "Space"},
    {Qt::Key_Tab, KEY_TAB, "Tab"},
    {Qt::Key_Return, KEY_ENTER, "Enter"},
    {Qt::Key_Enter, KEY_KPENTER, "Numpad Enter"},
    {Qt::Key_Backspace, KEY_BACKSPACE, "Backspace"},
    {Qt::Key_Insert, KEY_INSERT, "Insert"},
    {Qt::Key_Delete, KEY_DELETE, "Delete"},
    {Qt::Key_Home, KEY_HOME, "Home"},
    {Qt::Key_End, KEY_END, "End"},
    {Qt::Key_PageUp, KEY_PAGEUP, "PageUp"},
    {Qt::Key_PageDown, KEY_PAGEDOWN, "PageDown"},
    {Qt::Key_Pause, KEY_PAUSE, "Pause"},
    {Qt::Key_CapsLock, KEY_CAPSLOCK, "CapsLock"},
    {Qt::Key_ScrollLock, KEY_SCROLLLOCK, "ScrollLock"},
    {Qt::Key_Print, KEY_SYSRQ, "PrintScreen"},

    {Qt::Key_Left, KEY_LEFT, "Left"},
    {Qt::Key_Right, KEY_RIGHT, "Right"},
    {Qt::Key_Up, KEY_UP, "Up"},
    {Qt::Key_Down, KEY_DOWN, "Down"},

    {Qt::Key_Minus, KEY_MINUS, "-"},
    {Qt::Key_Equal, KEY_EQUAL, "="},
    {Qt::Key_BracketLeft, KEY_LEFTBRACE, "["},
    {Qt::Key_BracketRight, KEY_RIGHTBRACE, "]"},
    {Qt::Key_Semicolon, KEY_SEMICOLON, ";"},
    {Qt::Key_Apostrophe, KEY_APOSTROPHE, "'"},
    {Qt::Key_QuoteLeft, KEY_GRAVE, "`"},
    {Qt::Key_Backslash, KEY_BACKSLASH, "\\"},
    {Qt::Key_Comma, KEY_COMMA, ","},
    {Qt::Key_Period, KEY_DOT, "."},
    {Qt::Key_Slash, KEY_SLASH, "/"},
};

constexpr bool testBit(const unsigned char *bits, int bit) {
    return (bits[bit / 8] & (1U << (bit % 8))) != 0;
}

bool isKeyboardDevice(int fd) {
    char name[256] = {};
    if (::ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) >= 0) {
        if (std::strstr(name, "OP Auto Clicker") != nullptr) {
            return false;
        }
    }

    unsigned char evBits[(EV_MAX / 8) + 1] = {};
    if (::ioctl(fd, EVIOCGBIT(0, sizeof(evBits)), evBits) < 0) {
        return false;
    }
    if (!testBit(evBits, EV_KEY)) {
        return false;
    }

    unsigned char keyBits[(KEY_MAX / 8) + 1] = {};
    if (::ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keyBits)), keyBits) < 0) {
        return false;
    }

    return testBit(keyBits, KEY_A) && testBit(keyBits, KEY_Z) && testBit(keyBits, KEY_SPACE);
}

#ifdef HAVE_X11
KeySym qtKeyToX11KeySym(int qtKey) {
    if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F12) {
        return XK_F1 + (qtKey - Qt::Key_F1);
    }
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) {
        return XK_a + (qtKey - Qt::Key_A);
    }
    if (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9) {
        return XK_0 + (qtKey - Qt::Key_0);
    }
    switch (qtKey) {
        case Qt::Key_Space:     return XK_space;
        case Qt::Key_Tab:       return XK_Tab;
        case Qt::Key_Return:    return XK_Return;
        case Qt::Key_Backspace: return XK_BackSpace;
        case Qt::Key_Insert:    return XK_Insert;
        case Qt::Key_Delete:    return XK_Delete;
        case Qt::Key_Home:      return XK_Home;
        case Qt::Key_End:       return XK_End;
        case Qt::Key_PageUp:    return XK_Page_Up;
        case Qt::Key_PageDown:  return XK_Page_Down;
        case Qt::Key_Pause:     return XK_Pause;
        case Qt::Key_Left:      return XK_Left;
        case Qt::Key_Right:     return XK_Right;
        case Qt::Key_Up:        return XK_Up;
        case Qt::Key_Down:      return XK_Down;
        default:                return NoSymbol;
    }
}

unsigned int qtModsToX11(Qt::KeyboardModifiers mods) {
    unsigned int mask = 0;
    if (mods & Qt::ShiftModifier)   mask |= ShiftMask;
    if (mods & Qt::ControlModifier) mask |= ControlMask;
    if (mods & Qt::AltModifier)     mask |= Mod1Mask;
    if (mods & Qt::MetaModifier)    mask |= Mod4Mask;
    return mask;
}
#endif

}

int qtKeyToEvdev(int qtKey) {
    for (const auto &entry : kKeyMap) {
        if (entry.qtKey == qtKey) return entry.evdevCode;
    }
    return 0;
}

int evdevToQtKey(int evdevCode) {
    for (const auto &entry : kKeyMap) {
        if (entry.evdevCode == evdevCode) return entry.qtKey;
    }
    return 0;
}

QString qtKeyName(int qtKey) {
    for (const auto &entry : kKeyMap) {
        if (entry.qtKey == qtKey) {
            return QString::fromLatin1(entry.name);
        }
    }
    const QString seq = QKeySequence(qtKey).toString(QKeySequence::NativeText);
    return seq.isEmpty() ? QStringLiteral("Key %1").arg(qtKey) : seq;
}

QString formatHotkey(int qtKey, Qt::KeyboardModifiers modifiers) {
    QStringList parts;
    if (modifiers & Qt::ControlModifier) parts << QStringLiteral("Ctrl");
    if (modifiers & Qt::AltModifier)     parts << QStringLiteral("Alt");
    if (modifiers & Qt::ShiftModifier)   parts << QStringLiteral("Shift");
    if (modifiers & Qt::MetaModifier)    parts << QStringLiteral("Super");
    parts << qtKeyName(qtKey);
    return parts.join(QStringLiteral("+"));
}

QString HotkeyBinding::displayString() const {
    return formatHotkey(qtKey, modifiers);
}

GlobalHotkeyManager::GlobalHotkeyManager(QObject *parent) : QObject(parent) {
    if (::pipe2(wakePipe_, O_NONBLOCK | O_CLOEXEC) != 0) {
        wakePipe_[0] = -1;
        wakePipe_[1] = -1;
    }
}

GlobalHotkeyManager::~GlobalHotkeyManager() {
    stop();
    if (wakePipe_[0] >= 0) ::close(wakePipe_[0]);
    if (wakePipe_[1] >= 0) ::close(wakePipe_[1]);
}

void GlobalHotkeyManager::setBinding(const HotkeyBinding &binding) {
    {
        std::lock_guard<std::mutex> lock(bindingMutex_);
        binding_ = binding;
        if (binding_.evdevCode == 0 && binding_.qtKey != 0) {
            binding_.evdevCode = qtKeyToEvdev(binding_.qtKey);
        }
    }
    x11Regrab_.store(true, std::memory_order_release);
    wakeThread();
}

HotkeyBinding GlobalHotkeyManager::binding() const {
    std::lock_guard<std::mutex> lock(bindingMutex_);
    return binding_;
}

void GlobalHotkeyManager::setPaused(bool paused) {
    paused_.store(paused, std::memory_order_release);
}

QString GlobalHotkeyManager::backendName() const {
    std::lock_guard<std::mutex> lock(infoMutex_);
    return backendName_;
}

QString GlobalHotkeyManager::backendDetail() const {
    std::lock_guard<std::mutex> lock(infoMutex_);
    return backendDetail_;
}

void GlobalHotkeyManager::wakeThread() {
    if (wakePipe_[1] >= 0) {
        const char b = 1;
        (void)::write(wakePipe_[1], &b, 1);
    }
}

bool GlobalHotkeyManager::start() {
    stop();

    if (startEvdev()) {
        return true;
    }

#ifdef HAVE_X11
    if (startX11()) {
        return true;
    }
#endif

    globalActive_.store(false, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(infoMutex_);
        backendName_ = QStringLiteral("In-window + IPC");
        backendDetail_ = QStringLiteral(
            "Global hotkeys need read access to /dev/input/event* (group 'input'), "
            "or bind 'op-autoclicker --toggle' in Hyprland.");
    }
    return false;
}

void GlobalHotkeyManager::stop() {
    running_.store(false, std::memory_order_release);
    wakeThread();
    if (listenerThread_.joinable()) {
        listenerThread_.join();
    }
    globalActive_.store(false, std::memory_order_release);
}

bool GlobalHotkeyManager::startEvdev() {
    std::vector<int> kbFds;
    for (int i = 0; i < 64; ++i) {
        const std::string path = "/dev/input/event" + std::to_string(i);
        int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        if (isKeyboardDevice(fd)) {
            kbFds.push_back(fd);
        } else {
            ::close(fd);
        }
    }

    if (kbFds.empty()) {
        return false;
    }

    running_.store(true, std::memory_order_release);
    globalActive_.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(infoMutex_);
        backendName_ = QStringLiteral("Linux evdev (Global)");
        backendDetail_ = QStringLiteral("Monitoring %1 keyboard device(s) globally (Wayland & X11).")
                             .arg(kbFds.size());
    }

    listenerThread_ = std::thread(&GlobalHotkeyManager::evdevLoop, this, std::move(kbFds));
    return true;
}

void GlobalHotkeyManager::evdevLoop(std::vector<int> fds) {
    bool lCtrl = false, rCtrl = false;
    bool lAlt = false, rAlt = false;
    bool lShift = false, rShift = false;
    bool lMeta = false, rMeta = false;
    bool holdActive = false;

    auto currentMods = [&]() -> Qt::KeyboardModifiers {
        Qt::KeyboardModifiers m = Qt::NoModifier;
        if (lCtrl || rCtrl)   m |= Qt::ControlModifier;
        if (lAlt || rAlt)     m |= Qt::AltModifier;
        if (lShift || rShift) m |= Qt::ShiftModifier;
        if (lMeta || rMeta)   m |= Qt::MetaModifier;
        return m;
    };

    std::vector<pollfd> pfds;
    pfds.reserve(fds.size() + 1);
    if (wakePipe_[0] >= 0) {
        pfds.push_back({wakePipe_[0], POLLIN, 0});
    }
    for (int fd : fds) {
        pfds.push_back({fd, POLLIN, 0});
    }

    while (running_.load(std::memory_order_acquire)) {
        const int rc = ::poll(pfds.data(), pfds.size(), 250);
        if (rc <= 0) {
            continue;
        }

        size_t startIdx = 0;
        if (wakePipe_[0] >= 0 && pfds[0].fd == wakePipe_[0]) {
            startIdx = 1;
            if (pfds[0].revents & POLLIN) {
                char drain[64];
                while (::read(wakePipe_[0], drain, sizeof(drain)) > 0) {}
            }
        }

        for (size_t i = startIdx; i < pfds.size(); ++i) {
            if (!(pfds[i].revents & POLLIN)) continue;

            input_event ev{};
            while (::read(pfds[i].fd, &ev, sizeof(ev)) == static_cast<ssize_t>(sizeof(ev))) {
                if (ev.type != EV_KEY) continue;
                const bool pressed = (ev.value == 1);
                const bool released = (ev.value == 0);
                if (!pressed && !released) continue;

                switch (ev.code) {
                    case KEY_LEFTCTRL:  lCtrl = pressed;  break;
                    case KEY_RIGHTCTRL: rCtrl = pressed;  break;
                    case KEY_LEFTALT:   lAlt = pressed;   break;
                    case KEY_RIGHTALT:  rAlt = pressed;   break;
                    case KEY_LEFTSHIFT: lShift = pressed; break;
                    case KEY_RIGHTSHIFT:rShift = pressed; break;
                    case KEY_LEFTMETA:  lMeta = pressed;  break;
                    case KEY_RIGHTMETA: rMeta = pressed;  break;
                    default: break;
                }

                if (paused_.load(std::memory_order_acquire)) {
                    continue;
                }

                const HotkeyBinding b = binding();
                if (b.evdevCode <= 0 || ev.code != b.evdevCode) {
                    continue;
                }

                const Qt::KeyboardModifiers mods = currentMods();
                if (b.mode == HotkeyMode::Toggle) {
                    if (pressed && mods == b.modifiers) {
                        emit hotkeyTriggered();
                    }
                } else {
                    if (pressed && mods == b.modifiers && !holdActive) {
                        holdActive = true;
                        emit hotkeyPressed();
                    } else if (released && holdActive) {
                        holdActive = false;
                        emit hotkeyReleased();
                    }
                }
            }
        }
    }

    for (int fd : fds) {
        ::close(fd);
    }
}

#ifdef HAVE_X11
bool GlobalHotkeyManager::startX11() {
    if (qgetenv("DISPLAY").isEmpty()) {
        return false;
    }
    Display *testDpy = XOpenDisplay(nullptr);
    if (!testDpy) {
        return false;
    }
    XCloseDisplay(testDpy);

    running_.store(true, std::memory_order_release);
    globalActive_.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(infoMutex_);
        backendName_ = QStringLiteral("X11 Global Hotkey");
        backendDetail_ = QStringLiteral("Listening via XGrabKey on root window.");
    }

    listenerThread_ = std::thread(&GlobalHotkeyManager::x11Loop, this);
    return true;
}

void GlobalHotkeyManager::x11Loop() {
    Display *dpy = XOpenDisplay(nullptr);
    if (!dpy) {
        globalActive_.store(false, std::memory_order_release);
        return;
    }

    Window root = DefaultRootWindow(dpy);
    KeyCode grabbedCode = 0;
    unsigned int grabbedMods = 0;
    const unsigned int lockVariants[] = {0, LockMask, Mod2Mask, LockMask | Mod2Mask};

    auto ungrabCurrent = [&]() {
        if (grabbedCode != 0) {
            for (unsigned int extra : lockVariants) {
                XUngrabKey(dpy, grabbedCode, grabbedMods | extra, root);
            }
            grabbedCode = 0;
            XFlush(dpy);
        }
    };

    auto grabCurrent = [&]() {
        ungrabCurrent();
        const HotkeyBinding b = binding();
        const KeySym sym = qtKeyToX11KeySym(b.qtKey);
        if (sym == NoSymbol) return;
        KeyCode kc = XKeysymToKeycode(dpy, sym);
        if (kc == 0) return;
        const unsigned int mods = qtModsToX11(b.modifiers);
        for (unsigned int extra : lockVariants) {
            XGrabKey(dpy, kc, mods | extra, root, False, GrabModeAsync, GrabModeAsync);
        }
        grabbedCode = kc;
        grabbedMods = mods;
        XFlush(dpy);
    };

    grabCurrent();
    const int xfd = ConnectionNumber(dpy);

    while (running_.load(std::memory_order_acquire)) {
        if (x11Regrab_.exchange(false, std::memory_order_acq_rel)) {
            grabCurrent();
        }

        pollfd pfds[2];
        int nfds = 0;
        if (wakePipe_[0] >= 0) {
            pfds[nfds++] = {wakePipe_[0], POLLIN, 0};
        }
        pfds[nfds++] = {xfd, POLLIN, 0};

        const int rc = ::poll(pfds, nfds, 200);
        if (rc <= 0) continue;

        if (wakePipe_[0] >= 0 && pfds[0].revents & POLLIN) {
            char drain[64];
            while (::read(wakePipe_[0], drain, sizeof(drain)) > 0) {}
        }

        while (XPending(dpy) > 0) {
            XEvent ev{};
            XNextEvent(dpy, &ev);
            if (paused_.load(std::memory_order_acquire)) continue;

            const HotkeyBinding b = binding();
            if (ev.type == 2 ) {
                if (b.mode == HotkeyMode::Toggle) {
                    emit hotkeyTriggered();
                } else {
                    emit hotkeyPressed();
                }
            } else if (ev.type == 3  && b.mode == HotkeyMode::Hold) {
                emit hotkeyReleased();
            }
        }
    }

    ungrabCurrent();
    XCloseDisplay(dpy);
}
#endif

}
