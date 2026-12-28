/*!
    \copyright 2018 Fausto Tomei, Gabriele Antolini,
    Alberto Pistocchi, Marco Bittelli, Antonio Volta, Laura Costantini

    This file is part of CRITERIA3D.
    CRITERIA3D has been developed under contract issued by ARPAE Emilia-Romagna

    CRITERIA3D is free software: you can redistribute it and/or modify
    it under the terms of the GNU Lesser General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    CRITERIA3D is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU Lesser General Public License for more details.

    You should have received a copy of the GNU Lesser General Public License
    along with CRITERIA3D.  if not, see <http://www.gnu.org/licenses/>.

    contacts:
    fausto.tomei@gmail.com
    ftomei@arpae.it
    gantolini@arpae.it
*/

#include <cmath>
#include <QString>

#include "commonConstants.h"
#include "basicMath.h"
#include "cropDbTools.h"
#include "water1D.h"
#include "criteria1DCase.h"
#include "criteria1DMeteo.h"
#include "soilFluxes3D.h"
#include "soil.h"
#include "crop.h"
#include "waterTable.h"
#include "utilities.h"
#include "meteoPoint.h"


Crit1DOutput::Crit1DOutput()
{
    this->initialize();
}

void Crit1DOutput::initialize()
{
    dailyPrec = NODATA;
    dailyDrainage = NODATA;
    dailySurfaceRunoff = NODATA;
    dailyLateralDrainage = NODATA;
    dailyIrrigation = NODATA;
    dailySoilWaterContent = NODATA;
    dailySurfaceWaterContent = NODATA;
    dailyEt0 = NODATA;
    dailyEvaporation = NODATA;
    dailyMaxTranspiration = NODATA;
    dailyMaxEvaporation = NODATA;
    dailyTranspiration = NODATA;
    dailyTranspiration_onlyStress = NODATA;
    dailyTranspiration_onlyExcess = NODATA;
    dailyAvailableWater = NODATA;
    dailyFractionAW = NODATA;
    dailyReadilyAW = NODATA;
    dailyCapillaryRise = NODATA;
    dailyWaterTable = NODATA;
}


Crit1DCase::Crit1DCase()
{
    // default values
    _minLayerThickness = 0.02;           /*!< [m] layer thickness (default = 2 cm)  */
    _geometricFactor = 1.2;              /*!< [-] factor for geometric progression of thickness  */
    _ploughedSoilDepth = 0.5;            /*!< [m] depth of ploughed soil  */
    _lx = 100;                           /*!< [m]   */
    _ly = 100;                           /*!< [m]   */
    _area = _lx * _ly;                   /*!< [m2]  */
    _drainSpacing = 30;                  /*!< [m] distance between drains/ditches (0: no drains)  */

    soilLayers.clear();
    prevWaterContent.clear();
    prevWaterPotential.clear();

    nrMissingPrec = 0;
    computeFactorOfSafety = false;
}


bool Crit1DCase::initializeSoil(std::string &errorStr)
{
    soilLayers.clear();
    carbonNitrogenLayers.clear();

    double growthFactor = 1.0;
    if (unit.isGeometricLayers)
        growthFactor = _geometricFactor;

    if (! mySoil.setSoilLayers(_minLayerThickness, growthFactor, soilLayers, errorStr))
        return false;

    carbonNitrogenLayers.resize(soilLayers.size());

    if (unit.isNumericalInfiltration)
    {
        if (! initializeNumericalFluxes(errorStr))
            return false;
    }

    if (! initializeWater(soilLayers))
        return false;

    return true;
}


bool Crit1DCase::initializeWaterContent(const Crit3DDate &myDate)
{
    if (soilLayers.empty())
        return false;

    if (! initializeWater(soilLayers))
        return false;

    // water table
    if (unit.useWaterTableData)
    {
        float waterTable = meteoPoint.getMeteoPointValueD(myDate, dailyWaterTableDepth);
        computeCapillaryRise(soilLayers, double(waterTable));
    }

    return true;
}


/*!
 * \brief initializeNumericalFluxes
 * initalize structures for numerical solution of water fluxes
 * (soilFluxes3D library)
 */
bool Crit1DCase::initializeNumericalFluxes(std::string &errorStr)
{
    int nrLayers = int(soilLayers.size());
    if (nrLayers < 1)
    {
        errorStr = "Missing soil layers";
        return false;
    }

    std::uint8_t nrlateralLinks = 0;
    int nrSurfaceNodes = 1;

    auto result = soilFluxes3D::initializeSF3D(nrLayers, nrSurfaceNodes, nrlateralLinks, true, false, false);
    std::string errorName = "";
    if(soilFluxes3D::getSF3DerrorName(result, errorName))
    {
        errorStr = "Error during initialization of numerical fluxes: " + errorName;
        return false;
    }

    // default H/V ratio (it derives from Montue case study)
    float hvConductivityRatio = 4.0;
    soilFluxes3D::setHydraulicProperties(soilFluxes3D::WRCModel::ModifiedVanGenuchten,
                                         soilFluxes3D::meanType_t::Logarithmic, hvConductivityRatio);
    if (unit.useWaterTableData)
    {
        soilFluxes3D::setNumericalParameters(60, 3600, 200, 10, 10, 2);
    }
    else
    {
        soilFluxes3D::setNumericalParameters(30, 3600, 200, 10, 10, 3);
    }

    soilFluxes3D::setCurrentDeltaT(3600);
    soilFluxes3D::setThreadsNumber(1);

    // soil properties (units of measurement: MKS)
    int soilIndex = 0;
    for (int horizonIndex = 0; horizonIndex < mySoil.nrHorizons(); horizonIndex++)
    {
        soil::Crit3DHorizon horizon = mySoil.horizon[horizonIndex];

        result = soilFluxes3D::setSoilProperties(soilIndex, horizonIndex,
                            horizon.vanGenuchten.alpha * GRAVITY,
                            horizon.vanGenuchten.n, horizon.vanGenuchten.m,
                            horizon.vanGenuchten.he / GRAVITY,
                            horizon.vanGenuchten.thetaR * horizon.getSoilFraction(),
                            horizon.vanGenuchten.thetaS * horizon.getSoilFraction(),
                            (horizon.waterConductivity.kSat * 0.01) / DAY_SECONDS,
                            horizon.waterConductivity.l,
                            horizon.organicMatter, horizon.texture.clay * 0.01);

        if(soilFluxes3D::getSF3DerrorName(result, errorName))
        {
            errorStr = "Error in setSoilProperties: " + errorName + "\nhorizon nr: " + std::to_string(horizonIndex + 1) ;
            return false;
        }
    }

    // surface properties
    double maxSurfaceWater = crop.getSurfaceWaterPonding() * 0.001;     // [m]
    double roughnessManning = 0.024;                                    // [s m-0.33]
    int surfaceIndex = 0;
    soilFluxes3D::setSurfaceProperties(surfaceIndex, roughnessManning);

    // center
    float x0 = 0;
    float y0 = 0;
    double z0 = 0;

    // first node (surface)
    int nodeIndex = 0;
    bool isSurface = true;
    soilFluxes3D::setNode(nodeIndex, x0, y0, z0, _area, isSurface, soilFluxes3D::boundaryType_t::Runoff, unit.slope, _ly);
    soilFluxes3D::setNodeSurface(nodeIndex, surfaceIndex);
    soilFluxes3D::setNodePond(nodeIndex, maxSurfaceWater);
    soilFluxes3D::setNodeLink(nodeIndex, nodeIndex + 1, soilFluxes3D::linkType_t::Down, _area);

    // soil nodes
    isSurface = false;
    int lastLayer = nrLayers-1;
    for (int i = 1; i < nrLayers; i++)
    {
        double volume = _area * soilLayers[unsigned(i)].thickness;              // [m3]
        double z = z0 - soilLayers[unsigned(i)].depth;                          // [m]
        if (i == lastLayer)
        {
            // last node
            if (unit.useWaterTableData)
                soilFluxes3D::setNode(i, x0, y0, z, volume, isSurface,
                                      soilFluxes3D::boundaryType_t::PrescribedTotalWaterPotential, unit.slope, _area);
            else
                soilFluxes3D::setNode(i, x0, y0, z, volume, isSurface, soilFluxes3D::boundaryType_t::FreeDrainage, unit.slope, _area);
        }
        else
        {
            double boundaryArea = _ly * soilLayers[unsigned(i)].thickness;

            if (unit.isComputeLateralDrainage)
            {
                soilFluxes3D::setNode(i, x0, y0, z, volume, isSurface,
                                      soilFluxes3D::boundaryType_t::FreeLateralDrainage, unit.slope, boundaryArea);
            }
            else
            {
                soilFluxes3D::setNode(i, x0, y0, z, volume, isSurface, soilFluxes3D::boundaryType_t::NoBoundary, unit.slope, boundaryArea);
            }
        }

        // set node soil
        int horizonIndex = mySoil.getHorizonIndex(soilLayers[unsigned(i)].depth);
        soilFluxes3D::setNodeSoil(i, soilIndex, horizonIndex);

        // set node links (only up and down)
        soilFluxes3D::setNodeLink(i, i-1, soilFluxes3D::linkType_t::Up, float(_area));
        if (i != lastLayer)
        {
            soilFluxes3D::setNodeLink(i, i+1, soilFluxes3D::linkType_t::Down, float(_area));
        }
    }

    return true;
}


/*!
 * \brief numerical solution of soil water fluxes (soilFluxes3D library)
 * \note units of measurement are MKS
 */
bool Crit1DCase::computeNumericalFluxes(const Crit3DDate &myDate, std::string &errorStr)
{
    size_t nrLayers = soilLayers.size();
    size_t lastLayer = nrLayers - 1;
    errorStr = "";

    // set bottom boundary conditions (water table)
    if (unit.useWaterTableData)
    {
        double totalPotential;                          // [m]
        double boundaryZ = 1.0;                         // [m]
        if (! isEqual(output.dailyWaterTable, NODATA))
        {
            totalPotential = output.dailyWaterTable;    // [m]
        }
        else
        {
            // boundary total potential = depth of the last layer + boundaryZ + field capacity
            double fieldCapacity = -soil::getFieldCapacity(soilLayers[lastLayer].horizonPtr->texture.clay, soil::METER);   // [m]
            double waterPotential = soilLayers[lastLayer].getWaterPotential() / GRAVITY;                        // [m]
            totalPotential = soilLayers[lastLayer].depth + boundaryZ;                                           // [m]
            totalPotential += MINVALUE(fieldCapacity, waterPotential);
        }
        soilFluxes3D::setNodePrescribedTotalPotential(long(lastLayer), -totalPotential);
    }

    // set surface
    unsigned int surfaceIndex = 0;
    soilFluxes3D::setNodeWaterContent(long(surfaceIndex), soilLayers[surfaceIndex].waterContent * 0.001);   // [m]

    // set soil profile
    // use previous waterPotential when saturated
    for (unsigned int i=1; i < nrLayers; i++)
    {
        double currentPsi = soilLayers[i].getWaterPotential();                  // [kPa]

        if ( (currentPsi < soilLayers[i].horizonPtr->vanGenuchten.he
             || isEqual(currentPsi, soilLayers[i].horizonPtr->vanGenuchten.he))
            && (! isEqual(soilLayers[i].waterPotential, NODATA)) )
        {
            soilFluxes3D::setNodeMatricPotential(i, -soilLayers[i].waterPotential / GRAVITY);
        }
        else
        {
            soilFluxes3D::setNodeMatricPotential(i, -currentPsi / GRAVITY);         // [m]
        }
    }

    soilFluxes3D::setCurrentDeltaT(3600);
    soilFluxes3D::initializeBalance();

    // precipitation
    int precDuration = getDurationOfPrecipitation(myDate.month, meteoPoint.latitude);

    // first and last precipitation hour
    int precH0 = int(13 - precDuration * 0.5);
    int precH1 = precH0 + precDuration - 1;
    double precFlux = (_area * output.dailyPrec * 0.001) / (HOUR_SECONDS * precDuration);   // [m3 s-1]

    // assign irrigation to the early morning hours
    int irrH0 = 0;
    int irrH1 = 0;
    double irrFlux = 0;
    if (output.dailyIrrigation > 0 && ! unit.isOptimalIrrigation)
    {
        irrH0 = 5;                                      // morning
        const int maxDuration = 24 - irrH0 + 1;         // [hours]

        float typicalIrrPerHour = 3.0;                  // [mm hour-1] micro irrigation
        if (output.dailyIrrigation >= 10)
        {
            typicalIrrPerHour = 10.0;                   // [mm hour-1]
        }

        const int irrHours = std::max(1, int(std::ceil(output.dailyIrrigation / typicalIrrPerHour)));
        const int irrDuration = std::min(irrHours, maxDuration);

        irrH1 = irrH0 + irrDuration - 1;

        // [m3 s-1]
        irrFlux = (_area * output.dailyIrrigation * 0.001) / (HOUR_SECONDS * irrDuration);
    }

    // daily cycle
    for (int hour=1; hour <= 24; hour++)
    {
        double flux = 0;       // [m3 s-1]
        if (hour >= precH0 && hour <= precH1 && precFlux > 0)
            flux += precFlux;

        if (hour >= irrH0 && hour <= irrH1 && irrFlux > 0)
            flux += irrFlux;

        soilFluxes3D::setNodeWaterSinkSource((long)surfaceIndex, flux);
        soilFluxes3D::computePeriod(HOUR_SECONDS);
    }

    // output (from [m] to [mm])
    soilLayers[surfaceIndex].waterContent = soilFluxes3D::getNodeWaterContent(long(surfaceIndex)) * 1000;
    for (unsigned long i=1; i < nrLayers; i++)
    {
        soilLayers[i].waterContent = soilFluxes3D::getNodeWaterContent(i) * soilLayers[i].thickness * 1000;
        soilLayers[i].waterPotential = -soilFluxes3D::getNodeMatricPotential(i) * GRAVITY;                       // [kPa]
    }

    output.dailySurfaceRunoff = -(soilFluxes3D::getNodeBoundaryWaterFlow(long(surfaceIndex)) / _area) * 1000;
    output.dailyLateralDrainage = -(soilFluxes3D::getTotalBoundaryWaterFlow(soilFluxes3D::boundaryType_t::FreeLateralDrainage) / _area) * 1000;

    // drainage / capillary rise
    double fluxBottom = (soilFluxes3D::getNodeBoundaryWaterFlow(long(lastLayer)) / _area) * 1000;
    if (fluxBottom > 0)
    {
        output.dailyCapillaryRise = fluxBottom;
        output.dailyDrainage = 0;
    }
    else
    {
        output.dailyCapillaryRise = 0;
        output.dailyDrainage = -fluxBottom;
    }

    return true;
}


void Crit1DCase::storeWaterContent()
{
    prevWaterContent.resize(soilLayers.size());
    prevWaterPotential.resize(soilLayers.size());

    for (size_t i = 0; i < soilLayers.size(); i++)
    {
        prevWaterContent[i] = soilLayers[i].waterContent;
        prevWaterPotential[i] = soilLayers[i].waterPotential;
    }
}


void Crit1DCase::restoreWaterContent()
{
    const size_t nrStored = std::min(soilLayers.size(), prevWaterContent.size());

    for (size_t i = 0; i < nrStored; i++)
    {
        soilLayers[i].waterContent = prevWaterContent[i];
        soilLayers[i].waterPotential = prevWaterPotential[i];
    }
}


/*!
 * \brief compute water fluxes
 * \param dailyWaterInput [mm] sum of precipitation and irrigation
 */
bool Crit1DCase::computeWaterFluxes(const Crit3DDate &myDate, std::string &errorStr)
{
    if (unit.isNumericalInfiltration)
    {
        return computeNumericalFluxes(myDate, errorStr);
    }
    else
    {
        // WATERTABLE
        output.dailyCapillaryRise = 0;
        if (unit.useWaterTableData)
        {
            output.dailyCapillaryRise = computeCapillaryRise(soilLayers, output.dailyWaterTable);
        }

        // INFILTRATION
        double waterInput = output.dailyPrec;
        if (! unit.isOptimalIrrigation)
            waterInput += output.dailyIrrigation;
        output.dailyDrainage = computeInfiltration(soilLayers, waterInput, _ploughedSoilDepth);

        // RUNOFF
        output.dailySurfaceRunoff = computeSurfaceRunoff(crop, soilLayers);

        // LATERAL DRAINAGE
        if (unit.isComputeLateralDrainage)
        {
            output.dailyLateralDrainage = computeLateralDrainage(soilLayers, _drainSpacing, _lx, unit.slope);
        }
        else
        {
            output.dailyLateralDrainage = 0;
        }

        // WATER POTENTIAL
        for (unsigned int i = 1; i < soilLayers.size(); i++)
        {
            soilLayers[i].waterPotential = soilLayers[i].getWaterPotential();               // [kPa]

            // under watertable
            if (unit.useWaterTableData && ! isEqual(output.dailyWaterTable, NODATA))
            {
                const double waterHead = soilLayers[i].depth - output.dailyWaterTable;      // [m]
                if (waterHead > 0.)
                    soilLayers[i].waterPotential = -soil::metersTokPa(waterHead);           // [kPa]
            }
        }
    }

    return true;
}


double Crit1DCase::checkIrrigationDemand(int doy, double currentPrec, double precForecast, double maxTranspiration)
{
    // update the number of days since last irrigation
    if (crop.daysSinceIrrigation != NODATA)
        crop.daysSinceIrrigation++;

    if (maxTranspiration <= EPSILON)
        return 0;

    // check if it's an irrigated crop
    if (crop.idCrop == "" || ! crop.isLiving || isEqual(crop.irrigationVolume, NODATA) || isEqual(crop.irrigationVolume, 0))
        return 0;

    // check if it's in the irrigation period
    if (crop.doyStartIrrigation != NODATA && crop.doyEndIrrigation != NODATA)
    {
        if (doy < crop.doyStartIrrigation || doy > crop.doyEndIrrigation)
            return 0;
    }
    if (crop.degreeDaysStartIrrigation != NODATA && crop.degreeDaysEndIrrigation != NODATA)
    {
        if (crop.degreeDays < crop.degreeDaysStartIrrigation || crop.degreeDays > crop.degreeDaysEndIrrigation)
            return 0;
    }

    // check the irrigation shift
    if (crop.daysSinceIrrigation != NODATA)
    {
        if (crop.daysSinceIrrigation < crop.irrigationShift)
            return 0;
    }

    // check current (today) and forecasted (tomorrow) precipitation
    double dailyWaterNeeds = crop.irrigationVolume;
    if (crop.irrigationShift > 0)
        dailyWaterNeeds /= double(crop.irrigationShift);

    dailyWaterNeeds = std::clamp(dailyWaterNeeds, 3., 7.);

    const double currentWater = currentPrec + soilLayers[0].waterContent;

    if (currentWater >= dailyWaterNeeds)
        return 0;
    if ((currentWater + precForecast) >= 2*dailyWaterNeeds)
        return 0;

    // check water stress (before infiltration)
    double transpStressOnly = 0;
    double transpExcessOnly = 0;
    crop.computeTranspiration(maxTranspiration, soilLayers, transpStressOnly, transpExcessOnly);

    const double waterStressScarsity = 1 - (transpStressOnly  / maxTranspiration);
    const double waterStressExcess = 1 - (transpExcessOnly / maxTranspiration);
    const double stressThreshold = 1. - crop.stressTolerance;

    if ((waterStressScarsity < stressThreshold) || (waterStressExcess > 0.1))
        return 0;

    // all conditions have been met -> irrigation scheduled
    double irrigation = crop.irrigationVolume;

    // reset irrigation shift
    crop.daysSinceIrrigation = 0;

    return irrigation;
}


// assume that meteoPoint data and waterTableParameters are loaded
bool Crit1DCase::fillWaterTableData()
{
    if (!unit.useWaterTableData || !waterTableParameters.isLoaded)
        return false;

    WaterTable myWaterTable;
    myWaterTable.setLatLon(waterTableParameters.lat, waterTableParameters.lon);

    QDate firstDate = getQDate(meteoPoint.getFirstDailyData());
    QDate lastDate = getQDate(meteoPoint.getLastDailyData());
    if (! myWaterTable.initializeMeteoData(firstDate, lastDate))
        return false;

    myWaterTable.setParameters(waterTableParameters.nrDaysPeriod, waterTableParameters.alpha,
                               waterTableParameters.h0, waterTableParameters.avgDailyCWB);

    for (size_t i = 0; i < meteoPoint.obsDataD.size(); i++)
    {
        QDate currentDate = getQDate(meteoPoint.obsDataD[i].date);
        if (! myWaterTable.setMeteoData(currentDate, meteoPoint.obsDataD[i].tMin, meteoPoint.obsDataD[i].tMax,
                                       meteoPoint.obsDataD[i].prec))
            return false;

        if (meteoPoint.obsDataD[i].waterTable == NODATA)
        {
            const double waterTableDepth = myWaterTable.getWaterTableDaily(currentDate);    // [cm]
            if (waterTableDepth != NODATA)
            {
                meteoPoint.obsDataD[i].waterTable = waterTableDepth * 0.01;                 // [m]
            }
        }
    }

    return true;
}


/*!
 * \brief run model (daily cycle)
 * \param myDate
 */
bool Crit1DCase::computeDailyModel(const Crit3DDate &myDate, std::string &errorStr)
{
    output.initialize();
    double previousWC = getTotalWaterContent();

    int doy = getDoyFromDate(myDate);

    // check daily meteo data
    if (! meteoPoint.existDailyData(myDate))
    {
        errorStr = "Missing weather data: " + myDate.toISOString();
        return false;
    }

    double prec = double(meteoPoint.getMeteoPointValueD(myDate, dailyPrecipitation));
    double tmin = double(meteoPoint.getMeteoPointValueD(myDate, dailyAirTemperatureMin));
    double tmax = double(meteoPoint.getMeteoPointValueD(myDate, dailyAirTemperatureMax));

    if (isEqual(tmin, NODATA) || isEqual(tmax, NODATA))
    {
        errorStr = "Missing temperature data: " + myDate.toISOString();
        return false;
    }
    if (isEqual(prec, NODATA))
    {
        prec = 0;
        nrMissingPrec++;
        if ((double(nrMissingPrec) / meteoPoint.obsDataD.size()) > 0.02)
        {
            errorStr = "Too many precipitation data are missing (> 2%)";
            return false;
        }
    }

    // check prec
    if (prec < 0.0)
        prec = 0.0;
    output.dailyPrec = prec;

    // check water table [m]
    output.dailyWaterTable = double(meteoPoint.getMeteoPointValueD(myDate, dailyWaterTableDepth));

    if (! isEqual(output.dailyWaterTable, NODATA))
    {
        output.dailyWaterTable = MAXVALUE(output.dailyWaterTable, 0.01);
    }

    // prec forecast
    double prec01 = double(meteoPoint.getMeteoPointValueD(myDate.addDays(1), dailyPrecipitation));
    if (isEqual(prec01, NODATA))
        prec01 = 0.;
    double prec02 = double(meteoPoint.getMeteoPointValueD(myDate.addDays(2), dailyPrecipitation));
    if (isEqual(prec02, NODATA))
        prec02 = 0.;

    double precForecast = prec01 + prec02;

    // ET0
    output.dailyEt0 = double(meteoPoint.getMeteoPointValueD(myDate, dailyReferenceEvapotranspirationHS));
    if (isEqual(output.dailyEt0, NODATA) || output.dailyEt0 <= 0)
    {
        output.dailyEt0 = ET0_Hargreaves(TRANSMISSIVITY_SAMANI_COEFF_DEFAULT, meteoPoint.latitude, doy, tmax, tmin);
    }

    // update LAI and root depth
    if (! crop.dailyUpdate(myDate, meteoPoint.latitude, soilLayers, tmin, tmax, output.dailyWaterTable, errorStr))
        return false;

    // Maximum evaporation and transpiration
    output.dailyMaxEvaporation = crop.getMaxEvaporation(output.dailyEt0);
    output.dailyMaxTranspiration = crop.getMaxTranspiration(output.dailyEt0);
    output.dailyIrrigation = 0;

    // Water fluxes (first computation)
    storeWaterContent();
    if (! computeWaterFluxes(myDate, errorStr))
        return false;

    // Irrigation
    double irrigation = checkIrrigationDemand(doy, prec, precForecast, output.dailyMaxTranspiration);

    // Assign irrigation: optimal (subirrigation) or add to precipitation (sprinkler)
    // and recompute water fluxes
    if (irrigation > 0)
    {
        restoreWaterContent();
        if (! unit.isOptimalIrrigation)
            output.dailyIrrigation = irrigation;
        else
            output.dailyIrrigation = assignOptimalIrrigation(soilLayers, unsigned(crop.roots.lastRootLayer), irrigation);

        if (! computeWaterFluxes(myDate, errorStr)) return false;
    }

    // compute slope stability
    if (computeFactorOfSafety)
    {
        unsigned int nrLayers = unsigned(soilLayers.size());
        double rootDensityMax = 0.;
        for (unsigned int l = 1; l < nrLayers; l++)
        {
            rootDensityMax = std::max(rootDensityMax, crop.roots.rootDensity[l]);
        }

        // soil depth and thickness are perpendicular to the slope:
        // vertical stress = perpendicular stress / cos(slope angle)
        const double cosSlope = 1. / std::sqrt(1. + unit.slope * unit.slope);       // [-]

        const double surfaceWater = soilLayers[0].waterContent / 1000.;             // [m]
        double stressAbove = std::max(0., surfaceWater) * GRAVITY;                  // [kPa]

        bool isValid = true;
        for (unsigned int l = 1; l < nrLayers; l++)
        {
            const double unitWeight = soilLayers[l].getUnitWeight();                // [kN m-3]
            if (isEqual(unitWeight, NODATA))
                isValid = false;

            // missing data: vertical stress of the layers below is unknown
            if (! isValid)
            {
                soilLayers[l].factorOfSafety = NODATA;
                continue;
            }

            // root cohesion [kPa], proportional to normalized root density
            double rootCohesion = 0.;
            if (! isEqual(crop.roots.rootsAdditionalCohesion, NODATA)
                && rootDensityMax > 0.
                && ! isEqual(crop.roots.rootDensity[l], NODATA))
            {
                const double rootDensNorm = crop.roots.rootDensity[l] / rootDensityMax;
                rootCohesion = crop.roots.rootsAdditionalCohesion * rootDensNorm;
            }

            // vertical stress [kPa]
            stressAbove += unitWeight * soilLayers[l].thickness;
            const double verticalStress = stressAbove / cosSlope;

            soilLayers[l].factorOfSafety = soilLayers[l].computeSlopeStability(unit.slope, rootCohesion, verticalStress);
        }
    }

    // adjust irrigation losses
    if (! unit.isOptimalIrrigation)
    {
        if ((output.dailySurfaceRunoff > 1) && (output.dailyIrrigation > 0))
        {
            double runoffLoss = std::min(output.dailyIrrigation, std::floor(output.dailySurfaceRunoff));
            output.dailyIrrigation -= runoffLoss;
            output.dailySurfaceRunoff -= runoffLoss;
        }
    }

    // Evaporation
    output.dailyEvaporation = computeEvaporation(soilLayers, output.dailyMaxEvaporation);

    // Transpiration
    output.dailyTranspiration = crop.computeTranspiration(output.dailyMaxTranspiration, soilLayers,
                                                          output.dailyTranspiration_onlyStress,
                                                          output.dailyTranspiration_onlyExcess);

    // assign transpiration
    if (output.dailyTranspiration > 0.)
    {
        for (int i = crop.roots.firstRootLayer; i <= crop.roots.lastRootLayer; i++)
        {
            soilLayers[i].waterContent -= crop.layerTranspiration[i];
        }
    }

    // Water balance
    double currentWC = getTotalWaterContent();
    output.dailyBalance = currentWC - (previousWC + output.dailyPrec + output.dailyIrrigation + output.dailyCapillaryRise
                                - output.dailyTranspiration - output.dailyEvaporation - output.dailySurfaceRunoff
                                - output.dailyLateralDrainage - output.dailyDrainage);
    if (std::fabs(output.dailyBalance) < EPSILON)
        output.dailyBalance = 0.;

    // output variables
    output.dailySurfaceWaterContent = soilLayers[0].waterContent;

    const double outputOneMeter = 100.0;      // [cm]
    output.dailySoilWaterContent = getSoilWaterContentSum(soilLayers, outputOneMeter);
    output.dailyAvailableWater = getAvailableWaterSum(outputOneMeter);
    output.dailyFractionAW = getAvailableWaterFraction(outputOneMeter);
    output.dailyReadilyAW = getReadilyAvailableWater(crop, soilLayers);

    return true;
}


/*!
 * \brief getTotalWaterContent
 * \return sum of water content on the profile [mm]
 */
double Crit1DCase::getTotalWaterContent() const
{
    double sumWC = 0;
    for (unsigned int i=0; i < soilLayers.size(); i++)
    {
        sumWC += soilLayers[i].waterContent;
    }

    return sumWC;
}


/*!
 * \brief getVolumetricWaterContent
 * \param computationDepth = computation soil depth  [cm]
 * \return volumetric water content (soil moisture) at specific depth [m3 m-3]
 */
double Crit1DCase::getVolumetricWaterContent(double computationDepth) const
{
    computationDepth /= 100.;        // [cm] --> [m]

    if (computationDepth <= 0 || computationDepth > mySoil.totalDepth)
        return NODATA;

    double upperDepth, lowerDepth;
    for (unsigned int i = 1; i < soilLayers.size(); i++)
    {
        upperDepth = soilLayers[i].depth - soilLayers[i].thickness * 0.5;
        lowerDepth = soilLayers[i].depth + soilLayers[i].thickness * 0.5;
        if (computationDepth >= upperDepth && computationDepth <= lowerDepth)
        {
            return soilLayers[i].waterContent / (soilLayers[i].thickness * 1000);
        }
    }

    return NODATA;
}


/*!
 * \brief getDegreeOfSaturation
 * \param computationDepth = computation soil depth  [cm]
 * \return degree of saturation at specific depth [-]
 */
double Crit1DCase::getDegreeOfSaturation(double computationDepth) const
{
    computationDepth /= 100;        // [cm] --> [m]
    if (computationDepth <= 0 || computationDepth > mySoil.totalDepth)
    {
        return NODATA;
    }

    double upperDepth, lowerDepth;
    for (unsigned int i = 1; i < soilLayers.size(); i++)
    {
        upperDepth = soilLayers[i].depth - soilLayers[i].thickness * 0.5;
        lowerDepth = soilLayers[i].depth + soilLayers[i].thickness * 0.5;
        if (computationDepth >= upperDepth && computationDepth <= lowerDepth)
        {
            return soilLayers[i].getDegreeOfSaturation();
        }
    }

    return NODATA;
}


/*!
 * \brief getSoilWaterIndex
 * compute Soil Water Index (SWI)
 * 0: wilting point
 * 1: soil saturation
 * \param computationDepth = computation soil depth  [cm]
 * \return soil water index [-] averaged from zero to specific depth
 */
double Crit1DCase::getSoilWaterIndex(double computationDepth) const
{
    computationDepth /= 100;            // [cm] --> [m]
    if (computationDepth <= 0 || mySoil.totalDepth < (computationDepth * 0.25))
    {
        return NODATA;
    }

    double lowerDepth, upperDepth;      // [m]
    double depthFraction;               // [-]
    double currentWaterSum;             // [mm]
    double potentialWaterSum = 0;       // [mm]

    currentWaterSum = soilLayers[0].waterContent;                   // pond [mm]

    bool islastComputationLayer = false;
    unsigned int i = 1;
    while (i < soilLayers.size() && ! islastComputationLayer)
    {
        upperDepth = soilLayers[i].depth - soilLayers[i].thickness * 0.5;
        lowerDepth = soilLayers[i].depth + soilLayers[i].thickness * 0.5;

        if (lowerDepth < computationDepth)
            depthFraction = 1;
        else
        {
            depthFraction = (computationDepth - upperDepth) / soilLayers[i].thickness;
            islastComputationLayer = true;
        }

        currentWaterSum += (soilLayers[i].waterContent - soilLayers[i].WP) * depthFraction;
        potentialWaterSum += (soilLayers[i].SAT - soilLayers[i].WP) * depthFraction;
        i++;
    }

    return BOUNDFUNCTION(0.0, 1.0, currentWaterSum / potentialWaterSum);
}


/*!
 * \brief getWaterPotential
 * \param computationDepth = computation soil depth  [cm]
 * \return water potential at specific depth [kPa]
 */
double Crit1DCase::getWaterPotential(double computationDepth) const
{
    computationDepth /= 100;        // [cm] --> [m]

    if (computationDepth <= 0 || computationDepth > mySoil.totalDepth)
        return NODATA;

    double upperDepth, lowerDepth;
    for (unsigned int i = 1; i < soilLayers.size(); i++)
    {
        upperDepth = soilLayers[i].depth - soilLayers[i].thickness * 0.5;
        lowerDepth = soilLayers[i].depth + soilLayers[i].thickness * 0.5;
        if (computationDepth >= upperDepth && computationDepth <= lowerDepth)
        {
            double currentPsi = soilLayers[i].getWaterPotential();
            if ( (currentPsi < soilLayers[i].horizonPtr->vanGenuchten.he
                || isEqual(currentPsi, soilLayers[i].horizonPtr->vanGenuchten.he))
                && (! isEqual(soilLayers[i].waterPotential, NODATA)) )
            {
                    return -soilLayers[i].waterPotential;
            }
            else
            {
                return -currentPsi;
            }
        }
    }

    return NODATA;
}


/*!
 * \brief getSlopeStability
 * \param computationDepth = computation soil depth  [cm]
 * \return slope Factor of Safety FoS [-]
 */
double Crit1DCase::getSlopeStability(double computationDepth) const
{
    computationDepth /= 100;        // [cm] --> [m]

    if (computationDepth <= 0 || computationDepth > mySoil.totalDepth)
        return NODATA;

    double upperDepth, lowerDepth;
    for (unsigned int l = 1; l < soilLayers.size(); l++)
    {
        upperDepth = soilLayers[l].depth - soilLayers[l].thickness * 0.5;
        lowerDepth = soilLayers[l].depth + soilLayers[l].thickness * 0.5;
        if (computationDepth >= upperDepth && computationDepth <= lowerDepth)
        {
            return soilLayers[l].factorOfSafety;
        }
    }

    return NODATA;
}


/*!
 * \brief getWaterDeficit
 * \param computationDepth = computation soil depth  [cm]
 * \return sum of soil water deficit (mm) from zero to computationDepth
 */
double Crit1DCase::getWaterDeficitSum(double computationDepth) const
{
    if (computationDepth <= 0)
        return NODATA;

    computationDepth /= 100.;               // [cm] --> [m]
    double lowerDepth, upperDepth;          // [m]
    double layerDeficit;                    // [mm]
    double waterDeficitSum = 0;             // [mm]

    for (unsigned int i = 1; i < soilLayers.size(); i++)
    {
        lowerDepth = soilLayers[i].depth + soilLayers[i].thickness * 0.5;
        layerDeficit = soilLayers[i].FC - soilLayers[i].waterContent;

        if (lowerDepth < computationDepth)
        {
            waterDeficitSum += layerDeficit;
        }
        else
        {
            // fraction of last layer
            upperDepth = soilLayers[i].depth - soilLayers[i].thickness * 0.5;
            double depthFraction = (computationDepth - upperDepth) / soilLayers[i].thickness;
            return waterDeficitSum + layerDeficit * depthFraction;
        }
    }

    return waterDeficitSum;
}


/*!
 * \brief getWaterCapacity
 * \param computationDepth = computation soil depth [cm]
 * \return sum of available water capacity (FC-WP) from zero to computationDepth (mm)
 */
double Crit1DCase::getWaterCapacitySum(double computationDepth) const
{
    if (computationDepth <= 0)
        return NODATA;

    computationDepth /= 100;                // [cm] --> [m]
    double lowerDepth, upperDepth;          // [m]
    double awc = 0;                         // [mm]

    for (unsigned int i = 1; i < soilLayers.size(); i++)
    {
        lowerDepth = soilLayers[i].depth + soilLayers[i].thickness * 0.5;

        if (lowerDepth < computationDepth)
        {
            awc += soilLayers[i].FC - soilLayers[i].WP;
        }
        else
        {
            // fraction of last layer
            upperDepth = soilLayers[i].depth - soilLayers[i].thickness * 0.5;
            double layerAWC = soilLayers[i].FC - soilLayers[i].WP;
            double depthFraction = (computationDepth - upperDepth) / soilLayers[i].thickness;
            return awc + layerAWC * depthFraction;
        }
    }

    return awc;
}


/*!
 * \brief getAvailableWaterSum
 * \param computationDepth = computation soil depth  [cm]
 * \return sum of available water from zero to computationDepth (mm)
 */
double Crit1DCase::getAvailableWaterSum(double computationDepth) const
{
    if (computationDepth <= 0)
        return NODATA;

    computationDepth /= 100;                // [cm] --> [m]

    double availableWaterSum = 0;           // [mm]

    for (unsigned int i = 1; i < soilLayers.size(); i++)
    {
        const double lowerDepth = soilLayers[i].depth + soilLayers[i].thickness * 0.5;      // [m]

        if (lowerDepth < computationDepth)
        {
            availableWaterSum += std::max(0.0, soilLayers[i].waterContent - soilLayers[i].WP);
        }
        else
        {
            // fraction of last layer
            const double upperDepth = soilLayers[i].depth - soilLayers[i].thickness * 0.5;          // [m]
            const double layerAW = std::max(0.0, soilLayers[i].waterContent - soilLayers[i].WP);    // [mm]
            double depthFraction = (computationDepth - upperDepth) / soilLayers[i].thickness;       // [-]
            return availableWaterSum + layerAW * depthFraction;
        }
    }

    return availableWaterSum;
}


/*!
 * \brief getAvailableWaterFraction
 * \param computationDepth = computation soil depth  [cm]
 * \return fraction of available water [-] from zero to computationDepth
 */
double Crit1DCase::getAvailableWaterFraction(double computationDepth) const
{
    computationDepth /= 100;                // [cm] --> [m]

    if (computationDepth <= 0
        || mySoil.totalDepth < (computationDepth * 0.25))
        return NODATA;

    double availableWaterSum = 0;           // [mm]
    double potentialAWSum = 0;              // [mm]

    unsigned int i = 1;
    bool isLastComputationLayer = false;
    while (i < soilLayers.size() && ! isLastComputationLayer)
    {
        const double upperDepth = soilLayers[i].depth - soilLayers[i].thickness * 0.5;          // [m]
        const double lowerDepth = soilLayers[i].depth + soilLayers[i].thickness * 0.5;          // [m]

        double depthFraction = 1.0;         // [-]
        if (lowerDepth > computationDepth)
        {
            depthFraction = (computationDepth - upperDepth) / soilLayers[i].thickness;
            isLastComputationLayer = true;
        }

        const double layerAW = std::max(0.0, soilLayers[i].waterContent - soilLayers[i].WP);    // [mm]
        availableWaterSum += layerAW * depthFraction;
        potentialAWSum += (soilLayers[i].FC - soilLayers[i].WP) * depthFraction;
        i++;
    }

    if (potentialAWSum <= 0.)
        return 0.0;
    else
        return availableWaterSum / potentialAWSum;
}
