#include "ui/screenframe.h"

#include "ui/theme.h"

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>

ScreenFrame::ScreenFrame(QScreen *screen, const QString &caption) : m_caption(caption)
{
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool | Qt::WindowTransparentForInput
                   | Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_DeleteOnClose);
    if (screen) {
        setScreen(screen);
        setGeometry(screen->geometry());
    }
}

void ScreenFrame::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor accent{QLatin1String(Theme::kAccent)};

    // 外框
    constexpr int kBorder = 6;
    QPen pen(accent, kBorder);
    pen.setJoinStyle(Qt::MiterJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawRect(rect().adjusted(kBorder / 2, kBorder / 2, -kBorder / 2 - 1, -kBorder / 2 - 1));

    // 上方中央的螢幕名稱
    if (m_caption.isEmpty())
        return;
    QFont f = font();
    f.setPointSize(14);
    f.setBold(true);
    p.setFont(f);
    const QFontMetrics fm(f);
    const int w = fm.horizontalAdvance(m_caption) + 40;
    const int h = fm.height() + 16;
    const QRect pill((width() - w) / 2, kBorder + 18, w, h);
    QPainterPath path;
    path.addRoundedRect(pill, h / 2.0, h / 2.0);
    p.fillPath(path, QColor(20, 20, 22, 220));
    p.setPen(QPen(accent, 2));
    p.drawPath(path);
    p.setPen(Qt::white);
    p.drawText(pill, Qt::AlignCenter, m_caption);
}
