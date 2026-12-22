#pragma once

#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QScreen>
#include <QStringList>

namespace desktop::type {
// Qt's native Windows fallback order, calibrated against the 110% Magpie reference.
inline constexpr qreal Scale = 1.10;
inline qreal Points(qreal pixels) {
    // Qt uses 72 logical DPI on Cocoa and 96 on Windows and offscreen.
    const auto* screen = QGuiApplication::primaryScreen();
    return pixels * Scale * 72.0 / (screen ? screen->logicalDotsPerInchY() : 96.0);
}
inline QStringList Families() {
#ifdef Q_OS_MACOS
    return {QStringLiteral("Helvetica Neue"), QStringLiteral("PingFang SC")};
#else
    return {QStringLiteral("Segoe UI"), QStringLiteral("Segoe UI Variable Text"),
            QStringLiteral("Microsoft YaHei UI"), QStringLiteral("Microsoft YaHei")};
#endif
}
// Core Text's dark-on-light and light-on-dark antialiasing differs from
// Chromium. A lighter regular face keeps compact labels distinct from titles.
#ifdef Q_OS_MACOS
inline constexpr auto BodyWeight = QFont::Light;
#else
inline constexpr auto BodyWeight = QFont::Normal;
#endif
inline QFont Font(qreal cssPixels, QFont::Weight weight = BodyWeight, qreal spacingEm = 0) {
    QFont font;
    font.setFamilies(Families());
    // Point sizes preserve fractional CSS pixels; setPixelSize would round them.
    font.setPointSizeF(Points(cssPixels));
    font.setWeight(weight);
    font.setLetterSpacing(QFont::AbsoluteSpacing, spacingEm * cssPixels * Scale);
    return font;
}
inline QFont Body() { return Font(13); }
// Native Qt's 500 Han fallback is regular; 600 matches the reference's visible strokes.
inline QFont RowTitle() { return Font(13, QFont::DemiBold, -.005); }
inline QFont Detail() { return Font(11.5); }
inline QFont Navigation(bool child, bool selected) {
    if (child) return Font(11, QFont::DemiBold, .05);
    return Font(12.7, selected ? QFont::Medium : BodyWeight);
}
inline void InstallFallbacks() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QFontDatabase::setApplicationFallbackFontFamilies(QChar::Script_Han,
#ifdef Q_OS_MACOS
        {QStringLiteral("PingFang SC")});
#else
        {QStringLiteral("Microsoft YaHei UI"), QStringLiteral("Microsoft YaHei")});
#endif
#endif
}
inline QString StyleSheet() {
    auto pt = [](qreal pixels) { return QString::number(Points(pixels), 'f', 4) + "pt"; };
    return QStringLiteral(R"(
        QWidget { font-family: "$families"; font-size: $body; font-weight: $regular; }
        QLabel, QCheckBox, QLineEdit, QComboBox, QPushButton { font-weight: $regular; }
        QLabel[fieldTitle="true"] { font-weight: 400; font-size: 13.5px; }
        QLabel[muted="true"] { font-weight: $regular; }
        QPushButton[primary="true"] { font-weight: 600; }
        QLabel[cardTitle="true"] { font-size: $body; font-weight: 600; }
        QLabel[muted="true"] { font-size: $small; }
        QLabel[sectionTitle="true"] { font-size: $section; }
        QLabel[settingDescription="true"] { font-size: $detail; font-weight: 400; }
        QLabel[brand="true"] { font-size: 17px; font-weight: 600; letter-spacing: -0.3px; }
        QLabel[statValue="true"] { font-size: 14px; font-weight: 600; }
        QPushButton[navItem="true"] { font-size: $navigation; font-weight: 400; }
        QPushButton[navChild="true"] { font-size: $section; font-weight: 600; }
        QLineEdit#searchSettings { font-size: $small; min-height: 0; padding: 0 9px; }
        QToolTip { font-size: $small; }
    )").replace("$regular", QString::number(int(BodyWeight))).replace("$families", Families().join(QStringLiteral("\", \""))).replace("$body", pt(13)).replace("$small", pt(12)).replace("$detail", pt(11.5))
       .replace("$navigation", pt(12.5)).replace("$section", pt(11));
}
}
