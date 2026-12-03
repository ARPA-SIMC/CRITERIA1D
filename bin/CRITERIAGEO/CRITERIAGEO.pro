#----------------------------------------------------------------------------
#
#   CRITERIA 1D-GEO
#   interface to set up geographical projects (1D soil water balance)
#
#   Dependencies: GDAL
#   See gdal.pri for more information
#   Comment CONFIG += GDAL to compile without the GDAL library
#
#   This project is part of CRITERIA-1D distribution
#
#-----------------------------------------------------------------------------


QT    += core gui network widgets sql
greaterThan(QT_MAJOR_VERSION, 5): QT += core5compat

TEMPLATE = app
VERSION = 2.0.8
QMAKE_TARGET_COPYRIGHT = "\\251 2026 ARPAE ER - Climate Observatory"

CONFIG += debug_and_release
CONFIG += c++11 c++14 c++17

DEFINES += _CRT_SECURE_NO_WARNINGS

unix:{
    CONFIG(debug, debug|release) {
        TARGET = debug/CRITERIA_GEO
    } else {
        TARGET = release/CRITERIA_GEO
    }
}
macx:{
    CONFIG(debug, debug|release) {
        TARGET = debug/CRITERIA_GEO
    } else {
        TARGET = release/CRITERIA_GEO
    }
}
win32:{
    TARGET = CRITERIA_GEO
}


# parallel computing settings
include($$absolute_path(../../agrolib/parallel.pri))


INCLUDEPATH +=  ../../mapGraphics \
                ../../agrolib/crit3dDate ../../agrolib/mathFunctions ../../agrolib/gis ../../agrolib/meteo   \
                ../../agrolib/cropDb  ../../agrolib/utilities  ../../agrolib/shapeUtilities  \
                ../../agrolib/shapeHandler ../../agrolib/shapeHandler/shapelib  ../../agrolib/netcdfHandler \
                ../../agrolib/criteriaOutput ../../agrolib/graphics ../../agrolib/commonDialogs \
                ../../src/criteriaGeoProject

CONFIG += debug_and_release
CONFIG += c++11 c++14 c++17

# comment to compile without GDAL library
CONFIG += USE_GDAL

USE_GDAL {
    DEFINES += USE_GDAL
    INCLUDEPATH += ../../agrolib/gdalHandler
    include(../../agrolib/gdal.pri)
}


CONFIG(debug, debug|release) {
    LIBS += -L../../src/criteriaGeoProject/debug -lcriteriaGeoProject

    LIBS += -L../../agrolib/graphics/debug -lgraphics
    win32:{
        LIBS += -L../../mapGraphics/debug -lMapGraphics
    }
    unix:{
        LIBS += -L../../mapGraphics/release -lMapGraphics
    }

    LIBS += -L../../agrolib/criteriaOutput/debug -lcriteriaOutput
    LIBS += -L../../agrolib/shapeUtilities/debug -lshapeUtilities
    LIBS += -L../../agrolib/commonDialogs/debug -lcommonDialogs
    LIBS += -L../../agrolib/cropDb/debug -lcropDb
    LIBS += -L../../agrolib/utilities/debug -lutilities

    USE_GDAL:{
        LIBS += -L../../agrolib/gdalHandler/debug -lgdalHandler
    }

    LIBS += -L../../agrolib/shapeHandler/debug -lshapeHandler
    LIBS += -L../../agrolib/netcdfHandler/debug -lnetcdfHandler
    LIBS += -L../../agrolib/meteo/debug -lmeteo
    LIBS += -L../../agrolib/gis/debug -lgis
    LIBS += -L../../agrolib/crit3dDate/debug -lcrit3dDate
    LIBS += -L../../agrolib/mathFunctions/debug -lmathFunctions

} else {
    LIBS += -L../../src/criteriaGeoProject/release -lcriteriaGeoProject

    LIBS += -L../../agrolib/graphics/release -lgraphics
    LIBS += -L../../mapGraphics/release -lMapGraphics

    LIBS += -L../../agrolib/criteriaOutput/release -lcriteriaOutput
    LIBS += -L../../agrolib/shapeUtilities/release -lshapeUtilities
    LIBS += -L../../agrolib/commonDialogs/release -lcommonDialogs
    LIBS += -L../../agrolib/cropDb/release -lcropDb
    LIBS += -L../../agrolib/utilities/release -lutilities

    USE_GDAL:{
        LIBS += -L../../agrolib/gdalHandler/release -lgdalHandler
    }

    LIBS += -L../../agrolib/shapeHandler/release -lshapeHandler
    LIBS += -L../../agrolib/netcdfHandler/release -lnetcdfHandler
    LIBS += -L../../agrolib/meteo/release -lmeteo
    LIBS += -L../../agrolib/gis/release -lgis
    LIBS += -L../../agrolib/crit3dDate/release -lcrit3dDate
    LIBS += -L../../agrolib/mathFunctions/release -lmathFunctions
}


win32:{
    LIBS += -L$$(NC4_INSTALL_DIR)/lib -lnetcdf
}
unix:{
    LIBS += -lnetcdf
    LIBS += -lstdc++fs
}
macx:{
    LIBS += -L/usr/local/lib/ -lnetcdf
    LIBS += -lstdc++fs
}


HEADERS += \
    mainWindow.h

SOURCES += \
    mainWindow.cpp \
    main.cpp


FORMS += \
    mainWindow.ui


RESOURCES += CRITERIAGEO.ico

win32:
{
    RC_ICONS = CRITERIAGEO.ico
}
