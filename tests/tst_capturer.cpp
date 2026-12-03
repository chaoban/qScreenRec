// 單元測試：capture/（螢幕清單、「錄哪個螢幕」的判斷、DXGI／GDI 擷取）
// 用 QApplication 啟動，才會和主程式一樣是 Per-Monitor DPI 感知（螢幕座標＝實體像素）。
// 實際擷取的測試需要已登入的桌面；在遠端桌面或沒有螢幕的環境會略過（SKIP）。
#include "capture/capturer.h"
#include "capture/dxgicapturer.h"
#include "capture/gdicapturer.h"

#include <QElapsedTimer>
#include <QtTest>
#include <windows.h>

namespace {
MonitorInfo fakeMonitor(int index, const QRect &rect, bool primary = false)
{
    MonitorInfo m;
    m.index = index;
    m.deviceName = QStringLiteral("\\\\.\\FAKE%1").arg(index + 1);
    m.rect = rect;
    m.primary = primary;
    m.handle = 0; // 不會與真的 HMONITOR 相同，強迫走「座標包含游標」的判斷
    return m;
}

// 0、1 號放在遠離游標的位置；2 號涵蓋整個虛擬桌面 → 游標一定在 2 號上
QList<MonitorInfo> fakeList()
{
    return { fakeMonitor(0, QRect(900000, 900000, 10, 10), true),
             fakeMonitor(1, QRect(-900000, 900000, 10, 10)),
             fakeMonitor(2, QRect(-100000, -100000, 200000, 200000)) };
}

bool cursorAvailable()
{
    POINT pt{};
    return GetCursorPos(&pt) != 0;
}

Capturer::Status acquireFirstFrame(Capturer &cap)
{
    QElapsedTimer t;
    t.start();
    Capturer::Status st = cap.acquire(100);
    while (st != Capturer::Status::NewFrame && t.elapsed() < 1500)
        st = cap.acquire(100);
    return st;
}
} // namespace

class TestCapturer : public QObject
{
    Q_OBJECT

private slots:
    void resolveMonitorIndex_data()
    {
        QTest::addColumn<int>("setting");
        QTest::addColumn<int>("expected");
        QTest::newRow("explicit monitor 1") << 0 << 0;
        QTest::newRow("explicit monitor 2") << 1 << 1;
        QTest::newRow("explicit monitor 3") << 2 << 2;
        QTest::newRow("-1 follows the mouse") << -1 << 2;
        QTest::newRow("unplugged monitor follows the mouse") << 3 << 2;
        QTest::newRow("far out of range follows the mouse") << 99 << 2;
    }

    void resolveMonitorIndex()
    {
        if (!cursorAvailable())
            QSKIP("GetCursorPos is not available in this session");
        QFETCH(int, setting);
        QFETCH(int, expected);
        QCOMPARE(Capturer::resolveMonitorIndex(setting, fakeList()), expected);
    }

    void resolveWithEmptyListIsZero()
    {
        QCOMPARE(Capturer::resolveMonitorIndex(-1, {}), 0);
        QCOMPARE(Capturer::resolveMonitorIndex(3, {}), 0);
    }

    void cursorOutsideEveryMonitorFallsBackToFirst()
    {
        const QList<MonitorInfo> list = { fakeMonitor(0, QRect(900000, 900000, 10, 10), true),
                                          fakeMonitor(1, QRect(-900000, 900000, 10, 10)) };
        QCOMPARE(Capturer::monitorIndexAtCursor(list), 0);
    }

    void displayName_data()
    {
        QTest::addColumn<int>("index");
        QTest::addColumn<QSize>("size");
        QTest::addColumn<bool>("primary");
        QTest::addColumn<QString>("expected");
        QTest::newRow("primary") << 0 << QSize(1920, 1080) << true << QStringLiteral("Monitor 1 (1920×1080) – Primary");
        QTest::newRow("secondary") << 1 << QSize(3440, 1440) << false << QStringLiteral("Monitor 2 (3440×1440)");
    }

    void displayName()
    {
        QFETCH(int, index);
        QFETCH(QSize, size);
        QFETCH(bool, primary);
        QFETCH(QString, expected);
        QCOMPARE(fakeMonitor(index, QRect(QPoint(0, 0), size), primary).displayName(), expected);
    }

    // 真實螢幕：主螢幕排第一、索引連續、其餘由左到右
    void realMonitorsAreOrdered()
    {
        const QList<MonitorInfo> list = Capturer::monitors();
        if (list.isEmpty())
            QSKIP("no monitor attached");
        QVERIFY(list.first().primary);
        for (int i = 0; i < list.size(); ++i) {
            const MonitorInfo &m = list.at(i);
            QCOMPARE(m.index, i);
            QVERIFY(!m.rect.isEmpty());
            QVERIFY(m.handle != 0);
            QVERIFY(m.deviceName.startsWith(QStringLiteral("\\\\.\\")));
            if (i > 0)
                QVERIFY(!m.primary);
            if (i > 1)
                QVERIFY(list.at(i - 1).rect.left() <= m.rect.left());
        }
        const int atCursor = Capturer::resolveMonitorIndex(-1, list); // -1 = 滑鼠所在螢幕
        QVERIFY(atCursor >= 0 && atCursor < list.size());
    }

    void dxgiCapturesPrimary()
    {
        const QList<MonitorInfo> list = Capturer::monitors();
        if (list.isEmpty())
            QSKIP("no monitor attached");
        DxgiCapturer cap;
        QString error;
        if (!cap.open(list.first(), &error))
            QSKIP(qPrintable(QStringLiteral("DXGI unavailable here: ") + error));
        QCOMPARE(cap.backendName(), QStringLiteral("DXGI"));
        const Capturer::Status st = acquireFirstFrame(cap);
        QVERIFY(st == Capturer::Status::NewFrame || st == Capturer::Status::NoChange);
        // DXGI 輸出尺寸＝螢幕實體像素，必須與 MonitorInfo 一致，否則錄影的畫面大小會錯
        QCOMPARE(cap.image().size(), list.first().rect.size());
    }

    void gdiCapturesPrimary()
    {
        const QList<MonitorInfo> list = Capturer::monitors();
        if (list.isEmpty())
            QSKIP("no monitor attached");
        GdiCapturer cap;
        QString error;
        QVERIFY2(cap.open(list.first(), &error), qPrintable(error));
        QCOMPARE(cap.backendName(), QStringLiteral("GDI"));
        QCOMPARE(int(cap.acquire(0)), int(Capturer::Status::NewFrame));
        QCOMPARE(cap.image().size(), list.first().rect.size());
    }

    void createPrefersDxgiThenGdi()
    {
        const QList<MonitorInfo> list = Capturer::monitors();
        if (list.isEmpty())
            QSKIP("no monitor attached");
        QString error;
        std::unique_ptr<Capturer> cap = Capturer::create(list.first(), &error);
        QVERIFY2(cap, qPrintable(error));
        const QString backend = cap->backendName();
        QVERIFY(backend == QLatin1String("DXGI") || backend == QLatin1String("GDI"));
        QCOMPARE(cap->monitor().index, list.first().index);
    }
};

QTEST_MAIN(TestCapturer)
#include "tst_capturer.moc"
