#include <cmath>
#include <algorithm>

#include "basicMath.h"
#include "rainfallInterception.h"


namespace canopy {

    // ******  daily scale *******
    double canopyInterceptionHydrall(double laiCanopy, double laiUnderstorey, double prec)
    {
        if (isEqual(prec, NODATA) || prec <= 0)
            return 0;

        // missing LAI: no canopy
        const double laiTot = (isEqual(laiCanopy, NODATA) ? 0 : laiCanopy)
                              + (isEqual(laiUnderstorey, NODATA) ? 0 : laiUnderstorey);

        const double upperBoundPrec = 20.;     // [mm]
        const double maxInterception = 0.15 * std::min(prec, upperBoundPrec);
        const double canopyCapacity = 0.07 * (laiTot);
        const double interception = std::min(canopyCapacity, maxInterception);

        return interception;
    }


    double canopyNoInterceptedRainfallHydrall(double laiCanopy, double laiUnderstorey, double prec)
    {
        if (isEqual(prec, NODATA))
            return NODATA;

        double interception = canopyInterceptionHydrall(laiCanopy, laiUnderstorey, prec);
        return (prec - interception);
    }


    // ******* hourly scale ********

    //Van Dijk  A.I.J.M, Bruijnzeel L.A., 2001
    double plantCover(double lai, double extinctionCoefficient, double laiMin)
    {
        lai = std::max(lai, laiMin);
        return (1 - std::exp(-extinctionCoefficient *lai));
    }


    //Van Dijk  A.I.J.M, Bruijnzeel L.A., 2001
    double waterStorageCapacity(double lai, double leafStorage, double stemStorage)
    {
        return leafStorage * lai + stemStorage;
    }


    double freeRainThroughfall(double rainfall, double cover)
    {
        return (rainfall*(1 - cover));
    }

    double rainfallInterceptedByCanopy(double rainfall, double cover)
    {
        return (rainfall*cover);
    }

    /*!
     * \brief evaporationFromCanopy
     * \param waterFreeEvaporation  [mm] potential evaporation of the wet canopy (per unit of ground area)
     * \param storage               [mm] canopy storage capacity
     * \param grossStorage          [mm] water on the canopy
     * \return evaporation          [mm], never greater than the water on the canopy
     */
    double evaporationFromCanopy(double waterFreeEvaporation, double storage, double grossStorage)
    {
        if (grossStorage <= 0 || waterFreeEvaporation <= 0)
            return 0;

        if (isEqual(storage, NODATA) || storage <= 0)
            return std::min(waterFreeEvaporation, grossStorage);

        // water above the capacity evaporates at the potential rate
        const double excess = std::max(grossStorage - storage, 0.0);
        if (waterFreeEvaporation <= excess)
            return waterFreeEvaporation;

        // then exponential drying: dC/dt = -E * C/S
        return excess + std::min(grossStorage, storage)
                            * (1.0 - std::exp(-(waterFreeEvaporation - excess) / storage));
    }


    double drainageFromTree(double grossStorage, double storage)
    {
        if (grossStorage <= 0)
            return 0;
        if (isEqual(storage, NODATA) || storage <= 0)
            return grossStorage;

        return std::max(grossStorage - storage, 0.0);
    }


    double stemFlowRate(double maxStemFlowRate)
    {
        return std::clamp(maxStemFlowRate, 0.0, 1.0);
    }


    bool waterManagementCanopy(double* storedWater, double rainfall, double waterFreeEvaporation, double lai,
                               double laiMin, double extinctionCoefficient, double leafStorage, double stemStorage,
                               double maxStemFlowRate, double* freeRainfall, double *drainage, double* stemFlow,
                               double* throughfallWater, double* soilWater)
    {
        // state variable (input and output):
        // double* storedWater: state variable: water stored within the canopy (mm)
        // input variables:
        // double rainfall: hourly rainfall amount (mm)
        // double waterFreeEvaporation: water evaporated from a free water surface, e.g. a lake) (mm)
        // double lai leaf area index (m2 m-2) // it must include the cover provided by stems too
        // input parameters:
        // double laiMin minimal LAI (m2 m-2) // it must include the cover provided by stems too
        // double extinctionCoefficient light extinction coefficient of the plant (-)
        // double leaf storage (mm)
        // double stemstorge (mm)
        // double maxStemFlowRate (-)
        // output:
        // double* freeRainfall (mm)
        // double *drainage (mm)
        // double* stemFlow (mm)
        // double* throughfallWater: (mm) water fallen on the ground composed by 2 components: interception free water + intercepted and fallen from leaves and branches (not from the trunk)
        // double *soilWater (mm) total rainfall water falling on soil

        if (isEqual(rainfall, NODATA) || rainfall < 0 || isEqual(extinctionCoefficient, NODATA))
        {
            *freeRainfall = NODATA;
            *drainage = NODATA;
            *stemFlow = NODATA;
            *throughfallWater = NODATA;
            *soilWater = NODATA;
            return false;
        }

        // missing stored water: dry canopy
        if (isEqual(*storedWater, NODATA) || *storedWater < 0)
            *storedWater = 0;

        // missing LAI: no canopy, rainfall and stored water reach the soil
        if (isEqual(lai, NODATA))
        {
            *freeRainfall = rainfall;
            *drainage = *storedWater;
            *stemFlow = 0;
            *soilWater = *freeRainfall + *drainage;
            *throughfallWater = *soilWater;
            *storedWater = 0;
            return true;
        }

        // missing evaporation: no evaporation
        if (isEqual(waterFreeEvaporation, NODATA))
            waterFreeEvaporation = 0;

        const double safeLaiMin = (isEqual(laiMin, NODATA) || laiMin < 0) ? 0 : laiMin;
        const double effectiveLai = std::max(lai, safeLaiMin);
        const double actualCover = plantCover(effectiveLai, extinctionCoefficient, safeLaiMin);
        const double actualStorage = (actualCover > 0)
                                         ? waterStorageCapacity(effectiveLai, leafStorage, stemStorage)
                                         : 0.0;

        *freeRainfall = freeRainThroughfall(rainfall, actualCover);

        const double interception = rainfallInterceptedByCanopy(rainfall, actualCover);
        double grossStorage = *storedWater + interception;

        // evaporation from the wet canopy per unit of ground area (Van Dijk & Bruijnzeel, 2001)
        grossStorage -= evaporationFromCanopy(waterFreeEvaporation * actualCover, actualStorage, grossStorage);

        *drainage = drainageFromTree(grossStorage,actualStorage);
        *stemFlow = (*drainage) * stemFlowRate(maxStemFlowRate);
        *soilWater = *freeRainfall + (*drainage);
        *throughfallWater = *soilWater - (*stemFlow);
        *storedWater = grossStorage - (*drainage);

        return true;
    }


    bool waterManagementCanopy(double* storedWater, double rainfall, double waterFreeEvaporation, double lai, double laiMin,
                               double extinctionCoefficient, double leafStorage, double stemStorage,
                               double maxStemFlowRate, double* soilWater)
    {
        // state variable (input and output):
        // double* storedWater: state variable: water stored within the canopy (mm)

        // input variables:
        // double rainfall: hourly rainfall amount (mm)
        // double waterFreeEvaporation: water evaporated from a free water surface, e.g. a lake) (mm)
        // double lai leaf area index (m2 m-2) // it must include the cover provided by stems too

        // input parameters:
        // double laiMin minimal LAI (m2 m-2) // it must include the cover provided by stems too
        // double extinctionCoefficient light extinction coefficient of the plant (-)
        // double leaf storage (mm)
        // double stemstorge (mm)
        // double maxStemFlowRate (-)

        // output:
        // double *soilWater (mm) total rainfall water falling on soil

        double freeRainfall, drainage, stemFlow, throughfallWater;

        return waterManagementCanopy(storedWater, rainfall, waterFreeEvaporation, lai, laiMin,
                                     extinctionCoefficient, leafStorage, stemStorage, maxStemFlowRate,
                                     &freeRainfall, &drainage, &stemFlow, &throughfallWater, soilWater);
    }
}
