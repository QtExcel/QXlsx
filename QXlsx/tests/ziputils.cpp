// ziputils.cpp

#include "ziputils.h"

#include <QSet>
#include <QStringList>

namespace ZipTest {

namespace {

const quint32 LocalHeaderSignature   = 0x04034b50;
const quint32 CentralHeaderSignature = 0x02014b50;
const quint32 EndOfCentralSignature  = 0x06054b50;
const int LocalHeaderSize            = 30;
const int CentralHeaderSize          = 46;
const int EndOfCentralSize           = 22;

quint16 readU16(const QByteArray &d, qsizetype pos)
{
    return quint16(uchar(d.at(pos))) | quint16(quint16(uchar(d.at(pos + 1))) << 8);
}

quint32 readU32(const QByteArray &d, qsizetype pos)
{
    return quint32(readU16(d, pos)) | (quint32(readU16(d, pos + 2)) << 16);
}

void appendU16(QByteArray &d, quint16 v)
{
    d.append(char(v & 0xff));
    d.append(char(v >> 8));
}

void appendU32(QByteArray &d, quint32 v)
{
    appendU16(d, quint16(v & 0xffff));
    appendU16(d, quint16(v >> 16));
}

class Inflater
{
public:
    Inflater(const QByteArray &in, QByteArray *out)
        : m_in(in)
        , m_out(out)
    {
    }

    bool run()
    {
        int last = 0;
        do {
            last           = bits(1);
            const int type = bits(2);
            if (type == 0)
                stored();
            else if (type == 1)
                fixed();
            else if (type == 2)
                dynamic();
            else
                m_error = true;
        } while (!last && !m_error);
        return !m_error;
    }

private:
    struct Huffman
    {
        short count[16];
        short symbol[288];
    };

    int bits(int need)
    {
        quint32 value = m_bitBuffer;
        while (m_bitCount < need) {
            if (m_pos >= m_in.size()) {
                m_error = true;
                return 0;
            }
            value |= quint32(uchar(m_in.at(m_pos++))) << m_bitCount;
            m_bitCount += 8;
        }
        m_bitBuffer = value >> need;
        m_bitCount -= need;
        return int(value & ((1u << need) - 1));
    }

    void stored()
    {
        m_bitBuffer = 0;
        m_bitCount  = 0;
        if (m_pos + 4 > m_in.size()) {
            m_error = true;
            return;
        }
        const quint16 len  = readU16(m_in, m_pos);
        const quint16 nlen = readU16(m_in, m_pos + 2);
        m_pos += 4;
        if (len != quint16(~nlen) || m_pos + len > m_in.size()) {
            m_error = true;
            return;
        }
        m_out->append(m_in.constData() + m_pos, len);
        m_pos += len;
    }

    static bool construct(Huffman *h, const short *lengths, int n)
    {
        for (int len = 0; len < 16; ++len)
            h->count[len] = 0;
        for (int symbol = 0; symbol < n; ++symbol)
            h->count[lengths[symbol]]++;
        if (h->count[0] == n)
            return true;

        int left = 1;
        for (int len = 1; len < 16; ++len) {
            left <<= 1;
            left -= h->count[len];
            if (left < 0)
                return false;
        }

        short offsets[16];
        offsets[1] = 0;
        for (int len = 1; len < 15; ++len)
            offsets[len + 1] = short(offsets[len] + h->count[len]);
        for (int symbol = 0; symbol < n; ++symbol) {
            if (lengths[symbol] != 0)
                h->symbol[offsets[lengths[symbol]]++] = short(symbol);
        }
        return true;
    }

    int decode(const Huffman &h)
    {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len < 16; ++len) {
            code |= bits(1);
            const int count = h.count[len];
            if (code - count < first)
                return h.symbol[index + (code - first)];
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
        }
        m_error = true;
        return -1;
    }

    void codes(const Huffman &lencode, const Huffman &distcode)
    {
        static const short lengthBase[29] = {3,  4,  5,  6,  7,  8,  9,  10,  11,  13,
                                             15, 17, 19, 23, 27, 31, 35, 43,  51,  59,
                                             67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const short lengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                              2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const short distBase[30]    = {1,    2,    3,    4,    5,    7,     9,     13,
                                              17,   25,   33,   49,   65,   97,    129,   193,
                                              257,  385,  513,  769,  1025, 1537,  2049,  3073,
                                              4097, 6145, 8193, 12289, 16385, 24577};
        static const short distExtra[30]   = {0, 0, 0, 0, 1, 1, 2,  2,  3,  3,  4,  4,  5,  5,  6,
                                              6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
        for (;;) {
            int symbol = decode(lencode);
            if (m_error)
                return;
            if (symbol < 256) {
                m_out->append(char(symbol));
                continue;
            }
            if (symbol == 256)
                return;
            symbol -= 257;
            if (symbol >= 29) {
                m_error = true;
                return;
            }
            const int len  = lengthBase[symbol] + bits(lengthExtra[symbol]);
            const int dsym = decode(distcode);
            if (m_error || dsym >= 30) {
                m_error = true;
                return;
            }
            const int dist = distBase[dsym] + bits(distExtra[dsym]);
            if (m_error || dist > m_out->size()) {
                m_error = true;
                return;
            }
            for (int i = 0; i < len; ++i)
                m_out->append(m_out->at(m_out->size() - dist));
        }
    }

    void fixed()
    {
        Huffman lencode, distcode;
        short lengths[288];
        int symbol = 0;
        for (; symbol < 144; ++symbol)
            lengths[symbol] = 8;
        for (; symbol < 256; ++symbol)
            lengths[symbol] = 9;
        for (; symbol < 280; ++symbol)
            lengths[symbol] = 7;
        for (; symbol < 288; ++symbol)
            lengths[symbol] = 8;
        construct(&lencode, lengths, 288);
        for (symbol = 0; symbol < 30; ++symbol)
            lengths[symbol] = 5;
        construct(&distcode, lengths, 30);
        codes(lencode, distcode);
    }

    void dynamic()
    {
        static const short order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5,
                                        11, 4,  12, 3, 13, 2, 14, 1, 15};
        const int nlen  = bits(5) + 257;
        const int ndist = bits(5) + 1;
        const int ncode = bits(4) + 4;
        if (m_error || nlen > 286 || ndist > 30) {
            m_error = true;
            return;
        }

        short lengths[320];
        int index = 0;
        for (; index < ncode; ++index)
            lengths[order[index]] = short(bits(3));
        for (; index < 19; ++index)
            lengths[order[index]] = 0;

        Huffman lencode, distcode;
        if (!construct(&lencode, lengths, 19)) {
            m_error = true;
            return;
        }

        index = 0;
        while (index < nlen + ndist && !m_error) {
            int symbol = decode(lencode);
            if (symbol < 16) {
                lengths[index++] = short(symbol);
                continue;
            }
            short len = 0;
            if (symbol == 16) {
                if (index == 0) {
                    m_error = true;
                    return;
                }
                len    = lengths[index - 1];
                symbol = 3 + bits(2);
            } else if (symbol == 17) {
                symbol = 3 + bits(3);
            } else {
                symbol = 11 + bits(7);
            }
            if (index + symbol > nlen + ndist) {
                m_error = true;
                return;
            }
            while (symbol--)
                lengths[index++] = len;
        }
        if (m_error || lengths[256] == 0 || !construct(&lencode, lengths, nlen) ||
            !construct(&distcode, lengths + nlen, ndist)) {
            m_error = true;
            return;
        }
        codes(lencode, distcode);
    }

    const QByteArray &m_in;
    QByteArray *m_out;
    qsizetype m_pos     = 0;
    quint32 m_bitBuffer = 0;
    int m_bitCount      = 0;
    bool m_error        = false;
};

} // namespace

QStringList Archive::names() const
{
    QStringList result;
    for (const Entry &entry : entries)
        result.append(QString::fromUtf8(entry.name));
    return result;
}

const Entry *Archive::find(const QByteArray &name) const
{
    for (const Entry &entry : entries) {
        if (entry.name == name)
            return &entry;
    }
    return nullptr;
}

quint32 crc32(const QByteArray &data)
{
    static quint32 table[256];
    static bool initialized = false;
    if (!initialized) {
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        initialized = true;
    }
    quint32 crc = 0xffffffffu;
    for (const char byte : data)
        crc = table[(crc ^ uchar(byte)) & 0xff] ^ (crc >> 8);
    return crc ^ 0xffffffffu;
}

QByteArray rawDeflate(const QByteArray &data, int level)
{
    // qCompress() yields a 4-byte length, a 2-byte zlib header, the deflate stream and an adler32,
    // except for empty input, where it yields only the length.
    if (data.isEmpty())
        return QByteArray("\x03\x00", 2);
    const QByteArray zlib = qCompress(data, level);
    return zlib.mid(6, zlib.size() - 10);
}

bool rawInflate(const QByteArray &compressed, QByteArray *out)
{
    out->clear();
    return Inflater(compressed, out).run();
}

Archive read(const QByteArray &zip)
{
    Archive archive;

    qsizetype eocd = -1;
    for (qsizetype pos = zip.size() - EndOfCentralSize; pos >= 0 && pos >= zip.size() - 0x10000 - EndOfCentralSize; --pos) {
        if (readU32(zip, pos) == EndOfCentralSignature) {
            eocd = pos;
            break;
        }
    }
    if (eocd < 0) {
        archive.error = QStringLiteral("no end of central directory record");
        return archive;
    }

    const quint16 diskEntries   = readU16(zip, eocd + 8);
    const quint16 totalEntries  = readU16(zip, eocd + 10);
    const quint32 centralSize   = readU32(zip, eocd + 12);
    const quint32 centralOffset = readU32(zip, eocd + 16);
    const quint16 commentLength = readU16(zip, eocd + 20);
    if (diskEntries != totalEntries || readU16(zip, eocd + 4) != 0 || readU16(zip, eocd + 6) != 0) {
        archive.error = QStringLiteral("multi-disk archive");
        return archive;
    }
    if (centralOffset == 0xffffffffu || totalEntries == 0xffff) {
        archive.error = QStringLiteral("zip64 archive");
        return archive;
    }
    if (qsizetype(centralOffset) + centralSize != eocd) {
        archive.error = QStringLiteral("central directory does not end at the end record");
        return archive;
    }
    if (eocd + EndOfCentralSize + commentLength != zip.size()) {
        archive.error = QStringLiteral("trailing bytes after the archive comment");
        return archive;
    }
    archive.comment = zip.mid(eocd + EndOfCentralSize, commentLength);

    QSet<QByteArray> seen;
    qsizetype pos = centralOffset;
    for (int i = 0; i < totalEntries; ++i) {
        if (pos + CentralHeaderSize > eocd || readU32(zip, pos) != CentralHeaderSignature) {
            archive.error = QStringLiteral("bad central header %1").arg(i);
            return archive;
        }
        Entry entry;
        entry.flags                 = readU16(zip, pos + 8);
        entry.method                = readU16(zip, pos + 10);
        const quint32 crc           = readU32(zip, pos + 16);
        const quint32 compressed    = readU32(zip, pos + 20);
        const quint32 uncompressed  = readU32(zip, pos + 24);
        const quint16 nameLength    = readU16(zip, pos + 28);
        const quint16 extraLength   = readU16(zip, pos + 30);
        const quint16 entryComment  = readU16(zip, pos + 32);
        const quint32 externalAttrs = readU32(zip, pos + 38);
        const quint32 localOffset   = readU32(zip, pos + 42);
        entry.name                  = zip.mid(pos + CentralHeaderSize, nameLength);
        entry.isDirectory = entry.name.endsWith('/') || (externalAttrs & 0x10);
        pos += CentralHeaderSize + nameLength + extraLength + entryComment;

        const QString label = QString::fromUtf8(entry.name);
        if (seen.contains(entry.name)) {
            archive.error = QStringLiteral("duplicate entry %1").arg(label);
            return archive;
        }
        seen.insert(entry.name);
        if (compressed == 0xffffffffu || uncompressed == 0xffffffffu || localOffset == 0xffffffffu) {
            archive.error = QStringLiteral("zip64 entry %1").arg(label);
            return archive;
        }

        const qsizetype local = localOffset;
        if (local + LocalHeaderSize > centralOffset || readU32(zip, local) != LocalHeaderSignature) {
            archive.error = QStringLiteral("bad local header for %1").arg(label);
            return archive;
        }
        const quint16 localNameLength  = readU16(zip, local + 26);
        const quint16 localExtraLength = readU16(zip, local + 28);
        if (readU16(zip, local + 8) != entry.method ||
            zip.mid(local + LocalHeaderSize, localNameLength) != entry.name) {
            archive.error = QStringLiteral("local header disagrees with central header for %1").arg(label);
            return archive;
        }
        const qsizetype dataStart = local + LocalHeaderSize + localNameLength + localExtraLength;
        if (dataStart + compressed > centralOffset) {
            archive.error = QStringLiteral("data of %1 runs past the central directory").arg(label);
            return archive;
        }
        const QByteArray raw = zip.mid(dataStart, compressed);

        if (entry.method == Stored) {
            entry.data = raw;
        } else if (entry.method == Deflated) {
            if (!rawInflate(raw, &entry.data)) {
                archive.error = QStringLiteral("cannot inflate %1").arg(label);
                return archive;
            }
        } else {
            archive.error = QStringLiteral("unsupported method %1 for %2").arg(entry.method).arg(label);
            return archive;
        }
        if (quint32(entry.data.size()) != uncompressed) {
            archive.error = QStringLiteral("size mismatch for %1").arg(label);
            return archive;
        }
        if (crc32(entry.data) != crc) {
            archive.error = QStringLiteral("crc mismatch for %1").arg(label);
            return archive;
        }
        archive.entries.append(entry);
    }
    if (pos != eocd) {
        archive.error = QStringLiteral("central directory size mismatch");
        return archive;
    }
    archive.ok = true;
    return archive;
}

QByteArray write(const QList<Entry> &entries, const WriteOptions &options)
{
    QByteArray zip;
    QByteArray central;
    const quint16 dosTime = 0;
    const quint16 dosDate = (1 << 5) | 1; // 1980-01-01

    for (const Entry &entry : entries) {
        const QByteArray payload = entry.method == Deflated ? rawDeflate(entry.data) : entry.data;
        const quint32 crc        = crc32(entry.data);
        const quint16 flags      = quint16(entry.flags | (options.utf8Flag ? 0x0800 : 0));
        const quint32 offset     = quint32(zip.size());

        appendU32(zip, LocalHeaderSignature);
        appendU16(zip, 20);
        appendU16(zip, flags);
        appendU16(zip, entry.method);
        appendU16(zip, dosTime);
        appendU16(zip, dosDate);
        appendU32(zip, crc);
        appendU32(zip, quint32(payload.size()));
        appendU32(zip, quint32(entry.data.size()));
        appendU16(zip, quint16(entry.name.size()));
        appendU16(zip, 0);
        zip.append(entry.name);
        zip.append(payload);

        appendU32(central, CentralHeaderSignature);
        appendU16(central, 20);
        appendU16(central, 20);
        appendU16(central, flags);
        appendU16(central, entry.method);
        appendU16(central, dosTime);
        appendU16(central, dosDate);
        appendU32(central, crc);
        appendU32(central, quint32(payload.size()));
        appendU32(central, quint32(entry.data.size()));
        appendU16(central, quint16(entry.name.size()));
        appendU16(central, 0);
        appendU16(central, 0);
        appendU16(central, 0);
        appendU16(central, 0);
        appendU32(central, entry.isDirectory ? 0x10 : 0x20);
        appendU32(central, offset);
        central.append(entry.name);
    }

    const quint32 centralOffset = quint32(zip.size());
    zip.append(central);
    appendU32(zip, EndOfCentralSignature);
    appendU16(zip, 0);
    appendU16(zip, 0);
    appendU16(zip, quint16(entries.size()));
    appendU16(zip, quint16(entries.size()));
    appendU32(zip, quint32(central.size()));
    appendU32(zip, centralOffset);
    appendU16(zip, quint16(options.comment.size()));
    zip.append(options.comment);
    return zip;
}

Entry file(const QByteArray &name, const QByteArray &data, Method method)
{
    Entry entry;
    entry.name   = name;
    entry.data   = data;
    entry.method = method;
    return entry;
}

Entry directory(const QByteArray &name)
{
    Entry entry;
    entry.name        = name;
    entry.method      = Stored;
    entry.isDirectory = true;
    return entry;
}

} // namespace ZipTest
