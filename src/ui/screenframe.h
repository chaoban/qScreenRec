#pragma once

#include <QWidget>

class QScreen;

// 倒數時在要錄影的螢幕四周畫一圈橘色外框，並在上方顯示螢幕名稱。
// 不接收滑鼠鍵盤輸入、不搶焦點；開始錄影前會先關閉，不會被錄進影片。
class ScreenFrame : public QWidget
{
    Q_OBJECT
public:
    ScreenFrame(QScreen *screen, const QString &caption);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_caption;
};
