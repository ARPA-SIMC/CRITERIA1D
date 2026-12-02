#---------------------------------------------------------
#
#   CRITERIA1D
#   1D model for soil water balance and crop development
#
#   This project is part of CRITERIA-1D distribution
#
#---------------------------------------------------------


QT -= gui
QT += sql xml

TEMPLATE = app
VERSION = 2.0.8
QMAKE_TARGET_COPYRIGHT = "\\251 2026 ARPAE ER - Climate Observatory"

CONFIG += console
CONFIG += c++17

# parallel computing settings
include($$absolute_path(../../agrolib/parallel.pri))


unix:{
    CONFIG(debug, debug|release) {
        TARGET = debug/CRITERIA1D
    } else {
        TARGET = release/CRITERIA1D
    }
}
macx:{
    CONFIG(debug, debug|release) {
        TARGET = debug/CRITERIA1D
    } else {
        TARGET = release/CRITERIA1D
    }
}
win32:{
    TARGET = CRITERIA1D
}

# The following define makes your compiler emit warnings if you use
# any feature of Qt which has been marked as deprecated (the exact warnings
# depend on your compiler). Please consult the documentation of the
# deprecated API in order to know how to port your code away from it.
DEFINES += QT_DEPRECATED_WARNINGS
DEFINES += _CRT_SECURE_NO_WARNINGS


INCLUDEPATH +=  ../../agrolib/crit3dDate ../../agrolib/mathFunctions    \
                ../../agrolib/gis ../../agrolib/soil ../../agrolib/crop  \
                ../../agrolib/meteo ../../agrolib/dbMeteoGrid  \
                ../../agrolib/utilities ../../agrolib/cropDb ../../agrolib/cropDb \
                ../../src/carbonNitrogen  ../../src/criteria1DModel

CONFIG(debug, debug|release) {
    LIBS += -L../../src/criteria1DModel/debug -lcriteria1DModel
    LIBS += -L../../agrolib/dbMeteoGrid/debug -ldbMeteoGrid
    LIBS += -L../../agrolib/cropDb/debug -lcropDb
    LIBS += -L../../agrolib/utilities/debug -lutilities
    LIBS += -L../../src/carbonNitrogen/debug -lcarbonNitrogen
    LIBS += -L../../agrolib/waterTable/debug -lwaterTable
    LIBS += -L../../agrolib/crop/debug -lcrop
    LIBS += -L../../agrolib/soil/debug -lsoil
    LIBS += -L../../agrolib/meteo/debug -lmeteo
    LIBS += -L../../agrolib/gis/debug -lgis
    LIBS += -L../../agrolib/crit3dDate/debug -lcrit3dDate
    LIBS += -L../../agrolib/soilFluxes3D/debug -lsoilFluxes3D
    LIBS += -L../../agrolib/mathFunctions/debug -lmathFunctions

} else {

    LIBS += -L../../src/criteria1DModel/release -lcriteria1DModel
    LIBS += -L../../agrolib/dbMeteoGrid/release -ldbMeteoGrid
    LIBS += -L../../agrolib/cropDb/release -lcropDb
    LIBS += -L../../agrolib/utilities/release -lutilities
    LIBS += -L../../src/carbonNitrogen/release -lcarbonNitrogen
    LIBS += -L../../agrolib/waterTable/release -lwaterTable
    LIBS += -L../../agrolib/crop/release -lcrop
    LIBS += -L../../agrolib/soil/release -lsoil
    LIBS += -L../../agrolib/meteo/release -lmeteo
    LIBS += -L../../agrolib/gis/release -lgis
    LIBS += -L../../agrolib/crit3dDate/release -lcrit3dDate
    LIBS += -L../../agrolib/soilFluxes3D/release -lsoilFluxes3D
    LIBS += -L../../agrolib/mathFunctions/release -lmathFunctions
}


SOURCES += \
    main.cpp

HEADERS +=

