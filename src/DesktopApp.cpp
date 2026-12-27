#include "ui/ArchiveWindow.h"
#include "ui/ApplicationExit.h"
#include "AppBuild.h"
#include <QApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QFileInfo>
#include <QTimer>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QMenu>
#include <QPainter>
#include <QCursor>
#include <algorithm>
#include <QMessageBox>
#include <QProgressDialog>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <memory>

#ifdef Q_OS_MACOS
#include <QFileOpenEvent>
#include <unistd.h>
void SetFinderServices(std::function<void(const QStringList&)> handler);

class FinderOpenEvents final : public QObject {
public:
    QStringList paths;
    QTimer batch;
    FinderOpenEvents() { batch.setSingleShot(true); }
    bool eventFilter(QObject*, QEvent* event) override {
        if (event->type() != QEvent::FileOpen) return false;
        auto* open = static_cast<QFileOpenEvent*>(event);
        if (!open->url().isLocalFile()) return false;
        paths.append(open->url().toLocalFile());
        batch.start(80);
        return true;
    }
};
#endif

#ifdef Q_OS_WIN
static int RunExplorerCommand(QApplication& app, const QString& command, const QStringList& paths) {
    const bool compress = command == "--shell-7z" || command == "--shell-zip";
    if (paths.isEmpty() || (!compress && command != "--shell-here" && command != "--shell-extract")) return 2;
    ArchiveController controller;
    QProgressDialog progress(compress ? QStringLiteral("正在压缩…") : QStringLiteral("正在识别压缩包…"),
                             QStringLiteral("取消"), 0, 0);
    progress.setWindowTitle(QStringLiteral("NestZip"));
    progress.setWindowIcon(ArchiveIcon());
    progress.setMinimumWidth(360);
    progress.setMinimumDuration(400);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    QObject::connect(&progress, &QProgressDialog::canceled, &controller, &ArchiveController::cancel);
    QObject::connect(&controller, &ArchiveController::statusChanged, &progress, &QProgressDialog::setLabelText);
    QObject::connect(&controller, &ArchiveController::progressChanged, &progress, [&] {
        const auto [done, total] = controller.runningProgress();
        progress.setMaximum(total ? 1000 : 0);
        progress.setValue(total ? static_cast<int>(1000.0 * done / total) : 0);
    });
    auto finish = [&] {
        if (controller.busy()) return;
        progress.hide();
        if (!controller.batchSucceeded() && !progress.wasCanceled()) {
            QStringList errors;
            for (const auto& task : controller.tasks) {
                if (task.failed()) errors.append(task.name + QStringLiteral(" · ") + task.detail);
            }
            QMessageBox::warning(nullptr, QStringLiteral("NestZip"), errors.isEmpty() ? controller.status() : errors.join('\n'));
        }
        app.exit(controller.batchSucceeded() ? 0 : 1);
    };
    QObject::connect(&controller, &ArchiveController::busyChanged, &app, finish);
    QTimer::singleShot(0, &app, [&] {
        if (!compress) {
            controller.videoFirst = true;
            controller.subfolder = command == "--shell-extract";
            controller.extractPaths(paths);
            return;
        }
        controller.addPaths(paths, true);
        const auto format = command == "--shell-zip" ? QStringLiteral("zip") : QStringLiteral("7z");
        controller.compression.format = format.toStdWString();
        const QFileInfo first(paths.first());
        auto base = first.isDir() ? first.fileName() : first.completeBaseName();
        if (base.isEmpty()) base = QStringLiteral("Archive");
        controller.archiveName = base + '.' + format;
        for (int suffix = 2; first.dir().exists(controller.archiveName); ++suffix)
            controller.archiveName = base + QStringLiteral(" (%1).").arg(suffix) + format;
        if (!controller.start(ArchiveController::Operation::Compress)) finish();
    });
    return app.exec();
}
#endif

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("NestZip"));
    app.setApplicationVersion(QString::fromLatin1(appbuild::Version));
    app.setOrganizationName(QStringLiteral("7ZipContext"));
    app.setQuitOnLastWindowClosed(false);
    ApplyArchiveTheme(app);
#ifdef Q_OS_MACOS
    FinderOpenEvents finder;
    app.installEventFilter(&finder);
    const QString serverName = QStringLiteral("7ZipContext.Desktop.Qt.%1").arg(getuid());
#else
    const QString serverName = QStringLiteral("7ZipContext.Desktop.Qt.") + qEnvironmentVariable("USERNAME");
#endif
    const QStringList arguments = app.arguments().mid(1);
#ifdef Q_OS_WIN
    if (!arguments.isEmpty() && arguments.first().startsWith("--shell-"))
        return RunExplorerCommand(app, arguments.first(), arguments.mid(1));
#endif
    if (arguments.contains(QStringLiteral("--import-password-list"))) {
        QString input, reportPath;
        for (int i = 0; i < arguments.size(); ++i) {
            const auto option = arguments[i];
            if ((option != "--import-password-list" && option != "--report") || ++i >= arguments.size()) return 2;
            (option == "--report" ? reportPath : input) = arguments[i];
        }
        if (!QDir::isAbsolutePath(input) || !QDir::isAbsolutePath(reportPath)) return 2;
        QFile report(reportPath); if (!report.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return 2;
        ArchiveController controller; const bool imported = controller.importPasswordList(input);
        report.write(QJsonDocument(QJsonObject{{"success", imported}, {"status", controller.status()},
            {"enabledLists", controller.passwordLibrary().enabledCount()}, {"uniquePasswords", controller.passwordLibrary().enabledPasswords().size()}}).toJson());
        return imported ? 0 : 1;
    }
    if (arguments.contains(QStringLiteral("--extract-auto"))) {
        QString output, reportPath, passwordList; QStringList paths; bool keepLayout = false;
        for (int i = 0; i < arguments.size(); ++i) {
            const auto& argument = arguments[i];
            if (argument == "--extract-auto") continue;
            if (argument == "--keep-layout") { keepLayout = true; continue; }
            if (argument == "--output" || argument == "--report" || argument == "--password-list") {
                if (++i >= arguments.size()) return 2;
                if (argument == "--password-list") passwordList = arguments[i];
                else (argument == "--output" ? output : reportPath) = arguments[i];
            } else if (argument.startsWith("--")) return 2;
            else paths.append(argument);
        }
        if (paths.isEmpty() || !QDir::isAbsolutePath(output) || !QDir::isAbsolutePath(reportPath)) return 2;
        if (!passwordList.isEmpty() && !QDir::isAbsolutePath(passwordList)) return 2;
        QFile report(reportPath);
        if (!report.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return 2;
        ArchiveController controller;
        controller.autoNested = true; controller.autoPasswords = true; controller.extractDestination = output;
        controller.organizeMedia = !keepLayout;
        auto record = [&] {
            QJsonArray tasks, videos, images;
            for (const auto& task : controller.tasks) tasks.append(QJsonObject{{"name", task.name}, {"detail", task.detail}, {"output", task.output}, {"success", task.success},
                {"input", task.input}, {"rootInput", task.rootInput}, {"inputFiles", QJsonArray::fromStringList(task.inputFiles)},
                {"depth", static_cast<int>(task.depth)}, {"kind", task.mediaInput ? "media" : "archive"}});
            for (const auto& path : controller.videoFiles) videos.append(path);
            for (const auto& path : controller.imageFiles) images.append(path);
            const auto bytes = QJsonDocument(QJsonObject{{"busy", controller.busy()}, {"status", controller.status()},
                {"layer", static_cast<int>(controller.extractionDepth())}, {"job", static_cast<int>(controller.jobIndex())},
                {"jobs", static_cast<int>(controller.jobCount())}, {"completed", static_cast<qint64>(controller.completed())},
                {"total", static_cast<qint64>(controller.total())}, {"tasks", tasks}, {"videos", videos}, {"images", images},
                {"inputFiles", controller.discoveredInputFiles.size()}, {"archiveGroups", static_cast<int>(controller.archives.size())},
                {"inputs", QJsonArray::fromStringList(paths)}, {"intake", "automatic-extraction"},
                {"mediaGroups", controller.mediaInputs.size()}, {"ignoredInputFiles", QJsonArray::fromStringList(controller.ignoredInputFiles)},
                {"associatedInputFiles", QJsonArray::fromStringList(controller.associatedInputFiles)},
                {"organizedMedia", controller.organizeMedia}, {"cleanedOtherFiles", controller.cleanedOtherFiles},
                {"cleanedOtherBytes", static_cast<qint64>(controller.cleanedOtherBytes)},
                {"cleanedIntermediateFiles", controller.cleanedIntermediateFiles},
                {"cleanedIntermediateBytes", static_cast<qint64>(controller.cleanedIntermediateBytes)}}).toJson();
            report.seek(0); report.resize(0); report.write(bytes); report.flush();
        };
        QObject::connect(&controller, &ArchiveController::progressChanged, &app, record);
        QObject::connect(&controller, &ArchiveController::busyChanged, &app, [&] {
            record();
            if (!controller.busy()) {
                bool success = !controller.tasks.isEmpty();
                for (const auto& task : controller.tasks) success &= task.success;
                app.exit(success ? 0 : 1);
            }
        });
        if (!passwordList.isEmpty() && !controller.importPasswordList(passwordList)) { record(); return 1; }
        QTimer::singleShot(0, &app, [&] { controller.extractPaths(paths); });
        return app.exec();
    }
    if (arguments.contains(QStringLiteral("--smoke-test"))) {
        QStandardPaths::setTestModeEnabled(true);
        ArchiveController controller;
        ArchiveWindow popup(controller);
        for (const auto& page : {"extract", "compress", "tasks", "general", "about", "passwords"}) {
            popup.navigate(QString::fromLatin1(page));
            if (popup.grab().isNull()) return 1;
        }
        return 0;
    }
    QLocalSocket existing;
    existing.connectToServer(serverName);
    if (existing.waitForConnected(300)) {
        QJsonArray array;
        for (const auto& argument : arguments) array.append(argument);
        existing.write(QJsonDocument(array).toJson(QJsonDocument::Compact) + '\n');
        existing.waitForBytesWritten(3000);
        return 0;
    }
    const QString runtime = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/7ZipContext/7ZipContext";
    QDir().mkpath(runtime);
    QLockFile lock(runtime + "/desktop.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock(2000)) {
        QMessageBox::information(nullptr, QStringLiteral("NestZip"), QStringLiteral("程序正在启动或暂时无响应，请稍后再试。"));
        return 1;
    }
    QLocalServer::removeServer(serverName);
    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!server.listen(serverName)) return 1;

    app.setWindowIcon(ArchiveIcon());
    ArchiveController controller;
    ArchiveWindow popup(controller);
    QSystemTrayIcon tray(ArchiveIcon(true));
    tray.setToolTip(QStringLiteral("NestZip · 单击显示或收起"));
    QMenu menu;
    const auto showPopup = [&] { popup.showAtTray(tray.geometry()); };
    menu.addAction(QStringLiteral("打开 NestZip"), &popup, showPopup);
    menu.addAction(QStringLiteral("设置"), &popup, [&] { popup.navigate("general"); showPopup(); });
    menu.addSeparator();
    auto* quit = menu.addAction(QStringLiteral("退出"));
#ifndef Q_OS_MACOS
    // Cocoa would open an assigned menu on primary click, too.
    tray.setContextMenu(&menu);
#endif
    QObject::connect(quit, &QAction::triggered, &controller, &ArchiveController::requestQuit);
    ConnectApplicationExit(controller, app);
    auto& updates = controller.updates();
    QTimer idleUpdate;
    idleUpdate.setInterval(10000);
    QObject::connect(&updates, &UpdateManager::changed, &app, [&] {
        if (updates.silentInstallPending()) idleUpdate.start();
        else idleUpdate.stop();
    });
    QObject::connect(&idleUpdate, &QTimer::timeout, &app, [&] {
        if (!updates.silentInstallPending() || !controller.canRestartForUpdate() ||
            popup.isVisible() || menu.isVisible() ||
            QApplication::activeModalWidget() || QApplication::activePopupWidget() ||
            server.hasPendingConnections()) return;
#ifdef Q_OS_MACOS
        if (finder.batch.isActive()) return;
#endif
        controller.installUpdate();
    });
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &controller, [&] {
        // Explicit quit is also a safe opportunity to update, without reopening the tray.
        if (!controller.busy() && updates.silentInstallPending()) controller.installUpdate(false);
    });
    int lastStep = -1;
    const auto updateTray = [&] {
        const auto [done, total] = controller.runningProgress();
        const bool busy = controller.busy();
        const int percent = total ? qRound(100 * std::min(1.0, double(done) / total)) : 0;
        auto hint = QStringLiteral("NestZip · 单击显示或收起");
        if (busy) {
            hint = QStringLiteral("NestZip · ") + controller.status();
            if (total) hint += QStringLiteral(" · %1%").arg(percent);
        }
        if (tray.toolTip() != hint) tray.setToolTip(hint);
        // Repaint only when a visible pixel of the small progress bar changes.
        const int step = !busy ? -1 : controller.paused() ? 21 : percent / 5;
        if (step == lastStep) return;
        lastStep = step;
        if (!busy) { tray.setIcon(ArchiveIcon(true)); return; }
        QIcon icon;
        for (int size : {16, 20, 24, 32, 40, 48, 64}) {
            auto frame = ArchiveIcon(true).pixmap(QSize(size,size), 1.);
            QPainter p(&frame);
            const int h = std::max(2, size / 9);
            p.fillRect(0, size-h, size, h, QColor("#46556b"));
            p.fillRect(0, size-h, std::max(2, size * percent / 100), h,
                       controller.paused() ? QColor("#f5c785") : QColor("#68d6ff"));
            p.end();
            icon.addPixmap(frame);
        }
        tray.setIcon(icon);
    };
    QObject::connect(&controller, &ArchiveController::progressChanged, &tray, updateTray);
    QObject::connect(&controller, &ArchiveController::busyChanged, &tray, updateTray);
    QObject::connect(&tray, &QSystemTrayIcon::activated, &popup, [&](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger) popup.toggleAtTray(tray.geometry());
#ifdef Q_OS_MACOS
        if (reason == QSystemTrayIcon::Context) menu.popup(QCursor::pos());
#endif
    });
    auto dispatch = [&](const QStringList& args) {
        bool compression = false, trayOnly = false, trayPopup = false, directlyHere = false;
        QStringList paths;
        for (const auto& argument : args) {
            if (argument == "--compress") { compression = true; controller.compression.format = L"7z"; }
            else if (argument == "--zip") { compression = true; controller.compression.format = L"zip"; }
            else if (argument == "--extract") { controller.subfolder = true; }
            else if (argument == "--here") { directlyHere = true; controller.subfolder = false; controller.extractDestination.clear(); }
            else if (argument == "--tray") trayOnly = true;
            else if (argument == "--popup") trayPopup = true;
            else paths.append(argument);
        }
        controller.notifyOptions();
        if (!paths.isEmpty()) {
            if (directlyHere) {
                const QFileInfo first(paths.first());
                controller.extractDestination = first.isDir() ? first.absoluteFilePath() : first.absolutePath();
            }
            controller.queuePaths(paths, compression);
        }
        if (!paths.isEmpty() || compression || args.contains("--extract") || directlyHere)
            popup.navigate(compression ? QStringLiteral("compress") : QStringLiteral("extract"));
        if (trayPopup || !trayOnly || !paths.isEmpty() || !QSystemTrayIcon::isSystemTrayAvailable()) showPopup();
    };
    QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
        while (auto* socket = server.nextPendingConnection()) {
            auto buffer = std::make_shared<QByteArray>();
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            QObject::connect(socket, &QLocalSocket::readyRead, socket, [&, socket, buffer] {
                *buffer += socket->readAll();
                if (buffer->size() > 1024 * 1024) { socket->disconnectFromServer(); return; }
                if (!buffer->contains('\n')) return;
                const auto document = QJsonDocument::fromJson(buffer->left(buffer->indexOf('\n')));
                if (document.isArray()) {
                    QStringList args;
                    for (const auto& value : document.array()) if (value.isString()) args.append(value.toString());
                    dispatch(args);
                }
                socket->disconnectFromServer();
            });
        }
    });
#ifdef Q_OS_MACOS
    SetFinderServices(dispatch);
    QObject::connect(&finder.batch, &QTimer::timeout, &app, [&] {
        dispatch(std::exchange(finder.paths, {}));
    });
#endif
    tray.show();
    updates.start();
    QTimer::singleShot(0, &app, [&] { dispatch(arguments); });
    const int result = app.exec();
#ifdef Q_OS_MACOS
    SetFinderServices({});
#endif
    tray.hide();
    return result;
}
