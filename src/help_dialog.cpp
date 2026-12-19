#include "help_dialog.hpp"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QTimer>
#include <QVBoxLayout>

namespace autoclicker {

class ClickTestPad final : public QPushButton {
public:
    explicit ClickTestPad(QWidget *parent = nullptr) : QPushButton(parent) {
        setMinimumHeight(56);
        setCursor(Qt::PointingHandCursor);
        timer_.start();
        refreshLabel();

        decayTimer_ = new QTimer(this);
        decayTimer_->setInterval(200);
        connect(decayTimer_, &QTimer::timeout, this, &ClickTestPad::refreshLabel);
        decayTimer_->start();
    }

    void resetStats() {
        total_ = 0;
        timestamps_.clear();
        lastButton_.clear();
        refreshLabel();
    }

protected:
    void mousePressEvent(QMouseEvent *event) override {
        const qint64 now = timer_.elapsed();
        timestamps_.push_back(now);
        ++total_;

        switch (event->button()) {
            case Qt::LeftButton:   lastButton_ = QStringLiteral("Left");   break;
            case Qt::RightButton:  lastButton_ = QStringLiteral("Right");  break;
            case Qt::MiddleButton: lastButton_ = QStringLiteral("Middle"); break;
            default:               lastButton_ = QStringLiteral("Other");  break;
        }
        refreshLabel();
        QPushButton::mousePressEvent(event);
    }

private:
    void refreshLabel() {
        const qint64 now = timer_.elapsed();
        while (!timestamps_.empty() && now - timestamps_.front() > 1000) {
            timestamps_.pop_front();
        }
        const double cps = static_cast<double>(timestamps_.size());
        if (total_ == 0) {
            setText(QStringLiteral("Click Test Pad — Click here (Left / Right / Middle) to test CPS"));
        } else {
            setText(QStringLiteral("Clicks: %1   |   Live: %2 CPS   |   Last: %3")
                        .arg(total_)
                        .arg(cps, 0, 'f', 1)
                        .arg(lastButton_));
        }
    }

    QElapsedTimer timer_;
    QTimer *decayTimer_ = nullptr;
    std::deque<qint64> timestamps_;
    quint64 total_ = 0;
    QString lastButton_;
};

HelpDialog::HelpDialog(const BackendDiagnostics &diag,
                       BackendPreference currentPref,
                       bool alwaysOnTop,
                       const QString &executablePath,
                       QWidget *parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("Settings, Diagnostics & Test Pad"));
    setMinimumWidth(520);

    auto *root = new QVBoxLayout(this);
    root->setSpacing(10);
    root->setContentsMargins(14, 14, 14, 12);

    auto *settingsBox = new QGroupBox(QStringLiteral("Settings"), this);
    auto *settingsLayout = new QVBoxLayout(settingsBox);
    settingsLayout->setSpacing(8);

    auto *backendRow = new QHBoxLayout();
    auto *backendLabel = new QLabel(QStringLiteral("Input backend:"), settingsBox);
    backendCombo_ = new QComboBox(settingsBox);
    backendCombo_->addItem(QStringLiteral("Auto (Recommended)"), static_cast<int>(BackendPreference::Auto));
    backendCombo_->addItem(QStringLiteral("Linux uinput (/dev/uinput)"), static_cast<int>(BackendPreference::UInput));
    backendCombo_->addItem(QStringLiteral("ydotool (ydotoold daemon)"), static_cast<int>(BackendPreference::Ydotool));
#ifdef HAVE_X11
    backendCombo_->addItem(QStringLiteral("X11 XTest"), static_cast<int>(BackendPreference::X11));
#endif
    const int prefIdx = backendCombo_->findData(static_cast<int>(currentPref));
    if (prefIdx >= 0) backendCombo_->setCurrentIndex(prefIdx);

    auto *applyBackendBtn = new QPushButton(QStringLiteral("Apply / Reload"), settingsBox);
    backendRow->addWidget(backendLabel);
    backendRow->addWidget(backendCombo_, 1);
    backendRow->addWidget(applyBackendBtn);
    settingsLayout->addLayout(backendRow);

    alwaysOnTopCheck_ = new QCheckBox(QStringLiteral("Keep OP Auto Clicker always on top"), settingsBox);
    alwaysOnTopCheck_->setChecked(alwaysOnTop);
    settingsLayout->addWidget(alwaysOnTopCheck_);
    root->addWidget(settingsBox);

    auto *diagBox = new QGroupBox(QStringLiteral("System & Wayland Diagnostics"), this);
    auto *diagForm = new QFormLayout(diagBox);
    diagForm->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    diagForm->setSpacing(6);

    sessionValue_ = new QLabel(diagBox);
    clickBackendValue_ = new QLabel(diagBox);
    clickBackendValue_->setWordWrap(true);
    hotkeyBackendValue_ = new QLabel(diagBox);
    hotkeyBackendValue_->setWordWrap(true);

    diagForm->addRow(QStringLiteral("Environment:"), sessionValue_);
    diagForm->addRow(QStringLiteral("Click backend:"), clickBackendValue_);
    diagForm->addRow(QStringLiteral("Hotkeys:"), hotkeyBackendValue_);
    root->addWidget(diagBox);

    auto *setupBox = new QGroupBox(QStringLiteral("Wayland / Hyprland Quick Setup"), this);
    auto *setupLayout = new QVBoxLayout(setupBox);
    setupLayout->setSpacing(6);

    const QString udevCmd = QStringLiteral(
        "# 1) Enable /dev/uinput & global hotkeys without sudo (log out & back in once):\n"
        "sudo usermod -aG input $USER\n"
        "echo 'KERNEL==\"uinput\", GROUP=\"input\", MODE=\"0660\"' | sudo tee /etc/udev/rules.d/99-uinput.rules\n"
        "sudo udevadm control --reload-rules && sudo udevadm trigger\n\n"
        "# 2) Optional Hyprland keybind (works even without /dev/input permissions):\n"
        "bind = , F6, exec, %1 --toggle").arg(executablePath);

    auto *cmdEdit = new QPlainTextEdit(udevCmd, setupBox);
    cmdEdit->setReadOnly(true);
    cmdEdit->setMaximumHeight(112);
    QFont mono(QStringLiteral("monospace"));
    mono.setStyleHint(QFont::Monospace);
    mono.setPointSize(std::max(8, font().pointSize() - 1));
    cmdEdit->setFont(mono);

    auto *copyRow = new QHBoxLayout();
    copyRow->addStretch();
    auto *copyBtn = new QPushButton(QStringLiteral("Copy Setup Commands"), setupBox);
    copyRow->addWidget(copyBtn);

    setupLayout->addWidget(cmdEdit);
    setupLayout->addLayout(copyRow);
    root->addWidget(setupBox);

    auto *testBox = new QGroupBox(QStringLiteral("Click Test Pad"), this);
    auto *testLayout = new QHBoxLayout(testBox);
    testPad_ = new ClickTestPad(testBox);
    auto *resetPadBtn = new QPushButton(QStringLiteral("Reset"), testBox);
    resetPadBtn->setMinimumHeight(56);
    testLayout->addWidget(testPad_, 1);
    testLayout->addWidget(resetPadBtn);
    root->addWidget(testBox);

    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Close, this);
    root->addWidget(buttonBox);

    connect(applyBackendBtn, &QPushButton::clicked, this, [this]() {
        const auto pref = static_cast<BackendPreference>(backendCombo_->currentData().toInt());
        emit backendPreferenceChanged(pref);
    });
    connect(alwaysOnTopCheck_, &QCheckBox::toggled, this, &HelpDialog::alwaysOnTopChanged);
    connect(copyBtn, &QPushButton::clicked, this, [udevCmd, copyBtn]() {
        if (auto *cb = QApplication::clipboard()) {
            cb->setText(udevCmd);
            copyBtn->setText(QStringLiteral("Copied!"));
            QTimer::singleShot(1500, copyBtn, [copyBtn]() {
                copyBtn->setText(QStringLiteral("Copy Setup Commands"));
            });
        }
    });
    connect(resetPadBtn, &QPushButton::clicked, testPad_, &ClickTestPad::resetStats);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::accept);

    updateDiagnostics(diag);
}

void HelpDialog::updateDiagnostics(const BackendDiagnostics &diag) {
    sessionValue_->setText(
        QStringLiteral("%1 (%2)  |  slurp: %3  |  Hyprland IPC: %4")
            .arg(diag.sessionType,
                 diag.desktopEnv,
                 diag.hasSlurp ? QStringLiteral("yes") : QStringLiteral("no"),
                 diag.hasHyprlandIpc ? QStringLiteral("yes") : QStringLiteral("no")));

    const QString clickColor = diag.clickReady ? QStringLiteral("#22c55e") : QStringLiteral("#ef4444");
    const QString clickState = diag.clickReady ? QStringLiteral("Ready") : QStringLiteral("Not ready");
    clickBackendValue_->setText(
        QStringLiteral("<b style='color:%1'>%2</b> — %3 (%4)")
            .arg(clickColor, clickState, diag.activeClickBackend.toHtmlEscaped(),
                 diag.clickBackendDetail.toHtmlEscaped()));

    const QString hkColor = diag.globalHotkeysReady ? QStringLiteral("#22c55e") : QStringLiteral("#f59e0b");
    const QString hkState = diag.globalHotkeysReady ? QStringLiteral("Global Active") : QStringLiteral("In-window + IPC");
    hotkeyBackendValue_->setText(
        QStringLiteral("<b style='color:%1'>%2</b> — %3")
            .arg(hkColor, hkState, diag.hotkeyBackendDetail.toHtmlEscaped()));
}

}
