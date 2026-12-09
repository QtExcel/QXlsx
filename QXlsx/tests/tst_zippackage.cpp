// tst_zippackage.cpp

#include "xlsxchart.h"
#include "xlsxdocument.h"
#include "xlsxworksheet.h"
#include "ziputils.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QRandomGenerator>
#include <QSet>
#include <QTemporaryDir>
#include <QXmlStreamReader>
#include <QtTest>

using ZipTest::Entry;

namespace {

QByteArray saveToBytes(const QXlsx::Document &doc)
{
    QBuffer buffer;
    if (!buffer.open(QIODevice::WriteOnly) || !doc.saveAs(&buffer))
        return QByteArray();
    return buffer.data();
}

QList<Entry> fixtureEntries(ZipTest::Method method)
{
    const QByteArray contentTypes =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" "
        "ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/worksheets/sheet1.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
        "<Override PartName=\"/xl/sharedStrings.xml\" "
        "ContentType=\"application/"
        "vnd.openxmlformats-officedocument.spreadsheetml.sharedStrings+xml\"/>"
        "</Types>";
    const QByteArray rootRels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" "
        "Target=\"xl/workbook.xml\"/>"
        "</Relationships>";
    const QByteArray workbook =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
        "<sheets><sheet name=\"Data\" sheetId=\"1\" r:id=\"rId1\"/></sheets>"
        "</workbook>";
    const QByteArray workbookRels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" "
        "Target=\"worksheets/sheet1.xml\"/>"
        "<Relationship Id=\"rId2\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/sharedStrings\" "
        "Target=\"sharedStrings.xml\"/>"
        "</Relationships>";
    const QByteArray sharedStrings =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<sst xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" count=\"2\" "
        "uniqueCount=\"2\"><si><t>hello</t></si><si><t>w\xc3\xb6rld</t></si></sst>";
    const QByteArray sheet =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<sheetData>"
        "<row r=\"1\"><c r=\"A1\" t=\"s\"><v>0</v></c><c r=\"B1\"><v>42</v></c></row>"
        "<row r=\"2\"><c r=\"A2\" t=\"s\"><v>1</v></c><c r=\"B2\"><v>2.5</v></c></row>"
        "</sheetData>"
        "</worksheet>";

    return QList<Entry>{
        ZipTest::file("[Content_Types].xml", contentTypes, method),
        ZipTest::file("_rels/.rels", rootRels, method),
        ZipTest::file("xl/workbook.xml", workbook, method),
        ZipTest::file("xl/_rels/workbook.xml.rels", workbookRels, method),
        ZipTest::file("xl/sharedStrings.xml", sharedStrings, method),
        ZipTest::file("xl/worksheets/sheet1.xml", sheet, method),
    };
}

QList<Entry> withoutEntry(QList<Entry> entries, const QByteArray &name)
{
    for (int i = 0; i < entries.size(); ++i) {
        if (entries.at(i).name == name) {
            entries.removeAt(i);
            break;
        }
    }
    return entries;
}

void verifyFixtureContents(QXlsx::Document &doc)
{
    QVERIFY(doc.load());
    QCOMPARE(doc.sheetNames(), QStringList{QStringLiteral("Data")});
    QCOMPARE(doc.read(1, 1).toString(), QStringLiteral("hello"));
    QCOMPARE(doc.read(1, 2).toDouble(), 42.0);
    QCOMPARE(doc.read(2, 1).toString(), QString::fromUtf8("w\xc3\xb6rld"));
    QCOMPARE(doc.read(2, 2).toDouble(), 2.5);
}

QXlsx::Document *createRichDocument()
{
    auto *doc = new QXlsx::Document;
    doc->write(1, 1, QStringLiteral("plain"));
    doc->write(1, 2, 12345);
    doc->write(1, 3, QString::fromUtf8("\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e \xd0\xbf\xd1\x80\xd0\xb8"));
    doc->write(2, 1, QStringLiteral("=B1*2"));
    QImage image(16, 16, QImage::Format_ARGB32);
    image.fill(Qt::blue);
    doc->insertImage(4, 4, image);
    QXlsx::Chart *chart = doc->insertChart(10, 1, QSize(300, 200));
    chart->setChartType(QXlsx::Chart::CT_BarChart);
    chart->addSeries(QXlsx::CellRange(QStringLiteral("B1:B1")));
    doc->addSheet(QString::fromUtf8("Zw\xc3\xa9i"));
    doc->write(1, 1, 2.75);
    return doc;
}

QString resolveTarget(const QString &relsPath, const QString &target)
{
    if (target.startsWith(QLatin1Char('/')))
        return QDir::cleanPath(target.mid(1));
    // "a/b/_rels/c.xml.rels" describes "a/b/c.xml", whose targets are relative to "a/b/".
    const QString relsDir = relsPath.left(relsPath.lastIndexOf(QLatin1Char('/')) + 1);
    QString baseDir       = relsDir;
    baseDir.chop(QStringLiteral("_rels/").size());
    return QDir::cleanPath(baseDir + target);
}

} // namespace

class tst_ZipPackage : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void inflaterRoundTrip_data();
    void inflaterRoundTrip();

    void savedPackageIsValidZip();
    void savedPackageHasExpectedParts();
    void savedXmlPartsAreWellFormed();
    void untypedChartIsWellFormed();
    void savedPartsHaveContentTypes();
    void savedRelationshipsResolve();
    void saveToFileMatchesSaveToDevice();
    void saveClosesDevice();
    void saveToUnopenedDeviceOpensIt();
    void saveToMissingDirectoryFails();

    void loadFixture_data();
    void loadFixture();
    void loadFixtureFromFile();
    void readSheetSaxFromFixture();

    void rejectInvalidPackage_data();
    void rejectInvalidPackage();

    void largeSheetRoundTrip();
    void incompressibleImageRoundTrip();

    void loadSample_data();
    void loadSample();
    void resaveSample_data();
    void resaveSample();

    void copyStyle();
};

void tst_ZipPackage::inflaterRoundTrip_data()
{
    QTest::addColumn<QByteArray>("data");
    QTest::addColumn<int>("level");

    QByteArray random(200000, Qt::Uninitialized);
    QRandomGenerator generator(42);
    for (char &byte : random)
        byte = char(generator.bounded(256));

    QByteArray text;
    for (int i = 0; i < 5000; ++i)
        text += "<row r=\"" + QByteArray::number(i) + "\"><c><v>" + QByteArray::number(i * 7) +
                "</v></c></row>";

    QTest::newRow("empty") << QByteArray() << -1;
    QTest::newRow("one byte") << QByteArray("x") << -1;
    QTest::newRow("text stored") << text << 0;
    QTest::newRow("text fast") << text << 1;
    QTest::newRow("text default") << text << -1;
    QTest::newRow("text best") << text << 9;
    QTest::newRow("random") << random << -1;
    QTest::newRow("long run") << QByteArray(100000, 'a') << 9;
}

void tst_ZipPackage::inflaterRoundTrip()
{
    QFETCH(QByteArray, data);
    QFETCH(int, level);

    QByteArray inflated;
    QVERIFY(ZipTest::rawInflate(ZipTest::rawDeflate(data, level), &inflated));
    QCOMPARE(inflated, data);
}

void tst_ZipPackage::savedPackageIsValidZip()
{
    QScopedPointer<QXlsx::Document> doc(createRichDocument());
    const ZipTest::Archive archive = ZipTest::read(saveToBytes(*doc));
    QVERIFY2(archive.ok, qPrintable(archive.error));

    for (const Entry &entry : archive.entries) {
        const QString name = QString::fromUtf8(entry.name);
        QVERIFY2(!entry.isDirectory, qPrintable(name));
        QVERIFY2(!name.startsWith(QLatin1Char('/')), qPrintable(name));
        QVERIFY2(!name.contains(QLatin1Char('\\')), qPrintable(name));
        QVERIFY2(entry.method == ZipTest::Stored || entry.method == ZipTest::Deflated,
                 qPrintable(name));
    }
}

void tst_ZipPackage::savedPackageHasExpectedParts()
{
    QScopedPointer<QXlsx::Document> doc(createRichDocument());
    const ZipTest::Archive archive = ZipTest::read(saveToBytes(*doc));
    QVERIFY2(archive.ok, qPrintable(archive.error));

    const QStringList names = archive.names();
    const QStringList expected{
        QStringLiteral("[Content_Types].xml"),
        QStringLiteral("_rels/.rels"),
        QStringLiteral("docProps/app.xml"),
        QStringLiteral("docProps/core.xml"),
        QStringLiteral("xl/workbook.xml"),
        QStringLiteral("xl/_rels/workbook.xml.rels"),
        QStringLiteral("xl/styles.xml"),
        QStringLiteral("xl/theme/theme1.xml"),
        QStringLiteral("xl/sharedStrings.xml"),
        QStringLiteral("xl/worksheets/sheet1.xml"),
        QStringLiteral("xl/worksheets/sheet2.xml"),
        QStringLiteral("xl/worksheets/_rels/sheet1.xml.rels"),
        QStringLiteral("xl/drawings/drawing1.xml"),
        QStringLiteral("xl/drawings/_rels/drawing1.xml.rels"),
        QStringLiteral("xl/charts/chart1.xml"),
        QStringLiteral("xl/media/image1.png"),
    };
    for (const QString &name : expected)
        QVERIFY2(names.contains(name), qPrintable(name + QStringLiteral(" missing from ") + names.join(QLatin1Char(' '))));
}

void tst_ZipPackage::savedXmlPartsAreWellFormed()
{
    QScopedPointer<QXlsx::Document> doc(createRichDocument());
    const ZipTest::Archive archive = ZipTest::read(saveToBytes(*doc));
    QVERIFY2(archive.ok, qPrintable(archive.error));

    int checked = 0;
    for (const Entry &entry : archive.entries) {
        if (!entry.name.endsWith(".xml") && !entry.name.endsWith(".rels"))
            continue;
        QXmlStreamReader reader(entry.data);
        while (!reader.atEnd())
            reader.readNext();
        QVERIFY2(!reader.hasError(),
                 qPrintable(QString::fromUtf8(entry.name) + QStringLiteral(": ") + reader.errorString()));
        ++checked;
    }
    QVERIFY(checked >= 10);
}

void tst_ZipPackage::untypedChartIsWellFormed()
{
    QXlsx::Document doc;
    doc.insertChart(1, 1, QSize(300, 200));
    const ZipTest::Archive archive = ZipTest::read(saveToBytes(doc));
    QVERIFY2(archive.ok, qPrintable(archive.error));
    const Entry *chart = archive.find("xl/charts/chart1.xml");
    QVERIFY(chart);

    QXmlStreamReader reader(chart->data);
    while (!reader.atEnd())
        reader.readNext();
    QEXPECT_FAIL("", "A chart without a type is written as <c:layout></c:layout/>", Continue);
    QVERIFY2(!reader.hasError(), qPrintable(reader.errorString()));
}

void tst_ZipPackage::savedPartsHaveContentTypes()
{
    QScopedPointer<QXlsx::Document> doc(createRichDocument());
    const ZipTest::Archive archive = ZipTest::read(saveToBytes(*doc));
    QVERIFY2(archive.ok, qPrintable(archive.error));

    const Entry *contentTypes = archive.find("[Content_Types].xml");
    QVERIFY(contentTypes);

    QSet<QString> defaults;
    QSet<QString> overrides;
    QXmlStreamReader reader(contentTypes->data);
    while (!reader.atEnd()) {
        if (reader.readNext() != QXmlStreamReader::StartElement)
            continue;
        if (reader.name() == QLatin1String("Default"))
            defaults.insert(reader.attributes().value(QLatin1String("Extension")).toString().toLower());
        else if (reader.name() == QLatin1String("Override"))
            overrides.insert(reader.attributes().value(QLatin1String("PartName")).toString().mid(1));
    }
    QVERIFY(!reader.hasError());

    const QStringList names = archive.names();
    for (const QString &part : overrides)
        QVERIFY2(names.contains(part), qPrintable(part + QStringLiteral(" has an override but no entry")));

    for (const QString &name : names) {
        if (name == QLatin1String("[Content_Types].xml"))
            continue;
        const QString extension = name.mid(name.lastIndexOf(QLatin1Char('.')) + 1).toLower();
        QVERIFY2(overrides.contains(name) || defaults.contains(extension),
                 qPrintable(name + QStringLiteral(" has no content type")));
    }
}

void tst_ZipPackage::savedRelationshipsResolve()
{
    QScopedPointer<QXlsx::Document> doc(createRichDocument());
    doc->write(3, 1, QStringLiteral("link"));
    const ZipTest::Archive archive = ZipTest::read(saveToBytes(*doc));
    QVERIFY2(archive.ok, qPrintable(archive.error));

    const QStringList names = archive.names();
    int relationships       = 0;
    for (const Entry &entry : archive.entries) {
        if (!entry.name.endsWith(".rels"))
            continue;
        const QString relsPath = QString::fromUtf8(entry.name);
        QXmlStreamReader reader(entry.data);
        while (!reader.atEnd()) {
            reader.readNext();
            if (!reader.isStartElement() || reader.name() != QLatin1String("Relationship"))
                continue;
            const QXmlStreamAttributes attributes = reader.attributes();
            if (attributes.value(QLatin1String("TargetMode")) == QLatin1String("External"))
                continue;
            const QString target =
                resolveTarget(relsPath, attributes.value(QLatin1String("Target")).toString());
            QVERIFY2(names.contains(target),
                     qPrintable(relsPath + QStringLiteral(" points at missing ") + target));
            ++relationships;
        }
        QVERIFY(!reader.hasError());
    }
    QVERIFY(relationships >= 8);
}

void tst_ZipPackage::saveToFileMatchesSaveToDevice()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("out.xlsx"));

    QScopedPointer<QXlsx::Document> doc(createRichDocument());
    QVERIFY(doc->saveAs(path));
    const QByteArray fromDevice = saveToBytes(*doc);

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const ZipTest::Archive onDisk   = ZipTest::read(file.readAll());
    const ZipTest::Archive inMemory = ZipTest::read(fromDevice);
    QVERIFY2(onDisk.ok, qPrintable(onDisk.error));
    QVERIFY2(inMemory.ok, qPrintable(inMemory.error));
    QCOMPARE(onDisk.names(), inMemory.names());
    for (int i = 0; i < onDisk.entries.size(); ++i) {
        // Carries the save time.
        if (onDisk.entries.at(i).name == "docProps/core.xml")
            continue;
        QCOMPARE(onDisk.entries.at(i).data, inMemory.entries.at(i).data);
    }
}

void tst_ZipPackage::saveClosesDevice()
{
    QXlsx::Document doc;
    doc.write(1, 1, 1);
    QBuffer buffer;
    QVERIFY(buffer.open(QIODevice::WriteOnly));
    QVERIFY(doc.saveAs(&buffer));
    QVERIFY(!buffer.isOpen());
    QVERIFY(ZipTest::read(buffer.data()).ok);
}

void tst_ZipPackage::saveToUnopenedDeviceOpensIt()
{
    QXlsx::Document doc;
    doc.write(1, 1, 1);
    QBuffer buffer;
    QVERIFY(doc.saveAs(&buffer));
    QVERIFY(!buffer.isOpen());
    const ZipTest::Archive archive = ZipTest::read(buffer.data());
    QVERIFY2(archive.ok, qPrintable(archive.error));
}

void tst_ZipPackage::saveToMissingDirectoryFails()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QXlsx::Document doc;
    doc.write(1, 1, 1);
    QVERIFY(!doc.saveAs(dir.filePath(QStringLiteral("missing/out.xlsx"))));
}

void tst_ZipPackage::loadFixture_data()
{
    QTest::addColumn<QByteArray>("zip");

    const QList<Entry> deflated = fixtureEntries(ZipTest::Deflated);
    const QList<Entry> stored   = fixtureEntries(ZipTest::Stored);

    QList<Entry> mixed = deflated;
    for (int i = 0; i < mixed.size(); i += 2)
        mixed[i] = stored.at(i);

    QList<Entry> withDirectories{
        ZipTest::directory("_rels/"),
        ZipTest::directory("xl/"),
        ZipTest::directory("xl/_rels/"),
        ZipTest::directory("xl/worksheets/"),
    };
    withDirectories += deflated;

    QList<Entry> reversed;
    for (const Entry &entry : deflated)
        reversed.prepend(entry);

    QList<Entry> withExtras = deflated;
    withExtras.append(ZipTest::file("customXml/item1.xml", "<root/>"));
    QByteArray binary(5000, Qt::Uninitialized);
    for (int i = 0; i < binary.size(); ++i)
        binary[i] = char(i * 31);
    withExtras.append(ZipTest::file("xl/printerSettings/printerSettings1.bin", binary, ZipTest::Stored));

    ZipTest::WriteOptions comment;
    comment.comment = "written by tst_zippackage";
    ZipTest::WriteOptions utf8;
    utf8.utf8Flag = true;

    QTest::newRow("deflated") << ZipTest::write(deflated);
    QTest::newRow("stored") << ZipTest::write(stored);
    QTest::newRow("mixed") << ZipTest::write(mixed);
    QTest::newRow("directory entries") << ZipTest::write(withDirectories);
    QTest::newRow("reversed order") << ZipTest::write(reversed);
    QTest::newRow("unrelated entries") << ZipTest::write(withExtras);
    QTest::newRow("archive comment") << ZipTest::write(deflated, comment);
    QTest::newRow("utf-8 flag") << ZipTest::write(deflated, utf8);
}

void tst_ZipPackage::loadFixture()
{
    QFETCH(QByteArray, zip);
    QVERIFY2(ZipTest::read(zip).ok, "fixture is not a valid zip");

    QBuffer buffer(&zip);
    QVERIFY(buffer.open(QIODevice::ReadOnly));
    QXlsx::Document doc(&buffer);
    verifyFixtureContents(doc);
}

void tst_ZipPackage::loadFixtureFromFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QString::fromUtf8("fixtur\xc3\xa9.xlsx"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(ZipTest::write(fixtureEntries(ZipTest::Deflated)));
    file.close();

    QXlsx::Document doc(path);
    verifyFixtureContents(doc);
}

void tst_ZipPackage::readSheetSaxFromFixture()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("sax.xlsx"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(ZipTest::write(fixtureEntries(ZipTest::Deflated)));
    file.close();

    QXlsx::Document doc(path);
    QVERIFY(doc.load());

    QMap<QString, QVariant> cells;
    const bool ok = doc.read_sheet_sax(QStringLiteral("Data"), QXlsx::sax_options(),
                                       [&cells](const QXlsx::sax_cell &cell) {
                                           cells.insert(QStringLiteral("%1,%2").arg(cell.row).arg(cell.col),
                                                        cell.value);
                                           return true;
                                       });
    QVERIFY(ok);
    QCOMPARE(cells.size(), 4);
    QCOMPARE(cells.value(QStringLiteral("1,1")).toString(), QStringLiteral("hello"));
    QCOMPARE(cells.value(QStringLiteral("1,2")).toDouble(), 42.0);
    QCOMPARE(cells.value(QStringLiteral("2,1")).toString(), QString::fromUtf8("w\xc3\xb6rld"));
    QCOMPARE(cells.value(QStringLiteral("2,2")).toDouble(), 2.5);
}

void tst_ZipPackage::rejectInvalidPackage_data()
{
    QTest::addColumn<QByteArray>("data");

    const QList<Entry> entries = fixtureEntries(ZipTest::Deflated);
    const QByteArray valid     = ZipTest::write(entries);

    QByteArray garbage(4096, Qt::Uninitialized);
    QRandomGenerator generator(7);
    for (char &byte : garbage)
        byte = char(generator.bounded(256));

    QList<Entry> wrongCase = withoutEntry(entries, "[Content_Types].xml");
    wrongCase.append(ZipTest::file("[content_types].xml", entries.first().data));

    QTest::newRow("empty") << QByteArray();
    QTest::newRow("garbage") << garbage;
    QTest::newRow("text") << QByteArray("this is not a zip file\n");
    QTest::newRow("first half") << valid.left(valid.size() / 2);
    QTest::newRow("missing end record") << valid.left(valid.size() - 10);
    QTest::newRow("empty archive") << ZipTest::write(QList<Entry>());
    QTest::newRow("no content types") << ZipTest::write(withoutEntry(entries, "[Content_Types].xml"));
    QTest::newRow("no root relationships") << ZipTest::write(withoutEntry(entries, "_rels/.rels"));
    QTest::newRow("content types in wrong case") << ZipTest::write(wrongCase);
}

void tst_ZipPackage::rejectInvalidPackage()
{
    QFETCH(QByteArray, data);

    {
        QBuffer buffer(&data);
        QVERIFY(buffer.open(QIODevice::ReadOnly));
        QXlsx::Document doc(&buffer);
        QVERIFY(!doc.load());
    }

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("invalid.xlsx"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
    file.close();
    QXlsx::Document doc(path);
    QVERIFY(!doc.load());
}

void tst_ZipPackage::largeSheetRoundTrip()
{
    const int rows = 20000;
    QXlsx::Document doc;
    for (int row = 1; row <= rows; ++row) {
        doc.write(row, 1, row);
        doc.write(row, 2, QStringLiteral("row %1").arg(row));
        doc.write(row, 3, row / 8.0);
    }

    QByteArray bytes                = saveToBytes(doc);
    const ZipTest::Archive archive = ZipTest::read(bytes);
    QVERIFY2(archive.ok, qPrintable(archive.error));
    const Entry *sheet = archive.find("xl/worksheets/sheet1.xml");
    QVERIFY(sheet);
    QVERIFY(sheet->data.size() > 1000000);

    QBuffer buffer(&bytes);
    QVERIFY(buffer.open(QIODevice::ReadOnly));
    QXlsx::Document loaded(&buffer);
    QVERIFY(loaded.load());
    QCOMPARE(loaded.dimension().lastRow(), rows);
    for (int row = 1; row <= rows; row += 997) {
        QCOMPARE(loaded.read(row, 1).toInt(), row);
        QCOMPARE(loaded.read(row, 2).toString(), QStringLiteral("row %1").arg(row));
        QCOMPARE(loaded.read(row, 3).toDouble(), row / 8.0);
    }
    QCOMPARE(loaded.read(rows, 2).toString(), QStringLiteral("row %1").arg(rows));
}

void tst_ZipPackage::incompressibleImageRoundTrip()
{
    QImage noise(256, 256, QImage::Format_ARGB32);
    QRandomGenerator generator(1);
    for (int y = 0; y < noise.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(noise.scanLine(y));
        for (int x = 0; x < noise.width(); ++x)
            line[x] = generator.generate();
    }

    QXlsx::Document doc;
    doc.insertImage(2, 2, noise);
    QByteArray bytes                = saveToBytes(doc);
    const ZipTest::Archive archive = ZipTest::read(bytes);
    QVERIFY2(archive.ok, qPrintable(archive.error));

    const Entry *media = archive.find("xl/media/image1.png");
    QVERIFY(media);
    QVERIFY(media->data.size() > 200000);
    const QImage fromZip = QImage::fromData(media->data, "PNG");
    QCOMPARE(fromZip.size(), noise.size());
    QCOMPARE(fromZip.convertToFormat(QImage::Format_ARGB32), noise);

    QBuffer buffer(&bytes);
    QVERIFY(buffer.open(QIODevice::ReadOnly));
    QXlsx::Document loaded(&buffer);
    QVERIFY(loaded.load());
    QCOMPARE(loaded.getImageCount(), 1u);
    QImage image;
    QVERIFY(loaded.getImage(1, image));
    QCOMPARE(image.convertToFormat(QImage::Format_ARGB32), noise);
}

void tst_ZipPackage::loadSample_data()
{
    QTest::addColumn<QString>("fileName");
    QTest::newRow("excel") << QStringLiteral("excel-shared-strings.xlsx");
    QTest::newRow("wps") << QStringLiteral("wps-directory-entries.xlsx");
}

void tst_ZipPackage::loadSample()
{
    QFETCH(QString, fileName);
    const QString path = QStringLiteral(QXLSX_TEST_DATA_DIR "/") + fileName;
    QVERIFY(QFile::exists(path));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QByteArray bytes = file.readAll();
    QVERIFY2(ZipTest::read(bytes).ok, qPrintable(ZipTest::read(bytes).error));

    QXlsx::Document fromPath(path);
    QBuffer buffer(&bytes);
    QVERIFY(buffer.open(QIODevice::ReadOnly));
    QXlsx::Document fromDevice(&buffer);

    for (QXlsx::Document *doc : {&fromPath, &fromDevice}) {
        QVERIFY(doc->load());
        if (fileName.startsWith(QLatin1String("excel"))) {
            QCOMPARE(doc->sheetNames(), QStringList{QStringLiteral("Sheet1")});
            QCOMPARE(doc->read(1, 1).toString(), QStringLiteral("Name"));
            QCOMPARE(doc->read(1, 2).toString(), QStringLiteral("Value"));
            QCOMPARE(doc->read(1, 3).toString(), QStringLiteral("Formula"));
            QCOMPARE(doc->read(2, 1).toString(), QStringLiteral("Editable cell"));
            QCOMPARE(doc->read(2, 2).toDouble(), 123.45);
            QCOMPARE(doc->read(3, 3).toString(), QStringLiteral("Locked and hidden"));
        } else {
            QCOMPARE(doc->sheetNames(), QStringList{QString::fromUtf8("\xec\x8b\x9c\xed\x8a\xb8" "1")});
            // Every non-empty cell holds its own reference.
            const QStringList references{QStringLiteral("A1"), QStringLiteral("D1"), QStringLiteral("B2"),
                                         QStringLiteral("C2"), QStringLiteral("E2"), QStringLiteral("A3"),
                                         QStringLiteral("C3"), QStringLiteral("F3"), QStringLiteral("B4"),
                                         QStringLiteral("D4"), QStringLiteral("E5"), QStringLiteral("C6")};
            for (const QString &reference : references)
                QCOMPARE(doc->read(reference).toString(), reference);
        }
    }
}

void tst_ZipPackage::resaveSample_data()
{
    loadSample_data();
}

void tst_ZipPackage::resaveSample()
{
    QFETCH(QString, fileName);
    QXlsx::Document original(QStringLiteral(QXLSX_TEST_DATA_DIR "/") + fileName);
    QVERIFY(original.load());

    QByteArray bytes                = saveToBytes(original);
    const ZipTest::Archive archive = ZipTest::read(bytes);
    QVERIFY2(archive.ok, qPrintable(archive.error));

    QBuffer buffer(&bytes);
    QVERIFY(buffer.open(QIODevice::ReadOnly));
    QXlsx::Document resaved(&buffer);
    QVERIFY(resaved.load());
    QCOMPARE(resaved.sheetNames(), original.sheetNames());

    const QXlsx::CellRange range = original.dimension();
    QCOMPARE(resaved.dimension().toString(), range.toString());
    for (int row = range.firstRow(); row <= range.lastRow(); ++row) {
        for (int col = range.firstColumn(); col <= range.lastColumn(); ++col)
            QCOMPARE(resaved.read(row, col), original.read(row, col));
    }
}

void tst_ZipPackage::copyStyle()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString from = dir.filePath(QStringLiteral("from.xlsx"));
    const QString to   = dir.filePath(QStringLiteral("to.xlsx"));

    QXlsx::Document styled;
    QXlsx::Format bold;
    bold.setFontBold(true);
    styled.write(1, 1, QStringLiteral("styled"), bold);
    QVERIFY(styled.saveAs(from));

    QXlsx::Document target;
    target.write(1, 1, QStringLiteral("kept"));
    target.write(2, 2, 99);
    QVERIFY(target.saveAs(to));

    QVERIFY(QXlsx::Document::copyStyle(from, to));

    QFile file(to);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const ZipTest::Archive archive = ZipTest::read(file.readAll());
    QVERIFY2(archive.ok, qPrintable(archive.error));

    QXlsx::Document result(to);
    QVERIFY(result.load());
    QCOMPARE(result.read(1, 1).toString(), QStringLiteral("kept"));
    QCOMPARE(result.read(2, 2).toInt(), 99);
}

QTEST_MAIN(tst_ZipPackage)
#include "tst_zippackage.moc"
