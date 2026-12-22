#include "dark_style.h"

#include <QPalette>
#include <QWidget>
#include <QApplication>
#include <QFont>
#include <QPainter>
#include <QStyleOption>
#include "workbench_theme.h"
#include "typography.h"

DarkStyle::DarkStyle(QStyle *style) : QProxyStyle(style) { }

void DarkStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                              const QWidget *widget) const
{
    const bool up = element == PE_IndicatorArrowUp || element == PE_IndicatorSpinUp;
    const bool down = element == PE_IndicatorArrowDown || element == PE_IndicatorSpinDown;
    if (!up && !down) {
        QProxyStyle::drawPrimitive(element, option, painter, widget);
        return;
    }
    const auto center = QRectF(option->rect).center();
    const auto color = option->state & State_Enabled ? QColor(desktop::theme::colors.muted) : QColor("#777e8d");
    const qreal direction = up ? -1.0 : 1.0;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(color, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    painter->drawPolyline(QPolygonF{QPointF(center.x() - 2.5, center.y() - direction),
                                    QPointF(center.x(), center.y() + direction * 1.5),
                                    QPointF(center.x() + 2.5, center.y() - direction)});
    painter->restore();
}

void DarkStyle::polish(QPalette &palette)
{
    namespace theme = desktop::theme;
    palette.setColor(QPalette::Window, QColor(theme::colors.canvas));
    palette.setColor(QPalette::WindowText, QColor(theme::colors.text));
    palette.setColor(QPalette::Base, QColor(theme::colors.field));
    palette.setColor(QPalette::AlternateBase, QColor(theme::colors.surface));
    palette.setColor(QPalette::ToolTipBase, QColor(theme::colors.raised));
    palette.setColor(QPalette::ToolTipText, QColor(theme::colors.text));
    palette.setColor(QPalette::Text, QColor(theme::colors.text));
    palette.setColor(QPalette::PlaceholderText, QColor(theme::colors.muted));
    palette.setColor(QPalette::Button, QColor(theme::colors.raised));
    palette.setColor(QPalette::ButtonText, QColor(theme::colors.text));
    palette.setColor(QPalette::BrightText, QColor("#ffffff"));
    palette.setColor(QPalette::Link, QColor(theme::colors.accent));
    palette.setColor(QPalette::Accent, QColor(theme::colors.accent));
    palette.setColor(QPalette::Highlight, QColor(theme::colors.blue));
    palette.setColor(QPalette::HighlightedText, QColor("#ffffff"));
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        palette.setColor(QPalette::Disabled, role, QColor(theme::colors.quiet));

    QProxyStyle::polish(palette);
}

void DarkStyle::polish(QWidget *widget)
{
    QProxyStyle::polish(widget);
}

void DarkStyle::polish(QApplication *app)
{
    QProxyStyle::polish(app);

    desktop::type::InstallFallbacks();
    app->setFont(desktop::type::Body());
}
