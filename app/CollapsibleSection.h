#ifndef ADMT_COLLAPSIBLESECTION_H
#define ADMT_COLLAPSIBLESECTION_H

#include <QFrame>

class QLayout;
class QToolButton;

// Card with a clickable header that shows / hides its content.
class CollapsibleSection : public QFrame
{
    Q_OBJECT
public:
    explicit CollapsibleSection(const QString &title, QWidget *parent = nullptr);

    void setContentLayout(QLayout *layout);
    QWidget *content() const { return m_content; }
    bool isExpanded() const;

public slots:
    void setExpanded(bool expanded);

signals:
    void expandedChanged(bool expanded);

private:
    QToolButton *m_header = nullptr;
    QWidget *m_content = nullptr;
};

#endif
