// Decorative effects only: nothing here represents sensor data.
#pragma once
#include <QElapsedTimer>
#include <QPainter>
#include <QRandomGenerator>
#include <QTimer>
#include <QWidget>
#include <cmath>

class Animated : public QWidget {
public:
    explicit Animated(QWidget *parent = nullptr) : QWidget(parent) {
        clock.start();
        connect(&timer, &QTimer::timeout, this, [this] { update(); });
        timer.start(33);
    }
protected:
    QElapsedTimer clock;
    QTimer timer;
};

class NeonHeader : public Animated {
public:
    NeonHeader() { setFixedHeight(64); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const double t = clock.elapsed() / 1000.0;
        const bool glitch = std::fmod(t, 3.5) < 0.22;
        QFont f("Monospace", 26, QFont::Black); f.setLetterSpacing(QFont::AbsoluteSpacing, 8);
        p.setFont(f);
        const int j = glitch ? QRandomGenerator::global()->bounded(-6, 7) : 2;
        p.setPen(QColor(255, 42, 146, 190)); p.drawText(8 - j, 40, "SKYWATCH");
        p.setPen(QColor(0, 240, 255, 190)); p.drawText(8 + j, 40, "SKYWATCH");
        p.setPen(Qt::white); p.drawText(8, 40, "SKYWATCH");
        if (glitch)
            for (int i = 0; i < 4; ++i)
                p.fillRect(QRandomGenerator::global()->bounded(300), QRandomGenerator::global()->bounded(8, 46),
                           QRandomGenerator::global()->bounded(20, 90), 2, QColor(i % 2 ? "#fcee0a" : "#00f0ff"));
        for (int i = 0, x = 330; x < width() - 4; ++i, x += 7) {      // equalizer strip
            const double h = 6 + 30 * std::pow(std::sin(t * 2.3 + i * 0.37) * std::sin(t * 1.1 + i * 0.11), 2);
            p.fillRect(QRectF(x, 46 - h, 4, h), QColor::fromHsv(185 + int(140.0 * x / width()), 230, 255, 120));
        }
        QLinearGradient g(0, 0, width(), 0);
        const double s = std::fmod(t / 3, 1.0);
        g.setColorAt(0, QColor("#141a33")); g.setColorAt(s, QColor("#fcee0a")); g.setColorAt(1, QColor("#141a33"));
        p.fillRect(0, height() - 6, width(), 2, g);
    }
};

// Start-up sequence drawn over the window, then removes itself.
class Boot : public Animated {
public:
    explicit Boot(QWidget *parent) : Animated(parent) { setGeometry(parent->rect()); raise(); }
protected:
    void mousePressEvent(QMouseEvent *) override { close(); deleteLater(); }
    void paintEvent(QPaintEvent *) override {
        setGeometry(parentWidget()->rect());
        const double t = clock.elapsed() / 2200.0;
        if (t >= 1) { hide(); timer.stop(); deleteLater(); return; }
        QPainter p(this);
        p.fillRect(rect(), QColor(5, 6, 15, t < 0.8 ? 255 : int(255 * (1 - t) / 0.2)));
        p.setPen(QColor("#00f0ff")); p.setFont(QFont("Monospace", 14, QFont::Bold));
        static const char *lines[] = {"SKYWATCH 0.4", "loading radar display", "loading Remote ID decoder", "ready: start detection when you are"};
        for (int i = 0; i < 4 && t > i * 0.18; ++i)
            p.drawText(width() / 2 - 200, height() / 2 - 70 + i * 30, QString("> ") + lines[i]);
        p.fillRect(QRectF(width() / 2.0 - 200, height() / 2.0 + 60, 400 * qMin(t / 0.75, 1.0), 6), QColor("#ff2a92"));
        p.fillRect(0, int(std::fmod(t * 3, 1.0) * height()), width(), 3, QColor(0, 240, 255, 90));
    }
};
