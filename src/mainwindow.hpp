#pragma once

#include "click_engine.hpp"
#include "hotkey_manager.hpp"
#include "location_picker.hpp"
#include "types.hpp"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QGroupBox>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPushButton>
#include <QRadioButton>
#include <QShortcut>
#include <QSpinBox>
#include <QSystemTrayIcon>

#include <memory>

namespace autoclicker {

class HelpDialog;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

public slots:
    void startClicking();
    void stopClicking();
    void toggleClicking();
    void minimizeWindow();
    void restoreWindow();
    void handleIpcCommand(const QString &command);

protected:
    void closeEvent(QCloseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    void buildUi();
    void createAppIcon();
    void setupTrayIcon();
    void loadSettings();
    void saveSettings();

    ClickConfig readConfigFromUi() const;
    BackendDiagnostics collectDiagnostics() const;

    void applyBackend(BackendPreference pref);
    void applyAlwaysOnTop(bool enabled);
    void updateHotkeyLabels();
    void updateRateLabel();
    void updateRunningStateUi(bool running);
    void updateStatusBanner();
    void updateTrayState();
    void setConfigControlsEnabled(bool enabled);

    void openHotkeyDialog();
    void openHelpDialog();
    void startPickLocation();

    std::shared_ptr<IInputBackend> backend_;
    ClickEngine *engine_ = nullptr;
    GlobalHotkeyManager *hotkeyManager_ = nullptr;
    LocationPicker *locationPicker_ = nullptr;
    QShortcut *windowShortcut_ = nullptr;
    QElapsedTimer toggleDebounce_;

    BackendPreference backendPref_ = BackendPreference::Auto;
    HotkeyBinding hotkey_;
    bool alwaysOnTop_ = false;
    bool minimizedToHyprlandSpecial_ = false;
    HelpDialog *helpDialog_ = nullptr;

    QSystemTrayIcon *trayIcon_ = nullptr;
    QMenu *trayMenu_ = nullptr;
    QAction *trayShowHideAction_ = nullptr;
    QAction *trayToggleClickAction_ = nullptr;

    QWidget *titleBar_ = nullptr;
    QLabel *titleLabel_ = nullptr;
    QPushButton *pinBtn_ = nullptr;
    QPushButton *minimizeBtn_ = nullptr;
    QPushButton *closeBtn_ = nullptr;

    QGroupBox *intervalGroup_ = nullptr;
    QSpinBox *hoursSpin_ = nullptr;
    QSpinBox *minsSpin_ = nullptr;
    QSpinBox *secsSpin_ = nullptr;
    QSpinBox *msSpin_ = nullptr;
    QCheckBox *randomOffsetCheck_ = nullptr;
    QSpinBox *randomOffsetSpin_ = nullptr;
    QLabel *rateLabel_ = nullptr;

    QGroupBox *optionsGroup_ = nullptr;
    QComboBox *mouseButtonCombo_ = nullptr;
    QComboBox *clickTypeCombo_ = nullptr;

    QGroupBox *repeatGroup_ = nullptr;
    QRadioButton *repeatCountRadio_ = nullptr;
    QSpinBox *repeatCountSpin_ = nullptr;
    QRadioButton *repeatUntilStoppedRadio_ = nullptr;

    QGroupBox *positionGroup_ = nullptr;
    QRadioButton *currentLocRadio_ = nullptr;
    QRadioButton *pickLocRadio_ = nullptr;
    QPushButton *pickLocationBtn_ = nullptr;
    QSpinBox *posXSpin_ = nullptr;
    QSpinBox *posYSpin_ = nullptr;

    QPushButton *startBtn_ = nullptr;
    QPushButton *stopBtn_ = nullptr;
    QPushButton *hotkeyBtn_ = nullptr;
    QPushButton *helpBtn_ = nullptr;

    QLabel *statusDot_ = nullptr;
    QLabel *statusText_ = nullptr;
    QLabel *clickCounterLabel_ = nullptr;
};

}
