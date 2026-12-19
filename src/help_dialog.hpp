#pragma once

#include "types.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QElapsedTimer>
#include <deque>

namespace autoclicker {

class ClickTestPad;

class HelpDialog : public QDialog {
    Q_OBJECT

public:
    explicit HelpDialog(const BackendDiagnostics &diag,
                        BackendPreference currentPref,
                        bool alwaysOnTop,
                        const QString &executablePath,
                        QWidget *parent = nullptr);

    void updateDiagnostics(const BackendDiagnostics &diag);

signals:
    void backendPreferenceChanged(BackendPreference pref);
    void alwaysOnTopChanged(bool enabled);

private:
    QComboBox *backendCombo_ = nullptr;
    QCheckBox *alwaysOnTopCheck_ = nullptr;
    QLabel *sessionValue_ = nullptr;
    QLabel *clickBackendValue_ = nullptr;
    QLabel *hotkeyBackendValue_ = nullptr;
    ClickTestPad *testPad_ = nullptr;
};

}
