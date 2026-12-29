#pragma once
#include <QStringList>
class QApplication;

int RunExplorerCommand(QApplication& app, const QString& command, const QStringList& paths);
