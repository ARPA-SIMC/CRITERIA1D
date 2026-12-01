#ifndef CROP_H
#define CROP_H

    #include <string>
    #include <array>
    #include "crit3dDate.h"
    #include "root.h"

    enum speciesType {HERBACEOUS_ANNUAL, HERBACEOUS_PERENNIAL, HORTICULTURAL, GRASS, TREE, FALLOW, FALLOW_ANNUAL, BARESOIL};

    inline constexpr std::array<speciesType, 8> ALL_CROP_SPECIES = {
        HERBACEOUS_ANNUAL, HERBACEOUS_PERENNIAL, HORTICULTURAL, GRASS, TREE, FALLOW, FALLOW_ANNUAL, BARESOIL};

    /*!
     * \brief The Crit3DCrop class
     */
    class Crit3DCrop
    {
        public:

        std::string idCrop;
        std::string name;
        speciesType type;

        Crit3DRoot roots;

        /*!
         * crop cycle
         */
        int sowingDoy;
        int doyStartSenescence;
        int plantCycle;
        double LAImin, LAImax, LAIgrass;
        double LAIcurve_a, LAIcurve_b;
        double thermalThreshold;
        double upperThermalThreshold;
        double degreeDaysIncrease, degreeDaysDecrease, degreeDaysEmergence;

        /*!
         * water need
         */
        double kcMax;                               /*!< [-] maximum crop coefficient */
        int psiLeaf;                                /*!< [cm] maximum water suction potential */
        double stressTolerance;                     /*!< [-] */
        double fRAW;                                /*!< [-] fraction of Readily Available Water */

        /*!
         * irrigation
         */
        int irrigationShift;
        double irrigationVolume;                    /*!< [mm] */
        int degreeDaysStartIrrigation, degreeDaysEndIrrigation;
        int doyStartIrrigation, doyEndIrrigation;
        double maxSurfacePuddle;                    /*!< [mm] */

        /*!
         * variables
         */
        double degreeDays;
        bool isLiving;
        bool isEmerged;
        double LAI;
        double LAIpreviousDay;
        double LAIstartSenescence;
        int daysSinceIrrigation;
        std::vector<double> layerTranspiration;
        std::vector<bool>isLayerStressed;

        Crit3DCrop();

        void clear();

        int getDaysFromSowing(int doy) const;
        bool isInsideTypicalCycle(int doy) const;

        bool isWaterSurplusResistant() const;
        bool isSowingCrop() const;
        bool isRootStatic() const;
        bool isPerennialCrop() const;

        bool isBareSoil() const { return (type == BARESOIL); }

        double getDailyDegreeIncrease(double tmin, double tmax) const;

        void initialize(double latitude, unsigned int nrLayers, double totalSoilDepth, int currentDoy);
        bool needReset(const Crit3DDate &myDate, double latitude, double waterTableDepth);
        void resetCrop(unsigned int nrLayers);

        bool updateLAI(double latitude, unsigned int nrLayers, int currentDoy);
        void updateRootDepth(double currentDD, double waterTableDepth);
        double computeRootLength(double currentDD, double waterTableDepth) const;

        void computeRootLength3D(double currentDD, double totalSoilDepth);

        double computeSimpleLAI(double myDegreeDays, double latitude, int currentDoy);

        bool dailyUpdate(const Crit3DDate &myDate, double latitude, const std::vector<soil::Crit1DLayer> &soilLayers,
                         double tmin, double tmax, double waterTableDepth, std::string &errorStr);
        bool restore(const Crit3DDate &myDate, double latitude, const std::vector<soil::Crit1DLayer> &soilLayers,
                     double currentWaterTable, std::string &myError);

        double getCoveredSurfaceFraction() const;
        double getMaxEvaporation(double ET0) const;
        double getMaxTranspiration(double ET0) const;
        double getSurfaceWaterPonding() const;

        double getCropWaterDeficit(const std::vector<soil::Crit1DLayer> & soilLayers);

        double computeTranspiration(const double maxTranspiration, const std::vector<soil::Crit1DLayer>& soilLayers,
                                    double& transpStressOnly, double& transpExcessOnly);

         bool checkParameters(std::string &errorStr) const;
    };


    speciesType getCropType(std::string cropType, bool &isOk);
    std::string getCropTypeString(speciesType cropType);

#endif // CROP_H
