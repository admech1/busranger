// Documentation: a place for each kind of document about the card. Empty until the user puts files in; they stay on this computer.
#pragma once
#include <QWidget>

class QLabel;
class QListWidget;
class QPushButton;

class DocsPanel : public QWidget {
    Q_OBJECT
public:
    explicit DocsPanel(QWidget *parent = nullptr);
    static QStringList kinds();                        // as shown
    void select(int kind);
    int count(int kind) const;
    QStringList import(int kind, const QStringList &files);   // -> one line for each file that was not taken
    static QString folder(int kind);                   // in this program's own data, never in its folder
    static QString accepted();                         // "PDF, PNG, ..."
    QString message() const;
signals:
    void changed();
protected:
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
private:
    void refresh();
    void take(const QStringList &files);
    QString current() const;
    QListWidget *kinds_, *files_;
    QLabel *empty_, *msg_;
    QPushButton *open_, *remove_;
};
