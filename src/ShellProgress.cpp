#include "ShellProgress.h"
#include "ui/ArchiveWindow.h"
#include "ui/theme/shell_icons.h"
#include "ui/theme/workbench_theme.h"
#include <QApplication>
#include <QCloseEvent>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>
#include <QWindow>
#include <algorithm>
#include <cmath>

namespace {
namespace theme = desktop::theme;
namespace icons = desktop::icons;

QString bytes(double value) {
    return QString::fromStdWString(FormatBytes(static_cast<uint64_t>(value)));
}

QString duration(qint64 seconds) {
    if (seconds < 60) return QStringLiteral("%1 秒").arg(seconds);
    return QStringLiteral("%1 分 %2 秒").arg(seconds / 60).arg(seconds % 60);
}

class TransferGraph final : public QWidget {
public:
    TransferGraph() {
        setFixedHeight(108);
        setAccessibleName(QStringLiteral("处理进度与速度"));
    }

    void sample(double portion, double speed, bool paused) {
        paused_ = paused;
        // A new archive can have a different total. Never draw a line back through a previous file.
        if (!points_.isEmpty() && portion < points_.last().x()) {
            points_.clear();
            maximum_ = 1;
        }
        if (!paused && portion > 0) {
            maximum_ = std::max(maximum_, speed);
            const QPointF point(portion, speed);
            if (!points_.isEmpty() && (portion - points_.last().x()) * width() < 1)
                points_.last() = point;
            else
                points_.append(point);
        }
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        const auto& c = theme::colors;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF area = QRectF(rect()).adjusted(1, 1, -1, -1);
        QPainterPath frame;
        frame.addRoundedRect(area, 7, 7);
        p.fillPath(frame, QColor(c.surface));
        p.setClipPath(frame);
        p.setPen(QPen(QColor(c.divider), 1));
        for (int i = 1; i < 12; ++i) {
            const auto x = area.left() + i * area.width() / 12;
            p.drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
        }
        for (int i = 1; i < 5; ++i) {
            const auto y = area.top() + i * area.height() / 5;
            p.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
        }
        if (!points_.isEmpty()) {
            QColor accent(paused_ ? c.amber : c.accent);
            QColor fill(accent);
            fill.setAlpha(30);
            const auto x = area.left() + points_.last().x() * area.width();
            p.fillRect(QRectF(area.topLeft(), QPointF(x, area.bottom())), fill);
            QPainterPath curve;
            QPointF previous = area.bottomLeft();
            curve.moveTo(previous);
            for (const auto& point : points_) {
                const QPointF next(area.left() + point.x() * area.width(),
                                   area.bottom() - (area.height() - 14) * point.y() / maximum_);
                const auto mid = (previous.x() + next.x()) / 2;
                curve.cubicTo(mid, previous.y(), mid, next.y(), next.x(), next.y());
                previous = next;
            }
            auto under = curve;
            under.lineTo(x, area.bottom());
            under.closeSubpath();
            QLinearGradient gradient(area.topLeft(), area.bottomLeft());
            fill.setAlpha(125);
            gradient.setColorAt(0, fill);
            fill.setAlpha(44);
            gradient.setColorAt(1, fill);
            p.fillPath(under, gradient);
            p.setPen(QPen(accent, 2));
            p.drawPath(curve);
            p.drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
            p.setBrush(accent);
            p.drawEllipse(previous, 3, 3);
        }
        p.setClipping(false);
        p.setBrush(Qt::NoBrush);
        p.setPen(QColor(c.border));
        p.drawPath(frame);
    }
private:
    QList<QPointF> points_;
    double maximum_ = 1;
    bool paused_ = false;
};

QLabel* label(const QString& text, const char* role = nullptr) {
    auto* result = new QLabel(text);
    result->setTextFormat(Qt::PlainText);
    if (role) result->setProperty(role, true);
    return result;
}

void setPath(QLabel* field, const QString& path) {
    field->setToolTip(path);
    field->setText(field->fontMetrics().elidedText(path, Qt::ElideMiddle, field->width()));
}

class ShellProgress final : public QDialog {
public:
    ShellProgress(ArchiveController& controller, bool compress, const QStringList& paths)
        : controller_(controller), compress_(compress) {
        setObjectName("shellProgress");
        setWindowIcon(ArchiveIcon());
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowMinimizeButtonHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setFixedWidth(454);
        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        auto* sheet = new QFrame;
        sheet->setObjectName("sheet");
        root->addWidget(sheet);
        auto* layout = new QVBoxLayout(sheet);
        layout->setContentsMargins(1, 1, 1, 1);
        layout->setSpacing(0);
        auto* header = new QFrame;
        header->setObjectName("heading");
        auto* top = new QHBoxLayout(header);
        top->setContentsMargins(16, 8, 9, 8);
        auto* mark = label({});
        mark->setPixmap(ArchiveIcon().pixmap(QSize(21,21), devicePixelRatioF()));
        top->addWidget(mark);
        const auto title = (compress ? QStringLiteral("正在压缩 %1 个项目") : QStringLiteral("正在解压 %1 个项目")).arg(paths.size());
        setWindowTitle(title);
        title_ = label(title, "cardTitle");
        top->addWidget(title_, 1);
        auto* minimize = new QToolButton;
        minimize->setFocusPolicy(Qt::ClickFocus);
        minimize->setIcon(icons::line("M5 12h14"));
        minimize->setToolTip(QStringLiteral("最小化"));
        auto* close = new QToolButton;
        close->setFocusPolicy(Qt::ClickFocus);
        close->setIcon(icons::line(icons::Close));
        close->setObjectName("closePopup");
        close->setToolTip(QStringLiteral("取消任务"));
        for (auto* button : {minimize, close}) {
            button->setFixedSize(30, 28);
            button->setAccessibleName(button->toolTip());
            top->addWidget(button);
        }
        connect(minimize, &QToolButton::clicked, this, &QWidget::showMinimized);
        connect(close, &QToolButton::clicked, this, &QWidget::close);
        layout->addWidget(header);
        auto* body = new QVBoxLayout;
        body->setContentsMargins(17, 12, 17, 14);
        body->setSpacing(10);
        layout->addLayout(body);
        auto* route = new QHBoxLayout;
        auto* folder = label({});
        folder->setPixmap(icons::line(icons::Folder, icons::Ink::Amber).pixmap(QSize(17,17), devicePixelRatioF()));
        route->addWidget(folder);
        auto* path = label({}, "muted");
        path->setFixedWidth(390);
        setPath(path, QDir::toNativeSeparators(QFileInfo(paths.first()).absolutePath()));
        route->addWidget(path, 1);
        body->addLayout(route);
        auto* info = new QHBoxLayout;
        status_ = label(QStringLiteral("正在准备…"), "cardTitle");
        status_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        info->addWidget(status_, 1);
        percentage_ = label({}, "accent");
        percentage_->setProperty("cardTitle", true);
        info->addWidget(percentage_);
        body->addLayout(info);
        graph_ = new TransferGraph;
        body->addWidget(graph_);
        auto* current = new QHBoxLayout;
        item_ = label(QFileInfo(paths.first()).fileName());
        item_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        current->addWidget(item_, 1);
        speed_ = label({}, "accent");
        current->addWidget(speed_);
        body->addLayout(current);
        auto* details = new QFrame;
        details->setProperty("statModule", true);
        auto* grid = new QGridLayout(details);
        grid->setContentsMargins(12, 9, 12, 9);
        grid->setVerticalSpacing(6);
        grid->setColumnMinimumWidth(2, 17);
        const auto stat = [grid](int row, int col, const QString& text) {
            grid->addWidget(label(text, "muted"), row, col);
            auto* value = label(QStringLiteral("—"));
            value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            grid->addWidget(value, row, col + 1);
            return value;
        };
        processed_ = stat(0, 0, QStringLiteral("已处理"));
        size_ = stat(0, 3, QStringLiteral("总大小"));
        average_ = stat(1, 0, QStringLiteral("平均速度"));
        peak_ = stat(1, 3, QStringLiteral("峰值速度"));
        elapsed_ = stat(2, 0, QStringLiteral("已用时间"));
        eta_ = stat(2, 3, QStringLiteral("剩余时间"));
        body->addWidget(details);
        auto* footer = new QFrame;
        footer->setObjectName("actions");
        auto* actions = new QHBoxLayout(footer);
        actions->setContentsMargins(12, 10, 16, 10);
        auto* toggle = new QPushButton(QStringLiteral("简略信息"));
        toggle->setProperty("flatAction", true);
        toggle->setIcon(icons::line("m6 15 6-6 6 6"));
        actions->addWidget(toggle);
        actions->addStretch();
        pause_ = new QPushButton(QStringLiteral("暂停"));
        pause_->setIcon(icons::line(icons::Pause));
        actions->addWidget(pause_);
        cancel_ = new QPushButton(QStringLiteral("取消"));
        cancel_->setMinimumWidth(68);
        actions->addWidget(cancel_);
        layout->addWidget(footer);
        root->setSizeConstraint(QLayout::SetFixedSize);
        connect(toggle, &QPushButton::clicked, this, [=] {
            const bool expand = details->isHidden();
            details->setVisible(expand);
            toggle->setText(expand ? QStringLiteral("简略信息") : QStringLiteral("详细信息"));
            toggle->setIcon(icons::line(expand ? "m6 15 6-6 6 6" : icons::Down));
        });
        connect(cancel_, &QPushButton::clicked, this, &ShellProgress::reject);
        connect(pause_, &QPushButton::clicked, &controller_, &ArchiveController::togglePause);
        connect(&controller_, &ArchiveController::progressChanged, this, &ShellProgress::refresh);
        connect(&controller_, &ArchiveController::statusChanged, this, &ShellProgress::refresh);
        clock_.start();
    }

    void finish() {
        if (controller_.busy() || finished_) return;
        finished_ = true;
        const bool ok = controller_.batchSucceeded();
        if (cancelled_) {
            QCoreApplication::exit(1);
            return;
        }
        pause_->hide();
        cancel_->setEnabled(true);
        cancel_->setText(QStringLiteral("关闭"));
        const auto title = ok ? controller_.batchTitle() : QStringLiteral("任务未完成");
        title_->setText(title);
        setWindowTitle(title);
        if (ok) {
            percentage_->setText("100%");
            graph_->sample(1, 0, false);
            status_->setText(title);
            if (controller_.total()) {
                processed_->setText(bytes(controller_.total()));
                size_->setText(bytes(controller_.total()));
            }
            eta_->setText(duration(0));
            QTimer::singleShot(650, this, [] { QCoreApplication::exit(0); });
        } else {
            QStringList errors;
            for (const auto& task : controller_.tasks)
                if (task.failed()) errors.append(task.name + QStringLiteral(" · ") + task.detail);
            status_->setWordWrap(true);
            status_->setText(errors.isEmpty() ? controller_.status() : errors.first());
            status_->setToolTip(errors.join('\n'));
            if (isMinimized()) showNormal();
        }
    }

protected:
    void reject() override {
        if (finished_) {
            QCoreApplication::exit(controller_.batchSucceeded() ? 0 : 1);
            return;
        }
        cancelled_ = true;
        controller_.cancel();
    }

    void closeEvent(QCloseEvent* event) override {
        event->ignore();
        reject();
    }

    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && event->position().y() < 46)
            windowHandle()->startSystemMove();
    }

private:
    void refresh() {
        if (finished_ || !controller_.busy()) return;
        const bool paused = controller_.paused();
        const bool stopping = controller_.cancelling();
        const auto [done, total] = controller_.runningProgress();
        const auto fraction = total ? std::min(1., double(done) / total) : 0.;
        const auto speed = paused || stopping ? 0. : controller_.speed();
        const auto ms = clock_.elapsed();
        if (!wasPaused_) activeMs_ += ms - lastMs_;
        lastMs_ = ms;
        wasPaused_ = paused;
        if (done < previous_) priorBytes_ += previous_;
        previous_ = done;
        peakSpeed_ = std::max(peakSpeed_, speed);
        const auto average = activeMs_ > 0 ? (priorBytes_ + done) * 1000. / activeMs_ : 0.;
        const auto rate = [](double value) { return value > 0 ? bytes(value) + "/s" : QStringLiteral("—"); };
        graph_->sample(fraction, speed, paused || stopping);
        status_->setText(controller_.status());
        percentage_->setText(total ? QString::number(qMin(99, int(fraction * 100))) + '%' : QString{});
        if (compress_) setPath(item_, controller_.archiveName);
        else {
            for (int i = 0; i < controller_.taskCount(); ++i) {
                const auto& task = controller_.taskAt(i);
                if (task.stage == ArchiveTask::Stage::Running) {
                    setPath(item_, task.name);
                    break;
                }
            }
        }
        speed_->setText(rate(speed));
        processed_->setText(bytes(done));
        size_->setText(total ? bytes(total) : QStringLiteral("—"));
        average_->setText(rate(average));
        peak_->setText(rate(peakSpeed_));
        elapsed_->setText(duration(ms / 1000));
        eta_->setText(paused || stopping ? QStringLiteral("—") :
                      speed > 0 && total > done ? duration(qint64(std::ceil((total - done) / speed))) : QStringLiteral("估算中"));
        pause_->setEnabled(!controller_.scanningInputs() && !stopping);
        pause_->setText(paused ? QStringLiteral("继续") : QStringLiteral("暂停"));
        pause_->setIcon(icons::line(paused ? icons::Play : icons::Pause));
        cancel_->setEnabled(!stopping);
    }

    ArchiveController& controller_;
    bool compress_, finished_ = false, cancelled_ = false, wasPaused_ = false;
    QElapsedTimer clock_;
    qint64 lastMs_ = 0, activeMs_ = 0;
    uint64_t previous_ = 0, priorBytes_ = 0;
    double peakSpeed_ = 0;
    TransferGraph* graph_;
    QLabel *title_, *status_, *percentage_, *item_, *speed_;
    QLabel *processed_, *size_, *average_, *peak_, *elapsed_, *eta_;
    QPushButton *pause_, *cancel_;
};
} // namespace

int RunExplorerCommand(QApplication& app, const QString& command, const QStringList& paths) {
    const bool compress = command == "--shell-7z" || command == "--shell-zip";
    if (paths.isEmpty() || (!compress && command != "--shell-here" && command != "--shell-extract")) return 2;
    ArchiveController controller;
    theme::colors = controller.darkTheme ? theme::Dark : theme::Light;
    ApplyArchiveTheme(app);
    ShellProgress progress(controller, compress, paths);
    QObject::connect(&controller, &ArchiveController::busyChanged, &progress, &ShellProgress::finish);
    progress.show();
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
        if (!controller.start(ArchiveController::Operation::Compress)) progress.finish();
    });
    return app.exec();
}
