#pragma once

#include "types.hpp"

#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

namespace autoclicker {

class HotkeyDialog : public QDialog {
    Q_OBJECT

public:
    explicit HotkeyDialog(const HotkeyBinding &current, bool globalActive,
                          QWidget *parent = nullptr);

    HotkeyBinding selectedBinding() const;

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    void beginCapture();
    void endCapture();
    void updatePreview();

    HotkeyBinding binding_;
    bool capturing_ = false;

    QPushButton *captureBtn_ = nullptr;
    QLineEdit *keyDisplay_ = nullptr;
    QComboBox *modeCombo_ = nullptr;
    QLabel *hintLabel_ = nullptr;
};

}
