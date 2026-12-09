// tst_cellreference.cpp

#include "xlsxcellrange.h"
#include "xlsxcellreference.h"

#include <QtTest>

class tst_CellReference : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void parse_data();
    void parse();
    void invalid_data();
    void invalid();
    void fromRowColumn_data();
    void fromRowColumn();
    void range_data();
    void range();
};

void tst_CellReference::parse_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<int>("row");
    QTest::addColumn<int>("column");
    QTest::addColumn<QString>("canonical");

    QTest::newRow("A1") << QStringLiteral("A1") << 1 << 1 << QStringLiteral("A1");
    QTest::newRow("Z9") << QStringLiteral("Z9") << 9 << 26 << QStringLiteral("Z9");
    QTest::newRow("AA10") << QStringLiteral("AA10") << 10 << 27 << QStringLiteral("AA10");
    QTest::newRow("AZ1") << QStringLiteral("AZ1") << 1 << 52 << QStringLiteral("AZ1");
    QTest::newRow("BA1") << QStringLiteral("BA1") << 1 << 53 << QStringLiteral("BA1");
    QTest::newRow("XFD1048576") << QStringLiteral("XFD1048576") << 1048576 << 16384
                                << QStringLiteral("XFD1048576");
    QTest::newRow("absolute") << QStringLiteral("$C$7") << 7 << 3 << QStringLiteral("C7");
}

void tst_CellReference::parse()
{
    QFETCH(QString, text);
    QFETCH(int, row);
    QFETCH(int, column);
    QFETCH(QString, canonical);

    const QXlsx::CellReference reference(text);
    QVERIFY(reference.isValid());
    QCOMPARE(reference.row(), row);
    QCOMPARE(reference.column(), column);
    QCOMPARE(reference.toString(), canonical);
}

void tst_CellReference::invalid_data()
{
    QTest::addColumn<QString>("text");
    QTest::newRow("empty") << QString();
    QTest::newRow("digits only") << QStringLiteral("12");
    QTest::newRow("letters only") << QStringLiteral("AB");
    QTest::newRow("reversed") << QStringLiteral("1A");
}

void tst_CellReference::invalid()
{
    QFETCH(QString, text);
    QVERIFY(!QXlsx::CellReference(text).isValid());
}

void tst_CellReference::fromRowColumn_data()
{
    QTest::addColumn<int>("row");
    QTest::addColumn<int>("column");
    QTest::addColumn<QString>("expected");

    QTest::newRow("A1") << 1 << 1 << QStringLiteral("A1");
    QTest::newRow("Z1") << 1 << 26 << QStringLiteral("Z1");
    QTest::newRow("AA1") << 1 << 27 << QStringLiteral("AA1");
    QTest::newRow("ZZ5") << 5 << 702 << QStringLiteral("ZZ5");
    QTest::newRow("AAA5") << 5 << 703 << QStringLiteral("AAA5");
}

void tst_CellReference::fromRowColumn()
{
    QFETCH(int, row);
    QFETCH(int, column);
    QFETCH(QString, expected);

    const QXlsx::CellReference reference(row, column);
    QVERIFY(reference.isValid());
    QCOMPARE(reference.toString(), expected);
    QCOMPARE(QXlsx::CellReference(expected), reference);
}

void tst_CellReference::range_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<int>("firstRow");
    QTest::addColumn<int>("firstColumn");
    QTest::addColumn<int>("lastRow");
    QTest::addColumn<int>("lastColumn");

    QTest::newRow("block") << QStringLiteral("B2:D5") << 2 << 2 << 5 << 4;
    QTest::newRow("single row") << QStringLiteral("A1:Z1") << 1 << 1 << 1 << 26;
    QTest::newRow("single cell") << QStringLiteral("C3") << 3 << 3 << 3 << 3;
}

void tst_CellReference::range()
{
    QFETCH(QString, text);
    QFETCH(int, firstRow);
    QFETCH(int, firstColumn);
    QFETCH(int, lastRow);
    QFETCH(int, lastColumn);

    const QXlsx::CellRange range(text);
    QVERIFY(range.isValid());
    QCOMPARE(range.firstRow(), firstRow);
    QCOMPARE(range.firstColumn(), firstColumn);
    QCOMPARE(range.lastRow(), lastRow);
    QCOMPARE(range.lastColumn(), lastColumn);
    QCOMPARE(range.rowCount(), lastRow - firstRow + 1);
    QCOMPARE(range.columnCount(), lastColumn - firstColumn + 1);
    QCOMPARE(QXlsx::CellRange(firstRow, firstColumn, lastRow, lastColumn), range);
}

QTEST_MAIN(tst_CellReference)
#include "tst_cellreference.moc"
