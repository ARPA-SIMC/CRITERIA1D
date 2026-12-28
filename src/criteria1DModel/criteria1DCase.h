#ifndef CRITERIA1DCASE_H
#define CRITERIA1DCASE_H

    #ifndef SOIL_H
        #include "soil.h"
    #endif
    #ifndef CARBON_NITROGEN_H
        #include "carbonNitrogen.h"
    #endif
    #ifndef CROP_H
        #include "crop.h"
    #endif
    #ifndef METEOPOINT_H
        #include "meteoPoint.h"
    #endif
    #ifndef COMPUTATIONUNITSDB_H
        #include "computationUnitsDb.h"
    #endif
    #ifndef WATERTABLEDB_H
        #include "waterTableDb.h"
    #endif

    #include <QString>
    #include <vector>

    /*!
    * \brief daily output of Criteria1D
    * \note all variables are in [mm] (except dailyWaterTable [m])
    */
    class Crit1DOutput
    {
    public:
        double dailyPrec;
        double dailySurfaceRunoff;
        double dailySoilWaterContent;
        double dailySurfaceWaterContent;
        double dailyLateralDrainage;
        double dailyDrainage;
        double dailyIrrigation;
        double dailyEt0;
        double dailyMaxEvaporation;
        double dailyEvaporation;
        double dailyMaxTranspiration;
        double dailyTranspiration;
        double dailyTranspiration_onlyStress;
        double dailyTranspiration_onlyExcess;
        double dailyAvailableWater;
        double dailyFractionAW;
        double dailyReadilyAW;
        double dailyCapillaryRise;
        double dailyWaterTable;                 // [m]
        double dailyBalance;

        Crit1DOutput();
        void initialize();
    };


    class Crit1DCase
    {
    public:
        Crit1DCompUnit unit;
        bool computeFactorOfSafety;
        int nrMissingPrec;

        // SOIL
        soil::Crit3DSoil mySoil;
        std::vector<soil::Crit1DLayer> soilLayers;
        std::vector<Crit3DCarbonNitrogenLayer> carbonNitrogenLayers;
        soil::Crit3DFittingOptions fittingOptions;

        std::vector<double> prevWaterContent;           // [mm]
        std::vector<double> prevWaterPotential;         // [kPa]

        // CROP
        Crit3DCrop crop;

        // WATERTABLE
        WaterTableParameters waterTableParameters;

        // WHEATER
        Crit3DMeteoPoint meteoPoint;

        // OUTPUT
        Crit1DOutput output;

        Crit1DCase();

        bool initializeSoil(std::string &errorStr);
        bool initializeWaterContent(const Crit3DDate &myDate);
        bool fillWaterTableData();

        bool computeDailyModel(const Crit3DDate &myDate, std::string &errorStr);

        double getVolumetricWaterContent(double computationDepth) const;
        double getDegreeOfSaturation(double computationDepth) const;
        double getWaterPotential(double computationDepth) const;
        double getAvailableWaterFraction(double computationDepth) const;
        double getSlopeStability(double computationDepth) const;

        double getWaterDeficitSum(double computationDepth) const;
        double getWaterCapacitySum(double computationDepth) const;
        double getAvailableWaterSum(double computationDepth) const;
        double getSoilWaterIndex(double computationDepth) const;

        double getPloughedSoilDepth() const
        { return _ploughedSoilDepth; }

    private:
        double _minLayerThickness;       // [m]
        double _geometricFactor;         // [-]

        double _ploughedSoilDepth;       // [m]

        double _lx, _ly;                 // [m]
        double _drainSpacing;            // [m]
        double _area;                    // [m2]

        bool initializeNumericalFluxes(std::string &errorStr);
        bool computeNumericalFluxes(const Crit3DDate &myDate, std::string &errorStr);

        bool computeWaterFluxes(const Crit3DDate &myDate, std::string &errorStr);

        double checkIrrigationDemand(int doy, double currentPrec, double precForecast, double maxTranspiration);

        void storeWaterContent();
        void restoreWaterContent();

        double getTotalWaterContent() const;

    };



#endif // CRITERIA1DCASE_H
