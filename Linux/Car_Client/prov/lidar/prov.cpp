// Se kor.sh.
#include <QByteArray>
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QList>
#include <QStringList>
#include <QThread>
#include <cstdio>

const quint8 NS_RC_MODE_CURRENT_BRAKE = 3;
const quint8 NS_CMD_EMERGENCY_STOP = 76;
static qint32 nsInt32(const QByteArray &d, int i)
{
    return (qint32)(((quint32)(quint8)d[i] << 24) | ((quint32)(quint8)d[i + 1] << 16) |
                    ((quint32)(quint8)d[i + 2] << 8) | (quint32)(quint8)d[i + 3]);
}
struct CAR_STATE { double ap_rad = -1.0; };
struct Lank {
    QList<QByteArray> skickat;
    void sendPacket(const QByteArray &d) { skickat.append(d); }
};

struct CarClient {
    enum NodstoppLage { NS_AV, NS_OK, NS_INTRYCKT, NS_SPARRAD, NS_FEL };
    Lank lank, *mPacketInterface = &lank;
    NodstoppLage mNsLage = NS_AV;
    bool mAnnanStoppat = false, mHinderPa = false, mHinder = false;
    double mHinderFaktor = 1.0, mHinderAvstFaktor = 1.0, mHinderStoppM = 2.0;
    QString mHinderOrsak;
    bool mApOnskad = false, mApVantar = false, mApKorde = false;
    static constexpr double GRAS_FAKTOR = 0.5;
    void hinderMeddela(const QString &) {}
    void hinderTick();
    void hinderFilter(QByteArray &data);
    void apLageMottaget(quint8, CAR_STATE);
};
#include "klipp.cpp"
#ifndef HAR_APLAGE
void CarClient::apLageMottaget(quint8, CAR_STATE) {}
#endif

static int fel = 0;
static void prov(const char *namn, bool ok)
{
    std::printf("%s %s\n", ok ? "ok  " : "FEL ", namn);
    fel += ok ? 0 : 1;
}
static void skriv(const char *namn, const QString &t)
{
    QFile f(QString(MAPP) + "/" + namn);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(t.toUtf8());
}
// Kör lidarstoppet i ms med närmaste hinder `fram` m framför roboten.
static void kor(CarClient &c, double fram, int ms)
{
    for (int t = 0; t < ms; t += 50) {
        skriv("lidar", QString("%1 9.0 0 1.0 %2 0\n").arg(fram).arg(QDateTime::currentMSecsSinceEpoch() / 1000.0, 0, 'f', 3));
        c.hinderTick();
        QThread::msleep(50);
    }
}
static bool startad(CarClient &c)
{
    for (const QByteArray &p : c.lank.skickat) {
        if (p.size() >= 3 && (quint8)p[1] == 59 && p[2] != 0) return true;
    }
    return false;
}
static void kommando(CarClient &c, QByteArray p) { c.hinderFilter(p); }
static const QByteArray AP_PA("\x04\x3b\x01\x00", 4), STOPP("\x04\x4c", 2), ATERSTALL("\x04\x4c\x01", 3);

static CarClient *ny()
{
    CarClient *c = new CarClient;
    c->mHinderPa = true;    // filen läses bara varannan sekund (statisk klocka)
    kor(*c, 9.0, 100);
    kommando(*c, AP_PA);
    CAR_STATE s; s.ap_rad = 1.5;
    c->apLageMottaget(4, s);
    return c;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    skriv("lidarstopp", "2.0");

    CarClient *c = ny();
    kor(*c, 1.0, 300);
    CAR_STATE av;
    c->apLageMottaget(4, av);
    kor(*c, 9.0, 3400);
    prov("lidarn stoppade autopiloten, fritt i 3 s: den fortsätter", startad(*c));

    c = ny();
    kor(*c, 1.0, 300);
    kommando(*c, STOPP);
    kor(*c, 9.0, 3400);
    prov("förarens STOPP (76) medan lidarn väntar: startar inte igen", !startad(*c));

    c = ny();
    kommando(*c, ATERSTALL);
    kor(*c, 1.0, 300);
    kor(*c, 9.0, 3400);
    prov("STOPP/ÅTERSTÄLL före hindret: startar inte igen", !startad(*c));

    c = ny();
    c->mAnnanStoppat = true;            // STOPP från en annan dator (stoppkanalen)
    kor(*c, 1.0, 300);                  // den som tryckte går förbi framför roboten
    kor(*c, 9.0, 3400);
    prov("STOPP från en annan dator: startar inte igen", !startad(*c));

    c = ny();
    kor(*c, 1.0, 300);
    c->mAnnanStoppat = true;
    kor(*c, 9.0, 3400);
    prov("STOPP från en annan dator medan lidarn väntar: startar inte igen", !startad(*c));

#ifdef HAR_APLAGE
    c = ny();
    c->apLageMottaget(4, av);           // rutten klar: styrkortet stängde av autopiloten
    kor(*c, 1.0, 300);
    kor(*c, 9.0, 3400);
    prov("rutten klar, någon går förbi: rutten körs inte en gång till", !startad(*c));
#endif

    std::printf(fel ? "\n%d FEL\n" : "\nAlla prov OK\n", fel);
    return fel ? 1 : 0;
}
