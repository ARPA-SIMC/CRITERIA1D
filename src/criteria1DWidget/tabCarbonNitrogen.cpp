#include <algorithm>
#include <cmath>

#include "tabCarbonNitrogen.h"
#include "commonConstants.h"
#include "formInfo.h"
#include "criteria1DProject.h"
#include "utilities.h"


TabCarbonNitrogen::TabCarbonNitrogen()
{
    QVBoxLayout *mainLayout = new QVBoxLayout;
    QVBoxLayout *plotLayout = new QVBoxLayout;
    graphic = new QCustomPlot();

    // configure axis rect
    graphic->axisRect()->setupFullAxesBox(true);

    // x axis (date):
    QSharedPointer<QCPAxisTickerDateTime> dateTicker(new QCPAxisTickerDateTime);
    dateTicker->setDateTimeFormat("MMM d \n yyyy");
    dateTicker->setTickCount(13);
    graphic->xAxis->setTicker(dateTicker);
    QDateTime first(QDate(QDate::currentDate().year(), 1, 1), QTime(0, 0, 0));
    QDateTime last(QDate(QDate::currentDate().year(), 12, 31), QTime(23, 0, 0));
    double firstDouble = first.toSecsSinceEpoch();
    double lastDouble = last.toSecsSinceEpoch();
    graphic->xAxis->setRange(firstDouble, lastDouble);
    graphic->xAxis->setVisible(true);
    graphic->xAxis2->setVisible(false);

    // y axis (depth)
    graphic->yAxis->setLabel("Depth [m]");
    graphic->yAxis->setRangeReversed(true);

    // set up the QCPColorMap aligned with the main time axis
    colorMap = new QCPColorMap(graphic->xAxis, graphic->yAxis);
    nx = 365;
    ny = 20;
    colorMap->data()->setSize(nx, ny);
    colorMap->data()->setRange(QCPRange(firstDouble, lastDouble), QCPRange(2.0, 0.0));

    // add a color scale:
    colorScale = new QCPColorScale(graphic);
    colorScale->setDataRange(QCPRange(0, 1));
    graphic->plotLayout()->addElement(0, 1, colorScale);
    colorScale->setType(QCPAxis::atRight);
    colorMap->setColorScale(colorScale);

    // configure color gradient once
    gradient.clearColorStops();
    gradient.setColorStopAt(0.0, QColor(128, 0, 128));
    gradient.setColorStopAt(0.25, QColor(255, 0, 0));
    gradient.setColorStopAt(0.5, QColor(255, 255, 0));
    gradient.setColorStopAt(0.75, QColor(64, 196, 64));
    gradient.setColorStopAt(1.0, QColor(0, 0, 255));
    colorMap->setGradient(gradient);

    // make sure the axis rect and color scale synchronize their bottom and top margins
    QCPMarginGroup *marginGroup = new QCPMarginGroup(graphic);
    graphic->axisRect()->setMarginGroup(QCP::msBottom | QCP::msTop, marginGroup);
    colorScale->setMarginGroup(QCP::msBottom | QCP::msTop, marginGroup);

    graphic->rescaleAxes();

    plotLayout->addWidget(graphic);
    mainLayout->addLayout(plotLayout);
    setLayout(mainLayout);
}


void TabCarbonNitrogen::computeCarbonNitrogen(Crit1DProject &myProject, carbonNitrogenVariable currentVariable,
                                              int firstYear, int lastYear)
{
    switch (currentVariable)
    {
    case NO3:
        title = "Nitrogen in form of Nitrates [g m-2]";
        break;
    case NH4:
        title = "Nitrogen in form of Ammonium [g m-2]";
        break;
    case N_HUMUS:
        title = "Nitrogen in humus [g m-2]";
        break;
    case N_LITTER:
        title = "Nitrogen in litter [g m-2]";
        break;
    case C_HUMUS:
        title = "Carbon in humus [g m-2]";
        break;
    case C_LITTER:
        title = "Carbon in litter [g m-2]";
        break;
    default:
        title = "Carbon / Nitrogen [g m-2]";
        break;
    }

    const unsigned int nrLayers = unsigned(myProject.myCase.soilLayers.size());
    if (nrLayers < 2)
    {
        QMessageBox::warning(nullptr, "Warning", "Insufficient soil layers for Carbon/Nitrogen plot.");
        return;
    }

    if (firstYear > lastYear)
        std::swap(firstYear, lastYear);

    const double totalSoilDepth = myProject.myCase.soilLayers[nrLayers - 1].depth
                                  + myProject.myCase.soilLayers[nrLayers - 1].thickness * 0.5;

    const int currentDoy = 1;
    const int prevYear = firstYear - 1;

    const Crit3DDate firstDate(1, 1, prevYear);
    Crit3DDate lastDate;
    if (lastYear != myProject.lastSimulationDate.year())
    {
        lastDate = Crit3DDate(31, 12, lastYear);
    }
    else
    {
        lastDate = Crit3DDate(myProject.lastSimulationDate.day(), myProject.lastSimulationDate.month(), lastYear);
    }

    myProject.myCase.crop.initialize(myProject.myCase.meteoPoint.latitude, nrLayers, totalSoilDepth, currentDoy);
    if (! myProject.myCase.initializeWaterContent(firstDate))
    {
        return;
    }

    myProject.myCarbonNitrogenProfile.N_InitializeVariables(myProject.myCase);

    // update axes and colorMap size for display interval [firstYear, lastYear]
    const QDate displayFirstDate(firstYear, 1, 1);
    const QDate displayLastDate(lastDate.year, lastDate.month, lastDate.day);
    if (displayLastDate < displayFirstDate)
        return;

    const QDateTime first(displayFirstDate, QTime(0, 0, 0));
    const QDateTime last(displayLastDate, QTime(23, 0, 0));
    const double firstDouble = first.toSecsSinceEpoch();
    const double lastDouble = last.toSecsSinceEpoch();
    graphic->xAxis->setRange(firstDouble, lastDouble);

    nx = int(displayFirstDate.daysTo(displayLastDate)) + 1;
    ny = int(nrLayers - 1);

    colorMap->data()->clear();
    colorMap->data()->setSize(nx, ny);
    colorMap->data()->setRange(QCPRange(firstDouble, lastDouble), QCPRange(totalSoilDepth, 0.0));

    std::string errorString;
    double maxValue = 0.0;
    bool hasValidValue = false;

    FormInfo formInfo;
    const int totalDays = std::max(1, int(getQDate(firstDate).daysTo(displayLastDate)) + 1);
    const int step = std::max(1, formInfo.start("Compute model...", totalDays));
    int cont = 0;

    for (Crit3DDate myDate = firstDate; myDate <= lastDate; ++myDate)
    {
        if (! myProject.myCase.computeDailyModel(myDate, errorString))
        {
            formInfo.close();
            QMessageBox::critical(nullptr, "Error!", QString::fromStdString(errorString));
            return;
        }

        myProject.myCarbonNitrogenProfile.N_main(myProject.myCase.output.dailyPrec, myProject.myCase, myDate);

        if ((cont % step) == 0)
            formInfo.setValue(cont);

        if (myDate.year >= firstYear)
        {
            const QDate currentQDate = getQDate(myDate);
            const int dayIdx = int(displayFirstDate.daysTo(currentQDate));

            if (dayIdx >= 0 && dayIdx < nx)
            {
                for (unsigned int l = 1; l < nrLayers; l++)
                {
                    double value = NODATA;
                    switch (currentVariable)
                    {
                    case NO3:
                        value = myProject.myCase.carbonNitrogenLayers[l].N_NO3;
                        break;
                    case NH4:
                        value = myProject.myCase.carbonNitrogenLayers[l].N_NH4;
                        break;
                    case N_HUMUS:
                        value = myProject.myCase.carbonNitrogenLayers[l].N_humus;
                        break;
                    case N_LITTER:
                        value = myProject.myCase.carbonNitrogenLayers[l].N_litter;
                        break;
                    case C_HUMUS:
                        value = myProject.myCase.carbonNitrogenLayers[l].C_humus;
                        break;
                    case C_LITTER:
                        value = myProject.myCase.carbonNitrogenLayers[l].C_litter;
                        break;
                    default:
                        value = NODATA;
                        break;
                    }

                    const bool isValid = std::isfinite(value) && ! isEqual(value, NODATA);
                    const double cellValue = isValid ? value : std::numeric_limits<double>::quiet_NaN();
                    colorMap->data()->setCell(dayIdx, int(l - 1), cellValue);

                    if (isValid)
                    {
                        maxValue = hasValidValue ? std::max(maxValue, value) : value;
                        hasValidValue = true;
                    }
                }
            }
        }
        cont++;
    }
    formInfo.close();

    const double upperRange = (hasValidValue && maxValue > 0.0) ? maxValue : 1.0;
    colorScale->setDataRange(QCPRange(0.0, upperRange));
    colorMap->setDataRange(QCPRange(0.0, upperRange));

    graphic->xAxis->setRange(firstDouble, lastDouble);
    graphic->yAxis->setRange(totalSoilDepth, 0.0);

    colorScale->axis()->setLabel(title);

    if (auto *titleElem = qobject_cast<QCPTextElement *>(graphic->plotLayout()->element(0, 0)))
    {
        titleElem->setText(title);
    }

    graphic->replot();
}
