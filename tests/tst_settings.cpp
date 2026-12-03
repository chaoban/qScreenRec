// 單元測試：core/settings（AppSettings）
// 涵蓋：預設值、儲存／讀取、範圍檢查、版本遷移，以及「設定機碼名稱、列舉數值」這兩個跨版本相容的契約。
// 測試一律改寫到暫存資料夾的 INI 檔，不會動到使用者真正的設定（登錄 HKCU\Software\SAISAI\qScreenRec）。
#include "core/settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

namespace {
QString keyText(const QKeySequence &k)
{
    return k.toString(QKeySequence::PortableText);
}

void writeRaw(const char *key, const QVariant &value)
{
    QSettings s;
    s.setValue(QString::fromLatin1(key), value);
}

QVariant readRaw(const char *key)
{
    return QSettings().value(QString::fromLatin1(key));
}

// 逐欄比較兩份設定（新增欄位時請一併加進來）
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
    QCOMPARE(keyText(a.hotkey), keyText(b.hotkey));
    QCOMPARE(a.language, b.language);
    QCOMPARE(a.autostart, b.autostart);
    QCOMPARE(a.notifyOnSave, b.notifyOnSave);
    QCOMPARE(a.ffmpegPath, b.ffmpegPath);
}

AppSettings nonDefaultSettings(const QString &outDir)
{
    AppSettings a;
    a.monitorIndex = 1;
    a.format = VideoFormat::Mkv;
    a.resolution = Resolution::P720;
    a.fps = 60;
    a.quality = Quality::Low;
    a.drawCursor = false;
    a.highlightClicks = true;
    a.durationLimitMin = 90;
    a.countdownSec = 0;
    a.outputDir = outDir;
    a.encoder = QStringLiteral("h264_qsv");
    a.watermarkEnabled = true;
    a.watermarkText = QStringLiteral("SAISAI 測試浮水印");
    a.watermarkPos = WatermarkPosition::TopLeft;
    a.watermarkOpacity = 35;
    a.hotkey = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F9);
    a.language = QStringLiteral("en");
    a.autostart = true;
    a.notifyOnSave = false;
    a.ffmpegPath = QStringLiteral("C:/tools/ffmpeg/bin/ffmpeg.exe");
    return a;
}
} // namespace

class TestSettings : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        QCoreApplication::setOrganizationName(QStringLiteral("SAISAI-Test"));
        QCoreApplication::setApplicationName(QStringLiteral("qScreenRec-tst_settings"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, m_dir.path());
        // 安全檢查：確定寫到暫存 INI 檔，而不是使用者的登錄機碼
        QSettings s;
        QCOMPARE(s.format(), QSettings::IniFormat);
        QVERIFY2(QDir::cleanPath(s.fileName()).startsWith(QDir::cleanPath(m_dir.path())), qPrintable(s.fileName()));
    }

    void init() { QSettings().clear(); }

    void defaults()
    {
        const AppSettings a;
        QCOMPARE(a.monitorIndex, int(AppSettings::kMonitorFollowMouse));
        QCOMPARE(int(a.format), int(VideoFormat::Mp4));
        QCOMPARE(int(a.resolution), int(Resolution::Original));
        QCOMPARE(a.fps, 30);
        QCOMPARE(int(a.quality), int(Quality::High));
        QVERIFY(a.drawCursor);
        QVERIFY(!a.highlightClicks);
        QCOMPARE(a.durationLimitMin, 0);
        QCOMPARE(a.countdownSec, 3);
        QVERIFY(a.encoder.isEmpty());
        QVERIFY(!a.watermarkEnabled);
        QCOMPARE(int(a.watermarkPos), int(WatermarkPosition::BottomRight));
        QCOMPARE(a.watermarkOpacity, 70);
        QCOMPARE(keyText(a.hotkey), QStringLiteral("Ctrl+Alt+R"));
        QVERIFY(a.language.isEmpty());
        QVERIFY(!a.autostart);
        QVERIFY(a.notifyOnSave);
        QVERIFY(a.ffmpegPath.isEmpty());
        QCOMPARE(int(AppSettings::kWatermarkMaxChars), 20);
    }

    void loadFromEmptyStoreGivesDefaults()
    {
        AppSettings expected;
        expected.outputDir = AppSettings::defaultOutputDir();
        expectSame(AppSettings::load(), expected);
    }

    void defaultOutputDirIsInsideVideos()
    {
        const QString dir = AppSettings::defaultOutputDir();
        QVERIFY(!dir.isEmpty());
        QCOMPARE(QFileInfo(dir).fileName(), QStringLiteral("qScreenRec"));
    }

    void saveLoadRoundTrip()
    {
        const AppSettings in = nonDefaultSettings(m_dir.filePath(QStringLiteral("out")));
        in.save();
        expectSame(AppSettings::load(), in);
    }

    // 設定機碼名稱是跨版本契約：改名會讓舊版使用者升級後遺失設定。
    // 若是刻意新增或改名，請同步更新本測試、docs/ARCHITECTURE.md 的「持久化資料」表，並寫遷移程式。
    void persistedKeysAreStable()
    {
        AppSettings().save();
        QStringList keys = QSettings().allKeys();
        keys.sort();
        QStringList expected = {
            QStringLiteral("general/autostart"),        QStringLiteral("general/ffmpegPath"),
            QStringLiteral("general/hotkey"),           QStringLiteral("general/language"),
            QStringLiteral("general/notifyOnSave"),     QStringLiteral("record/countdownSec"),
            QStringLiteral("record/drawCursor"),        QStringLiteral("record/durationLimitMin"),
            QStringLiteral("record/encoder"),           QStringLiteral("record/format"),
            QStringLiteral("record/fps"),               QStringLiteral("record/highlightClicks"),
            QStringLiteral("record/monitor"),           QStringLiteral("record/outputDir"),
            QStringLiteral("record/quality"),           QStringLiteral("record/resolution"),
            QStringLiteral("watermark/enabled"),        QStringLiteral("watermark/opacity"),
            QStringLiteral("watermark/position"),       QStringLiteral("watermark/text"),
        };
        expected.sort();
        QCOMPARE(keys, expected);
    }

    // 列舉以整數存檔：調整順序或數值，舊設定會被讀成別的選項
    void persistedEnumValuesAreStable()
    {
        QCOMPARE(int(VideoFormat::Mp4), 0);
        QCOMPARE(int(VideoFormat::Mkv), 1);
        QCOMPARE(int(VideoFormat::Gif), 2);
        QCOMPARE(int(Resolution::Original), 0);
        QCOMPARE(int(Resolution::P2160), 1);
        QCOMPARE(int(Resolution::P1440), 2);
        QCOMPARE(int(Resolution::P1080), 3);
        QCOMPARE(int(Resolution::P720), 4);
        QCOMPARE(int(Resolution::P480), 5);
        QCOMPARE(int(Quality::High), 0);
        QCOMPARE(int(Quality::Medium), 1);
        QCOMPARE(int(Quality::Low), 2);
        QCOMPARE(int(WatermarkPosition::TopLeft), 0);
        QCOMPARE(int(WatermarkPosition::TopRight), 1);
        QCOMPARE(int(WatermarkPosition::BottomLeft), 2);
        QCOMPARE(int(WatermarkPosition::BottomRight), 3);
        QCOMPARE(int(WatermarkPosition::Center), 4);
    }

    void clampsTooHighValues()
    {
        writeRaw("record/fps", 1000);
        writeRaw("record/durationLimitMin", 100000);
        writeRaw("record/countdownSec", 99);
        writeRaw("watermark/opacity", 500);
        const AppSettings a = AppSettings::load();
        QCOMPARE(a.fps, 60);
        QCOMPARE(a.durationLimitMin, 24 * 60);
        QCOMPARE(a.countdownSec, 10);
        QCOMPARE(a.watermarkOpacity, 100);
    }

    void clampsTooLowValues()
    {
        writeRaw("record/fps", 1);
        writeRaw("record/durationLimitMin", -5);
        writeRaw("record/countdownSec", -1);
        writeRaw("watermark/opacity", 0);
        writeRaw("record/monitor", -7);
        const AppSettings a = AppSettings::load();
        QCOMPARE(a.fps, 5);
        QCOMPARE(a.durationLimitMin, 0);
        QCOMPARE(a.countdownSec, 0);
        QCOMPARE(a.watermarkOpacity, 10);
        QCOMPARE(a.monitorIndex, int(AppSettings::kMonitorFollowMouse));
    }

    void invalidEnumsFallBackToDefault()
    {
        writeRaw("record/format", 9);
        writeRaw("record/resolution", QStringLiteral("abc"));
        writeRaw("record/quality", -1);
        writeRaw("watermark/position", 5);
        const AppSettings a = AppSettings::load();
        QCOMPARE(int(a.format), int(VideoFormat::Mp4));
        QCOMPARE(int(a.resolution), int(Resolution::Original));
        QCOMPARE(int(a.quality), int(Quality::High));
        QCOMPARE(int(a.watermarkPos), int(WatermarkPosition::BottomRight));
    }

    void watermarkTextIsLimitedTo20Chars()
    {
        const QString longText = QStringLiteral("一二三四五六七八九十ABCDEFGHIJKLMNO"); // 25 字
        QCOMPARE(longText.size(), 25);
        writeRaw("watermark/text", longText);
        QCOMPARE(AppSettings::load().watermarkText, longText.left(20));

        AppSettings a;
        a.watermarkText = longText;
        a.save();
        QCOMPARE(readRaw("watermark/text").toString(), longText.left(20));
    }

    void emptyOutputDirFallsBackToDefault()
    {
        writeRaw("record/outputDir", QString());
        QCOMPARE(AppSettings::load().outputDir, AppSettings::defaultOutputDir());
    }

    // 1.0.0 預設固定錄主螢幕（0）；1.0.1 起預設改為「滑鼠所在螢幕」（-1），只遷移一次
    void monitorMigration_data()
    {
        QTest::addColumn<int>("stored");
        QTest::addColumn<int>("expected");
        QTest::newRow("1.0.0 default primary -> follow mouse") << 0 << -1;
        QTest::newRow("explicit second monitor kept") << 1 << 1;
        QTest::newRow("follow mouse kept") << -1 << -1;
    }

    void monitorMigration()
    {
        QFETCH(int, stored);
        QFETCH(int, expected);
        writeRaw("record/monitor", stored); // 沒有 monitorMigrated 旗標 = 1.0.0 留下的設定
        QCOMPARE(AppSettings::load().monitorIndex, expected);
        QCOMPARE(readRaw("record/monitor").toInt(), expected); // 遷移結果要寫回
        QVERIFY(readRaw("record/monitorMigrated").toBool());
    }

    void monitorMigrationRunsOnlyOnce()
    {
        AppSettings::load();                 // 第一次以 1.0.1 啟動：完成遷移
        AppSettings a = AppSettings::load();
        a.monitorIndex = 0;                  // 使用者之後刻意指定「螢幕 1」
        a.save();
        QCOMPARE(AppSettings::load().monitorIndex, 0); // 不可再被改回「滑鼠所在螢幕」
    }

    // 1.0.0 預設 Ctrl+Shift+R 與瀏覽器「強制重新整理」衝突，自動改成 Ctrl+Alt+R，只做一次
    void hotkeyMigration()
    {
        writeRaw("general/hotkey", QStringLiteral("Ctrl+Shift+R"));
        const AppSettings a = AppSettings::load();
        QCOMPARE(keyText(a.hotkey), QStringLiteral("Ctrl+Alt+R"));
        QCOMPARE(readRaw("general/hotkey").toString(), QStringLiteral("Ctrl+Alt+R"));

        AppSettings b = a;                   // 使用者之後刻意改回 Ctrl+Shift+R：要保留
        b.hotkey = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R);
        b.save();
        QCOMPARE(keyText(AppSettings::load().hotkey), QStringLiteral("Ctrl+Shift+R"));
    }

    void hotkeyMigrationKeepsCustomHotkey()
    {
        writeRaw("general/hotkey", QStringLiteral("Ctrl+Alt+F10"));
        QCOMPARE(keyText(AppSettings::load().hotkey), QStringLiteral("Ctrl+Alt+F10"));
    }

    void fileExtension_data()
    {
        QTest::addColumn<int>("format");
        QTest::addColumn<QString>("ext");
        QTest::newRow("mp4") << int(VideoFormat::Mp4) << QStringLiteral("mp4");
        QTest::newRow("mkv") << int(VideoFormat::Mkv) << QStringLiteral("mkv");
        QTest::newRow("gif") << int(VideoFormat::Gif) << QStringLiteral("gif");
    }

    void fileExtension()
    {
        QFETCH(int, format);
        QFETCH(QString, ext);
        AppSettings a;
        a.format = VideoFormat(format);
        QCOMPARE(a.fileExtension(), ext);
    }

    void targetHeight_data()
    {
        QTest::addColumn<int>("resolution");
        QTest::addColumn<int>("height");
        QTest::newRow("original") << int(Resolution::Original) << 0;
        QTest::newRow("2160p") << int(Resolution::P2160) << 2160;
        QTest::newRow("1440p") << int(Resolution::P1440) << 1440;
        QTest::newRow("1080p") << int(Resolution::P1080) << 1080;
        QTest::newRow("720p") << int(Resolution::P720) << 720;
        QTest::newRow("480p") << int(Resolution::P480) << 480;
    }

    void targetHeight()
    {
        QFETCH(int, resolution);
        QFETCH(int, height);
        AppSettings a;
        a.resolution = Resolution(resolution);
        QCOMPARE(a.targetHeight(), height);
    }

    void effectiveLanguage()
    {
        const QString sys = AppSettings::systemLanguage();
        QVERIFY(sys == QLatin1String("zh_TW") || sys == QLatin1String("en"));
        AppSettings a;
        QCOMPARE(a.effectiveLanguage(), sys);
        a.language = QStringLiteral("en");
        QCOMPARE(a.effectiveLanguage(), QStringLiteral("en"));
        a.language = QStringLiteral("zh_TW");
        QCOMPARE(a.effectiveLanguage(), QStringLiteral("zh_TW"));
    }

private:
    QTemporaryDir m_dir;
};

QTEST_GUILESS_MAIN(TestSettings)
#include "tst_settings.moc"
