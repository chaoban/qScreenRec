// 單元測試：core/hotkey（Win32 RegisterHotKey 全域快捷鍵）
// 涵蓋：Qt 按鍵 → Win32 虛擬鍵轉換、註冊／釋放、同一組合不能重複註冊（＝被其他程式佔用的偵測方式）、
//       只有自己的 WM_HOTKEY 會觸發 activated()。
// 註冊測試使用 Ctrl+Alt+Shift+F20～F23 這類幾乎不會有人用的組合；若剛好被佔用會略過（SKIP）而不是失敗。
#include "core/hotkey.h"

#include <QSignalSpy>
#include <QtTest>
#include <windows.h>

class TestHotkey : public QObject
{
    Q_OBJECT

private slots:
    void toNative_data()
    {
        QTest::addColumn<QKeySequence>("seq");
        QTest::addColumn<bool>("ok");
        QTest::addColumn<uint>("mods");
        QTest::addColumn<uint>("vk");
        const uint nr = MOD_NOREPEAT; // 一律加上：按住不放時不會連續觸發
        QTest::newRow("Ctrl+Alt+R (default)") << QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_R) << true << uint(MOD_CONTROL | MOD_ALT | nr) << uint('R');
        QTest::newRow("Ctrl+Shift+F9") << QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F9) << true << uint(MOD_CONTROL | MOD_SHIFT | nr) << uint(VK_F9);
        QTest::newRow("Win+Alt+5") << QKeySequence(Qt::META | Qt::ALT | Qt::Key_5) << true << uint(MOD_WIN | MOD_ALT | nr) << uint('5');
        QTest::newRow("F24 alone") << QKeySequence(Qt::Key_F24) << true << nr << uint(VK_F24);
        QTest::newRow("Ctrl+Space") << QKeySequence(Qt::CTRL | Qt::Key_Space) << true << uint(MOD_CONTROL | nr) << uint(VK_SPACE);
        QTest::newRow("Ctrl+PageUp") << QKeySequence(Qt::CTRL | Qt::Key_PageUp) << true << uint(MOD_CONTROL | nr) << uint(VK_PRIOR);
        QTest::newRow("Ctrl+Print") << QKeySequence(Qt::CTRL | Qt::Key_Print) << true << uint(MOD_CONTROL | nr) << uint(VK_SNAPSHOT);
        QTest::newRow("Ctrl+Alt+Left") << QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Left) << true << uint(MOD_CONTROL | MOD_ALT | nr) << uint(VK_LEFT);
        QTest::newRow("Ctrl+Alt+Minus") << QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Minus) << true << uint(MOD_CONTROL | MOD_ALT | nr) << uint(VK_OEM_MINUS);
        QTest::newRow("Ctrl+Alt+[") << QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_BracketLeft) << true << uint(MOD_CONTROL | MOD_ALT | nr) << uint(VK_OEM_4);
        QTest::newRow("Ctrl+Alt+;") << QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Semicolon) << true << uint(MOD_CONTROL | MOD_ALT | nr) << uint(VK_OEM_1);
        QTest::newRow("empty") << QKeySequence() << false << 0u << 0u;
        QTest::newRow("Ctrl+Escape unsupported") << QKeySequence(Qt::CTRL | Qt::Key_Escape) << false << 0u << 0u;
        QTest::newRow("Ctrl+Alt+Return unsupported") << QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Return) << false << 0u << 0u;
    }

    void toNative()
    {
        QFETCH(QKeySequence, seq);
        QFETCH(bool, ok);
        QFETCH(uint, mods);
        QFETCH(uint, vk);
        unsigned int m = 0, v = 0;
        QCOMPARE(GlobalHotkey::toNative(seq, m, v), ok);
        if (ok) {
            QCOMPARE(m, mods);
            QCOMPARE(v, vk);
        }
    }

    void invalidShortcutIsNotRegistered()
    {
        GlobalHotkey hk;
        QVERIFY(!hk.setShortcut(QKeySequence()));
        QVERIFY(!hk.isRegistered());
        QVERIFY(!hk.setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Escape)));
        QVERIFY(!hk.isRegistered());
    }

    void registerConflictAndRelease()
    {
        const QKeySequence seq(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_F23);
        GlobalHotkey hk;
        if (!hk.setShortcut(seq))
            QSKIP("Ctrl+Alt+Shift+F23 is already taken by another program");
        QVERIFY(hk.isRegistered());

        // 同一組合不能被註冊兩次：App 就是靠這個回傳 false 來提示「快捷鍵已被其他程式佔用」
        GlobalHotkey other;
        QVERIFY(!other.setShortcut(seq));
        QVERIFY(!other.isRegistered());

        hk.unregister();
        QVERIFY(!hk.isRegistered());
        QVERIFY(other.setShortcut(seq)); // 釋放後別人就能註冊
        other.unregister();
    }

    void changingShortcutReleasesTheOldOne()
    {
        const QKeySequence a(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_F22);
        const QKeySequence b(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_F21);
        GlobalHotkey hk;
        if (!hk.setShortcut(a) || !hk.setShortcut(b))
            QSKIP("test hotkeys are already taken by another program");
        GlobalHotkey other;
        QVERIFY(other.setShortcut(a)); // 改成 b 之後，a 已經釋放
        GlobalHotkey third;
        QVERIFY(!third.setShortcut(b)); // b 仍由 hk 持有
    }

    void destructorReleasesHotkey()
    {
        const QKeySequence seq(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_F20);
        {
            GlobalHotkey hk;
            if (!hk.setShortcut(seq))
                QSKIP("Ctrl+Alt+Shift+F20 is already taken by another program");
        }
        GlobalHotkey again;
        QVERIFY(again.setShortcut(seq));
    }

    // 只有自己 id 的 WM_HOTKEY 會觸發；其他訊息、其他事件類型一律不處理
    void onlyOwnWmHotkeyEmitsActivated()
    {
        GlobalHotkey hk;
        QSignalSpy spy(&hk, &GlobalHotkey::activated);
        const QByteArray generic("windows_generic_MSG");
        MSG msg{};
        msg.message = WM_HOTKEY;
        int handled = 0;
        for (int id = 0xB000; id < 0xB100; ++id) {
            msg.wParam = WPARAM(id);
            if (hk.nativeEventFilter(generic, &msg, nullptr))
                ++handled;
        }
        QCOMPARE(handled, 1);
        QCOMPARE(spy.count(), 1);

        msg.message = WM_KEYDOWN;
        for (int id = 0xB000; id < 0xB100; ++id) {
            msg.wParam = WPARAM(id);
            QVERIFY(!hk.nativeEventFilter(generic, &msg, nullptr));
        }
        msg.message = WM_HOTKEY;
        for (int id = 0xB000; id < 0xB100; ++id) {
            msg.wParam = WPARAM(id);
            QVERIFY(!hk.nativeEventFilter(QByteArrayLiteral("windows_dispatcher_MSG"), &msg, nullptr));
        }
        QCOMPARE(spy.count(), 1);
    }
};

QTEST_GUILESS_MAIN(TestHotkey)
#include "tst_hotkey.moc"
