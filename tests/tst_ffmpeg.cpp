// 單元測試：core/ffmpeg（尋找 ffmpeg、編碼器清單、輸出尺寸、命令列參數組裝）
// 只測不需要真的執行 ffmpeg 的部分；實際錄影與偵測編碼器放在 tst_recorder_integration。
#include "core/ffmpeg.h"
#include "core/settings.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

namespace {
// 輸入端（"-i" 之前）某個旗標的值
QString inputValue(const QStringList &args, const QString &flag)
{
    const int input = args.indexOf(QStringLiteral("-i"));
    const int i = args.indexOf(flag);
    return (i >= 0 && i < input && i + 1 < args.size()) ? args.at(i + 1) : QString();
}

// 輸出端（"-i" 之後）某個旗標的值
QString outputValue(const QStringList &args, const QString &flag)
{
    const int input = args.indexOf(QStringLiteral("-i"));
    const int i = args.indexOf(flag, input + 1);
    return (i >= 0 && i + 1 < args.size()) ? args.at(i + 1) : QString();
}

bool hasOutputFlag(const QStringList &args, const QString &flag)
{
    const int input = args.indexOf(QStringLiteral("-i"));
    return args.indexOf(flag, input + 1) >= 0;
}

AppSettings settingsFor(VideoFormat f, Resolution r, Quality q)
{
    AppSettings s;
    s.format = f;
    s.resolution = r;
    s.quality = q;
    return s;
}
} // namespace

class TestFFmpeg : public QObject
{
    Q_OBJECT

private slots:
    void outputSize_data()
    {
        QTest::addColumn<QSize>("source");
        QTest::addColumn<int>("targetHeight");
        QTest::addColumn<QSize>("expected");
        QTest::newRow("original 1080p") << QSize(1920, 1080) << 0 << QSize(1920, 1080);
        QTest::newRow("1080p -> 720p") << QSize(1920, 1080) << 720 << QSize(1280, 720);
        QTest::newRow("same height") << QSize(1920, 1080) << 1080 << QSize(1920, 1080);
        QTest::newRow("never upscale") << QSize(1920, 1080) << 2160 << QSize(1920, 1080);
        QTest::newRow("ultrawide -> 1080p") << QSize(3440, 1440) << 1080 << QSize(2580, 1080);
        QTest::newRow("16:10 -> 720p") << QSize(2560, 1600) << 720 << QSize(1152, 720);
        QTest::newRow("1080p -> 480p rounds to even") << QSize(1920, 1080) << 480 << QSize(852, 480);
        QTest::newRow("1366x768 -> 480p") << QSize(1366, 768) << 480 << QSize(854, 480);
        QTest::newRow("odd source made even") << QSize(1365, 767) << 0 << QSize(1364, 766);
    }

    void outputSize()
    {
        QFETCH(QSize, source);
        QFETCH(int, targetHeight);
        QFETCH(QSize, expected);
        QCOMPARE(FFmpeg::outputSize(source, targetHeight), expected);
    }

    // H.264 / yuv420p 要求寬高為偶數
    void outputSizeIsAlwaysEvenAndNeverUpscaled()
    {
        const QList<QSize> sources = { { 1920, 1080 }, { 3440, 1440 }, { 2560, 1600 }, { 1366, 768 },
                                       { 1365, 767 }, { 3840, 2160 }, { 1280, 1024 }, { 1080, 1920 } };
        for (const QSize &src : sources) {
            for (int h : { 0, 2160, 1440, 1080, 720, 480 }) {
                const QSize out = FFmpeg::outputSize(src, h);
                QVERIFY2(out.width() % 2 == 0 && out.height() % 2 == 0, qPrintable(QStringLiteral("%1x%2 @%3").arg(src.width()).arg(src.height()).arg(h)));
                QVERIFY(out.height() <= src.height());
                QVERIFY(out.width() <= src.width());
            }
        }
    }

    void inputDescribesRawBgr0Frames()
    {
        const QStringList a = FFmpeg::buildArgs(settingsFor(VideoFormat::Mp4, Resolution::Original, Quality::High),
                                                QStringLiteral("libx264"), QSize(3440, 1440), 30, QStringLiteral("out.mp4"));
        QCOMPARE(inputValue(a, QStringLiteral("-f")), QStringLiteral("rawvideo"));
        QCOMPARE(inputValue(a, QStringLiteral("-pix_fmt")), QStringLiteral("bgr0"));
        QCOMPARE(inputValue(a, QStringLiteral("-video_size")), QStringLiteral("3440x1440"));
        QCOMPARE(inputValue(a, QStringLiteral("-framerate")), QStringLiteral("30"));
        QCOMPARE(a.at(a.indexOf(QStringLiteral("-i")) + 1), QStringLiteral("-")); // 從 stdin 讀
        QVERIFY(a.contains(QStringLiteral("-y")));                                 // 覆寫（檔名本身已保證不重複）
        QCOMPARE(a.last(), QStringLiteral("out.mp4"));
    }

    void scaleFilter_data()
    {
        QTest::addColumn<int>("resolution");
        QTest::addColumn<QString>("filter");
        QTest::newRow("original: color conversion only") << int(Resolution::Original) << QStringLiteral("scale=1920:1080:flags=fast_bilinear");
        QTest::newRow("720p: bilinear downscale") << int(Resolution::P720) << QStringLiteral("scale=1280:720:flags=bilinear");
        QTest::newRow("2160p on 1080p: no upscale") << int(Resolution::P2160) << QStringLiteral("scale=1920:1080:flags=fast_bilinear");
    }

    void scaleFilter()
    {
        QFETCH(int, resolution);
        QFETCH(QString, filter);
        const QStringList a = FFmpeg::buildArgs(settingsFor(VideoFormat::Mp4, Resolution(resolution), Quality::High),
                                                QStringLiteral("libx264"), QSize(1920, 1080), 30, QStringLiteral("o.mp4"));
        QCOMPARE(outputValue(a, QStringLiteral("-vf")), filter);
    }

    void encoderSpecificOptions_data()
    {
        QTest::addColumn<QString>("encoder");
        QTest::addColumn<QString>("codecArg");
        QTest::addColumn<QString>("pixFmt");
        QTest::addColumn<QString>("preset");   // 空字串 = 不應有 -preset
        QTest::addColumn<bool>("bitrateMode"); // true = -b:v；false = -q:v
        QTest::newRow("mpeg4") << QStringLiteral("mpeg4") << QStringLiteral("mpeg4") << QStringLiteral("yuv420p") << QString() << false;
        QTest::newRow("empty id falls back to mpeg4") << QString() << QStringLiteral("mpeg4") << QStringLiteral("yuv420p") << QString() << false;
        QTest::newRow("libx264") << QStringLiteral("libx264") << QStringLiteral("libx264") << QStringLiteral("yuv420p") << QStringLiteral("veryfast") << true;
        QTest::newRow("nvenc") << QStringLiteral("h264_nvenc") << QStringLiteral("h264_nvenc") << QStringLiteral("yuv420p") << QStringLiteral("p4") << true;
        QTest::newRow("qsv") << QStringLiteral("h264_qsv") << QStringLiteral("h264_qsv") << QStringLiteral("nv12") << QStringLiteral("faster") << true;
        QTest::newRow("amf") << QStringLiteral("h264_amf") << QStringLiteral("h264_amf") << QStringLiteral("nv12") << QString() << true;
        QTest::newRow("media foundation") << QStringLiteral("h264_mf") << QStringLiteral("h264_mf") << QStringLiteral("nv12") << QString() << true;
    }

    void encoderSpecificOptions()
    {
        QFETCH(QString, encoder);
        QFETCH(QString, codecArg);
        QFETCH(QString, pixFmt);
        QFETCH(QString, preset);
        QFETCH(bool, bitrateMode);
        const QStringList a = FFmpeg::buildArgs(settingsFor(VideoFormat::Mp4, Resolution::Original, Quality::High),
                                                encoder, QSize(1920, 1080), 30, QStringLiteral("o.mp4"));
        QCOMPARE(outputValue(a, QStringLiteral("-c:v")), codecArg);
        QCOMPARE(outputValue(a, QStringLiteral("-pix_fmt")), pixFmt);
        QCOMPARE(outputValue(a, QStringLiteral("-preset")), preset);
        QCOMPARE(hasOutputFlag(a, QStringLiteral("-b:v")), bitrateMode);
        QCOMPARE(hasOutputFlag(a, QStringLiteral("-q:v")), !bitrateMode);
        if (bitrateMode) // 每 2 秒一個關鍵格
            QCOMPARE(outputValue(a, QStringLiteral("-g")), QStringLiteral("60"));
        else
            QVERIFY(!hasOutputFlag(a, QStringLiteral("-g")));
    }

    void mpeg4QualityScale_data()
    {
        QTest::addColumn<int>("quality");
        QTest::addColumn<QString>("q");
        QTest::newRow("high") << int(Quality::High) << QStringLiteral("3");
        QTest::newRow("medium") << int(Quality::Medium) << QStringLiteral("5");
        QTest::newRow("low") << int(Quality::Low) << QStringLiteral("8");
    }

    void mpeg4QualityScale()
    {
        QFETCH(int, quality);
        QFETCH(QString, q);
        const QStringList a = FFmpeg::buildArgs(settingsFor(VideoFormat::Mkv, Resolution::Original, Quality(quality)),
                                                QStringLiteral("mpeg4"), QSize(1920, 1080), 30, QStringLiteral("o.mkv"));
        QCOMPARE(outputValue(a, QStringLiteral("-q:v")), q);
    }

    // 位元率 = 輸出寬 × 高 × fps × 每像素位元（高 0.12／中 0.07／低 0.04），下限 1 Mbps
    void bitrate_data()
    {
        QTest::addColumn<QSize>("source");
        QTest::addColumn<int>("resolution");
        QTest::addColumn<int>("fps");
        QTest::addColumn<int>("quality");
        QTest::addColumn<qint64>("expected");
        QTest::newRow("1080p30 high") << QSize(1920, 1080) << int(Resolution::Original) << 30 << int(Quality::High) << qint64(7464960);
        QTest::newRow("1080p30 medium") << QSize(1920, 1080) << int(Resolution::Original) << 30 << int(Quality::Medium) << qint64(4354560);
        QTest::newRow("1080p30 low") << QSize(1920, 1080) << int(Resolution::Original) << 30 << int(Quality::Low) << qint64(2488320);
        QTest::newRow("uses scaled size (720p)") << QSize(1920, 1080) << int(Resolution::P720) << 30 << int(Quality::High) << qint64(3317760);
        QTest::newRow("floor 1 Mbps") << QSize(640, 360) << int(Resolution::Original) << 10 << int(Quality::Low) << qint64(1000000);
    }

    void bitrate()
    {
        QFETCH(QSize, source);
        QFETCH(int, resolution);
        QFETCH(int, fps);
        QFETCH(int, quality);
        QFETCH(qint64, expected);
        const QStringList a = FFmpeg::buildArgs(settingsFor(VideoFormat::Mp4, Resolution(resolution), Quality(quality)),
                                                QStringLiteral("h264_nvenc"), source, fps, QStringLiteral("o.mp4"));
        const qint64 b = outputValue(a, QStringLiteral("-b:v")).toLongLong();
        QVERIFY2(qAbs(b - expected) <= 1, qPrintable(QString::number(b)));
        QCOMPARE(outputValue(a, QStringLiteral("-maxrate")).toLongLong(), b * 3 / 2);
        QCOMPARE(outputValue(a, QStringLiteral("-bufsize")).toLongLong(), b * 2);
    }

    void container_data()
    {
        QTest::addColumn<int>("format");
        QTest::addColumn<bool>("faststart");
        QTest::newRow("mp4 has faststart") << int(VideoFormat::Mp4) << true;
        QTest::newRow("mkv has no movflags") << int(VideoFormat::Mkv) << false;
    }

    void container()
    {
        QFETCH(int, format);
        QFETCH(bool, faststart);
        const QStringList a = FFmpeg::buildArgs(settingsFor(VideoFormat(format), Resolution::Original, Quality::High),
                                                QStringLiteral("h264_qsv"), QSize(1920, 1080), 30, QStringLiteral("C:/out/a b.mp4"));
        QCOMPARE(outputValue(a, QStringLiteral("-movflags")), faststart ? QStringLiteral("+faststart") : QString());
        QCOMPARE(a.last(), QStringLiteral("C:/out/a b.mp4")); // 檔名原樣傳入，跳脫由 PipeProcess 處理
    }

    void gifPaletteArgs()
    {
        const QStringList a = FFmpeg::gifPaletteArgs(QStringLiteral("in.part.mkv"), 10, QStringLiteral("p.png"));
        QCOMPARE(a.at(a.indexOf(QStringLiteral("-i")) + 1), QStringLiteral("in.part.mkv"));
        QCOMPARE(outputValue(a, QStringLiteral("-vf")), QStringLiteral("fps=10,palettegen=stats_mode=diff"));
        QCOMPARE(a.last(), QStringLiteral("p.png"));
    }

    void gifEncodeArgs()
    {
        const QStringList a = FFmpeg::gifEncodeArgs(QStringLiteral("in.part.mkv"), QStringLiteral("p.png"), 15, QStringLiteral("out.gif"));
        QCOMPARE(a.count(QStringLiteral("-i")), 2);
        const int first = a.indexOf(QStringLiteral("-i"));
        QCOMPARE(a.at(first + 1), QStringLiteral("in.part.mkv"));
        QCOMPARE(a.at(a.indexOf(QStringLiteral("-i"), first + 1) + 1), QStringLiteral("p.png"));
        const QString lavfi = a.at(a.indexOf(QStringLiteral("-lavfi")) + 1);
        QVERIFY(lavfi.startsWith(QStringLiteral("fps=15")));
        QVERIFY(lavfi.contains(QStringLiteral("paletteuse")));
        QCOMPARE(a.at(a.indexOf(QStringLiteral("-loop")) + 1), QStringLiteral("0")); // 無限循環
        QCOMPARE(a.last(), QStringLiteral("out.gif"));
    }

    // 偏好順序：GPU 硬體 → Windows 內建 → CPU。不可出現 libopenh264（自行編譯的 OpenH264 不在 Cisco 專利授權內）
    void knownEncodersOrder()
    {
        QStringList ids;
        QList<bool> hw;
        for (const EncoderInfo &e : FFmpeg::knownEncoders()) {
            ids << e.id;
            hw << e.hardware;
            QVERIFY(!e.displayName.isEmpty());
        }
        QCOMPARE(ids, (QStringList{ QStringLiteral("h264_nvenc"), QStringLiteral("h264_qsv"), QStringLiteral("h264_amf"),
                                    QStringLiteral("h264_mf"), QStringLiteral("libx264"), QStringLiteral("mpeg4") }));
        QCOMPARE(hw, (QList<bool>{ true, true, true, true, false, false }));
        QVERIFY(!ids.contains(QStringLiteral("libopenh264")));
    }

    void displayName()
    {
        QCOMPARE(FFmpeg::displayName(QStringLiteral("h264_qsv")), QStringLiteral("Intel Quick Sync (GPU)"));
        QCOMPARE(FFmpeg::displayName(QStringLiteral("mpeg4")), QStringLiteral("MPEG-4 Part 2 (CPU)"));
        QCOMPARE(FFmpeg::displayName(QStringLiteral("unknown_enc")), QStringLiteral("unknown_enc"));
    }

    void locatePrefersExplicitPath()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString exe = dir.filePath(QStringLiteral("ffmpeg.exe"));
        QFile f(exe);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
        f.close();
        f.setPermissions(f.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);
        QCOMPARE(FFmpeg::locate(exe), QDir::toNativeSeparators(exe));
    }

    void locateIgnoresMissingPreferredPath()
    {
        const QString missing = QDir::temp().filePath(QStringLiteral("qsr-no-such-dir/ffmpeg.exe"));
        QVERIFY(FFmpeg::locate(missing) != QDir::toNativeSeparators(missing));
    }

    void emptyPathIsHandled()
    {
        QVERIFY(FFmpeg::version(QString()).isEmpty());
        QVERIFY(FFmpeg::probeEncoders(QString()).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestFFmpeg)
#include "tst_ffmpeg.moc"
