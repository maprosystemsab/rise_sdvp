#include <iostream>
#include "shapefile.h"
#include "utility.h"

ShapeFile::ShapeFile() {}

bool ShapeFile::load(QString fileName,double illh[3],MapWidget* mapWidget)
{
    QByteArray utf8Path = fileName.toUtf8();     // store the QByteArray
    const char* shapefile = utf8Path.constData(); // safe pointer

    qDebug() << "loading shapefile: " << fileName;

    // 1️⃣ Register all OGR drivers
    GDALAllRegister();

    // 2️⃣ Open the shapefile (read-only)
    GDALDataset *poDS = (GDALDataset*) GDALOpenEx(shapefile, GDAL_OF_VECTOR, NULL, NULL, NULL);
    if (poDS == nullptr) {
        std::cerr << "Failed to open shapefile: " << shapefile << std::endl;
        return false;
    }

    // 3️⃣ Get the first layer
    OGRLayer* poLayer = poDS->GetLayer(0);
    if (poLayer == nullptr) {
        std::cerr << "Could not get layer from shapefile" << std::endl;
        GDALClose(poDS);
        return false;
    }

    // Granskningen 2026-11-24 M11: förut antogs alla shapefiler vara WGS84 (lat/lon), så
    // Jordbruksverkets block i SWEREF 99 TM (meter) hamnade helt fel. Nu räknas koordinaterna
    // om från filens projektion (.prj) till WGS84 med GDAL/OGR. Saknas .prj antas WGS84 som förut.
    mTransform = nullptr;
    OGRSpatialReference wgs84;
    wgs84.SetWellKnownGeogCS("WGS84");
    wgs84.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);   // x = lon, y = lat
    const OGRSpatialReference *kalla = poLayer->GetSpatialRef();
    if (kalla && !kalla->IsSame(&wgs84)) {
        OGRSpatialReference kallaKopia(*kalla);
        kallaKopia.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
        mTransform = OGRCreateCoordinateTransformation(&kallaKopia, &wgs84);
        const char *namn = kalla->GetName();
        qDebug() << "Shapefil i" << (namn ? namn : "okänd projektion") << ": räknas om till WGS84"
                 << (mTransform ? "" : "(MISSLYCKADES, läses som WGS84)");
    }

    // 4️⃣ Loop through features
    OGRFeature* poFeature;
    poLayer->ResetReading();
    while ((poFeature = poLayer->GetNextFeature()) != nullptr) {
        OGRGeometry* geom = poFeature->GetGeometryRef();
        if (geom != nullptr) {
            OGRwkbGeometryType geomType = wkbFlatten(geom->getGeometryType());
            if (geomType == wkbMultiPolygon) {
                OGRMultiPolygon* multiPoly = geom->toMultiPolygon();
                for (int i = 0; i < multiPoly->getNumGeometries(); i++) {
                    OGRPolygon* poly = multiPoly->getGeometryRef(i)->toPolygon();
                    extractPolygonPoints(poly, mapWidget, illh);
                }
            }
            else if (geomType == wkbPolygon) {
                // Handle Polygon (single polygon)
                OGRPolygon* poly = geom->toPolygon();
                extractPolygonPoints(poly, mapWidget, illh);
            }
            else {
                std::cerr << "Unsupported geometry type: " << OGRGeometryTypeToName(geom->getGeometryType()) << std::endl;
            }
        }
        OGRFeature::DestroyFeature(poFeature);
    }

    if (mTransform) {
        OCTDestroyCoordinateTransformation(mTransform);
        mTransform = nullptr;
    }

    // 5️⃣ Close dataset
    GDALClose(poDS);
    return true;
}

void ShapeFile::extractPolygonPoints(OGRPolygon* poly, MapWidget* mapWidget, double* illh) {
    OGRLinearRing* outer = poly->getExteriorRing();
    MapRoute MR;
    if (outer) {
        int nPoints = outer->getNumPoints();
        for (int j = 0; j < nPoints; j++) {
            double llh[3];
            double xyh[3];
            double x = outer->getX(j);
            double y = outer->getY(j);
            if (mTransform && !mTransform->Transform(1, &x, &y)) {
                std::cerr << "Shapefil: punkten gick inte att räkna om till WGS84" << std::endl;
                continue;
            }
            llh[0] = y;
            llh[1] = x;
            llh[2] = 0;
            utility::llhToEnu(illh, llh, xyh);
            LocPoint lp(xyh[0], xyh[1]);
            MR.append(lp);
        }
    }
     mapWidget->addField(MR);
}
