#include <QtWidgets>
#include "fx.h"
#include "radar.h"
#include "sensors.h"

class Window : public QMainWindow {
public:
    Window() {
        setWindowTitle("SKYWATCH 0.4 // Remote ID drone detection");
        resize(1280, 780);
        auto *central = new QWidget;
        auto *root = new QVBoxLayout(central);
        root->addWidget(new NeonHeader);
        auto *bar = new QHBoxLayout;
        bar->addStretch();
        latEdit = new QLineEdit; lonEdit = new QLineEdit;
        latEdit->setPlaceholderText("Laptop latitude"); lonEdit->setPlaceholderText("Laptop longitude");
        auto *apply = new QPushButton("Set position");
        auto *rangeBox = new QComboBox;
        for (int m : {250, 500, 1000, 2000, 5000}) rangeBox->addItem(QString("Range %1 m").arg(m), m);
        rangeBox->setCurrentIndex(2);
        auto *alertBox = new QSpinBox; alertBox->setRange(50, 5000); alertBox->setValue(200);
        alertBox->setPrefix("Alert "); alertBox->setSuffix(" m");
        scanButton = new QPushButton("Start detection"); simButton = new QPushButton("Run simulation");
        scanButton->setCheckable(true); simButton->setCheckable(true);
        for (QWidget *w : std::initializer_list<QWidget *>{latEdit, lonEdit, apply, rangeBox, alertBox, scanButton, simButton}) bar->addWidget(w);
        root->addLayout(bar);

        auto *row = new QHBoxLayout;
        radar = new Radar; radar->tracks = &tracks; row->addWidget(radar, 3);
        auto *side = new QVBoxLayout;
        table = new QTableWidget(0, 5);
        table->setHorizontalHeaderLabels({"Drone ID", "Distance", "Bearing", "Height", "Link"});
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table->verticalHeader()->hide();
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        detail = new QLabel; detail->setObjectName("detail"); detail->setWordWrap(true);
        detail->setTextFormat(Qt::PlainText);     // broadcast text is untrusted
        detail->setMinimumHeight(220);
        side->addWidget(table, 1); side->addWidget(detail);
        row->addLayout(side, 2);
        root->addLayout(row, 1);
        setCentralWidget(central);
        setStyleSheet(
            "QWidget{background:#05060f;color:#d8fbff;font-family:'JetBrains Mono','Noto Sans Mono',monospace}"
                        "QPushButton,QLineEdit,QComboBox,QSpinBox{border:1px solid #00f0ff;padding:6px;background:#0c1022}"
            "QPushButton:hover{border-color:#ff2a92}QPushButton:checked{background:#ff2a92;color:#05060f}"
            "QHeaderView::section{background:#141a33;color:#fcee0a;border:0;padding:6px}"
            "QTableWidget{border:1px solid #1d5c70;selection-background-color:#3a1240}"
            "QLabel#detail{border-left:3px solid #ff2a92;background:#0c1022;padding:10px}");

        auto *full = new QShortcut(QKeySequence(Qt::Key_F10), this);
        full->setContext(Qt::ApplicationShortcut);
        connect(full, &QShortcut::activated, this, [this] { setWindowState(windowState() ^ Qt::WindowFullScreen); });
        auto *esc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
        connect(esc, &QShortcut::activated, this, [this] { setWindowState(windowState() & ~Qt::WindowFullScreen); });
        auto *hint = new QLabel("F10 full screen");
        statusBar()->addPermanentWidget(hint);
        auto *pulse = new QTimer(this);               // neon border breathing
        connect(pulse, &QTimer::timeout, this, [this, phase = 0]() mutable {
            const QString col = QColor::fromHsv(185 + int(70 + 70 * std::sin(++phase * 0.12)), 230, 255).name();
            detail->setStyleSheet("border:1px solid " + col + ";border-left:5px solid " + col);
        });
        pulse->start(100);

        QSettings s;
        latEdit->setText(s.value("lat").toString()); lonEdit->setText(s.value("lon").toString());
        setPosition();
        connect(apply, &QPushButton::clicked, this, [this] { setPosition(); });
        connect(rangeBox, &QComboBox::currentIndexChanged, this, [this, rangeBox] { radar->range = rangeBox->currentData().toInt(); });
        connect(alertBox, &QSpinBox::valueChanged, this, [this](int v) { radar->alertRange = v; });
        connect(&sensors, &Sensors::frame, this, [this](const QString &a, const QString &src, const QByteArray &b, int rssi) { ingest(a, src, b, rssi); });
        connect(&sensors, &Sensors::state, this, [this](const QString &n, const QString &m) {
            sensorState[n] = m;
            QStringList out; for (auto it = sensorState.cbegin(); it != sensorState.cend(); ++it) out << it.key() + ": " + it.value();
            statusBar()->showMessage(out.join("   |   "));
        });
        connect(scanButton, &QPushButton::toggled, this, [this](bool on) {
            if (on) { simButton->setChecked(false); sensors.start(); } else sensors.stop();
            radar->scanning = on;
            scanButton->setText(on ? "Stop detection" : "Start detection");
        });
        connect(simButton, &QPushButton::toggled, this, [this](bool on) {
            if (on) scanButton->setChecked(false);
            tracks.clear(); radar->simulated = radar->scanning = on;
            setPosition();
            simButton->setText(on ? "Stop simulation" : "Run simulation");
        });
        connect(table, &QTableWidget::cellClicked, this, [this](int r, int) { radar->selected = table->item(r, 0)->data(Qt::UserRole).toString(); refresh(); });
        radar->picked = [this](const QString &k) { radar->selected = k; refresh(); };
        connect(&tick, &QTimer::timeout, this, [this] { if (simButton->isChecked()) simulate(); refresh(); });
        tick.start(1000);
        statusBar()->showMessage("Set the laptop position, then start detection.");
        refresh();
    }

private:
    void setPosition() {
        bool a, o;
        const double la = latEdit->text().toDouble(&a), lo = lonEdit->text().toDouble(&o);
        const bool ok = a && o && std::fabs(la) <= 90 && std::fabs(lo) <= 180;
        if (ok) { QSettings s; s.setValue("lat", latEdit->text()); s.setValue("lon", lonEdit->text()); }
        // The simulation uses a placeholder origin when no position is set.
        radar->located = ok || radar->simulated;
        radar->lat = ok ? la : 10.0; radar->lon = ok ? lo : 10.0;
    }
    void ingest(const QString &address, const QString &source, const QByteArray &payload, int rssi) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const QString key = source + " " + address;
        if (!tracks.contains(key) && tracks.size() >= 100) return;   // flood guard
        Track t = tracks.value(key);
        if (!odid::decode(payload, t.d, now)) return;
        const bool isNew = !tracks.contains(key);
        t.d.key = key; t.d.source = source; t.d.rssi = rssi; t.d.seen = now;
        if (t.d.hasPos() && (t.trail.isEmpty() || t.trail.last() != QPointF(t.d.lat, t.d.lon))) {
            t.trail << QPointF(t.d.lat, t.d.lon);
            if (t.trail.size() > 60) t.trail.removeFirst();
        }
        tracks[key] = t;
        if (isNew) QApplication::beep();
    }
    void simulate() {
        ++step;
        for (int i = 0; i < 3; ++i) {
            QByteArray pack(3 + 2 * 25, '\0');
            auto *p = reinterpret_cast<uchar *>(pack.data());
            p[0] = 0xF2; p[1] = 25; p[2] = 2;
            const QByteArray id = QString("SIM-DRONE-%1").arg(i + 1).toLatin1();
            memcpy(p + 5, id.constData(), id.size());
            uchar *l = p + 28;
            const double a = step * (0.04 + 0.02 * i) + i * 2.1, r = i == 0 ? 260 + 140 * std::sin(step * 0.08) : 300 + 220 * i;
            l[0] = 0x12; l[1] = 0x20;
            const int hdg = int(std::fmod(a * 180 / M_PI + 90, 360));
            l[1] |= hdg >= 180 ? 2 : 0; l[2] = uchar(hdg % 180); l[3] = 40;
            qToLittleEndian<qint32>(qint32((radar->lat + r * std::cos(a) / 111195) * 1e7), l + 5);
            qToLittleEndian<qint32>(qint32((radar->lon + r * std::sin(a) / (111195 * std::cos(radar->lat * M_PI / 180))) * 1e7), l + 9);
            qToLittleEndian<quint16>(quint16((40 + 20 * i + 1000) * 2), l + 17);
            ingest(QString::number(i), "SIM", pack, 0);
        }
    }
    void log(const Track &t) {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(dir);
        QFile f(dir + "/detections.csv");
        if (!f.open(QIODevice::Append | QIODevice::Text)) return;
        QString id = t.d.serial; id.remove(QRegularExpression("[^A-Za-z0-9._-]"));
        QTextStream(&f) << QDateTime::currentDateTimeUtc().toString(Qt::ISODate) << ',' << t.d.key << ',' << id << ','
            << QString::number(t.d.lat, 'f', 7) << ',' << QString::number(t.d.lon, 'f', 7) << ',' << t.dist << ',' << t.d.height << '\n';
    }
    void refresh() {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        for (auto it = tracks.begin(); it != tracks.end();) {
            if (now - it->d.seen > 60000) { it = tracks.erase(it); continue; }
            Track &t = it.value();
            // A position older than 30 s is not shown as current.
            if (radar->located && t.d.hasPos() && now - t.d.posTime < 30000) {
                odid::rangeBearing(radar->lat, radar->lon, t.d.lat, t.d.lon, t.dist, t.bearing);
                if (t.d.source != "SIM" && now - t.d.seen < 1500) log(t);
            } else t.dist = -1;
            ++it;
        }
        QList<QString> keys = tracks.keys();
        std::sort(keys.begin(), keys.end(), [this](const QString &a, const QString &b) {
            auto d = [this](const QString &k) { return tracks[k].dist < 0 ? 1e12 : tracks[k].dist; };
            return d(a) < d(b);
        });
        table->setRowCount(keys.size());
        for (int r = 0; r < keys.size(); ++r) {
            const Track &t = tracks[keys[r]];
            const QStringList v{t.d.serial.isEmpty() ? t.d.key : t.d.serial,
                t.dist < 0 ? "unknown" : QString("%1 m").arg(t.dist, 0, 'f', 0),
                t.dist < 0 ? "-" : QString("%1°").arg(t.bearing, 0, 'f', 0),
                t.d.height <= -1000 ? "-" : QString("%1 m").arg(t.d.height, 0, 'f', 0), t.d.source};
            for (int c = 0; c < v.size(); ++c) table->setItem(r, c, new QTableWidgetItem(v[c]));
            table->item(r, 0)->setData(Qt::UserRole, keys[r]);
            if (keys[r] == radar->selected) table->selectRow(r);
        }
        if (!tracks.contains(radar->selected)) {
            detail->setText(tracks.isEmpty() ? "No Remote ID drones heard yet.\nDrones without Remote ID cannot be detected by this app." : "Select a drone for details.");
            return;
        }
        const Drone &d = tracks[radar->selected].d;
        detail->setText(QString("ID: %1\nStatus: %2\nDrone position: %3\nPilot position: %4\nSpeed: %5\nOperator: %6\nNote: %7\nSignal: %8\nLast heard: %9 s ago")
            .arg(d.serial.isEmpty() ? "not received" : d.serial, d.status,
                 d.hasPos() ? QString("%1, %2").arg(d.lat, 0, 'f', 6).arg(d.lon, 0, 'f', 6) : "not received",
                 d.hasOperator() ? QString("%1, %2").arg(d.opLat, 0, 'f', 6).arg(d.opLon, 0, 'f', 6) : "not received",
                 d.speed < 0 ? "unknown" : QString("%1 m/s").arg(d.speed, 0, 'f', 1),
                 d.operatorId.isEmpty() ? "not received" : d.operatorId, d.selfId.isEmpty() ? "-" : d.selfId,
                 d.rssi ? QString("%1 dBm").arg(d.rssi) : "-")
            .arg((now - d.seen) / 1000));
    }

    QHash<QString, Track> tracks;
    QMap<QString, QString> sensorState;
    Sensors sensors;
    QTimer tick;
    Radar *radar;
    QTableWidget *table;
    QLabel *detail;
    QLineEdit *latEdit, *lonEdit;
    QPushButton *scanButton, *simButton;
    int step = 0;
};

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setOrganizationName("SkyWatch");
    app.setApplicationName("SkyWatch");
    Window w;
    w.show();
    (new Boot(&w))->show();
    return app.exec();
}
