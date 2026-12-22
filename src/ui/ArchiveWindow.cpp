#include "ArchiveWindow.h"
#include "TrayControls.h"
#include <QMenu>
#include <QMouseEvent>
#include <utility>
#include <QStandardPaths>
#include <QPropertyAnimation>
#include <QGraphicsOpacityEffect>
#include <QSvgRenderer>
#include "notes_dialog.h"
#include "theme/dark_style.h"
#include "theme/magpie_shell.h"
#include "theme/segmented_tabs.h"
#include "theme/typography.h"
#include "theme/layout_metrics.h"
#include <QApplication>
#include <QCloseEvent>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QMessageBox>
#include <QPainterPath>
#include <QProgressBar>
#include <QScreen>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QStyleFactory>
#include <QStyleOptionComboBox>
#include <QTimer>
#ifdef Q_OS_WIN
#include <dwmapi.h>
#endif
#include <cmath>

namespace theme = desktop::theme;
namespace icons = desktop::icons;
using OverlayKind = desktop::TrayOverlay::Kind;
namespace {
QString Q(const std::wstring& text) { return QString::fromStdWString(text); }
enum ItemRole { Detail = Qt::UserRole + 1, Badge, Ink, Path, PasswordValue, SearchText, RunningTask, SourceSize, Notice, CompactDetail, Directory };
constexpr int PasswordRowHeight = 36;
constexpr int TaskRowHeight = 32;
QLabel* Label(const QString& text, bool muted = false, bool title = false) {
    auto* label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    if (muted) label->setProperty("muted", true);
    if (title) label->setProperty("cardTitle", true);
    return label;
}
QPushButton* Button(const QString& text, const char* name, bool primary = false) {
    auto* button = new QPushButton(text);
    button->setObjectName(QString::fromLatin1(name));
    button->setCursor(Qt::ArrowCursor);
    button->setAccessibleName(text);
    if (primary) button->setProperty("primary", true);
    return button;
}
QLineEdit* Edit(const char* name, const QString& placeholder, bool secret = false) {
    auto* edit = new QLineEdit;
    edit->setObjectName(QString::fromLatin1(name));
    edit->setPlaceholderText(placeholder);
    edit->setAccessibleName(placeholder);
    edit->setMinimumWidth(130);
    edit->setClearButtonEnabled(!secret);
    if (secret) { edit->setEchoMode(QLineEdit::Password); edit->setMaxLength(1024); }
    return edit;
}
class ArchiveNameEdit final : public QLineEdit {
public:
    ArchiveNameEdit() {
        setObjectName("archiveName");
        setPlaceholderText(QStringLiteral("输入名称"));
        setTextMargins(0, 0, 40, 0);
    }
    void setExtension(const QString& extension) { extension_ = extension; update(); }
protected:
    void paintEvent(QPaintEvent* event) override {
        QLineEdit::paintEvent(event);
        if (text().endsWith(extension_, Qt::CaseInsensitive)) return;
        QPainter painter(this);
        painter.setPen(QColor(theme::colors.muted));
        painter.drawText(rect().adjusted(0,0,-12,0), Qt::AlignRight | Qt::AlignVCenter, extension_);
    }
private:
    QString extension_;
};

class PathLabel final : public QLabel {
public:
    PathLabel() {
        setProperty("muted", true);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setTextFormat(Qt::PlainText);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setPen(QColor(theme::colors.muted));
        painter.drawText(rect(), Qt::AlignVCenter | Qt::AlignLeft,
                         fontMetrics().elidedText(text(), Qt::ElideMiddle, width()));
    }
};

class ComboBox final : public QComboBox {
protected:
    void paintEvent(QPaintEvent* event) override {
        QComboBox::paintEvent(event);
        QStyleOptionComboBox option; initStyleOption(&option);
        const auto arrow = style()->subControlRect(QStyle::CC_ComboBox, &option, QStyle::SC_ComboBoxArrow, this);
        const QPointF center = QRectF(arrow).center();
        QPainter painter(this); painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(isEnabled() ? QColor(theme::colors.muted) : QColor(theme::colors.quiet), 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolyline(QPolygonF{center + QPointF(-2.5, -1), center + QPointF(0, 1.5), center + QPointF(2.5, -1)});
    }
};
desktop::SegmentedTabBar* Segments(const char* name, const QStringList& items) {
    auto* segments = new desktop::SegmentedTabBar;
    segments->setObjectName(QString::fromLatin1(name));
    segments->setAccessibleName(QString::fromLatin1(name));
    for (const auto& item : items) segments->addTab(item);
    segments->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    return segments;
}
QFrame* Card() {
    auto* card = new QFrame;
    card->setProperty("settingsCard", true);
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);
    return card;
}
QFrame* Row(QFrame* card, const QString& title, const QString& description, QWidget* control, bool last = false) {
    auto* row = new QFrame;
    row->setProperty("settingsRow", true);
    row->setProperty("searchText", title + ' ' + description);
    if (last) row->setProperty("settingsLastRow", true);
    row->setMinimumHeight(description.isEmpty() ? 48 : 60);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(12, 8, 12, 8);
    layout->setSpacing(12);
    auto* labels = new QVBoxLayout;
    labels->setSpacing(2);
    auto* name = Label(title, false, true);
    name->setFont(desktop::type::RowTitle());
    name->setMinimumHeight(20);
    auto* field = qobject_cast<QLineEdit*>(control);
    if (!field) field = control->findChild<QLineEdit*>();
    name->setBuddy(field ? field : control);
    if (field) field->setAccessibleName(title);
    control->setAccessibleName(title);
    labels->addWidget(name);
    if (!description.isEmpty()) {
        auto* note = Label(description);
        note->setProperty("settingDescription", true);
        note->setMinimumHeight(18);
        note->setWordWrap(true);
        labels->addWidget(note);
    }
    const bool expanding = control->sizePolicy().horizontalPolicy() == QSizePolicy::Expanding;
    if (expanding) name->setMinimumWidth(76);
    layout->addLayout(labels, expanding ? 0 : 1);
    layout->setAlignment(labels, Qt::AlignVCenter);
    layout->addWidget(control, expanding ? 1 : 0);
    static_cast<QVBoxLayout*>(card->layout())->addWidget(row);
    return row;
}
QWidget* Empty(const QString& title) {
    auto* widget = new QWidget;
    auto* layout = new QVBoxLayout(widget);
    layout->setContentsMargins(18, 20, 18, 20);
    layout->setSpacing(7); layout->addStretch();
    auto* headline = Label(title, false, true); headline->setAlignment(Qt::AlignCenter);
    layout->addWidget(headline); layout->addStretch();
    return widget;
}
QWidget* Page(QVBoxLayout*& layout, const char* name) {
    auto* widget = new QWidget;
    widget->setObjectName(QString::fromLatin1(name));
    layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 10);
    layout->setSpacing(14);
    return widget;
}
QString displaySize(quint64 bytes) {
    constexpr auto k = 1024ULL;
    if (bytes < k) return QString::number(bytes) + " B";
    const quint64 unit = bytes >= k*k*k ? k*k*k : bytes >= k*k ? k*k : k;
    const QString suffix = unit == k ? " KB" : unit == k*k ? " MB" : " GB";
    auto value = QString::number(double(bytes) / unit, 'f', unit == k*k*k ? 2 : 1);
    while (value.endsWith('0')) value.chop(1);
    if (value.endsWith('.')) value.chop(1);
    return value + suffix;
}

class QueueDelegate final : public QStyledItemDelegate {
public:
    explicit QueueDelegate(desktop::QueueCard* card, const ArchiveController& controller)
        : QStyledItemDelegate(card->list), card_(card), controller_(controller) {}

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex& index) const override {
        return {300, index.data(Notice).toString().isEmpty() ? 41 : 58};
    }
    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        const auto& c = theme::colors;
        const auto rect = option.rect;
        const auto notice = index.data(Notice).toString();
        const bool selected = option.state.testFlag(QStyle::State_Selected) && card_->list->hasFocus();
        p->save();
        p->fillRect(rect, QColor(selected ? c.selected : option.state.testFlag(QStyle::State_MouseOver) ? c.raised : c.surface));
        p->setPen(QColor(c.divider));
        p->drawLine(rect.topLeft(), rect.topRight());
        const int y = rect.center().y() - (notice.isEmpty() ? 0 : 10);
        const auto fileIcon = index.data(Directory).toBool() ? icons::Folder : icons::File;
        icons::line(fileIcon, icons::Ink::Accent).paint(p, rect.left()+6, y-8, 16, 16);
        const auto compact = index.data(CompactDetail).toString();
        const QRect content(rect.left()+31, y-11, rect.width()-67, 22);
        p->setFont(desktop::type::Detail());
        p->setPen(QColor(c.muted));
        p->drawText(content, Qt::AlignRight | Qt::AlignVCenter, compact);
        const int used = p->fontMetrics().horizontalAdvance(compact)+12;
        if (!notice.isEmpty()) {
            p->setPen(index.data(Ink).value<QColor>());
            p->drawText(content.translated(0,21), Qt::AlignLeft | Qt::AlignVCenter,
                        p->fontMetrics().elidedText(notice, Qt::ElideRight, content.width()));
        }
        p->setPen(QColor(c.text));
        p->setFont(desktop::type::Font(12));
        p->drawText(content.adjusted(0,0,-used,0), Qt::AlignLeft | Qt::AlignVCenter,
                    p->fontMetrics().elidedText(index.data().toString(),Qt::ElideMiddle,content.width()-used));
        if (!controller_.busy())
            icons::line(icons::Close).paint(p, removeRect(rect).adjusted(7,7,-7,-7));
        p->restore();
    }
    bool editorEvent(QEvent* event, QAbstractItemModel*, const QStyleOptionViewItem& option,
                     const QModelIndex& index) override {
        if (controller_.busy()) return false;
        if (event->type() != QEvent::MouseButtonPress && event->type() != QEvent::MouseButtonRelease) return false;
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() != Qt::LeftButton) return false;
        const bool hit = removeRect(option.rect).contains(mouse->position().toPoint());
        if (event->type() == QEvent::MouseButtonPress) {
            pressed_ = hit ? index : QModelIndex{};
        } else {
            const auto pressed = std::exchange(pressed_, QPersistentModelIndex{});
            if (hit && pressed == index) {
                QTimer::singleShot(0, this, [this, pressed] {
                    if (!pressed.isValid() || controller_.busy()) return;
                    card_->list->setCurrentRow(pressed.row());
                    card_->remove->trigger();
                });
            }
        }
        return hit;
    }
private:
    static QRect removeRect(const QRect& row) {
        return {row.right()-30, row.center().y()-15, 30, 30};
    }
    desktop::QueueCard* card_;
    const ArchiveController& controller_;
    QPersistentModelIndex pressed_;
};

class TaskDelegate final : public QStyledItemDelegate {
public:
    explicit TaskDelegate(QObject* parent, const ArchiveController* controller)
        : QStyledItemDelegate(parent), controller_(controller) {}

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override {
        return {300, TaskRowHeight};
    }
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->fillRect(option.rect, option.state & QStyle::State_Selected ? QColor(theme::colors.selected) : QColor(theme::colors.surface));
        const auto ink = index.data(Ink).value<QColor>();
        const auto badgeText = index.data(Badge).toString();
        QRect title = option.rect.adjusted(13, 0, -97, 0);
        if (index.data(RunningTask).toBool() && index.row() < controller_->taskCount()) {
            if (!controller_->paused() && !controller_->cancelling())
                paintProgress(*painter, option.rect, title, controller_->taskAt(index.row()));
        } else {
            const auto result = index.data(Detail).toString();
            if (!result.isEmpty()) {
                painter->setFont(desktop::type::Detail());
                painter->setPen(ink == QColor(theme::colors.success) ? QColor(theme::colors.text) : ink);
                const int width = std::min(360, title.width() * 45 / 100);
                const auto text = painter->fontMetrics().elidedText(result, Qt::ElideRight, width);
                painter->drawText(title, Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, text);
                title.setRight(title.right() - painter->fontMetrics().horizontalAdvance(text) - 12);
            }
        }
        const QRectF badge(option.rect.right() - 85, option.rect.center().y() - 11, 74, 23);
        auto tint = ink;
        tint.setAlpha(ink == QColor(theme::colors.error) ? 42 : 22);
        painter->setPen(Qt::NoPen);
        painter->setBrush(tint);
        painter->drawRoundedRect(badge, 6, 6);
        painter->setFont(desktop::type::Font(11.5, QFont::DemiBold));
        painter->setPen(ink);
        painter->drawText(badge, Qt::AlignCenter, badgeText);
        painter->setFont(desktop::type::Font(12)); painter->setPen(QColor(theme::colors.text));
        painter->drawText(title, Qt::AlignLeft | Qt::AlignVCenter, painter->fontMetrics().elidedText(index.data().toString(), Qt::ElideMiddle, title.width()));
        if (index.row() + 1 < index.model()->rowCount()) {
            painter->setPen(QColor(theme::colors.divider));
            painter->drawLine(option.rect.bottomLeft() + QPoint(15, 0), option.rect.bottomRight() - QPoint(15, 0));
        }
        if ((option.state & QStyle::State_HasFocus) && (option.state & QStyle::State_KeyboardFocusChange)) {
            painter->setPen(QPen(theme::AccentColor(option.widget), 1)); painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(QRectF(option.rect).adjusted(1, 1, -1, -1), 5, 5);
        }
        painter->restore();
    }
private:
    void paintProgress(QPainter& painter, const QRect& row, QRect& title, const ArchiveTask& task) const {
        const auto total = task.meter ? task.meter->total.load() : controller_->total();
        if (!total) return;
        const auto done = task.meter ? task.meter->done.load() : controller_->completed();
        const double fraction = std::min(1.0, double(done) / total);
        const double speed = task.meter ? task.meter->speed : controller_->speed();
        const double megabytes = speed / (1024 * 1024);
        auto fill = QColor(theme::colors.accent);
        // A logarithmic scale keeps changes visible across both slow and fast volumes.
        fill.setAlphaF(0.12 + 0.25 * std::min(1.0, std::log2(1.0 + megabytes) / 10));
        painter.fillRect(QRect(row.topLeft(), QSize(qRound(row.width() * fraction), row.height())), fill);
        const auto rate = Q(FormatBytes(static_cast<uint64_t>(speed))) + QStringLiteral("/s");
        painter.setPen(QColor(theme::colors.text));
        painter.setFont(desktop::type::Detail());
        const auto metrics = title.right();
        painter.drawText(QRect(metrics - 43, row.top(), 44, row.height()), Qt::AlignRight | Qt::AlignVCenter,
                         QString::number(qRound(fraction * 100)) + '%');
        painter.drawText(QRect(metrics - 143, row.top(), 92, row.height()), Qt::AlignRight | Qt::AlignVCenter, rate);
        title.setRight(metrics - 150);
    }

    const ArchiveController* controller_;
};
class RoundedArchiveList final : public QListWidget {
protected:
    void resizeEvent(QResizeEvent* event) override {
        QListWidget::resizeEvent(event);
        QPainterPath outline;
        outline.addRoundedRect(QRectF(rect()), 7, 7);
        setMask(QRegion(outline.toFillPolygon().toPolygon()));
    }
};
void AddItem(QListWidget* list, const QString& name, const QString& detail, const QString& compact,
             QColor ink, const QString& path, const QString& notice = {}, bool directory = false) {
    auto* item = new QListWidgetItem(name, list);
    item->setData(CompactDetail, compact);
    item->setData(Directory, directory);
    item->setData(Notice, notice);
    item->setData(Ink, ink);
    item->setData(Path, path);
    item->setData(Qt::AccessibleDescriptionRole, detail);
    item->setToolTip(name + '\n' + detail + (path.isEmpty() ? QString{} : '\n' + path));
}

struct TaskLabel {
    QString text;
    QColor color;
};

TaskLabel ResultLabel(const ArchiveTask& task, const ArchiveController& controller) {
    using Stage = ArchiveTask::Stage;
    switch (task.stage) {
    case Stage::Waiting: return {QStringLiteral("等待中"), QColor(theme::colors.muted)};
    case Stage::Running:
        if (controller.cancelling()) return {QStringLiteral("取消中"), QColor(theme::colors.amber)};
        if (controller.paused()) return {QStringLiteral("已暂停"), QColor(theme::colors.amber)};
        return {task.action + QStringLiteral("中"), QColor(theme::colors.accent)};
    case Stage::Extracted: return {QStringLiteral("已解压"), QColor(theme::colors.success)};
    case Stage::Associated: return {QStringLiteral("已关联"), QColor(theme::colors.muted)};
    case Stage::Cancelled: return {QStringLiteral("已取消"), QColor(theme::colors.amber)};
    case Stage::InnerFailed: return {QStringLiteral("内层失败"), QColor(theme::colors.amber)};
    case Stage::Finished:
        if (task.success) return {task.action + QStringLiteral("成功"), QColor(theme::colors.success)};
        return {task.action + QStringLiteral("失败"), QColor(theme::colors.error)};
    }
    return {};
}
}

class SpeedChart final : public QWidget {
public:
    explicit SpeedChart(ArchiveController& controller, QWidget* parent = nullptr) : QWidget(parent), controller_(controller) {
        setFixedHeight(92); setObjectName(QStringLiteral("speedChart"));
        connect(&controller_, &ArchiveController::progressChanged, this, qOverload<>(&SpeedChart::update));
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
        const QRectF area = QRectF(rect()).adjusted(46, 10, -10, -22);
        double max = 1;
        for (double value : controller_.speedHistory()) max = std::max(max, value);
        p.setFont(desktop::type::Font(10.5));
        for (int line = 0; line < 4; ++line) {
            double y = area.bottom() - area.height() * line / 3;
            p.setPen(QPen(QColor(theme::colors.border), 1, Qt::DotLine)); p.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
            p.setPen(QColor(theme::colors.muted));
            p.drawText(QRectF(0, y - 10, 40, 20), Qt::AlignRight | Qt::AlignVCenter,
                line == 0 ? QStringLiteral("0") : controller_.speedHistory().isEmpty() ? QString{} : QString::number(max * line / (3 * 1048576), 'f', 1));
        }
        p.setPen(Qt::NoPen); p.setBrush(theme::AccentColor(this));
        int index = 0;
        for (double value : controller_.speedHistory()) {
            double h = (area.height() - 3) * value / max;
            if (h > 0) p.drawRoundedRect(QRectF(area.left() + index * area.width() / 80, area.bottom() - h, std::max(2.0, area.width() / 80 - 2), h), 1, 1);
            ++index;
        }
        p.setPen(QColor(theme::colors.muted));
        p.drawText(QRectF(area.left(), area.bottom() + 4, area.width(), 18), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("处理速度 · MB/s"));
    }
private:
    ArchiveController& controller_;
};

void ApplyArchiveTheme(QApplication& app) {
    app.setProperty("archiveStyle", true);
    app.setStyle(new DarkStyle(QStyleFactory::create(QStringLiteral("Fusion"))));
    app.setStyleSheet(theme::WorkbenchStyleSheet() + desktop::type::StyleSheet());
}

QIcon ArchiveIcon(bool tray) {
    static const auto render = [](bool forTray) {
        QIcon icon;
        QSvgRenderer regular(QStringLiteral(":/art/NestZip.svg"));
        QSvgRenderer compact(QStringLiteral(":/art/NestZip-tray.svg"));
        for (int size : {16, 20, 24, 32, 40, 44, 48, 50, 64, 96, 128, 150, 256, 512, 1024}) {
            if (forTray && size > 64) break;
            const int pixels = size <= 256 ? size * 4 : size;
            QImage image(pixels, pixels, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            (forTray || size <= 32 ? compact : regular).render(&painter);
            painter.end();
            icon.addPixmap(QPixmap::fromImage(image.scaled(size, size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
        }
        return icon;
    };
    if (tray) {
        static const QIcon mark = render(true);
        return mark;
    }
    static const QIcon app = render(false);
    return app;
}

void ArchiveWindow::applyAppearance() {
    const bool dark = controller_.darkTheme;
    theme::colors = dark ? theme::Dark : theme::Light;
    setProperty("workbenchAccent", QColor(theme::colors.accent));
    shell_->appearance->setIcon(icons::line(dark ? icons::Sun : icons::Moon));
    shell_->appearance->setToolTip(dark ? QStringLiteral("切换到浅色") : QStringLiteral("切换到深色"));
    shell_->appearance->setAccessibleName(shell_->appearance->toolTip());
    if (!qApp->property("archiveStyle").toBool()) ApplyArchiveTheme(*qApp);
    else {
        auto palette = qApp->palette();
        qApp->style()->polish(palette);
        qApp->setPalette(palette);
        const auto sheet = theme::WorkbenchStyleSheet() + desktop::type::StyleSheet();
        if (qApp->styleSheet() != sheet) qApp->setStyleSheet(sheet);
    }
}

ArchiveWindow::ArchiveWindow(ArchiveController& controller) : controller_(controller) {
    setObjectName(QStringLiteral("workbenchContent"));
    setWindowTitle(QStringLiteral("NestZip"));
    setWindowIcon(ArchiveIcon());
    setAcceptDrops(true);
    setFocusPolicy(Qt::StrongFocus);
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
#ifdef Q_OS_MACOS
    setAttribute(Qt::WA_MacAlwaysShowToolWindow);
    setAttribute(Qt::WA_TranslucentBackground);
#endif
    desktop::motion::enabled = controller_.animations;
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);
    shell_ = new desktop::MagpieShell(ArchiveIcon(true), this);
    layout->addWidget(shell_, 1);
    applyAppearance();
    connect(shell_->appearance, &QToolButton::clicked, this, [this] {
        controller_.darkTheme = !controller_.darkTheme;
        controller_.savePreferences();
        applyAppearance();
        emptyTasks_->findChild<QLabel*>("emptyTasksIcon")->setPixmap(
            icons::line(icons::Tasks).pixmap(QSize(38,38),devicePixelRatioF()));
        for (int row = 0; row < sources_->count(); ++row) sources_->item(row)->setData(Ink, QColor(theme::colors.muted));
        refreshQueues();
        tasksPending_ = true;
        refreshTasks();
    });
    connect(shell_->closePopup, &QToolButton::clicked, this, &QWidget::close);

    constexpr int inset = desktop::metrics::ContentInset;
    startRow_ = new QWidget;
    auto* actions = new QVBoxLayout(startRow_);
    actions->setContentsMargins(inset, 14, inset, 10);
    actions->setSpacing(0);
    extractStart_ = new desktop::StartButton(false);
    compressStart_ = new desktop::StartButton(true);
    actions->addWidget(extractStart_);
    actions->addWidget(compressStart_);
    viewTasks_ = Button(QStringLiteral("查看任务"), "viewTasks", true);
    viewTasks_->setIcon(icons::line(icons::Tasks, icons::Ink::White));
    viewTasks_->setProperty("startAction",true);
    viewTasks_->setFixedHeight(42);
    actions->addWidget(viewTasks_);
    connect(viewTasks_, &QPushButton::clicked, this, [this] { navigate("tasks"); });
    shell_->bodyLayout->insertWidget(1, startRow_);
    using Operation = ArchiveController::Operation;
    connect(extractStart_, &QPushButton::clicked, this, [this] { run(Operation::Extract); });
    connect(compressStart_, &QPushButton::clicked, this, [this] { run(Operation::Compress); });
    auto* start = new QShortcut(this);
    start->setKeys({QKeySequence(Qt::CTRL | Qt::Key_Return), QKeySequence(Qt::CTRL | Qt::Key_Enter)});
    start->setAutoRepeat(false);
    connect(start, &QShortcut::activated, this, [this] {
        if (overlayOpen()) return;
        if (viewTasks_->isVisible()) { navigate("tasks"); return; }
        if (page_ == "extract") extractStart_->click();
        if (page_ == "compress") compressStart_->click();
    });
    shell_->quickSettings = [this] { showOverlay(OverlayKind::Settings); };
    shell_->navigate = [this](const QString& page) { navigate(page); };
    for (auto* page : {makeInputPage(false), makeInputPage(true), makeTasksPage(), makeSettingsPage(false), makeSettingsPage(true), makePasswordsPage()}) {
        auto* scroll = new QScrollArea; scroll->setWidgetResizable(true); scroll->setFrameShape(QFrame::NoFrame);
        scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        auto* scrollbar = scroll->verticalScrollBar();
        scrollbar->setProperty("scrollable", false);
        connect(scrollbar, &QScrollBar::rangeChanged, scrollbar, [scrollbar](int minimum, int maximum) {
            const bool scrollable = maximum > minimum;
            if (scrollbar->property("scrollable").toBool() == scrollable) return;
            scrollbar->setProperty("scrollable", scrollable);
            scrollbar->style()->unpolish(scrollbar); scrollbar->style()->polish(scrollbar); scrollbar->update();
        });
        const int gutter = scrollbar->sizeHint().width();
        page->layout()->setContentsMargins(inset, shell_->pages->count() < 2 ? 2 : 12,
                                           std::max(0, inset - gutter), 10);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); scroll->setWidget(page); shell_->pages->addWidget(scroll);
    }
    footer_ = new QHBoxLayout;
    footer_->setSpacing(8);
    footer_->setContentsMargins(inset, 0, inset, 0);
    status_ = Label(controller_.status(), true);
    status_->setObjectName(QStringLiteral("operationStatus"));
    status_->setWordWrap(true);
    status_->setContentsMargins(0, 6, 0, 10);
    footer_->addWidget(status_, 1);
    cancelScan_ = Button(QStringLiteral("取消扫描"), "cancelScan");
    footer_->addWidget(cancelScan_);
    layout->addLayout(footer_);
    connect(cancelScan_, &QPushButton::clicked, &controller_, &ArchiveController::cancel);
    connect(shell_->updateBadge, &QToolButton::clicked, this, [this] {
        shell_->search->clear();
        navigate("about");
        const auto state = controller_.updates().state();
        if (state == UpdateManager::State::Ready && !controller_.busy()) installUpdate_->click();
        else if (state == UpdateManager::State::Available || state == UpdateManager::State::DownloadFailed)
            openUpdateNotes(NotesMode::Download);
        else if (state != UpdateManager::State::Downloading) openUpdateNotes(NotesMode::Preview);
    });
    connect(shell_->search, &QLineEdit::textChanged, this, &ArchiveWindow::filterSettings);
    connect(&controller_, &ArchiveController::queueChanged, this, &ArchiveWindow::refreshQueues);
    connect(&controller_, &ArchiveController::taskRowsChanged, this, [this](const QSet<int>& rows) {
        if (isVisible()) refreshTasks(rows);
        else tasksPending_ = true;
    });
    connect(&controller_, &ArchiveController::optionsChanged, this, &ArchiveWindow::syncOptions);
    connect(&controller_, &ArchiveController::busyChanged, this, &ArchiveWindow::syncBusy);
    connect(&controller_, &ArchiveController::busyChanged, this, &ArchiveWindow::showUpgradeOnce);
    connect(&controller_, &ArchiveController::progressChanged, this, [this] {
        if (isVisible() && page_ == "tasks") syncProgress();
    });
    connect(&controller_, &ArchiveController::passwordsChanged, this, &ArchiveWindow::refreshPasswords);
    connect(&controller_.updates(), &UpdateManager::changed, this, &ArchiveWindow::syncUpdates);
    connect(&controller_, &ArchiveController::statusChanged, this, &ArchiveWindow::syncStatus);
    auto* open = new QShortcut(QKeySequence::Open, this);
    connect(open, &QShortcut::activated, this, [this] { if (!overlayOpen() && (page_ == "extract" || page_ == "compress")) pickFiles(); });
    auto* escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escape, &QShortcut::activated, this, [this] {
        if (overlayOpen()) overlay_->dismiss();
        else close();
    });
    refreshQueues(); refreshTasks(); refreshPasswords(); syncOptions(); syncBusy(); syncProgress(); syncUpdates(); navigate(QStringLiteral("extract"));
    setFocus(Qt::OtherFocusReason);
    setMinimumWidth(400);
    resize(desktop::metrics::PanelWidth, desktop::metrics::PanelHeight);
}

QWidget* ArchiveWindow::makeInputPage(bool compress) {
    QVBoxLayout* layout;
    auto* page = Page(layout, compress ? "compressPage" : "extractPage");
    layout->setSpacing(compress ? 15 : 16);
    addQueue(layout, compress);
    auto* options = compress ? makeCompressOptions() : makeExtractOptions();
    editable_ << options;
    layout->addWidget(options);
    layout->addStretch();
    return page;
}

void ArchiveWindow::addQueue(QVBoxLayout* layout, bool sources) {
    auto* card = new desktop::QueueCard(sources);
    layout->addWidget(card);
    auto* list = card->list;
    list->setItemDelegate(new QueueDelegate(card, controller_));
    if (sources) {
        sourceQueue_ = card;
        sources_ = list;
    } else {
        archiveQueue_ = card;
        archives_ = list;
        connect(card->refresh, &QAction::triggered, &controller_, &ArchiveController::rescan);
        connect(card->test, &QPushButton::clicked, this, [this] { run(ArchiveController::Operation::Test); });
        connect(card->correct, &QAction::triggered, this, [this] {
            run(ArchiveController::Operation::Correct);
        });
    }
    editable_ << card->add << card->folder << card->undo;
    connect(card->add, &QPushButton::clicked, this, [this] { pickFiles(); });
    connect(card->folder, &QPushButton::clicked, this, [this] { pickFiles(true); });
    connect(list, &QListWidget::currentRowChanged, this, &ArchiveWindow::syncQueueActions);
    // Undo by rediscovering paths, never by reusing stale plans after a file has changed.
    auto* expiry = new QTimer(card);
    expiry->setSingleShot(true);
    const auto resetUndo = [card] {
        card->undo->hide();
        card->undo->setProperty("paths", {});
    };
    connect(expiry, &QTimer::timeout, card, resetUndo);
    connect(&controller_, &ArchiveController::queueChanged, card, resetUndo);
    connect(&controller_, &ArchiveController::busyChanged, card, resetUndo);
    auto discard = [this, card, sources, expiry](bool clear) {
        const auto paths = sources ? controller_.sources : controller_.queuedInputPaths();
        if (clear) controller_.clear(sources);
        else controller_.remove(card->list->currentRow(), sources);
        if (paths.isEmpty()) return;
        card->undo->setProperty("paths", paths);
        card->undo->show();
        expiry->start(4500);
    };
    connect(card->clear, &QPushButton::clicked, this, [discard] { discard(true); });
    connect(card->remove, &QAction::triggered, this, [discard] { discard(false); });
    connect(card->undo, &QPushButton::clicked, this, [this, card, sources] {
        const auto paths = card->undo->property("paths").toStringList();
        controller_.restoreQueue(paths, sources);
    });
}

namespace {
QVBoxLayout* Form(QWidget* page, int spacing = 13) {
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(spacing);
    return layout;
}
QHBoxLayout* Field(QVBoxLayout* form, const QString& title, QWidget* widget, int height = 38) {
    auto* group = new QVBoxLayout;
    group->setSpacing(7);
    auto* heading = new QHBoxLayout;
    auto* label = Label(title);
    label->setBuddy(widget);
    label->setProperty("fieldTitle", true);
    heading->addWidget(label);
    heading->addStretch();
    group->addLayout(heading);
    heading->setContentsMargins(0,0,0,0);
    label->setFixedHeight(20);
    widget->setFixedHeight(height);
    widget->setAccessibleName(title);
    group->addWidget(widget);
    form->addLayout(group);
    return heading;
}
void StretchSegments(desktop::SegmentedTabBar* tabs, int height) {
    tabs->setExpanding(true);
    tabs->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    tabs->SetSegmentHeight(height);
}
// A fixed inset keeps leading and trailing artwork aligned at different
// platform frame widths. Leave the editor itself available for direct typing.
QAction* FieldButton(QLineEdit* edit, const QIcon& icon, QLineEdit::ActionPosition side) {
    auto* row = qobject_cast<QHBoxLayout*>(edit->layout());
    if (!row) {
        edit->setClearButtonEnabled(false);
        edit->setTextMargins(25,0,25,0);
        row = new QHBoxLayout(edit);
        row->setContentsMargins(6,0,6,0);
        row->addStretch();
    }
    auto* button = new QToolButton(edit);
    auto* action = new QAction(icon, {}, edit);
    edit->QWidget::addAction(action);
    button->setDefaultAction(action);
    button->setFixedSize(28,28);
    button->setIconSize(QSize(17,17));
    if (side == QLineEdit::LeadingPosition) row->insertWidget(0, button);
    else row->addWidget(button);
    return action;
}
QLineEdit* PasswordField(const char* name, const QString& placeholder) {
    auto* edit = Edit(name, placeholder, true);
    auto* key = FieldButton(edit, icons::line(icons::Key), QLineEdit::LeadingPosition);
    key->setEnabled(false);
    auto* reveal = FieldButton(edit, icons::line(icons::Eye), QLineEdit::TrailingPosition);
    reveal->setCheckable(true);
    reveal->setText(QStringLiteral("显示密码"));
    QObject::connect(reveal, &QAction::toggled, edit, [edit, reveal](bool show) {
        edit->setEchoMode(show ? QLineEdit::Normal : QLineEdit::Password);
        reveal->setIcon(icons::line(show ? icons::Hide : icons::Eye));
        reveal->setText(show ? QStringLiteral("隐藏密码") : QStringLiteral("显示密码"));
    });
    return edit;
}
}

QLineEdit* ArchiveWindow::makeDestination(bool compression) {
    const auto source = QStringLiteral("源文件所在目录");
    auto* edit = Edit(compression ? "compressDestination" : "extractDestination", source);
    auto& target = compression ? controller_.compressDestination : controller_.extractDestination;
    QPixmap image(44,38);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    QSvgRenderer(QStringLiteral(":/art/Folder.svg")).render(&painter);
    painter.end();
    image.setDevicePixelRatio(2);
    auto* folder = FieldButton(edit, QIcon(image), QLineEdit::LeadingPosition);
    folder->setText(QStringLiteral("选择文件夹"));
    connect(folder, &QAction::triggered, this, [this, compression] { pickDestination(compression); });
    connect(edit, &QLineEdit::textEdited, this, [this, &target](const QString& value) {
        target = value;
        controller_.notifyOptions();
    });
    auto* arrow = FieldButton(edit, icons::line(icons::Down), QLineEdit::TrailingPosition);
    arrow->setText(QStringLiteral("选择保存位置"));
    connect(arrow, &QAction::triggered, this, [this, edit, source, compression, &target] {
        QScopedValueRollback<bool> modal(dialogOpen_, true);
        QMenu menu(this);
        menu.setMinimumWidth(edit->width());
        auto item = [&](const QString& label, const QString& path) {
            auto* action = menu.addAction(label);
            action->setCheckable(true);
            action->setChecked(QDir::fromNativeSeparators(target) == path);
            connect(action, &QAction::triggered, this, [this, &target, path] {
                target = QDir::toNativeSeparators(path);
                controller_.notifyOptions();
            });
        };
        item(source, {});
        item(QStringLiteral("下载"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
        item(QStringLiteral("桌面"), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
        item(QStringLiteral("文档"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
        menu.addSeparator();
        auto* browse = menu.addAction(QStringLiteral("其他位置…"));
        if (menu.exec(edit->mapToGlobal(QPoint(0, edit->height() + 3))) == browse) pickDestination(compression);
    });
    return edit;
}

void ArchiveWindow::concealPasswords() {
    for (auto* field : {extractPassword_, compressPassword_}) {
        if (field) for (auto* action : field->actions()) if (action->isCheckable()) action->setChecked(false);
    }
}

QWidget* ArchiveWindow::makePasswordEntry() {
    auto* entry = new QWidget;
    auto* row = new QHBoxLayout(entry);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    const auto hint = QStringLiteral("常用密码，回车保存");
    auto* input = Edit("passwordInput", hint);
    input->setMaxLength(8 * 1024 * 1024);
    input->setToolTip(QStringLiteral("可以一次粘贴多行，每行一个密码，回车保存到密码库"));
    auto* save = Button(QStringLiteral("粘贴并保存"), "addPasswords", true);
    save->ensurePolished();
    save->setMinimumWidth(save->sizeHint().width());
    row->addWidget(input, 1);
    row->addWidget(save);
    {
        auto* import = Button(QStringLiteral("导入文件…"), "importPasswords");
        import->setToolTip(QStringLiteral("每行一个密码，支持 UTF-8、UTF-16 和 GB18030"));
        row->addWidget(import);
        connect(import, &QPushButton::clicked, this, &ArchiveWindow::importPasswords);
    }
    editable_ << entry;
    auto* feedback = new QTimer(entry);
    feedback->setSingleShot(true);
    connect(feedback, &QTimer::timeout, input, [input, hint] { input->setPlaceholderText(hint); });
    const auto updateAction = [input, save, hint, feedback](const QString& text) {
        feedback->stop();
        input->setPlaceholderText(hint);
        save->setText(text.isEmpty() ? QStringLiteral("粘贴并保存") : QStringLiteral("保存密码"));
        save->setAccessibleName(save->text());
        save->setToolTip(text.isEmpty() ? QStringLiteral("将剪贴板中的密码直接存入密码库，每行一个") : QStringLiteral("保存到密码库（回车）"));
    };
    connect(input, &QLineEdit::textChanged, entry, updateAction);
    updateAction({});
    connect(save, &QPushButton::clicked, entry, [this, input, feedback] {
        if (controller_.busy()) return;
        const auto text = input->text().isEmpty() ? QApplication::clipboard()->text() : input->text();
        input->setFocus();
        if (text.isEmpty()) {
            input->setPlaceholderText(QStringLiteral("剪贴板中没有文本"));
            feedback->start(2200);
            return;
        }
        QString last;
        if (!controller_.addPasswords(text, &last)) return;
        input->clear();
        const auto suffix = !controller_.autoPasswords ? QStringLiteral(" · 自动尝试已关闭") : QString{};
        input->setPlaceholderText(controller_.status() + suffix);
        feedback->start(2500);
        {
            const auto matches = passwordLists_->findItems(last, Qt::MatchExactly);
            if (!matches.isEmpty()) {
                if (matches.first()->isHidden()) shell_->search->clear();
                passwordLists_->setCurrentItem(matches.first());
                passwordLists_->scrollToItem(matches.first());
            }
        }
    });
    connect(input, &QLineEdit::returnPressed, entry, [input, save] {
        if (!input->text().isEmpty()) save->click();
    });
    return entry;
}

QWidget* ArchiveWindow::makeExtractOptions() {
    auto* pane = new QWidget;
    auto* form = Form(pane);
    extractDestination_ = makeDestination(false);
    Field(form, QStringLiteral("保存位置"), extractDestination_);
    extractMode_ = Segments("extractMode", {QStringLiteral("独立文件夹"), QStringLiteral("直接解压")});
    StretchSegments(extractMode_, 38);
    extractMode_->setTabIcon(0, icons::line(icons::Folder));
    extractMode_->setTabIcon(1, icons::line(icons::Direct));
    Field(form, QStringLiteral("解压方式"), extractMode_);

    extractPassword_ = PasswordField("extractPassword", QStringLiteral("选填"));
    auto* heading = Field(form, QStringLiteral("本次密码"), extractPassword_);
    saveCurrentPassword_ = Button(QStringLiteral("存入密码库"), "saveCurrentPassword");
    auto* library = Button(QStringLiteral("密码库"), "openPasswordLists");
    for (auto* button : {saveCurrentPassword_, library}) {
        button->setProperty("link", true);
        button->setFixedHeight(20);
        heading->addWidget(button);
    }
    connect(library, &QPushButton::clicked, this, [this] { showOverlay(OverlayKind::Passwords); });
    connect(saveCurrentPassword_, &QPushButton::clicked, this, [this] {
        if (!extractPassword_->text().isEmpty()) controller_.addPasswords(extractPassword_->text());
    });

    auto* choices = new QFrame;
    choices->setObjectName("switches");
    auto* switches = Form(choices,0);
    switches->setContentsMargins(0,6,0,0);
    autoNested_ = new desktop::Switch("autoNested", QStringLiteral("自动解压内层"));
    organizeMedia_ = new desktop::Switch("organizeMedia", QStringLiteral("仅保留视频和图片"));
    organizeMedia_->setToolTip(QStringLiteral("使用独立文件夹并解压内层。整理成功后删除其他解压文件，原始压缩包保留。"));
    switches->addWidget(autoNested_);
    switches->addWidget(organizeMedia_);
    mediaWarning_ = Label(QStringLiteral("将删除其他解压文件"));
    mediaWarning_->setParent(organizeMedia_);
    mediaWarning_->setObjectName("mediaWarning");
    mediaWarning_->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto* warning = new QHBoxLayout(organizeMedia_);
    warning->setContentsMargins(organizeMedia_->fontMetrics().horizontalAdvance(organizeMedia_->text()) + 14,0,42,0);
    warning->addWidget(mediaWarning_);
    form->addSpacing(2);
    form->addWidget(choices);

    connect(extractPassword_, &QLineEdit::textEdited, this, [this](const QString& text) {
        controller_.extractPassword = text;
        syncCurrentPassword();
    });
    connect(extractMode_, &QTabBar::currentChanged, this, [this](int index) {
        if (synchronizing_) return;
        controller_.subfolder = index == 0;
        controller_.notifyOptions();
    });
    auto setting = [this](QCheckBox* toggle, bool& setting) {
        connect(toggle, &QCheckBox::toggled, this, [this, &setting](bool enabled) {
            if (synchronizing_) return;
            setting = enabled;
            controller_.savePreferences();
            controller_.notifyOptions();
        });
    };
    setting(autoNested_,controller_.autoNested);
    setting(organizeMedia_,controller_.organizeMedia);
    return pane;
}

QWidget* ArchiveWindow::makeCompressOptions() {
    auto* pane = new QWidget;
    auto* form = Form(pane);
    archiveName_ = new ArchiveNameEdit;
    Field(form, QStringLiteral("压缩包名称"), archiveName_, 34);
    compressDestination_ = makeDestination(true);
    Field(form, QStringLiteral("保存位置"), compressDestination_, 34);
    auto pair = [form](const QString& text, QWidget* control) {
        auto* layout = new QHBoxLayout;
        layout->setSpacing(12);
        auto* name = Label(text);
        name->setBuddy(control);
        control->setAccessibleName(text);
        control->setFixedHeight(34);
        layout->addWidget(name, 35);
        layout->addWidget(control, 65);
        form->addLayout(layout);
    };
    format_ = Segments("archiveFormat", {QStringLiteral("7z"), QStringLiteral("ZIP")});
    level_ = Segments("compressionLevel", {QStringLiteral("快速"), QStringLiteral("标准"), QStringLiteral("极限")});
    StretchSegments(format_, 34);
    StretchSegments(level_, 34);
    pair(QStringLiteral("压缩格式"), format_);
    pair(QStringLiteral("压缩级别"), level_);
    volume_ = new ComboBox;
    volume_->setObjectName("volumeSize");
    volume_->setEditable(true);
    volume_->addItems({QStringLiteral("不分卷"), "100M", "1G", "4G"});
    volume_->lineEdit()->setPlaceholderText(volume_->itemText(0));
    pair(QStringLiteral("分卷大小"), volume_);
    volume_->setToolTip(QStringLiteral("例如 100M、1G，纯数字按 MB"));
    compressPassword_ = PasswordField("compressPassword", QStringLiteral("不加密"));
    pair(QStringLiteral("加密密码"), compressPassword_);
    connect(archiveName_, &QLineEdit::textEdited, this, [this](const QString& text) { controller_.archiveName = text; controller_.notifyOptions(); });
    connect(compressPassword_, &QLineEdit::textEdited, this, [this](const QString& text) { controller_.compressPassword = text; controller_.notifyOptions(); });
    connect(volume_, &QComboBox::currentTextChanged, this, [this](const QString& text) { controller_.volumeSize = text == volume_->itemText(0) ? QString{} : text; controller_.notifyOptions(); });
    connect(format_, &QTabBar::currentChanged, this, [this](int index) { if (synchronizing_) return; controller_.compression.format = index ? L"zip" : L"7z"; controller_.notifyOptions(); });
    connect(level_, &QTabBar::currentChanged, this, [this](int index) { if (synchronizing_) return; controller_.compression.level = index == 0 ? 1 : index == 1 ? 5 : 9; controller_.notifyOptions(); });
    return pane;
}

QWidget* ArchiveWindow::makeTasksPage() {
    QVBoxLayout* layout; auto* page = Page(layout, "tasksPage");
    layout->setSpacing(12);
    progressCard_ = Card();
    auto* body = static_cast<QVBoxLayout*>(progressCard_->layout());
    body->setContentsMargins(14, 15, 14, 15);
    body->setSpacing(12);
    auto* header = new QHBoxLayout;
    progressIcon_ = new QLabel;
    header->addWidget(progressIcon_);
    taskState_ = Label({}, false, true);
    taskState_->setObjectName("taskState");
    taskState_->setWordWrap(true);
    percent_ = Label({}, false, true);
    percent_->setObjectName("taskPercent");
    header->addWidget(taskState_, 1);
    header->addWidget(percent_);
    body->addLayout(header);
    activeItem_ = new PathLabel;
    body->addWidget(activeItem_);
    progress_ = new QProgressBar;
    progress_->setObjectName("taskProgress");
    progress_->setTextVisible(false);
    progress_->setFixedHeight(6);
    body->addWidget(progress_);
    auto* metrics = new QHBoxLayout;
    processed_ = Label({}, true);
    speed_ = Label({}, true);
    metrics->addWidget(processed_, 1);
    metrics->addWidget(speed_);
    body->addLayout(metrics);
    chart_ = new SpeedChart(controller_);
    body->addWidget(chart_);
    auto* actions = new QHBoxLayout;
    pause_ = Button(QStringLiteral("暂停"), "pauseTask");
    cancel_ = Button(QStringLiteral("取消"), "cancelTask");
    cancel_->setIcon(icons::line(icons::Close));
    eta_ = Label({}, true);
    actions->addWidget(pause_); actions->addWidget(cancel_);
    actions->addStretch(); actions->addWidget(eta_);
    body->addLayout(actions);
    layout->addWidget(progressCard_);

    resultCard_ = Card();
    auto* result = static_cast<QVBoxLayout*>(resultCard_->layout());
    result->setContentsMargins(14,15,14,15);
    result->setSpacing(12);
    resultTitle_ = Label({}, false, true);
    resultSummary_ = Label({}, true);
    resultSummary_->setWordWrap(true);
    outputPath_ = new PathLabel;
    auto* resultHeader = new QHBoxLayout;
    resultIcon_ = new QLabel;
    resultPercent_ = Label(QStringLiteral("100%"), false, true);
    resultPercent_->setObjectName("resultPercent");
    resultHeader->addWidget(resultIcon_);
    resultHeader->addWidget(resultTitle_, 1);
    resultHeader->addWidget(resultPercent_);
    result->addLayout(resultHeader);
    result->addWidget(resultSummary_);
    result->addWidget(outputPath_);
    openOutput_ = Button(QStringLiteral("打开文件夹"), "openOutput", true);
    openOutput_->setIcon(icons::line(icons::Folder, icons::Ink::White));
    auto* finishActions = new QHBoxLayout;
    finishActions->addWidget(openOutput_);
    backToInputs_ = Button(QStringLiteral("返回解压"), "returnToInputs");
    finishActions->addWidget(backToInputs_);
    finishActions->addStretch();
    result->addLayout(finishActions);
    connect(backToInputs_, &QPushButton::clicked, this, [this] {
        navigate(controller_.lastOperation() == ArchiveController::Operation::Compress ? "compress" : "extract");
    });
    layout->addWidget(resultCard_);

    emptyTasks_ = new QWidget;
    auto* empty = Form(emptyTasks_, 14);
    empty->addStretch(2);
    auto* symbol = new QLabel;
    symbol->setPixmap(icons::line(icons::Tasks).pixmap(QSize(38,38),devicePixelRatioF()));
    symbol->setObjectName("emptyTasksIcon");
    empty->addWidget(symbol,0,Qt::AlignCenter);
    empty->addWidget(Label(QStringLiteral("暂无任务"),true),0,Qt::AlignCenter);
    auto* back = Button(QStringLiteral("返回解压"),"emptyBack");
    connect(back, &QPushButton::clicked, this, [this] { navigate("extract"); });
    empty->addWidget(back,0,Qt::AlignCenter);
    empty->addStretch(3);
    layout->addWidget(emptyTasks_,1);

    auto* toolbar = new QHBoxLayout;
    historyTitle_ = Label(QStringLiteral("任务记录"), false, true);
    toolbar->addWidget(historyTitle_);
    taskFilter_ = Segments("taskFilter", {QStringLiteral("全部"), QStringLiteral("成功"), QStringLiteral("失败")});
    taskFilter_->setAccessibleName(QStringLiteral("按任务结果筛选"));
    toolbar->addWidget(taskFilter_);
    toolbar->addStretch();
    clearHistory_ = Button(QStringLiteral("清除记录"), "clearHistory");
    clearHistory_->setProperty("flatAction", true);
    clearHistory_->setIcon(icons::line(icons::Trash));
    toolbar->addWidget(clearHistory_);
    layout->addLayout(toolbar);
    connect(taskFilter_, &QTabBar::currentChanged, this, [this] { refreshTasks(); });
    connect(openOutput_, &QPushButton::clicked, this, &ArchiveWindow::openOutput);
    auto* card = new QFrame; card->setProperty("statModule", true);
    auto* rows = new QVBoxLayout(card); rows->setContentsMargins(1, 1, 1, 1);
    card->setMinimumHeight(70);
    card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    taskQueue_ = new QStackedWidget;
    taskQueue_->addWidget(Empty(QStringLiteral("暂无任务")));
    tasks_ = new RoundedArchiveList; tasks_->setObjectName(QStringLiteral("taskList")); tasks_->setItemDelegate(new TaskDelegate(tasks_, &controller_));
    tasks_->setFrameShape(QFrame::NoFrame);
    tasks_->setUniformItemSizes(true);
    tasks_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tasks_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    taskQueue_->addWidget(tasks_); rows->addWidget(taskQueue_); layout->addWidget(card, 1);
    historySpace_ = new QWidget;
    layout->addWidget(historySpace_, 1);
    taskQueue_->addWidget(Empty(QStringLiteral("暂无成功记录")));
    taskQueue_->addWidget(Empty(QStringLiteral("暂无失败记录")));
    connect(tasks_, &QListWidget::itemActivated, this, [this] { openOutput(); });
    connect(tasks_, &QListWidget::currentRowChanged, this, &ArchiveWindow::syncOutputAction);
    connect(clearHistory_, &QPushButton::clicked, &controller_, &ArchiveController::clearTaskHistory);
    connect(pause_, &QPushButton::clicked, &controller_, &ArchiveController::togglePause);
    connect(cancel_, &QPushButton::clicked, this, [this] {
        if (controller_.scanningInputs()) controller_.cancel();
        else if (controller_.busy() && !controller_.cancelling()) showOverlay(OverlayKind::Cancel);
    });
    return page;
}

QWidget* ArchiveWindow::makePasswordsPage() {
    QVBoxLayout* layout; auto* page = Page(layout, "passwordsPage");
    layout->addWidget(makePasswordEntry());
    passwordSummary_ = Label({}, true); passwordSummary_->setObjectName(QStringLiteral("passwordSummary"));
    layout->addWidget(passwordSummary_);
    passwordError_ = Label({}); passwordError_->setWordWrap(true); passwordError_->setObjectName("passwordError");
    passwordError_->hide(); layout->addWidget(passwordError_);

    auto* listCard = new QFrame; listCard->setProperty("statModule", true);
    auto* listLayout = new QVBoxLayout(listCard); listLayout->setContentsMargins(1, 1, 1, 1);
    passwordQueue_ = new QStackedWidget; passwordQueue_->setMinimumHeight(132);
    passwordQueue_->addWidget(Empty(QStringLiteral("暂无保存的密码")));
    passwordLists_ = new RoundedArchiveList; passwordLists_->setObjectName(QStringLiteral("passwordLists"));
    passwordLists_->setAccessibleName(QStringLiteral("密码列表，双击编辑，勾选启用"));
    passwordLists_->setFrameShape(QFrame::NoFrame); passwordLists_->setUniformItemSizes(true);
    passwordLists_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); passwordLists_->setTextElideMode(Qt::ElideMiddle);
    passwordLists_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    passwordLists_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    passwordQueue_->addWidget(passwordLists_); listLayout->addWidget(passwordQueue_); layout->addWidget(listCard);
    auto* noMatches = Empty(QStringLiteral("没有匹配的密码"));
    noMatches->setObjectName(QStringLiteral("passwordsNoResults")); passwordQueue_->addWidget(noMatches);
    auto* actions = new QHBoxLayout;
    usePassword_ = Button(QStringLiteral("本次使用"), "usePassword", true);
    actions->addWidget(usePassword_);
    connect(usePassword_, &QPushButton::clicked, this, [this] {
        const auto selected = passwordLists_->selectedItems();
        if (selected.size() != 1 || selected.first()->isHidden()) return;
        auto* item = selected.first();
        controller_.extractPassword = item->data(PasswordValue).toString();
        controller_.notifyOptions();
        navigate("extract");
    });
    editPassword_ = Button(QStringLiteral("编辑"), "editPasswords");
    removePassword_ = Button(QStringLiteral("删除"), "removePasswords");
    actions->addWidget(editPassword_); actions->addWidget(removePassword_); actions->addStretch();
    actions->addWidget(Label(QStringLiteral("勾选启用"), true)); layout->addLayout(actions);

    auto* options = Card();
    autoPasswords_ = Segments("autoPasswords", {QStringLiteral("关闭"), QStringLiteral("开启")});
    autoPasswords_->setAccessibleName(QStringLiteral("自动尝试密码"));
    Row(options, QStringLiteral("自动尝试密码"), {}, autoPasswords_, true);
    autoPasswords_->setToolTip(QStringLiteral("解压和检测时尝试列表中勾选的密码，本次密码优先"));
    layout->addWidget(options); layout->addStretch();
    editable_ << options << passwordLists_;
    connect(editPassword_, &QPushButton::clicked, this, [this] {
        if (!controller_.busy() && passwordLists_->currentItem()) passwordLists_->editItem(passwordLists_->currentItem());
    });
    connect(removePassword_, &QPushButton::clicked, this, &ArchiveWindow::removeSelectedPasswords);
    auto* remove = new QShortcut(QKeySequence(Qt::Key_Delete), passwordLists_); remove->setContext(Qt::WidgetShortcut);
    connect(remove, &QShortcut::activated, this, &ArchiveWindow::removeSelectedPasswords);
    connect(passwordLists_, &QListWidget::itemSelectionChanged, this, &ArchiveWindow::syncPasswordActions);
    connect(passwordLists_, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        const auto original = item->data(PasswordValue).toString(), replacement = item->text();
        const bool enabled = item->checkState() == Qt::Checked;
        // Close the inline editor before a controller notification rebuilds the list.
        QTimer::singleShot(0, this, [this, original, replacement, enabled] {
            const bool saved = original == replacement ? controller_.setPasswordEnabled(original, enabled)
                : controller_.editPassword(original, replacement);
            if (!saved) refreshPasswords();
        });
    });
    connect(autoPasswords_, &QTabBar::currentChanged, this, [this](int index) {
        if (synchronizing_) return;
        controller_.autoPasswords = index == 1; controller_.savePreferences(); controller_.notifyOptions();
    });
    return page;
}

void ArchiveWindow::syncCurrentPassword() {
    const auto current = extractPassword_->text();
    const bool saved = !current.isEmpty() && controller_.passwordLibrary().enabledPasswords().contains(current);
    saveCurrentPassword_->setVisible(!current.isEmpty());
    saveCurrentPassword_->setEnabled(!current.isEmpty() && !saved);
    saveCurrentPassword_->setText(saved ? QStringLiteral("已保存") : QStringLiteral("存入密码库"));
    saveCurrentPassword_->setAccessibleName(saveCurrentPassword_->text());
}

void ArchiveWindow::syncPasswordActions() {
    const auto selected = passwordLists_->selectedItems();
    const bool idle = !controller_.busy();
    usePassword_->setEnabled(idle && selected.size() == 1 && !selected.first()->isHidden());
    editPassword_->setEnabled(idle && selected.size() == 1 && !selected.first()->isHidden());
    removePassword_->setEnabled(idle && std::any_of(selected.begin(), selected.end(), [](const auto* item) { return !item->isHidden(); }));
}

void ArchiveWindow::refreshPasswords() {
    syncCurrentPassword();
    const auto selectedValue = passwordLists_->currentItem() ? passwordLists_->currentItem()->text() : QString{};
    const int previousRow = passwordLists_->currentRow();
    const QSignalBlocker blocker(passwordLists_); passwordLists_->clear();
    int selected = -1;
    const auto& library = controller_.passwordLibrary();
    for (const auto& entry : library.uniquePasswords()) {
        auto* item = new QListWidgetItem(entry.value, passwordLists_);
        item->setFlags(item->flags() | Qt::ItemIsEditable | Qt::ItemIsUserCheckable);
        item->setCheckState(entry.enabled ? Qt::Checked : Qt::Unchecked);
        item->setSizeHint(QSize(200, PasswordRowHeight));
        item->setData(PasswordValue, entry.value); item->setData(SearchText, entry.value);
        item->setToolTip(QStringLiteral("<pre>%1</pre>").arg(entry.value.toHtmlEscaped()));
        item->setData(Qt::AccessibleDescriptionRole, entry.enabled ? QStringLiteral("已启用") : QStringLiteral("已停用"));
        if (entry.value == selectedValue) selected = passwordLists_->count() - 1;
    }
    if (selected < 0 && passwordLists_->count()) selected = std::clamp(previousRow, 0, passwordLists_->count() - 1);
    passwordLists_->setCurrentRow(selected);
    passwordQueue_->setCurrentIndex(passwordLists_->count() ? 1 : 0);
    const int height = passwordLists_->count() ? std::max(132, std::min(passwordLists_->count(), 6) * PasswordRowHeight) : 132;
    passwordQueue_->setFixedHeight(height); passwordQueue_->parentWidget()->setFixedHeight(height + 2);
    passwordSummary_->setText(QStringLiteral("共 %1 个密码 · 已启用 %2 个").arg(library.uniquePasswords().size()).arg(library.enabledPasswords().size()));
    passwordError_->setText(controller_.passwordLibraryError()); passwordError_->setVisible(!controller_.passwordLibraryError().isEmpty());
    if (page_ == "passwords") filterSettings();
    syncPasswordActions();
}

void ArchiveWindow::removeSelectedPasswords() {
    if (controller_.busy()) return;
    QStringList values;
    for (const auto* item : passwordLists_->selectedItems()) if (!item->isHidden()) values.append(item->data(PasswordValue).toString());
    controller_.removePasswords(values);
}

void ArchiveWindow::importPasswords() {
    if (controller_.busy()) return;
    QScopedValueRollback<bool> modal(dialogOpen_, true);
    const auto files = QFileDialog::getOpenFileNames(this, QStringLiteral("导入密码"), {}, QStringLiteral("密码文本 (*.txt *.lst *.list *.dic);;所有文件 (*)"));
    if (files.isEmpty()) return;
    int imported = 0; QString lastError;
    for (const auto& file : files) {
        if (controller_.importPasswords(file)) ++imported;
        else lastError = controller_.status();
    }
    controller_.setStatus(lastError.isEmpty() ? QStringLiteral("已导入 %1 个密码文件，重复密码已合并").arg(imported)
        : QStringLiteral("已导入 %1 个文件，%2 个失败：%3").arg(imported).arg(files.size() - imported).arg(lastError));
    raise(); activateWindow();
}

QWidget* ArchiveWindow::makeSettingsPage(bool about) {
    QVBoxLayout* layout; auto* page = Page(layout, about ? "aboutPage" : "settingsPage");
    auto* card = Card();
    if (about) {
        Row(card, QStringLiteral("NestZip"), {}, Label('v' + controller_.updates().currentVersion(), true));
        Row(card, QStringLiteral("压缩引擎"), {}, Label(QStringLiteral("7-Zip"), true));
        Row(card, QStringLiteral("压缩格式"), {}, Label(QStringLiteral("7z / ZIP"), true), true);
    } else {
        hideOnBlur_ = new desktop::Switch("hideOnBlur");
        Row(card, QStringLiteral("点击外部收起"), {}, hideOnBlur_);
        animations_ = new desktop::Switch("animations");
        Row(card, QStringLiteral("界面动效"), {}, animations_);
        auto* passwords = Button(QStringLiteral("管理…"), "managePasswordLists");
        Row(card, QStringLiteral("密码列表"), {}, passwords, true);
#ifdef Q_OS_MACOS
        passwords->setToolTip(QStringLiteral("密码库由 macOS 钥匙串保护"));
#else
        passwords->setToolTip(QStringLiteral("密码库由当前 Windows 账户保护"));
#endif
        connect(passwords, &QPushButton::clicked, this, [this] { navigate(QStringLiteral("passwords")); });
        connect(hideOnBlur_, &QCheckBox::toggled, this, [this](bool checked) {
            if (synchronizing_) return;
            controller_.hideOnBlur = checked;
            controller_.savePreferences();
        });
        connect(animations_, &QCheckBox::toggled, this, [this](bool checked) {
            if (synchronizing_) return;
            desktop::motion::enabled = controller_.animations = checked;
            controller_.savePreferences();
        });
    }
    layout->addWidget(card);
    if (about) {
        auto* updates = Card();
        auto* actions = new QWidget;
        auto* buttons = new QHBoxLayout(actions); buttons->setContentsMargins(0, 0, 0, 0); buttons->setSpacing(8);
        checkUpdate_ = Button(QStringLiteral("检查更新"), "checkUpdate"); downloadUpdate_ = Button(QStringLiteral("下载更新"), "downloadUpdate");
        installUpdate_ = Button(QStringLiteral("安装并重启"), "installUpdate", true); cancelUpdate_ = Button(QStringLiteral("取消"), "cancelUpdate");
        buttons->addWidget(checkUpdate_); buttons->addWidget(downloadUpdate_); buttons->addWidget(installUpdate_); buttons->addWidget(cancelUpdate_);
        auto* updateRow = Row(updates, QStringLiteral("在线更新"), controller_.updates().status(), actions);
        updateRow->setProperty("searchText", QStringLiteral("在线更新 检查更新 下载更新 安装并重启"));
        for (auto* label : updateRow->findChildren<QLabel*>()) if (label->property("settingDescription").toBool()) updateStatus_ = label;
        updateStatus_->setObjectName("updateStatus");
        auto& manager = controller_.updates();
        openNotes_ = Button(QStringLiteral("打开"), "showReleaseNotes");
        Row(updates, QStringLiteral("更新内容"), QStringLiteral("上次更新以来的改动和历史版本"), openNotes_);
        const auto pick = [this, updates](const char* name, const QString& title, const QStringList& texts,
                                          const QStringList& values, auto apply) {
            auto* combo = new ComboBox;
            combo->setObjectName(QString::fromLatin1(name));
            combo->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
            for (int i = 0; i < texts.size(); ++i) combo->addItem(texts[i], values[i]);
            Row(updates, title, {}, combo);
            connect(combo, &QComboBox::currentIndexChanged, this, [this, combo, apply] {
                if (!synchronizing_) apply(controller_.updates(), combo->currentData().toString());
            });
            return combo;
        };
        notesWhen_ = pick("showNotesWhen", "何时显示更新内容", {"更新前", "更新后", "关闭"}, {"before", "after", "off"},
            [](UpdateManager& m, const QString& value) { m.setNotesWhen(value); });
        const auto toggle = [this, updates](const char* name, const QString& title, const QString& description, auto setter, bool last = false) {
            auto* bar = Segments(name, {QStringLiteral("关闭"), QStringLiteral("开启")});
            Row(updates, title, description, bar, last);
            connect(bar, &QTabBar::currentChanged, this, [this, setter](int index) {
                if (!synchronizing_) (controller_.updates().*setter)(index == 1);
            });
            return bar;
        };
        showBadge_ = toggle("showUpdateBadge", "顶栏更新按钮", "有新版时在顶栏显示", &UpdateManager::setShowBadge);
        autoUpdate_ = toggle("autoCheckUpdates", "自动检查更新", "启动后及指定间隔检查新版本", &UpdateManager::setAutoCheck);
        interval_ = pick("checkInterval", "检查间隔", {"30 分钟", "1 小时", "6 小时", "24 小时"}, {"30", "60", "360", "1440"},
            [](UpdateManager& m, const QString& value) { m.setIntervalMinutes(value.toInt()); });
        channel_ = pick("updateChannel", "更新渠道", {"每个版本", "每日版", "稳定版"}, {"every", "daily", "stable"},
            [](UpdateManager& m, const QString& value) { m.setChannel(value); });
        channel_->setToolTip(QStringLiteral("每日版每天选取一次。稳定版每周选取已发布至少三天的正式版本。"));
        autoDownload_ = toggle("autoDownloadUpdate", "自动下载更新", "后台每 24 小时最多下载一次",
                               &UpdateManager::setAutoDownload);
        auto silentHint = QStringLiteral("收起窗口且空闲时自动安装并重启，也可在退出时安装");
        if (!manager.supportsSilentInstall()) {
#ifdef Q_OS_MACOS
            silentHint = QStringLiteral("请将发行版拖到可写的应用程序目录");
#else
            silentHint = QStringLiteral("请使用当前用户安装版或可写目录中的便携版");
#endif
        }
        silentUpdate_ = toggle("silentUpdate", "静默更新", silentHint, &UpdateManager::setSilentInstall, true);
        layout->addWidget(updates);
        connect(checkUpdate_, &QPushButton::clicked, &manager, &UpdateManager::check);
        connect(cancelUpdate_, &QPushButton::clicked, &manager, &UpdateManager::cancel);
        connect(openNotes_, &QPushButton::clicked, this, [this] { openUpdateNotes(NotesMode::Preview); });
        connect(downloadUpdate_, &QPushButton::clicked, this, [this] {
            if (controller_.updates().notesWhen() == "before") openUpdateNotes(NotesMode::Download);
            else controller_.updates().download();
        });
        connect(installUpdate_, &QPushButton::clicked, this, [this] {
            if (controller_.updates().notesWhen() == "before") openUpdateNotes(NotesMode::Install);
            else if (QMessageBox::question(this, installUpdate_->text(),
                QStringLiteral("确认%1 v%2？").arg(installUpdate_->text(), controller_.updates().release().version),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes)
                controller_.installUpdate();
        });
    }
    if (!about) {
        auto* actions = new QHBoxLayout; actions->addStretch(); auto* quit = Button(QStringLiteral("退出应用"), "quitApplication"); actions->addWidget(quit); layout->addLayout(actions);
        connect(quit, &QPushButton::clicked, &controller_, &ArchiveController::requestQuit);
    }
    auto* empty = Label(QStringLiteral("没有匹配的设置"), true);
    empty->setObjectName(QStringLiteral("settingsNoResults")); empty->hide(); layout->addWidget(empty);
    layout->addStretch(); return page;
}

bool ArchiveWindow::overlayOpen() const { return overlay_ && !overlay_->isHidden(); }
void ArchiveWindow::showOverlay(OverlayKind kind) {
    if (overlayOpen()) return;
    concealPasswords();
    overlay_ = new desktop::TrayOverlay(kind, controller_, this);
    connect(overlay_, &desktop::TrayOverlay::navigate, this, &ArchiveWindow::navigate);
    overlay_->present();
}
void ArchiveWindow::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (overlayOpen()) overlay_->setGeometry(rect());
}
bool ArchiveWindow::focusNextPrevChild(bool forward) {
    if (overlayOpen()) return overlay_->moveFocus(forward);
    return QWidget::focusNextPrevChild(forward);
}
void ArchiveWindow::navigate(const QString& requested) {
    if (overlayOpen()) overlay_->dismiss();
    const QString page = requested == "settings" ? QStringLiteral("general") : requested;
    const QStringList pages{"extract", "compress", "tasks", "general", "about", "passwords"};
    const int index = pages.indexOf(page); if (index < 0) return;
    if ((page_ == "passwords") != (page == "passwords")) shell_->search->clear();
    const int from = shell_->pages->currentIndex();
    const bool transition = page_ != page && isVisible() && desktop::motion::enabled;
    if (page_ != page) concealPasswords();
    page_ = page;
    syncStartButtons();
    shell_->Select(page);
    shell_->pages->setCurrentIndex(index);
    shell_->search->setPlaceholderText(page == "passwords" ? QStringLiteral("查找密码") : QStringLiteral("查找设置"));
    shell_->search->setAccessibleName(shell_->search->placeholderText());
    syncStatus();
    if (page_ == "tasks") syncProgress();
    filterSettings();
    if (transition) {
        auto* pageWidget = shell_->pages->currentWidget();
        auto* fade = new QGraphicsOpacityEffect(pageWidget);
        pageWidget->setGraphicsEffect(fade);
        auto* animation = new QPropertyAnimation(fade, "opacity", fade);
        animation->setStartValue(.55);
        animation->setEndValue(1.);
        animation->setDuration(220);
        auto* slide = new QPropertyAnimation(pageWidget, "pos", fade);
        slide->setDuration(220);
        slide->setEasingCurve(desktop::motion::Ease());
        slide->setStartValue(QPoint(from < index ? 10 : -10, 0));
        slide->setEndValue(QPoint(0,0));
        slide->start(QAbstractAnimation::DeleteWhenStopped);
        animation->setEasingCurve(desktop::motion::Ease());
        connect(animation, &QPropertyAnimation::finished, fade, [fade] { fade->setEnabled(false); });
        animation->start(QAbstractAnimation::DeleteWhenStopped);
    }
}
QWidget* ArchiveWindow::pageWidget(int index) const { return shell_->pages->widget(index); }
void ArchiveWindow::pickFiles(bool folder) {
    if (controller_.busy()) return;
    QScopedValueRollback<bool> modal(dialogOpen_, true);
    QStringList paths;
    if (folder) {
        auto path = QFileDialog::getExistingDirectory(this, QStringLiteral("添加文件夹")); if (!path.isEmpty()) paths.append(path);
    } else paths = QFileDialog::getOpenFileNames(this, page_ == "compress" ? QStringLiteral("添加文件") : QStringLiteral("添加文件 · 自动识别并整理"), {}, QStringLiteral("所有文件 (*)"));
    if (paths.isEmpty()) return;
    controller_.queuePaths(paths, page_ == "compress");
    raise(); activateWindow();
}
void ArchiveWindow::pickDestination(bool compression) {
    QScopedValueRollback<bool> modal(dialogOpen_, true);
    auto& destination = compression ? controller_.compressDestination : controller_.extractDestination;
    auto path = QFileDialog::getExistingDirectory(this, QStringLiteral("选择保存位置"), destination);
    if (!path.isEmpty()) { destination = QDir::toNativeSeparators(path); controller_.notifyOptions(); }
    raise(); activateWindow();
}
void ArchiveWindow::refreshQueues() {
    const int archiveRow = archives_->currentRow(), sourceRow = sources_->currentRow();
    const QSignalBlocker archiveSignals(archives_), sourceSignals(sources_);
    archives_->clear();
    QSet<QString> associated;
    for (const auto& path : controller_.associatedInputFiles) associated.insert(path.toCaseFolded());
    for (const auto& plan : controller_.archives) {
        QString format = plan.format == L"rar5" ? QStringLiteral("rar") : Q(plan.format);
        QString detail; QColor ink = QColor(theme::colors.muted);
        if (!associated.isEmpty() && associated.contains(Q(plan.input).toCaseFolded())) { detail = QStringLiteral("已关联为内层 ZIP 分卷，随主包统一处理"); format = QStringLiteral("卷"); }
        else if (!plan.error.empty()) { detail = Q(plan.error); ink = QColor(theme::colors.error); }
        else {
            detail = Q(FormatBytes(plan.size)) + " · " + (plan.split ? QStringLiteral("%1 卷 · 已归组").arg(plan.volumes.size()) : QStringLiteral("已识别 %1").arg(format));
            if (plan.needsRename) { detail += QStringLiteral(" · 建议修正为 .%1").arg(format); ink = QColor(theme::colors.amber); }
            else detail += QStringLiteral(" · 待校验");
        }
        const auto note = plan.needsRename && plan.error.empty()
            ? QStringLiteral("建议修正为 .%1").arg(format) : Q(plan.error);
        const auto compact = plan.split ? QStringLiteral("%1 卷 · ").arg(plan.volumes.size()) : QString{};
        AddItem(archives_, QFileInfo(Q(plan.input)).fileName(), detail, compact + displaySize(plan.size), ink, Q(plan.input), note);
    }
    for (const auto& group : controller_.mediaInputs) {
        AddItem(archives_, group.name, QStringLiteral("%1 个媒体文件 · 复制、校验并分类").arg(group.files.size()), displaySize(group.bytes), QColor(theme::colors.muted), group.directory, {}, true);
    }
    int kept = 0;
    while (kept < sources_->count() && kept < controller_.sources.size() &&
           sources_->item(kept)->data(Path).toString() == controller_.sources[kept]) ++kept;
    while (sources_->count() > kept) delete sources_->takeItem(sources_->count() - 1);
    for (auto i = kept; i < controller_.sources.size(); ++i) {
        const auto& path = controller_.sources[i];
        QFileInfo file(path);
        const bool directory = file.isDir();
        AddItem(sources_, file.fileName(), QDir::toNativeSeparators(file.absolutePath()),
            directory ? QStringLiteral("文件夹") : displaySize(std::max<qint64>(0, file.size())), QColor(theme::colors.muted), path, {}, directory);
        sources_->item(i)->setData(SourceSize, directory ? -1 : file.size());
    }
    archives_->setCurrentRow(std::min(std::max(0, archiveRow), archives_->count() - 1));
    sources_->setCurrentRow(std::min(std::max(0, sourceRow), sources_->count() - 1));
    QStringList summary;
    uint64_t bytes = 0;
    bool attention = false;
    for (const auto& plan : controller_.archives) {
        bytes += plan.size;
        attention |= !plan.error.empty() || plan.needsRename;
    }
    for (const auto& group : controller_.mediaInputs) bytes += group.bytes;
    if (!controller_.archives.empty()) summary << QStringLiteral("压缩包 %1 组").arg(controller_.archives.size());
    if (!controller_.mediaInputs.isEmpty()) summary << QStringLiteral("媒体 %1 组").arg(controller_.mediaInputs.size());
    QString detail = archives_->count() ? QStringLiteral("共 ") + displaySize(bytes) : QString{};
    if (!controller_.ignoredInputFiles.isEmpty()) {
        const auto ignored = QStringLiteral("已忽略 %1 项").arg(controller_.ignoredInputFiles.size());
        summary << ignored;
        if (!detail.isEmpty()) detail += QStringLiteral(" · ");
        detail += ignored;
    }
    archiveQueue_->setSummary(detail, summary.join(QStringLiteral(" · ")), !controller_.ignoredInputFiles.isEmpty());
    if (attention) archiveQueue_->expand(true);
    uint64_t sourceBytes = 0;
    int directories = 0;
    for (int i = 0; i < sources_->count(); ++i) {
        const auto bytes = sources_->item(i)->data(SourceSize).toLongLong();
        if (bytes < 0) ++directories;
        else sourceBytes += static_cast<uint64_t>(bytes);
    }
    sourceQueue_->setSummary(directories ? QStringLiteral("含 %1 个文件夹").arg(directories)
                                        : QStringLiteral("共 ") + displaySize(sourceBytes), {}, false);
    syncQueueActions();
}
void ArchiveWindow::refreshTasks(const QSet<int>& rows) {
    const int count = controller_.taskCount();
    if (count <= 1 && taskFilter_->currentIndex() != 0) {
        const QSignalBlocker guard(taskFilter_);
        taskFilter_->setCurrentIndex(0);
    }
    const int filter = taskFilter_->currentIndex();
    const QSignalBlocker block(tasks_);
    int selected = tasks_->currentRow();
    const bool follow = selected < 0 || selected == tasks_->count() - 1 || runningRows_.contains(selected);
    int waiting = -1;
    while (tasks_->count() > count) {
        runningRows_.remove(tasks_->count() - 1);
        delete tasks_->takeItem(tasks_->count() - 1);
    }
    const int oldCount = tasks_->count();
    auto update = [&](int row) {
        const auto& task = controller_.taskAt(row);
        auto* item = tasks_->item(row);
        if (!item) item = new QListWidgetItem(tasks_);
        const bool hidden = (filter == 1 && !task.succeeded()) || (filter == 2 && !task.failed());
        if (item->isHidden() != hidden) item->setHidden(hidden);
        if (rows.isEmpty() && !tasksPending_ && row < oldCount) return;
        const auto label = ResultLabel(task, controller_);
        const auto& detail = task.failureReason.isEmpty() ? task.detail : task.failureReason;
        QString result;
        if (task.succeeded() && !task.matchedPassword.isEmpty()) {
            result = QStringLiteral("密码  ") + task.matchedPassword;
        } else if (task.failed() || task.stage == ArchiveTask::Stage::InnerFailed) {
            result = detail.isEmpty() ? QStringLiteral("未知错误") : detail;
        }
        QString name = task.name;
        if (task.depth > 1 && !task.rootInput.isEmpty()) name.prepend(QFileInfo(task.rootInput).fileName() + QStringLiteral("  ›  "));
        item->setText(name);
        item->setData(Detail, result);
        item->setData(Badge, label.text);
        item->setData(Ink, label.color);
        item->setData(Path, task.output);
        item->setData(RunningTask, task.stage == ArchiveTask::Stage::Running);
        item->setData(Qt::AccessibleDescriptionRole, label.text + ' ' + detail);
        QStringList info{task.input.isEmpty() ? task.name : task.input, label.text, task.detail, task.output};
        if (task.succeeded() && !result.isEmpty()) info.insert(2, result);
        if (!task.failureReason.isEmpty() && !task.detail.contains(task.failureReason)) info.insert(2, task.failureReason);
        if (task.depth > 1) info.prepend(task.rootInput);
        info.removeAll(QString{});
        item->setToolTip(info.join('\n'));
        if (task.stage == ArchiveTask::Stage::Running) runningRows_.insert(row);
        else runningRows_.remove(row);
        if (waiting < 0 && task.stage == ArchiveTask::Stage::Waiting) waiting = row;
    };
    if (rows.isEmpty() || tasksPending_) {
        for (int row = 0; row < oldCount; ++row) update(row);
    } else {
        for (int row : rows) if (row < oldCount) update(row);
    }
    for (int row = oldCount; row < count; ++row) update(row);
    tasksPending_ = false;
    taskFilter_->setTabText(0, QStringLiteral("全部 %1").arg(count));
    taskFilter_->setTabText(1, QStringLiteral("成功 %1").arg(controller_.successes()));
    taskFilter_->setTabText(2, QStringLiteral("失败 %1").arg(controller_.failures()));
    const int visible = filter == 1 ? controller_.successes() : filter == 2 ? controller_.failures() : count;
    if (!visible) selected = -1;
    else if (follow || selected >= count || tasks_->item(selected)->isHidden()) {
        selected = count - 1;
        if (filter) {
            while (selected >= 0 && tasks_->item(selected)->isHidden()) --selected;
        } else if (!runningRows_.isEmpty()) selected = *std::min_element(runningRows_.begin(), runningRows_.end());
        else if (waiting >= 0) selected = waiting;
    }
    if (tasks_->currentRow() != selected) {
        tasks_->setCurrentRow(selected);
        // The list can shrink after the first result makes the history actions visible.
        QTimer::singleShot(0, tasks_, [this] {
            if (auto* item = tasks_->currentItem()) tasks_->scrollToItem(item);
        });
    }
    historyTitle_->setVisible(count == 1);
    taskFilter_->setVisible(count > 1);
    auto* listCard = taskQueue_->parentWidget();
    listCard->setVisible(count > 0);
    const bool shortList = visible <= 6;
    const int cardHeight = visible ? visible * TaskRowHeight + 4 : 74;
    listCard->setMinimumHeight(shortList ? cardHeight : 70);
    listCard->setMaximumHeight(shortList ? cardHeight : QWIDGETSIZE_MAX);
    historySpace_->setVisible(shortList && (count || controller_.busy()));
    emptyTasks_->setVisible(count == 0 && !controller_.busy());
    taskQueue_->setCurrentIndex(visible ? 1 : filter ? filter + 1 : 0);
    syncOutputAction();
}
void ArchiveWindow::syncOptions() {
    QScopedValueRollback<bool> syncing(synchronizing_, true);
    auto choice = [](QTabBar* tabs, bool checked) { tabs->setCurrentIndex(checked ? 1 : 0); };
    auto text = [](QLineEdit* edit, const QString& value) { if (edit->text() != value) { QSignalBlocker block(edit); edit->setText(value); } };
    text(extractDestination_, controller_.extractDestination); text(compressDestination_, controller_.compressDestination);
    text(extractPassword_, controller_.extractPassword); text(compressPassword_, controller_.compressPassword); text(archiveName_, controller_.archiveName);
    if (volume_->currentText() != controller_.volumeSize) {
        QSignalBlocker block(volume_);
        volume_->setCurrentText(controller_.volumeSize);
    }
    auto segment = [](desktop::SegmentedTabBar* tabs, int index) { if (tabs->currentIndex() != index) tabs->setCurrentIndex(index); };
    static_cast<ArchiveNameEdit*>(archiveName_)->setExtension('.' + Q(controller_.compression.format));
    segment(format_, controller_.compression.format == L"zip" ? 1 : 0);
    segment(level_, controller_.compression.level == 1 ? 0 : controller_.compression.level == 9 ? 2 : 1);
    segment(extractMode_, controller_.subfolder || controller_.organizeMedia ? 0 : 1);
    extractMode_->setEnabled(!controller_.busy() && !controller_.organizeMedia);
    hideOnBlur_->setChecked(controller_.hideOnBlur);
    animations_->setChecked(controller_.animations);
    choice(autoPasswords_, controller_.autoPasswords);
    autoNested_->setChecked(controller_.autoNested || controller_.organizeMedia);
    autoNested_->setEnabled(!controller_.busy() && !controller_.organizeMedia);
    organizeMedia_->setChecked(controller_.organizeMedia);
    mediaWarning_->setVisible(controller_.organizeMedia);
    extractMode_->setToolTip(controller_.organizeMedia ? QStringLiteral("媒体整理使用独立目录") : QStringLiteral("已有文件不会覆盖"));
    autoNested_->setToolTip(controller_.organizeMedia ? QStringLiteral("媒体整理会解压所有内层压缩包")
        : QStringLiteral("逐层解压，成功后清理中间包；原始压缩包保留"));
    extractPassword_->setPlaceholderText(controller_.autoPasswords ? QStringLiteral("自动尝试密码库") : QStringLiteral("仅用于本次解压"));
    syncCurrentPassword();
    extractPassword_->setToolTip(controller_.autoPasswords ? QStringLiteral("手动输入的密码优先") : QString{});
    syncQueueActions();
}
void ArchiveWindow::syncStartButtons() {
    const bool running = controller_.busy() && !controller_.scanningInputs();
    startRow_->setVisible(page_ == "extract" || page_ == "compress");
    viewTasks_->setVisible(running);
    extractStart_->setVisible(!running && page_ == "extract");
    compressStart_->setVisible(!running && page_ == "compress");
}
void ArchiveWindow::syncBusy() {
    syncStartButtons();
    emptyTasks_->setVisible(!controller_.busy() && !controller_.taskCount());
    if (!controller_.taskCount()) historySpace_->setVisible(controller_.busy());
    for (auto* control : editable_) control->setEnabled(!controller_.busy());
    extractMode_->setEnabled(!controller_.busy() && !controller_.organizeMedia);
    autoNested_->setEnabled(!controller_.busy() && !controller_.organizeMedia);
    syncQueueActions(); syncProgress();
    syncPasswordActions();
    syncUpdates();
    syncStatus();
    syncOutputAction();
    if (controller_.busy()) { concealPasswords(); setDropActive(false); }
    auto* tab = shell_->findChild<QPushButton*>("nav_tasks");
    tab->setProperty("running", controller_.busy());
    tab->update();
}
void ArchiveWindow::syncQueueActions() {
    if (!archives_ || !sources_) return;
    const bool idle = !controller_.busy();
    const int selected = archives_->currentRow();
    archiveQueue_->remove->setEnabled(idle && selected >= 0);
    sourceQueue_->remove->setEnabled(idle && sources_->currentRow() >= 0);
    archiveQueue_->clear->setEnabled(idle && (archives_->count() || !controller_.ignoredInputFiles.isEmpty()));
    sourceQueue_->clear->setEnabled(idle && sources_->count());
    extractStart_->setEnabled(idle && archives_->count());
    archiveQueue_->test->setEnabled(idle && archives_->count());
    compressStart_->setEnabled(idle && sources_->count() && !controller_.archiveName.trimmed().isEmpty());
    archiveQueue_->correct->setEnabled(idle && selected >= 0 && static_cast<size_t>(selected) < controller_.archives.size()
        && controller_.archives[selected].needsRename);
    archiveQueue_->refresh->setEnabled(idle && archives_->count());
}
void ArchiveWindow::syncOutputAction() {
    auto* selected = tasks_->currentItem();
    clearHistory_->setVisible(!controller_.busy() && controller_.taskCount() > 0);
    const QString path = selected ? selected->data(Path).toString() : QString{};
    const bool hasOutput = !controller_.busy() && !path.isEmpty() && QFileInfo(path).isDir();
    openOutput_->setEnabled(hasOutput);
    openOutput_->setVisible(hasOutput);
    outputPath_->setVisible(hasOutput);
    outputPath_->setToolTip(path);
    outputPath_->setText(QDir::toNativeSeparators(path));
    resultCard_->setVisible(!controller_.busy() && !controller_.batchTitle().isEmpty());
    const bool ok = controller_.batchSucceeded();
    resultIcon_->setPixmap(icons::line(ok ? icons::Ok : icons::Warning,
        ok ? icons::Ink::Success : icons::Ink::Amber).pixmap(QSize(20,20), devicePixelRatioF()));
    resultPercent_->setVisible(ok);
    const bool compressed = controller_.lastOperation() == ArchiveController::Operation::Compress;
    backToInputs_->setText(compressed ? QStringLiteral("返回压缩") : QStringLiteral("返回解压"));
    backToInputs_->setAccessibleName(backToInputs_->text());
    resultTitle_->setText(controller_.batchTitle());
    resultSummary_->setText(controller_.batchSummary());
}
void ArchiveWindow::syncStatus() {
    status_->setText(controller_.status());
    const bool message = controller_.statusKind() == ArchiveController::StatusKind::Message && !controller_.status().isEmpty();
    status_->setVisible(message && !(controller_.busy() && page_ == "tasks") && (controller_.busy() || (page_ != "general" && page_ != "about")));
    cancelScan_->setVisible(controller_.scanningInputs() && page_ != "tasks");
    cancelScan_->setEnabled(!controller_.cancelling());
}
void ArchiveWindow::showUpgradeOnce() {
    if (!isVisible() || overlayOpen() || controller_.busy() || QApplication::activeModalWidget()) return;
    if (controller_.updates().takeAutomaticNotes()) openUpdateNotes(NotesMode::Automatic);
}

void ArchiveWindow::openUpdateNotes(NotesMode mode) {
    if (QApplication::activeModalWidget()) return;
    auto& manager = controller_.updates();
    const bool automatic = mode == NotesMode::Automatic;
    const bool pending = !automatic && manager.pending();
    const auto target = pending ? "v" + manager.release().version : manager.currentTag();
    updates::NotesDialog::Options options;
    options.current = manager.currentTag();
    options.target = target;
    options.after = manager.previousTag();
    options.automatic = automatic;
    options.details = QStringLiteral("发行页");
    if (mode == NotesMode::Download) options.action = downloadUpdate_->text();
    if (mode == NotesMode::Install) options.action = installUpdate_->text();
    if (page_ == "extract") options.interests = {"extract", "archive", "解压"};
    if (page_ == "compress") options.interests = {"compress", "压缩"};
    auto* dialog = new updates::NotesDialog(options, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::ApplicationModal);
    connect(dialog, &updates::NotesDialog::quietToday, &manager, &UpdateManager::setQuietToday);
    connect(dialog, &updates::NotesDialog::detailsRequested, this, [this](const QString& tag) {
        QDesktopServices::openUrl(controller_.updates().feed().page(tag));
    });
    if (mode == NotesMode::Install || mode == NotesMode::Download) {
        const auto valid = [this, target, mode] {
            const auto& m = controller_.updates();
            if (target != "v" + m.release().version) return false;
            if (mode == NotesMode::Install) return m.state() == UpdateManager::State::Ready && !controller_.busy();
            return m.state() == UpdateManager::State::Available || m.state() == UpdateManager::State::DownloadFailed;
        };
        const auto refreshAction = [dialog, valid] {
            const bool enabled = valid();
            dialog->setActionEnabled(enabled, enabled ? QString{} : QStringLiteral("任务运行中或版本已变化，请稍后重试"));
        };
        refreshAction();
        connect(&controller_, &ArchiveController::busyChanged, dialog, refreshAction);
        connect(&manager, &UpdateManager::changed, dialog, refreshAction);
        connect(dialog, &QDialog::accepted, this, [this, valid, mode] {
            if (!valid()) return;
            if (mode == NotesMode::Install) controller_.installUpdate();
            else controller_.updates().download();
        });
    }
    updates::History fallback;
    const auto installed = manager.installedNotes();
    if (!pending && !installed.isEmpty() && installed.first().version == target) {
        dialog->setHistory(installed);
        if (automatic && updates::groupChanges(updates::selectRange(installed, options.after, target)).isEmpty()) {
            dialog->deleteLater();
            return;
        }
        dialog->show();
        return;
    }
    if (pending && !manager.release().notes.isEmpty())
        fallback.append(updates::parseMarkdown(target, manager.release().notes, {QStringLiteral("安装包说明")}));
    const auto load = [this, weak = QPointer<updates::NotesDialog>(dialog), target, automatic, fallback, installed](bool refresh) {
        auto& feed = controller_.updates().feed();
        weak->setHistory(fallback + feed.cached() + installed, QStringLiteral("正在读取更新内容…"));
        feed.notes(target, [this, weak, target, automatic, fallback, installed](updates::History items, QString error) {
            if (!weak) return;
            items += installed;
            if (!fallback.isEmpty() && (items.isEmpty() || items.first().version != target)) items.prepend(fallback.first());
            if (automatic && !weak->isVisible()) {
                const auto range = updates::selectRange(items, controller_.updates().previousTag(), target);
                if (!isVisible() || overlayOpen() || controller_.busy() || QApplication::activeModalWidget() ||
                    controller_.updates().notesWhen() == "off" || updates::groupChanges(range).isEmpty()) {
                    weak->deleteLater();
                    return;
                }
                weak->show();
            }
            const bool failed = !error.isEmpty();
            if (failed && !items.isEmpty()) error = QStringLiteral("暂时无法刷新，显示已有记录 · ") + error;
            weak->setHistory(items, error, failed);
        }, refresh);
    };
    connect(dialog, &updates::NotesDialog::retryRequested, dialog, [load] { load(true); });
    if (!automatic) dialog->show();
    load(false);
}

void ArchiveWindow::syncUpdates() {
    if (!updateStatus_) return;
    auto& update = controller_.updates();
    using State = UpdateManager::State;
    const bool pending = update.silentInstallPending();
    updateStatus_->setText(pending ? QStringLiteral("版本 %1 已校验，等待空闲或退出时安装").arg(update.release().version) : update.status());
    shell_->updateBadge->setVisible(update.pending() && update.showBadge());
    shell_->updateBadge->setText(update.state() == State::Ready ? QStringLiteral("更新就绪") :
                                 update.state() == State::Downloading ? QStringLiteral("下载中") : QStringLiteral("更新"));
    shell_->updateBadge->setToolTip(update.status());
    openNotes_->setEnabled(update.state() != State::Installing);
    checkUpdate_->setEnabled(!update.busy());
    const bool retry = update.state() == UpdateManager::State::DownloadFailed;
    checkUpdate_->setVisible(update.state() == UpdateManager::State::Idle || update.state() == UpdateManager::State::Error || retry);
#ifdef Q_OS_MACOS
    installUpdate_->setText(update.supportsSilentInstall() ? QStringLiteral("安装并重启") : QStringLiteral("打开磁盘映像"));
    installUpdate_->setAccessibleName(installUpdate_->text());
    if (!update.canDownload()) downloadUpdate_->setText(QStringLiteral("打开发行页"));
    else downloadUpdate_->setText(retry ? QStringLiteral("重新下载") : QStringLiteral("下载更新"));
#else
    downloadUpdate_->setText(retry ? QStringLiteral("重新下载") : QStringLiteral("下载更新"));
#endif
    downloadUpdate_->setVisible(update.state() == UpdateManager::State::Available || retry);
    installUpdate_->setVisible(update.state() == UpdateManager::State::Ready);
    installUpdate_->setEnabled(!controller_.busy());
    installUpdate_->setToolTip(controller_.busy() ? QStringLiteral("当前任务结束后可以安装更新") : installUpdate_->text());
    downloadUpdate_->setAccessibleName(downloadUpdate_->text());
    cancelUpdate_->setVisible(pending || update.state() == UpdateManager::State::Checking || update.state() == UpdateManager::State::Downloading);
    cancelUpdate_->setToolTip(pending ? QStringLiteral("取消此版本的静默更新") : QStringLiteral("取消"));
    const QScopedValueRollback<bool> syncing(synchronizing_, true);
    autoUpdate_->setCurrentIndex(update.autoCheck() ? 1 : 0);
    showBadge_->setCurrentIndex(update.showBadge() ? 1 : 0);
    autoDownload_->setCurrentIndex(update.autoDownload() ? 1 : 0);
    autoDownload_->setEnabled(update.autoCheck());
    silentUpdate_->setCurrentIndex(update.silentInstall() ? 1 : 0);
    silentUpdate_->setEnabled(update.supportsSilentInstall() && update.autoCheck() && update.autoDownload());
    interval_->setEnabled(update.autoCheck());
    channel_->setEnabled(!update.busy());
    interval_->setCurrentIndex(interval_->findData(QString::number(update.intervalMinutes())));
    channel_->setCurrentIndex(channel_->findData(update.channel()));
    notesWhen_->setCurrentIndex(notesWhen_->findData(update.notesWhen()));
    if (page_ == "about") filterSettings();
}
void ArchiveWindow::syncProgress() {
    const bool paused = controller_.paused();
    const bool cancelling = controller_.cancelling();
    if (wasPaused_ != paused || wasCancelling_ != cancelling) {
        wasPaused_ = paused;
        wasCancelling_ = cancelling;
        if (!runningRows_.isEmpty()) {
            const auto rows = runningRows_;
            refreshTasks(rows);
        }
        for (QWidget* item : {static_cast<QWidget*>(progress_), static_cast<QWidget*>(percent_)}) {
            item->setProperty("paused", paused || cancelling);
            item->style()->unpolish(item);
            item->style()->polish(item);
        }
    }
    if (tasks_->isVisible()) {
        for (int row : std::as_const(runningRows_)) tasks_->update(tasks_->model()->index(row, 0));
    }
    progressCard_->setVisible(controller_.busy());
    if (!controller_.busy()) return;
    const char* mark = paused ? icons::Pause : cancelling ? icons::Close : icons::Redo;
    progressIcon_->setPixmap(icons::line(mark, paused || cancelling ? icons::Ink::Amber : icons::Ink::Accent)
                             .pixmap(QSize(19,19), devicePixelRatioF()));
    const int active = runningRows_.isEmpty() ? -1 : *std::min_element(runningRows_.begin(), runningRows_.end());
    activeItem_->setVisible(active >= 0);
    if (active >= 0 && active < controller_.taskCount()) activeItem_->setText(controller_.taskAt(active).name);
    pause_->setText(paused ? QStringLiteral("继续") : QStringLiteral("暂停"));
    pause_->setAccessibleName(pause_->text());
    pause_->setIcon(icons::line(paused ? icons::Play : icons::Pause));
    pause_->setEnabled(!controller_.scanningInputs() && !controller_.cancelling());
    cancel_->setEnabled(!controller_.cancelling());
    taskState_->setText(paused ? QStringLiteral("已暂停") : controller_.status());
    const auto [done, total] = controller_.runningProgress();
    const double fraction = total ? std::min(1.0, double(done) / total) : 0;
    percent_->setText(total ? QString::number(qRound(fraction * 100)) + '%' : QString{});
    progress_->setRange(0, total || paused || cancelling ? 1000 : 0);
    progress_->setValue(qRound(fraction * 1000));
    processed_->setText(total ? displaySize(done) + " / " + displaySize(total) : QString{});
    const auto speed = controller_.speed();
    speed_->setText(!paused && !cancelling && speed > 0 ? Q(FormatBytes(static_cast<uint64_t>(speed))) + "/s" : QString{});
    QString remaining;
    if (!paused && !controller_.cancelling() && speed > 0 && total > done && controller_.speedHistory().size() > 2) {
        const auto seconds = static_cast<qint64>(std::ceil((total - done) / speed));
        remaining = seconds >= 60 ? QStringLiteral("预计剩余 %1 分钟").arg((seconds+59)/60)
                                  : QStringLiteral("预计剩余 %1 秒").arg(seconds);
    }
    eta_->setText(remaining);
    chart_->setVisible(!paused && !cancelling && controller_.jobCount() && controller_.speedHistory().size() > 2 && height() >= 620);
}
void ArchiveWindow::filterSettings() {
    if (page_ == "passwords") {
        const auto query = shell_->search->text().trimmed();
        int firstVisible = -1;
        for (int i = 0; i < passwordLists_->count(); ++i) {
            const bool matches = passwordLists_->item(i)->data(SearchText).toString().contains(query, Qt::CaseInsensitive);
            passwordLists_->item(i)->setHidden(!matches);
            if (matches && firstVisible < 0) firstVisible = i;
        }
        if (!passwordLists_->currentItem() || passwordLists_->currentItem()->isHidden()) passwordLists_->setCurrentRow(firstVisible);
        passwordQueue_->setCurrentIndex(firstVisible >= 0 ? 1 : query.isEmpty() ? 0 : 2);
        return;
    }
    if (page_ != "general" && page_ != "about") return;
    const auto query = shell_->search->text().trimmed();
    auto* page = shell_->pages->currentWidget();
    int matches = 0;
    for (auto* row : page->findChildren<QFrame*>()) {
        if (!row->property("settingsRow").toBool() && !row->property("searchableCard").toBool()) continue;
        const bool visible = query.isEmpty() || row->property("searchText").toString().contains(query, Qt::CaseInsensitive);
        row->setVisible(visible); if (visible) ++matches;
    }
    for (auto* card : page->findChildren<QFrame*>()) {
        if (!card->property("settingsCard").toBool()) continue;
        QList<QFrame*> visibleRows;
        for (auto* row : card->findChildren<QFrame*>(QString{}, Qt::FindDirectChildrenOnly))
            if (row->property("settingsRow").toBool() && !row->isHidden()) visibleRows.append(row);
        card->setVisible(!visibleRows.isEmpty());
        for (auto* row : visibleRows) {
            const bool last = row == visibleRows.last();
            if (row->property("settingsLastRow").toBool() == last) continue;
            row->setProperty("settingsLastRow", last); row->style()->unpolish(row); row->style()->polish(row);
        }
    }
    if (auto* empty = page->findChild<QLabel*>("settingsNoResults")) empty->setVisible(matches == 0);
}
void ArchiveWindow::run(ArchiveController::Operation operation) {
    const int selected = operation == ArchiveController::Operation::Correct ? archives_->currentRow() : -1;
    if (controller_.start(operation, selected)) {
        taskFilter_->setCurrentIndex(0);
        navigate(QStringLiteral("tasks"));
    }
}
void ArchiveWindow::openOutput() {
    auto* selected = tasks_->currentItem();
    const auto output = selected ? selected->data(Path).toString() : QString{};
    if (!QFileInfo(output).isDir()) {
        controller_.setStatus(QStringLiteral("请选择有输出目录的任务")); return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(output));
}
void ArchiveWindow::closeEvent(QCloseEvent* event) {
    event->ignore();
    hide();
}
void ArchiveWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (!overlayOpen() && !controller_.busy() && event->mimeData()->hasUrls()) {
        for (const auto& url : event->mimeData()->urls()) if (url.isLocalFile()) {
            setDropActive(true); event->acceptProposedAction(); return;
        }
    }
    event->ignore();
}
void ArchiveWindow::dragLeaveEvent(QDragLeaveEvent* event) {
    setDropActive(false); event->accept();
}
void ArchiveWindow::setDropActive(bool active) {
    archiveQueue_->setActiveDrop(active && page_ != "compress");
    sourceQueue_->setActiveDrop(active && page_ == "compress");
}
void ArchiveWindow::dropEvent(QDropEvent* event) {
    setDropActive(false);
    if (overlayOpen() || controller_.busy()) { event->ignore(); return; }
    QStringList paths;
    for (const auto& url : event->mimeData()->urls()) if (url.isLocalFile()) paths.append(url.toLocalFile());
    if (paths.isEmpty()) { event->ignore(); return; }
    if (page_ != "compress") navigate(QStringLiteral("extract"));
    controller_.queuePaths(paths, page_ == "compress");
    event->acceptProposedAction();
}
bool ArchiveWindow::event(QEvent* event) {
    if (event->type() == QEvent::WindowDeactivate && controller_.hideOnBlur && !dialogOpen_) {
        QTimer::singleShot(0, this, [this] {
            auto* childPopup = QApplication::activePopupWidget();
            if (childPopup && isAncestorOf(childPopup)) return;
            if (controller_.hideOnBlur && !dialogOpen_ && !isActiveWindow() && !QApplication::activeModalWidget()) { dismissedAt_ = QDateTime::currentMSecsSinceEpoch(); hide(); }
        });
    }
    return QWidget::event(event);
}
void ArchiveWindow::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto& c = theme::colors;
    const QRectF panel = QRectF(rect()).adjusted(.5,.5,-.5,-.5);
    const int radius = testAttribute(Qt::WA_TranslucentBackground) ? 12 : 0;
    QPainterPath background;
    background.addRoundedRect(panel, radius, radius);
    painter.fillPath(background, QColor(c.canvas));
    painter.save();
    painter.setClipRect(QRect(0, 0, width(), 1 + desktop::metrics::HeaderHeight + desktop::metrics::NavigationHeight));
    painter.fillPath(background, QColor(c.bar));
    painter.restore();
    painter.setPen(QColor(c.border));
    painter.drawPath(background);
}

void ArchiveWindow::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    QTimer::singleShot(300, this, &ArchiveWindow::showUpgradeOnce);
    if (tasksPending_) refreshTasks();
    syncProgress();
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() != "windows") return;
    BOOL dark = controller_.darkTheme; DWORD corners = 2; COLORREF color = dark ? RGB(31, 34, 40) : RGB(251, 252, 254);
    auto handle = reinterpret_cast<HWND>(winId());
    DwmSetWindowAttribute(handle, 20, &dark, sizeof(dark)); DwmSetWindowAttribute(handle, 33, &corners, sizeof(corners));
    DwmSetWindowAttribute(handle, 35, &color, sizeof(color));
#endif
}
void ArchiveWindow::hideEvent(QHideEvent* event) {
    if (overlayOpen()) overlay_->dismiss();
    concealPasswords();
    QWidget::hideEvent(event);
}
void ArchiveWindow::toggleAtTray(const QRect& trayGeometry) {
    if (isVisible()) { hide(); return; }
    if (QDateTime::currentMSecsSinceEpoch() - dismissedAt_ < 250) return;
    showAtTray(trayGeometry);
}
void ArchiveWindow::showAtTray(const QRect& trayGeometry) {
    if (auto* modal = QApplication::activeModalWidget()) {
        modal->raise();
        modal->activateWindow();
        return;
    }
    const QPoint anchor = trayGeometry.isValid() ? trayGeometry.center() : QCursor::pos();
    auto* screen = QGuiApplication::screenAt(anchor); if (!screen) screen = QGuiApplication::primaryScreen();
    const auto area = screen->availableGeometry().adjusted(8, 8, -8, -8);
    resize(std::min(desktop::metrics::PanelWidth, area.width()), std::min(desktop::metrics::PanelHeight, area.height()));
    move(std::clamp(anchor.x() - width() / 2, area.left(), std::max(area.left(), area.right() - width() + 1)),
        std::clamp(anchor.y() - height() - 8, area.top(), std::max(area.top(), area.bottom() - height() + 1)));
    if (!isVisible() && desktop::motion::enabled && QGuiApplication::platformName() != "offscreen") {
        auto* reveal = new QPropertyAnimation(this, "windowOpacity", this);
        reveal->setDuration(150);
        reveal->setStartValue(.45);
        reveal->setEndValue(1.);
        reveal->setEasingCurve(desktop::motion::Ease());
        reveal->start(QAbstractAnimation::DeleteWhenStopped);
    }
    show(); raise(); activateWindow();
}
