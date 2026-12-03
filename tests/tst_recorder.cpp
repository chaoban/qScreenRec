// 單元測試：core/recorder 的狀態機與開始前檢查（不需要 ffmpeg，也不會真的錄影）
// 真正錄影的流程在 tst_recorder_integration（scripts\test.ps1 -Integration）。
#include "core/recorder.h"

#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TestRecorder : public QObject
{
    Q_OBJECT

private slots:
    void initialState()
    {
        Recorder rec;
        QCOMPARE(rec.state(), Recorder::State::Idle);
        QCOMPARE(rec.elapsedMs(), qint64(0));
        QVERIFY(rec.backendName().isEmpty());
        QVERIFY(!rec.usedFallbackFolder());
    }

    void startFailsWithoutFfmpeg_data()
    {
        QTest::addColumn<QString>("ffmpeg");
        QTest::newRow("empty path") << QString();
        QTest::newRow("missing file") << QStringLiteral("C:/qsr-no-such-dir/ffmpeg.exe");
        QTest::newRow("directory instead of file") << QDir::tempPath();
    }

    void startFailsWithoutFfmpeg()
    {
        QFETCH(QString, ffmpeg);
        QTemporaryDir dir;
        AppSettings s;
        s.outputDir = dir.path();
        Recorder rec;
        QSignalSpy states(&rec, &Recorder::stateChanged);
        QSignalSpy finished(&rec, &Recorder::finished);
        QString error;
        QVERIFY(!rec.start(s, ffmpeg, QStringLiteral("mpeg4"), &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(rec.state(), Recorder::State::Idle);
        QCOMPARE(states.count(), 0);
        QCOMPARE(finished.count(), 0);
        QVERIFY(QDir(dir.path()).entryList(QDir::Files).isEmpty()); // 沒有留下任何檔案
    }

    void stopWhileIdleIsNoop()
    {
        Recorder rec;
        QSignalSpy states(&rec, &Recorder::stateChanged);
        rec.stop();
        rec.stop();
        QCOMPARE(rec.state(), Recorder::State::Idle);
        QCOMPARE(states.count(), 0);
    }
};

QTEST_MAIN(TestRecorder)
#include "tst_recorder.moc"
