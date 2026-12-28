#include <cmath>
#include <algorithm>

#include "commonConstants.h"
#include "basicMath.h"
#include "utilities.h"
#include "carbonNitrogenModel.h"


namespace
{
    bool isValidManagementDate(const Crit3DDate &d)
    {
        return (d.year > 1800 && d.month >= 1 && d.month <= 12 && d.day >= 1 && d.day <= 31);
    }

    // safe reference water content [mm] before/during transport and extraction
    double getReferenceWaterContent(const Crit1DCase &myCase, size_t l)
    {
        if (l < myCase.prevWaterContent.size() && myCase.prevWaterContent[l] > EPSILON)
        {
            return myCase.prevWaterContent[l];
        }
        return std::max(myCase.soilLayers[l].waterContent, EPSILON);
    }

    // build inter-layer water fluxes [mm], reconstructing them by continuity if numerical infiltration is active
    std::vector<double> getInterLayerWaterFluxes(const Crit1DCase &myCase)
    {
        const size_t nrLayers = myCase.soilLayers.size();
        std::vector<double> fluxes(nrLayers, 0.0);
        if (nrLayers < 2)
            return fluxes;

        if (! myCase.unit.isNumericalInfiltration)
        {
            for (size_t l = 0; l < nrLayers; l++)
            {
                fluxes[l] = myCase.soilLayers[l].flux;
            }
            return fluxes;
        }

        // fallback for numerical infiltration: anchor bottom boundary and integrate upwards
        const size_t lastLayer = nrLayers - 1;
        const double drainage = isEqual(myCase.output.dailyDrainage, NODATA) ? 0.0 : myCase.output.dailyDrainage;
        const double capRise = isEqual(myCase.output.dailyCapillaryRise, NODATA) ? 0.0 : myCase.output.dailyCapillaryRise;

        fluxes[lastLayer] = drainage - capRise;
        for (size_t l = lastLayer; l >= 2; l--)
        {
            const double prevWC = (l < myCase.prevWaterContent.size())
                                  ? myCase.prevWaterContent[l] : myCase.soilLayers[l].waterContent;
            const double transp = (l < myCase.crop.layerTranspiration.size()
                                   && ! isEqual(myCase.crop.layerTranspiration[l], NODATA))
                                  ? std::max(0.0, myCase.crop.layerTranspiration[l]) : 0.0;
            const double deltaWC = myCase.soilLayers[l].waterContent - prevWC;

            fluxes[l - 1] = fluxes[l] + deltaWC + transp;
        }

        const double prec = isEqual(myCase.output.dailyPrec, NODATA) ? 0.0 : myCase.output.dailyPrec;
        const double irri = isEqual(myCase.output.dailyIrrigation, NODATA) ? 0.0 : myCase.output.dailyIrrigation;
        const double runoff = isEqual(myCase.output.dailySurfaceRunoff, NODATA) ? 0.0 : myCase.output.dailySurfaceRunoff;
        fluxes[0] = std::max(0.0, prec + irri - runoff);

        return fluxes;
    }
}


Crit1DCarbonNitrogenProfile::Crit1DCarbonNitrogenProfile()
{
    actualRate.C_humusMin = 0.0;
    actualRate.C_litterToHumus = 0.0;
    actualRate.C_litterToCO2 = 0.0;
    actualRate.C_litterToBiomass = 0.0;
    actualRate.N_litterMin = 0.0;
    actualRate.N_litterImm = 0.0;
    actualRate.N_nitrification = 0.0;
    actualRate.N_denitrification = 0.0;
    actualRate.ureaHydr = 0.0;

    flag.SOM = 1;
    flag.localOS = 0;
    flag.waterTableUpward = false;
    flag.waterTableWashing = false;

    useTemperatureCorrection = true;
    baseTemperature = 10.0;
    maxRate_LAI_Ndemand = 0.0;
    _hasPendingFertilization = false;

    nitrogenTotalProfile.profileNO3 = 0.0;
    nitrogenTotalProfile.profileNH4 = 0.0;
    nitrogenTotalProfile.balanceFinalNH4 = 0.0;
    nitrogenTotalProfile.balanceFinalNO3 = 0.0;
    nitrogenTotalProfile.uptakable = 0.0;
    nitrogenTotalProfile.cropToHarvest = 0.0;
    nitrogenTotalProfile.cropToResidues = 0.0;
    nitrogenTotalProfile.roots = 0.0;
    nitrogenTotalProfile.ratioHarvested = 0.0;
    nitrogenTotalProfile.ratioResidues = 0.0;
    nitrogenTotalProfile.ratioRoots = 0.0;
    nitrogenTotalProfile.potentialDemandCum = 0.0;
    nitrogenTotalProfile.dailyDemand = 0.0;
    nitrogenTotalProfile.dailyDemandMaxCover = 0.0;
    nitrogenTotalProfile.uptakeMax = 0.0;
    nitrogenTotalProfile.uptakeDeficit = 0.0;
    nitrogenTotalProfile.litter_humusGG = 0.0;

    N_Reset();
    N_Initialize();
}


void Crit1DCarbonNitrogenProfile::N_Initialize()
{
    ratio_CN_humus = 12.0;
    ratio_CN_biomass = 12.0;

    flag.SOM = 1;
    flag.waterTableUpward = true;
    flag.waterTableWashing = true;

    litterIniC = NODATA;
    litterIniN = NODATA;
    litterIniDepth = NODATA;

    nitrogenTotalProfile.cropToHarvest = 0.0;
    nitrogenTotalProfile.cropToResidues = 0.0;
    nitrogenTotalProfile.roots = 0.0;
}


void Crit1DCarbonNitrogenProfile::N_Reset()
{
    nitrogenTotalProfile.NO3_fertGG = 0.0;
    nitrogenTotalProfile.imm_l_NO3GG = 0.0;
    nitrogenTotalProfile.denitrGG = 0.0;
    nitrogenTotalProfile.NO3_uptakeGG = 0.0;
    nitrogenTotalProfile.NO3_runoff0GG = 0.0;
    nitrogenTotalProfile.NO3_runoffGG = 0.0;
    nitrogenTotalProfile.flux_NO3GG = 0.0;
    nitrogenTotalProfile.prec_NO3GG = 0.0;
    nitrogenTotalProfile.prec_NH4GG = 0.0;
    nitrogenTotalProfile.nitrifGG = 0.0;
    nitrogenTotalProfile.NH4_fertGG = 0.0;
    nitrogenTotalProfile.NH4_adsorbedGG = 0.0;
    nitrogenTotalProfile.NH4_adsorbedBeforeGG = 0.0;
    nitrogenTotalProfile.imm_l_NH4GG = 0.0;
    nitrogenTotalProfile.min_humusGG = 0.0;
    nitrogenTotalProfile.min_litterGG = 0.0;
    nitrogenTotalProfile.litter_humusGG = 0.0;
    nitrogenTotalProfile.NH4_volGG = 0.0;
    nitrogenTotalProfile.urea_hydrGG = 0.0;
    nitrogenTotalProfile.NH4_uptakeGG = 0.0;
    nitrogenTotalProfile.flux_NH4GG = 0.0;
    nitrogenTotalProfile.NH4_runoff0GG = 0.0;
    nitrogenTotalProfile.NH4_runoffGG = 0.0;
    nitrogenTotalProfile.humusGG = 0.0;
    nitrogenTotalProfile.litterGG = 0.0;

    carbonTotalProfile.humusGG = 0.0;
    carbonTotalProfile.litterGG = 0.0;
    carbonTotalProfile.min_humusGG = 0.0;
    carbonTotalProfile.min_litterGG = 0.0;
    carbonTotalProfile.litter_humusGG = 0.0;
    carbonTotalProfile.litter_litterGG = 0.0;
}


void Crit1DCarbonNitrogenProfile::humus_Initialize(Crit1DCase &myCase)
{
    const double cnRatio = (carbonNitrogenParameter.ratioHumusCN > EPSILON)
                           ? carbonNitrogenParameter.ratioHumusCN : ratio_CN_humus;

    for (size_t l = 0; l < myCase.soilLayers.size(); l++)
    {
        if (l != 0 && myCase.soilLayers[l].horizonPtr != nullptr)
        {
            myCase.carbonNitrogenLayers[l].C_humus = myCase.soilLayers[l].horizonPtr->bulkDensity * 1000000.0
                                                     * (myCase.soilLayers[l].horizonPtr->organicMatter / 100.0)
                                                     * 0.58 * myCase.soilLayers[l].thickness;
            myCase.carbonNitrogenLayers[l].N_humus = myCase.carbonNitrogenLayers[l].C_humus / cnRatio;
        }
        else
        {
            myCase.carbonNitrogenLayers[l].C_humus = 0.0;
            myCase.carbonNitrogenLayers[l].N_humus = 0.0;
        }

        myCase.carbonNitrogenLayers[l].C_denitr_humus = 0.0;
        myCase.carbonNitrogenLayers[l].C_litter_humus = 0.0;
        myCase.carbonNitrogenLayers[l].N_litter_humus = 0.0;
        myCase.carbonNitrogenLayers[l].C_min_humus = 0.0;
        myCase.carbonNitrogenLayers[l].N_min_humus = 0.0;
        myCase.carbonNitrogenLayers[l].ratio_CN_humus = cnRatio;
    }
}


void Crit1DCarbonNitrogenProfile::litter_Initialize(Crit1DCase &myCase)
{
    if (isEqual(litterIniC, NODATA))
        litterIniC = carbonNitrogenParameter.LITTERINI_C_DEFAULT;
    if (isEqual(litterIniN, NODATA))
        litterIniN = carbonNitrogenParameter.LITTERINI_N_DEFAULT;
    if (isEqual(litterIniDepth, NODATA))
        litterIniDepth = carbonNitrogenParameter.LITTERINI_DEPTH_DEFAULT;

    double targetDepth = std::max(litterIniDepth, 6.0) / 100.0;     // [cm] -> [m]
    if (myCase.mySoil.totalDepth > 0.0)
        targetDepth = std::min(targetDepth, myCase.mySoil.totalDepth);

    const size_t nrLayers = myCase.soilLayers.size();
    std::vector<double> activeThickness(nrLayers, 0.0);
    double sumThickness = 0.0;

    for (size_t l = 1; l < nrLayers; l++)
    {
        const double upperDepth = myCase.soilLayers[l].depth - myCase.soilLayers[l].thickness * 0.5;
        if (upperDepth < targetDepth)
        {
            activeThickness[l] = std::min(myCase.soilLayers[l].thickness, targetDepth - upperDepth);
            sumThickness += activeThickness[l];
        }
    }

    for (size_t l = 0; l < nrLayers; l++)
    {
        if (l > 0 && sumThickness > EPSILON && activeThickness[l] > 0.0)
        {
            const double layerRatio = activeThickness[l] / sumThickness;
            myCase.carbonNitrogenLayers[l].C_litter = (litterIniC / 10.0) * layerRatio;     // [kg ha-1] -> [g m-2]
            myCase.carbonNitrogenLayers[l].N_litter = (litterIniN / 10.0) * layerRatio;     // [kg ha-1] -> [g m-2]
        }
        else
        {
            myCase.carbonNitrogenLayers[l].C_litter = 0.0;
            myCase.carbonNitrogenLayers[l].N_litter = 0.0;
        }

        myCase.carbonNitrogenLayers[l].C_denitr_litter = 0.0;
        myCase.carbonNitrogenLayers[l].C_litter_litter = 0.0;
        myCase.carbonNitrogenLayers[l].N_min_litter = 0.0;
        myCase.carbonNitrogenLayers[l].C_min_litter = 0.0;
        myCase.carbonNitrogenLayers[l].ratio_CN_litter = 0.0;
    }
}


double Crit1DCarbonNitrogenProfile::updateTotalOfPartitioned(double mySoluteAds, double mySoluteSol) const
{
    return (mySoluteAds + mySoluteSol);
}


// partitioning of N (only NH4) between adsorbed and solute
void Crit1DCarbonNitrogenProfile::partitioning(Crit1DCase &myCase)
{
    nitrogenTotalProfile.NH4_adsorbedGG = 0.0;

    if (! myCase.carbonNitrogenLayers.empty())
    {
        myCase.carbonNitrogenLayers[0].N_NH4_Sol = myCase.carbonNitrogenLayers[0].N_NH4;
        myCase.carbonNitrogenLayers[0].N_NH4_Adsorbed = 0.0;
    }

    for (size_t l = 1; l < myCase.soilLayers.size(); l++)
    {
        if (myCase.soilLayers[l].thickness <= EPSILON || myCase.soilLayers[l].horizonPtr == nullptr)
            continue;

        const double myTheta = myCase.soilLayers[l].waterContent / (myCase.soilLayers[l].thickness * 1000.0);
        const double bulkDensity = myCase.soilLayers[l].horizonPtr->bulkDensity;
        const double denom = carbonNitrogenParameter.Kd_NH4 * bulkDensity + myTheta;

        if (denom <= EPSILON)
        {
            myCase.carbonNitrogenLayers[l].N_NH4_Sol = 0.0;
            myCase.carbonNitrogenLayers[l].N_NH4_Adsorbed = myCase.carbonNitrogenLayers[l].N_NH4;
            nitrogenTotalProfile.NH4_adsorbedGG += myCase.carbonNitrogenLayers[l].N_NH4_Adsorbed;
            continue;
        }

        const double N_NH4_g_dm3 = convertToGramsPerM3(myCase.carbonNitrogenLayers[l].N_NH4, myCase.soilLayers[l]) / 1000.0;
        const double N_NH4_sol_g_l = N_NH4_g_dm3 / denom;

        myCase.carbonNitrogenLayers[l].N_NH4_Sol = N_NH4_sol_g_l * myCase.soilLayers[l].thickness * myTheta * 1000.0;

        const double N_NH4_ads_g_kg = carbonNitrogenParameter.Kd_NH4 * N_NH4_sol_g_l;
        const double N_NH4_ads_g_m3 = N_NH4_ads_g_kg * bulkDensity * 1000.0;
        myCase.carbonNitrogenLayers[l].N_NH4_Adsorbed = N_NH4_ads_g_m3 * myCase.soilLayers[l].thickness;

        nitrogenTotalProfile.NH4_adsorbedGG += myCase.carbonNitrogenLayers[l].N_NH4_Adsorbed;
    }
}


void Crit1DCarbonNitrogenProfile::N_InitializeVariables(Crit1DCase &myCase)
{
    myCase.carbonNitrogenLayers.resize(myCase.soilLayers.size());

    const double nitrogenPerCm = 0.05;          // [g m-2 cm-1]

    for (size_t l = 0; l < myCase.soilLayers.size(); l++)
    {
        if (l == 0)
        {
            myCase.carbonNitrogenLayers[l].N_NO3 = 0.0;
            myCase.carbonNitrogenLayers[l].N_NH4 = 0.0;
        }
        else
        {
            myCase.carbonNitrogenLayers[l].N_NO3 = 100.0 * myCase.soilLayers[l].thickness * nitrogenPerCm;
            myCase.carbonNitrogenLayers[l].N_NH4 = 100.0 * myCase.soilLayers[l].thickness * nitrogenPerCm;
        }

        myCase.carbonNitrogenLayers[l].N_NH4_Adsorbed = 0.0;
        myCase.carbonNitrogenLayers[l].N_NH4_Sol = 0.0;
        myCase.carbonNitrogenLayers[l].N_urea = 0.0;
        myCase.carbonNitrogenLayers[l].N_nitrif = 0.0;
        myCase.carbonNitrogenLayers[l].N_imm_l_NH4 = 0.0;
        myCase.carbonNitrogenLayers[l].N_imm_l_NO3 = 0.0;
        myCase.carbonNitrogenLayers[l].N_NO3_runoff = 0.0;
        myCase.carbonNitrogenLayers[l].N_NO3_uptake = 0.0;
        myCase.carbonNitrogenLayers[l].N_Urea_Hydr = 0.0;
        myCase.carbonNitrogenLayers[l].N_denitr = 0.0;
        myCase.carbonNitrogenLayers[l].N_NH4_runoff = 0.0;
        myCase.carbonNitrogenLayers[l].N_NH4_uptake = 0.0;
        myCase.carbonNitrogenLayers[l].N_vol = 0.0;
    }

    humus_Initialize(myCase);
    litter_Initialize(myCase);
    partitioning(myCase);

    nitrogenTotalProfile.profileNH4 = 0.0;
    nitrogenTotalProfile.profileNO3 = 0.0;
    for (size_t l = 0; l < myCase.soilLayers.size(); l++)
    {
        nitrogenTotalProfile.profileNO3 += myCase.carbonNitrogenLayers[l].N_NO3;
        nitrogenTotalProfile.profileNH4 += myCase.carbonNitrogenLayers[l].N_NH4;
    }

    N_Reset();
    _hasPendingFertilization = false;
}


void Crit1DCarbonNitrogenProfile::chemicalTransformations(Crit1DCase &myCase, const Crit3DDate &myDate)
{
    // revision from LEACHM - concentrations in [g m-3] (= [mg dm-3])
    const double adjustFactor = 0.08;   // factor to extend immobilization and slow the rate

    bool hasValidTemperature = false;
    double dailyAirTemp = baseTemperature;
    if (useTemperatureCorrection && myCase.meteoPoint.existDailyData(myDate))
    {
        const double tmin = double(myCase.meteoPoint.getMeteoPointValueD(myDate, dailyAirTemperatureMin));
        const double tmax = double(myCase.meteoPoint.getMeteoPointValueD(myDate, dailyAirTemperatureMax));
        if (! isEqual(tmin, NODATA) && ! isEqual(tmax, NODATA))
        {
            dailyAirTemp = 0.5 * (tmin + tmax);
            hasValidTemperature = true;
        }
    }

    for (unsigned int l = 1; l < unsigned(myCase.soilLayers.size()); l++)
    {
        const double thickness = myCase.soilLayers[l].thickness;
        if (thickness <= EPSILON)
            continue;

        // correction factors for temperature and soil moisture
        myCase.carbonNitrogenLayers[l].temperatureCorrectionFactor =
            computeTemperatureCorrectionFactor(hasValidTemperature, dailyAirTemp, baseTemperature);
        myCase.carbonNitrogenLayers[l].waterCorrecctionFactor = computeWaterCorrectionFactor(l, myCase);

        // compute layer transformation rates
        computeLayerRates(l, myCase);

        // convert to concentration [g m-3]
        const double myLitterC = convertToGramsPerM3(myCase.carbonNitrogenLayers[l].C_litter, myCase.soilLayers[l]);
        const double myHumusC = convertToGramsPerM3(myCase.carbonNitrogenLayers[l].C_humus, myCase.soilLayers[l]);
        const double myLitterN = convertToGramsPerM3(myCase.carbonNitrogenLayers[l].N_litter, myCase.soilLayers[l]);
        const double myHumusN = convertToGramsPerM3(myCase.carbonNitrogenLayers[l].N_humus, myCase.soilLayers[l]);

        const double myTotalC = myLitterC + myHumusC;
        const double myN_NO3 = convertToGramsPerM3(myCase.carbonNitrogenLayers[l].N_NO3, myCase.soilLayers[l]);
        const double myN_NH4 = convertToGramsPerM3(myCase.carbonNitrogenLayers[l].N_NH4, myCase.soilLayers[l]);

        double NH4_ratio = 0.0;
        double NO3_ratio = 0.0;
        if ((myN_NH4 + myN_NO3) > EPSILON)
        {
            NH4_ratio = myN_NH4 / (myN_NH4 + myN_NO3);
            NO3_ratio = 1.0 - NH4_ratio;
        }

        // ---------------- CARBON TRANSFORMATIONS ----------------
        // i) Carbon equivalent to N removed by denitrification (capped at 10% of total C)
        double CCDEN = std::max(0.0, myN_NO3 * (1.0 - std::exp(-actualRate.N_denitrification))) * (72.0 / 56.0);
        CCDEN = std::min(CCDEN, 0.1 * myTotalC);

        // ii) Litter transformation
        double CCLH = std::max(0.0, myLitterC * (1.0 - std::exp(-actualRate.C_litterToHumus)));
        double CCLI = std::max(0.0, myLitterC * (1.0 - std::exp(-actualRate.C_litterToBiomass)));
        double CCLCO2 = std::max(0.0, myLitterC * (1.0 - std::exp(-actualRate.C_litterToCO2)));

        // guard against total litter C depletion exceeding available litter C
        const double potentialLitterDecomp = CCLH + CCLI + CCLCO2;
        if (potentialLitterDecomp > myLitterC && potentialLitterDecomp > EPSILON)
        {
            const double scaleC = myLitterC / potentialLitterDecomp;
            CCLH *= scaleC;
            CCLI *= scaleC;
            CCLCO2 *= scaleC;
        }

        // nitrogen immobilization check
        double CLIMX = 1.0;
        double CLIMM = 0.0;
        double CNHL = 0.0;
        double CNOL = 0.0;

        if (actualRate.N_litterImm > 0.0)
        {
            CLIMM = actualRate.N_litterImm * (CCLI + CCLH + CCLCO2);
            if (CLIMM > EPSILON)
            {
                CLIMX = std::min(1.0, (adjustFactor * (myN_NO3 + myN_NH4)) / CLIMM);
            }
            if (CLIMX < 1.0)
            {
                CCLH *= CLIMX;
                CCLI *= CLIMX;
                CCLCO2 *= CLIMX;
            }
            CNHL = CLIMM * CLIMX * NH4_ratio;
            CNOL = CLIMM * CLIMX * NO3_ratio;
        }

        double CCLDN = (myTotalC > EPSILON) ? (CCDEN * myLitterC / myTotalC) : 0.0;
        if (CCLH + CCLCO2 + CCLDN > myLitterC)
        {
            CCLDN = std::max(0.0, myLitterC - (CCLH + CCLCO2));
        }

        // iii) Humus transformations (consistent first-order exponential kinetics for both C and N)
        const double humusDecayFraction = 1.0 - std::exp(-actualRate.C_humusMin);
        double CCHCO2 = std::max(0.0, myHumusC * humusDecayFraction);
        double CCHDN = (myTotalC > EPSILON) ? (CCDEN * myHumusC / myTotalC) : 0.0;
        if (CCHCO2 + CCHDN > myHumusC)
        {
            CCHDN = std::max(0.0, myHumusC - CCHCO2);
        }

        // recompute actual CCDEN after C availability caps
        CCDEN = CCLDN + CCHDN;

        // ---------------- NITROGEN TRANSFORMATIONS ----------------
        // i) Urea hydrolysis
        const double myN_urea = convertToGramsPerM3(myCase.carbonNitrogenLayers[l].N_urea, myCase.soilLayers[l]);
        const double CURNH = std::max(0.0, myN_urea * (1.0 - std::exp(-actualRate.ureaHydr)));

        // ii) Ammonium volatilization (top 5 cm of soil)
        double CNHGAS = 0.0;
        if ((myCase.soilLayers[l].depth - thickness * 0.5) < 0.05)
        {
            const double myN_NH4_sol = convertToGramsPerM3(myCase.carbonNitrogenLayers[l].N_NH4_Sol, myCase.soilLayers[l]);
            const double volFraction = std::min(0.5, 1.0 - std::exp(-carbonNitrogenParameter.rate_N_NH4_volatilization));
            CNHGAS = std::max(0.0, myN_NH4_sol * volFraction);
        }

        // iii) Nitrification
        double CNHNO = 0.0;
        if (carbonNitrogenParameter.limRatio_nitr > EPSILON)
        {
            CNHNO = std::max(0.0, myN_NH4 - myN_NO3 / carbonNitrogenParameter.limRatio_nitr)
                    * (1.0 - std::exp(-actualRate.N_nitrification));
        }

        // iv) Mineralization
        const double CHNH = std::max(0.0, myHumusN * humusDecayFraction);
        double CLNH = actualRate.N_litterMin * (CCLH + CCLCO2 + CCLI);

        const double cnHumus = (ratio_CN_humus > EPSILON) ? ratio_CN_humus : 12.0;
        double CLH = CCLH / cnHumus;

        // guard against litter N depletion exceeding available litter N
        if (CLH + CLNH > myLitterN && (CLH + CLNH) > EPSILON)
        {
            const double scaleLitterN = myLitterN / (CLH + CLNH);
            CLH *= scaleLitterN;
            CLNH *= scaleLitterN;
        }

        // NH4 mass balance & sink scaling
        double USENH4 = convertToGramsPerM3(myCase.carbonNitrogenLayers[l].N_NH4_uptake, myCase.soilLayers[l]);
        const double N_NH4_source = CHNH + CLNH + CURNH;
        const double totalNH4Sinks = CNHNO + CNHL + CNHGAS + USENH4;
        const double availNH4 = myN_NH4 + N_NH4_source;

        if (totalNH4Sinks > availNH4 && totalNH4Sinks > EPSILON)
        {
            const double factor = std::max(0.0, availNH4 / totalNH4Sinks);
            CNHNO *= factor;
            CNHL *= factor;
            CNHGAS *= factor;
            USENH4 *= factor;
        }
        const double N_NH4_netSink = N_NH4_source - (CNHNO + CNHL + CNHGAS + USENH4);

        // NO3 mass balance & sink scaling
        double USENO3 = convertToGramsPerM3(myCase.carbonNitrogenLayers[l].N_NO3_uptake, myCase.soilLayers[l]);
        double CNON = CCDEN * (56.0 / 72.0);
        const double N_NO3_source = CNHNO;
        const double totalNO3Sinks = CNOL + USENO3 + CNON;
        const double availNO3 = myN_NO3 + N_NO3_source;

        if (totalNO3Sinks > availNO3 && totalNO3Sinks > EPSILON)
        {
            const double factor = std::max(0.0, availNO3 / totalNO3Sinks);
            CNOL *= factor;
            CNON *= factor;
            USENO3 *= factor;

            // keep denitrification C consumption consistent if CNON was scaled down
            CCLDN *= factor;
            CCHDN *= factor;
        }
        const double N_NO3_netSink = N_NO3_source - (CNOL + USENO3 + CNON);

        // Organic pools net sink/source
        const double litterCNetSink = -(CCLH + CCLCO2 + CCLDN);
        const double humusCNetSink = CCLH - (CCHDN + CCHCO2);
        const double litterNNetSink = (CNHL + CNOL) - (CLH + CLNH);
        const double humusNNetSink = CLH - CHNH;

        // ---------------- CONVERT BACK TO [g m-2] ----------------
        myCase.carbonNitrogenLayers[l].N_NO3_uptake = USENO3 * thickness;
        myCase.carbonNitrogenLayers[l].N_NH4_uptake = USENH4 * thickness;
        myCase.carbonNitrogenLayers[l].N_min_litter = CLNH * thickness;
        myCase.carbonNitrogenLayers[l].N_imm_l_NH4 = CNHL * thickness;
        myCase.carbonNitrogenLayers[l].N_imm_l_NO3 = CNOL * thickness;
        myCase.carbonNitrogenLayers[l].N_min_humus = CHNH * thickness;
        myCase.carbonNitrogenLayers[l].N_litter_humus = CLH * thickness;
        myCase.carbonNitrogenLayers[l].N_vol = CNHGAS * thickness;
        myCase.carbonNitrogenLayers[l].N_denitr = CNON * thickness;
        myCase.carbonNitrogenLayers[l].N_nitrif = CNHNO * thickness;
        myCase.carbonNitrogenLayers[l].N_Urea_Hydr = CURNH * thickness;

        myCase.carbonNitrogenLayers[l].C_litter_humus = CCLH * thickness;
        myCase.carbonNitrogenLayers[l].C_litter_litter = CCLI * thickness;
        myCase.carbonNitrogenLayers[l].C_min_litter = CCLCO2 * thickness;
        myCase.carbonNitrogenLayers[l].C_min_humus = CCHCO2 * thickness;
        myCase.carbonNitrogenLayers[l].C_denitr_humus = CCHDN * thickness;
        myCase.carbonNitrogenLayers[l].C_denitr_litter = CCLDN * thickness;

        // ---------------- UPDATE STATE VARIABLES ----------------
        myCase.carbonNitrogenLayers[l].N_NH4 = std::max(0.0, myCase.carbonNitrogenLayers[l].N_NH4 + N_NH4_netSink * thickness);
        myCase.carbonNitrogenLayers[l].N_NO3 = std::max(0.0, myCase.carbonNitrogenLayers[l].N_NO3 + N_NO3_netSink * thickness);
        myCase.carbonNitrogenLayers[l].C_litter = std::max(0.0, myCase.carbonNitrogenLayers[l].C_litter + litterCNetSink * thickness);
        myCase.carbonNitrogenLayers[l].C_humus = std::max(0.0, myCase.carbonNitrogenLayers[l].C_humus + humusCNetSink * thickness);
        myCase.carbonNitrogenLayers[l].N_litter = std::max(0.0, myCase.carbonNitrogenLayers[l].N_litter + litterNNetSink * thickness);
        myCase.carbonNitrogenLayers[l].N_humus = std::max(0.0, myCase.carbonNitrogenLayers[l].N_humus + humusNNetSink * thickness);
        myCase.carbonNitrogenLayers[l].N_urea = std::max(0.0, myCase.carbonNitrogenLayers[l].N_urea - myCase.carbonNitrogenLayers[l].N_Urea_Hydr);

        // ---------------- ACCUMULATE PROFILE TOTALS ----------------
        nitrogenTotalProfile.humusGG += myCase.carbonNitrogenLayers[l].N_humus;
        nitrogenTotalProfile.litterGG += myCase.carbonNitrogenLayers[l].N_litter;
        nitrogenTotalProfile.litter_humusGG += myCase.carbonNitrogenLayers[l].N_litter_humus;
        nitrogenTotalProfile.min_humusGG += myCase.carbonNitrogenLayers[l].N_min_humus;
        nitrogenTotalProfile.min_litterGG += myCase.carbonNitrogenLayers[l].N_min_litter;
        nitrogenTotalProfile.imm_l_NH4GG += myCase.carbonNitrogenLayers[l].N_imm_l_NH4;
        nitrogenTotalProfile.imm_l_NO3GG += myCase.carbonNitrogenLayers[l].N_imm_l_NO3;
        nitrogenTotalProfile.NO3_uptakeGG += myCase.carbonNitrogenLayers[l].N_NO3_uptake;
        nitrogenTotalProfile.NH4_uptakeGG += myCase.carbonNitrogenLayers[l].N_NH4_uptake;
        nitrogenTotalProfile.NH4_volGG += myCase.carbonNitrogenLayers[l].N_vol;
        nitrogenTotalProfile.nitrifGG += myCase.carbonNitrogenLayers[l].N_nitrif;
        nitrogenTotalProfile.urea_hydrGG += myCase.carbonNitrogenLayers[l].N_Urea_Hydr;
        nitrogenTotalProfile.denitrGG += myCase.carbonNitrogenLayers[l].N_denitr;

        carbonTotalProfile.humusGG += myCase.carbonNitrogenLayers[l].C_humus;
        carbonTotalProfile.min_humusGG += myCase.carbonNitrogenLayers[l].C_min_humus;
        carbonTotalProfile.litter_humusGG += myCase.carbonNitrogenLayers[l].C_litter_humus;
        carbonTotalProfile.litter_litterGG += myCase.carbonNitrogenLayers[l].C_litter_litter;
        carbonTotalProfile.min_litterGG += myCase.carbonNitrogenLayers[l].C_min_litter;
        carbonTotalProfile.litterGG += myCase.carbonNitrogenLayers[l].C_litter;
    }

    updateNCrop(myCase.crop);
}


void Crit1DCarbonNitrogenProfile::N_Fertilization(Crit1DCase &myCase,
                                                  Crit3DFertilizerProperties fertilizerProperties)
{
    if (myCase.soilLayers.size() < 2)
        return;

    if (! _hasPendingFertilization)
    {
        N_Reset();
        _hasPendingFertilization = true;
    }

    // total applied N [kg ha-1]
    double N_totalQuantity = (fertilizerProperties.quantity / 100.0) * fertilizerProperties.N_content;
    if (N_totalQuantity <= 0.0)
        return;

    // immediate volatilization loss for surface/incorporated urea (20%)
    if (fertilizerProperties.ID_FERTILIZER == FERTILIZER_UREA)
    {
        N_totalQuantity *= 0.8;
    }

    // minimum application depth = 10 cm
    if (fertilizerProperties.fertilizerDepth < 10.0)
    {
        fertilizerProperties.fertilizerDepth = 10.0;
    }

    // limit application depth to actual soil depth [cm]
    const double maxSoilDepthCm = myCase.mySoil.totalDepth * 100.0;
    const double effectiveDepthCm = (maxSoilDepthCm > 0.0)
                                    ? std::min(double(fertilizerProperties.fertilizerDepth), maxSoilDepthCm)
                                    : double(fertilizerProperties.fertilizerDepth);
    if (effectiveDepthCm <= EPSILON)
        return;

    const double quantityNcm = N_totalQuantity / effectiveDepthCm;
    std::vector<double> quantityN(myCase.soilLayers.size(), 0.0);
    size_t lastFertLayer = 0;

    for (size_t l = 1; l < myCase.soilLayers.size(); l++)
    {
        if (N_totalQuantity <= EPSILON)
            break;

        double layerDose = quantityNcm * (myCase.soilLayers[l].thickness * 100.0);
        layerDose = std::min(layerDose, N_totalQuantity);

        N_totalQuantity -= layerDose;
        quantityN[l] = layerDose / 10.0;                // [kg ha-1] -> [g m-2]
        lastFertLayer = l;
    }

    // if soil layers did not absorb the full amount due to rounding, assign remainder to last layer
    if (N_totalQuantity > EPSILON && lastFertLayer >= 1)
    {
        quantityN[lastFertLayer] += N_totalQuantity / 10.0;
    }

    for (size_t l = 1; l <= lastFertLayer; l++)
    {
        const double nNO3 = quantityN[l] * (fertilizerProperties.N_NO3_percentage / 100.0);
        const double nNH4 = quantityN[l] * (fertilizerProperties.N_NH4_percentage / 100.0);
        const double nOrg = quantityN[l] * (fertilizerProperties.N_org_percentage / 100.0);

        if (fertilizerProperties.ID_FERTILIZER == FERTILIZER_UREA)
        {
            const double ureaPct = std::max(0.0, 100.0 - (fertilizerProperties.N_NO3_percentage
                                                          + fertilizerProperties.N_NH4_percentage
                                                          + fertilizerProperties.N_org_percentage));
            myCase.carbonNitrogenLayers[l].N_urea += quantityN[l] * (ureaPct / 100.0);
        }

        nitrogenTotalProfile.NO3_fertGG += nNO3;
        nitrogenTotalProfile.NH4_fertGG += nNH4;

        myCase.carbonNitrogenLayers[l].N_NO3 += nNO3;
        myCase.carbonNitrogenLayers[l].N_NH4 += nNH4;
        myCase.carbonNitrogenLayers[l].N_litter += nOrg;
        myCase.carbonNitrogenLayers[l].C_litter += nOrg * fertilizerProperties.C_N_ratio;
    }

    partitioning(myCase);
}


// --------------------------- MAIN NITROGEN FUNCTION ----------------------------------------
void Crit1DCarbonNitrogenProfile::N_main(double precGG, Crit1DCase &myCase, const Crit3DDate &myDate)
{
    if (myCase.soilLayers.size() < 2)
        return;

    if (myCase.carbonNitrogenLayers.size() != myCase.soilLayers.size())
    {
        myCase.carbonNitrogenLayers.resize(myCase.soilLayers.size());
    }

    if (! _hasPendingFertilization)
    {
        N_Reset();
    }
    _hasPendingFertilization = false;

    nitrogenTotalProfile.NH4_adsorbedBeforeGG = nitrogenTotalProfile.NH4_adsorbedGG;

    // wet atmospheric deposition: 0.00075 [g m-2 mm-1] each for N-NO3 and N-NH4 (assigned to top soil layer)
    if (precGG > 0.0)
    {
        nitrogenTotalProfile.prec_NO3GG = 0.00075 * precGG;
        nitrogenTotalProfile.prec_NH4GG = 0.00075 * precGG;
        myCase.carbonNitrogenLayers[1].N_NO3 += nitrogenTotalProfile.prec_NO3GG;
        myCase.carbonNitrogenLayers[1].N_NH4 += nitrogenTotalProfile.prec_NH4GG;
        partitioning(myCase);
    }

    // root nitrogen uptake demand & layer partitioning
    N_Uptake(myCase);

    const int currentDOY = getDoyFromDate(myDate);
    if (isValidManagementDate(date_N_plough) && currentDOY == getDoyFromDate(date_N_plough))
    {
        N_plough(myCase);
    }

    // organic matter cycle and mineral nitrogen transformations
    chemicalTransformations(myCase, myDate);
    partitioning(myCase);

    // harvest check (after daily uptake and crop N update)
    if (isValidManagementDate(date_N_endCrop) && currentDOY == getDoyFromDate(date_N_endCrop))
    {
        N_harvest(myCase);
    }

    // vertical solute transport (advection / iterative dilution across the whole soil profile)
    const size_t nrLayers = myCase.soilLayers.size();
    const double pistonDepth = 0.0;
    std::vector<double> mySolute(nrLayers, 0.0);

    // 1) Nitrate transport
    for (size_t l = 0; l < nrLayers; l++)
        mySolute[l] = myCase.carbonNitrogenLayers[l].N_NO3;

    soluteFluxes(mySolute, flag.waterTableUpward, pistonDepth, &nitrogenTotalProfile.flux_NO3GG, myCase);

    for (size_t l = 0; l < nrLayers; l++)
        myCase.carbonNitrogenLayers[l].N_NO3 = mySolute[l];

    // 2) Dissolved ammonium transport
    for (size_t l = 0; l < nrLayers; l++)
        mySolute[l] = myCase.carbonNitrogenLayers[l].N_NH4_Sol;

    soluteFluxes(mySolute, flag.waterTableUpward, pistonDepth, &nitrogenTotalProfile.flux_NH4GG, myCase);

    for (size_t l = 0; l < nrLayers; l++)
    {
        myCase.carbonNitrogenLayers[l].N_NH4_Sol = mySolute[l];
        myCase.carbonNitrogenLayers[l].N_NH4 = updateTotalOfPartitioned(
            myCase.carbonNitrogenLayers[l].N_NH4_Adsorbed,
            myCase.carbonNitrogenLayers[l].N_NH4_Sol);
    }
    partitioning(myCase);

    // 3) Water table washing
    if (flag.waterTableWashing)
    {
        for (size_t l = 0; l < nrLayers; l++)
            mySolute[l] = myCase.carbonNitrogenLayers[l].N_NO3;

        leachingWaterTable(mySolute, &nitrogenTotalProfile.flux_NO3GG, myCase);

        for (size_t l = 0; l < nrLayers; l++)
            myCase.carbonNitrogenLayers[l].N_NO3 = mySolute[l];

        for (size_t l = 0; l < nrLayers; l++)
            mySolute[l] = myCase.carbonNitrogenLayers[l].N_NH4_Sol;

        leachingWaterTable(mySolute, &nitrogenTotalProfile.flux_NH4GG, myCase);

        for (size_t l = 0; l < nrLayers; l++)
        {
            myCase.carbonNitrogenLayers[l].N_NH4_Sol = mySolute[l];
            myCase.carbonNitrogenLayers[l].N_NH4 = updateTotalOfPartitioned(
                myCase.carbonNitrogenLayers[l].N_NH4_Adsorbed,
                myCase.carbonNitrogenLayers[l].N_NH4_Sol);
        }
        partitioning(myCase);
    }

    // 4) Surface runoff losses
    N_SurfaceRunoff(myCase);
    partitioning(myCase);

    // 5) Daily mass budgets
    NH4_Balance(myCase);
    NO3_Balance(myCase);
}


double Crit1DCarbonNitrogenProfile::computeWaterCorrectionFactor(unsigned int l, const Crit1DCase &myCase) const
{
    // LEACHM moisture response function
    constexpr double AOPT = 0.08;       // air-filled porosity at high end of optimum moisture
    constexpr double SCORR = 0.6;       // relative transformation rate at saturation

    const double denom = myCase.soilLayers[l].thickness * 1000.0;
    if (denom <= EPSILON)
        return 1.0;

    const double myTheta = myCase.soilLayers[l].waterContent / denom;
    const double myThetaWP = myCase.soilLayers[l].WP / denom;
    const double myThetaFC = myCase.soilLayers[l].FC / denom;
    const double myThetaSAT = myCase.soilLayers[l].SAT / denom;

    const double wMin = myThetaWP;
    const double wLow = myThetaFC;
    const double wHigh = std::max(wLow, myThetaSAT - AOPT);

    if (myTheta > wHigh && (myThetaSAT - wHigh) > EPSILON)
    {
        const double ratio = std::clamp((myThetaSAT - myTheta) / (myThetaSAT - wHigh), 0.0, 1.0);
        return SCORR + (1.0 - SCORR) * ratio;
    }
    else if (myTheta < wLow && (wLow - wMin) > EPSILON)
    {
        return std::clamp((std::max(myTheta, wMin) - wMin) / (wLow - wMin), 0.0, 1.0);
    }

    return 1.0;
}


double Crit1DCarbonNitrogenProfile::computeTemperatureCorrectionFactor(bool flagHeat,
                                                                       double layerSoilTemperature,
                                                                       double refTemperature) const
{
    if (! flagHeat || carbonNitrogenParameter.Q10 <= 0.0)
        return 1.0;

    // inhibit biological transformations in frozen soil
    if (layerSoilTemperature <= 0.0)
        return 0.0;

    return std::pow(carbonNitrogenParameter.Q10, (layerSoilTemperature - refTemperature) / 10.0);
}


void Crit1DCarbonNitrogenProfile::computeLayerRates(unsigned int l, Crit1DCase &myCase)
{
    myCase.carbonNitrogenLayers[l].ratio_CN_litter = CNRatio(
        myCase.carbonNitrogenLayers[l].C_litter,
        myCase.carbonNitrogenLayers[l].N_litter,
        flag.SOM);

    const double totalCorrectionFactor = myCase.carbonNitrogenLayers[l].temperatureCorrectionFactor
                                         * myCase.carbonNitrogenLayers[l].waterCorrecctionFactor;

    // Carbon rates
    actualRate.C_humusMin = carbonNitrogenParameter.rate_C_humusMin * totalCorrectionFactor;
    actualRate.C_litterToHumus = carbonNitrogenParameter.rate_C_litterMin * totalCorrectionFactor
                                 * (carbonNitrogenParameter.FE * carbonNitrogenParameter.FH);
    actualRate.C_litterToCO2 = carbonNitrogenParameter.rate_C_litterMin * totalCorrectionFactor
                               * (1.0 - carbonNitrogenParameter.FE);
    actualRate.C_litterToBiomass = carbonNitrogenParameter.rate_C_litterMin * totalCorrectionFactor
                                   * carbonNitrogenParameter.FE * (1.0 - carbonNitrogenParameter.FH);

    // Nitrogen mineralization / immobilization
    const double cnBiomass = (ratio_CN_biomass > EPSILON) ? ratio_CN_biomass : 12.0;
    const double cnLitter = myCase.carbonNitrogenLayers[l].ratio_CN_litter;

    if (cnLitter > EPSILON)
    {
        const double netMinRatio = (1.0 / cnLitter) - (carbonNitrogenParameter.FE / cnBiomass);
        actualRate.N_litterMin = std::max(0.0, netMinRatio);
        actualRate.N_litterImm = (myCase.carbonNitrogenLayers[l].N_litter > 0.0)
                                 ? -std::min(0.0, netMinRatio) : 0.0;
    }
    else
    {
        actualRate.N_litterMin = 0.0;
        actualRate.N_litterImm = 0.0;
    }

    // Nitrification
    actualRate.N_nitrification = carbonNitrogenParameter.rate_N_nitrification * totalCorrectionFactor;

    // Denitrification
    const double denom = myCase.soilLayers[l].thickness * 1000.0;
    const double thetaSAT = (denom > EPSILON) ? (myCase.soilLayers[l].SAT / denom) : 0.0;
    const double theta = (denom > EPSILON) ? (myCase.soilLayers[l].waterContent / denom) : 0.0;
    const double thetaDenitrThreshold = (1.0 - carbonNitrogenParameter.max_afp_denitr) * thetaSAT;

    double wCorr_Denitrification = 0.0;
    if ((thetaSAT - thetaDenitrThreshold) > EPSILON && theta > thetaDenitrThreshold)
    {
        const double satRatio = (theta - thetaDenitrThreshold) / (thetaSAT - thetaDenitrThreshold);
        wCorr_Denitrification = satRatio * satRatio;
    }

    const double conc_N_NO3 = std::max(0.0, convertToGramsPerLiter(myCase.carbonNitrogenLayers[l].N_NO3,
                                                                   myCase.soilLayers[l]) * 1000.0);
    const double michMenten = (conc_N_NO3 + carbonNitrogenParameter.constant_sat_denitr > EPSILON)
                              ? (conc_N_NO3 / (conc_N_NO3 + carbonNitrogenParameter.constant_sat_denitr))
                              : 0.0;

    actualRate.N_denitrification = carbonNitrogenParameter.rate_N_denitrification
                                   * myCase.carbonNitrogenLayers[l].temperatureCorrectionFactor
                                   * wCorr_Denitrification * michMenten;

    // Urea hydrolysis
    actualRate.ureaHydr = carbonNitrogenParameter.rate_urea_hydr * totalCorrectionFactor;
}


void Crit1DCarbonNitrogenProfile::N_Uptake(Crit1DCase &myCase)
{
    const size_t nrLayers = myCase.soilLayers.size();

    // always reset daily layer uptake before any early return
    for (size_t l = 0; l < nrLayers; l++)
    {
        myCase.carbonNitrogenLayers[l].N_NO3_uptake = 0.0;
        myCase.carbonNitrogenLayers[l].N_NH4_uptake = 0.0;
    }

    if (myCase.crop.LAI <= 0.0 || ! myCase.crop.isLiving)
        return;

    if (myCase.crop.degreeDays <= myCase.crop.degreeDaysEmergence)
        return;

    if (nitrogenTotalProfile.potentialDemandCum >= nitrogenTotalProfile.uptakable)
        return;

    N_Uptake_Potential(myCase);
    if (nitrogenTotalProfile.dailyDemand <= 0.0)
        return;

    nitrogenTotalProfile.uptakeMax = nitrogenTotalProfile.dailyDemand;

    if (myCase.output.dailyTranspiration <= 0.0
        || myCase.crop.getMaxTranspiration(myCase.output.dailyEt0) <= 0.0)
    {
        return;
    }

    if (myCase.crop.roots.firstRootLayer == NODATA || myCase.crop.roots.lastRootLayer == NODATA)
        return;

    const int firstLayer = std::max(1, myCase.crop.roots.firstRootLayer);
    const int lastLayer = std::min(int(nrLayers) - 1, myCase.crop.roots.lastRootLayer);
    if (firstLayer > lastLayer)
        return;

    std::vector<double> N_NO3_up_max(nrLayers, 0.0);
    std::vector<double> N_NH4_up_max(nrLayers, 0.0);
    double N_max_transp = 0.0;

    for (int l = firstLayer; l <= lastLayer; l++)
    {
        if (size_t(l) < myCase.crop.layerTranspiration.size() && myCase.crop.layerTranspiration[l] > 0.0)
        {
            const double wc = getReferenceWaterContent(myCase, size_t(l));
            N_NO3_up_max[l] = (myCase.carbonNitrogenLayers[l].N_NO3 / wc) * myCase.crop.layerTranspiration[l];
            N_NH4_up_max[l] = (myCase.carbonNitrogenLayers[l].N_NH4_Sol / wc) * myCase.crop.layerTranspiration[l];
        }
        N_max_transp += N_NO3_up_max[l] + N_NH4_up_max[l];
    }

    if (N_max_transp > EPSILON)
    {
        for (int l = firstLayer; l <= lastLayer; l++)
        {
            myCase.carbonNitrogenLayers[l].N_NO3_uptake = std::min(
                myCase.carbonNitrogenLayers[l].N_NO3,
                (N_NO3_up_max[l] / N_max_transp) * nitrogenTotalProfile.uptakeMax);

            // ammonium root uptake disabled (see San Prospero maize calibration, GA 2017)
            myCase.carbonNitrogenLayers[l].N_NH4_uptake = 0.0;
        }
    }
}


void Crit1DCarbonNitrogenProfile::N_Uptake_Potential(const Crit1DCase &myCase)
{
    nitrogenTotalProfile.dailyDemand = 0.0;

    if (myCase.crop.LAIpreviousDay <= 0.0)
        return;

    if (myCase.crop.degreeDays > (myCase.crop.degreeDaysIncrease + myCase.crop.degreeDaysEmergence))
        return;

    const double deltaLAI = std::max(0.0, myCase.crop.LAI - myCase.crop.LAIpreviousDay);
    nitrogenTotalProfile.dailyDemand = std::min(deltaLAI * maxRate_LAI_Ndemand, maxRate_LAI_Ndemand);
    nitrogenTotalProfile.potentialDemandCum += nitrogenTotalProfile.dailyDemand;
}


void Crit1DCarbonNitrogenProfile::N_SurfaceRunoff(Crit1DCase &myCase)
{
    if (myCase.soilLayers.size() < 2 || myCase.output.dailySurfaceRunoff <= 0.0)
        return;

    const double wc1 = getReferenceWaterContent(myCase, 1);

    nitrogenTotalProfile.NO3_runoff0GG = std::min(
        myCase.carbonNitrogenLayers[1].N_NO3,
        (myCase.carbonNitrogenLayers[1].N_NO3 / wc1) * myCase.output.dailySurfaceRunoff);

    nitrogenTotalProfile.NH4_runoff0GG = std::min(
        myCase.carbonNitrogenLayers[1].N_NH4_Sol,
        (myCase.carbonNitrogenLayers[1].N_NH4_Sol / wc1) * myCase.output.dailySurfaceRunoff);

    myCase.carbonNitrogenLayers[1].N_NO3 -= nitrogenTotalProfile.NO3_runoff0GG;
    myCase.carbonNitrogenLayers[1].N_NH4_Sol -= nitrogenTotalProfile.NH4_runoff0GG;
    myCase.carbonNitrogenLayers[1].N_NH4 = updateTotalOfPartitioned(
        myCase.carbonNitrogenLayers[1].N_NH4_Adsorbed,
        myCase.carbonNitrogenLayers[1].N_NH4_Sol);
}


double Crit1DCarbonNitrogenProfile::findPistonDepth(const Crit1DCase &myCase) const
{
    size_t l = 1;
    for (; l < myCase.soilLayers.size(); l++)
    {
        const double wc = getReferenceWaterContent(myCase, l);
        if (wc > myCase.soilLayers[l].FC)
        {
            if (myCase.soilLayers[l].flux < (wc - myCase.soilLayers[l].FC))
                break;
        }
        else
        {
            break;
        }
    }

    if (l >= myCase.soilLayers.size())
        return myCase.mySoil.totalDepth;

    return myCase.soilLayers[l].depth;
}


void Crit1DCarbonNitrogenProfile::soluteFluxes(std::vector<double> &mySolute, bool upwardFlag,
                                               double pistonDepth, double *leached,
                                               const Crit1DCase &myCase)
{
    if (myCase.soilLayers.size() < 2)
        return;

    const size_t nrLayers = myCase.soilLayers.size();
    const size_t lastLayer = nrLayers - 1;

    if (pistonDepth >= myCase.soilLayers[lastLayer].depth)
        return;

    size_t firstLayer = 1;
    while (firstLayer <= lastLayer && myCase.soilLayers[firstLayer].depth < pistonDepth)
    {
        firstLayer++;
    }
    if (firstLayer > lastLayer)
        return;

    const std::vector<double> waterFluxes = getInterLayerWaterFluxes(myCase);

    std::vector<double> u_temp(nrLayers, 0.0);
    double maxCourant = 0.0;
    for (size_t l = 1; l <= lastLayer; l++)
    {
        u_temp[l] = getReferenceWaterContent(myCase, l);
        const double totalLayerFlux = std::fabs(waterFluxes[l]) + std::fabs(waterFluxes[l - 1]);
        maxCourant = std::max(maxCourant, totalLayerFlux / std::max(u_temp[l], 1.0));
    }

    // adaptive sub-stepping (CFL <= 0.5) so wetting fronts can cross thin layers stably
    const unsigned int iterations = std::clamp(unsigned(std::ceil(maxCourant * 2.0)), 1u, 48u);

    std::vector<double> fSolute(nrLayers, 0.0);
    double totalLeached = 0.0;

    for (unsigned int iter = 0; iter < iterations; iter++)
    {
        std::fill(fSolute.begin(), fSolute.end(), 0.0);

        // 1) compute interface solute fluxes
        for (size_t l = firstLayer; l <= lastLayer; l++)
        {
            const double stepWaterFlux = waterFluxes[l] / double(iterations);

            if (stepWaterFlux > 0.0)
            {
                const double wc = std::max(u_temp[l], EPSILON);
                fSolute[l] = std::min(mySolute[l], (mySolute[l] / wc) * stepWaterFlux);
            }
            else if (upwardFlag && stepWaterFlux < 0.0 && l < lastLayer)
            {
                const double wcNext = std::max(u_temp[l + 1], EPSILON);
                const double upwardSolute = std::min(mySolute[l + 1],
                                                     (mySolute[l + 1] / wcNext) * (-stepWaterFlux));
                fSolute[l] = -upwardSolute;
            }
        }

        // 2) conservative mass and water mixing update
        for (size_t l = firstLayer; l <= lastLayer; l++)
        {
            const double stepFluxIn = (l > firstLayer) ? (waterFluxes[l - 1] / double(iterations))
                                                       : (waterFluxes[0] / double(iterations));
            const double stepFluxOut = waterFluxes[l] / double(iterations);

            mySolute[l] = std::max(0.0, mySolute[l] + fSolute[l - 1] - fSolute[l]);
            u_temp[l] = std::max(EPSILON, u_temp[l] + stepFluxIn - stepFluxOut);
        }

        totalLeached += fSolute[lastLayer];
    }

    *leached += totalLeached;
}


void Crit1DCarbonNitrogenProfile::leachingWaterTable(std::vector<double> &mySolute, double *leached,
                                                     const Crit1DCase &myCase)
{
    if (! myCase.unit.useWaterTableData
        || isEqual(myCase.output.dailyWaterTable, NODATA)
        || myCase.output.dailyWaterTable <= 0.0)
    {
        return;
    }

    for (size_t l = 1; l < myCase.soilLayers.size(); l++)
    {
        const double maxCapillaryRise = myCase.soilLayers[l].critical - myCase.soilLayers[l].waterContent;

        if (myCase.soilLayers[l].depth > myCase.output.dailyWaterTable)
        {
            *leached += mySolute[l];
            mySolute[l] = 0.0;
        }
        else if (maxCapillaryRise > EPSILON
                 && myCase.soilLayers[l].depth >= (myCase.output.dailyWaterTable - maxCapillaryRise))
        {
            const double fraction = std::clamp(
                (maxCapillaryRise - (myCase.output.dailyWaterTable - myCase.soilLayers[l].depth)) / maxCapillaryRise,
                0.0, 1.0);
            const double mySoluteLeachEdge = mySolute[l] * fraction;
            mySolute[l] -= mySoluteLeachEdge;
            *leached += mySoluteLeachEdge;
        }
    }
}


void Crit1DCarbonNitrogenProfile::NH4_Balance(const Crit1DCase &myCase)
{
    const double profileNH4PreviousDay = nitrogenTotalProfile.profileNH4;

    nitrogenTotalProfile.profileNH4 = 0.0;
    for (size_t i = 0; i < myCase.carbonNitrogenLayers.size(); i++)
    {
        nitrogenTotalProfile.profileNH4 += myCase.carbonNitrogenLayers[i].N_NH4;
    }

    nitrogenTotalProfile.balanceFinalNH4 =
        nitrogenTotalProfile.profileNH4 - profileNH4PreviousDay
        - nitrogenTotalProfile.NH4_fertGG - nitrogenTotalProfile.prec_NH4GG
        - nitrogenTotalProfile.min_humusGG - nitrogenTotalProfile.min_litterGG
        - nitrogenTotalProfile.urea_hydrGG
        + nitrogenTotalProfile.imm_l_NH4GG + nitrogenTotalProfile.NH4_volGG
        + nitrogenTotalProfile.nitrifGG + nitrogenTotalProfile.NH4_uptakeGG
        + nitrogenTotalProfile.NH4_runoff0GG + nitrogenTotalProfile.NH4_runoffGG
        + nitrogenTotalProfile.flux_NH4GG;
}


void Crit1DCarbonNitrogenProfile::NO3_Balance(const Crit1DCase &myCase)
{
    const double profileNO3PreviousDay = nitrogenTotalProfile.profileNO3;

    nitrogenTotalProfile.profileNO3 = 0.0;
    for (size_t i = 0; i < myCase.carbonNitrogenLayers.size(); i++)
    {
        nitrogenTotalProfile.profileNO3 += myCase.carbonNitrogenLayers[i].N_NO3;
    }

    nitrogenTotalProfile.balanceFinalNO3 =
        nitrogenTotalProfile.profileNO3 - profileNO3PreviousDay
        - nitrogenTotalProfile.NO3_fertGG - nitrogenTotalProfile.prec_NO3GG
        - nitrogenTotalProfile.nitrifGG
        + nitrogenTotalProfile.imm_l_NO3GG + nitrogenTotalProfile.denitrGG
        + nitrogenTotalProfile.NO3_uptakeGG + nitrogenTotalProfile.NO3_runoff0GG
        + nitrogenTotalProfile.NO3_runoffGG + nitrogenTotalProfile.flux_NO3GG;
}


void Crit1DCarbonNitrogenProfile::N_initializeCrop(bool noReset, Crit1DCase &myCase)
{
    nitrogenTotalProfile.cropToHarvest = 0.0;
    nitrogenTotalProfile.cropToResidues = 0.0;

    if (! noReset)
        nitrogenTotalProfile.roots = 0.0;

    if (nitrogenTotalProfile.uptakable <= 0.0)
        nitrogenTotalProfile.uptakable = 20.0;      // [g m-2] default fallback (= 200 kg ha-1)

    nitrogenTotalProfile.uptakeDeficit = 0.0;
    nitrogenTotalProfile.uptakeMax = 0.0;
    nitrogenTotalProfile.potentialDemandCum = 0.0;

    if (myCase.crop.type == TREE)
    {
        nitrogenTotalProfile.ratioHarvested = 0.4;  // fruits, pruning wood
        nitrogenTotalProfile.ratioResidues = 0.5;   // leaves
        nitrogenTotalProfile.ratioRoots = 0.1;      // roots, trunk, branches
    }
    else
    {
        // annual and perennial herbaceous crops
        nitrogenTotalProfile.ratioHarvested = 0.9;
        nitrogenTotalProfile.ratioResidues = 0.0;
        nitrogenTotalProfile.ratioRoots = 0.1;
    }

    if (myCase.crop.LAImax > EPSILON)
    {
        maxRate_LAI_Ndemand = std::max(0.0, (nitrogenTotalProfile.uptakable - nitrogenTotalProfile.roots)
                                            / myCase.crop.LAImax);
    }
    else
    {
        maxRate_LAI_Ndemand = 0.0;
    }
}


void Crit1DCarbonNitrogenProfile::N_harvest(Crit1DCase &myCase)
{
    if (myCase.crop.isBareSoil()
        || myCase.crop.roots.firstRootLayer == NODATA
        || myCase.crop.roots.lastRootLayer == NODATA
        || (myCase.crop.roots.firstRootLayer == 0 && myCase.crop.roots.lastRootLayer == 0))
    {
        return;
    }

    const int firstLayer = std::max(1, myCase.crop.roots.firstRootLayer);
    const int lastLayer = std::min(int(myCase.soilLayers.size()) - 1, myCase.crop.roots.lastRootLayer);
    if (firstLayer > lastLayer)
        return;

    double rootDensitySum = 0.0;
    for (int l = firstLayer; l <= lastLayer; l++)
    {
        if (size_t(l) < myCase.crop.roots.rootDensity.size()
            && ! isEqual(myCase.crop.roots.rootDensity[l], NODATA))
        {
            rootDensitySum += std::max(0.0, myCase.crop.roots.rootDensity[l]);
        }
    }

    const bool isAnnual = (myCase.crop.type == HERBACEOUS_ANNUAL
                           || myCase.crop.type == HORTICULTURAL
                           || myCase.crop.type == FALLOW_ANNUAL);
    const double rootReleaseFraction = isAnnual ? 1.0 : 0.5;

    if (rootDensitySum > EPSILON && nitrogenTotalProfile.roots > 0.0)
    {
        const double totalReleasedRootN = nitrogenTotalProfile.roots * rootReleaseFraction;
        for (int l = firstLayer; l <= lastLayer; l++)
        {
            const double dens = (size_t(l) < myCase.crop.roots.rootDensity.size()
                                 && ! isEqual(myCase.crop.roots.rootDensity[l], NODATA))
                                ? std::max(0.0, myCase.crop.roots.rootDensity[l]) : 0.0;
            const double N_toLitter = totalReleasedRootN * (dens / rootDensitySum);

            myCase.carbonNitrogenLayers[l].N_litter += N_toLitter;
            myCase.carbonNitrogenLayers[l].C_litter += carbonNitrogenParameter.CN_RATIO_NOTHARVESTED * N_toLitter;
        }
    }

    if (isAnnual)
    {
        nitrogenTotalProfile.cropToHarvest = 0.0;
        nitrogenTotalProfile.cropToResidues = 0.0;
        nitrogenTotalProfile.roots = 0.0;
    }
    else if (myCase.crop.type == TREE)
    {
        nitrogenTotalProfile.cropToHarvest = 0.0;
        nitrogenTotalProfile.roots *= 0.5;
    }
    else
    {
        // perennial herbaceous / grass / fallow
        nitrogenTotalProfile.cropToHarvest = 0.0;
        nitrogenTotalProfile.cropToResidues = 0.0;
        nitrogenTotalProfile.roots *= 0.5;
    }

    nitrogenTotalProfile.potentialDemandCum = 0.0;
}


void Crit1DCarbonNitrogenProfile::updateNCrop(const Crit3DCrop &crop)
{
    // leguminous crops satisfy N demand via symbiotic fixation
    const bool isLeguminous = (crop.name == "SOYBEAN"
                               || crop.name == "ALFALFA1Y"
                               || crop.name == "ALFALFA");

    const double assimilatedN = isLeguminous
                                ? nitrogenTotalProfile.dailyDemand
                                : (nitrogenTotalProfile.NH4_uptakeGG + nitrogenTotalProfile.NO3_uptakeGG);

    nitrogenTotalProfile.cropToHarvest += assimilatedN * nitrogenTotalProfile.ratioHarvested;
    nitrogenTotalProfile.cropToResidues += assimilatedN * nitrogenTotalProfile.ratioResidues;
    nitrogenTotalProfile.roots += assimilatedN * nitrogenTotalProfile.ratioRoots;
}


void Crit1DCarbonNitrogenProfile::N_plough(Crit1DCase &myCase)
{
    if (myCase.soilLayers.size() < 2)
        return;

    const double ploughDepth = myCase.getPloughedSoilDepth();
    if (ploughDepth <= EPSILON)
        return;

    double N_totLitter = nitrogenTotalProfile.cropToHarvest
                         + nitrogenTotalProfile.cropToResidues
                         + nitrogenTotalProfile.roots;
    double C_totLitter = N_totLitter * carbonNitrogenParameter.CN_RATIO_NOTHARVESTED;
    double N_totHumus = 0.0;
    double C_totHumus = 0.0;
    double N_totNO3 = 0.0;
    double N_totNH4 = 0.0;
    double N_totUrea = 0.0;
    double totalPloughedThickness = 0.0;

    size_t myLastLayer = 0;
    for (size_t l = 1; l < myCase.soilLayers.size(); l++)
    {
        const double lowerDepth = myCase.soilLayers[l].depth + myCase.soilLayers[l].thickness * 0.5;
        if (lowerDepth > ploughDepth && l > 1)
            break;

        N_totLitter += myCase.carbonNitrogenLayers[l].N_litter;
        C_totLitter += myCase.carbonNitrogenLayers[l].C_litter;
        N_totHumus += myCase.carbonNitrogenLayers[l].N_humus;
        C_totHumus += myCase.carbonNitrogenLayers[l].C_humus;
        N_totNO3 += myCase.carbonNitrogenLayers[l].N_NO3;
        N_totNH4 += myCase.carbonNitrogenLayers[l].N_NH4;
        N_totUrea += myCase.carbonNitrogenLayers[l].N_urea;

        totalPloughedThickness += myCase.soilLayers[l].thickness;
        myLastLayer = l;

        if (lowerDepth >= ploughDepth)
            break;
    }

    if (myLastLayer == 0 || totalPloughedThickness <= EPSILON)
        return;

    for (size_t l = 1; l <= myLastLayer; l++)
    {
        const double depthRatio = myCase.soilLayers[l].thickness / totalPloughedThickness;
        myCase.carbonNitrogenLayers[l].N_litter = N_totLitter * depthRatio;
        myCase.carbonNitrogenLayers[l].C_litter = C_totLitter * depthRatio;
        myCase.carbonNitrogenLayers[l].N_humus = N_totHumus * depthRatio;
        myCase.carbonNitrogenLayers[l].C_humus = C_totHumus * depthRatio;
        myCase.carbonNitrogenLayers[l].N_NO3 = N_totNO3 * depthRatio;
        myCase.carbonNitrogenLayers[l].N_NH4 = N_totNH4 * depthRatio;
        myCase.carbonNitrogenLayers[l].N_urea = N_totUrea * depthRatio;
    }

    partitioning(myCase);

    nitrogenTotalProfile.cropToHarvest = 0.0;
    nitrogenTotalProfile.cropToResidues = 0.0;
    nitrogenTotalProfile.roots = 0.0;
}


void Crit1DCarbonNitrogenProfile::NFromCropSenescence(double myDays, double coeffB, Crit1DCase &myCase)
{
    if (myCase.soilLayers.size() < 2 || nitrogenTotalProfile.cropToResidues <= 0.0 || myDays <= 0.0)
        return;

    constexpr double LENGTH_SENESCENCE = 20.0;
    double ratioSenescence = 0.0;

    if (std::fabs(coeffB) < EPSILON)
    {
        ratioSenescence = 1.0 / LENGTH_SENESCENCE;
    }
    else
    {
        const double denom = std::exp(coeffB * LENGTH_SENESCENCE) - 1.0;
        if (std::fabs(denom) > EPSILON)
        {
            ratioSenescence = std::exp(coeffB * myDays) * (1.0 - std::exp(-coeffB)) / denom;
        }
    }

    ratioSenescence = std::clamp(ratioSenescence, 0.0, 1.0);
    const double deltaN = std::min(nitrogenTotalProfile.cropToResidues,
                                   nitrogenTotalProfile.cropToResidues * ratioSenescence);

    myCase.carbonNitrogenLayers[1].N_litter += deltaN;
    myCase.carbonNitrogenLayers[1].C_litter += deltaN * carbonNitrogenParameter.CN_RATIO_NOTHARVESTED;
    nitrogenTotalProfile.cropToResidues -= deltaN;
}

