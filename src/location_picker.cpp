#include "location_picker.hpp"

#include <QApplication>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QStandardPaths>
#include <QWidget>

namespace autoclicker {

namespace {

class CrosshairOverlay final : public QWidget {
public:
    explicit CrosshairOverlay(std::function<void(int, int)> onPick,
                              std::function<void()> onCancel)
        : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool),
          onPick_(std::move(onPick)),
          onCancel_(std::move(onCancel)) {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_DeleteOnClose, false);
        setMouseTracking(true);
        setCursor(Qt::CrossCursor);

        QRect virtualRect;
        for (QScreen *screen : QGuiApplication::screens()) {
            virtualRect = virtualRect.united(screen->geometry());
        }
        if (virtualRect.isEmpty()) {
            virtualRect = QRect(0, 0, 1920, 1080);
        }
        setGeometry(virtualRect);
        cursorGlobal_ = QCursor::pos();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        p.fillRect(rect(), QColor(0, 0, 0, 55));

        const QPoint localPos = mapFromGlobal(cursorGlobal_);

        QPen pen(QColor(59, 130, 246, 220), 1, Qt::DashLine);
        p.setPen(pen);
        p.drawLine(localPos.x(), 0, localPos.x(), height());
        p.drawLine(0, localPos.y(), width(), localPos.y());

        p.setPen(QPen(Qt::white, 2));
        p.setBrush(QColor(59, 130, 246));
        p.drawEllipse(localPos, 5, 5);

        const QString coordText = QStringLiteral("X: %1   Y: %2").arg(cursorGlobal_.x()).arg(cursorGlobal_.y());
        QFont badgeFont = font();
        badgeFont.setBold(true);
        p.setFont(badgeFont);
        const QRect textRect = p.fontMetrics().boundingRect(coordText).adjusted(-10, -6, 10, 6);
        QPoint badgeTopLeft = localPos + QPoint(16, 16);
        if (badgeTopLeft.x() + textRect.width() > width() - 10) {
            badgeTopLeft.setX(localPos.x() - textRect.width() - 16);
        }
        if (badgeTopLeft.y() + textRect.height() > height() - 10) {
            badgeTopLeft.setY(localPos.y() - textRect.height() - 16);
        }
        const QRect badgeRect(badgeTopLeft, textRect.size());
        p.setPen(QPen(QColor(59, 130, 246), 1.5));
        p.setBrush(QColor(20, 24, 31, 230));
        p.drawRoundedRect(badgeRect, 6, 6);
        p.setPen(Qt::white);
        p.drawText(badgeRect, Qt::AlignCenter, coordText);

        const QString hint = QStringLiteral("Click anywhere to pick cursor position  •  Press Esc to cancel");
        const QRect hintTextRect = p.fontMetrics().boundingRect(hint).adjusted(-18, -10, 18, 10);
        const QRect bannerRect((width() - hintTextRect.width()) / 2, 24,
                               hintTextRect.width(), hintTextRect.height());
        p.setPen(QPen(QColor(255, 255, 255, 60), 1));
        p.setBrush(QColor(15, 23, 42, 225));
        p.drawRoundedRect(bannerRect, 8, 8);
        p.setPen(Qt::white);
        p.drawText(bannerRect, Qt::AlignCenter, hint);
    }

    void mouseMoveEvent(QMouseEvent *event) override {
        cursorGlobal_ = event->globalPosition().toPoint();
        update();
    }

    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            const QPoint pt = event->globalPosition().toPoint();
            hide();
            if (onPick_) onPick_(pt.x(), pt.y());
        } else {
            hide();
            if (onCancel_) onCancel_();
        }
    }

    void keyPressEvent(QKeyEvent *event) override {
        if (event->key() == Qt::Key_Escape) {
            hide();
            if (onCancel_) onCancel_();
        }
    }

private:
    QPoint cursorGlobal_;
    std::function<void(int, int)> onPick_;
    std::function<void()> onCancel_;
};

}

LocationPicker::LocationPicker(QObject *parent) : QObject(parent) {}

LocationPicker::~LocationPicker() {
    cancel();
}

void LocationPicker::startPicking() {
    if (active_) {
        cancel();
    }
    active_ = true;

    const bool isWayland = (QGuiApplication::platformName().contains(QStringLiteral("wayland"),
                                                                     Qt::CaseInsensitive)) ||
                           !qgetenv("WAYLAND_DISPLAY").isEmpty();

    if (isWayland) {
        const QString slurpPath = QStandardPaths::findExecutable(QStringLiteral("slurp"));
        if (!slurpPath.isEmpty()) {
            startSlurpPicker(slurpPath);
            return;
        }
    }

    startOverlayPicker();
}

void LocationPicker::cancel() {
    if (slurpProcess_) {
        slurpProcess_->disconnect(this);
        if (slurpProcess_->state() != QProcess::NotRunning) {
            slurpProcess_->kill();
            slurpProcess_->waitForFinished(300);
        }
        slurpProcess_->deleteLater();
        slurpProcess_ = nullptr;
    }
    if (overlayWidget_) {
        overlayWidget_->hide();
        overlayWidget_->deleteLater();
        overlayWidget_ = nullptr;
    }
    active_ = false;
}

void LocationPicker::startSlurpPicker(const QString &slurpPath) {
    slurpProcess_ = new QProcess(this);
    connect(slurpProcess_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int exitCode, QProcess::ExitStatus exitStatus) {
                QProcess *proc = slurpProcess_;
                slurpProcess_ = nullptr;
                active_ = false;

                if (!proc) return;
                const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
                const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                proc->deleteLater();

                if (exitStatus == QProcess::NormalExit && exitCode == 0 && !out.isEmpty()) {
                    const QStringList parts = out.split(QLatin1Char(' '), Qt::SkipEmptyParts);
                    if (parts.size() >= 2) {
                        bool okX = false, okY = false;
                        const int x = parts[0].toInt(&okX);
                        const int y = parts[1].toInt(&okY);
                        if (okX && okY) {
                            emit locationPicked(x, y);
                            return;
                        }
                    }
                    emit failed(QStringLiteral("Unexpected slurp output: %1").arg(out));
                    return;
                }

                if (err.contains(QStringLiteral("selection cancelled"), Qt::CaseInsensitive) ||
                    exitCode == 1) {
                    emit cancelled();
                    return;
                }

                startOverlayPicker();
            });

    connect(slurpProcess_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (slurpProcess_) {
            slurpProcess_->deleteLater();
            slurpProcess_ = nullptr;
        }
        active_ = false;
        startOverlayPicker();
    });

    slurpProcess_->start(slurpPath, {QStringLiteral("-p"),
                                     QStringLiteral("-f"), QStringLiteral("%x %y"),
                                     QStringLiteral("-b"), QStringLiteral("#00000033"),
                                     QStringLiteral("-c"), QStringLiteral("#3b82f6ff")});
}

void LocationPicker::startOverlayPicker() {
    active_ = true;
    auto *overlay = new CrosshairOverlay(
        [this](int x, int y) {
            if (overlayWidget_) {
                overlayWidget_->deleteLater();
                overlayWidget_ = nullptr;
            }
            active_ = false;
            emit locationPicked(x, y);
        },
        [this]() {
            if (overlayWidget_) {
                overlayWidget_->deleteLater();
                overlayWidget_ = nullptr;
            }
            active_ = false;
            emit cancelled();
        });
    overlayWidget_ = overlay;
    overlay->show();
    overlay->raise();
    overlay->activateWindow();
}

}
