#pragma once
#include <QPointer>
#include <QWidget>

class ArchiveController;
class QFrame;
class QVBoxLayout;

namespace desktop {

// In-panel overlays leave the page, queue and scroll position intact.
class TrayOverlay final : public QWidget {
    Q_OBJECT
public:
    enum class Kind { Settings, Passwords, Cancel };
    TrayOverlay(Kind kind, ArchiveController& controller, QWidget* parent);
    void present();
    void dismiss();
    bool moveFocus(bool forward);

signals:
    void navigate(const QString& page);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent*) override;

private:
    void addSwitch(const char* name, const QString& title, bool& value);
    void addSettings();
    void addPasswords();
    void addCancellation();
    void openPage(const QString& page);

    ArchiveController& controller_;
    QFrame* panel_;
    QVBoxLayout* body_;
    QPointer<QWidget> previous_;
    QWidget* initialFocus_;
};
} // namespace desktop
