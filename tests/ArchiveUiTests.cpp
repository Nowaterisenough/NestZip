#include "ui/ArchiveWindow.h"
#include "ui/theme/animated_navigation.h"
#include "ui/theme/segmented_tabs.h"
#include "ui/theme/typography.h"
#include <QApplication>
#include <QAction>
#include <QClipboard>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QLineEdit>
#include <QLabel>
#include <QFontInfo>
#include <QTextLayout>
#include <QListWidget>
#include <QMimeData>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSettings>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest>

class ArchiveUiTests final : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QApplication::setOrganizationName(QStringLiteral("7ZipContextTests"));
        QApplication::setApplicationName(QStringLiteral("7ZipContextTests"));
        ApplyArchiveTheme(*qobject_cast<QApplication*>(QApplication::instance()));
        QCOMPARE(QApplication::font().families().first(), desktop::type::Families().first());
        QVERIFY(qAbs(QApplication::font().pointSizeF() - 10.725) < .02);
    }
    void renderedTextUsesMagpieFontRoles() {
        ArchiveController controller;
        ArchiveWindow window(controller); window.navigate("general"); window.show(); QTest::qWait(30);
        int descriptions = 0, titles = 0;
        for (auto* label : window.pageWidget(3)->findChildren<QLabel*>()) {
            if (label->property("settingDescription").toBool()) {
                ++descriptions;
                QVERIFY(qAbs(label->font().pointSizeF() - 9.4875) < .05);
                QCOMPARE(label->font().weight(), QFont::Normal);
                QCOMPARE(label->palette().color(QPalette::WindowText), QColor(desktop::theme::colors.muted));
            }
            if (label->property("cardTitle").toBool()) {
                ++titles;
                QVERIFY(qAbs(label->font().pointSizeF() - 10.725) < .05);
                QCOMPARE(label->font().weight(), QFont::DemiBold);
                QVERIFY(QFontInfo(label->font()).family().startsWith(desktop::type::Families().first()));
            }
        }
        QCOMPARE(titles, 3); QCOMPARE(descriptions, 0);
        for (auto* label : window.pageWidget(4)->findChildren<QLabel*>()) {
            if (!label->property("settingDescription").toBool()) continue;
            ++descriptions;
            QVERIFY(qAbs(label->font().pointSizeF() - 9.4875) < .05);
            QCOMPARE(label->font().weight(), QFont::Normal);
            QCOMPARE(label->palette().color(QPalette::WindowText), QColor(desktop::theme::colors.muted));
        }
        QVERIFY(descriptions > 0);
        QTextLayout text(QStringLiteral("7-Zip 设置"), desktop::type::Body());
        text.beginLayout(); text.createLine(); text.endLayout();
        bool latin = false, chinese = false;
        for (const auto& run : text.glyphRuns()) {
            latin |= run.rawFont().familyName().startsWith(desktop::type::Families().first());
            chinese |= run.rawFont().familyName().startsWith(desktop::type::Families().last());
        }
        QVERIFY(latin);
        if (QFontDatabase::families().contains(desktop::type::Families().last())) QVERIFY(chinese);
    }
    void navigationKeepsPagesAndEditsAlive() {
        ArchiveController controller;
        ArchiveWindow window(controller);
        window.show(); QTest::qWait(30);
        auto* input = window.findChild<QLineEdit*>("archiveName"); QVERIFY(input);
        const auto count = window.findChildren<QWidget*>().size();
        QList<QWidget*> pages;
        for (int index = 0; index < 6; ++index) pages.append(window.pageWidget(index));
        auto* compress = window.findChild<QPushButton*>("nav_compress"); QVERIFY(compress);
        QTest::mouseClick(compress, Qt::LeftButton);
        QCOMPARE(window.currentPage(), QStringLiteral("compress"));
        input->setFocus(); input->selectAll(); QTest::keyClicks(input, "MyArchive");
        for (int repetition = 0; repetition < 12; ++repetition) {
            for (const auto& page : {"extract", "tasks", "settings", "passwords", "about", "compress"}) {
                auto* button = window.findChild<QAbstractButton*>(QStringLiteral("nav_") + page); QVERIFY(button);
                QTest::mouseClick(button, Qt::LeftButton);
                if (QString::fromLatin1(page) == "settings") window.findChild<QPushButton*>("allSettings")->click();
                QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                QCoreApplication::processEvents();
                for (int index = 0; index < 6; ++index) QCOMPARE(window.pageWidget(index), pages[index]);
                QCOMPARE(window.findChild<QLineEdit*>("archiveName"), input);
            }
        }
        QCOMPARE(input->text(), QStringLiteral("MyArchive"));
        QCOMPARE(window.findChildren<QWidget*>().size(), count);
        QTest::qWait(320);
        auto* strip = static_cast<desktop::NavigationStrip*>(window.findChild<QFrame*>("centeredNavigation"));
        QVERIFY(strip); QVERIFY(!strip->SelectionAnimating());
        QVERIFY(!strip->IndicatorRect().isEmpty());
    }
    void trayHeaderAndTheme() {
        ArchiveController controller;
        controller.darkTheme = true;
        ArchiveWindow window(controller);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QVERIFY(window.windowFlags().testFlag(Qt::FramelessWindowHint));
        QCOMPARE(window.windowType(), Qt::Tool);
        QVERIFY(!window.findChild<QAbstractButton*>("expandWindow"));
        QVERIFY(!window.findChild<QAbstractButton*>("openQuickPanel"));
        auto* strip = static_cast<desktop::NavigationStrip*>(window.findChild<QFrame*>("centeredNavigation"));
        QVERIFY(strip);
        const auto buttons = strip->findChildren<QPushButton*>();
        QCOMPARE(buttons.size(), 3);
        for (const auto* button : buttons) QVERIFY(!button->icon().isNull());
        auto* settings = window.findChild<QToolButton*>("nav_settings");
        settings->click();
        QCOMPARE(window.currentPage(), QStringLiteral("extract"));
        QVERIFY(window.findChild<QWidget*>("quickSettings")->isVisible());
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
        QVERIFY(window.isVisible());
        QVERIFY(!window.findChild<QWidget*>("quickSettings") || !window.findChild<QWidget*>("quickSettings")->isVisible());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        settings->click();
        window.findChild<QPushButton*>("allSettings")->click();
        QCOMPARE(window.currentPage(), QStringLiteral("general"));
        QVERIFY(strip->IndicatorRect().isEmpty());
        QVERIFY(window.findChild<QLineEdit*>("searchSettings")->isVisible());
        settings->click();
        QCOMPARE(window.currentPage(), QStringLiteral("extract"));
        auto* appearance = window.findChild<QToolButton*>("appearance");
        appearance->click();
        QVERIFY(!controller.darkTheme);
        auto image = window.grab().toImage();
        QCOMPARE(image.pixelColor(qRound(5 * image.devicePixelRatio()), qRound(300 * image.devicePixelRatio())), QColor("#f5f7fa"));
        appearance->click();
        QVERIFY(controller.darkTheme);
        image = window.grab().toImage();
        QCOMPARE(image.pixelColor(qRound(5 * image.devicePixelRatio()), qRound(300 * image.devicePixelRatio())), QColor("#1a1d22"));
    }
    void queueActionsFollowAvailableInputsAndSelection() {
        QTemporaryDir temporary;
        ArchiveController controller(nullptr, temporary.filePath("library.dat"));
        ArchiveWindow window(controller); window.show();
        for (const auto* name : {"removeArchive", "correctName", "removeSource"})
            QVERIFY2(!window.findChild<QAction*>(name)->isEnabled(), name);
        for (const auto* name : {"clearArchives", "testArchives", "startExtraction", "clearSources", "startCompression", "openOutput"})
            QVERIFY2(!window.findChild<QPushButton*>(name)->isEnabled(), name);
        QVERIFY(!window.findChild<QLabel*>("operationStatus")->isVisible());
        QVERIFY(window.findChild<QPushButton*>("addArchive")->isEnabled());

        ArchivePlan archive; archive.input = L"example.bin"; archive.format = L"zip"; archive.needsRename = true;
        controller.archives.push_back(archive); controller.sources.append(temporary.filePath("example.txt"));
        emit controller.queueChanged();
        for (const auto* name : {"removeArchive", "correctName", "removeSource"})
            QVERIFY2(window.findChild<QAction*>(name)->isEnabled(), name);
        for (const auto* name : {"clearArchives", "testArchives", "startExtraction", "clearSources", "startCompression"})
            QVERIFY2(window.findChild<QPushButton*>(name)->isEnabled(), name);
        window.findChild<QListWidget*>("archiveList")->setCurrentRow(-1);
        QVERIFY(!window.findChild<QAction*>("removeArchive")->isEnabled());
        QVERIFY(!window.findChild<QAction*>("correctName")->isEnabled());
        QVERIFY(window.findChild<QPushButton*>("startExtraction")->isEnabled());
        controller.archives[0].needsRename = false; emit controller.queueChanged();
        QVERIFY(!window.findChild<QAction*>("correctName")->isEnabled());
        controller.clear(false); controller.clear(true);
        QVERIFY(!window.findChild<QPushButton*>("startExtraction")->isEnabled());
        QVERIFY(!window.findChild<QPushButton*>("startCompression")->isEnabled());
        controller.mediaInputs.append({temporary.path(), QStringLiteral("媒体"), {temporary.filePath("example.jpg")}});
        emit controller.queueChanged();
        QVERIFY(window.findChild<QPushButton*>("testArchives")->isEnabled());
        QVERIFY(window.findChild<QPushButton*>("startExtraction")->isEnabled());
        QVERIFY(!window.findChild<QAction*>("correctName")->isEnabled());

        controller.tasks.append({QStringLiteral("已完成"), {}, temporary.path(), true}); emit controller.tasksChanged();
        QVERIFY(window.findChild<QPushButton*>("openOutput")->isEnabled());
        controller.tasks.append({QStringLiteral("检测结果"), {}, {}, true}); emit controller.tasksChanged();
        window.findChild<QListWidget*>("taskList")->setCurrentRow(1);
        QVERIFY(!window.findChild<QPushButton*>("openOutput")->isEnabled());
    }
    void compactTasksShowMultipleResultsAndFilterByOutcome() {
        QTemporaryDir temp;
        ArchiveController controller(nullptr, temp.filePath("library.dat"));
        controller.hideOnBlur = false;
        ArchiveWindow popup(controller);
        popup.resize(440, 620);
        popup.navigate("tasks");
        popup.show();
        for (int i = 0; i < 14; ++i) {
            const bool success = i % 3 != 0;
            ArchiveTask task{QString("item-%1.zip").arg(i), success ? QStringLiteral("完成") : QStringLiteral("缺少分卷"),
                success ? temp.path() : QString{}, success};
            task.action = QStringLiteral("解压");
            if (i == 1) task.stage = ArchiveTask::Stage::Extracted;
            controller.tasks.append(task);
        }
        emit controller.tasksChanged();
        auto* list = popup.findChild<QListWidget*>("taskList");
        auto* filter = popup.findChild<QTabBar*>("taskFilter");
        auto* open = popup.findChild<QPushButton*>("openOutput");
        QCoreApplication::processEvents();
        int visible = 0;
        for (int i = 0; i < list->count(); ++i) {
            if (list->viewport()->rect().contains(list->visualItemRect(list->item(i)))) ++visible;
        }
        QVERIFY(visible >= 12);
        QCOMPARE(filter->tabText(1), QStringLiteral("成功 9"));
        QCOMPARE(filter->tabText(2), QStringLiteral("失败 5"));
        QCOMPARE(list->visualItemRect(list->item(0)).height(), list->visualItemRect(list->item(1)).height());
        QVERIFY(list->item(0)->toolTip().contains(QStringLiteral("缺少分卷")));
        QVERIFY(open->isEnabled());
        filter->setCurrentIndex(2);
        QVERIFY(!open->isEnabled());
        for (int i = 0; i < list->count(); ++i) {
            QCOMPARE(list->item(i)->isHidden(), controller.tasks[i].success);
            if (!list->item(i)->isHidden()) {
                const auto description = list->item(i)->data(Qt::AccessibleDescriptionRole).toString();
                QVERIFY(description.contains(QStringLiteral("解压失败")));
                QVERIFY(description.contains(QStringLiteral("缺少分卷")));
            }
        }
        filter->setCurrentIndex(1);
        QVERIFY(open->isEnabled());
        QVERIFY(controller.tasks[list->currentRow()].success);
        QVERIFY(!list->item(1)->isHidden());
        controller.tasks[1].stage = ArchiveTask::Stage::Finished;
        controller.tasks[1].success = false;
        controller.tasks[1].failureReason = QStringLiteral("整理失败");
        emit controller.tasksChanged();
        QCOMPARE(filter->tabText(1), QStringLiteral("成功 8"));
        QCOMPARE(filter->tabText(2), QStringLiteral("失败 6"));
        QVERIFY(list->item(1)->isHidden());
        filter->setCurrentIndex(2);
        QVERIFY(!list->item(1)->isHidden());
        QVERIFY(list->item(1)->toolTip().contains(QStringLiteral("整理失败")));
    }
    void compactChoicesFitTheirLabelsAndViewport() {
        QTemporaryDir temporary;
        ArchiveController controller(nullptr, temporary.filePath("library.dat"));
        controller.hideOnBlur = false;
        ArchiveWindow popup(controller); popup.resize(440, 700); popup.show();
        for (const auto& page : {"extract", "compress", "general", "passwords", "about"}) {
            popup.navigate(page); QCoreApplication::processEvents();
            for (auto* tabs : popup.findChildren<QTabBar*>()) {
                if (!tabs->isVisible()) continue;
                QCOMPARE(tabs->width(), tabs->tabRect(tabs->count() - 1).right() + 1);
            }
            for (auto* scroll : popup.findChildren<QScrollArea*>()) {
                if (!scroll->isVisible()) continue;
                QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
                for (auto* control : scroll->widget()->findChildren<QWidget*>()) {
                    if (!control->isVisible() || !(qobject_cast<QAbstractButton*>(control) || qobject_cast<QLineEdit*>(control) || qobject_cast<QTabBar*>(control))) continue;
                    const auto origin = control->mapTo(scroll->viewport(), QPoint());
                    QVERIFY2(origin.x() >= 0 && origin.x() + control->width() <= scroll->viewport()->width(), qPrintable(control->objectName()));
                }
            }
        }
        popup.navigate("general");
        auto* choice = popup.findChild<QCheckBox*>("hideOnBlur");
        choice->setFocus(Qt::TabFocusReason);
        QTest::keyClick(choice, Qt::Key_Space);
        QVERIFY(choice->isChecked() && controller.hideOnBlur);
        choice->setChecked(false);
    }
    void localFileDragHighlightsOnlyTheTargetQueue() {
        QTemporaryDir temporary;
        ArchiveController controller(nullptr, temporary.filePath("library.dat"));
        ArchiveWindow window(controller); window.show();
        QMimeData local; local.setUrls({QUrl::fromLocalFile(temporary.filePath("example.zip"))});
        for (const auto& page : {"extract", "compress"}) {
            window.navigate(page);
            QDragEnterEvent enter(QPoint(30, 30), Qt::CopyAction, &local, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(&window, &enter); QVERIFY(enter.isAccepted());
            auto* target = window.findChild<QFrame*>(QString(page) == "compress" ? "sourceDropZone" : "archiveDropZone");
            QVERIFY(target->property("dropActive").toBool());
            QDragLeaveEvent leave; QApplication::sendEvent(&window, &leave);
            QVERIFY(!target->property("dropActive").toBool());
        }
        QMimeData remote; remote.setUrls({QUrl("https://example.com/archive.zip")});
        QDragEnterEvent enter(QPoint(30, 30), Qt::CopyAction, &remote, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&window, &enter); QVERIFY(!enter.isAccepted());
    }
    void searchHidesEmptyCardsAndRestoresThem() {
        QTemporaryDir temporary;
        ArchiveController controller(nullptr, temporary.filePath("library.dat"));
        ArchiveWindow window(controller); window.show(); window.navigate("general");
        auto* search = window.findChild<QLineEdit*>("searchSettings");
        search->setText("no-such-setting");
        for (auto* card : window.pageWidget(3)->findChildren<QFrame*>())
            if (card->property("settingsCard").toBool()) QVERIFY(!card->isVisible());
        QVERIFY(window.pageWidget(3)->findChild<QLabel*>("settingsNoResults")->isVisible());
        search->clear();
        for (auto* card : window.pageWidget(3)->findChildren<QFrame*>())
            if (card->property("settingsCard").toBool()) QVERIFY(card->isVisible());
        window.navigate("passwords"); search->setText("no-such-password");
        QVERIFY(window.findChild<QWidget*>("passwordsNoResults")->isVisible());
        QVERIFY(!window.findChild<QPushButton*>("removePasswords")->isEnabled());
        search->clear(); QVERIFY(!window.findChild<QWidget*>("passwordsNoResults")->isVisible());
    }
    void trayOptionsSurviveReopening() {
        ArchiveController controller;
        controller.organizeMedia = true;
        controller.hideOnBlur = false;
        ArchiveWindow popup(controller);
        const QRect tray(100,100,24,24);
        popup.showAtTray(tray);
        auto* destination = popup.findChild<QLineEdit*>("extractDestination");
        QVERIFY(destination->text().isEmpty());
        QCOMPARE(destination->placeholderText(), QStringLiteral("源文件所在目录"));
        auto* media = popup.findChild<QCheckBox*>("organizeMedia");
        auto* recursive = popup.findChild<QCheckBox*>("autoNested");
        QVERIFY(media && recursive);
        QVERIFY(!recursive->isEnabled());
        QVERIFY(popup.findChild<QLabel*>("mediaWarning")->isVisible());
        media->click();
        QVERIFY(!controller.organizeMedia);
        QVERIFY(recursive->isEnabled());
        const bool original = recursive->isChecked();
        recursive->click();
        QCOMPARE(controller.autoNested, !original);
        recursive->click();
        media->click();
        QVERIFY(!popup.findChild<QTabBar*>("extractMode")->isEnabled());
        popup.navigate("compress");
        auto* password = popup.findChild<QLineEdit*>("compressPassword");
        QTest::keyClicks(password, "session-secret");
        QCOMPARE(controller.compressPassword, QStringLiteral("session-secret"));
        auto* format = static_cast<desktop::SegmentedTabBar*>(popup.findChild<QTabBar*>("archiveFormat"));
        format->setCurrentIndex(1);
        QCOMPARE(controller.compression.format, std::wstring(L"zip"));
        popup.hide();
        popup.showAtTray(tray);
        popup.showAtTray(tray);
        QVERIFY(popup.isVisible());
        QCOMPARE(popup.currentPage(), QStringLiteral("compress"));
        QCOMPARE(password->text(), controller.compressPassword);
        QCOMPARE(password->echoMode(), QLineEdit::Password);
        QTRY_VERIFY(format->IndicatorRect().center().x() > format->tabRect(0).right());
        auto* volume = popup.findChild<QComboBox*>("volumeSize");
        volume->setCurrentText("1G");
        volume->lineEdit()->clear();
        QTest::keyClicks(volume->lineEdit(), "250M");
        QCOMPARE(controller.volumeSize, QStringLiteral("250M"));
        volume->showPopup();
        QEvent deactivate(QEvent::WindowDeactivate);
        QApplication::sendEvent(&popup, &deactivate);
        QTest::qWait(20);
        QVERIFY(popup.isVisible());
        volume->hidePopup();
        popup.hide(); controller.notifyOptions(); QVERIFY(!popup.isVisible());
    }
    void trayStaysOpenAfterLeavingAndLosingFocusWithLegacyPreferences() {
        QSettings preferences(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/7ZipContext/desktop.ini", QSettings::IniFormat);
        const auto oldLegacy = preferences.value("Window/HideOnBlur"), oldCurrent = preferences.value("Window/TrayAutoHide");
        const auto restore = qScopeGuard([&] {
            for (const auto& entry : {qMakePair(QString("Window/HideOnBlur"), oldLegacy), qMakePair(QString("Window/TrayAutoHide"), oldCurrent)}) {
                if (entry.second.isValid()) preferences.setValue(entry.first, entry.second); else preferences.remove(entry.first);
            }
            preferences.sync();
        });
        preferences.setValue("Window/HideOnBlur", true); preferences.remove("Window/TrayAutoHide"); preferences.sync();
        ArchiveController controller;
        QVERIFY(!controller.hideOnBlur);
        ArchiveWindow popup(controller);
        QVERIFY(popup.windowFlags().testFlag(Qt::WindowStaysOnTopHint));
        QVERIFY(!popup.findChild<QCheckBox*>("hideOnBlur")->isChecked());
        const QRect tray(100, 100, 24, 24);
        popup.toggleAtTray(tray); QTest::qWait(20); QVERIFY(popup.isVisible());
        QEvent leave(QEvent::Leave), deactivate(QEvent::WindowDeactivate);
        QApplication::sendEvent(&popup, &leave); QApplication::sendEvent(&popup, &deactivate);
        QTest::qWait(20); QVERIFY(popup.isVisible());
        popup.toggleAtTray(tray); QVERIFY(!popup.isVisible());
        popup.toggleAtTray(tray); QTest::qWait(20); QVERIFY(popup.isVisible());
        QTest::keyClick(&popup, Qt::Key_Escape); QTRY_VERIFY(!popup.isVisible());
        QSignalSpy quit(&controller, &ArchiveController::quitReady);
        popup.toggleAtTray(tray); QTest::qWait(20); QVERIFY(popup.isVisible());
        auto* close = popup.findChild<QAbstractButton*>("closePopup"); QVERIFY(close);
        QTest::mouseClick(close, Qt::LeftButton); QTRY_VERIFY(!popup.isVisible()); QCOMPARE(quit.count(), 0);
        popup.toggleAtTray(tray); QTest::qWait(20); QVERIFY(popup.isVisible()); popup.hide();
        controller.hideOnBlur = true; controller.savePreferences();
        QVERIFY(ArchiveController().hideOnBlur);
        QVERIFY(!preferences.contains("Window/HideOnBlur"));
        controller.hideOnBlur = false; controller.savePreferences();
        QVERIFY(!ArchiveController().hideOnBlur);
    }
    void pausedJobCanCancelAndReleaseControls() {
        QTemporaryDir temp; QVERIFY(temp.isValid());
        QFile file(temp.filePath("payload.bin")); QVERIFY(file.open(QIODevice::WriteOnly));
        QByteArray data(2 * 1024 * 1024, '\0');
        for (int i = 0; i < data.size(); ++i) data[i] = static_cast<char>((i * 7919) % 251);
        file.write(data); file.close();
        ArchiveController controller;
        ArchiveWindow popup(controller);
        controller.addPaths({file.fileName()}, true);
        controller.archiveName = "cancelled"; controller.compressDestination = temp.path();
        QVERIFY(controller.start(ArchiveController::Operation::Compress));
        controller.togglePause(); QVERIFY(controller.paused());
        QVERIFY(!popup.findChild<QPushButton*>("startCompression")->isEnabled());
        popup.navigate("tasks");
        popup.show();
        auto* rows = popup.findChild<QListWidget*>("taskList");
        QCOMPARE(rows->count(), 1);
        QVERIFY(rows->item(0)->toolTip().contains(QStringLiteral("已暂停")));
        popup.findChild<QPushButton*>("cancelTask")->click();
        QVERIFY(popup.findChild<QWidget*>("cancelConfirmation")->isVisible());
        QVERIFY(controller.paused());
        popup.findChild<QPushButton*>("keepTask")->click();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(controller.paused());
        popup.findChild<QPushButton*>("cancelTask")->click();
        popup.findChild<QPushButton*>("confirmCancel")->click();
        QVERIFY(!controller.paused());
        popup.hide();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 20000);
        QVERIFY(!QFileInfo::exists(temp.filePath("cancelled.7z")));
        QVERIFY(popup.findChild<QPushButton*>("startCompression")->isEnabled());
        QVERIFY(!popup.isVisible());
    }
    void passwordManagerImportsEditsAndSynchronizes() {
        QTemporaryDir temporary; QVERIFY(temporary.isValid());
        QFile imported(temporary.filePath("imported-list.txt")); QVERIFY(imported.open(QIODevice::WriteOnly));
        imported.write("first-private-password\n second-private-password \nfirst-private-password\n"); imported.close();
        ArchiveController controller(nullptr, temporary.filePath("library.dat"));
        controller.autoPasswords = true;
        ArchiveWindow popup(controller); popup.show(); QTest::qWait(30);
        QTest::mouseClick(popup.findChild<QPushButton*>("openPasswordLists"), Qt::LeftButton);
        QCOMPARE(popup.currentPage(), QStringLiteral("extract"));
        popup.findChild<QPushButton*>("pickerManage")->click();
        QCOMPARE(popup.currentPage(), QStringLiteral("passwords"));
        auto* list = popup.findChild<QListWidget*>("passwordLists");
        QVERIFY(list); QCOMPARE(list->count(), 0);
        QVERIFY(controller.importPasswords(imported.fileName()));
        QCOMPARE(list->count(), 2);
        QVERIFY(!popup.findChild<QComboBox*>("passwordListSource"));
        QVERIFY(!popup.findChild<QLineEdit*>("passwordListName"));
        QVERIFY(!popup.findChild<QLabel*>("passwordSummary")->text().contains(QStringLiteral("密码单")));
        QVERIFY(!list->item(0)->toolTip().contains(QStringLiteral("来源")));
        QVERIFY(list->item(0)->flags() & Qt::ItemIsEditable);
        const auto find = [&](const QString& value) { const auto matches = list->findItems(value, Qt::MatchExactly); return matches.isEmpty() ? nullptr : matches.first(); };
        find("first-private-password")->setCheckState(Qt::Unchecked);
        QTRY_VERIFY(!controller.passwordLibrary().enabledPasswords().contains("first-private-password"));
        QVERIFY(controller.passwordLibrary().enabledPasswords().contains(" second-private-password "));
        find("first-private-password")->setCheckState(Qt::Checked);
        QTRY_COMPARE(controller.passwordLibrary().enabledPasswords().size(), 2);
        auto* automatic = popup.findChild<QTabBar*>("autoPasswords");
        automatic->setCurrentIndex(0); QVERIFY(!controller.autoPasswords);
        QCOMPARE(popup.findChild<QTabBar*>("autoPasswords")->currentIndex(), 0);
        automatic->setCurrentIndex(1); QVERIFY(controller.autoPasswords);

        list->setCurrentItem(find("first-private-password"));
        QTest::mouseClick(popup.findChild<QPushButton*>("editPasswords"), Qt::LeftButton);
        QTRY_VERIFY(list->findChild<QLineEdit*>());
        auto* editor = list->findChild<QLineEdit*>(); editor->selectAll();
        QTest::keyClicks(editor, " changed-private-password "); QTest::keyClick(editor, Qt::Key_Return);
        QTRY_VERIFY(controller.passwordLibrary().enabledPasswords().contains(" changed-private-password "));
        QVERIFY(!controller.passwordLibrary().enabledPasswords().contains("first-private-password"));
        QCOMPARE(list->findItems(" changed-private-password ", Qt::MatchExactly).size(), 1);
        QVERIFY(!QApplication::activeModalWidget());
        auto* input = popup.findChild<QLineEdit*>("passwordInput"); input->setText("backup-private-password");
        QTest::keyClick(input, Qt::Key_Return); QCOMPARE(list->count(), 3); QVERIFY(input->text().isEmpty());
        find("backup-private-password")->setText("");
        QTRY_VERIFY(find("backup-private-password")); QCOMPARE(list->count(), 3);
        auto* search = popup.findChild<QLineEdit*>("searchSettings"); search->setText("backup");
        QVERIFY(find(" changed-private-password ")->isHidden()); QVERIFY(!find("backup-private-password")->isHidden());
        QTest::mouseClick(popup.findChild<QPushButton*>("removePasswords"), Qt::LeftButton);
        QCOMPARE(list->count(), 2); QVERIFY(!find("backup-private-password"));
        search->clear(); list->setFocus(); list->selectAll(); QTest::keyClick(list, Qt::Key_Delete);
        QCOMPARE(list->count(), 0);
        QVERIFY(QFileInfo::exists(imported.fileName()));
        QString error; PasswordLibrary restored(temporary.filePath("library.dat")); QVERIFY(restored.load(error));
        QVERIFY(restored.uniquePasswords().isEmpty());
    }
    void flatPasswordActionsCoverAllLegacyCopies() {
        QTemporaryDir temp; ArchiveController controller(nullptr, temp.filePath("library.dat"));
        const QHash<QString, QString> firstNotes{{"shared-code", "first-source-note"}}, secondNotes{{"shared-code", "second-source-note"}};
        QVERIFY(controller.addPasswordList("source A", "shared-code\nonly-a", &firstNotes));
        QVERIFY(controller.addPasswordList("source B", "shared-code\nonly-b", &secondNotes));
        QVERIFY(controller.setPasswordListEnabled(controller.passwordLibrary().lists().last().id, false));
        ArchiveWindow popup(controller); popup.show(); popup.navigate("passwords"); QTest::qWait(30);
        auto* list = popup.findChild<QListWidget*>("passwordLists");
        QCOMPARE(list->count(), 3);
        QCOMPARE(list->findItems("shared-code", Qt::MatchExactly).size(), 1);
        auto* item = list->findItems("shared-code", Qt::MatchExactly).first();
        QVERIFY(!item->toolTip().contains("source"));
        item->setText("renamed-code");
        QTRY_COMPARE(list->findItems("renamed-code", Qt::MatchExactly).size(), 1);
        QTRY_VERIFY(!controller.passwordLibrary().enabledPasswords().contains("shared-code"));
        for (const auto& source : controller.passwordLibrary().lists()) QVERIFY(!source.entries.contains("shared-code"));
        list->findItems("renamed-code", Qt::MatchExactly).first()->setCheckState(Qt::Unchecked);
        QTRY_VERIFY(!controller.passwordLibrary().enabledPasswords().contains("renamed-code"));
        QCOMPARE(controller.passwordLibrary().enabledPasswords(), QStringList({"only-a"}));
        list->setCurrentItem(list->findItems("renamed-code", Qt::MatchExactly).first());
        QTest::mouseClick(popup.findChild<QPushButton*>("removePasswords"), Qt::LeftButton);
        QCOMPARE(list->count(), 2);
        for (const auto& source : controller.passwordLibrary().lists()) QVERIFY(!source.entries.contains("renamed-code"));
        QCOMPARE(controller.passwordLibrary().enabledPasswords(), QStringList({"only-a"}));
    }
    void pastePasswordsAndSaveTemporaryPasswordExplicitly() {
        if (QGuiApplication::platformName() != "offscreen") QSKIP("Requires an isolated clipboard");
        QTemporaryDir temp;
        ArchiveController controller(nullptr, temp.filePath("library.dat"));
        controller.hideOnBlur = false;
        ArchiveWindow popup(controller);
        popup.resize(440, 620);
        popup.show();
        popup.findChild<QPushButton*>("openPasswordLists")->click();
        popup.findChild<QPushButton*>("pickerManage")->click();
        auto* input = popup.findChild<QLineEdit*>("passwordInput");
        auto* queue = popup.findChild<QFrame*>("archiveDropZone");
        QCoreApplication::processEvents();
        const auto bounds = queue->geometry();
        QApplication::clipboard()->setText("one\r\n  Two  \none\n");
        QTest::keyClick(input, Qt::Key_Return);
        QVERIFY(controller.passwordLibrary().enabledPasswords().isEmpty());
        popup.findChild<QPushButton*>("addPasswords")->click();
        popup.findChild<QPushButton*>("usePassword")->click();
        popup.findChild<QPushButton*>("openPasswordLists")->click();
        popup.findChild<QPushButton*>("pickPassword")->click();
        QCOMPARE(controller.extractPassword,QStringLiteral("one"));
        QCOMPARE(popup.currentPage(), QStringLiteral("extract"));
        QVERIFY(!controller.extractPassword.isEmpty());
        QCoreApplication::processEvents();
        QCOMPARE(controller.passwordLibrary().enabledPasswords(), QStringList({"one", "  Two  "}));
        QCOMPARE(queue->geometry(), bounds);
        auto* once = popup.findChild<QLineEdit*>("extractPassword");
        once->selectAll();
        QTest::keyClicks(once, "just-this-time");
        QCOMPARE(controller.extractPassword, QStringLiteral("just-this-time"));
        QCOMPARE(controller.passwordLibrary().enabledPasswords().size(), 2);
        for (auto* action : once->actions()) if (action->isCheckable()) action->trigger();
        QCOMPARE(once->echoMode(), QLineEdit::Normal);
        popup.hide();
        QCOMPARE(once->echoMode(), QLineEdit::Password);
        popup.show();
        auto* save = popup.findChild<QPushButton*>("saveCurrentPassword");
        save->click();
        QVERIFY(controller.passwordLibrary().enabledPasswords().contains("just-this-time"));
        QCOMPARE(controller.extractPassword, QStringLiteral("just-this-time"));
        QVERIFY(!save->isEnabled());
    }
    void queueExpansionAndUndoKeepStartInReach() {
        QTemporaryDir temp;
        ArchiveController controller(nullptr, temp.filePath("library.dat"));
        ArchiveWindow popup(controller);
        popup.resize(400, 580);
        popup.show();
        for (int i = 0; i < 20; ++i) {
            ArchivePlan plan;
            plan.input = QString("volume-%1.zip").arg(i).toStdWString();
            controller.archives.push_back(plan);
            controller.sources.append(temp.filePath(QString("item-%1.txt").arg(i)));
        }
        emit controller.queueChanged();
        for (int i = 0; i < 2; ++i) {
            popup.navigate(i ? "compress" : "extract");
            auto* scroll = qobject_cast<QScrollArea*>(popup.pageWidget(i));
            auto* start = popup.findChild<QPushButton*>(i ? "startCompression" : "startExtraction");
            auto* list = popup.findChild<QListWidget*>(i ? "sourceList" : "archiveList");
            auto* expand = popup.findChild<QPushButton*>(i ? "sourceSummary" : "archiveSummary");
            QVERIFY(start->isEnabled());
            QVERIFY(!list->isVisible());
            const auto top = start->mapTo(&popup, QPoint());
            expand->click();
            QTRY_VERIFY(list->isVisible() && scroll->verticalScrollBar()->maximum() > 0);
            scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
            QCOMPARE(start->mapTo(&popup, QPoint()), top);
            QVERIFY(popup.rect().contains(QRect(top, start->size())));
            QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
        }
        auto* files = popup.findChild<QListWidget*>("sourceList");
        auto* scroll = qobject_cast<QScrollArea*>(popup.pageWidget(1));
        scroll->verticalScrollBar()->setValue(0);
        QTRY_VERIFY(files->viewport()->height() >= 164);
        const auto second = files->visualItemRect(files->item(1));
        QTest::mouseClick(files->viewport(), Qt::LeftButton, Qt::NoModifier,
                          QPoint(second.right()-14, second.center().y()));
        QTRY_COMPARE(controller.sources.size(), 19);
        QVERIFY(controller.sources[1].endsWith("item-2.txt"));
        popup.findChild<QPushButton*>("undoSources")->click();
        QCOMPARE(controller.sources.size(), 20);
        popup.findChild<QPushButton*>("clearSources")->click();
        QVERIFY(controller.sources.isEmpty());
        popup.findChild<QPushButton*>("undoSources")->click();
        QCOMPARE(controller.sources.size(), 20);
    }
    void cancellingScanFromHomePreservesQueuedInputs() {
        QTemporaryDir temp;
        ArchiveController controller(nullptr, temp.filePath("library.dat"));
        ArchiveWindow window(controller);
        window.show();
        ArchivePlan plan;
        plan.input = L"existing.zip";
        controller.archives.push_back(plan);
        emit controller.queueChanged();
        controller.queuePaths({temp.path()}, false, true);
        auto* cancel = window.findChild<QPushButton*>("cancelScan");
        QVERIFY(cancel->isVisible());
        cancel->click();
        QVERIFY(!cancel->isEnabled());
        QTRY_VERIFY(!controller.busy());
        QVERIFY(!cancel->isVisible());
        QCOMPARE(controller.archives.size(), size_t(1));
        QVERIFY(window.findChild<QPushButton*>("startExtraction")->isEnabled());
    }
    void updateControlsSynchronizeAndAreSearchable() {
        QTemporaryDir temporary;
        ArchiveController controller(nullptr, temporary.filePath("library.dat"));
        ArchiveWindow popup(controller);
        popup.show(); popup.navigate("about");
        auto* channel = popup.findChild<QComboBox*>("updateChannel");
        auto* interval = popup.findChild<QComboBox*>("checkInterval");
        auto* when = popup.findChild<QComboBox*>("showNotesWhen");
        auto* pref = popup.findChild<QTabBar*>("autoDownloadUpdate");
        QVERIFY(channel && interval && when && pref);
        const int oldChannel = channel->currentIndex(), oldInterval = interval->currentIndex(), oldWhen = when->currentIndex();
        channel->setCurrentIndex((oldChannel + 1) % channel->count());
        interval->setCurrentIndex((oldInterval + 1) % interval->count());
        when->setCurrentIndex((oldWhen + 1) % when->count());
        QCOMPARE(controller.updates().channel(), channel->currentData().toString());
        QCOMPARE(controller.updates().intervalMinutes(), interval->currentData().toInt());
        QCOMPARE(controller.updates().notesWhen(), when->currentData().toString());
        channel->setCurrentIndex(oldChannel);
        interval->setCurrentIndex(oldInterval);
        when->setCurrentIndex(oldWhen);
        QVERIFY(!popup.findChild<QToolButton*>("updateBadge")->isVisible());
        auto* automatic = popup.findChild<QTabBar*>("autoCheckUpdates"); QVERIFY(automatic);
        const auto previous = automatic->currentIndex() == 1;
        QTest::mouseClick(automatic, Qt::LeftButton, Qt::NoModifier, automatic->tabRect(1 - automatic->currentIndex()).center());
        QCOMPARE(controller.updates().autoCheck(), !previous);
        QCOMPARE(interval->isEnabled(), !previous);
        QCOMPARE(pref->isEnabled(), !previous);
        QCOMPARE(popup.findChild<QTabBar*>("autoCheckUpdates")->currentIndex(), previous ? 0 : 1);
        QTest::mouseClick(automatic, Qt::LeftButton, Qt::NoModifier, automatic->tabRect(1 - automatic->currentIndex()).center());
        QVERIFY(popup.findChild<QPushButton*>("checkUpdate")->isEnabled());
        QVERIFY(!popup.findChild<QPushButton*>("installUpdate")->isVisible());
        auto* search = popup.findChild<QLineEdit*>("searchSettings"); search->setText(QStringLiteral("在线更新"));
        QVERIFY(popup.findChild<QPushButton*>("checkUpdate")->isVisible());
        QVERIFY(!popup.pageWidget(4)->findChild<QLabel*>("settingsNoResults")->isVisible());
        search->setText(QStringLiteral("更新内容"));
        QVERIFY(popup.findChild<QPushButton*>("showReleaseNotes")->isVisible());
        QVERIFY(!popup.findChild<QPushButton*>("checkUpdate")->isVisible());
        search->setText("no-such-setting"); QVERIFY(!popup.findChild<QPushButton*>("checkUpdate")->isVisible());
        QVERIFY(popup.pageWidget(4)->findChild<QLabel*>("settingsNoResults")->isVisible());

    }
    void realOperationsDragDropAndSnapshots() {
        QTemporaryDir temp; QVERIFY(temp.isValid());
        const QString source = temp.filePath(QStringLiteral("工作资料.txt"));
        QFile file(source); QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray payload(200000, 'x'); QCOMPARE(file.write(payload), payload.size()); file.close();
        ArchiveController controller;
        ArchiveWindow popup(controller);
        popup.show(); QTest::qWait(30); popup.navigate("compress");
        QMimeData mime; mime.setUrls({QUrl::fromLocalFile(source)});
        QDragEnterEvent drag(QPoint(30, 30), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&popup, &drag); QVERIFY(drag.isAccepted());
        QDropEvent drop(QPointF(30, 30), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&popup, &drop);
        QCOMPARE(controller.sources.size(), 1);
        QCOMPARE(popup.findChild<QListWidget*>("sourceList")->count(), 1);
        controller.archiveName = QStringLiteral("工作资料备份");
        controller.compression.format = L"zip";
        controller.compressDestination = temp.path();
        controller.notifyOptions();
        auto* start = popup.findChild<QPushButton*>("startCompression"); QVERIFY(start);
        QSignalSpy busy(&controller, &ArchiveController::busyChanged);
        QTest::keyClick(&popup, Qt::Key_Return, Qt::ControlModifier);
        QVERIFY(controller.busy()); QCOMPARE(popup.currentPage(), QStringLiteral("tasks"));
        QVERIFY(!popup.findChild<QPushButton*>("startCompression")->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 20000);
        QVERIFY2(controller.tasks.last().success, qPrintable(controller.tasks.last().detail));
        QCOMPARE(busy.size(), 2);
        const QString archive = temp.filePath(QStringLiteral("工作资料备份.zip")); QVERIFY(QFileInfo::exists(archive));
        const QString disguised = temp.filePath(QStringLiteral("下载的压缩包.bin")); QVERIFY(QFile::copy(archive, disguised));
        controller.addPaths({archive, disguised}, false);
        QCOMPARE(controller.archives.size(), size_t(2)); QVERIFY(controller.archives[1].needsRename);
        QVERIFY(controller.start(ArchiveController::Operation::Correct, 1));
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 20000);
        QVERIFY(!controller.archives[1].needsRename);
        QVERIFY(QFileInfo::exists(temp.filePath(QStringLiteral("下载的压缩包.zip"))));
        QVERIFY(controller.start(ArchiveController::Operation::Test));
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 20000); QVERIFY(controller.tasks.last().success);
        controller.extractDestination = temp.filePath("extracted"); controller.notifyOptions();
        QVERIFY(controller.start(ArchiveController::Operation::Extract));
        QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 20000); QVERIFY(controller.tasks.last().success);
        QFile extracted(temp.filePath(QStringLiteral("extracted/工作资料备份/工作资料.txt")));
        QVERIFY(extracted.open(QIODevice::ReadOnly)); QCOMPARE(extracted.readAll(), payload);

        const QString output = qEnvironmentVariable("ARCHIVE_UI_SNAPSHOT_DIR", QDir::currentPath() + "/ui-snapshots"); QVERIFY(QDir().mkpath(output));
        auto snapshot = [&](ArchiveWindow& window, const QString& page, const QString& name) {
            window.navigate(page); window.show(); QTest::qWait(320);
            QVERIFY(window.grab().save(output + '/' + name + ".png"));
        };
        controller.hideOnBlur = false;
        snapshot(popup, "extract", "tray-extract");
        snapshot(popup, "compress", "tray-compress");
        snapshot(popup, "tasks", "tray-tasks");
        snapshot(popup, "general", "tray-settings");
        for (const auto* name : {"archiveName", "compressDestination", "compressPassword", "extractDestination", "extractPassword"}) {
            auto* edit = popup.findChild<QLineEdit*>(name); QVERIFY(edit);
            QVERIFY2(edit->width() >= 130, qPrintable(QStringLiteral("%1 width: %2").arg(name).arg(edit->width())));
        }
    }
};
QTEST_MAIN(ArchiveUiTests)
#include "ArchiveUiTests.moc"
