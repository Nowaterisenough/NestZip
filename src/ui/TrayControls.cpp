#include "TrayControls.h"
#include "theme/magpie_motion.h"
#include "theme/shell_icons.h"
#include "theme/typography.h"
#include <QApplication>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIconEngine>
#include <QKeySequence>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QMenu>
#include <QToolButton>
#include <QScrollBar>
#include <QGraphicsDropShadowEffect>
#include <QStyle>
#include <QSvgRenderer>
#include <QVBoxLayout>

namespace desktop {
namespace icons {
// Resolve ink when painting, so existing buttons also follow theme changes.
class LineEngine final : public QIconEngine {
public:
    LineEngine(const char* path, Ink ink) : path_(path), ink_(ink) {}
    QIconEngine* clone() const override { return new LineEngine(path_, ink_); }

    void paint(QPainter* p, const QRect& r, QIcon::Mode mode, QIcon::State) override {
        const auto& c = theme::colors;
        const char* color = mode == QIcon::Disabled ? c.quiet :
            ink_ == Ink::Success ? c.success : ink_ == Ink::Amber ? c.amber :
            ink_ == Ink::White ? "#ffffff" : ink_ == Ink::Accent ? c.accent : mode == QIcon::Active ? c.text : c.muted;
        const auto svg = QByteArray("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path fill='none' stroke='")
            + color + "' stroke-width='1.7' stroke-linejoin='round' stroke-linecap='round' d='" + path_ + "'/></svg>";
        QSvgRenderer(svg).render(p, QRectF(r));
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap pixels(size);
        pixels.fill(Qt::transparent);
        QPainter p(&pixels);
        paint(&p, pixels.rect(), mode, state);
        return pixels;
    }
private:
    const char* path_;
    Ink ink_;
};
QIcon line(const char* path, Ink ink) { return QIcon(new LineEngine(path, ink)); }
} // namespace icons

Switch::Switch(const char* name, const QString& title) : QCheckBox(title), slide_(this) {
    setObjectName(QString::fromLatin1(name));
    setAccessibleName(title);
    if (title.isEmpty()) setFixedSize(40, 28);
    else {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFixedHeight(39);
    }
    setMouseTracking(true);
    connect(&slide_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        position_ = v.toReal(); update();
    });
    connect(this, &QCheckBox::toggled, this, [this](bool on) {
        motion::Animate(slide_, position_, on ? 1.0 : 0.0, isVisible() ? 200 : 0);
    });
}
void Switch::showEvent(QShowEvent* e) {
    QCheckBox::showEvent(e);
    slide_.stop();
    position_ = isChecked() ? 1 : 0;
}
void Switch::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto& c = theme::colors;
    if (!isEnabled()) p.setOpacity(.54);
    p.setPen(QColor(c.text));
    p.drawText(rect().adjusted(0,0,-44,0), Qt::AlignVCenter | Qt::AlignLeft, text());
    const QRectF track(width() - 36., (height() - 19.) / 2., 36, 19);
    const QColor blue(c.blue);
    p.setPen(QPen(theme::Blend(QColor(c.quiet), blue, position_), 1));
    auto fill = blue; fill.setAlphaF(position_); p.setBrush(fill);
    p.drawRoundedRect(track.adjusted(.5, .5, -.5, -.5), 9, 9);
    p.setPen(Qt::NoPen);
    p.setBrush(theme::Blend(QColor(c.muted), Qt::white, position_));
    const double radius = isDown() ? 6.9 : underMouse() && isEnabled() ? 6 : 5.5;
    p.drawEllipse(QPointF(track.left() + 9.5 + 17 * position_, track.center().y()), radius, radius);
    if (hasFocus() && testAttribute(Qt::WA_KeyboardFocusChange)) {
        p.setPen(QColor(c.accent)); p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5), 5, 5);
    }
}

StartButton::StartButton(bool compress) : QPushButton(compress ? QStringLiteral("开始压缩") : QStringLiteral("开始解压")) {
    setObjectName(compress ? "startCompression" : "startExtraction");
    setProperty("primary", true);
    setProperty("startAction", true);
    setIcon(icons::line(compress ? icons::Compress : icons::Extract, icons::Ink::White));
    setIconSize({19,19});
    setFixedHeight(42);
    for (auto* animation : {&sheen_, &press_})
        connect(animation, &QVariantAnimation::valueChanged, this, [this] { update(); });
    connect(this, &QPushButton::pressed, this, [this] { motion::Animate(press_, 0., 1., 75); });
    connect(this, &QPushButton::released, this, [this] {
        motion::Animate(press_, press_.currentValue(), 0., 175);
    });
}
void StartButton::enterEvent(QEnterEvent* event) {
    QPushButton::enterEvent(event);
    if (isEnabled() && motion::enabled) motion::Animate(sheen_, -.45, 1.45, 670);
}
void StartButton::leaveEvent(QEvent* event) {
    QPushButton::leaveEvent(event);
    sheen_.stop();
    update();
}
void StartButton::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto& c = theme::colors;
    const qreal down = isEnabled() ? press_.currentValue().toReal() : 0.;
    p.translate(0, down);
    const QRectF bounds = QRectF(rect()).adjusted(down*2, 0, -down*2, -down);
    QPainterPath shape;
    shape.addRoundedRect(bounds, 6, 6);
    auto base = QColor(c.blue);
    if (!isEnabled()) base = theme::Blend(QColor(c.canvas), base, .46);
    else if (underMouse()) base = theme::Blend(base, Qt::white, .08);
    base = theme::Blend(base, Qt::black, .10*down);
    QLinearGradient gradient(0, 0, 0, height());
    gradient.setColorAt(0, theme::Blend(base, Qt::white, .05));
    gradient.setColorAt(1, theme::Blend(base, Qt::black, .02));
    p.fillPath(shape,gradient);
    if (isEnabled() && sheen_.state() == QAbstractAnimation::Running) {
        const int x = qRound(width()*sheen_.currentValue().toReal());
        QLinearGradient glint(x-140, 0, x+130, height());
        glint.setColorAt(0,Qt::transparent);
        glint.setColorAt(.5,QColor(255,255,255,35));
        glint.setColorAt(1,Qt::transparent);
        p.fillPath(shape,glint);
    }
    if (hasFocus() && testAttribute(Qt::WA_KeyboardFocusChange)) {
        p.setPen(QColor(c.accent));
        p.drawRoundedRect(bounds.adjusted(.5,.5,-.5,-.5), 6, 6);
    }
    if (!isEnabled()) p.setOpacity(.5);
    p.setPen(Qt::white);
    const auto textWidth = p.fontMetrics().horizontalAdvance(text());
    const int start = (width()-textWidth-26)/2;
    icon().paint(&p,start, (height()-19)/2,19,19);
    p.drawText(QRect(start+26,0,textWidth+2,height()), Qt::AlignLeft | Qt::AlignVCenter, text());
    p.setOpacity(isEnabled() ? .78 : .4);
    p.setFont(type::Font(11));
    p.drawText(rect().adjusted(0,0,-14,0), Qt::AlignVCenter | Qt::AlignRight,
               QKeySequence(Qt::CTRL | Qt::Key_Return).toString(QKeySequence::NativeText));
}

// One hit target for the count, size and chevron. Long summaries must never
// displace the actions on the right.
class SummaryButton final : public QPushButton {
public:
    SummaryButton() {
        setCheckable(true);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        setFixedHeight(32);
        setProperty("flatAction", true);
    }
    void setItems(int count, const QString& detail, const QString& tooltip) {
        count_ = count;
        detail_ = detail;
        title_ = count ? QStringLiteral("%1 项").arg(count) : QString{};
        setAccessibleName(title_ + " " + detail);
        setToolTip(tooltip.isEmpty() ? detail : tooltip);
        setEnabled(count > 0);
        update();
    }
protected:
    void paintEvent(QPaintEvent* event) override {
        QPushButton::paintEvent(event);
        QPainter painter(this);
        int x = 6;
        if (count_) {
            painter.setFont(type::RowTitle());
            painter.setPen(QColor(isChecked() ? theme::colors.accent : theme::colors.text));
            painter.drawText(rect().adjusted(x,0,0,0), Qt::AlignLeft | Qt::AlignVCenter, title_);
            x += painter.fontMetrics().horizontalAdvance(title_) + 9;
        }
        painter.setPen(QColor(theme::colors.muted));
        painter.setFont(type::Font(12));
        const auto available = width() - x - (count_ ? 27 : 5);
        const auto text = painter.fontMetrics().elidedText(detail_, Qt::ElideRight, available);
        painter.drawText(rect().adjusted(x,0,0,0), Qt::AlignLeft | Qt::AlignVCenter, text);
        if (count_) {
            x += painter.fontMetrics().horizontalAdvance(text) + 7;
            icons::line(isChecked() ? "m6 15 6-6 6 6" : icons::Down).paint(&painter, x, 8, 16, 16);
        }
    }
private:
    int count_ = 0;
    QString title_, detail_;
};

QueueCard::QueueCard(bool compression) : reveal_(this), lift_(this) {
    setObjectName(compression ? "sourceDropZone" : "archiveDropZone");
    setProperty("statModule", true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* box = new QVBoxLayout(this);
    box->setContentsMargins(10,10,10,0); box->setSpacing(0);
    auto* zone = new QFrame;
    zone->setProperty("dropZone", true);
    zone->setFixedHeight(80);
    zone->installEventFilter(this);
    auto* drop = new QHBoxLayout(zone);
    drop->setContentsMargins(0,0,6,0); drop->setSpacing(12);
    drop->addStretch();
    auto* space = new QWidget; space->setFixedSize(69,70);
    art_ = new QLabel(space); art_->resize(69,59); art_->move(0,5);
    QPixmap folderArt(138,118); folderArt.fill(Qt::transparent);
    QPainter painter(&folderArt);
    QSvgRenderer(QStringLiteral(":/art/DropFolder.svg")).render(&painter);
    painter.end(); folderArt.setDevicePixelRatio(2); art_->setPixmap(folderArt);
    auto* shadow = new QGraphicsDropShadowEffect(art_);
    shadow->setColor(QColor(16,24,57,48));
    shadow->setBlurRadius(8);
    shadow->setOffset(0,3);
    art_->setGraphicsEffect(shadow);
    drop->addWidget(space);
    connect(&lift_, &QVariantAnimation::valueChanged, art_, [this](const QVariant& value) { art_->move(0, value.toInt()); });
    auto button = [](const char* id, const QString& text, const char* icon, bool add = false) {
        auto* b = new QPushButton(text);
        b->setObjectName(QString::fromLatin1(id));
        b->setProperty(add ? "addAction" : "flatAction", true);
        if (icon) b->setIcon(icons::line(icon, add ? icons::Ink::Accent : icons::Ink::Muted));
        b->setIconSize({16,16});
        b->setFixedHeight(add ? 32 : 30);
        return b;
    };
    add = button(compression ? "addSource" : "addArchive", QStringLiteral("添加文件"), icons::Plus, true);
    folder = button(compression ? "addFolder" : "addExtractionFolder", QStringLiteral("添加文件夹"), icons::FolderAdd, true);
    drop->addWidget(add); drop->addWidget(folder); drop->addStretch();
    box->addWidget(zone);

    auto* summary = new QHBoxLayout;
    summary->setContentsMargins(0,6,0,6); summary->setSpacing(3);
    toggle_ = new SummaryButton;
    toggle_->setObjectName(compression ? "sourceSummary" : "archiveSummary");
    summary->addWidget(toggle_, 1);
    if (!compression) {
        test = button("testArchives", QStringLiteral("检测"), icons::Shield);
        test->setToolTip(QStringLiteral("检测完整性"));
        test->setAccessibleName(test->toolTip());
        summary->addWidget(test);
    }
    clear = button(compression ? "clearSources" : "clearArchives", QStringLiteral("清空"), icons::Trash);
    summary->addWidget(clear);
    undo = button(compression ? "undoSources" : "undoArchives", QStringLiteral("撤销"), nullptr);
    undo->setProperty("link",true); undo->hide();
    summary->addWidget(undo);
    box->addLayout(summary);

    more = new QToolButton;
    more->setObjectName(compression ? "sourceActions" : "archiveActions");
    more->setAccessibleName(QStringLiteral("文件操作"));
    more->setToolTip(more->accessibleName());
    more->setFixedSize(26,26);
    more->setIcon(icons::line(icons::More));
    more->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(more);
    more->setMenu(menu);
    more->hide();
    summary->addWidget(more);

    list = new QListWidget;
    list->setObjectName(compression ? "sourceList" : "archiveList");
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setFrameShape(QFrame::NoFrame);
    list->setContextMenuPolicy(Qt::ActionsContextMenu);
    auto command = [&](const char* id, const QString& text, const char* path) {
        auto* it = menu->addAction(icons::line(path), text);
        it->setObjectName(QString::fromLatin1(id));
        list->addAction(it);
        return it;
    };
    if (!compression) {
        refresh = command("refreshArchives", QStringLiteral("重新识别"), icons::Redo);
        correct = command("correctName", QStringLiteral("修正名称"), icons::File);
    }
    remove = command(compression ? "removeSource" : "removeArchive", QStringLiteral("移除选中项"), icons::Close);
    remove->setShortcut(QKeySequence::Delete);
    remove->setShortcutContext(Qt::WidgetShortcut);
    list->setFixedHeight(0);
    list->hide();
    box->addWidget(list);
    connect(&reveal_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        list->setFixedHeight(v.toInt()); updateGeometry();
    });
    connect(&reveal_, &QVariantAnimation::finished, this, [this] {
        list->setVisible(toggle_->isChecked());
        if (!toggle_->isChecked()) list->scrollToTop();
    });
    connect(toggle_, &QPushButton::toggled, this, [this](bool open) {
        more->setVisible(open);
        updateHeight();
    });
}
bool QueueCard::eventFilter(QObject* object, QEvent* event) {
    if (event->type() == QEvent::Enter || event->type() == QEvent::Leave)
        motion::Animate(lift_, art_->y(), event->type() == QEvent::Enter ? 1 : 5, 200);
    return QFrame::eventFilter(object, event);
}
int QueueCard::visibleHeight() const {
    int height = 0;
    for (int i = 0; i < std::min(4, list->count()); ++i) height += list->sizeHintForRow(i);
    return height;
}
void QueueCard::updateHeight() {
    const int target = toggle_->isChecked() ? visibleHeight() : 0;
    if (target > 0) list->show();
    motion::Animate(reveal_, list->height(), target, isVisible() ? 280 : 0);
}
void QueueCard::expand(bool visible) { toggle_->setChecked(visible && list->count()); }
void QueueCard::setSummary(const QString& detail, const QString& tooltip, bool ignored) {
    const int count = list->count();
    toggle_->setItems(count, count || ignored ? detail : QStringLiteral("拖入文件或文件夹"), tooltip);
    if (test) test->setVisible(count);
    clear->setVisible(count || ignored);
    if (!count) expand(false);
    else if (toggle_->isChecked()) updateHeight();
}
void QueueCard::setActiveDrop(bool active) {
    if (property("dropActive").toBool() == active) return;
    setProperty("dropActive", active);
    style()->unpolish(this); style()->polish(this); update();
    motion::Animate(lift_, art_->y(), active ? 1 : 5, 180);
}
} // namespace desktop
