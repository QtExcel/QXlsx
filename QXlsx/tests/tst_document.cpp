// tst_document.cpp

#include "xlsxcell.h"
#include "xlsxcellformula.h"
#include "xlsxcellrange.h"
#include "xlsxdocument.h"
#include "xlsxformat.h"
#include "xlsxworksheet.h"

#include <QBuffer>
#include <QTemporaryDir>
#include <QtTest>

namespace {

QByteArray saveToBytes(const QXlsx::Document &doc)
{
    QBuffer buffer;
    if (!buffer.open(QIODevice::WriteOnly) || !doc.saveAs(&buffer))
        return QByteArray();
    return buffer.data();
}

// Round-trips through a file, as most users do.
QXlsx::Document *reload(const QXlsx::Document &doc, const QTemporaryDir &dir)
{
    const QString path = dir.filePath(QStringLiteral("roundtrip.xlsx"));
    if (!doc.saveAs(path))
        return nullptr;
    auto *loaded = new QXlsx::Document(path);
    if (!loaded->load()) {
        delete loaded;
        return nullptr;
    }
    return loaded;
}

} // namespace

class tst_Document : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void newDocumentDefaults();
    void cellValueRoundTrip_data();
    void cellValueRoundTrip();
    void formulaRoundTrip();
    void dateRoundTrip();
    void formatRoundTrip();
    void sheetOperationsRoundTrip();
    void mergedCellsRoundTrip();
    void rowAndColumnPropertiesRoundTrip();
    void documentPropertiesRoundTrip();
    void multipleImagesRoundTrip();
    void saveTwiceIsStable();
    void loadFromDeviceMatchesLoadFromFile();
    void loadMissingFile();
};

void tst_Document::newDocumentDefaults()
{
    QXlsx::Document doc;
    QVERIFY(!doc.load());
    QVERIFY(!doc.read(1, 1).isValid());
    QVERIFY(doc.write(1, 1, 1));
    QCOMPARE(doc.sheetNames(), QStringList{QStringLiteral("Sheet1")});
    QVERIFY(doc.currentWorksheet());
}

void tst_Document::cellValueRoundTrip_data()
{
    QTest::addColumn<QVariant>("value");
    QTest::addColumn<QVariant>("expected");

    QTest::newRow("ascii string") << QVariant(QStringLiteral("hello")) << QVariant(QStringLiteral("hello"));
    QTest::newRow("unicode string")
        << QVariant(QString::fromUtf8("\xe6\xb1\x89\xe5\xad\x97 \xf0\x9f\x98\x80 \xc3\xa9"))
        << QVariant(QString::fromUtf8("\xe6\xb1\x89\xe5\xad\x97 \xf0\x9f\x98\x80 \xc3\xa9"));
    QTest::newRow("xml metacharacters") << QVariant(QStringLiteral("<a & 'b' \"c\">"))
                                        << QVariant(QStringLiteral("<a & 'b' \"c\">"));
    QTest::newRow("leading and trailing spaces") << QVariant(QStringLiteral("  padded  "))
                                                 << QVariant(QStringLiteral("  padded  "));
    QTest::newRow("multi-line") << QVariant(QStringLiteral("line 1\nline 2"))
                                << QVariant(QStringLiteral("line 1\nline 2"));
    QTest::newRow("int") << QVariant(42) << QVariant(42.0);
    QTest::newRow("negative int") << QVariant(-7) << QVariant(-7.0);
    QTest::newRow("double") << QVariant(3.25) << QVariant(3.25);
    QTest::newRow("large double") << QVariant(1.5e300) << QVariant(1.5e300);
    QTest::newRow("small double") << QVariant(-2.5e-8) << QVariant(-2.5e-8);
    QTest::newRow("bool true") << QVariant(true) << QVariant(true);
    QTest::newRow("bool false") << QVariant(false) << QVariant(false);
}

void tst_Document::cellValueRoundTrip()
{
    QFETCH(QVariant, value);
    QFETCH(QVariant, expected);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QXlsx::Document doc;
    QVERIFY(doc.write(3, 2, value));
    QScopedPointer<QXlsx::Document> loaded(reload(doc, dir));
    QVERIFY(loaded);

    const QVariant actual = loaded->read(3, 2);
    if (expected.userType() == QMetaType::Double)
        QCOMPARE(actual.toDouble(), expected.toDouble());
    else if (expected.userType() == QMetaType::Bool)
        QCOMPARE(actual.toBool(), expected.toBool());
    else
        QCOMPARE(actual.toString(), expected.toString());
}

void tst_Document::formulaRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QXlsx::Document doc;
    doc.write(1, 1, 2);
    doc.write(1, 2, 3);
    doc.write(1, 3, QStringLiteral("=A1+B1"));
    QScopedPointer<QXlsx::Document> loaded(reload(doc, dir));
    QVERIFY(loaded);

    const std::shared_ptr<QXlsx::Cell> cell = loaded->cellAt(1, 3);
    QVERIFY(cell);
    QVERIFY(cell->hasFormula());
    QCOMPARE(cell->formula().formulaText(), QStringLiteral("A1+B1"));
}

void tst_Document::dateRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QDateTime dateTime(QDate(2024, 2, 29), QTime(13, 45, 30));
    QXlsx::Document doc;
    doc.write(1, 1, dateTime);
    doc.write(2, 1, QDate(1999, 12, 31));
    QScopedPointer<QXlsx::Document> loaded(reload(doc, dir));
    QVERIFY(loaded);

    const std::shared_ptr<QXlsx::Cell> dateTimeCell = loaded->cellAt(1, 1);
    QVERIFY(dateTimeCell);
    QVERIFY(dateTimeCell->isDateTime());
    QCOMPARE(dateTimeCell->dateTime().toDateTime(), dateTime);

    const std::shared_ptr<QXlsx::Cell> dateCell = loaded->cellAt(2, 1);
    QVERIFY(dateCell);
    QVERIFY(dateCell->isDateTime());
    QCOMPARE(dateCell->dateTime().toDate(), QDate(1999, 12, 31));
}

void tst_Document::formatRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QXlsx::Format format;
    format.setFontBold(true);
    format.setFontItalic(true);
    format.setFontColor(QColor(Qt::red));
    format.setPatternBackgroundColor(QColor(Qt::yellow));
    format.setNumberFormat(QStringLiteral("0.000"));
    format.setHorizontalAlignment(QXlsx::Format::AlignHCenter);

    QXlsx::Document doc;
    doc.write(1, 1, 1.5, format);
    doc.write(1, 2, 2.5);
    QScopedPointer<QXlsx::Document> loaded(reload(doc, dir));
    QVERIFY(loaded);

    const QXlsx::Format styled = loaded->cellAt(1, 1)->format();
    QVERIFY(styled.fontBold());
    QVERIFY(styled.fontItalic());
    QCOMPARE(styled.fontColor(), QColor(Qt::red));
    QCOMPARE(styled.patternBackgroundColor(), QColor(Qt::yellow));
    QCOMPARE(styled.numberFormat(), QStringLiteral("0.000"));
    QCOMPARE(styled.horizontalAlignment(), QXlsx::Format::AlignHCenter);

    QVERIFY(!loaded->cellAt(1, 2)->format().fontBold());
}

void tst_Document::sheetOperationsRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QXlsx::Document doc;
    doc.write(1, 1, QStringLiteral("first"));
    QVERIFY(doc.addSheet(QStringLiteral("Second")));
    doc.write(1, 1, QStringLiteral("second"));
    QVERIFY(doc.addSheet(QStringLiteral("Third")));
    doc.write(1, 1, QStringLiteral("third"));
    QVERIFY(doc.insertSheet(0, QStringLiteral("Zeroth")));
    QVERIFY(doc.renameSheet(QStringLiteral("Second"), QString::fromUtf8("Zw\xc3\xa9i")));
    QVERIFY(doc.copySheet(QStringLiteral("Sheet1"), QStringLiteral("Copy")));
    QVERIFY(doc.deleteSheet(QStringLiteral("Third")));
    QVERIFY(doc.moveSheet(QStringLiteral("Copy"), 1));

    const QStringList expected{QStringLiteral("Zeroth"), QStringLiteral("Copy"),
                               QStringLiteral("Sheet1"), QString::fromUtf8("Zw\xc3\xa9i")};
    QCOMPARE(doc.sheetNames(), expected);

    QScopedPointer<QXlsx::Document> loaded(reload(doc, dir));
    QVERIFY(loaded);
    QCOMPARE(loaded->sheetNames(), expected);
    QVERIFY(loaded->selectSheet(QStringLiteral("Sheet1")));
    QCOMPARE(loaded->read(1, 1).toString(), QStringLiteral("first"));
    QVERIFY(loaded->selectSheet(QStringLiteral("Copy")));
    QCOMPARE(loaded->read(1, 1).toString(), QStringLiteral("first"));
    QVERIFY(loaded->selectSheet(QString::fromUtf8("Zw\xc3\xa9i")));
    QCOMPARE(loaded->read(1, 1).toString(), QStringLiteral("second"));
    QVERIFY(loaded->selectSheet(QStringLiteral("Zeroth")));
    QVERIFY(!loaded->read(1, 1).isValid());
}

void tst_Document::mergedCellsRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QXlsx::Document doc;
    doc.write(2, 2, QStringLiteral("merged"));
    QVERIFY(doc.mergeCells(QXlsx::CellRange(QStringLiteral("B2:D4"))));
    QVERIFY(doc.mergeCells(QXlsx::CellRange(QStringLiteral("F1:F10"))));
    QScopedPointer<QXlsx::Document> loaded(reload(doc, dir));
    QVERIFY(loaded);

    QStringList merged;
    for (const QXlsx::CellRange &range : loaded->currentWorksheet()->mergedCells())
        merged.append(range.toString());
    merged.sort();
    QCOMPARE(merged, (QStringList{QStringLiteral("B2:D4"), QStringLiteral("F1:F10")}));
    QCOMPARE(loaded->read(2, 2).toString(), QStringLiteral("merged"));
}

void tst_Document::rowAndColumnPropertiesRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QXlsx::Document doc;
    doc.write(1, 1, 1);
    QVERIFY(doc.setColumnWidth(2, 33.5));
    QVERIFY(doc.setColumnHidden(4, true));
    QVERIFY(doc.setRowHeight(3, 40.0));
    QVERIFY(doc.setRowHidden(5, true));
    QScopedPointer<QXlsx::Document> loaded(reload(doc, dir));
    QVERIFY(loaded);

    QCOMPARE(loaded->columnWidth(2), 33.5);
    QVERIFY(loaded->isColumnHidden(4));
    QVERIFY(!loaded->isColumnHidden(2));
    QCOMPARE(loaded->rowHeight(3), 40.0);
    QVERIFY(loaded->isRowHidden(5));
    QVERIFY(!loaded->isRowHidden(3));
}

void tst_Document::documentPropertiesRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QXlsx::Document doc;
    doc.write(1, 1, 1);
    doc.setDocumentProperty(QStringLiteral("title"), QStringLiteral("Quarterly report"));
    doc.setDocumentProperty(QStringLiteral("creator"), QString::fromUtf8("J\xc3\xb6rg"));
    doc.setDocumentProperty(QStringLiteral("company"), QStringLiteral("ACME"));
    QScopedPointer<QXlsx::Document> loaded(reload(doc, dir));
    QVERIFY(loaded);

    QCOMPARE(loaded->documentProperty(QStringLiteral("title")), QStringLiteral("Quarterly report"));
    QCOMPARE(loaded->documentProperty(QStringLiteral("creator")), QString::fromUtf8("J\xc3\xb6rg"));
    QCOMPARE(loaded->documentProperty(QStringLiteral("company")), QStringLiteral("ACME"));
}

void tst_Document::multipleImagesRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QXlsx::Document doc;
    const QList<QColor> colors{Qt::red, Qt::green, Qt::blue};
    for (int i = 0; i < colors.size(); ++i) {
        QImage image(8 + i, 4 + i, QImage::Format_RGB32);
        image.fill(colors.at(i));
        QCOMPARE(doc.insertImage(1 + i * 10, 1, image), i + 1);
    }
    QScopedPointer<QXlsx::Document> loaded(reload(doc, dir));
    QVERIFY(loaded);

    QCOMPARE(loaded->getImageCount(), uint(colors.size()));
    for (int i = 0; i < colors.size(); ++i) {
        QImage image;
        QVERIFY(loaded->getImage(i + 1, image));
        QCOMPARE(image.size(), QSize(8 + i, 4 + i));
        QCOMPARE(image.pixelColor(0, 0), colors.at(i));
    }
}

void tst_Document::saveTwiceIsStable()
{
    QXlsx::Document doc;
    doc.write(1, 1, QStringLiteral("stable"));
    const QByteArray first  = saveToBytes(doc);
    const QByteArray second = saveToBytes(doc);
    QVERIFY(!first.isEmpty());
    QVERIFY(!second.isEmpty());

    QByteArray copy = second;
    QBuffer buffer(&copy);
    QVERIFY(buffer.open(QIODevice::ReadOnly));
    QXlsx::Document loaded(&buffer);
    QVERIFY(loaded.load());
    QCOMPARE(loaded.read(1, 1).toString(), QStringLiteral("stable"));
}

void tst_Document::loadFromDeviceMatchesLoadFromFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("device.xlsx"));
    QXlsx::Document doc;
    for (int row = 1; row <= 50; ++row)
        doc.write(row, 1, row * row);
    QVERIFY(doc.saveAs(path));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QXlsx::Document fromDevice(&file);
    QXlsx::Document fromPath(path);
    QVERIFY(fromDevice.load());
    QVERIFY(fromPath.load());
    QCOMPARE(fromDevice.dimension().toString(), fromPath.dimension().toString());
    for (int row = 1; row <= 50; ++row)
        QCOMPARE(fromDevice.read(row, 1), fromPath.read(row, 1));
}

void tst_Document::loadMissingFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("does-not-exist.xlsx"));
    QXlsx::Document doc(path);
    QVERIFY(!doc.load());
    QVERIFY(doc.write(1, 1, 1));
    QVERIFY(doc.save());
    QXlsx::Document saved(path);
    QVERIFY(saved.load());
}

QTEST_MAIN(tst_Document)
#include "tst_document.moc"
