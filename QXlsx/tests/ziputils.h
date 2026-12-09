// ziputils.h

#ifndef QXLSX_TESTS_ZIPUTILS_H
#define QXLSX_TESTS_ZIPUTILS_H

#include <QByteArray>
#include <QList>
#include <QString>

// A deliberately small zip implementation, independent of whatever QXlsx uses internally, so the
// tests can inspect what QXlsx writes and hand it archives with known properties.
namespace ZipTest {

enum Method : quint16 {
    Stored   = 0,
    Deflated = 8,
};

struct Entry
{
    QByteArray name;
    QByteArray data;
    quint16 method   = Deflated;
    quint16 flags    = 0;
    bool isDirectory = false;
};

struct Archive
{
    bool ok = false;
    QString error;
    QList<Entry> entries;
    QByteArray comment;

    QStringList names() const;
    const Entry *find(const QByteArray &name) const;
};

struct WriteOptions
{
    QByteArray comment;
    bool utf8Flag = false;
};

quint32 crc32(const QByteArray &data);
QByteArray rawDeflate(const QByteArray &data, int level = -1);
bool rawInflate(const QByteArray &compressed, QByteArray *out);

// Parses through the central directory, cross-checks every local header and verifies sizes and
// CRCs. Fails on anything it does not understand, including zip64.
Archive read(const QByteArray &zip);

QByteArray write(const QList<Entry> &entries, const WriteOptions &options = WriteOptions());

Entry file(const QByteArray &name, const QByteArray &data, Method method = Deflated);
Entry directory(const QByteArray &name);

} // namespace ZipTest

#endif // QXLSX_TESTS_ZIPUTILS_H
