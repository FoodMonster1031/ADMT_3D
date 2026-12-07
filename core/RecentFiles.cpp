#include "RecentFiles.h"
#include <QDir>

QStringList RecentFiles::push(const QStringList &list, const QString &path, int max)
{
    const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
#ifdef Q_OS_WIN
    const Qt::CaseSensitivity cs = Qt::CaseInsensitive;  // Windows paths ignore case
#else
    const Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    QStringList out;
    out << clean;
    for (const QString &p : list)
        if (out.size() < max && QString::compare(QDir::cleanPath(QDir::fromNativeSeparators(p)), clean, cs) != 0)
            out << p;
    return out;
}
