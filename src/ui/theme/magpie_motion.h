#pragma once

#include <QEasingCurve>
#include <QPainter>
#include <QPainterPath>
#include <QVariantAnimation>
#include "workbench_theme.h"

namespace desktop::motion {
// Magpie 0.1.1559: app.js THUMB_MS / THUMB_EASE and app.css --ease / :active.
inline bool enabled = true;
inline constexpr int SlideMs = 280;
inline constexpr int TextMs = 180;
inline constexpr int PressMs = 140;
inline constexpr qreal PressScale = .96;
inline QEasingCurve Ease() {
    QEasingCurve curve(QEasingCurve::BezierSpline);
    curve.addCubicBezierSegment({.2, .8}, {.2, 1}, {1, 1});
    return curve;
}
inline void Animate(QVariantAnimation &animation, const QVariant &from, const QVariant &to, int milliseconds) {
    animation.stop();
    animation.setDuration(enabled ? milliseconds : 0);
    animation.setEasingCurve(Ease());
    animation.setStartValue(from);
    animation.setEndValue(to);
    animation.start();
}
} // namespace desktop::motion
