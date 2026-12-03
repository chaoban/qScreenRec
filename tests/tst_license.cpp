// 單元測試：core/license（授權介面）
// 1.x 為完整版：所有功能都要開放。日後接 Store／綠界時，換掉 License::provider() 的實作並更新這裡的預期。
#include "core/license.h"

#include <QtTest>

class TestLicense : public QObject
{
    Q_OBJECT

private slots:
    void fullEditionHasEveryFeature_data()
    {
        QTest::addColumn<int>("feature");
        QTest::newRow("Recording") << int(Feature::Recording);
        QTest::newRow("Watermark") << int(Feature::Watermark);
        QTest::newRow("HighResolution") << int(Feature::HighResolution);
        QTest::newRow("LongRecording") << int(Feature::LongRecording);
    }

    void fullEditionHasEveryFeature()
    {
        QFETCH(int, feature);
        QVERIFY(License::hasFeature(Feature(feature)));
        QVERIFY(License::provider().hasFeature(Feature(feature)));
    }

    void editionName()
    {
        QCOMPARE(License::editionName(), QStringLiteral("Full edition")); // 未載入翻譯時為英文原文
    }

    void providerIsASingleton()
    {
        QCOMPARE(&License::provider(), &License::provider());
    }
};

QTEST_GUILESS_MAIN(TestLicense)
#include "tst_license.moc"
