#include "mainwindow.hpp"

#include <QApplication>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QStyleFactory>
#include <cstring>
#include <iostream>
#include <unistd.h>

namespace {

QString ipcServerName() {
    return QStringLiteral("op-autoclicker-ipc-%1").arg(static_cast<qulonglong>(::getuid()));
}

bool sendIpcCommand(const QString &serverName, const QString &cmd) {
    QLocalSocket socket;
    socket.connectToServer(serverName);
    if (!socket.waitForConnected(250)) {
        return false;
    }
    const QByteArray payload = (cmd + QStringLiteral("\n")).toUtf8();
    socket.write(payload);
    socket.flush();
    socket.waitForBytesWritten(250);
    socket.disconnectFromServer();
    return true;
}

bool isCliOnlyInvocation(int argc, char *argv[]) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--toggle") == 0 ||
            std::strcmp(argv[i], "--start") == 0 ||
            std::strcmp(argv[i], "--stop") == 0 ||
            std::strcmp(argv[i], "--help") == 0 ||
            std::strcmp(argv[i], "-h") == 0 ||
            std::strcmp(argv[i], "--version") == 0 ||
            std::strcmp(argv[i], "-v") == 0) {
            return true;
        }
    }
    return false;
}

void setupParser(QCommandLineParser &parser) {
    parser.setApplicationDescription(
        QStringLiteral("OP Auto Clicker for Linux (Wayland / Hyprland & X11)"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption(QCommandLineOption(
        QStringLiteral("toggle"),
        QStringLiteral("Toggle clicking on the running instance.")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("start"),
        QStringLiteral("Start clicking on the running instance.")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("stop"),
        QStringLiteral("Stop clicking on the running instance.")));
}

}

int main(int argc, char *argv[]) {
    const QString serverName = ipcServerName();

    if (isCliOnlyInvocation(argc, argv)) {
        QCoreApplication coreApp(argc, argv);
        coreApp.setApplicationName(QStringLiteral("OP Auto Clicker"));
        coreApp.setOrganizationName(QStringLiteral("OPAutoClicker"));
        coreApp.setApplicationVersion(QStringLiteral("1.0.0"));

        QCommandLineParser parser;
        setupParser(parser);
        parser.process(coreApp);

        const QString cmd = parser.isSet(QStringLiteral("toggle")) ? QStringLiteral("toggle")
                          : parser.isSet(QStringLiteral("start"))  ? QStringLiteral("start")
                          : parser.isSet(QStringLiteral("stop"))   ? QStringLiteral("stop")
                                                                   : QString();
        if (!cmd.isEmpty()) {
            if (sendIpcCommand(serverName, cmd)) {
                return 0;
            }
            std::cerr << "OP Auto Clicker is not currently running.\n";
            return 1;
        }
        return 0;
    }

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("OP Auto Clicker"));
    app.setOrganizationName(QStringLiteral("OPAutoClicker"));
    app.setApplicationVersion(QStringLiteral("1.0.0"));

    if (QStyleFactory::keys().contains(QStringLiteral("Fusion"))) {
        app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    }

    app.setStyleSheet(QStringLiteral(
        "QGroupBox {"
        "  font-weight: 600;"
        "  border: 1px solid palette(mid);"
        "  border-radius: 5px;"
        "  margin-top: 8px;"
        "}"
        "QGroupBox::title {"
        "  subcontrol-origin: margin;"
        "  subcontrol-position: top left;"
        "  left: 8px;"
        "  padding: 0 4px;"
        "}"));

    QCommandLineParser parser;
    setupParser(parser);
    parser.process(app);

    if (sendIpcCommand(serverName, QStringLiteral("raise"))) {
        return 0;
    }

    QLocalServer::removeServer(serverName);
    QLocalServer ipcServer;
    ipcServer.listen(serverName);

    autoclicker::MainWindow window;

    QObject::connect(&ipcServer, &QLocalServer::newConnection, &window, [&ipcServer, &window]() {
        while (QLocalSocket *client = ipcServer.nextPendingConnection()) {
            QObject::connect(client, &QLocalSocket::readyRead, &window, [client, &window]() {
                const QString cmd = QString::fromUtf8(client->readAll()).trimmed();
                if (!cmd.isEmpty()) {
                    window.handleIpcCommand(cmd);
                }
            });
            QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
        }
    });

    window.show();
    return app.exec();
}
