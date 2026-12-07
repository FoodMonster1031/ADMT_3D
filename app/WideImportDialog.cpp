#include "WideImportDialog.h"
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>

WideImportDialog::WideImportDialog(const QString &fileName, const WideFormatOptions &d, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Import ADMT line table"));
    auto *form = new QFormLayout(this);
    form->addRow(new QLabel(tr("<b>%1</b> has no coordinates.<br>Specify the survey line geometry:")
                                .arg(QFileInfo(fileName).fileName())));
    m_lineId = new QLineEdit(d.lineId, this);
    m_spacing = new QDoubleSpinBox(this);
    m_spacing->setRange(0.1, 1000);
    m_spacing->setSuffix(" m");
    m_spacing->setValue(d.pointSpacing);
    m_lineY = new QDoubleSpinBox(this);
    m_lineY->setRange(-100000, 100000);
    m_lineY->setSuffix(" m");
    m_lineY->setValue(d.lineY);
    form->addRow(tr("Line ID"), m_lineId);
    form->addRow(tr("Point spacing"), m_spacing);
    form->addRow(tr("Line offset (Y)"), m_lineY);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    form->addRow(bb);
}

WideFormatOptions WideImportDialog::options() const
{
    WideFormatOptions o;
    o.lineId = m_lineId->text().trimmed();
    o.pointSpacing = m_spacing->value();
    o.lineY = m_lineY->value();
    return o;
}

WideFormatOptions WideImportDialog::guessFromFileName(const QString &fileName, int fileIndex, double lineSpacing)
{
    WideFormatOptions o;
    static const QRegularExpression re(QStringLiteral("L(\\d+)"), QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = re.match(QFileInfo(fileName).completeBaseName());
    const int lineNo = m.hasMatch() ? m.captured(1).toInt() : fileIndex + 1;
    o.lineId = QString("L%1").arg(lineNo, 2, 10, QLatin1Char('0'));
    o.lineY = (lineNo - 1) * lineSpacing;
    return o;
}
