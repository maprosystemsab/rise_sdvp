// Se kor.sh. Farten och effekten är orimligt stora så att provet tar några sekunder.
#include <QCoreApplication>
#include <QThread>
#include <cmath>
#include <cstdio>
#include <sstream>
#define private public
#include "vehicledata.h"
#undef private

static int fel = 0;
static void prov(const char *namn, bool ok) { std::printf("%s %s\n", ok ? "ok  " : "FEL ", namn); fel += !ok; }

static void kor(VehicleData &d, double fart, double drivW, bool gen, double laddW, int ms)
{
    for (int t = 0; t < ms; t += 50) {
        CAR_STATE s{};
        s.vin = 52.0;
        s.speed = fart;
        d.stateReceived(4, s);
        const int cur10 = (int)(drivW / 52.0 * 10.0);   // ström*10 vid duty 1
        QByteArray p("\x04\x8c\x19\x00\x00\x00\x00\x00\x00\x00\x00\x03\xe8", 13);
        p[9] = (char)(cur10 >> 8); p[10] = (char)cur10;
        d.packetReceived(4, 140, p);
        d.setGeneratorRunning(gen, laddW);
        d.tick(true);
        QThread::msleep(50);
    }
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    VehicleData d;
    VehicleConfig c;
    c.capacityWh = 1000.0;
    d.setConfig(c);
    kor(d, 0.0, 0.0, false, 0.0, 200);
    const double start = d.percent();
    kor(d, 200.0, 100000.0, false, 0.0, 2000);
    const double wh = d.mWhPerKm, km = d.mRangeKm, efterKorning = d.percent();
    std::printf("     %.0f Wh/km, räckvidd %.1f km, %.0f %% -> %.0f %%\n", wh, km, start, efterKorning);
    prov("körning: förbrukning och räckvidd visas", wh > 100.0 && km > 0.0 && efterKorning < start);
    kor(d, 0.0, 0.0, true, 90000.0, 1500);      // elverket fyller på 2/3 av det
    const double laddat = d.percent();
    kor(d, 0.0, 0.0, false, 0.0, 200);
    std::printf("     efter laddning: %.0f Wh/km, räckvidd %.1f km, %.0f %%\n", d.mWhPerKm, d.mRangeKm, d.percent());
    prov("laddningen höjer procenten", laddat > efterKorning + 1.0);
    prov("laddningen ändrar inte förbrukningen per km", std::fabs(d.mWhPerKm - wh) < 0.05 * wh);
    std::printf(fel ? "\n%d FEL\n" : "\nAlla prov OK\n", fel);
    return fel != 0;
}
