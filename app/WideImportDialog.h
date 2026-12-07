#ifndef ADMT_WIDEIMPORTDIALOG_H
#define ADMT_WIDEIMPORTDIALOG_H

#include "CsvLoader.h"
#include <QDialog>

class QDoubleSpinBox;
class QLineEdit;

// Asks for the geometry of an ADMT "wide" table (Point,10m,20m,...).
class WideImportDialog : public QDialog
{
    Q_OBJECT
public:
    WideImportDialog(const QString &fileName, const WideFormatOptions &defaults, QWidget *parent = nullptr);
    WideFormatOptions options() const;

    // Default line id / offset guessed from a file name like "..._L03_wide.csv".
    static WideFormatOptions guessFromFileName(const QString &fileName, int fileIndex, double lineSpacing = 20.0);

private:
    QLineEdit *m_lineId;
    QDoubleSpinBox *m_spacing;
    QDoubleSpinBox *m_lineY;
};

#endif
