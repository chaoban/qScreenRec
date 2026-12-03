// 單元測試：core/autostart（開機自動啟動）
// 只做唯讀檢查：不呼叫 setEnabled()，以免改到使用者真正的 HKCU\...\Run 設定。
// 開關自動啟動的實際行為請見 docs/REGRESSION_CHECKLIST.md 的 GEN-03。
#include "core/autostart.h"

#include <QSettings>
#include <QtTest>

class TestAutoStart : public QObject
{
    Q_OBJECT

private slots:
    void testRunIsNotPackaged()
    {
        // 測試執行檔不是 MSIX 封裝：一般版走 Run 機碼，Store 版才交給 manifest 的 StartupTask
        QVERIFY(!AutoStart::isPackaged());
    }

    void isEnabledReflectsRunKey()
    {
        QSettings run(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                      QSettings::NativeFormat);
        QCOMPARE(AutoStart::isEnabled(), run.contains(QStringLiteral("qScreenRec")));
    }
};

QTEST_GUILESS_MAIN(TestAutoStart)
#include "tst_autostart.moc"
