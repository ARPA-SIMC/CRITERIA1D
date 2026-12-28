#ifndef CARBON_NITROGEN_MODEL_H
#define CARBON_NITROGEN_MODEL_H

#include <vector>
#include "crit3dDate.h"
#include "carbonNitrogen.h"
#include "criteria1DCase.h"

class Crit1DCarbonNitrogenProfile
{
public:
    Crit1DCarbonNitrogenProfile();

    Crit3DCarbonNitrogenSettings carbonNitrogenParameter;
    TactualRate actualRate;

    // fixed C/N ratios [-]
    double ratio_CN_humus;
    double ratio_CN_biomass;

    // initial litter parameters
    double litterIniC;                  // [kg ha-1] initial litter carbon
    double litterIniN;                  // [kg ha-1] initial litter nitrogen
    double litterIniDepth;              // [cm] initial litter depth

    // simulation flags
    TFlag flag;
    bool useTemperatureCorrection;
    double baseTemperature;             // [degC] reference temperature for Q10

    // scheduled management dates
    Crit3DDate date_N_endCrop;
    Crit3DDate date_N_plough;

    void N_InitializeVariables(Crit1DCase &myCase);
    void N_initializeCrop(bool noReset, Crit1DCase &myCase);

    void N_main(double precGG, Crit1DCase &myCase, const Crit3DDate &myDate);

    void N_Fertilization(Crit1DCase &myCase, Crit3DFertilizerProperties fertilizerProperties);
    void N_harvest(Crit1DCase &myCase);
    void N_plough(Crit1DCase &myCase);
    void NFromCropSenescence(double myDays, double coeffB, Crit1DCase &myCase);

    const TNitrogenTotalProfile& getNitrogenTotalProfile() const { return nitrogenTotalProfile; }
    const TCarbonTotalProfile& getCarbonTotalProfile() const { return carbonTotalProfile; }

private:
    double maxRate_LAI_Ndemand;         // [g m-2 d-1 LAI-1] maximum demand per unit LAI increment
    bool _hasPendingFertilization;

    TNitrogenTotalProfile nitrogenTotalProfile;
    TCarbonTotalProfile carbonTotalProfile;

    void N_Initialize();
    void N_Reset();

    void humus_Initialize(Crit1DCase &myCase);
    void litter_Initialize(Crit1DCase &myCase);

    double updateTotalOfPartitioned(double mySoluteAds, double mySoluteSol) const;
    void partitioning(Crit1DCase &myCase);

    void chemicalTransformations(Crit1DCase &myCase, const Crit3DDate &myDate);
    double computeWaterCorrectionFactor(unsigned int l, const Crit1DCase &myCase) const;
    double computeTemperatureCorrectionFactor(bool flagHeat, double layerSoilTemperature,
                                              double refTemperature) const;
    void computeLayerRates(unsigned int l, Crit1DCase &myCase);

    void N_Uptake(Crit1DCase &myCase);
    void N_Uptake_Potential(const Crit1DCase &myCase);
    void updateNCrop(const Crit3DCrop &crop);

    void N_SurfaceRunoff(Crit1DCase &myCase);

    double findPistonDepth(const Crit1DCase &myCase) const;
    void soluteFluxes(std::vector<double> &mySolute, bool upwardFlag,
                      double pistonDepth, double *leached, const Crit1DCase &myCase);
    void leachingWaterTable(std::vector<double> &mySolute, double *leached,
                            const Crit1DCase &myCase);

    void NH4_Balance(const Crit1DCase &myCase);
    void NO3_Balance(const Crit1DCase &myCase);
};

#endif // CARBON_NITROGEN_MODEL_H
