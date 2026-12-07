#ifndef ADMT_RECENTFILES_H
#define ADMT_RECENTFILES_H

#include <QStringList>

// Most-recently-used file list: newest first, no duplicates, capped.
class RecentFiles
{
public:
    static QStringList push(const QStringList &list, const QString &path, int max = 8);
};

#endif
