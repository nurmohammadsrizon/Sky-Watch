// North-up radar. Every blip is a decoded drone position.
#pragma once
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QWidget>
#include <functional>
#include "odid.h"

struct Track { Drone d; QList<QPointF> trail; double dist = -1, bearing = 0; };

class Radar : public QWidget {
public:
    const QHash<QString, Track> *tracks = nullptr;
    QString selected;
    std::function<void(QString)> picked;
    double range = 1000, lat = 0, lon = 0, alertRange = 200;
    bool located = false, scanning = false, simulated = false;

    Radar() {
        setMinimumSize(460, 460);
        clock.start();
        connect(&timer, &QTimer::timeout, this, [this] { update(); });
        timer.start(33);
    }
protected:
    void mousePressEvent(QMouseEvent *e) override {
        for (auto it = hits.cbegin(); it != hits.cend(); ++it)
            if (QLineF(e->position(), it.value()).length() < 16 && picked) picked(it.key());
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor("#05060f"));
        const QColor cyan("#00f0ff"), pink("#ff2a92"), yellow("#fcee0a"), red("#ff3b30");
        const QPointF c = rect().center();
        const double R = qMin(width(), height()) / 2.0 - 34, t = clock.elapsed() / 1000.0;
        const double sweep = scanning ? std::fmod(t * 90, 360) : 0;    // bearing, clockwise from north
        auto fade = [](QColor col, int a) { col.setAlpha(qBound(0, a, 255)); return col; };
        auto polar = [&](double deg, double r) { return c + QPointF(std::sin(deg * M_PI / 180), -std::cos(deg * M_PI / 180)) * r; };

        p.setFont(QFont("Monospace", 8));
        for (int x = 6, i = 0; x < width(); x += 22, ++i) {          // data rain
            const double y = std::fmod(t * (40 + i * 37 % 70) + i * 131, height() + 160.0);
            for (int n = 0; n < 10; ++n) {
                p.setPen(fade(n ? cyan : pink, 70 - n * 7));
                p.drawText(QPointF(x, y - n * 13), QString((i * 7 + n * 3 + int(t * 6)) % 2 ? "1" : "0"));
            }
        }
        for (int i = 0; i < 3; ++i) {                                // counter-rotating arcs
            const double rr = R + 30 + i * 9;
            p.setPen(QPen(fade(i == 1 ? pink : cyan, 130), i == 1 ? 3 : 1));
            const int start = int(t * (i == 1 ? -35 : 20 + i * 8)) * 16;
            for (int n = 0; n < 3; ++n) p.drawArc(QRectF(c - QPointF(rr, rr), QSizeF(2 * rr, 2 * rr)), start + n * 120 * 16, (25 + i * 15) * 16);
        }
        p.setPen(QPen(yellow, 3));                                   // corner brackets
        for (int sx : {0, 1}) for (int sy : {0, 1}) {
            const QPointF k(sx ? width() - 6 : 6, sy ? height() - 6 : 6);
            p.drawLine(k, k + QPointF(sx ? -34 : 34, 0)); p.drawLine(k, k + QPointF(0, sy ? -34 : 34));
        }
        for (int a = 0; a < 360; a += 5) {
            p.setPen(fade(cyan, a % 30 ? 60 : 160));
            p.drawLine(polar(a, R), polar(a, R + (a % 30 ? 4 : 9)));
            if (a % 30 == 0) p.drawText(QRectF(polar(a, R + 22) - QPointF(18, 8), QSizeF(36, 16)), Qt::AlignCenter,
                a == 0 ? "N" : a == 90 ? "E" : a == 180 ? "S" : a == 270 ? "W" : QString::number(a));
        }
        for (int i = 1; i <= 4; ++i) {
            p.setPen(fade(cyan, i == 4 ? 170 : 55));
            p.drawEllipse(c, R * i / 4, R * i / 4);
            p.drawText(polar(45, R * i / 4) + QPointF(3, -3), QString("%1 m").arg(range * i / 4));
        }
        for (int a = 0; a < 180; a += 45) { p.setPen(fade(cyan, 35)); p.drawLine(polar(a, R), polar(a + 180, R)); }
        if (alertRange < range) { p.setPen(QPen(fade(red, 150), 1, Qt::DashLine)); p.drawEllipse(c, R * alertRange / range, R * alertRange / range); }
        for (int i = 0; i < 3 && scanning; ++i) {      // expanding pulse rings
            const double f = std::fmod(t / 3 + i / 3.0, 1.0);
            p.setPen(QPen(fade(pink, int(90 * (1 - f))), 2));
            p.drawEllipse(c, R * f, R * f);
        }
        if (scanning) {
            QConicalGradient g(c, 90 - sweep);
            g.setColorAt(0, fade(cyan, 110)); g.setColorAt(0.2, fade(cyan, 0)); g.setColorAt(1, fade(cyan, 0));
            p.setPen(Qt::NoPen); p.setBrush(g); p.drawEllipse(c, R, R); p.setBrush(Qt::NoBrush);
            for (int w : {12, 7, 2}) { p.setPen(QPen(fade(cyan, w == 2 ? 255 : 45), w)); p.drawLine(c, polar(sweep, R)); }
        }
        p.setPen(Qt::NoPen); p.setBrush(yellow); p.drawEllipse(c, 4, 4); p.setBrush(Qt::NoBrush);
        p.setPen(yellow); p.drawText(c + QPointF(8, 14), "LAPTOP");

        hits.clear();
        bool alert = false;
        for (auto it = tracks->cbegin(); it != tracks->cend(); ++it) {
            const Track &k = it.value();
            if (!located || k.dist < 0) continue;
            const bool close = k.dist <= alertRange, off = k.dist > range;
            alert |= close;
            const QColor col = close ? red : pink;
            const QPointF pt = polar(k.bearing, R * qMin(k.dist / range, 1.0));
            hits[it.key()] = pt;
            const double since = std::fmod(sweep - k.bearing + 360, 360);
            const int glow = 90 + int(165 * (1 - since / 360));
            QPointF prev; bool have = false;
            for (const QPointF &g : k.trail) {
                double m, b; odid::rangeBearing(lat, lon, g.x(), g.y(), m, b);
                const QPointF q = polar(b, R * qMin(m / range, 1.0));
                if (have) { p.setPen(QPen(fade(col, 90), 1, Qt::DotLine)); p.drawLine(prev, q); }
                prev = q; have = true;
            }
            const double wave = std::fmod(t * 0.9, 1.0);
            p.setPen(QPen(fade(col, int(200 * (1 - wave))), 2)); p.drawEllipse(pt, 8 + wave * 28, 8 + wave * 28);
            if (it.key() == selected) { p.setPen(QPen(fade(yellow, 150), 1, Qt::DashLine)); p.drawLine(c, pt); }
            p.setPen(Qt::NoPen); p.setBrush(fade(col, glow / 4)); p.drawEllipse(pt, 14, 14);
            p.save(); p.translate(pt); p.rotate(k.d.heading >= 0 ? k.d.heading : 0);
            p.setBrush(fade(col, glow));
            p.drawPolygon(QPolygonF{{0, -9}, {6, 7}, {0, 3}, {-6, 7}});
            p.restore(); p.setBrush(Qt::NoBrush);
            p.setPen(col);
            p.drawText(pt + QPointF(14, -4), k.d.serial.isEmpty() ? k.d.key : k.d.serial);
            p.drawText(pt + QPointF(14, 9), QString("%1 m%2").arg(k.dist, 0, 'f', 0).arg(off ? " (off scale)" : ""));
            if (it.key() == selected) {                // rotating target lock
                p.save(); p.translate(pt); p.rotate(t * 80); p.setPen(QPen(yellow, 2));
                for (int i = 0; i < 4; ++i) { p.rotate(90); p.drawArc(QRectF(-20, -20, 40, 40), 20 * 16, 50 * 16); }
                p.restore();
            }
            if (k.d.hasOperator()) {
                double m, b; odid::rangeBearing(lat, lon, k.d.opLat, k.d.opLon, m, b);
                if (m <= range) { const QPointF o = polar(b, R * m / range); p.setPen(yellow); p.drawRect(QRectF(o - QPointF(4, 4), QSizeF(8, 8))); p.drawText(o + QPointF(8, 4), "PILOT"); }
            }
        }
        p.setPen(fade(cyan, 14));                      // CRT scanlines
        for (int y = 0; y < height(); y += 3) p.drawLine(0, y, width(), y);
        p.setFont(QFont("Monospace", 11, QFont::Bold));
        if (alert) {
            const int jitter = int(t * 14) % 7 == 0 ? 3 : 0;   // short glitch
            p.setPen(cyan); p.drawText(QPointF(14 + jitter, 24), "⚠ PROXIMITY ALERT");
            p.setPen(red); p.drawText(QPointF(12, 24), "⚠ PROXIMITY ALERT");
            p.setPen(QPen(fade(red, int(90 + 90 * std::sin(t * 7))), 4)); p.drawRect(rect().adjusted(2, 2, -2, -2));
        }
        p.setPen(yellow);
        if (simulated) p.drawText(rect().adjusted(0, 0, 0, -8), Qt::AlignBottom | Qt::AlignHCenter, "SIMULATION: NOT REAL DRONES");
        else if (!located) p.drawText(rect().adjusted(0, 0, 0, -8), Qt::AlignBottom | Qt::AlignHCenter, "Enter the laptop position to plot drones");
    }
private:
    QTimer timer;
    QElapsedTimer clock;
    QHash<QString, QPointF> hits;
};
