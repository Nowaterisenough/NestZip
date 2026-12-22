#pragma once
#include <QWidget>
#include <QIcon>
#include <QList>
#include <QDateTime>
#include <QPointer>
#include "ArchiveController.h"
#include "TrayOverlay.h"

class QApplication;
class QCheckBox;
class QFrame;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;
class SpeedChart;
namespace desktop { class QueueCard; class MagpieShell; class SegmentedTabBar; }

void ApplyArchiveTheme(QApplication& app);
QIcon ArchiveIcon(bool tray = false);

class ArchiveWindow final : public QWidget {
    Q_OBJECT
public:
    explicit ArchiveWindow(ArchiveController& controller);
    void navigate(const QString& page);
    QString currentPage() const { return page_; }
    QWidget* pageWidget(int index) const;
    void toggleAtTray(const QRect& trayGeometry);
    void showAtTray(const QRect& trayGeometry);
protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    bool event(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool focusNextPrevChild(bool forward) override;
private:
    QWidget* makeInputPage(bool compress);
    QWidget* makePasswordEntry();
    QLineEdit* makeDestination(bool compression);
    void applyAppearance();
    void concealPasswords();
    void showOverlay(desktop::TrayOverlay::Kind kind);
    bool overlayOpen() const;
    QPointer<desktop::TrayOverlay> overlay_;
    QWidget* makeExtractOptions();
    QWidget* makeCompressOptions();
    QWidget* makeTasksPage();
    QWidget* makePasswordsPage();
    QWidget* makeSettingsPage(bool about);
    void addQueue(QVBoxLayout* layout, bool sources);
    void pickFiles(bool folder = false);
    void pickDestination(bool compression);
    void refreshQueues();
    void refreshTasks(const QSet<int>& rows = {});
    bool tasksPending_ = false, wasPaused_ = false, wasCancelling_ = false;
    QSet<int> runningRows_;
    void syncOptions();
    void syncBusy();
    void syncStartButtons();
    void syncQueueActions();
    void syncOutputAction();
    void syncStatus();
    void setDropActive(bool active);
    void syncProgress();
    void run(ArchiveController::Operation operation);
    void openOutput();
    void filterSettings();
    void refreshPasswords();
    void importPasswords();
    void removeSelectedPasswords();
    void syncPasswordActions();
    void syncCurrentPassword();
    void syncUpdates();
    enum class NotesMode { Preview, Download, Install, Automatic };
    void openUpdateNotes(NotesMode mode);
    void showUpgradeOnce();

    ArchiveController& controller_;
    bool dialogOpen_ = false, synchronizing_ = false;
    QString page_ = QStringLiteral("extract");
    qint64 dismissedAt_ = 0;
    desktop::MagpieShell* shell_ = nullptr;
    QHBoxLayout* footer_ = nullptr;
    QLabel* status_ = nullptr;
    QListWidget *archives_ = nullptr, *sources_ = nullptr, *tasks_ = nullptr;
    desktop::QueueCard *archiveQueue_ = nullptr, *sourceQueue_ = nullptr;
    QWidget* startRow_ = nullptr;
    QPushButton *extractStart_ = nullptr, *compressStart_ = nullptr, *viewTasks_ = nullptr;
    QLabel *mediaWarning_ = nullptr;
    QStackedWidget *taskQueue_ = nullptr;
    QFrame *progressCard_ = nullptr, *resultCard_ = nullptr;
    QWidget *emptyTasks_ = nullptr, *historySpace_ = nullptr;
    QLabel* historyTitle_ = nullptr;
    QLabel *resultIcon_ = nullptr, *resultPercent_ = nullptr, *progressIcon_ = nullptr, *activeItem_ = nullptr;
    QPushButton* backToInputs_ = nullptr;
    QLabel *resultTitle_ = nullptr, *resultSummary_ = nullptr, *outputPath_ = nullptr;
    QPushButton *openOutput_ = nullptr, *clearHistory_ = nullptr;
    desktop::SegmentedTabBar* taskFilter_ = nullptr;
    QLineEdit *extractDestination_ = nullptr, *compressDestination_ = nullptr;
    QLineEdit *extractPassword_ = nullptr, *compressPassword_ = nullptr, *archiveName_ = nullptr;
    QComboBox* volume_ = nullptr;
    desktop::SegmentedTabBar *format_ = nullptr, *level_ = nullptr, *extractMode_ = nullptr;
    QCheckBox *hideOnBlur_ = nullptr, *autoNested_ = nullptr, *animations_ = nullptr;
    QList<QWidget*> editable_;
    QPushButton *pause_ = nullptr, *cancel_ = nullptr, *cancelScan_ = nullptr;
    QLabel *taskState_ = nullptr, *processed_ = nullptr, *speed_ = nullptr, *percent_ = nullptr, *eta_ = nullptr;
    QProgressBar* progress_ = nullptr;
    SpeedChart* chart_ = nullptr;
    QListWidget* passwordLists_ = nullptr;
    QStackedWidget* passwordQueue_ = nullptr;
    QLabel *passwordSummary_ = nullptr, *passwordError_ = nullptr;
    QPushButton* saveCurrentPassword_ = nullptr;
    QPushButton* usePassword_ = nullptr;
    QPushButton *editPassword_ = nullptr, *removePassword_ = nullptr;
    desktop::SegmentedTabBar* autoPasswords_ = nullptr;
    QCheckBox* organizeMedia_ = nullptr;
    QLabel* updateStatus_ = nullptr;
    QPushButton* openNotes_ = nullptr;
    QComboBox *interval_ = nullptr, *channel_ = nullptr, *notesWhen_ = nullptr;
    QPushButton *checkUpdate_ = nullptr, *downloadUpdate_ = nullptr, *installUpdate_ = nullptr, *cancelUpdate_ = nullptr;
    desktop::SegmentedTabBar *autoUpdate_ = nullptr, *autoDownload_ = nullptr, *silentUpdate_ = nullptr, *showBadge_ = nullptr;
};
