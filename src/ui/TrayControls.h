#pragma once
#include <QCheckBox>
#include <QFrame>
#include <QPushButton>
#include <QVariantAnimation>

class QAction;
class QToolButton;
class QLabel;
class QListWidget;

namespace desktop {

class Switch final : public QCheckBox {
public:
    Switch(const char* name, const QString& title = {});
protected:
    void paintEvent(QPaintEvent*) override;
    bool hitButton(const QPoint& pos) const override { return rect().contains(pos); }
    void showEvent(QShowEvent*) override;
private:
    QVariantAnimation slide_;
    qreal position_ = 0;
};

class StartButton final : public QPushButton {
public:
    explicit StartButton(bool compress);
protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent*) override;
private:
    QVariantAnimation sheen_, press_;
};

// The summary stays in place when rows are expanded. Only the list scrolls.
class SummaryButton;
class QueueCard final : public QFrame {
public:
    explicit QueueCard(bool compression);
    void setSummary(const QString& detail, const QString& tooltip, bool ignored);
    void setActiveDrop(bool active);
    void expand(bool visible);
    QPushButton *add, *folder, *clear, *undo, *test = nullptr;
    QAction *remove, *correct = nullptr, *refresh = nullptr;
    QToolButton* more;
    QListWidget* list;
private:
    QLabel* art_;
    SummaryButton* toggle_;
    int visibleHeight() const;
    QVariantAnimation reveal_, lift_;
    void updateHeight();
protected:
    bool eventFilter(QObject* object, QEvent* event) override;
};

} // namespace desktop
