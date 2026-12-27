#pragma once

#include <QDialog>
#include <QIcon>
#include <QImage>
#include <QList>

class AquaButton;
class QCheckBox;
class QLabel;
class QLineEdit;

class MacDialog : public QDialog {
    Q_OBJECT
public:
    explicit MacDialog(QWidget *parent = nullptr, bool whiteBody = false);
    QWidget *body() const { return m_body; }
    void setLightsEnabled(bool close, bool minimize, bool zoom);
    void setWhiteBody(bool on);
    void setUnifiedToolbar(bool on) { m_unified = on; update(); }
    static int titleHeight() { return 22; }

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void changeEvent(QEvent *e) override;
    QRect frameRect() const;
    QRectF lightRect(int i) const;
    bool m_shadowOn = true;

private:
    QWidget *m_body;
    bool m_white = false;
    bool m_unified = false;
    bool m_enabled[3] = {true, false, false};
    int m_pressed = -1;
    bool m_hoverLights = false;
    QImage m_shadow;
    bool m_shadowActive = true;
    QPoint m_pressPos;
    bool m_dragArmed = false;
};

class FinderAlert : public MacDialog {
    Q_OBJECT
public:
    explicit FinderAlert(QWidget *parent = nullptr);

    void setTitle(const QString &title);
    void setMessage(const QString &text);
    QString message() const;
    void setInformativeText(const QString &text);
    void setCheckBox(const QString &text);
    bool isChecked() const;
    void setIcon(const QIcon &icon);
    void setCaution(bool on);
    void setStandard(bool on);
    void setIconVisible(bool on);
    QLineEdit *addTextField(const QString &text, bool password = false);
    QString textValue() const;

    enum Place { Right, Left };
    int addButton(const QString &text, Place place = Right, const QString &toolTip = QString());
    void setCancelButton(int index) { m_cancel = index; }
    int run();

protected:
    void paintEvent(QPaintEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void showEvent(QShowEvent *e) override;

private:
    void relayout();
    QIcon m_icon;
    bool m_caution = false;
    int m_iconSize = 48;
    bool m_iconVisible = true;
    QLabel *m_message;
    QLabel *m_informative;
    QCheckBox *m_check = nullptr;
    QLineEdit *m_field = nullptr;
    struct Button {
        AquaButton *button;
        Place place;
    };
    QList<Button> m_buttons;
    int m_cancel = -1;
    int m_clicked = -1;
};

namespace Alerts {
QString fieldStyle();
void warning(QWidget *parent, const QString &message, const QString &informative = QString());
bool confirm(QWidget *parent, const QString &message, const QString &informative, const QString &confirmText,
             bool caution = false, const QIcon &icon = QIcon());
QString getText(QWidget *parent, const QString &title, const QString &message, const QString &text, bool *ok,
                bool password = false, const QString &acceptText = QString());
}
