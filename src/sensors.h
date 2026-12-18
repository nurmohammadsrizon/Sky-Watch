// Bluetooth LE (BlueZ D-Bus) and Wi-Fi beacon (iw) Remote ID receivers. No root needed.
#pragma once
#include <QtDBus>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

class Sensors : public QObject {
    Q_OBJECT
public:
    explicit Sensors(QObject *parent = nullptr) : QObject(parent) {
        connect(&wifiTimer, &QTimer::timeout, this, &Sensors::scanWifi);
    }
    ~Sensors() override { stop(); }

    void start() {
        auto bus = QDBusConnection::systemBus();
        bus.connect("org.bluez", QString(), "org.freedesktop.DBus.ObjectManager", "InterfacesAdded", this, SLOT(added(QDBusMessage)));
        bus.connect("org.bluez", QString(), "org.freedesktop.DBus.Properties", "PropertiesChanged", this, SLOT(changed(QDBusMessage)));
        QDBusInterface hci("org.bluez", "/org/bluez/hci0", "org.bluez.Adapter1", bus);
        hci.call("SetDiscoveryFilter", QVariantMap{{"Transport", "le"}, {"DuplicateData", true}});
        const QDBusMessage r = hci.call("StartDiscovery");
        emit state("BLUETOOTH", r.type() == QDBusMessage::ErrorMessage ? r.errorMessage() : "listening");
        wifiTimer.start(8000);
        scanWifi();
    }
    void stop() {
        if (!wifiTimer.isActive()) return;
        wifiTimer.stop();
        QDBusInterface("org.bluez", "/org/bluez/hci0", "org.bluez.Adapter1", QDBusConnection::systemBus()).call("StopDiscovery");
    }

signals:
    void frame(const QString &address, const QString &source, const QByteArray &payload, int rssi);
    void state(const QString &sensor, const QString &message);

private slots:
    void added(const QDBusMessage &msg) {
        if (msg.arguments().size() < 2) return;
        const QString path = msg.arguments()[0].value<QDBusObjectPath>().path();
        const QDBusArgument a = msg.arguments()[1].value<QDBusArgument>();
        a.beginMap();
        while (!a.atEnd()) {
            QString iface; QVariantMap props;
            a.beginMapEntry(); a >> iface >> props; a.endMapEntry();
            if (iface == "org.bluez.Device1") device(path, props);
        }
        a.endMap();
    }
    void changed(const QDBusMessage &msg) {
        if (msg.arguments().size() < 2 || msg.arguments()[0].toString() != "org.bluez.Device1") return;
        device(msg.path(), qdbus_cast<QVariantMap>(msg.arguments()[1]));
    }

private:
    void device(const QString &path, const QVariantMap &props) {
        if (!wifiTimer.isActive() || !props.contains("ServiceData")) return;
        const QVariantMap data = qdbus_cast<QVariantMap>(props["ServiceData"]);
        const QByteArray v = data.value("0000fffa-0000-1000-8000-00805f9b34fb").toByteArray();
        if (v.size() < 27 || v[0] != 0x0D) return;   // app code, counter, message
        emit frame(path.section("dev_", 1).replace('_', ':'), "BLE", v.mid(2), props.value("RSSI").toInt());
    }
    static QString tool(const QString &name) {
        const QString p = QStandardPaths::findExecutable(name);
        return p.isEmpty() ? "/usr/sbin/" + name : p;
    }
    void run(const QString &prog, const QStringList &args, std::function<void(bool, QString)> done) {
        auto *p = new QProcess(this);
        connect(p, &QProcess::finished, this, [p, done](int code) { done(code == 0, QString::fromUtf8(p->readAllStandardOutput())); p->deleteLater(); });
        connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) { done(false, {}); p->deleteLater(); }
        });
        p->start(tool(prog), args);
    }
    void scanWifi() {
        run("iw", {"dev"}, [this](bool ok, const QString &out) {
            const auto m = QRegularExpression("Interface (\\S+)").match(out);
            if (!ok || !m.hasMatch()) { emit state("WI-FI", "no interface or iw missing"); return; }
            const QString ifc = m.captured(1);
            run("nmcli", {"dev", "wifi", "rescan"}, [this, ifc](bool, const QString &) {
                QTimer::singleShot(3000, this, [this, ifc] {
                    run("iw", {"dev", ifc, "scan", "dump"}, [this](bool ok2, const QString &dump) {
                        emit state("WI-FI", ok2 ? "listening" : "scan failed");
                        if (ok2) parseDump(dump);
                    });
                });
            });
        });
    }
    void parseDump(const QString &dump) {
        static const QRegularExpression bss("^BSS ([0-9a-f:]{17})"), sig("^\\s*signal: (-?\\d+)"),
            age("^\\s*last seen: (\\d+) ms"), rid("Vendor specific: OUI fa:0b:bc, data: 0d ([0-9a-f ]+)");
        QString mac; int rssi = 0; bool fresh = true;
        for (const QString &line : dump.split('\n')) {
            QRegularExpressionMatch m;
            if ((m = bss.match(line)).hasMatch()) { mac = m.captured(1).toUpper(); rssi = 0; fresh = true; }
            else if ((m = sig.match(line)).hasMatch()) rssi = m.captured(1).toInt();
            else if ((m = age.match(line)).hasMatch()) fresh = m.captured(1).toInt() < 12000;
            else if (fresh && (m = rid.match(line)).hasMatch())      // first byte is the message counter
                emit frame(mac, "Wi-Fi", QByteArray::fromHex(m.captured(1).toLatin1()).mid(1), rssi);
        }
    }
    QTimer wifiTimer;
};
