#include "tabWaterContent.h"
#include "commonConstants.h"
#include "formInfo.h"
#include "criteria1DCase.h"
#include "crit3dDate.h"

#include <algorithm>

namespace
{
void applyWaterContentGradient(QCPColorMap *colorMap, QCPColorScale *colorScale)
{
    QCPColorGradient gradient;
    gradient.clearColorStops();
    gradient.setColorStopAt(0.0, QColor(128, 0, 128));
    gradient.setColorStopAt(0.25, QColor(255, 0, 0));
    gradient.setColorStopAt(0.5, QColor(255, 255, 0));
    gradient.setColorStopAt(0.75, QColor(64, 196, 64));
    gradient.setColorStopAt(1.0, QColor(0, 0, 255));

    colorMap->setGradient(gradient);
    colorMap->setColorScale(colorScale);
}
} // namespace

TabWaterContent::TabWaterContent()
{
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    graphic = new QCustomPlot(this);

    // configure axis rect
    graphic->axisRect()->setupFullAxesBox(true);

    // x axis (dates)
    QSharedPointer<QCPAxisTickerDateTime> dateTicker(new QCPAxisTickerDateTime);
    dateTicker->setDateTimeFormat("MMM d \n yyyy");
    dateTicker->setTickCount(13);
    graphic->xAxis->setTicker(dateTicker);

    const int currentYear = QDate::currentDate().year();
    const QDateTime first(QDate(currentYear, 1, 1), QTime(0, 0, 0));
    const QDateTime last(QDate(currentYear, 12, 31), QTime(23, 59, 59));
    const double firstDouble = double(first.toSecsSinceEpoch());
    const double lastDouble = double(last.toSecsSinceEpoch());
    graphic->xAxis->setRange(firstDouble, lastDouble);
    graphic->xAxis->setVisible(true);

    // y axis (depth)
    graphic->yAxis->setLabel("Depth [m]");
    graphic->yAxis->setRangeReversed(true);

    // set up the QCPColorMap on the primary date axis
    colorMap = new QCPColorMap(graphic->xAxis, graphic->yAxis);
    nx = 365;
    ny = 20;
    colorMap->data()->setSize(nx, ny);
    colorMap->data()->setRange(QCPRange(firstDouble, lastDouble), QCPRange(0.0, 2.0));

    // add a color scale
    colorScale = new QCPColorScale(graphic);
    colorScale->setDataRange(QCPRange(0.0, 1.0));
    graphic->plotLayout()->addElement(0, 1, colorScale);
    colorScale->setType(QCPAxis::atRight);
    applyWaterContentGradient(colorMap, colorScale);

    // synchronize top/bottom margins between axis rect and color scale
    QCPMarginGroup *marginGroup = new QCPMarginGroup(graphic);
    graphic->axisRect()->setMarginGroup(QCP::msBottom | QCP::msTop, marginGroup);
    colorScale->setMarginGroup(QCP::msBottom | QCP::msTop, marginGroup);

    mainLayout->addWidget(graphic);
    setLayout(mainLayout);
}

void TabWaterContent::computeWaterContent(Crit1DCase &myCase, int firstYear, int lastYear,
                                          const QDate &lastSimulationDate, bool isVolumetricWaterContent)
{
    if (lastYear < firstYear)
    {
        QMessageBox::warning(this, "Warning", "Invalid year interval.");
        return;
    }

    const unsigned int nrLayers = static_cast<unsigned int>(myCase.soilLayers.size());
    if (nrLayers <= 1)
    {
        QMessageBox::warning(this, "Warning", "Insufficient soil layers to plot water content.");
        return;
    }

    title = isVolumetricWaterContent
                ? "Volumetric water content [m3 m-3]"
                : "Degree of saturation [-]";

    const double totalSoilDepth =
        myCase.soilLayers[nrLayers - 1].depth + myCase.soilLayers[nrLayers - 1].thickness / 2.0;

    const int currentDoy = 1;
    const int prevYear = firstYear - 1;

    const Crit3DDate firstDate(1, 1, prevYear);
    const Crit3DDate lastDate = (lastYear != lastSimulationDate.year())
                                    ? Crit3DDate(31, 12, lastYear)
                                    : Crit3DDate(lastSimulationDate.day(), lastSimulationDate.month(), lastYear);

    const QDate firstPlotDate(firstYear, 1, 1);
    const QDate lastPlotDate(lastDate.year, lastDate.month, lastDate.day);
    if (lastPlotDate < firstPlotDate)
    {
        QMessageBox::warning(this, "Warning", "Invalid plot date range.");
        return;
    }

    const QDateTime firstPlotDt(firstPlotDate, QTime(0, 0, 0));
    const QDateTime lastPlotDt(lastPlotDate, QTime(23, 59, 59));
    const double firstDouble = double(firstPlotDt.toSecsSinceEpoch());
    const double lastDouble = double(lastPlotDt.toSecsSinceEpoch());

    // initialize crop and water
    myCase.crop.initialize(myCase.meteoPoint.latitude, nrLayers, totalSoilDepth, currentDoy);
    if (!myCase.initializeWaterContent(firstDate))
    {
        return;
    }

    // update colorMap geometry and coordinate mapping
    nx = static_cast<int>(firstPlotDate.daysTo(lastPlotDate)) + 1;
    ny = static_cast<int>(nrLayers - 1);
    colorMap->data()->setSize(nx, ny);
    colorMap->data()->setRange(QCPRange(firstDouble, lastDouble), QCPRange(0.0, totalSoilDepth));

    const QDate firstSimDate(firstDate.year, firstDate.month, firstDate.day);
    const QDate lastSimDate(lastDate.year, lastDate.month, lastDate.day);
    const int totalSimDays = std::max(1, static_cast<int>(firstSimDate.daysTo(lastSimDate)) + 1);

    FormInfo formInfo;
    int step = formInfo.start("Compute model...", totalSimDays);
    if (step <= 0)
    {
        step = 1;
    }

    std::string errorString;
    double maxWaterContent = 0.0;
    int cont = 0;
    int dayIndex = 0;

    for (Crit3DDate myDate = firstDate; myDate <= lastDate; ++myDate)
    {
        if (!myCase.computeDailyModel(myDate, errorString))
        {
            formInfo.close();
            QMessageBox::critical(this, "Error!", QString::fromStdString(errorString));
            return;
        }

        if ((cont % step) == 0)
        {
            formInfo.setValue(cont);
        }

        if (myDate.year >= firstYear && dayIndex < nx)
        {
            for (unsigned int i = 1; i < nrLayers; ++i)
            {
                double waterContent = 0.0;
                if (isVolumetricWaterContent)
                {
                    waterContent = myCase.soilLayers[i].getVolumetricWaterContent()
                    * myCase.soilLayers[i].soilFraction;
                    maxWaterContent = std::max(maxWaterContent, waterContent);
                }
                else
                {
                    waterContent = myCase.soilLayers[i].getDegreeOfSaturation();
                }

                // cell y=0 corresponds to the top of the range (0.0 m)
                colorMap->data()->setCell(dayIndex, static_cast<int>(i - 1), waterContent);
            }
            ++dayIndex;
        }

        ++cont;
    }

    formInfo.close();

    if (isVolumetricWaterContent)
    {
        const double upperBound = (maxWaterContent > 0.0) ? maxWaterContent : 1.0;
        colorScale->setDataRange(QCPRange(0.0, upperBound));
    }
    else
    {
        colorScale->setDataRange(QCPRange(0.0, 1.0));
    }

    applyWaterContentGradient(colorMap, colorScale);
    colorScale->axis()->setLabel(title);

    graphic->xAxis->setRange(firstDouble, lastDouble);
    graphic->yAxis->setRange(totalSoilDepth, 0.0);
    graphic->replot();
}

