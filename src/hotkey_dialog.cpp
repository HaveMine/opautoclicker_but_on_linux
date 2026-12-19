#include "hotkey_dialog.hpp"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QVBoxLayout>

namespace autoclicker {

HotkeyDialog::HotkeyDialog(const HotkeyBinding &current, bool globalActive, QWidget *parent)
    : QDialog(parent), binding_(current) {
    setWindowTitle(QStringLiteral("Hotkey Setting"));
    setModal(true);
    setFixedWidth(360);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(12);
    mainLayout->setContentsMargins(16, 16, 16, 14);

    auto *keyRow = new QHBoxLayout();
    keyRow->setSpacing(10);

    captureBtn_ = new QPushButton(QStringLiteral("Start / Stop"), this);
    captureBtn_->setMinimumHeight(34);
    captureBtn_->setMinimumWidth(118);
    captureBtn_->setToolTip(QStringLiteral("Click and press any key to assign the Start/Stop hotkey"));

    keyDisplay_ = new QLineEdit(this);
    keyDisplay_->setReadOnly(true);
    keyDisplay_->setAlignment(Qt::AlignCenter);
    keyDisplay_->setMinimumHeight(34);
    keyDisplay_->setFocusPolicy(Qt::NoFocus);
    QFont displayFont = keyDisplay_->font();
    displayFont.setBold(true);
    displayFont.setPointSize(displayFont.pointSize() + 1);
    keyDisplay_->setFont(displayFont);

    keyRow->addWidget(captureBtn_);
    keyRow->addWidget(keyDisplay_, 1);
    mainLayout->addLayout(keyRow);

    auto *modeRow = new QHBoxLayout();
    modeRow->setSpacing(10);
    auto *modeLabel = new QLabel(QStringLiteral("Trigger mode:"), this);
    modeCombo_ = new QComboBox(this);
    modeCombo_->addItem(QStringLiteral("Toggle (press to start / stop)"),
                        static_cast<int>(HotkeyMode::Toggle));
    modeCombo_->addItem(QStringLiteral("Hold (click while key is held)"),
                        static_cast<int>(HotkeyMode::Hold));
    modeCombo_->setCurrentIndex(binding_.mode == HotkeyMode::Hold ? 1 : 0);

    modeRow->addWidget(modeLabel);
    modeRow->addWidget(modeCombo_, 1);
    mainLayout->addLayout(modeRow);

    hintLabel_ = new QLabel(this);
    hintLabel_->setWordWrap(true);
    QFont smallFont = hintLabel_->font();
    smallFont.setPointSize(std::max(8, smallFont.pointSize() - 1));
    hintLabel_->setFont(smallFont);
    if (globalActive) {
        hintLabel_->setText(QStringLiteral(
            "Click \"Start / Stop\" then press your desired key (e.g. F6, F8, Ctrl+X). "
            "Global hotkeys are active."));
    } else {
        hintLabel_->setText(QStringLiteral(
            "Click \"Start / Stop\" then press a key. Note: Global hotkeys require "
            "/dev/input access, or bind 'op-autoclicker --toggle' in Hyprland (see Help / Setup)."));
    }
    mainLayout->addWidget(hintLabel_);

    auto *btnRow = new QHBoxLayout();
    auto *resetBtn = new QPushButton(QStringLiteral("Default (F6)"), this);
    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);

    btnRow->addWidget(resetBtn);
    btnRow->addStretch();
    btnRow->addWidget(buttonBox);
    mainLayout->addLayout(btnRow);

    connect(captureBtn_, &QPushButton::clicked, this, [this]() {
        if (capturing_) {
            endCapture();
        } else {
            beginCapture();
        }
    });

    connect(resetBtn, &QPushButton::clicked, this, [this]() {
        endCapture();
        binding_.qtKey = Qt::Key_F6;
        binding_.modifiers = Qt::NoModifier;
        binding_.evdevCode = qtKeyToEvdev(Qt::Key_F6);
        modeCombo_->setCurrentIndex(0);
        updatePreview();
    });

    connect(buttonBox, &QDialogButtonBox::accepted, this, [this]() {
        binding_.mode = (modeCombo_->currentIndex() == 1) ? HotkeyMode::Hold : HotkeyMode::Toggle;
        accept();
    });
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    updatePreview();
}

HotkeyBinding HotkeyDialog::selectedBinding() const {
    HotkeyBinding result = binding_;
    result.mode = (modeCombo_->currentIndex() == 1) ? HotkeyMode::Hold : HotkeyMode::Toggle;
    return result;
}

void HotkeyDialog::beginCapture() {
    capturing_ = true;
    captureBtn_->setText(QStringLiteral("Press a key..."));
    keyDisplay_->setText(QStringLiteral("Waiting for key... (Esc cancels)"));
    keyDisplay_->setStyleSheet(QStringLiteral(
        "QLineEdit { border: 2px solid #3b82f6; color: #3b82f6; }"));
    setFocus(Qt::OtherFocusReason);
    grabKeyboard();
}

void HotkeyDialog::endCapture() {
    if (!capturing_) return;
    capturing_ = false;
    releaseKeyboard();
    captureBtn_->setText(QStringLiteral("Start / Stop"));
    keyDisplay_->setStyleSheet(QString());
    updatePreview();
}

void HotkeyDialog::updatePreview() {
    keyDisplay_->setText(binding_.displayString());
}

void HotkeyDialog::keyPressEvent(QKeyEvent *event) {
    if (!capturing_) {
        QDialog::keyPressEvent(event);
        return;
    }

    const int key = event->key();
    if (key == Qt::Key_Escape) {
        endCapture();
        event->accept();
        return;
    }

    if (key == Qt::Key_Control || key == Qt::Key_Shift ||
        key == Qt::Key_Alt || key == Qt::Key_Meta ||
        key == Qt::Key_AltGr || key == Qt::Key_unknown) {
        event->accept();
        return;
    }

    Qt::KeyboardModifiers mods = event->modifiers() &
                                 (Qt::ControlModifier | Qt::AltModifier |
                                  Qt::ShiftModifier | Qt::MetaModifier);

    binding_.qtKey = key;
    binding_.modifiers = mods;
    binding_.evdevCode = qtKeyToEvdev(key);
    endCapture();
    event->accept();
}

}
