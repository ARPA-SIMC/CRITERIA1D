#include <QSqlQuery>
#include <QSqlError>
#include <QVariant>
#include <QDate>
#include <QUuid>

#include "commonConstants.h"
#include "crit3dDate.h"
#include "criteria1DMeteo.h"
#include "utilities.h"
#include "meteoPoint.h"
#include "basicMath.h"
#include "meteo.h"



namespace {
constexpr int MAX_MISSING_TOT_DAYS = 30;
constexpr int MAX_MISSING_CONSECUTIVE_DAYS_T = 1;
constexpr int MAX_MISSING_CONSECUTIVE_DAYS_PREC = 7;

constexpr float TMIN_MIN = -60.0f;
constexpr float TMIN_MAX = 50.0f;
constexpr float TMAX_MIN = -50.0f;
constexpr float TMAX_MAX = 60.0f;
constexpr float PREC_MIN = 0.0f;
}


bool openDbMeteo(const QString &dbName, QSqlDatabase &dbMeteo, QString &errorStr)
{
    dbMeteo = QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString());
    dbMeteo.setDatabaseName(dbName);

    if (! dbMeteo.open())
    {
        errorStr = "Connection with database fail: " + dbName;
        return false;
    }

    return true;
}


bool getMeteoPointList(const QSqlDatabase &dbMeteo, QList<QString> &idMeteoList, QString &errorStr)
{
    errorStr = "";
    QString queryString = "SELECT id_meteo FROM point_properties";
    QSqlQuery query = dbMeteo.exec(queryString);
    query.first();

    if (! query.isValid())
    {
        errorStr = query.lastError().text();
        return false;
    }

    do
    {
        QString idMeteo;
        getValue(query.value("id_meteo"), &idMeteo);
        if (idMeteo != "")
        {
            idMeteoList.append(idMeteo);
        }
    }
    while(query.next());

    return true;
}


bool getLatLonFromIdMeteo(const QSqlDatabase &dbMeteo, const QString &idMeteo,
                          QString &lat, QString &lon, QString &errorStr)
{
    errorStr = "";
    QSqlQuery query(dbMeteo);
    query.prepare("SELECT * FROM point_properties WHERE id_meteo = :id_meteo");
    query.bindValue(":id_meteo", idMeteo);

    if (! query.exec())
    {
        errorStr = query.lastError().text();
        return false;
    }

    query.last();
    if (! query.isValid())
    {
        errorStr = query.lastError().text();
        return false;
    }

    getValue(query.value("latitude"), &lat);
    getValue(query.value("longitude"), &lon);

    return true;
}


bool updateLatFromIdMeteo(const QSqlDatabase &dbMeteo, const QString &idMeteo, const QString &lat, QString& errorStr)
{
    errorStr = "";
    if (idMeteo.isEmpty())
    {
        errorStr = "id_meteo missing";
        return false;
    }

    QSqlQuery qry(dbMeteo);
    qry.prepare( "UPDATE point_properties SET "
                "latitude = :latitude WHERE id_meteo = :id_meteo");

    qry.bindValue(":latitude", lat);

    qry.bindValue(":id_meteo", idMeteo);

    if(! qry.exec() )
    {
        errorStr = qry.lastError().text();
        return false;
    }

    return true;
}


QString getTableNameFromIdMeteo(const QSqlDatabase &dbMeteo, const QString &idMeteo, QString &errorStr)
{
    errorStr = "";
    QSqlQuery query(dbMeteo);
    query.prepare("SELECT table_name FROM point_properties WHERE id_meteo = :id_meteo");
    query.bindValue(":id_meteo", idMeteo);

    if (! query.exec())
    {
        errorStr = query.lastError().text();
        return "";
    }

    query.last();
    if (! query.isValid())
    {
        errorStr = query.lastError().text();
        return "";
    }

    QString tableName;
    getValue(query.value(0), &tableName);

    return tableName;
}


bool getYearList(const QSqlDatabase &dbMeteo, const QString &table, QList<QString> &yearList, QString &errorStr)
{
    errorStr = "";
    QString queryString = "SELECT date, strftime('%Y',date) as Year FROM '" + table +"'";

    QSqlQuery query = dbMeteo.exec(queryString);

    query.first();
    if (! query.isValid())
    {
        errorStr = query.lastError().text();
        return false;
    }

    QString year;
    do
    {
        getValue(query.value("Year"), &year);
        if (year != "" && !yearList.contains(year))
        {
            yearList.append(year);
        }
    }
    while(query.next());

    return true;
}


bool checkYearDbMeteo(const QSqlDatabase &dbMeteo, const QString &table, const QString &year, QString &errorStr)
{
    errorStr = "";

    // count valid temp and prec
    QString queryString = "SELECT COUNT(date) FROM '" + table + "' WHERE strftime('%Y',date) = '" + year + "'";
    queryString += " AND tmin NOT LIKE '' AND tmax NOT LIKE '' AND prec NOT LIKE ''";
    queryString += QString(" AND CAST(tmin AS float) >= %1 AND CAST(tmin AS float) <= %2")
                       .arg(TMIN_MIN, 0, 'f', 1).arg(TMIN_MAX, 0, 'f', 1);
    queryString += QString(" AND CAST(tmax AS float) >= %1 AND CAST(tmax AS float) <= %2 AND CAST(prec AS float) >= %3")
                       .arg(TMAX_MIN, 0, 'f', 1).arg(TMAX_MAX, 0, 'f', 1).arg(PREC_MIN, 0, 'f', 1);

    QSqlQuery query = dbMeteo.exec(queryString);
    query.first();
    if (! query.isValid())
    {
        errorStr = query.lastError().text();
        return false;
    }

    int count;
    getValue(query.value(0), &count);
    QDate temp(year.toInt(), 1, 1);
    int daysInYear = temp.daysInYear();

    if (count < (daysInYear - MAX_MISSING_TOT_DAYS))
    {
        errorStr = "incomplete year, valid data missing more than MAX_MISSING_DAYS";
        return false;
    }

    // check consecutive missing days (1 missing day allowed for temperature)
    queryString = "SELECT * FROM '" + table + "' WHERE strftime('%Y',date) = '" + year + "'";
    query = dbMeteo.exec(queryString);

    query.first();
    if (! query.isValid())
    {
        errorStr = query.lastError().text();
        return false;
    }

    QDate date;
    QDate previousDate(year.toInt() - 1, 12, 31);
    QDate lastDate(year.toInt(), 12, 31);
    float tmin = NODATA;
    float tmax = NODATA;
    float prec = NODATA;

    int invalidTemp = 0;
    int invalidPrec = 0;

    do
    {
        getValue(query.value("date"), &date);
        getValue(query.value("tmin"), &tmin);
        getValue(query.value("tmax"), &tmax);
        getValue(query.value("prec"), &prec);

        // 2 days missing
        if (previousDate.daysTo(date) > (MAX_MISSING_CONSECUTIVE_DAYS_T + 1))
        {
            errorStr = "incomplete year, missing more than 1 consecutive days";
            return false;
        }
        // 1 day missing, the next one invalid temp
        if ((previousDate.daysTo(date) == (MAX_MISSING_CONSECUTIVE_DAYS_T + 1))
            && (tmin < TMIN_MIN || tmin > TMIN_MAX || tmax < TMAX_MIN || tmax > TMAX_MAX))
        {
            errorStr = "incomplete year, missing valid data (temp) more than 1 consecutive days";
            return false;
        }
        // no day missing, check valid temp
        if (tmin < TMIN_MIN || tmin > TMIN_MAX || tmax < TMAX_MIN || tmax > TMAX_MAX)
        {
            invalidTemp++;
            if (invalidTemp > 1)
            {
                errorStr = "incomplete year, missing valid data (temp) more than 1 consecutive days";
                return false;
            }
        }
        else
        {
            invalidTemp = 0;
        }

        // check valid prec
        if (prec < 0.f)
        {
            invalidPrec += int(previousDate.daysTo(date));
            // 7 day missing, the next one invalid
            if (invalidPrec > MAX_MISSING_CONSECUTIVE_DAYS_PREC)
            {
                errorStr = "incomplete year, missing valid data (prec) more than 7 consecutive days";
                return false;
            }
        }
        else
        {
            invalidPrec = 0;
        }
        previousDate = date;

    }
    while (query.next());

    // check last day (temp)
    if (date.daysTo(lastDate) > MAX_MISSING_CONSECUTIVE_DAYS_T
        || (date.daysTo(lastDate) == MAX_MISSING_CONSECUTIVE_DAYS_T && invalidTemp > 0))
    {
        errorStr = "incomplete year, missing more than 1 consecutive days (temp)";
        return false;
    }

    // check last day (prec)
    if (date.daysTo(lastDate) > MAX_MISSING_CONSECUTIVE_DAYS_PREC
        || (date.daysTo(lastDate) + invalidPrec > MAX_MISSING_CONSECUTIVE_DAYS_PREC))
    {
        errorStr = "incomplete year, missing more than 1 consecutive days (prec)";
        return false;
    }

    return true;
}


bool getLastDateDbMeteo(const QSqlDatabase &dbMeteo, const QString &table, const QString &year, QDate &lastDate, QString &errorStr)
{
    errorStr = "";

    QSqlQuery query(dbMeteo);
    QString statement = QString("SELECT * FROM `%1` WHERE strftime('%Y', date) = :year ORDER BY date DESC").arg(table);
    query.prepare(statement);
    query.bindValue(":year", year);

    if (! query.exec())
    {
        errorStr = query.lastError().text();
        return false;
    }

    query.first();
    if (! query.isValid())
    {
        errorStr = query.lastError().text();
        return false;
    }
    else
    {
        getValue(query.value("date"), &lastDate);
        return true;
    }
}


bool getLastDateGrid(const QSqlDatabase &dbMeteo, const QString &table, const QString &fieldTime,
                     const QString &year, QDate &lastDate, QString &errorStr)
{
    errorStr = "";
    QSqlQuery qry(dbMeteo);

    QString statement = QString("SELECT * FROM `%1` WHERE DATE_FORMAT(`%2`,'%Y') = '%3' ORDER BY `%2` DESC").arg(table, fieldTime, year);
    if(! qry.exec(statement) )
    {
        errorStr = qry.lastError().text();
        return false;
    }
    else
    {
        qry.first();
        getValue(qry.value(fieldTime), &lastDate);
        return true;
    }
}


bool checkYearMeteoGrid(const QSqlDatabase &dbMeteo, const QString &tableD, const QString &fieldTime,
                        int varCodeTmin, int varCodeTmax, int varCodePrec, const QString &yearStr, QString &error)
{
    QSqlQuery qry(dbMeteo);
    error = "";

    // count valid temp and prec
    QString statement = QString("SELECT COUNT(`%1`) FROM `%2` WHERE DATE_FORMAT(`%1`,'%Y') = '%3'")
                            .arg(fieldTime, tableD, yearStr);
    statement += QString(" AND ( (VariableCode = %1 AND Value >= %2 AND Value <= %3)")
                     .arg(varCodeTmin).arg(TMIN_MIN, 0, 'f', 1).arg(TMIN_MAX, 0, 'f', 1);
    statement += QString(" OR (VariableCode = %1 AND Value >= %2 AND Value <= %3)")
                     .arg(varCodeTmax).arg(TMAX_MIN, 0, 'f', 1).arg(TMAX_MAX, 0, 'f', 1);
    statement += QString(" OR (VariableCode = %1 AND Value >= %2) )")
                     .arg(varCodePrec).arg(PREC_MIN, 0, 'f', 1);

    if (! qry.exec(statement))
    {
        error = qry.lastError().text();
        return false;
    }
    qry.first();
    if (! qry.isValid())
    {
        error = qry.lastError().text();
        return false;
    }

    int count;
    getValue(qry.value(0), &count);
    int year = yearStr.toInt();
    QDate temp(year, 1, 1);
    int daysInYear = temp.daysInYear();

    // 3 variables
    if (count / 3 < (daysInYear - MAX_MISSING_TOT_DAYS))
    {
        error = "incomplete year, valid data missing more than MAX_MISSING_DAYS";
        return false;
    }

    // check consecutive missing days (1 missing day allowed for temperature)
    statement = QString("SELECT * FROM `%1` WHERE DATE_FORMAT(`%2`,'%Y') = '%3' AND "
                        "(VariableCode = %4 OR VariableCode = %5 OR VariableCode = %6) "
                        "ORDER BY `%2`")
                    .arg(tableD, fieldTime, yearStr)
                    .arg(varCodeTmin).arg(varCodeTmax).arg(varCodePrec);

    if (! qry.exec(statement))
    {
        error = qry.lastError().text();
        return false;
    }

    qry.first();
    if (! qry.isValid())
    {
        error = qry.lastError().text();
        return false;
    }

    QDate date;
    QDate previousDateTmin(year - 1, 12, 31);
    QDate previousDateTmax(year - 1, 12, 31);
    QDate previousDatePrec(year - 1, 12, 31);
    QDate lastDate(year, 12, 31);
    float tmin = NODATA;
    float tmax = NODATA;
    float prec = NODATA;
    int variableCode = NODATA;

    int invalidTempMin = 0;
    int invalidTempMax = 0;
    int invalidPrec = 0;

    do
    {
        getValue(qry.value(fieldTime), &date);
        getValue(qry.value("VariableCode"), &variableCode);

        if (variableCode == varCodeTmin)
        {
            getValue(qry.value("Value"), &tmin);
            // 2 days missing
            if (previousDateTmin.daysTo(date) > (MAX_MISSING_CONSECUTIVE_DAYS_T + 1))
            {
                error = "incomplete year, missing more than 1 consecutive days";
                return false;
            }
            // 1 day missing, the next one invalid temp
            if ((previousDateTmin.daysTo(date) == (MAX_MISSING_CONSECUTIVE_DAYS_T + 1))
                && (tmin < TMIN_MIN || tmin > TMIN_MAX))
            {
                error = "incomplete year, missing valid data (temp) more than 1 consecutive days";
                return false;
            }
            // no day missing, check valid temp
            if (tmin < TMIN_MIN || tmin > TMIN_MAX)
            {
                invalidTempMin++;
                if (invalidTempMin > 1)
                {
                    error = "incomplete year, missing valid data (temp) more than 1 consecutive days";
                    return false;
                }
            }
            else
            {
                invalidTempMin = 0;
            }
            previousDateTmin = date;
        }
        else if (variableCode == varCodeTmax)
        {
            getValue(qry.value("Value"), &tmax);
            // 2 days missing
            if (previousDateTmax.daysTo(date) > (MAX_MISSING_CONSECUTIVE_DAYS_T + 1))
            {
                error = "incomplete year, missing more than 1 consecutive days";
                return false;
            }
            // 1 day missing, the next one invalid temp
            if ((previousDateTmax.daysTo(date) == (MAX_MISSING_CONSECUTIVE_DAYS_T + 1))
                && (tmax < TMAX_MIN || tmax > TMAX_MAX))
            {
                error = "incomplete year, missing valid data (temp) more than 1 consecutive days";
                return false;
            }
            // no day missing, check valid temp
            if (tmax < TMAX_MIN || tmax > TMAX_MAX)
            {
                invalidTempMax++;
                if (invalidTempMax > 1)
                {
                    error = "incomplete year, missing valid data (temp) more than 1 consecutive days";
                    return false;
                }
            }
            else
            {
                invalidTempMax = 0;
            }
            previousDateTmax = date;
        }
        else if (variableCode == varCodePrec)
        {
            getValue(qry.value("Value"), &prec);
            // check valid prec
            if (prec < 0.f)
            {
                invalidPrec += int(previousDatePrec.daysTo(date));
                // 7 day missing, the next one invalid temp
                if (invalidPrec > MAX_MISSING_CONSECUTIVE_DAYS_PREC)
                {
                    error = "incomplete year, missing valid data (prec) more than 7 consecutive days";
                    return false;
                }
            }
            else
            {
                invalidPrec = 0;
            }
            previousDatePrec = date;
        }

    }
    while (qry.next());

    // check last day (tempMin)
    if (date.daysTo(lastDate) > MAX_MISSING_CONSECUTIVE_DAYS_T
        || (date.daysTo(lastDate) == MAX_MISSING_CONSECUTIVE_DAYS_T && invalidTempMin > 0))
    {
        error = "incomplete year, missing more than 1 consecutive days (tempMin)";
        return false;
    }
    // check last day (tempMax)
    if (date.daysTo(lastDate) > MAX_MISSING_CONSECUTIVE_DAYS_T
        || (date.daysTo(lastDate) == MAX_MISSING_CONSECUTIVE_DAYS_T && invalidTempMax > 0))
    {
        error = "incomplete year, missing more than 1 consecutive days (tempMax)";
        return false;
    }

    // check last day (prec)
    if (date.daysTo(lastDate) > MAX_MISSING_CONSECUTIVE_DAYS_PREC
        || (date.daysTo(lastDate) + invalidPrec > MAX_MISSING_CONSECUTIVE_DAYS_PREC))
    {
        error = "incomplete year, missing more than 1 consecutive days (prec)";
        return false;
    }

    return true;
}


// average of the valid values, NODATA if both are missing
static float averageValidValues(float value1, float value2)
{
    if (isEqual(value1, NODATA))
        return value2;
    if (isEqual(value2, NODATA))
        return value1;

    return (value1 + value2) * 0.5f;
}


bool fillDailyDataCriteria1D(const QSqlDatabase &dbMeteo, const QString &table,
                             Crit3DMeteoPoint &meteoPoint, int year, QString &errorStr)
{
    errorStr = "";
    QSqlQuery query(dbMeteo);
    QString statement = QString("SELECT * FROM `%1` WHERE strftime('%Y', date) = :year").arg(table);

    query.prepare(statement);
    query.bindValue(":year", QString::number(year));

    if (! query.exec())
    {
        errorStr = "Error in fillDailyDataCriteria1D: " + query.lastError().text();
        return false;
    }

    query.first();
    if (! query.isValid())
    {
        errorStr = "Error in fillDailyDataCriteria1D: " + query.lastError().text();
        return false;
    }

    float tmin = NODATA;
    float tmax = NODATA;
    float tavg = NODATA;
    float prec = NODATA;
    float waterTable = NODATA;
    QDate myDate;

    const QList<QString> fieldList = getFieldsUpperCase(query);
    const bool existWatertable = fieldList.contains("WATERTABLE");

    do
    {
        getValue(query.value("date"), &myDate);
        getValue(query.value("tmin"), &tmin);
        getValue(query.value("tmax"), &tmax);
        getValue(query.value("prec"), &prec);

        // Watertable depth [m]
        if (existWatertable)
        {
            getValue(query.value("watertable"), &waterTable);
            if (waterTable < 0.f)
            {
                waterTable = NODATA;
            }
        }
        else
        {
            waterTable = NODATA;
        }

        if (tmin < TMIN_MIN || tmin > TMIN_MAX)
        {
            tmin = NODATA;
        }
        if (tmax < TMAX_MIN || tmax > TMAX_MAX)
        {
            tmax = NODATA;
        }
        if (isEqual(tmin, NODATA) || isEqual(tmax, NODATA))
        {
            tavg = NODATA;
        }
        else
        {
            tavg = (tmin + tmax) * 0.5f;
        }
        if (prec < 0)
        {
            prec = NODATA;
        }

        const Crit3DDate currentDate = getCrit3DDate(myDate);
        meteoPoint.setMeteoPointValueD(currentDate, dailyAirTemperatureMin, tmin);
        meteoPoint.setMeteoPointValueD(currentDate, dailyAirTemperatureMax, tmax);
        meteoPoint.setMeteoPointValueD(currentDate, dailyAirTemperatureAvg, tavg);
        meteoPoint.setMeteoPointValueD(currentDate, dailyPrecipitation, prec);
        meteoPoint.setMeteoPointValueD(currentDate, dailyWaterTableDepth, waterTable);
    }
    while(query.next());

    const QDate firstDate(year, 1, 1);
    const int daysInYear = firstDate.daysInYear();

    // original values (not filled) of the previous day
    float prevTmin = NODATA;
    float prevTmax = NODATA;

    // fill NODATA values with average values of day before and next (or the only valid one).
    // If both are missing the value remains NODATA
    for (int i = 0; i < daysInYear; i++)
    {
        const Crit3DDate currentDate = getCrit3DDate(firstDate.addDays(i));
        tmin = meteoPoint.getMeteoPointValueD(currentDate, dailyAirTemperatureMin);
        tmax = meteoPoint.getMeteoPointValueD(currentDate, dailyAirTemperatureMax);
        tavg = meteoPoint.getMeteoPointValueD(currentDate, dailyAirTemperatureAvg);
        prec = meteoPoint.getMeteoPointValueD(currentDate, dailyPrecipitation);

        const float originalTmin = tmin;
        const float originalTmax = tmax;

        if (isEqual(tmin, NODATA))
        {
            const float nextTmin = (i < daysInYear-1)
            ? meteoPoint.getMeteoPointValueD(currentDate.addDays(1), dailyAirTemperatureMin) : NODATA;
            tmin = averageValidValues(prevTmin, nextTmin);
            meteoPoint.setMeteoPointValueD(currentDate, dailyAirTemperatureMin, tmin);
        }

        if (isEqual(tmax, NODATA))
        {
            const float nextTmax = (i < daysInYear-1)
            ? meteoPoint.getMeteoPointValueD(currentDate.addDays(1), dailyAirTemperatureMax) : NODATA;
            tmax = averageValidValues(prevTmax, nextTmax);
            meteoPoint.setMeteoPointValueD(currentDate, dailyAirTemperatureMax, tmax);
        }

        if (isEqual(tavg, NODATA) && ! isEqual(tmin, NODATA) && ! isEqual(tmax, NODATA))
        {
            tavg = (tmin + tmax) * 0.5f;
            meteoPoint.setMeteoPointValueD(currentDate, dailyAirTemperatureAvg, tavg);
        }

        if (isEqual(prec, NODATA))
        {
            prec = 0;
            meteoPoint.setMeteoPointValueD(currentDate, dailyPrecipitation, prec);
        }

        prevTmin = originalTmin;
        prevTmax = originalTmax;
    }

    return true;
}


/*!
 * \brief Reads daily weather data from a table in criteria-1D format:
 *        (date, tmin, tmax, tavg, prec, et0, watertable)
 * \details Mandatory fields: date, tmin, tmax, prec
 * \details Date format: "yyyy-mm-dd"
 * \return True if data is successfully loaded
 * \note meteoPoint must be initialized before calling this function.
 * \note If maxNrDays = NODATA, all data will be read.
 */
bool readDailyDataCriteria1D(QSqlQuery &query, Crit3DMeteoPoint &meteoPoint, int maxNrDays, QString &errorStr)
{
    constexpr int MAX_MISSING_DAYS = 3;

    const QString meteoID = QString::fromStdString(meteoPoint.id);

    if (meteoPoint.obsDataD.empty())
    {
        errorStr = meteoID + " wrong METEO: meteoPoint is not initialized.";
        return false;
    }

    // first date
    query.first();
    QDate myDate = query.value("date").toDate();
    if (! myDate.isValid())
        return false;

    QDate expectedDate = myDate;
    QDate previousDate = myDate.addDays(-1);

    const QList<QString> fieldList = getFieldsUpperCase(query);
    const bool existEt0 = fieldList.contains("ET0");
    const bool existWatertable = fieldList.contains("WATERTABLE");
    const bool existTavg = fieldList.contains("TAVG");

    float tmin = NODATA;
    float tmax = NODATA;
    float tmed = NODATA;
    float prec = NODATA;            // [mm]
    float et0 = NODATA;             // [mm]
    float waterTable = NODATA;      // [m]
    float previousTmin = NODATA;
    float previousTmax = NODATA;
    float previousWaterTable = NODATA;

    std::vector<QString> wrongDate;

    int nrMissingData = 0;
    int currentIndex = 0;
    do
    {
        myDate = query.value("date").toDate();

        if (! myDate.isValid())
        {
            if (maxNrDays != NODATA && currentIndex < (maxNrDays-1))
            {
                errorStr = meteoID + "Wrong date format: " + query.value("date").toString();
                return false;
            }
            else
            {
                // last value is wrong - skip
                continue;
            }
        }

        if (myDate != previousDate)
        {
            // last assigned values: they must be updated before filling the missing days
            previousTmax = tmax;
            previousTmin = tmin;
            previousWaterTable = waterTable;

            if (myDate != expectedDate)
            {
                if (myDate < expectedDate)
                {
                    errorStr = meteoID + " wrong METEO: dates are not ordered (" + myDate.toString("yyyy-MM-dd") + ").";
                    return false;
                }

                if (expectedDate.daysTo(myDate) > MAX_MISSING_DAYS)
                {
                    errorStr = meteoID + " wrong METEO: too many missing data." + expectedDate.toString();
                    return false;
                }
                else
                {
                    // fill missing data
                    while (myDate != expectedDate && (maxNrDays == NODATA || currentIndex < maxNrDays))
                    {
                        tmin = previousTmin;
                        tmax = previousTmax;
                        tmed = (! isEqual(tmin, NODATA) && ! isEqual(tmax, NODATA)) ? (tmin + tmax) * 0.5f : NODATA;
                        prec = 0;
                        et0 = NODATA;
                        waterTable = previousWaterTable;

                        const Crit3DDate critDate = getCrit3DDate(expectedDate);
                        const int obsIndex = meteoPoint.obsDataD[0].date.daysTo(critDate);

                        if (obsIndex >= 0 && obsIndex < int(meteoPoint.obsDataD.size()))
                        {
                            meteoPoint.setMeteoPointValueD(critDate, dailyAirTemperatureMin, tmin);
                            meteoPoint.setMeteoPointValueD(critDate, dailyAirTemperatureMax, tmax);
                            meteoPoint.setMeteoPointValueD(critDate, dailyAirTemperatureAvg, tmed);
                            meteoPoint.setMeteoPointValueD(critDate, dailyPrecipitation, prec);
                            meteoPoint.setMeteoPointValueD(critDate, dailyReferenceEvapotranspirationHS, et0);
                            meteoPoint.setMeteoPointValueD(critDate, dailyWaterTableDepth, waterTable);
                        }
                        else
                        {
                            errorStr = meteoID + " wrong METEO: index out of range.";
                            return false;
                        }

                        wrongDate.push_back(expectedDate.toString("yyyy-MM-dd"));
                        expectedDate = expectedDate.addDays(1);
                        currentIndex++;
                    }

                    if (maxNrDays != NODATA && currentIndex >= maxNrDays)
                        break;
                }
            }

            // mandatory variables
            getValue(query.value("tmin"), &tmin);
            getValue(query.value("tmax"), &tmax);
            getValue(query.value("prec"), &prec);

            // check
            if (prec < 0.f) prec = NODATA;
            if ((tmin < TMIN_MIN) || (tmin > TMIN_MAX)) tmin = NODATA;
            if ((tmax < TMAX_MIN) || (tmax > TMAX_MAX)) tmax = NODATA;

            if (isEqual(tmin, NODATA) || isEqual(tmax, NODATA) || isEqual(prec, NODATA))
            {
                wrongDate.push_back(myDate.toString("yyyy-MM-dd"));
                if (nrMissingData < MAX_MISSING_DAYS)
                {
                    if (isEqual(tmin, NODATA)) tmin = previousTmin;
                    if (isEqual(tmax, NODATA)) tmax = previousTmax;
                    if (isEqual(prec, NODATA)) prec = 0;
                    nrMissingData++;
                }
                else
                {
                    errorStr = meteoID + " wrong METEO: too many missing data " + myDate.toString();
                    return false;
                }
            }
            else nrMissingData = 0;

            // NOT mandatory variables

            // TAVG [°C]
            const float computedTavg = (! isEqual(tmin, NODATA) && ! isEqual(tmax, NODATA))
                                       ? (tmin + tmax) * 0.5f : NODATA;
            if (existTavg)
            {
                getValue(query.value("tavg"), &tmed);
                if (isEqual(tmed, NODATA) || (tmed < TMIN_MIN) || (tmed > TMAX_MAX))
                    tmed = computedTavg;
            }
            else
                tmed = computedTavg;

            // ET0 [mm]
            if (existEt0)
            {
                getValue(query.value("et0"), &et0);
                if ((et0 < 0.f) || (et0 > 10.f))
                    et0 = NODATA;
            }
            else et0 = NODATA;

            // Watertable depth [m]
            if (existWatertable)
            {
                getValue(query.value("watertable"), &waterTable);
                if (waterTable < 0.f)
                    waterTable = NODATA;
            }
            else
            {
                waterTable = NODATA;
            }

            const Crit3DDate crit3Date = getCrit3DDate(myDate);
            const int obsIndex = meteoPoint.obsDataD[0].date.daysTo(crit3Date);
            if (obsIndex >= 0 && obsIndex < int(meteoPoint.obsDataD.size()))
            {
                meteoPoint.setMeteoPointValueD(crit3Date, dailyAirTemperatureMin, float(tmin));
                meteoPoint.setMeteoPointValueD(crit3Date, dailyAirTemperatureMax, float(tmax));
                meteoPoint.setMeteoPointValueD(crit3Date, dailyAirTemperatureAvg, float(tmed));
                meteoPoint.setMeteoPointValueD(crit3Date, dailyPrecipitation, float(prec));
                meteoPoint.setMeteoPointValueD(crit3Date, dailyReferenceEvapotranspirationHS, float(et0));
                meteoPoint.setMeteoPointValueD(crit3Date, dailyWaterTableDepth, waterTable);
            }
            else
            {
                errorStr = meteoID + " wrong METEO: index out of range.";
                return false;
            }

            previousDate = myDate;
            expectedDate = myDate.addDays(1);
            currentIndex++;
        }

    } while( (maxNrDays == NODATA || currentIndex < maxNrDays) && query.next() );

    if (wrongDate.size() > 0)
    {
        errorStr = "WARNING on meteo table: " + meteoID + "\n";
        errorStr += "Wrong or missing data: ";
        for (unsigned int i = 0; i < wrongDate.size(); i++)
        {
            errorStr += wrongDate[i];
            if (i < (wrongDate.size() - 1))
                errorStr += ", ";
        }
    }

    return true;
}


// typical duration of precipitation [hours]
int getDurationOfPrecipitation(int month, double latitude)
{
    int precDuration = 16;      // [hours] winter

    if (latitude > 0)
    {
        switch (month)
        {
        case 4:     // April
        case 5:     // May
        case 9:     // September
        case 10:    // October
            precDuration = 8;
            break;
        case 6:     // June
            precDuration = 4;
            break;
        case 7:     // July
        case 8:     // August
            precDuration = 2;   // summer convective thunderstorms
            break;
        }
    }
    else
    {
        // south hemisphere
        switch (month)
        {
        case 10: case 11: case 3: case 4:
            precDuration = 8;
            break;
        case 12:
            precDuration = 4;
            break;
        case 1: case 2:
            precDuration = 2;
            break;
        }
    }

    return precDuration;
}