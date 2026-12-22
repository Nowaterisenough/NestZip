#include "TrayOverlay.h"
#include "ArchiveController.h"
#include "TrayControls.h"
#include "theme/magpie_motion.h"
#include "theme/shell_icons.h"
#include <QApplication>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPropertyAnimation>
#include <QToolButton>
#include <QVBoxLayout>

namespace desktop {
namespace {
QPushButton* action(const char* id, const QString& text, bool primary = false) {
    auto* button = new QPushButton(text);
    button->setObjectName(QString::fromLatin1(id));
    button->setProperty("primary", primary);
    button->setFixedHeight(32);
    return button;
}
QFrame* divider() {
    auto* line = new QFrame;
    line->setProperty("divider", true);
    line->setFixedHeight(1);
    return line;
}
}

TrayOverlay::TrayOverlay(Kind kind, ArchiveController& controller, QWidget* parent)
    : QWidget(parent), controller_(controller), previous_(QApplication::focusWidget()) {
    const QString title = kind == Kind::Settings ? QStringLiteral("设置") :
                          kind == Kind::Passwords ? QStringLiteral("密码库") : QStringLiteral("取消任务？");
    setAccessibleName(title);
    setObjectName(kind == Kind::Settings ? "quickSettings" :
                  kind == Kind::Passwords ? "passwordPicker" : "cancelConfirmation");
    setAttribute(Qt::WA_NoMousePropagation);
    auto* center = new QVBoxLayout(this);
    center->setContentsMargins(12,12,12,12);
    panel_ = new QFrame;
    panel_->setObjectName("overlayCard");
    panel_->setFixedWidth(360);
    body_ = new QVBoxLayout(panel_);
    body_->setContentsMargins(16,14,16,16);
    body_->setSpacing(4);
    center->addWidget(panel_, 0, Qt::AlignCenter);
    auto* header = new QHBoxLayout;
    auto* name = new QLabel(title);
    name->setProperty("cardTitle", true);
    header->addWidget(name, 1);
    auto* close = new QToolButton;
    close->setObjectName("closeOverlay");
    close->setIcon(icons::line(icons::Close));
    close->setFixedSize(28,28);
    close->setAccessibleName(QStringLiteral("关闭"));
    initialFocus_ = close;
    connect(close, &QToolButton::clicked, this, &TrayOverlay::dismiss);
    header->addWidget(close);
    body_->addLayout(header);
    switch (kind) {
    case Kind::Settings: addSettings(); break;
    case Kind::Passwords: addPasswords(); break;
    case Kind::Cancel: addCancellation(); break;
    }
    // A late confirmation must never cancel a different batch.
    if (kind != Kind::Settings)
        connect(&controller_, &ArchiveController::busyChanged, this, &TrayOverlay::dismiss);
}
void TrayOverlay::addSwitch(const char* name, const QString& title, bool& value) {
    auto* toggle = new Switch(name, title);
    toggle->setChecked(value);
    body_->addWidget(toggle);
    connect(toggle, &QCheckBox::toggled, this, [this, &value](bool enabled) {
        value = enabled;
        motion::enabled = controller_.animations;
        controller_.savePreferences();
        controller_.notifyOptions();
    });
}
void TrayOverlay::addSettings() {
    addSwitch("quickHideOnBlur", QStringLiteral("点击外部收起"), controller_.hideOnBlur);
    addSwitch("quickAnimations", QStringLiteral("界面动效"), controller_.animations);
    body_->addWidget(divider());
    addSwitch("quickAutoPasswords", QStringLiteral("自动尝试密码库"), controller_.autoPasswords);
    auto* vault = action("quickManagePasswords", QStringLiteral("管理密码"));
    auto* more = action("allSettings", QStringLiteral("全部设置"));
    vault->setIcon(icons::line(icons::Key));
    more->setIcon(icons::line(icons::Settings));
    auto* shortcuts = new QHBoxLayout;
    shortcuts->addWidget(vault); shortcuts->addWidget(more);
    body_->addLayout(shortcuts);
    connect(vault, &QPushButton::clicked, this, [this] { openPage("passwords"); });
    connect(more, &QPushButton::clicked, this, [this] { openPage("general"); });
}
void TrayOverlay::addPasswords() {
    addSwitch("pickerAutoPasswords", QStringLiteral("自动尝试密码库"), controller_.autoPasswords);
    const auto& passwords = controller_.passwordLibrary().enabledPasswords();
    if (passwords.isEmpty()) {
        auto* empty = new QLabel(QStringLiteral("暂无启用的密码"));
        empty->setProperty("muted",true);
        empty->setAlignment(Qt::AlignCenter);
        empty->setFixedHeight(44);
        body_->addWidget(empty);
    }
    // Keep the picker bounded even for very large libraries. Search and edits
    // remain available in the full manager, including disabled entries.
    for (int i = 0; i < std::min<int>(5, passwords.size()); ++i) {
        const auto password = passwords.at(i);
        auto* use = action("pickPassword", {});
        use->setAccessibleName(QStringLiteral("使用第 %1 个密码").arg(i + 1));
        use->setProperty("flatAction", true);
        use->setFixedHeight(36);
        auto* row = new QHBoxLayout(use);
        row->setContentsMargins(7,0,7,0);
        auto* key = new QLabel;
        key->setPixmap(icons::line(icons::Key).pixmap(16,16));
        row->addWidget(key);
        auto* value = new QLabel;
        value->setTextFormat(Qt::PlainText);
        value->setText(value->fontMetrics().elidedText(password, Qt::ElideMiddle, 232));
        value->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        row->addWidget(value, 1);
        auto* select = new QLabel(QStringLiteral("使用"));
        select->setProperty("accent", true);
        row->addWidget(select);
        for (auto* child : {key, value, select}) child->setAttribute(Qt::WA_TransparentForMouseEvents);
        body_->addWidget(use);
        connect(use, &QPushButton::clicked, this, [this, password] {
            if (controller_.busy()) return;
            controller_.extractPassword = password;
            controller_.notifyOptions();
            dismiss();
        });
    }
    body_->addSpacing(3);
    body_->addWidget(divider());
    body_->addSpacing(5);
    auto* edit = new QLineEdit;
    edit->setObjectName("pickerPassword");
    edit->setPlaceholderText(QStringLiteral("添加密码"));
    edit->setAccessibleName(edit->placeholderText());
    edit->setEchoMode(QLineEdit::Password);
    edit->setMaxLength(1024);
    edit->setText(controller_.extractPassword);
    auto* save = action("pickerSave", QStringLiteral("保存并使用"), true);
    save->setEnabled(!edit->text().isEmpty());
    auto* entry = new QHBoxLayout;
    entry->addWidget(edit,1); entry->addWidget(save);
    body_->addLayout(entry);
    auto* footer = new QHBoxLayout;
    auto* feedback = new QLabel;
    feedback->setProperty("muted", true);
    feedback->setTextFormat(Qt::PlainText);
    feedback->setWordWrap(true);
    auto* manage = action("pickerManage", QStringLiteral("管理全部密码"));
    manage->setProperty("link", true);
    footer->addWidget(feedback, 1);
    footer->addWidget(manage);
    body_->addLayout(footer);
    connect(manage, &QPushButton::clicked, this, [this] { openPage("passwords"); });
    connect(edit, &QLineEdit::textChanged, save, [save](const QString& text) { save->setEnabled(!text.isEmpty()); });
    connect(edit, &QLineEdit::returnPressed, save, &QPushButton::click);
    connect(save, &QPushButton::clicked, this, [this, edit, feedback] {
        const auto password = edit->text();
        if (!controller_.addPasswords(password)) {
            feedback->setText(controller_.status());
            return;
        }
        controller_.extractPassword = password;
        controller_.notifyOptions();
        dismiss();
    });
}
void TrayOverlay::addCancellation() {
    auto* row = new QHBoxLayout;
    auto* stay = action("keepTask", QStringLiteral("返回"));
    auto* cancel = action("confirmCancel", QStringLiteral("取消任务"), true);
    initialFocus_ = stay;
    row->addStretch();
    row->addWidget(stay);
    row->addWidget(cancel);
    body_->addSpacing(12);
    body_->addLayout(row);
    connect(stay, &QPushButton::clicked, this, &TrayOverlay::dismiss);
    connect(cancel, &QPushButton::clicked, this, [this] {
        if (isVisible() && controller_.busy() && !controller_.cancelling()) controller_.cancel();
        dismiss();
    });
}
void TrayOverlay::present() {
    setGeometry(parentWidget()->rect());
    raise();
    show();
    initialFocus_->setFocus(Qt::OtherFocusReason);
    if (!motion::enabled) return;
    auto* fade = new QGraphicsOpacityEffect(this);
    setGraphicsEffect(fade);
    auto* animate = new QPropertyAnimation(fade, "opacity", fade);
    animate->setDuration(165);
    animate->setEasingCurve(motion::Ease());
    animate->setStartValue(0.0);
    animate->setEndValue(1.0);
    connect(animate, &QPropertyAnimation::finished, fade, [fade] { fade->setEnabled(false); });
    animate->start(QAbstractAnimation::DeleteWhenStopped);
}
void TrayOverlay::dismiss() {
    if (isHidden()) return;
    hide();
    if (previous_ && previous_->isVisible()) previous_->setFocus(Qt::OtherFocusReason);
    deleteLater();
}
void TrayOverlay::openPage(const QString& page) {
    dismiss();
    emit navigate(page);
}
bool TrayOverlay::moveFocus(bool forward) {
    QWidget* start = QApplication::focusWidget();
    if (!start || !isAncestorOf(start)) start = this;
    auto* next = start;
    do {
        next = forward ? next->nextInFocusChain() : next->previousInFocusChain();
        if (isAncestorOf(next) && next->isEnabled() && next->isVisible() && (next->focusPolicy() & Qt::TabFocus)) {
            next->setFocus(forward ? Qt::TabFocusReason : Qt::BacktabFocusReason);
            return true;
        }
    } while (next != start);
    return true;
}
void TrayOverlay::mousePressEvent(QMouseEvent* event) {
    if (!panel_->geometry().contains(event->position().toPoint())) dismiss();
    event->accept();
}
void TrayOverlay::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(7,10,23,98));
    p.drawRoundedRect(rect(), 11, 11);
}
} // namespace desktop
