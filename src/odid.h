// Open Drone ID (ASTM F3411) decoder. Passive receive only.
#pragma once
#include <QByteArray>
#include <QString>
#include <QtEndian>
#include <cmath>

struct Drone {
    QString key, source, serial, operatorId, selfId, status = "Unknown";
    double lat = 0, lon = 0, opLat = 0, opLon = 0;
    double height = -1000, altitude = -1000, speed = -1, heading = -1;
    int rssi = 0;                       // dBm, 0 = not reported
    qint64 seen = 0, posTime = 0;       // ms since epoch
    bool hasPos() const { return posTime > 0; }
    bool hasOperator() const { return opLat != 0 || opLon != 0; }
};

namespace odid {
constexpr int kLen = 25;

inline bool coords(const uchar *p, double &lat, double &lon) {
    const double a = qFromLittleEndian<qint32>(p) * 1e-7;
    const double o = qFromLittleEndian<qint32>(p + 4) * 1e-7;
    if ((a == 0 && o == 0) || std::fabs(a) > 90 || std::fabs(o) > 180) return false;
    lat = a; lon = o; return true;
}
inline QString text(const uchar *p, int n) {
    return QString::fromLatin1(reinterpret_cast<const char *>(p), qstrnlen(reinterpret_cast<const char *>(p), n)).trimmed();
}
inline bool message(const uchar *m, Drone &d, qint64 now) {
    switch (m[0] >> 4) {
    case 0: d.serial = text(m + 2, 20); return true;
    case 1: {
        static const char *st[] = {"Undeclared", "On ground", "Airborne", "Emergency", "Remote ID fault"};
        d.status = (m[1] >> 4) < 5 ? st[m[1] >> 4] : "Unknown";
        const int dir = m[2] + ((m[1] & 2) ? 180 : 0);
        d.heading = dir < 360 ? dir : -1;
        const double v = (m[1] & 1) ? m[3] * 0.75 + 63.75 : m[3] * 0.25;
        d.speed = v < 255 ? v : -1;
        if (coords(m + 5, d.lat, d.lon)) d.posTime = now;
        d.altitude = qFromLittleEndian<quint16>(m + 15) * 0.5 - 1000;
        d.height = qFromLittleEndian<quint16>(m + 17) * 0.5 - 1000;
        return true;
    }
    case 3: d.selfId = text(m + 2, 23); return true;
    case 4: coords(m + 2, d.opLat, d.opLon); return true;
    case 5: d.operatorId = text(m + 2, 20); return true;
    default: return m[0] >> 4 == 2;     // authentication: accepted, not verified
    }
}
// Input: one 25-byte message or a message pack (header 0xF_, size, count).
inline bool decode(const QByteArray &b, Drone &d, qint64 now) {
    const auto *p = reinterpret_cast<const uchar *>(b.constData());
    if (b.size() >= 3 && (p[0] >> 4) == 0xF) {
        const int n = p[2];
        if (p[1] != kLen || n < 1 || n > 9 || b.size() < 3 + n * kLen) return false;
        bool any = false;
        for (int i = 0; i < n; ++i) any |= message(p + 3 + i * kLen, d, now);
        return any;
    }
    return b.size() >= kLen && message(p, d, now);
}
// Ground distance (m) and true bearing (deg) from observer to target.
inline void rangeBearing(double la1, double lo1, double la2, double lo2, double &m, double &deg) {
    const double r = M_PI / 180, dLat = (la2 - la1) * r, dLon = (lo2 - lo1) * r;
    const double h = std::pow(std::sin(dLat / 2), 2) + std::cos(la1 * r) * std::cos(la2 * r) * std::pow(std::sin(dLon / 2), 2);
    m = 2 * 6371000.0 * std::asin(std::sqrt(h));
    deg = std::fmod(std::atan2(std::sin(dLon) * std::cos(la2 * r),
        std::cos(la1 * r) * std::sin(la2 * r) - std::sin(la1 * r) * std::cos(la2 * r) * std::cos(dLon)) / r + 360, 360);
}
}
