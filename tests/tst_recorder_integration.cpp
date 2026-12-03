// 整合測試：真的錄下主螢幕 → 合成游標／浮水印 → 交給 ffmpeg.exe 編碼 → 檢查輸出檔
// 涵蓋 capture + recorder + ffmpeg + watermark 整條管線，以及 GIF 兩階段轉檔、檔名不覆寫、編碼失敗的錯誤回報。
//
// 需求：已登入的 Windows 桌面（不能鎖定畫面）與 ffmpeg.exe。
// ffmpeg 尋找順序：環境變數 QSR_FFMPEG → third_party\ffmpeg\ffmpeg.exe → 程式旁／PATH。找不到時整組略過（SKIP）。
// 執行：scripts\test.ps1 -Integration（每段錄 2 秒，全部約 1 分鐘）
#include "capture/capturer.h"
#include "core/ffmpeg.h"
#include "core/recorder.h"
#include "core/settings.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#ifndef QSR_TEST_FFMPEG
#define QSR_TEST_FFMPEG ""
#endif

namespace {
struct VideoInfo
{
    QString codec;
    QSize size;
};

// 用 ffmpeg -i 讀出第一個視訊串流的編碼與尺寸
VideoInfo probeVideo(const QString &ffmpeg, const QString &file)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(ffmpeg, { QStringLiteral("-hide_banner"), QStringLiteral("-i"), file });
    p.waitForFinished(30000);
    const QString out = QString::fromLocal8Bit(p.readAll());
    static const QRegularExpression re(QStringLiteral("Video: (\\w+).*?\\b(\\d{2,5})x(\\d{2,5})\\b"));
    const QRegularExpressionMatch m = re.match(out);
    if (!m.hasMatch())
        return {};
    return { m.captured(1), QSize(m.captured(2).toInt(), m.captured(3).toInt()) };
}

QString expectedCodec(const QString &encoderId, VideoFormat format)
{
    if (format == VideoFormat::Gif)
        return QStringLiteral("gif");
    if (encoderId.isEmpty() || encoderId == QLatin1String("mpeg4"))
        return QStringLiteral("mpeg4");
    return QStringLiteral("h264");
}
} // namespace

class TestRecorderIntegration : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        m_ffmpeg = qEnvironmentVariable("QSR_FFMPEG");
        const QString bundled = QString::fromUtf8(QSR_TEST_FFMPEG);
        if (m_ffmpeg.isEmpty() && !bundled.isEmpty() && QFileInfo::exists(bundled))
            m_ffmpeg = bundled;
        if (m_ffmpeg.isEmpty())
            m_ffmpeg = FFmpeg::locate(QString());
        if (m_ffmpeg.isEmpty())
            QSKIP("ffmpeg.exe not found: set QSR_FFMPEG or put it in third_party/ffmpeg");
        m_ffmpeg = QDir::toNativeSeparators(m_ffmpeg);

        m_version = FFmpeg::version(m_ffmpeg);
        qInfo().noquote() << "ffmpeg:" << m_ffmpeg << m_version;
        m_encoders = FFmpeg::probeEncoders(m_ffmpeg);
        QStringList ids;
        for (const EncoderInfo &e : m_encoders)
            ids << e.id;
        qInfo().noquote() << "encoders:" << ids.join(QStringLiteral(", "));

        const QList<MonitorInfo> monitors = Capturer::monitors();
        QVERIFY2(!monitors.isEmpty(), "no monitor attached");
        m_primary = monitors.first();
        qInfo().noquote() << "primary monitor:" << m_primary.rect.width() << "x" << m_primary.rect.height();
    }

    void ffmpegIsUsable()
    {
        QVERIFY2(!m_version.isEmpty(), "ffmpeg -version could not be parsed");
        QVERIFY2(!m_encoders.isEmpty(), "no usable encoder was detected");
        // 偵測結果必須依照建議順序排列（App 的「自動」會選第一個）
        const QList<EncoderInfo> known = FFmpeg::knownEncoders();
        int last = -1;
        for (const EncoderInfo &e : m_encoders) {
            int pos = -1;
            for (int i = 0; i < known.size(); ++i) {
                if (known.at(i).id == e.id)
                    pos = i;
            }
            QVERIFY2(pos > last, qPrintable(e.id));
            last = pos;
        }
    }

    void record_data()
    {
        QTest::addColumn<int>("format");
        QTest::addColumn<int>("resolution");
        QTest::addColumn<int>("fps");
        QTest::addColumn<QString>("encoder"); // "auto" = 偵測到的第一個（與 App 的「自動」相同）
        QTest::addColumn<bool>("cursor");
        QTest::addColumn<bool>("extras");     // 浮水印 + 點擊光圈
        QTest::newRow("mp4 original auto") << int(VideoFormat::Mp4) << int(Resolution::Original) << 30 << QStringLiteral("auto") << true << false;
        QTest::newRow("mkv 720p mpeg4") << int(VideoFormat::Mkv) << int(Resolution::P720) << 15 << QStringLiteral("mpeg4") << true << false;
        QTest::newRow("mp4 1080p watermark+clicks") << int(VideoFormat::Mp4) << int(Resolution::P1080) << 30 << QStringLiteral("auto") << true << true;
        QTest::newRow("mp4 720p 60fps no cursor") << int(VideoFormat::Mp4) << int(Resolution::P720) << 60 << QStringLiteral("auto") << false << false;
        QTest::newRow("gif 480p") << int(VideoFormat::Gif) << int(Resolution::P480) << 10 << QStringLiteral("auto") << true << true;
    }

    void record()
    {
        QFETCH(int, format);
        QFETCH(int, resolution);
        QFETCH(int, fps);
        QFETCH(QString, encoder);
        QFETCH(bool, cursor);
        QFETCH(bool, extras);

        QString enc = encoder;
        if (enc == QLatin1String("auto")) {
            enc = m_encoders.first().id;
        } else if (!hasEncoder(enc)) {
            QSKIP("encoder not available in this ffmpeg build");
        }

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        AppSettings s;
        s.monitorIndex = 0; // 主螢幕
        s.format = VideoFormat(format);
        s.resolution = Resolution(resolution);
        s.fps = fps;
        s.encoder = enc;
        s.drawCursor = cursor;
        s.highlightClicks = extras;
        s.watermarkEnabled = extras;
        s.watermarkText = QStringLiteral("qScreenRec 測試");
        s.outputDir = dir.path();

        Recorder rec;
        QSignalSpy states(&rec, &Recorder::stateChanged);
        QSignalSpy finished(&rec, &Recorder::finished);
        QString error;
        QVERIFY2(rec.start(s, m_ffmpeg, enc, &error), qPrintable(error));
        QCOMPARE(rec.state(), Recorder::State::Recording);
        QVERIFY(!rec.usedFallbackFolder());
        QVERIFY(!rec.start(s, m_ffmpeg, enc, &error)); // 錄影中不能再開始

        QTest::qWait(2000);
        if (!finished.isEmpty())
            QFAIL(qPrintable(QStringLiteral("recording stopped early: ") + finished.first().at(3).toString()));
        QVERIFY2(rec.elapsedMs() >= 1000, qPrintable(QString::number(rec.elapsedMs())));
        QVERIFY(rec.backendName() == QLatin1String("DXGI") || rec.backendName() == QLatin1String("GDI"));
        qInfo().noquote() << "backend:" << rec.backendName() << "encoder:" << enc;

        rec.stop();
        QCOMPARE(rec.state(), Recorder::State::Finishing);
        QVERIFY2(finished.wait(180000), "recording did not finish within 3 minutes");

        const QList<QVariant> args = finished.takeFirst();
        const QString file = args.at(0).toString();
        QVERIFY2(args.at(1).toBool(), qPrintable(args.at(3).toString()));
        QCOMPARE(args.at(2).value<Recorder::StopReason>(), Recorder::StopReason::User);
        QCOMPARE(rec.state(), Recorder::State::Idle);
        QCOMPARE(file, rec.currentFile());

        // 狀態順序：Recording → Finishing → Idle
        QCOMPARE(states.count(), 3);
        QCOMPARE(states.at(0).at(0).value<Recorder::State>(), Recorder::State::Recording);
        QCOMPARE(states.at(1).at(0).value<Recorder::State>(), Recorder::State::Finishing);
        QCOMPARE(states.at(2).at(0).value<Recorder::State>(), Recorder::State::Idle);

        // 檔案：存在、有內容、副檔名正確、在指定資料夾、沒有留下 .part.mkv / .palette.png 暫存檔
        const QFileInfo fi(file);
        QVERIFY(fi.exists());
        QVERIFY(fi.size() > 0);
        QCOMPARE(fi.suffix(), s.fileExtension());
        QCOMPARE(QDir::cleanPath(fi.absolutePath()), QDir::cleanPath(dir.path()));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList{ fi.fileName() });

        // 內容：編碼與解析度
        const VideoInfo vi = probeVideo(m_ffmpeg, file);
        QVERIFY2(!vi.codec.isEmpty(), "ffmpeg could not read the recorded file");
        QCOMPARE(vi.codec, expectedCodec(enc, s.format));
        QCOMPARE(vi.size, FFmpeg::outputSize(m_primary.rect.size(), s.targetHeight()));
    }

    // 檔名重複時加 _2、_3…，絕不覆寫使用者原有的錄影
    void neverOverwritesExistingRecording()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QDateTime now = QDateTime::currentDateTime();
        QStringList existing;
        for (int i = 0; i < 3; ++i) { // 預先放好這一秒與接下來兩秒會用到的檔名
            const QString name = QStringLiteral("qScreenRec_%1.mkv").arg(now.addSecs(i).toString(QStringLiteral("yyyyMMdd_HHmmss")));
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("old");
            existing << name;
        }

        AppSettings s;
        s.monitorIndex = 0;
        s.format = VideoFormat::Mkv;
        s.resolution = Resolution::P480;
        s.outputDir = dir.path();
        Recorder rec;
        QSignalSpy finished(&rec, &Recorder::finished);
        QString error;
        QVERIFY2(rec.start(s, m_ffmpeg, m_encoders.first().id, &error), qPrintable(error));
        const QString name = QFileInfo(rec.currentFile()).fileName();
        QVERIFY2(!existing.contains(name), qPrintable(name));
        QVERIFY2(name.contains(QStringLiteral("_2.")), qPrintable(name));
        QTest::qWait(1000);
        rec.stop();
        QVERIFY(finished.wait(60000));
        QVERIFY2(finished.first().at(1).toBool(), qPrintable(finished.first().at(3).toString()));
        for (const QString &n : existing) {
            QFile f(dir.filePath(n));
            QVERIFY(f.open(QIODevice::ReadOnly));
            QCOMPARE(f.readAll(), QByteArray("old"));
        }
    }

    // ffmpeg 一啟動就失敗（例如編碼器不存在）時，要回報錯誤並回到 Idle，不能卡住
    void reportsEncoderFailure()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        AppSettings s;
        s.monitorIndex = 0;
        s.format = VideoFormat::Mp4;
        s.resolution = Resolution::P480;
        s.outputDir = dir.path();
        Recorder rec;
        QSignalSpy finished(&rec, &Recorder::finished);
        QString error;
        QVERIFY2(rec.start(s, m_ffmpeg, QStringLiteral("qsr_no_such_encoder"), &error), qPrintable(error));
        QVERIFY2(finished.wait(60000), "failure was not reported within 60 seconds");
        const QList<QVariant> args = finished.takeFirst();
        QVERIFY(!args.at(1).toBool());
        QVERIFY(!args.at(3).toString().isEmpty());
        qInfo().noquote() << "reported error:" << args.at(3).toString().left(200);
        QCOMPARE(rec.state(), Recorder::State::Idle);
    }

private:
    bool hasEncoder(const QString &id) const
    {
        for (const EncoderInfo &e : m_encoders) {
            if (e.id == id)
                return true;
        }
        return false;
    }

    QString m_ffmpeg;
    QString m_version;
    QList<EncoderInfo> m_encoders;
    MonitorInfo m_primary;
};

QTEST_MAIN(TestRecorderIntegration)
#include "tst_recorder_integration.moc"
