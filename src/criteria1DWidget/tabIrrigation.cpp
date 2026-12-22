
#include "commonConstants.h"
#include "crit3dDate.h"
#include "formInfo.h"
#include "criteria1DCase.h"
#include "tabIrrigation.h"

#include <cmath>
#include <memory>


TabIrrigation::TabIrrigation()
{
    QHBoxLayout *mainLayout = new QHBoxLayout;
    QVBoxLayout *plotLayout = new QVBoxLayout;
    chart = new QChart();
    chartView = new QChartView(chart);
    chartView->setChart(chart);

    seriesLAI = new QLineSeries();
    seriesMaxTransp = new QLineSeries();
    seriesActualTransp = new QLineSeries();
    seriesMaxEvap = new QLineSeries();
    seriesActualEvap = new QLineSeries();

    seriesLAI->setName("LAI [m2 m-2] ");
    seriesMaxTransp->setName("max. Transpiration [mm]");
    seriesActualTransp->setName("actual Transpiration [mm]");
    seriesMaxEvap->setName("max. Evaporation [mm]");
    seriesActualEvap->setName("actual Evaporation [mm]");

    QPen pen;
    pen.setWidth(2);
    pen.setColor(QColor(0, 200, 0, 255));
    seriesLAI->setPen(pen);

    // bug with black
    seriesMaxTransp->setColor(QColor(0, 0, 1, 255));
    seriesActualTransp->setColor(QColor(Qt::red));
    seriesMaxEvap->setColor(QColor(Qt::gray));
    seriesActualEvap->setColor(QColor(210, 150, 20, 255));

    seriesPrecIrr = new QBarSeries();

    setPrec = new QBarSet("Precipitation [mm]");
    setIrrigation = new QBarSet("Irrigation [mm]");

    seriesPrecIrr->append(setPrec);
    seriesPrecIrr->append(setIrrigation);

    axisX = new QBarCategoryAxis();
    axisXvirtual = new QDateTimeAxis();
    axisY = new QValueAxis();
    axisY_dx = new QValueAxis();

    QDate first(QDate::currentDate().year(), 1, 1);
    QDate last(QDate::currentDate().year(), 12, 31);
    axisX->setTitleText("Date");
    axisXvirtual->setTitleText("Date");
    axisXvirtual->setFormat("MMM dd <br> yyyy");
    axisXvirtual->setMin(QDateTime(first, QTime(0,0,0)));
    axisXvirtual->setMax(QDateTime(last, QTime(0,0,0)));
    axisXvirtual->setTickCount(13);

    QFont font = axisX->titleFont();
    font.setBold(true);
    axisY->setTitleText("LAI [m2 m-2] - Crop transpiration [mm]");
    axisY->setTitleFont(font);
    axisY->setRange(0,8);
    axisY->setTickCount(9);

    axisY_dx->setTitleText("Precipitation - Irrigation [mm]");
    axisY_dx->setTitleFont(font);
    axisY_dx->setRange(0, 80);
    axisY_dx->setTickCount(9);

    chart->addAxis(axisX, Qt::AlignBottom);
    chart->addAxis(axisXvirtual, Qt::AlignBottom);
    chart->addAxis(axisY, Qt::AlignLeft);
    chart->addAxis(axisY_dx, Qt::AlignRight);

    chart->addSeries(seriesLAI);
    chart->addSeries(seriesMaxTransp);
    chart->addSeries(seriesActualTransp);
    chart->addSeries(seriesMaxEvap);
    chart->addSeries(seriesActualEvap);
    chart->addSeries(seriesPrecIrr);

    seriesLAI->attachAxis(axisX);
    seriesMaxTransp->attachAxis(axisX);
    seriesActualTransp->attachAxis(axisX);
    seriesMaxEvap->attachAxis(axisX);
    seriesActualEvap->attachAxis(axisX);
    seriesPrecIrr->attachAxis(axisX);

    seriesLAI->attachAxis(axisY);
    seriesMaxTransp->attachAxis(axisY);
    seriesActualTransp->attachAxis(axisY);
    seriesMaxEvap->attachAxis(axisY);
    seriesActualEvap->attachAxis(axisY);
    seriesPrecIrr->attachAxis(axisY_dx);

    chart->legend()->setVisible(true);
    chart->legend()->setAlignment(Qt::AlignBottom);
    QFont legendFont = chart->legend()->font();
    legendFont.setPointSize(8);
    legendFont.setBold(true);
    chart->legend()->setFont(legendFont);
    chartView->setRenderHint(QPainter::Antialiasing);
    axisX->hide();

    m_tooltip = new Callout(chart);
    m_tooltip->hide();

    connect(seriesLAI, &QLineSeries::hovered, this, &TabIrrigation::tooltipLAI);
    connect(seriesMaxTransp, &QLineSeries::hovered, this, &TabIrrigation::tooltipEvapTransp);
    connect(seriesActualTransp, &QLineSeries::hovered, this, &TabIrrigation::tooltipEvapTransp);
    connect(seriesMaxEvap, &QLineSeries::hovered, this, &TabIrrigation::tooltipEvapTransp);
    connect(seriesActualEvap, &QLineSeries::hovered, this, &TabIrrigation::tooltipEvapTransp);
    connect(seriesPrecIrr, &QBarSeries::hovered, this, &TabIrrigation::tooltipPrecIrr);
    foreach(QLegendMarker* marker, chart->legend()->markers())
    {
        if (marker->type() == QLegendMarker::LegendMarkerTypeXY)
        {
            QObject::connect(marker, &QLegendMarker::clicked, this, &TabIrrigation::handleMarkerClicked);
        }
    }

    plotLayout->addWidget(chartView);
    mainLayout->addLayout(plotLayout);
    setLayout(mainLayout);
}


void TabIrrigation::computeIrrigation(Crit1DCase &myCase, int firstYear, int lastYear, const QDate &lastSimulationDate)
{
    FormInfo formInfo;

    unsigned int nrLayers = unsigned(myCase.soilLayers.size());
    double totalSoilDepth = 0;
    if (nrLayers > 0)
    {
        totalSoilDepth = myCase.soilLayers[nrLayers-1].depth + myCase.soilLayers[nrLayers-1].thickness / 2;
    }

    _firstYear = firstYear;
    int prevYear = firstYear - 1;
    int currentDoy = 1;

    Crit3DDate firstDate = Crit3DDate(1, 1, prevYear);
    Crit3DDate lastDate;
    if (lastYear != lastSimulationDate.year())
    {
        lastDate = Crit3DDate(31, 12, lastYear);
    }
    else
    {
        lastDate = Crit3DDate(lastSimulationDate.day(), lastSimulationDate.month(), lastYear);
    }

    axisX->clear();
    seriesLAI->clear();
    seriesMaxTransp->clear();
    seriesActualTransp->clear();
    seriesMaxEvap->clear();
    seriesActualEvap->clear();
    categories.clear();

    seriesPrecIrr->clear(); // removes and deletes existing QBarSets
    setPrec = nullptr;
    setIrrigation = nullptr;

    auto newSetPrec = std::make_unique<QBarSet>("Precipitation [mm]");
    newSetPrec->setColor(QColor(Qt::blue));
    newSetPrec->setBorderColor(QColor(Qt::blue));

    auto newSetIrrigation = std::make_unique<QBarSet>("Irrigation [mm]");
    newSetIrrigation->setColor(QColor(16, 183, 235, 255));
    newSetIrrigation->setBorderColor(QColor(16, 183, 235, 255));

    // initialize crop and water
    myCase.crop.initialize(myCase.meteoPoint.latitude, nrLayers, totalSoilDepth, currentDoy);
    if (! myCase.initializeWaterContent(firstDate))
        return;

    std::string errorString;
    int step = formInfo.start("Compute model...", (lastYear-firstYear+2)*365);
    int cont = 0;
    int dayIndex = 0;       // days from January 1st of firstYear (starts from 0, as the bars index)

    for (Crit3DDate myDate = firstDate; myDate <= lastDate; ++myDate)
    {
        if ( (cont % step) == 0) formInfo.setValue(cont);

        if (! myCase.computeDailyModel(myDate, errorString))
        {
            QMessageBox::critical(nullptr, "Error!", QString::fromStdString(errorString));
            return;
        }
        // display only interval firstYear lastYear
        if (myDate.year >= firstYear)
        {
            // if display 1 year this is the day of year, otherwise count all days in that period
            categories.append(QString::number(dayIndex + 1));
            seriesLAI->append(dayIndex, myCase.crop.LAI);
            seriesMaxTransp->append(dayIndex, myCase.output.dailyMaxTranspiration);
            seriesActualTransp->append(dayIndex, myCase.output.dailyTranspiration);
            seriesMaxEvap->append(dayIndex, myCase.output.dailyMaxEvaporation);
            seriesActualEvap->append(dayIndex, myCase.output.dailyEvaporation);

            *newSetPrec << myCase.output.dailyPrec;
            *newSetIrrigation << myCase.output.dailyIrrigation;

            dayIndex++;
        }

        cont++; // formInfo update
    }

    formInfo.close();

    setPrec = newSetPrec.release();
    setIrrigation = newSetIrrigation.release();
    seriesPrecIrr->append(setPrec);
    seriesPrecIrr->append(setIrrigation);
    axisX->append(categories);
    axisX->setGridLineVisible(false);

    // update virtual x axis
    QDate first(firstYear, 1, 1);
    QDate last(lastDate.year, lastDate.month, lastDate.day);
    axisXvirtual->setMin(QDateTime(first, QTime(0,0,0)));
    axisXvirtual->setMax(QDateTime(last, QTime(0,0,0)));

    foreach(QLegendMarker* marker, chart->legend()->markers())
    {
        if (marker->type() == QLegendMarker::LegendMarkerTypeBar)
        {
            marker->setVisible(true);
            marker->series()->setVisible(true);
            QObject::connect(marker, &QLegendMarker::clicked, this,
                             &TabIrrigation::handleMarkerClicked, Qt::UniqueConnection);
        }
    }
}


void TabIrrigation::tooltipLAI(QPointF point, bool isShow)
{
    if (isShow)
    {
        QDate xDate(_firstYear, 1, 1);
        int dayIndex  = int(std::round(point.x()));     // start from 0
        xDate = xDate.addDays(dayIndex );
        m_tooltip->setText(QString("%1\nLAI: %2 [m2 m-2]").arg(xDate.toString("yyyy-MM-dd")).arg(point.y(), 0, 'f', 1));
        m_tooltip->setAnchor(point);
        m_tooltip->setZValue(11);
        m_tooltip->updateGeometry();
        m_tooltip->show();
    }
    else
    {
        m_tooltip->hide();
    }
}


void TabIrrigation::tooltipEvapTransp(QPointF point, bool isShow)
{
    if (isShow)
    {
        QDate xDate(_firstYear, 1, 1);
        int dayIndex  = int(std::round(point.x()));     // start from 0
        xDate = xDate.addDays(dayIndex );
        m_tooltip->setText(xDate.toString("yyyy-MM-dd") + "\n" + QString::number(point.y(),'f', 2)+ " mm");
        m_tooltip->setAnchor(point);
        m_tooltip->setZValue(11);
        m_tooltip->updateGeometry();
        m_tooltip->show();
    }
    else
    {
        m_tooltip->hide();
    }
}


void TabIrrigation::tooltipPrecIrr(bool isShow, int index, QBarSet *barset)
{
    if (isShow && barset!=nullptr && index < barset->count())
    {
        QPoint point = QCursor::pos();
        QPoint mapPoint = chartView->mapFromGlobal(point);
        QPointF pointF = chart->mapToValue(mapPoint,seriesPrecIrr);
        double ratio = axisY_dx->max() / axisY->max();
        pointF.setY(pointF.y() / ratio);

        QDate xDate(_firstYear, 1, 1);
        xDate = xDate.addDays(index);

        QString valueStr;
        if (barset->label() == "Precipitation [mm]")
        {
            valueStr = QString("%1\nPrecipitation: %2 mm").arg(xDate.toString("yyyy-MM-dd")).arg(barset->at(index), 0, 'f', 1);
        }
        else if (barset->label() == "Irrigation [mm]")
        {
            valueStr = QString("%1\nIrrigation: %2 mm").arg(xDate.toString("yyyy-MM-dd")).arg(barset->at(index), 0, 'f', 1);
        }

        m_tooltip->setText(valueStr);
        m_tooltip->setAnchor(pointF);
        m_tooltip->setZValue(11);
        m_tooltip->updateGeometry();
        m_tooltip->show();
    }
    else
    {
        m_tooltip->hide();
    }
}


void TabIrrigation::handleMarkerClicked()
{
    QLegendMarker* marker = qobject_cast<QLegendMarker*> (sender());
    if (marker->type() == QLegendMarker::LegendMarkerTypeXY)
    {
        // Toggle visibility of series
        marker->series()->setVisible(!marker->series()->isVisible());

        // Turn legend marker back to visible, since otherwise hiding series also hides the marker
        marker->setVisible(true);

        // change marker alpha, if series is not visible
        qreal alpha = 1.0;

        if (!marker->series()->isVisible()) {
            alpha = 0.5;
        }

        QColor color;
        QBrush brush = marker->labelBrush();
        color = brush.color();
        color.setAlphaF(alpha);
        brush.setColor(color);
        marker->setLabelBrush(brush);

        brush = marker->brush();
        color = brush.color();
        color.setAlphaF(alpha);
        brush.setColor(color);
        marker->setBrush(brush);

        QPen pen = marker->pen();
        color = pen.color();
        color.setAlphaF(alpha);
        pen.setColor(color);
        marker->setPen(pen);
    }
    else if (marker->type() == QLegendMarker::LegendMarkerTypeBar)
    {
        // Toggle visibility of series
        marker->series()->setVisible(!marker->series()->isVisible());

        // Turn legend marker back to visible, since otherwise hiding series also hides the marker
        foreach(QLegendMarker* marker, chart->legend()->markers())
        {
            if (marker->type() == QLegendMarker::LegendMarkerTypeBar)
            {
                marker->setVisible(true);
            }

            const qreal alpha = marker->series()->isVisible() ? 1.0 : 0.5;

            QColor color;
            QBrush brush = marker->labelBrush();
            color = brush.color();
            color.setAlphaF(alpha);
            brush.setColor(color);
            marker->setLabelBrush(brush);

            brush = marker->brush();
            color = brush.color();
            color.setAlphaF(alpha);
            brush.setColor(color);
            marker->setBrush(brush);

            QPen pen = marker->pen();
            color = pen.color();
            color.setAlphaF(alpha);
            pen.setColor(color);
            marker->setPen(pen);
        }
    }
}
