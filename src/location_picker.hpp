#pragma once

#include <QObject>
#include <QPoint>
#include <QProcess>

namespace autoclicker {

class LocationPicker : public QObject {
    Q_OBJECT

public:
    explicit LocationPicker(QObject *parent = nullptr);
    ~LocationPicker() override;

    void startPicking();
    void cancel();
    bool isPicking() const { return active_; }

signals:
    void locationPicked(int x, int y);
    void cancelled();
    void failed(const QString &reason);

private:
    void startSlurpPicker(const QString &slurpPath);
    void startOverlayPicker();

    bool active_ = false;
    QProcess *slurpProcess_ = nullptr;
    QWidget *overlayWidget_ = nullptr;
};

}
