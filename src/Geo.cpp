#include "Geo.h"

#include <cmath>

namespace Geo {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kA = 6378137.0;              // GRS80: semi-eixo maior
constexpr double kF = 1.0 / 298.257222101;    // achatamento
constexpr double kLat0 = (39.0 + 40.0 / 60.0 + 5.73 / 3600.0) * kPi / 180.0;
constexpr double kLon0 = -(8.0 + 7.0 / 60.0 + 59.19 / 3600.0) * kPi / 180.0;
constexpr double kK0 = 1.0;

// Comprimento do arco de meridiano do equador a latitude phi (Snyder 3-21).
double meridianArc(double phi, double e2) {
    double e4 = e2 * e2, e6 = e4 * e2;
    return kA * ((1 - e2 / 4 - 3 * e4 / 64 - 5 * e6 / 256) * phi -
                 (3 * e2 / 8 + 3 * e4 / 32 + 45 * e6 / 1024) * std::sin(2 * phi) +
                 (15 * e4 / 256 + 45 * e6 / 1024) * std::sin(4 * phi) - (35 * e6 / 3072) * std::sin(6 * phi));
}
}  // namespace

void pttm06ToLatLon(double X, double Y, double& latDeg, double& lonDeg) {
    const double e2 = kF * (2 - kF), ep2 = e2 / (1 - e2);
    const double e4 = e2 * e2, e6 = e4 * e2;
    // Latitude "de pe" phi1: a do meridiano com o mesmo comprimento de arco (8-18..8-20).
    double M = meridianArc(kLat0, e2) + Y / kK0;
    double mu = M / (kA * (1 - e2 / 4 - 3 * e4 / 64 - 5 * e6 / 256));
    double e1 = (1 - std::sqrt(1 - e2)) / (1 + std::sqrt(1 - e2));
    double phi1 = mu + (3 * e1 / 2 - 27 * std::pow(e1, 3) / 32) * std::sin(2 * mu) +
                  (21 * e1 * e1 / 16 - 55 * std::pow(e1, 4) / 32) * std::sin(4 * mu) +
                  (151 * std::pow(e1, 3) / 96) * std::sin(6 * mu) + (1097 * std::pow(e1, 4) / 512) * std::sin(8 * mu);
    // Correcoes em potencias de D = X / (N1 k0) (8-21..8-25).
    double s1 = std::sin(phi1), c1 = std::cos(phi1), t1 = std::tan(phi1);
    double C1 = ep2 * c1 * c1, T1 = t1 * t1;
    double N1 = kA / std::sqrt(1 - e2 * s1 * s1);
    double R1 = kA * (1 - e2) / std::pow(1 - e2 * s1 * s1, 1.5);
    double D = X / (N1 * kK0);
    double lat = phi1 - (N1 * t1 / R1) *
                            (D * D / 2 - (5 + 3 * T1 + 10 * C1 - 4 * C1 * C1 - 9 * ep2) * std::pow(D, 4) / 24 +
                             (61 + 90 * T1 + 298 * C1 + 45 * T1 * T1 - 252 * ep2 - 3 * C1 * C1) * std::pow(D, 6) / 720);
    double lon = kLon0 + (D - (1 + 2 * T1 + C1) * std::pow(D, 3) / 6 +
                          (5 - 2 * C1 + 28 * T1 - 3 * C1 * C1 + 8 * ep2 + 24 * T1 * T1) * std::pow(D, 5) / 120) /
                             c1;
    latDeg = lat * 180.0 / kPi;
    lonDeg = lon * 180.0 / kPi;
}

}  // namespace Geo
