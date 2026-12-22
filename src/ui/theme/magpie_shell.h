#pragma once

#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <functional>
#include "workbench_theme.h"
#include "animated_navigation.h"
#include "layout_metrics.h"
#include "shell_icons.h"

namespace desktop {
class MagpieShell final : public QWidget {
public:
    QStackedWidget *pages;
    QVBoxLayout *bodyLayout;
    QLineEdit *search;
    QToolButton *appearance, *settings, *updateBadge, *closePopup;
    std::function<void(const QString &)> navigate;
    std::function<void()> quickSettings;

    explicit MagpieShell(const QIcon& mark, QWidget *parent) : QWidget(parent) {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto *title = new QFrame;
        title->setObjectName("trayHeader");
        title->setFixedHeight(metrics::HeaderHeight);
        auto *row = new QHBoxLayout(title);
        row->setContentsMargins(metrics::ContentInset, 3, 10, 0);
        row->setSpacing(2);
        auto *logo = new QLabel;
        logo->setPixmap(mark.pixmap(QSize(24,24), devicePixelRatioF()));
        row->addWidget(logo);
        row->addSpacing(7);
        auto *brand = new QLabel(QStringLiteral("NestZip"));
        brand->setProperty("brand", true);
        row->addWidget(brand, 1);
        auto tool = [row](const char* glyph, const char *name, const QString &tooltip) {
            auto *button = new QToolButton;
            button->setObjectName(QString::fromLatin1(name));
            button->setIcon(icons::line(glyph));
            button->setIconSize(QSize(17,17));
            button->setToolTip(tooltip); button->setAccessibleName(tooltip);
            button->setFixedSize(33, 32);
            row->addWidget(button);
            return button;
        };
        updateBadge = new QToolButton;
        updateBadge->setObjectName("updateBadge");
        updateBadge->setAccessibleName(QStringLiteral("查看软件更新"));
        updateBadge->hide();
        row->addWidget(updateBadge);
        appearance = tool(icons::Sun, "appearance", QStringLiteral("切换到浅色"));
        settings = tool(icons::Settings, "nav_settings", QStringLiteral("设置"));
        closePopup = tool(icons::Close, "closePopup", QStringLiteral("收起到托盘 (Esc)"));
        settings->setCheckable(true);
        connect(settings, &QToolButton::clicked, this, [this] {
            if (!settings->isChecked()) {
                if (navigate) navigate(previous_);
                return;
            }
            settings->setChecked(false);
            if (quickSettings) quickSettings();
        });
        layout->addWidget(title);

        auto *navigation = new QFrame(this);
        navigation->setObjectName("topNavigation");
        navigation->setFixedHeight(metrics::NavigationHeight);
        auto *bar = new QHBoxLayout(navigation);
        bar->setContentsMargins(0,0,0,0);
        primary_ = new NavigationStrip(true, navigation);
        primary_->setObjectName("centeredNavigation");
        auto *items = new QHBoxLayout(primary_);
        items->setContentsMargins(11,0,11,4); items->setSpacing(0);
        AddItem(items, "extract", QStringLiteral("解压"))->setIcon(icons::line(icons::Extract));
        AddItem(items, "compress", QStringLiteral("压缩"))->setIcon(icons::line(icons::Compress));
        AddItem(items, "tasks", QStringLiteral("任务"))->setIcon(icons::line(icons::Tasks));
        bar->addWidget(primary_);
        layout->addWidget(navigation);

        auto *body = new QWidget; body->setObjectName(QStringLiteral("workspaceBody"));
        bodyLayout = new QVBoxLayout(body); bodyLayout->setSpacing(0);
        header_ = new QWidget; header_->setFixedHeight(40);
        auto *header = headerLayout_ = new QHBoxLayout(header_); header->setContentsMargins(0, 0, 0, 0); header->setSpacing(12);
        auto *children = new NavigationStrip(false);
        children->setObjectName(QStringLiteral("settingsChildren"));
        auto *childRow = new QHBoxLayout(children); childRow->setContentsMargins(0, 0, 0, 0); childRow->setSpacing(4);
        AddItem(childRow, "general", QStringLiteral("常规"), true);
        AddItem(childRow, "passwords", QStringLiteral("密码"), true);
        AddItem(childRow, "about", QStringLiteral("关于"), true);
        header->addWidget(children); header->addStretch();
        search = new QLineEdit; search->setObjectName(QStringLiteral("searchSettings"));
        search->setPlaceholderText(QStringLiteral("查找设置")); search->setAccessibleName(search->placeholderText());
        search->setClearButtonEnabled(true); search->setFixedSize(180, 27); header->addWidget(search);
        bodyLayout->addWidget(header_);
        pages = new QStackedWidget; pages->setObjectName(QStringLiteral("workspacePages"));
        bodyLayout->addWidget(pages, 1); layout->addWidget(body, 1);
        Select(QStringLiteral("extract"));
    }

    void Select(const QString &id) {
        const auto key = id == "settings" ? QStringLiteral("general") : id;
        const bool inSettings = key == "general" || key == "about" || key == "passwords";
        for (auto *button : buttons_) button->setChecked(button->property("pageId").toString() == key);
        if (inSettings) primary_->ClearSelection();
        else previous_ = key;
        settings->setChecked(inSettings);
        header_->setVisible(inSettings);
        bodyLayout->setContentsMargins(0, 0, 0, 0);
        AlignHeader();
    }
protected:
    void resizeEvent(QResizeEvent *event) override { QWidget::resizeEvent(event); AlignHeader(); }
private:
    void AlignHeader() {
        const int margin = metrics::ContentInset;
        headerLayout_->setContentsMargins(std::max(0, margin - 6), 0, margin + 2, 0);
    }
    QPushButton *AddItem(QBoxLayout *layout, const char *id, const QString &text, bool child = false) {
        auto *button = new NavigationButton(text, child);
        button->setObjectName(QStringLiteral("nav_%1").arg(QString::fromLatin1(id)));
        button->setProperty("navItem", true); button->setProperty("navChild", child);
        button->setProperty("pageId", QString::fromLatin1(id)); button->setAccessibleName(text);
        button->setCheckable(true); button->setFixedHeight(child ? 28 : 36);
        button->setSizePolicy(!child ? QSizePolicy::Expanding : QSizePolicy::Minimum, QSizePolicy::Fixed);
        layout->addWidget(button, !child ? 1 : 0);
        static_cast<NavigationStrip *>(layout->parentWidget())->AddButton(button);
        buttons_.append(button);
        connect(button, &QPushButton::clicked, this, [this, key = QString::fromLatin1(id)] {
            if (navigate) navigate(key);
        });
        return button;
    }
    QString previous_ = QStringLiteral("extract");
    QWidget *header_;
    QHBoxLayout *headerLayout_;
    NavigationStrip *primary_;
    QList<QPushButton *> buttons_;
};
} // namespace desktop
