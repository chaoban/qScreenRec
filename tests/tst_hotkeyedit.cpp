// 單元測試：ui/hotkeyedit（設定視窗中錄製快捷鍵的輸入框）
// 規則：必須含 Ctrl / Alt / Shift / Win 其中之一；F2～F24 可單獨使用；F1 保留給說明；只按修飾鍵不算。
#include "ui/hotkeyedit.h"

#include <QSignalSpy>
#include <QtTest>

namespace {
QString portable(const QKeySequence &k)
{
    return k.toString(QKeySequence::PortableText);
}
} // namespace

class TestHotkeyEdit : public QObject
{
    Q_OBJECT

private slots:
    void acceptsValidCombination_data()
    {
        QTest::addColumn<int>("keyValue");
        QTest::addColumn<int>("modsValue");
        QTest::newRow("Ctrl+Alt+R") << int(Qt::Key_R) << int(Qt::ControlModifier | Qt::AltModifier);
        QTest::newRow("Ctrl+Shift+F9") << int(Qt::Key_F9) << int(Qt::ControlModifier | Qt::ShiftModifier);
        QTest::newRow("Win+Alt+5") << int(Qt::Key_5) << int(Qt::MetaModifier | Qt::AltModifier);
        QTest::newRow("F5 alone") << int(Qt::Key_F5) << int(Qt::NoModifier);
        QTest::newRow("F24 alone") << int(Qt::Key_F24) << int(Qt::NoModifier);
        QTest::newRow("Ctrl+F1") << int(Qt::Key_F1) << int(Qt::ControlModifier);
    }

    void acceptsValidCombination()
    {
        QFETCH(int, keyValue);
        QFETCH(int, modsValue);
        const auto key = Qt::Key(keyValue);
        const auto mods = Qt::KeyboardModifiers(modsValue);
        HotkeyEdit e;
        e.show();
        QSignalSpy spy(&e, &HotkeyEdit::keySequenceChanged);
        QTest::keyClick(&e, key, mods);
        const QKeySequence expected(QKeyCombination(mods, key));
        QCOMPARE(portable(e.keySequence()), portable(expected));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(e.text(), expected.toString(QKeySequence::NativeText));
    }

    void ignoresInvalidKeys_data()
    {
        QTest::addColumn<int>("keyValue");
        QTest::addColumn<int>("modsValue");
        QTest::newRow("plain letter") << int(Qt::Key_R) << int(Qt::NoModifier);
        QTest::newRow("plain digit") << int(Qt::Key_7) << int(Qt::NoModifier);
        QTest::newRow("Ctrl only") << int(Qt::Key_Control) << int(Qt::ControlModifier);
        QTest::newRow("Shift only") << int(Qt::Key_Shift) << int(Qt::ShiftModifier);
        QTest::newRow("Alt only") << int(Qt::Key_Alt) << int(Qt::AltModifier);
        QTest::newRow("F1 reserved for help") << int(Qt::Key_F1) << int(Qt::NoModifier);
        QTest::newRow("Escape") << int(Qt::Key_Escape) << int(Qt::NoModifier);
    }

    void ignoresInvalidKeys()
    {
        QFETCH(int, keyValue);
        QFETCH(int, modsValue);
        const auto key = Qt::Key(keyValue);
        const auto mods = Qt::KeyboardModifiers(modsValue);
        HotkeyEdit e;
        e.show();
        const QKeySequence before(Qt::CTRL | Qt::ALT | Qt::Key_R);
        e.setKeySequence(before);
        QSignalSpy spy(&e, &HotkeyEdit::keySequenceChanged);
        QTest::keyClick(&e, key, mods);
        QCOMPARE(portable(e.keySequence()), portable(before));
        QCOMPARE(spy.count(), 0);
    }

    void setKeySequenceShowsNativeTextWithoutSignal()
    {
        HotkeyEdit e;
        QSignalSpy spy(&e, &HotkeyEdit::keySequenceChanged);
        const QKeySequence seq(Qt::CTRL | Qt::SHIFT | Qt::Key_F9);
        e.setKeySequence(seq);
        QCOMPARE(e.text(), seq.toString(QKeySequence::NativeText));
        QCOMPARE(portable(e.keySequence()), portable(seq));
        QCOMPARE(spy.count(), 0); // 只有使用者按鍵才發出訊號
        QVERIFY(e.isReadOnly());  // 不能直接打字
    }
};

QTEST_MAIN(TestHotkeyEdit)
#include "tst_hotkeyedit.moc"
