#include "mainwindow.hpp"

#include "help_dialog.hpp"
#include "hotkey_dialog.hpp"

#include <QApplication>
#include <QCloseEvent>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeySequence>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QSettings>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QWindow>

namespace autoclicker {

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("OP Auto Clicker"));
    toggleDebounce_.start();

    createAppIcon();
    buildUi();
    setupTrayIcon();

    engine_ = new ClickEngine(nullptr, this);
    hotkeyManager_ = new GlobalHotkeyManager(this);
    locationPicker_ = new LocationPicker(this);

    connect(engine_, &ClickEngine::started, this, [this]() {
        updateRunningStateUi(true);
    });
    connect(engine_, &ClickEngine::stopped, this, [this](quint64 total) {
        clickCounterLabel_->setText(QStringLiteral("Clicks: %1").arg(total));
        updateRunningStateUi(false);
    });
    connect(engine_, &ClickEngine::clickCountUpdated, this, [this](quint64 count) {
        clickCounterLabel_->setText(QStringLiteral("Clicks: %1").arg(count));
    });
    connect(engine_, &ClickEngine::errorOccurred, this, [this](const QString &msg) {
        updateRunningStateUi(false);
        statusDot_->setStyleSheet(QStringLiteral("color: #ef4444; font-weight: bold;"));
        statusText_->setText(QStringLiteral("Error: %1").arg(msg));
        QMessageBox::warning(
            this, QStringLiteral("OP Auto Clicker — Input Backend"),
            msg + QStringLiteral("\n\nOpen \"Help / Setup >>\" for quick Linux / Wayland setup instructions."));
    });

    connect(hotkeyManager_, &GlobalHotkeyManager::hotkeyTriggered,
            this, &MainWindow::toggleClicking);
    connect(hotkeyManager_, &GlobalHotkeyManager::hotkeyPressed,
            this, &MainWindow::startClicking);
    connect(hotkeyManager_, &GlobalHotkeyManager::hotkeyReleased,
            this, &MainWindow::stopClicking);

    connect(locationPicker_, &LocationPicker::locationPicked, this, [this](int x, int y) {
        posXSpin_->setValue(x);
        posYSpin_->setValue(y);
        pickLocRadio_->setChecked(true);
        pickLocationBtn_->setEnabled(true);
        pickLocationBtn_->setText(QStringLiteral("Pick location"));
        updateStatusBanner();
        raise();
        activateWindow();
    });
    connect(locationPicker_, &LocationPicker::cancelled, this, [this]() {
        pickLocationBtn_->setEnabled(true);
        pickLocationBtn_->setText(QStringLiteral("Pick location"));
        updateStatusBanner();
    });
    connect(locationPicker_, &LocationPicker::failed, this, [this](const QString &reason) {
        pickLocationBtn_->setEnabled(true);
        pickLocationBtn_->setText(QStringLiteral("Pick location"));
        statusText_->setText(QStringLiteral("Pick failed: %1").arg(reason));
    });

    loadSettings();

    hotkeyManager_->setBinding(hotkey_);
    hotkeyManager_->start();

    windowShortcut_ = new QShortcut(this);
    windowShortcut_->setContext(Qt::WindowShortcut);
    connect(windowShortcut_, &QShortcut::activated, this, &MainWindow::toggleClicking);

    applyBackend(backendPref_);
    applyAlwaysOnTop(alwaysOnTop_);
    updateHotkeyLabels();
    updateRateLabel();
    updateRunningStateUi(false);
    updateStatusBanner();
    updateTrayState();

    setMinimumWidth(476);
    adjustSize();
    setFixedSize(sizeHint());
    startBtn_->setFocus();
}

MainWindow::~MainWindow() {
    if (hotkeyManager_) {
        hotkeyManager_->stop();
    }
    if (engine_) {
        engine_->stop();
    }
}

void MainWindow::createAppIcon() {
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(37, 99, 235));
    p.drawRoundedRect(4, 4, 56, 56, 14, 14);

    p.setPen(QPen(QColor(147, 197, 253, 210), 2.5));
    p.setBrush(Qt::NoBrush);
    p.drawArc(12, 10, 22, 22, 30 * 16, 210 * 16);

    QPolygonF arrow;
    arrow << QPointF(24, 18) << QPointF(24, 49) << QPointF(32, 41)
          << QPointF(39, 52) << QPointF(44, 49) << QPointF(37, 38)
          << QPointF(47, 37);
    p.setPen(QPen(QColor(15, 23, 42), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::white);
    p.drawPolygon(arrow);

    setWindowIcon(QIcon(pm));
}

void MainWindow::buildUi() {
    auto *central = new QWidget(this);
    setCentralWidget(central);

    auto *mainLayout = new QVBoxLayout(central);
    mainLayout->setContentsMargins(12, 8, 12, 8);
    mainLayout->setSpacing(8);

    titleBar_ = new QWidget(central);
    titleBar_->setCursor(Qt::OpenHandCursor);
    auto *titleLayout = new QHBoxLayout(titleBar_);
    titleLayout->setContentsMargins(2, 0, 0, 2);
    titleLayout->setSpacing(6);

    auto *gripLabel = new QLabel(QStringLiteral("⋮⋮"), titleBar_);
    gripLabel->setStyleSheet(QStringLiteral("color: palette(mid); font-weight: bold;"));
    gripLabel->setAttribute(Qt::WA_TransparentForMouseEvents);

    titleLabel_ = new QLabel(QStringLiteral("OP Auto Clicker"), titleBar_);
    QFont titleFont = font();
    titleFont.setBold(true);
    titleLabel_->setFont(titleFont);
    titleLabel_->setAttribute(Qt::WA_TransparentForMouseEvents);

    auto *dragHintLabel = new QLabel(QStringLiteral("(drag to move)"), titleBar_);
    QFont hintFont = font();
    hintFont.setPointSize(std::max(8, hintFont.pointSize() - 2));
    dragHintLabel->setFont(hintFont);
    dragHintLabel->setStyleSheet(QStringLiteral("color: palette(mid);"));
    dragHintLabel->setAttribute(Qt::WA_TransparentForMouseEvents);

    auto makeBarBtn = [this](const QString &text, const QString &tip, int width) {
        auto *btn = new QPushButton(text, titleBar_);
        btn->setFixedSize(width, 24);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setToolTip(tip);
        return btn;
    };

    pinBtn_ = makeBarBtn(QStringLiteral("Pin"), QStringLiteral("Keep window always on top"), 40);
    pinBtn_->setCheckable(true);

    minimizeBtn_ = makeBarBtn(QStringLiteral("—"), QStringLiteral("Minimize (Tray / Hyprland special workspace)"), 28);
    closeBtn_ = makeBarBtn(QStringLiteral("×"), QStringLiteral("Close"), 28);
    closeBtn_->setStyleSheet(QStringLiteral(
        "QPushButton:hover { background-color: #dc2626; color: white; border-radius: 3px; }"));

    titleLayout->addWidget(gripLabel);
    titleLayout->addWidget(titleLabel_);
    titleLayout->addWidget(dragHintLabel);
    titleLayout->addStretch();
    titleLayout->addWidget(pinBtn_);
    titleLayout->addWidget(minimizeBtn_);
    titleLayout->addWidget(closeBtn_);

    mainLayout->addWidget(titleBar_);

    connect(pinBtn_, &QPushButton::toggled, this, [this](bool checked) {
        if (alwaysOnTop_ != checked) {
            applyAlwaysOnTop(checked);
            saveSettings();
        }
    });
    connect(minimizeBtn_, &QPushButton::clicked, this, &MainWindow::minimizeWindow);
    connect(closeBtn_, &QPushButton::clicked, this, &QWidget::close);

    intervalGroup_ = new QGroupBox(QStringLiteral("Click interval"), central);
    auto *intervalVBox = new QVBoxLayout(intervalGroup_);
    intervalVBox->setContentsMargins(10, 10, 10, 8);
    intervalVBox->setSpacing(7);

    auto *intervalRow = new QHBoxLayout();
    intervalRow->setSpacing(6);

    auto makeSpin = [this](int minVal, int maxVal, int defaultVal, int width) {
        auto *sb = new QSpinBox(intervalGroup_);
        sb->setRange(minVal, maxVal);
        sb->setValue(defaultVal);
        sb->setFixedWidth(width);
        sb->setAlignment(Qt::AlignRight);
        return sb;
    };

    hoursSpin_ = makeSpin(0, 999, 0, 56);
    minsSpin_ = makeSpin(0, 59, 0, 50);
    secsSpin_ = makeSpin(0, 59, 0, 50);
    msSpin_ = makeSpin(0, 999, 100, 60);

    intervalRow->addWidget(hoursSpin_);
    intervalRow->addWidget(new QLabel(QStringLiteral("hours"), intervalGroup_));
    intervalRow->addSpacing(4);
    intervalRow->addWidget(minsSpin_);
    intervalRow->addWidget(new QLabel(QStringLiteral("mins"), intervalGroup_));
    intervalRow->addSpacing(4);
    intervalRow->addWidget(secsSpin_);
    intervalRow->addWidget(new QLabel(QStringLiteral("secs"), intervalGroup_));
    intervalRow->addSpacing(4);
    intervalRow->addWidget(msSpin_);
    intervalRow->addWidget(new QLabel(QStringLiteral("milliseconds"), intervalGroup_));
    intervalRow->addStretch();
    intervalVBox->addLayout(intervalRow);

    auto *offsetRow = new QHBoxLayout();
    offsetRow->setSpacing(6);
    randomOffsetCheck_ = new QCheckBox(QStringLiteral("Random offset (±)"), intervalGroup_);
    randomOffsetSpin_ = makeSpin(0, 5000, 40, 62);
    randomOffsetSpin_->setEnabled(false);
    auto *offsetUnit = new QLabel(QStringLiteral("ms"), intervalGroup_);
    rateLabel_ = new QLabel(QStringLiteral("10.0 CPS"), intervalGroup_);
    rateLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    QFont rateFont = rateLabel_->font();
    rateFont.setPointSize(std::max(8, rateFont.pointSize() - 1));
    rateLabel_->setFont(rateFont);

    offsetRow->addWidget(randomOffsetCheck_);
    offsetRow->addWidget(randomOffsetSpin_);
    offsetRow->addWidget(offsetUnit);
    offsetRow->addStretch();
    offsetRow->addWidget(rateLabel_);
    intervalVBox->addLayout(offsetRow);

    mainLayout->addWidget(intervalGroup_);

    auto *middleRow = new QHBoxLayout();
    middleRow->setSpacing(9);

    optionsGroup_ = new QGroupBox(QStringLiteral("Click options"), central);
    auto *optionsForm = new QFormLayout(optionsGroup_);
    optionsForm->setContentsMargins(10, 10, 10, 10);
    optionsForm->setSpacing(8);
    optionsForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    mouseButtonCombo_ = new QComboBox(optionsGroup_);
    mouseButtonCombo_->addItem(QStringLiteral("Left"), static_cast<int>(MouseButton::Left));
    mouseButtonCombo_->addItem(QStringLiteral("Right"), static_cast<int>(MouseButton::Right));
    mouseButtonCombo_->addItem(QStringLiteral("Middle"), static_cast<int>(MouseButton::Middle));
    mouseButtonCombo_->setMinimumWidth(96);

    clickTypeCombo_ = new QComboBox(optionsGroup_);
    clickTypeCombo_->addItem(QStringLiteral("Single"), static_cast<int>(ClickType::Single));
    clickTypeCombo_->addItem(QStringLiteral("Double"), static_cast<int>(ClickType::Double));
    clickTypeCombo_->setMinimumWidth(96);

    optionsForm->addRow(QStringLiteral("Mouse button:"), mouseButtonCombo_);
    optionsForm->addRow(QStringLiteral("Click type:"), clickTypeCombo_);

    repeatGroup_ = new QGroupBox(QStringLiteral("Click repeat"), central);
    auto *repeatLayout = new QVBoxLayout(repeatGroup_);
    repeatLayout->setContentsMargins(10, 10, 10, 10);
    repeatLayout->setSpacing(8);

    auto *repeatCountRow = new QHBoxLayout();
    repeatCountRow->setSpacing(6);
    repeatCountRadio_ = new QRadioButton(QStringLiteral("Repeat"), repeatGroup_);
    repeatCountSpin_ = new QSpinBox(repeatGroup_);
    repeatCountSpin_->setRange(1, 9999999);
    repeatCountSpin_->setValue(1);
    repeatCountSpin_->setFixedWidth(74);
    repeatCountSpin_->setAlignment(Qt::AlignRight);
    repeatCountSpin_->setEnabled(false);
    auto *timesLabel = new QLabel(QStringLiteral("times"), repeatGroup_);

    repeatCountRow->addWidget(repeatCountRadio_);
    repeatCountRow->addWidget(repeatCountSpin_);
    repeatCountRow->addWidget(timesLabel);
    repeatCountRow->addStretch();

    repeatUntilStoppedRadio_ = new QRadioButton(QStringLiteral("Repeat until stopped"), repeatGroup_);
    repeatUntilStoppedRadio_->setChecked(true);

    repeatLayout->addLayout(repeatCountRow);
    repeatLayout->addWidget(repeatUntilStoppedRadio_);

    middleRow->addWidget(optionsGroup_, 1);
    middleRow->addWidget(repeatGroup_, 1);
    mainLayout->addLayout(middleRow);

    positionGroup_ = new QGroupBox(QStringLiteral("Cursor position"), central);
    auto *posLayout = new QHBoxLayout(positionGroup_);
    posLayout->setContentsMargins(10, 10, 10, 10);
    posLayout->setSpacing(8);

    currentLocRadio_ = new QRadioButton(QStringLiteral("Current location"), positionGroup_);
    currentLocRadio_->setChecked(true);

    pickLocRadio_ = new QRadioButton(QString(), positionGroup_);
    pickLocationBtn_ = new QPushButton(QStringLiteral("Pick location"), positionGroup_);
    pickLocationBtn_->setMinimumHeight(26);
    pickLocationBtn_->setToolTip(QStringLiteral("Click anywhere on screen to capture X/Y coordinates"));

    posXSpin_ = new QSpinBox(positionGroup_);
    posXSpin_->setRange(-10000, 20000);
    posXSpin_->setValue(0);
    posXSpin_->setFixedWidth(64);
    posXSpin_->setAlignment(Qt::AlignRight);

    posYSpin_ = new QSpinBox(positionGroup_);
    posYSpin_->setRange(-10000, 20000);
    posYSpin_->setValue(0);
    posYSpin_->setFixedWidth(64);
    posYSpin_->setAlignment(Qt::AlignRight);

    posLayout->addWidget(currentLocRadio_);
    posLayout->addSpacing(10);
    posLayout->addWidget(pickLocRadio_);
    posLayout->addWidget(pickLocationBtn_);
    posLayout->addSpacing(4);
    posLayout->addWidget(new QLabel(QStringLiteral("X"), positionGroup_));
    posLayout->addWidget(posXSpin_);
    posLayout->addSpacing(2);
    posLayout->addWidget(new QLabel(QStringLiteral("Y"), positionGroup_));
    posLayout->addWidget(posYSpin_);
    posLayout->addStretch();

    mainLayout->addWidget(positionGroup_);

    auto *btnGrid = new QGridLayout();
    btnGrid->setHorizontalSpacing(10);
    btnGrid->setVerticalSpacing(8);

    startBtn_ = new QPushButton(QStringLiteral("Start (F6)"), central);
    stopBtn_ = new QPushButton(QStringLiteral("Stop (F6)"), central);
    hotkeyBtn_ = new QPushButton(QStringLiteral("Hotkey setting"), central);
    helpBtn_ = new QPushButton(QStringLiteral("Help / Setup >>"), central);

    QFont actionFont = font();
    actionFont.setBold(true);
    startBtn_->setFont(actionFont);
    stopBtn_->setFont(actionFont);

    for (QPushButton *b : {startBtn_, stopBtn_, hotkeyBtn_, helpBtn_}) {
        b->setMinimumHeight(38);
        b->setCursor(Qt::PointingHandCursor);
    }
    stopBtn_->setEnabled(false);

    btnGrid->addWidget(startBtn_, 0, 0);
    btnGrid->addWidget(stopBtn_, 0, 1);
    btnGrid->addWidget(hotkeyBtn_, 1, 0);
    btnGrid->addWidget(helpBtn_, 1, 1);
    mainLayout->addLayout(btnGrid);

    auto *sb = statusBar();
    sb->setSizeGripEnabled(false);

    statusDot_ = new QLabel(QStringLiteral("●"), this);
    statusDot_->setContentsMargins(6, 0, 2, 0);
    statusText_ = new QLabel(QStringLiteral("Ready"), this);
    clickCounterLabel_ = new QLabel(QStringLiteral("Clicks: 0"), this);
    clickCounterLabel_->setContentsMargins(0, 0, 8, 0);

    sb->addWidget(statusDot_);
    sb->addWidget(statusText_, 1);
    sb->addPermanentWidget(clickCounterLabel_);

    for (QSpinBox *spin : {hoursSpin_, minsSpin_, secsSpin_, msSpin_}) {
        connect(spin, qOverload<int>(&QSpinBox::valueChanged), this, &MainWindow::updateRateLabel);
    }
    connect(randomOffsetCheck_, &QCheckBox::toggled, randomOffsetSpin_, &QSpinBox::setEnabled);
    connect(repeatCountRadio_, &QRadioButton::toggled, repeatCountSpin_, &QSpinBox::setEnabled);

    connect(posXSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this]() {
        if (posXSpin_->hasFocus()) pickLocRadio_->setChecked(true);
    });
    connect(posYSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this]() {
        if (posYSpin_->hasFocus()) pickLocRadio_->setChecked(true);
    });

    connect(pickLocationBtn_, &QPushButton::clicked, this, &MainWindow::startPickLocation);
    connect(startBtn_, &QPushButton::clicked, this, &MainWindow::startClicking);
    connect(stopBtn_, &QPushButton::clicked, this, &MainWindow::stopClicking);
    connect(hotkeyBtn_, &QPushButton::clicked, this, &MainWindow::openHotkeyDialog);
    connect(helpBtn_, &QPushButton::clicked, this, &MainWindow::openHelpDialog);
}

void MainWindow::loadSettings() {
    QSettings s(QStringLiteral("OPAutoClicker"), QStringLiteral("OPAutoClicker"));
    hoursSpin_->setValue(s.value(QStringLiteral("interval/hours"), 0).toInt());
    minsSpin_->setValue(s.value(QStringLiteral("interval/mins"), 0).toInt());
    secsSpin_->setValue(s.value(QStringLiteral("interval/secs"), 0).toInt());
    msSpin_->setValue(s.value(QStringLiteral("interval/ms"), 100).toInt());

    randomOffsetCheck_->setChecked(s.value(QStringLiteral("interval/randomEnabled"), false).toBool());
    randomOffsetSpin_->setValue(s.value(QStringLiteral("interval/randomMs"), 40).toInt());

    mouseButtonCombo_->setCurrentIndex(s.value(QStringLiteral("options/button"), 0).toInt());
    clickTypeCombo_->setCurrentIndex(s.value(QStringLiteral("options/clickType"), 0).toInt());

    const bool useCount = s.value(QStringLiteral("repeat/useCount"), false).toBool();
    repeatCountRadio_->setChecked(useCount);
    repeatUntilStoppedRadio_->setChecked(!useCount);
    repeatCountSpin_->setValue(s.value(QStringLiteral("repeat/count"), 1).toInt());

    const bool useFixed = s.value(QStringLiteral("position/useFixed"), false).toBool();
    pickLocRadio_->setChecked(useFixed);
    currentLocRadio_->setChecked(!useFixed);
    posXSpin_->setValue(s.value(QStringLiteral("position/x"), 0).toInt());
    posYSpin_->setValue(s.value(QStringLiteral("position/y"), 0).toInt());

    hotkey_.qtKey = s.value(QStringLiteral("hotkey/qtKey"), static_cast<int>(Qt::Key_F6)).toInt();
    hotkey_.modifiers = static_cast<Qt::KeyboardModifiers>(
        s.value(QStringLiteral("hotkey/modifiers"), 0).toInt());
    hotkey_.evdevCode = s.value(QStringLiteral("hotkey/evdevCode"), qtKeyToEvdev(hotkey_.qtKey)).toInt();
    hotkey_.mode = static_cast<HotkeyMode>(s.value(QStringLiteral("hotkey/mode"), 0).toInt());

    backendPref_ = static_cast<BackendPreference>(s.value(QStringLiteral("app/backend"), 0).toInt());
    alwaysOnTop_ = s.value(QStringLiteral("app/alwaysOnTop"), false).toBool();
}

void MainWindow::saveSettings() {
    QSettings s(QStringLiteral("OPAutoClicker"), QStringLiteral("OPAutoClicker"));
    s.setValue(QStringLiteral("interval/hours"), hoursSpin_->value());
    s.setValue(QStringLiteral("interval/mins"), minsSpin_->value());
    s.setValue(QStringLiteral("interval/secs"), secsSpin_->value());
    s.setValue(QStringLiteral("interval/ms"), msSpin_->value());

    s.setValue(QStringLiteral("interval/randomEnabled"), randomOffsetCheck_->isChecked());
    s.setValue(QStringLiteral("interval/randomMs"), randomOffsetSpin_->value());

    s.setValue(QStringLiteral("options/button"), mouseButtonCombo_->currentIndex());
    s.setValue(QStringLiteral("options/clickType"), clickTypeCombo_->currentIndex());

    s.setValue(QStringLiteral("repeat/useCount"), repeatCountRadio_->isChecked());
    s.setValue(QStringLiteral("repeat/count"), repeatCountSpin_->value());

    s.setValue(QStringLiteral("position/useFixed"), pickLocRadio_->isChecked());
    s.setValue(QStringLiteral("position/x"), posXSpin_->value());
    s.setValue(QStringLiteral("position/y"), posYSpin_->value());

    s.setValue(QStringLiteral("hotkey/qtKey"), hotkey_.qtKey);
    s.setValue(QStringLiteral("hotkey/modifiers"), static_cast<int>(hotkey_.modifiers));
    s.setValue(QStringLiteral("hotkey/evdevCode"), hotkey_.evdevCode);
    s.setValue(QStringLiteral("hotkey/mode"), static_cast<int>(hotkey_.mode));

    s.setValue(QStringLiteral("app/backend"), static_cast<int>(backendPref_));
    s.setValue(QStringLiteral("app/alwaysOnTop"), alwaysOnTop_);
}

ClickConfig MainWindow::readConfigFromUi() const {
    ClickConfig cfg;
    cfg.hours = hoursSpin_->value();
    cfg.minutes = minsSpin_->value();
    cfg.seconds = secsSpin_->value();
    cfg.milliseconds = msSpin_->value();

    cfg.randomOffsetEnabled = randomOffsetCheck_->isChecked();
    cfg.randomOffsetMs = randomOffsetSpin_->value();

    cfg.button = static_cast<MouseButton>(mouseButtonCombo_->currentData().toInt());
    cfg.clickType = static_cast<ClickType>(clickTypeCombo_->currentData().toInt());

    cfg.repeatMode = repeatCountRadio_->isChecked() ? RepeatMode::Count : RepeatMode::UntilStopped;
    cfg.repeatCount = repeatCountSpin_->value();

    cfg.positionMode = pickLocRadio_->isChecked() ? PositionMode::FixedLocation
                                                  : PositionMode::CurrentLocation;
    cfg.posX = posXSpin_->value();
    cfg.posY = posYSpin_->value();
    return cfg;
}

BackendDiagnostics MainWindow::collectDiagnostics() const {
    BackendDiagnostics d = probeEnvironmentDiagnostics();
    if (backend_) {
        d.activeClickBackend = backend_->name();
        d.clickBackendDetail = backend_->detail();
        d.clickReady = backend_->isReady();
    }
    if (hotkeyManager_) {
        d.activeHotkeyBackend = hotkeyManager_->backendName();
        d.hotkeyBackendDetail = hotkeyManager_->backendDetail();
        d.globalHotkeysReady = hotkeyManager_->isGlobalActive();
    }
    return d;
}

void MainWindow::applyBackend(BackendPreference pref) {
    backendPref_ = pref;
    backend_ = createInputBackend(pref);
    if (engine_) {
        engine_->setBackend(backend_);
    }
    updateStatusBanner();
    if (helpDialog_) {
        helpDialog_->updateDiagnostics(collectDiagnostics());
    }
}

void MainWindow::setupTrayIcon() {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }

    trayMenu_ = new QMenu(this);
    trayShowHideAction_ = trayMenu_->addAction(QStringLiteral("Hide Window"));
    trayToggleClickAction_ = trayMenu_->addAction(QStringLiteral("Start (F6)"));
    trayMenu_->addSeparator();
    QAction *quitAction = trayMenu_->addAction(QStringLiteral("Quit"));

    connect(trayShowHideAction_, &QAction::triggered, this, [this]() {
        if (isVisible() && !isMinimized() && !minimizedToHyprlandSpecial_) {
            minimizeWindow();
        } else {
            restoreWindow();
        }
    });
    connect(trayToggleClickAction_, &QAction::triggered, this, &MainWindow::toggleClicking);
    connect(quitAction, &QAction::triggered, this, &QWidget::close);

    trayIcon_ = new QSystemTrayIcon(windowIcon(), this);
    trayIcon_->setContextMenu(trayMenu_);
    trayIcon_->setToolTip(QStringLiteral("OP Auto Clicker"));
    connect(trayIcon_, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
                    if (isVisible() && !isMinimized() && !minimizedToHyprlandSpecial_) {
                        minimizeWindow();
                    } else {
                        restoreWindow();
                    }
                }
            });
    trayIcon_->show();
}

void MainWindow::applyAlwaysOnTop(bool enabled) {
    alwaysOnTop_ = enabled;
    if (pinBtn_) {
        pinBtn_->blockSignals(true);
        pinBtn_->setChecked(enabled);
        pinBtn_->setStyleSheet(enabled
            ? QStringLiteral("QPushButton { background-color: #2563eb; color: white; border-radius: 3px; }")
            : QString());
        pinBtn_->blockSignals(false);
    }
    const bool wasVisible = isVisible();
    setWindowFlag(Qt::WindowStaysOnTopHint, enabled);
    if (wasVisible) {
        show();
    }
}

void MainWindow::updateHotkeyLabels() {
    const QString keyStr = hotkey_.displayString();
    startBtn_->setText(QStringLiteral("Start (%1)").arg(keyStr));
    stopBtn_->setText(QStringLiteral("Stop (%1)").arg(keyStr));

    if (windowShortcut_) {
        if (hotkeyManager_ && hotkeyManager_->isGlobalActive()) {
            windowShortcut_->setEnabled(false);
        } else {
            windowShortcut_->setKey(QKeySequence(
                QKeyCombination(hotkey_.modifiers, static_cast<Qt::Key>(hotkey_.qtKey))));
            windowShortcut_->setEnabled(true);
        }
    }
    updateTrayState();
}

void MainWindow::updateRateLabel() {
    const int64_t totalMs = static_cast<int64_t>(hoursSpin_->value()) * 3600000LL +
                            static_cast<int64_t>(minsSpin_->value()) * 60000LL +
                            static_cast<int64_t>(secsSpin_->value()) * 1000LL +
                            static_cast<int64_t>(msSpin_->value());

    if (totalMs <= 0) {
        rateLabel_->setText(QStringLiteral("Max speed (1 ms)"));
    } else if (totalMs <= 1000) {
        const double cps = 1000.0 / static_cast<double>(totalMs);
        rateLabel_->setText(QStringLiteral("%1 CPS").arg(cps, 0, 'f', cps >= 100.0 ? 0 : 1));
    } else {
        const double secs = static_cast<double>(totalMs) / 1000.0;
        rateLabel_->setText(QStringLiteral("1 click / %1 s").arg(secs, 0, 'f', 1));
    }
}

void MainWindow::setConfigControlsEnabled(bool enabled) {
    intervalGroup_->setEnabled(enabled);
    optionsGroup_->setEnabled(enabled);
    repeatGroup_->setEnabled(enabled);
    positionGroup_->setEnabled(enabled);
    hotkeyBtn_->setEnabled(enabled);
}

void MainWindow::updateRunningStateUi(bool running) {
    startBtn_->setEnabled(!running);
    stopBtn_->setEnabled(running);
    setConfigControlsEnabled(!running);

    if (running) {
        setWindowTitle(QStringLiteral("OP Auto Clicker [Running]"));
        if (titleLabel_) titleLabel_->setText(QStringLiteral("OP Auto Clicker [Running]"));
        stopBtn_->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: #dc2626; color: white; border-radius: 4px; }"
            "QPushButton:hover { background-color: #b91c1c; }"));
        startBtn_->setStyleSheet(QString());
        statusDot_->setStyleSheet(QStringLiteral("color: #22c55e; font-weight: bold;"));
        statusText_->setText(QStringLiteral("Clicking...  (Press %1 to stop)").arg(hotkey_.displayString()));
    } else {
        setWindowTitle(QStringLiteral("OP Auto Clicker"));
        if (titleLabel_) titleLabel_->setText(QStringLiteral("OP Auto Clicker"));
        stopBtn_->setStyleSheet(QString());
        startBtn_->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: #2563eb; color: white; border-radius: 4px; }"
            "QPushButton:hover { background-color: #1d4ed8; }"));
        updateStatusBanner();
    }
    updateTrayState();
}

void MainWindow::updateTrayState() {
    if (!trayIcon_) return;
    const bool running = engine_ && engine_->isRunning();
    const bool shown = isVisible() && !isMinimized() && !minimizedToHyprlandSpecial_;
    const QString keyStr = hotkey_.displayString();
    if (trayShowHideAction_) {
        trayShowHideAction_->setText(shown ? QStringLiteral("Hide Window") : QStringLiteral("Show Window"));
    }
    if (trayToggleClickAction_) {
        trayToggleClickAction_->setText(running
            ? QStringLiteral("Stop (%1)").arg(keyStr)
            : QStringLiteral("Start (%1)").arg(keyStr));
    }
    trayIcon_->setToolTip(running
        ? QStringLiteral("OP Auto Clicker — Running (%1 to stop)").arg(keyStr)
        : QStringLiteral("OP Auto Clicker — Ready (%1 to start)").arg(keyStr));
}

void MainWindow::updateStatusBanner() {
    if (engine_ && engine_->isRunning()) {
        return;
    }

    if (!backend_ || !backend_->isReady()) {
        statusDot_->setStyleSheet(QStringLiteral("color: #ef4444; font-weight: bold;"));
        statusText_->setText(QStringLiteral("Backend not ready — click Help / Setup >>"));
        return;
    }

    const bool globalHk = hotkeyManager_ && hotkeyManager_->isGlobalActive();
    statusDot_->setStyleSheet(globalHk
                                  ? QStringLiteral("color: #22c55e; font-weight: bold;")
                                  : QStringLiteral("color: #f59e0b; font-weight: bold;"));
    statusText_->setText(
        QStringLiteral("Ready • %1 • %2")
            .arg(backend_->name(),
                 globalHk ? QStringLiteral("Global %1").arg(hotkey_.displayString())
                          : QStringLiteral("Window hotkey / IPC")));
}

void MainWindow::startClicking() {
    if (!engine_ || engine_->isRunning()) {
        return;
    }
    const ClickConfig cfg = readConfigFromUi();
    saveSettings();
    engine_->start(cfg);
}

void MainWindow::stopClicking() {
    if (engine_ && engine_->isRunning()) {
        engine_->stop();
    }
}

void MainWindow::toggleClicking() {
    if (toggleDebounce_.elapsed() < 120) {
        return;
    }
    toggleDebounce_.restart();

    if (engine_ && engine_->isRunning()) {
        stopClicking();
    } else {
        startClicking();
    }
}

void MainWindow::minimizeWindow() {
    if (trayIcon_ && trayIcon_->isVisible()) {
        hide();
        updateTrayState();
        return;
    }
    if (isHyprlandIpcAvailable()) {
        if (dispatchHyprlandIpc(QStringLiteral("movetoworkspacesilent special:minimized"))) {
            minimizedToHyprlandSpecial_ = true;
            updateTrayState();
            return;
        }
    }
    showMinimized();
}

void MainWindow::restoreWindow() {
    if (minimizedToHyprlandSpecial_ && isHyprlandIpcAvailable()) {
        dispatchHyprlandIpc(QStringLiteral("movetoworkspace +0,title:^OP Auto Clicker"));
        minimizedToHyprlandSpecial_ = false;
    }
    showNormal();
    raise();
    activateWindow();
    updateTrayState();
}

void MainWindow::handleIpcCommand(const QString &command) {
    const QString cmd = command.trimmed().toLower();
    if (cmd == QStringLiteral("toggle")) {
        toggleClicking();
    } else if (cmd == QStringLiteral("start")) {
        startClicking();
    } else if (cmd == QStringLiteral("stop")) {
        stopClicking();
    } else if (cmd == QStringLiteral("raise")) {
        restoreWindow();
    }
}

void MainWindow::openHotkeyDialog() {
    if (hotkeyManager_) hotkeyManager_->setPaused(true);
    HotkeyDialog dlg(hotkey_, hotkeyManager_ && hotkeyManager_->isGlobalActive(), this);
    if (dlg.exec() == QDialog::Accepted) {
        hotkey_ = dlg.selectedBinding();
        if (hotkeyManager_) {
            hotkeyManager_->setBinding(hotkey_);
        }
        updateHotkeyLabels();
        updateStatusBanner();
        saveSettings();
    }
    if (hotkeyManager_) hotkeyManager_->setPaused(false);
}

void MainWindow::openHelpDialog() {
    if (!helpDialog_) {
        helpDialog_ = new HelpDialog(collectDiagnostics(), backendPref_, alwaysOnTop_,
                                     QCoreApplication::applicationFilePath(), this);
        connect(helpDialog_, &HelpDialog::backendPreferenceChanged,
                this, [this](BackendPreference pref) {
                    applyBackend(pref);
                    saveSettings();
                });
        connect(helpDialog_, &HelpDialog::alwaysOnTopChanged,
                this, [this](bool enabled) {
                    applyAlwaysOnTop(enabled);
                    saveSettings();
                });
        connect(helpDialog_, &QDialog::finished, this, [this]() {
            helpDialog_->deleteLater();
            helpDialog_ = nullptr;
        });
    } else {
        helpDialog_->updateDiagnostics(collectDiagnostics());
    }
    helpDialog_->show();
    helpDialog_->raise();
    helpDialog_->activateWindow();
}

void MainWindow::startPickLocation() {
    if (!locationPicker_) return;
    pickLocationBtn_->setEnabled(false);
    pickLocationBtn_->setText(QStringLiteral("Picking..."));
    statusDot_->setStyleSheet(QStringLiteral("color: #3b82f6; font-weight: bold;"));
    statusText_->setText(QStringLiteral("Click anywhere on screen to pick position (Esc cancels)"));
    locationPicker_->startPicking();
}

void MainWindow::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        if (QWindow *wh = windowHandle()) {
            wh->startSystemMove();
            event->accept();
            return;
        }
    }
    QMainWindow::mousePressEvent(event);
}

void MainWindow::closeEvent(QCloseEvent *event) {
    saveSettings();
    stopClicking();
    if (trayIcon_) {
        trayIcon_->hide();
    }
    QMainWindow::closeEvent(event);
}

}
