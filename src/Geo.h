/*
 * Geo - EPSG:3763 (ETRS89 / PT-TM06) -> latitude/longitude (Fase 9).
 *
 * So para MOSTRAR coordenadas (menu inicial: onde e a partida). Os scripts
 * Python usam o pyproj; a app nao tem essa dependencia, por isso aqui esta a
 * inversa da projecao de Mercator Transversa no elipsoide GRS80 (series de
 * Snyder, "Map Projections - A Working Manual", USGS 1987, pp. 63-64), com os
 * parametros do PT-TM06:
 *   lat0 = 39 40' 05,73" N, lon0 = 8 07' 59,19" W, k0 = 1, FE = FN = 0.
 * Conferida com o pyproj (ver NOTAS.md, Fase 9): erro < 1 mm a ~100 km da origem.
 * ETRS89 e WGS84 diferem menos de 1 m: as coordenadas servem como GPS.
 */
#pragma once

namespace Geo {

// X, Y em metros (EPSG:3763) -> graus (latitude norte +, longitude este +).
void pttm06ToLatLon(double X, double Y, double& latDeg, double& lonDeg);

}  // namespace Geo
