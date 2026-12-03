// 單元測試：core/watermark（浮水印圖層的產生與位置）
// 以「畫到透明畫布後，找出有顏色的範圍」的方式驗證，不依賴字型的精確像素。
#include "core/watermark.h"

#include <QPainter>
#include <QtTest>

namespace {
QImage paintOnFrame(const Watermark &wm, const QSize &frame)
{
    QImage img(frame, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    wm.paint(p);
    p.end();
    return img;
}

// 畫面中 alpha > 0 的像素範圍
QRect paintedBounds(const QImage &img)
{
    int l = img.width(), t = img.height(), r = -1, b = -1;
    for (int y = 0; y < img.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            if (qAlpha(line[x]) > 0) {
                l = qMin(l, x);
                r = qMax(r, x);
                t = qMin(t, y);
                b = qMax(b, y);
            }
        }
    }
    return r < 0 ? QRect() : QRect(QPoint(l, t), QPoint(r, b));
}

int maxAlpha(const QImage &img)
{
    int m = 0;
    for (int y = 0; y < img.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x)
            m = qMax(m, qAlpha(line[x]));
    }
    return m;
}

const QString kText = QStringLiteral("SAISAI.Dev");
} // namespace

class TestWatermark : public QObject
{
    Q_OBJECT

private slots:
    void emptyTextRendersNothing_data()
    {
        QTest::addColumn<QString>("text");
        QTest::newRow("empty") << QString();
        QTest::newRow("spaces") << QStringLiteral("   ");
        QTest::newRow("whitespace") << QStringLiteral("\t \n");
    }

    void emptyTextRendersNothing()
    {
        QFETCH(QString, text);
        QVERIFY(Watermark::render(text, 1080, 70).isNull());
        Watermark wm;
        wm.configure(text, WatermarkPosition::BottomRight, 70, QSize(1920, 1080));
        QVERIFY(wm.isEmpty());
        QVERIFY(paintedBounds(paintOnFrame(wm, QSize(320, 180))).isNull()); // paint() 對空浮水印不做事
    }

    void textIsLimitedTo20Chars()
    {
        const QString t21 = QStringLiteral("ABCDEFGHIJKLMNOPQRSTU");
        QCOMPARE(t21.size(), 21);
        QCOMPARE(Watermark::render(t21, 1080, 100), Watermark::render(t21.left(20), 1080, 100));
        QVERIFY(Watermark::render(t21.left(20), 1080, 100).width() > Watermark::render(t21.left(19), 1080, 100).width());
    }

    void surroundingWhitespaceIsTrimmed()
    {
        QCOMPARE(Watermark::render(QStringLiteral("  Hi  "), 1080, 100), Watermark::render(QStringLiteral("Hi"), 1080, 100));
    }

    void sizeScalesWithFrameHeight()
    {
        const QImage h2160 = Watermark::render(kText, 2160, 100);
        const QImage h1080 = Watermark::render(kText, 1080, 100);
        const QImage h720 = Watermark::render(kText, 720, 100);
        QVERIFY(h2160.height() > h1080.height());
        QVERIFY(h1080.height() > h720.height());
        QVERIFY(h2160.width() > h1080.width());
        // 字級下限 14px：很小的畫面不會再縮
        QCOMPARE(Watermark::render(kText, 100, 100), Watermark::render(kText, 200, 100));
    }

    void opacityIsClamped()
    {
        QCOMPARE(Watermark::render(kText, 1080, 0), Watermark::render(kText, 1080, 10));
        QCOMPARE(Watermark::render(kText, 1080, 500), Watermark::render(kText, 1080, 100));
    }

    void opacityControlsAlpha()
    {
        const int a10 = maxAlpha(Watermark::render(kText, 1080, 10));
        const int a50 = maxAlpha(Watermark::render(kText, 1080, 50));
        const int a100 = maxAlpha(Watermark::render(kText, 1080, 100));
        QVERIFY2(a10 < a50 && a50 < a100, qPrintable(QStringLiteral("%1 %2 %3").arg(a10).arg(a50).arg(a100)));
        QVERIFY(a100 >= 250);
    }

    // 白字＋深色外框（任何背景都看得到）
    void whiteTextWithDarkOutline()
    {
        const QImage img = Watermark::render(kText, 1080, 100);
        bool white = false, dark = false;
        for (int y = 0; y < img.height(); ++y) {
            const auto *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            for (int x = 0; x < img.width(); ++x) {
                const QRgb c = line[x];
                if (qAlpha(c) >= 250 && qRed(c) >= 245 && qGreen(c) >= 245 && qBlue(c) >= 245)
                    white = true;
                if (qAlpha(c) >= 150 && qRed(c) <= 40 && qGreen(c) <= 40 && qBlue(c) <= 40)
                    dark = true;
            }
        }
        QVERIFY(white);
        QVERIFY(dark);
    }

    void configureUsesRenderedLayer()
    {
        Watermark wm;
        wm.configure(kText, WatermarkPosition::TopLeft, 60, QSize(1920, 1080));
        QCOMPARE(wm.layer(), Watermark::render(kText, 1080, 60));
    }

    void positions_data()
    {
        QTest::addColumn<QSize>("frame");
        QTest::addColumn<int>("pos");
        const QList<QSize> frames = { { 1920, 1080 }, { 3440, 1440 }, { 1280, 720 } };
        const QList<QPair<int, const char *>> positions = {
            { int(WatermarkPosition::TopLeft), "TopLeft" },
            { int(WatermarkPosition::TopRight), "TopRight" },
            { int(WatermarkPosition::BottomLeft), "BottomLeft" },
            { int(WatermarkPosition::BottomRight), "BottomRight" },
            { int(WatermarkPosition::Center), "Center" },
        };
        for (const QSize &f : frames) {
            for (const auto &p : positions) {
                const QByteArray tag = QByteArray::number(f.width()) + 'x' + QByteArray::number(f.height()) + ' ' + p.second;
                QTest::newRow(tag.constData()) << f << p.first;
            }
        }
    }

    void positions()
    {
        QFETCH(QSize, frame);
        QFETCH(int, pos);
        Watermark wm;
        wm.configure(QStringLiteral("SAISAI.Dev 螢幕錄影測試ABC"), WatermarkPosition(pos), 100, frame);
        QVERIFY(!wm.isEmpty());
        const QRect bb = paintedBounds(paintOnFrame(wm, frame));
        QVERIFY(!bb.isNull());
        const int W = frame.width();
        const int H = frame.height();
        QVERIFY2(QRect(QPoint(0, 0), frame).contains(bb), "watermark must stay inside the frame");
        const int margin = qMax(8, H / 40);
        const int left = bb.left(), top = bb.top(), right = W - 1 - bb.right(), bottom = H - 1 - bb.bottom();
        switch (WatermarkPosition(pos)) {
        case WatermarkPosition::TopLeft:
            QVERIFY(left >= margin && top >= margin && bb.right() < W / 2 && bb.bottom() < H / 2);
            break;
        case WatermarkPosition::TopRight:
            QVERIFY(right >= margin && top >= margin && bb.left() > W / 2 && bb.bottom() < H / 2);
            break;
        case WatermarkPosition::BottomLeft:
            QVERIFY(left >= margin && bottom >= margin && bb.right() < W / 2 && bb.top() > H / 2);
            break;
        case WatermarkPosition::BottomRight:
            QVERIFY(right >= margin && bottom >= margin && bb.left() > W / 2 && bb.top() > H / 2);
            break;
        case WatermarkPosition::Center:
            QVERIFY(qAbs(bb.center().x() - W / 2) <= W / 20);
            QVERIFY(qAbs(bb.center().y() - H / 2) <= H / 20);
            break;
        }
    }
};

QTEST_MAIN(TestWatermark)
#include "tst_watermark.moc"
