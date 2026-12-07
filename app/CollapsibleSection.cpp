#include "CollapsibleSection.h"
#include <QLayout>
#include <QToolButton>
#include <QVBoxLayout>

CollapsibleSection::CollapsibleSection(const QString &title, QWidget *parent) : QFrame(parent)
{
    m_header = new QToolButton;
    m_header->setObjectName("sectionHeader");
    m_header->setText(title);
    m_header->setCheckable(true);
    m_header->setChecked(true);
    m_header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_header->setArrowType(Qt::DownArrow);
    m_header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_header->setCursor(Qt::PointingHandCursor);

    m_content = new QWidget;

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(4, 2, 4, 4);
    lay->setSpacing(0);
    lay->addWidget(m_header);
    lay->addWidget(m_content);

    connect(m_header, &QToolButton::toggled, this, &CollapsibleSection::setExpanded);
}

void CollapsibleSection::setContentLayout(QLayout *layout)
{
    layout->setContentsMargins(8, 2, 8, 6);
    m_content->setLayout(layout);
}

bool CollapsibleSection::isExpanded() const { return m_header->isChecked(); }

void CollapsibleSection::setExpanded(bool expanded)
{
    if (m_header->isChecked() != expanded) {
        m_header->setChecked(expanded);  // re-enters through toggled()
        return;
    }
    m_header->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
    m_content->setVisible(expanded);
    emit expandedChanged(expanded);
}
