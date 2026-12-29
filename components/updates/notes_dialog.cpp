#include "notes_dialog.h"

#include <QCheckBox>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollBar>
#include <QTextBrowser>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

namespace updates {
namespace {
QString rangeLabel(int before)
{
    return before ? QStringLiteral("当前版本及之前 %1 个版本").arg(before) : QStringLiteral("上次更新以来");
}

} // namespace

NotesDialog::NotesDialog(Options options, QWidget *parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint), options_(std::move(options))
{
    setObjectName("releaseUpdateDialog");
    setWindowModality(Qt::WindowModal);
    setAttribute(Qt::WA_TranslucentBackground);
    resize(540, 422);
    setMinimumSize(440, 300);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *sheet = new QFrame;
    sheet->setObjectName("sheet");
    sheet->setProperty("settingsCard", true);
    outer->addWidget(sheet);
    auto *layout = new QVBoxLayout(sheet);
    layout->setSpacing(0);
    layout->setContentsMargins(0, 0, 0, 0);
    const auto bar = [layout](const char *name) {
        auto *frame = new QFrame;
        frame->setObjectName(name);
        auto *row = new QHBoxLayout(frame);
        row->setContentsMargins(19, 12, 19, 12);
        row->setSpacing(6);
        layout->addWidget(frame);
        return row;
    };
    auto *head = bar("heading");
    heading_ = new QLabel;
    heading_->setObjectName("title");
    heading_->setTextFormat(Qt::PlainText);
    heading_->setProperty("cardTitle", true);
    head->addWidget(heading_, 1);
    picker_ = new QToolButton;
    picker_->setObjectName("notesRange");
    picker_->setAccessibleName(QStringLiteral("显示的更新说明"));
    picker_->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(picker_);
    for (int n : {0, 10, 20, 50, 100})
        menu->addAction(rangeLabel(n), this, [this, n] { setRange(n); });
    picker_->setMenu(menu);
    picker_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    picker_->setLayoutDirection(Qt::RightToLeft);
    picker_->setArrowType(Qt::DownArrow);
    picker_->setIconSize(QSize(14, 14));
    picker_->setVisible(options_.action.isEmpty() && !options_.automatic);
    head->addWidget(picker_);

    auto *notice = new QHBoxLayout;
    notice->setContentsMargins(19, 0, 19, 0);
    message_ = new QLabel;
    message_->setMargin(3);
    message_->setObjectName("notice");
    message_->setTextFormat(Qt::PlainText);
    message_->setWordWrap(true);
    notice->addWidget(message_, 1);
    retry_ = new QPushButton(QStringLiteral("重试"));
    retry_->setObjectName("notesRetry");
    connect(retry_, &QPushButton::clicked, this, &NotesDialog::retryRequested);
    notice->addWidget(retry_);
    layout->addLayout(notice);

    browser_ = new QTextBrowser;
    browser_->setObjectName("releaseNotes");
    browser_->setOpenLinks(false);
    browser_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    browser_->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    browser_->document()->setDocumentMargin(0);
    auto *body = new QVBoxLayout;
    body->setContentsMargins(19, 14, 12, 12);
    body->addWidget(browser_);
    layout->addLayout(body, 1);

    auto *actions = bar("actions");
    if (options_.automatic) {
        auto *quiet = new QCheckBox(QStringLiteral("今天不再弹出"));
        connect(quiet, &QCheckBox::toggled, this, &NotesDialog::quietToday);
        actions->addWidget(quiet);
    }
    expand_ = new QPushButton;
    expand_->setCheckable(true);
    expand_->setProperty("flatAction", true);
    expand_->setObjectName("notesOther");
    connect(expand_, &QPushButton::clicked, this, [this] {
        const int y = browser_->verticalScrollBar()->value();
        render();
        auto *scroll = browser_->verticalScrollBar();
        scroll->setValue(expand_->isChecked() ? scroll->maximum() : y);
    });
    actions->addWidget(expand_);
    if (!options_.details.isEmpty()) {
        auto *details = new QPushButton(options_.details);
        details->setObjectName("notesDetails");
        details->setProperty("link", true);
        connect(details, &QPushButton::clicked, this, [this] { emit detailsRequested(shownVersion_); });
        actions->addWidget(details);
    }
    actions->addStretch();
    if (!options_.action.isEmpty()) {
        auto *later = new QPushButton(QStringLiteral("稍后"));
        connect(later, &QPushButton::clicked, this, &QDialog::reject);
        later->setDefault(true);
        actions->addWidget(later);
    }
    primary_ = new QPushButton(options_.action.isEmpty() ? QStringLiteral("关闭") : options_.action);
    primary_->setObjectName("notesPrimary");
    primary_->setProperty("primary", true);
    primary_->setMinimumWidth(72);
    primary_->setAutoDefault(options_.action.isEmpty());
    connect(primary_, &QPushButton::clicked, this, &QDialog::accept);
    actions->addWidget(primary_);
    setHistory({}, QStringLiteral("正在读取更新内容…"));
}

void NotesDialog::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && event->position().y() < 54 && windowHandle() &&
        windowHandle()->startSystemMove()) return;
    QDialog::mousePressEvent(event);
}

void NotesDialog::setActionEnabled(bool enabled, const QString &reason)
{
    primary_->setEnabled(enabled);
    primary_->setToolTip(reason);
}

void NotesDialog::setHistory(History history, const QString &message, bool retry)
{
    history_ = std::move(history);
    message_->setText(message);
    message_->setVisible(!message.isEmpty());
    retry_->setVisible(retry);
    render();
}

void NotesDialog::setRange(int before)
{
    before_ = before;
    expand_->setChecked(false);
    render();
    browser_->verticalScrollBar()->setValue(0);
}

void NotesDialog::render()
{
    const bool pending = !before_ && numeric(options_.target) > numeric(options_.current);
    const auto through = pending ? options_.target : options_.current;
    const auto after = pending ? options_.current : options_.after;
    auto releases = selectRange(history_, after, through, before_);
    // Locally built binaries can have a time-based version with no matching release.
    if (releases.isEmpty() && !pending && !before_ && after.isEmpty()) {
        releases = selectRange(history_, {}, through, 1);
    }
    const bool multi = releases.size() > 1;
    shownVersion_ = releases.isEmpty() ? through : releases.first().version;
    picker_->setText(rangeLabel(before_));
    const auto title = displayVersion(shownVersion_) +
        (options_.action.isEmpty() ? QStringLiteral(" 更新内容") : QStringLiteral(" 软件更新"));
    heading_->setText(title);
    setWindowTitle(title);
    const auto muted = [this](const QString& text) {
        return "<span style='color:" + palette().color(QPalette::PlaceholderText).name() +
               ";font-size:12px;font-weight:400'>" + text.toHtmlEscaped() + "</span>";
    };
    const auto accent = palette().color(QPalette::Link).name();
    QString html;
    if (!releases.isEmpty()) {
        if (numeric(shownVersion_) != numeric(through))
            html += "<div>" + muted(QStringLiteral("未取得 %1 的说明，以下为可用的历史记录").arg(displayVersion(through))) + "</div>";
        QString range = displayVersion(releases.last().version);
        if (multi) range += QStringLiteral(" – ") + displayVersion(shownVersion_);
        if (pending) {
            html += "<div style='font-size:14px'><b>" + range.toHtmlEscaped() + "</b>";
            html += QStringLiteral(" &nbsp; <span style='color:%1;font-size:11px'>&nbsp;尚未安装&nbsp;</span>").arg(accent);
            html += "</div>";
        }
        if (multi) html += "<div>" + muted(QStringLiteral("%1 个版本 · %2").arg(releases.size()).arg(range)) + "</div>";
    }
    int hidden = 0;
    const auto groups = groupChanges(releases, options_.interests);
    for (const auto &section : groups) {
        if (section.secondary) {
            hidden += section.items.size();
            if (!expand_->isChecked() && !groups.first().secondary) continue;
        }
        html += "<p style='margin:12px 0 5px 0;color:" + accent + "'><b>" + section.name.toHtmlEscaped() + "</b>";
        if (multi) html += " &nbsp;" + muted(QString::number(section.items.size()));
        html += "</p>";
        for (const auto &item : section.items) {
            html += "<p style='margin:4px 0 4px 18px;text-indent:-15px;line-height:135%'>• &nbsp;" + item.title.toHtmlEscaped();
            if (multi) html += " &nbsp; " + muted(displayVersion(item.version));
            html += "</p>";
        }
    }
    expand_->setVisible(hidden && !groups.first().secondary);
    expand_->setText(expand_->isChecked() ? QStringLiteral("收起其他更新") : QStringLiteral("其他更新 (%1)").arg(hidden));
    if (groups.isEmpty() && message_->text().isEmpty())
        html += "<p>" + muted(QStringLiteral("此范围没有可用的更新说明。")) + "</p>";
    if (!before_ && releases.size() >= 100 && !after.isEmpty())
        html += "<p>" + muted(QStringLiteral("仅显示最近保存的版本。")) + "</p>";
    browser_->setHtml(html);
}
} // namespace updates
