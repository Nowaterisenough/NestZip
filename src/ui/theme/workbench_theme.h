#pragma once

#include <QString>
#include <QColor>
#include "accent_color.h"

namespace desktop::theme {
// One palette for native controls, the stylesheet and custom item delegates.
struct Colors {
    const char *canvas, *bar, *surface, *field, *raised, *divider, *border;
    const char *text, *muted, *quiet, *accent, *blue, *selected, *outline;
    const char *drop, *dropEnd, *dash, *success, *amber, *error;
};
inline constexpr Colors Dark{
    "#1a1d22", "#1f2228", "#24282f", "#262b32", "#303740", "#343a43", "#3d444e",
    "#f2f5f9", "#a5afbc", "#939ead", "#60b0ff", "#0771e7", "#19324b", "#3598ff",
    "#20344d", "#1f2c3a", "#405f81", "#76d9b0", "#f5c785", "#ff969d"
};
inline constexpr Colors Light{
    "#f5f7fa", "#fbfcfe", "#ffffff", "#ffffff", "#e9eef5", "#dfe5eb", "#d3dbe4",
    "#192636", "#516376", "#617388", "#006acd", "#0969d5", "#e5f2ff", "#147df7",
    "#e7f3ff", "#f1f7fe", "#98bce1", "#08785b", "#995000", "#b03545"
};
inline Colors colors = Dark;

inline QString WorkbenchStyleSheet() {
    auto sheet = QStringLiteral(R"(
        QWidget { color: $text; accent-color: $blue; }
        QDialog { background: $canvas; }
        QFrame#trayHeader, QFrame#topNavigation, QWidget#workspaceBody { background: transparent; border: 0; }
        QLabel, QCheckBox { background: transparent; font-weight: 400; }
        QLabel[muted="true"], QLabel[settingDescription="true"] { color: $muted; }
        QLabel[cardTitle="true"] { font-weight: 600; }
        QLabel#mediaWarning { font-size: 12px; color: $amber; }
        QLabel#passwordError { color: $error; }
        QFrame[statModule="true"], QFrame[settingsCard="true"] {
            background: $surface; border: 1px solid $divider; border-radius: 8px;
        }
        QFrame[settingsRow="true"] { border: 0; border-bottom: 1px solid $divider; }
        QFrame[settingsLastRow="true"] { border-bottom: 0; }
        QDialog#releaseUpdateDialog, QDialog#shellProgress { background: transparent; }
        QFrame#sheet { background: $canvas; border: 1px solid $border; border-radius: 9px; }
        QFrame#heading { background: $bar; border: none; border-bottom: 1px solid $divider; border-top-left-radius: 9px; border-top-right-radius: 9px; }
        QFrame#actions { background: $bar; border: none; border-top: 1px solid $divider; border-bottom-left-radius: 9px; border-bottom-right-radius: 9px; }
        QLabel#notice { color: $muted; }
        QTextBrowser#releaseNotes { background: $surface; color: $text; border: 1px solid $divider; border-radius: 8px; padding: 5px 13px 12px; }
        QToolButton#notesRange { background: $field; border: 1px solid $border; color: $text; padding: 5px 10px; }
        QToolButton#notesRange:hover { background: $raised; }
        QToolButton#notesRange::menu-indicator { image: none; width: 0; }
        QFrame#overlayCard { background: $surface; border: 1px solid $border; border-radius: 9px; }
        QFrame[divider="true"] { background: $divider; border: 0; }
        QLabel[accent="true"] { color: $accent; }
        QFrame#switches { border-top: 1px solid $divider; }
        QFrame[dropZone="true"] { background: qlineargradient(x1:0, y1:0, x2:1, y2:0.5, stop:0 $drop, stop:1 $dropEnd); border: 1px dashed $dash; border-radius: 5px; }
        QFrame[statModule="true"][dropActive="true"] { border-color: $accent; background: $selected; }
        QTabBar[segmentedControl="true"] { background: transparent; border: 0; }
        QTabBar[segmentedControl="true"]::tab { background: transparent; border: 0; padding: 0; margin: 0; }
        QPushButton, QToolButton {
            background: $field; color: $text; border: 1px solid $border;
            border-radius: 5px; padding: 5px 10px; font-size: 13px;
        }
        QToolButton, QPushButton[flatAction="true"] {
            background: transparent; color: $muted; border: 1px solid transparent; padding: 3px 5px;
        }
        QToolButton { padding: 0; }
        QPushButton:hover, QToolButton:hover, QToolButton:checked, QPushButton[flatAction="true"]:hover {
            background: $raised; color: $text; border-color: $border;
        }
        QPushButton:pressed { background: $selected; padding-top: 6px; padding-bottom: 4px; }
        QPushButton[flatAction="true"]:pressed { background: $selected; padding: 4px 5px 2px; }
        QToolButton#closePopup:hover { background: #bd4152; border-color: #bd4152; }
        QPushButton[primary="true"] { background: $blue; color: white; border: 0; font-weight: 600; border-radius: 6px; }
        QPushButton[primary="true"]:hover { background: #177ef1; }
        QPushButton[primary="true"]:pressed { background: #0564cf; }
        QPushButton[startAction="true"] { font-size: 15px; }
        QPushButton#saveCurrentPassword:disabled { color: $quiet; }
        QPushButton[addAction="true"] { color: $accent; border-color: $dash; padding: 4px 11px; }
        QPushButton[addAction="true"]:hover { background: $selected; border-color: $outline; }
        QPushButton[addAction="true"]:pressed { padding: 5px 11px 3px; }
        QPushButton[link="true"], QToolButton#updateBadge {
            color: $accent; background: transparent; border: 0; padding: 0 2px; font-size: 13px;
        }
        QPushButton[link="true"]:hover { text-decoration: underline; }
        QToolButton#updateBadge { padding: 4px 8px; background: $selected; }
        QPushButton:disabled, QToolButton:disabled, QPushButton[addAction="true"]:disabled,
        QPushButton[flatAction="true"]:disabled { color: $quiet; border-color: transparent; }
        QPushButton[primary="true"]:disabled { background: $raised; color: $muted; border: 0; }
        QPushButton:focus, QToolButton:focus, QPushButton[primary="true"]:focus { border: 1px solid $accent; }
        QLineEdit, QComboBox {
            min-height: 24px; background: $field; border: 1px solid $border;
            color: $text; border-radius: 5px; padding: 2px 10px;
            placeholder-text-color: $quiet; selection-background-color: $blue; selection-color: white;
        }
        QFrame#overlayCard QLabel { background: transparent; }
        QLineEdit#extractDestination, QLineEdit#extractPassword { min-height: 32px; }
        QLineEdit#extractDestination, QLineEdit#compressDestination { placeholder-text-color: $text; }
        QLineEdit#compressDestination, QLineEdit#archiveName, QLineEdit#compressPassword, QComboBox#volumeSize { min-height: 28px; }
        QComboBox#volumeSize QLineEdit { placeholder-text-color: $text; }
        QComboBox { padding-right: 22px; }
        QComboBox::drop-down { width: 24px; border: 0; }
        QComboBox QAbstractItemView { background: $surface; color: $text; selection-background-color: $selected; selection-color: $text; }
        QComboBox:hover, QLineEdit:hover { border-color: $quiet; }
        QComboBox:focus, QLineEdit:focus { border-color: $outline; }
        QLineEdit:disabled, QComboBox:disabled { color: $quiet; }
        QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; border: 0; }
        QScrollBar:vertical { background: transparent; width: 5px; margin: 2px 0; }
        QScrollBar:horizontal { background: transparent; height: 5px; margin: 0 2px; }
        QScrollBar::handle { background: $border; border-radius: 2px; }
        QScrollBar::handle:vertical { min-height: 28px; }
        QScrollBar::handle:horizontal { min-width: 28px; }
        QScrollBar::handle:hover { background: $quiet; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: 0; }
        QScrollBar::add-page, QScrollBar::sub-page, QScrollBar[scrollable="false"]::handle { background: transparent; }
        QListWidget { background: $surface; color: $text; border: 0; selection-background-color: $selected; selection-color: $text; }
        QProgressBar { background: $raised; border: 0; border-radius: 3px; }
        QProgressBar::chunk { background: $accent; border-radius: 3px; }
        QProgressBar[paused="true"]::chunk { background: $amber; }
        QLabel#taskPercent { color: $accent; }
        QLabel#taskPercent[paused="true"] { color: $amber; }
        QLabel#resultPercent { color: $success; }
        QToolButton#sourceActions::menu-indicator, QToolButton#archiveActions::menu-indicator { image: none; width: 0; }
        QMenu, QToolTip { background: $surface; color: $text; border: 1px solid $border; padding: 5px; }
        QMenu::item { padding: 7px 20px; border-radius: 4px; }
        QMenu::item:selected { background: $raised; }
        QMenu::separator { height: 1px; background: $divider; margin: 4px; }
        QToolTip { padding: 7px 9px; }
    )");
    const auto& c = colors;
    const std::pair<const char*,const char*> tokens[] = {
        {"$canvas", c.canvas}, {"$bar", c.bar}, {"$surface", c.surface}, {"$field", c.field},
        {"$raised", c.raised}, {"$border", c.border}, {"$divider", c.divider}, {"$text", c.text},
        {"$muted", c.muted}, {"$quiet", c.quiet}, {"$accent", c.accent}, {"$blue", c.blue},
        {"$selected", c.selected}, {"$outline", c.outline}, {"$dropEnd", c.dropEnd}, {"$drop", c.drop}, {"$dash", c.dash},
        {"$success", c.success}, {"$amber", c.amber}, {"$error", c.error}
    };
    for (const auto& [key, value] : tokens) sheet.replace(QLatin1String(key), QLatin1String(value));
    return sheet;
}
} // namespace desktop::theme
