// 單元測試：ui/settingsdialog（設定視窗）
// 重點是「打開再按確定，設定不能被改掉」：每個欄位都要正確對應到畫面上的元件。
// 新增設定欄位時，請把它加進 nonDefaultSettings() 與 expectSame()。
#include "capture/capturer.h"
#include "core/autostart.h"
#include "ui/settingsdialog.h"

#include <QDir>
#include <QTabWidget>
#include <QtTest>

namespace {
void expectSame(const AppSettings &a, const AppSettings &b)
{
    QCOMPARE(a.monitorIndex, b.monitorIndex);
    QCOMPARE(int(a.format), int(b.format));
    QCOMPARE(int(a.resolution), int(b.resolution));
    QCOMPARE(a.fps, b.fps);
    QCOMPARE(int(a.quality), int(b.quality));
    QCOMPARE(a.drawCursor, b.drawCursor);
    QCOMPARE(a.highlightClicks, b.highlightClicks);
    QCOMPARE(a.durationLimitMin, b.durationLimitMin);
    QCOMPARE(a.countdownSec, b.countdownSec);
    QCOMPARE(a.outputDir, b.outputDir);
    QCOMPARE(a.encoder, b.encoder);
    QCOMPARE(a.watermarkEnabled, b.watermarkEnabled);
    QCOMPARE(a.watermarkText, b.watermarkText);
    QCOMPARE(int(a.watermarkPos), int(b.watermarkPos));
    QCOMPARE(a.watermarkOpacity, b.watermarkOpacity);
    QCOMPARE(a.hotkey.toString(QKeySequence::PortableText), b.hotkey.toString(QKeySequence::PortableText));
    QCOMPARE(a.language, b.language);
    QCOMPARE(a.autostart, b.autostart);
    QCOMPARE(a.notifyOnSave, b.notifyOnSave);
    QCOMPARE(a.ffmpegPath, b.ffmpegPath);
}

QString tempOutputDir()
{
    return QDir::toNativeSeparators(QDir::temp().filePath(QStringLiteral("qsr-settingsdialog-out")));
}

AppSettings defaultSettings()
{
    AppSettings a;
    a.outputDir = tempOutputDir(); // 畫面上顯示原生分隔符號，所以用原生格式比較
    return a;
}

AppSettings nonDefaultSettings()
{
    AppSettings a = defaultSettings();
    a.monitorIndex = Capturer::monitors().isEmpty() ? int(AppSettings::kMonitorFollowMouse) : 0;
    a.format = VideoFormat::Mkv;
    a.resolution = Resolution::P720;
    a.fps = 60;
    a.quality = Quality::Low;
    a.drawCursor = false;
    a.highlightClicks = true;
    a.durationLimitMin = 90;
    a.countdownSec = 0;
    a.encoder = QStringLiteral("h264_qsv");
    a.watermarkEnabled = true;
    a.watermarkText = QStringLiteral("SAISAI 測試");
    a.watermarkPos = WatermarkPosition::TopLeft;
    a.watermarkOpacity = 35;
    a.hotkey = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F9);
    a.language = QStringLiteral("en");
    a.autostart = !AutoStart::isPackaged(); // Store 版的勾選框固定為 false
    a.notifyOnSave = false;
    a.ffmpegPath = QStringLiteral("C:\\tools\\ffmpeg\\ffmpeg.exe");
    return a;
}

QList<EncoderInfo> twoEncoders()
{
    return { EncoderInfo{ QStringLiteral("h264_qsv"), QStringLiteral("Intel Quick Sync (GPU)"), true },
             EncoderInfo{ QStringLiteral("mpeg4"), QStringLiteral("MPEG-4 Part 2 (CPU)"), false } };
}
} // namespace

class TestSettingsDialog : public QObject
{
    Q_OBJECT

private slots:
    void roundTripKeepsEveryField_data()
    {
        QTest::addColumn<bool>("nonDefault");
        QTest::newRow("defaults") << false;
        QTest::newRow("non-defaults") << true;
    }

    void roundTripKeepsEveryField()
    {
        QFETCH(bool, nonDefault);
        const AppSettings in = nonDefault ? nonDefaultSettings() : defaultSettings();
        SettingsDialog dlg(in);
        expectSame(dlg.settings(), in);
    }

    void roundTripAfterEncodersDetected()
    {
        const AppSettings in = nonDefaultSettings();
        SettingsDialog dlg(in);
        dlg.setEncoders({}, true); // 偵測中
        expectSame(dlg.settings(), in);
        dlg.setEncoders(twoEncoders(), false);
        expectSame(dlg.settings(), in);
    }

    void encoderComesFromDetectedList()
    {
        AppSettings in = defaultSettings();
        in.encoder = QStringLiteral("h264_qsv");
        SettingsDialog dlg(in);
        QCOMPARE(dlg.settings().encoder, QStringLiteral("h264_qsv")); // 偵測完成前保留原設定
        dlg.setEncoders(twoEncoders(), false);
        QCOMPARE(dlg.settings().encoder, QStringLiteral("h264_qsv"));
        // 換了 ffmpeg 之後清單裡沒有 qsv → 回到「自動」
        dlg.setEncoders({ EncoderInfo{ QStringLiteral("mpeg4"), QStringLiteral("MPEG-4 Part 2 (CPU)"), false } }, false);
        QVERIFY(dlg.settings().encoder.isEmpty());
    }

    void watermarkNeedsText()
    {
        AppSettings in = defaultSettings();
        in.watermarkEnabled = true;
        in.watermarkText = QStringLiteral("   ");
        SettingsDialog dlg(in);
        QVERIFY(!dlg.settings().watermarkEnabled);
    }

    void emptyOutputDirUsesDefault()
    {
        AppSettings in = defaultSettings();
        in.outputDir.clear();
        SettingsDialog dlg(in);
        QCOMPARE(dlg.settings().outputDir, AppSettings::defaultOutputDir());
    }

    // 與系統匣選單一致：指定的螢幕已拔除時視為「滑鼠所在螢幕」
    void unpluggedMonitorShowsFollowMouse()
    {
        AppSettings in = defaultSettings();
        in.monitorIndex = 99;
        SettingsDialog dlg(in);
        QCOMPARE(dlg.settings().monitorIndex, int(AppSettings::kMonitorFollowMouse));
    }

    // App::showSettings(2) 依賴「一般」是第 3 個分頁（快捷鍵註冊失敗時直接開這頁）
    void tabsAreInExpectedOrder()
    {
        SettingsDialog dlg(defaultSettings());
        auto *tabs = dlg.findChild<QTabWidget *>();
        QVERIFY(tabs);
        QCOMPARE(tabs->count(), 3);
        QCOMPARE(tabs->tabText(0), QStringLiteral("Recording"));
        QCOMPARE(tabs->tabText(1), QStringLiteral("Watermark"));
        QCOMPARE(tabs->tabText(2), QStringLiteral("General"));
        dlg.setCurrentTab(2);
        QCOMPARE(tabs->currentIndex(), 2);
        dlg.setCurrentTab(7);  // 超出範圍：忽略
        QCOMPARE(tabs->currentIndex(), 2);
        dlg.setCurrentTab(-1);
        QCOMPARE(tabs->currentIndex(), 2);
    }
};

QTEST_MAIN(TestSettingsDialog)
#include "tst_settingsdialog.moc"
