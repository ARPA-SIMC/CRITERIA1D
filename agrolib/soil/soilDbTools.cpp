#include "soil.h"
#include "soilDbTools.h"
#include "commonConstants.h"
#include "basicMath.h"
#include "utilities.h"
#include "furtherMathFunctions.h"

#include <cmath>

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QUuid>
#include <QVariant>
#include <QFile>


bool openDbSoil(const QString &dbSoilName, QSqlDatabase &dbSoil, QString &errorStr)
{
    if (! QFile(dbSoilName).exists())
    {
        errorStr = "Soil database doesn't exist:\n" + dbSoilName;
        return false;
    }

    const QString connectionName = QUuid::createUuid().toString();
    dbSoil = QSqlDatabase::addDatabase("QSQLITE", connectionName);
    dbSoil.setDatabaseName(dbSoilName);

    if (! dbSoil.open())
    {
        errorStr = "Connection with database fail";
        dbSoil = QSqlDatabase();
        QSqlDatabase::removeDatabase(connectionName);
        return false;
    }

    return true;
}


bool loadGeotechnicsParameters(const QSqlDatabase &dbSoil,
                               std::vector<soil::Crit3DGeotechnicsClass> &geotechnicsClassList,
                               QString &errorStr)
{
    constexpr int expectedClasses = 18;
    if (geotechnicsClassList.size() <= expectedClasses)
    {
        errorStr = "Geotechnics class list is too small (19 elements required for 1..18 indexing).";
        return false;
    }

    QString queryString = "SELECT id_class, effective_cohesion, friction_angle FROM geotechnics ORDER BY id_class";
    QSqlQuery query(dbSoil);

    if (! query.exec(queryString))
    {
        errorStr = query.lastError().text();
        return false;
    }

    if (! query.last())
    {
        errorStr = "Table geotechnics: missing data.";
        return false;
    }

    int tableSize = query.at() + 1;     // SQLITE doesn't support SIZE
    if (tableSize != expectedClasses)
    {
        errorStr = "Table geotechnics: wrong number of soil classes (must be 18).";
        return false;
    }

    query.first();
    do
    {
        bool isOk = false;
        int id = query.value("id_class").toInt(&isOk);
        if (! isOk || id < 1 || id >= static_cast<int>(geotechnicsClassList.size()))
        {
            errorStr = "Table geotechnics: \nWrong id_class: " + query.value("id_class").toString();
            return false;
        }

        getValue(query.value("effective_cohesion"), &(geotechnicsClassList[id].effectiveCohesion));     // [kPa]
        getValue(query.value("friction_angle"), &(geotechnicsClassList[id].frictionAngle));             // [°]
    }
    while (query.next());

    return true;
}


bool loadVanGenuchtenParameters(const QSqlDatabase &dbSoil,
                                std::vector<soil::Crit3DTextureClass> &textureClassList,
                                QString &errorStr)
{
    constexpr int expectedTextureClasses = 12;

    // 1-based indexing [1..12] requires size >= 13
    if (textureClassList.size() <= expectedTextureClasses)
    {
        errorStr = "Texture class list is too small (13 elements required for 1..12 indexing)";
        return false;
    }

    const QString queryString =
        "SELECT id_texture, texture, alpha, n, he, theta_r, theta_s, k_sat, l "
        "FROM van_genuchten ORDER BY id_texture";

    QSqlQuery query(dbSoil);

    if (! query.exec(queryString))
    {
        errorStr = "Table van_genuchten:\n" + query.lastError().text();
        return false;
    }

    if (! query.last())
    {
        errorStr = "Table van_genuchten is empty";
        return false;
    }

    const int tableSize = query.at() + 1;

    if (tableSize != expectedTextureClasses)
    {
        errorStr = "Table van_genuchten: wrong number of soil textures "
                   "(expected " + QString::number(expectedTextureClasses) + ")";
        return false;
    }

    if (! query.first())
    {
        errorStr = "Unable to read first record from van_genuchten table";
        return false;
    }

    do
    {
        bool isOk = false;
        const int id = query.value(0).toInt(&isOk);

        if (!isOk)
        {
            errorStr = "Table van_genuchten:\nWrong texture ID: "
                       + query.value(0).toString();
            return false;
        }

        if (id < 1 || id >= static_cast<int>(textureClassList.size()))
        {
            errorStr = "Table van_genuchten:\nInvalid texture ID: "
                       + QString::number(id);
            return false;
        }

        // check required numeric values
        double value;
        for (int j = 2; j <= 8; j++)
        {
            if (! getValue(query.value(j), &value))
            {
                errorStr = "Table van_genuchten: missing data in soil texture: "
                           + QString::number(id);
                return false;
            }
        }

        const double alpha = query.value(2).toDouble();
        const double n = query.value(3).toDouble();
        const double he = query.value(4).toDouble();

        if (n <= 1.0)
        {
            errorStr = "Table van_genuchten: invalid n parameter for texture "
                       + QString::number(id);
            return false;
        }

        auto &texture = textureClassList[id];

        texture.classNameUSDA = query.value(1).toString().toStdString();

        texture.vanGenuchten.alpha = alpha;
        texture.vanGenuchten.n = n;
        texture.vanGenuchten.he = he;

        // (fixed) m = 1 - 1/n
        const double m = 1. - 1. / n;
        texture.vanGenuchten.m = m;
        texture.vanGenuchten.isRestricted = true;

        // correction factor for air entry pressure
        texture.vanGenuchten.sc = std::pow(1.0 + std::pow(alpha * he, n), -texture.vanGenuchten.m);

        texture.vanGenuchten.thetaR = query.value(5).toDouble();

        // reference theta at saturation
        texture.vanGenuchten.refThetaS = query.value(6).toDouble();
        texture.vanGenuchten.thetaS = texture.vanGenuchten.refThetaS;

        texture.waterConductivity.kSat = query.value(7).toDouble();
        texture.waterConductivity.l = query.value(8).toDouble();

        const double Y = std::pow(texture.vanGenuchten.sc, 1.0 / m);
        const double p = m + 1. / n;
        const double q = 1. - 1. / n;
        texture.waterConductivity.denominator_closed = 1.0 - std::pow(1.0 - Y, m);
        if (Y >= 1.0 - EPSILON && q > 0.0)
            texture.waterConductivity.denominator_free = std::tgamma(p) * std::tgamma(q) / std::tgamma(p + q);
        else
            texture.waterConductivity.denominator_free = interpolation::mualemIntegral(Y, p, n);
    }
    while (query.next());

    return true;
}


bool loadDriessenParameters(const QSqlDatabase &dbSoil,
                            std::vector<soil::Crit3DTextureClass> &textureClassList,
                            QString &errorStr)
{
    constexpr int expectedTextureClasses = 12;
    if (textureClassList.size() <= expectedTextureClasses)
    {
        errorStr = "Texture class list is too small (13 elements required for 1..12 indexing)";
        return false;
    }

    QString queryString = "SELECT id_texture, k_sat, grav_conductivity, max_sorptivity";
    queryString += " FROM driessen ORDER BY id_texture";

    QSqlQuery query(dbSoil);
    if (! query.exec(queryString))
    {
        errorStr = "Table soil_driessen\n" + query.lastError().text();
        return false;
    }

    if (! query.last())
    {
        errorStr = "Table soil_driessen is empty";
        return false;
    }

    int tableSize = query.at() + 1;     // SQLITE doesn't support SIZE
    if (tableSize != expectedTextureClasses)
    {
        errorStr = "Table soil_driessen: wrong number of soil textures (must be 12)";
        return false;
    }

    // read values
    float myValue;
    query.first();
    do
    {
        bool isOk = false;
        int id = query.value(0).toInt(&isOk);
        if (! isOk || id < 1 || id >= static_cast<int>(textureClassList.size()))
        {
            errorStr = "Table soil_driessen: invalid texture ID: " + query.value(0).toString();
            return false;
        }

        // check data
        for (int j = 0; j <= 3; j++)
        {
            if (! getValue(query.value(j), &myValue))
            {
                errorStr = "Table soil_driessen: missing data in soil texture:" + QString::number(id);
                return false;
            }
        }

        textureClassList[id].Driessen.k0 = query.value("k_sat").toDouble();
        textureClassList[id].Driessen.gravConductivity = query.value("grav_conductivity").toDouble();
        textureClassList[id].Driessen.maxSorptivity = query.value("max_sorptivity").toDouble();

    } while(query.next());

    return true;
}


bool loadSoilInfo(const QSqlDatabase &dbSoil, const QString &soilCode, soil::Crit3DSoil &mySoil, QString &errorStr)
{
    if (soilCode.isEmpty())
    {
        errorStr = "soilCode missing";
        return false;
    }

    QSqlQuery qry(dbSoil);
    qry.prepare("SELECT * FROM soils WHERE soil_code = :soil_code");
    qry.bindValue(":soil_code", soilCode);

    if (! qry.exec())
    {
        errorStr = qry.lastError().text();
        return false;
    }
    else
    {
        QString name;
        if (qry.next())
        {
            getValue(qry.value("name"), &name);
            mySoil.name = name.toStdString();
            mySoil.code = soilCode.toStdString();
            return true;
        }
        else
        {
            errorStr = "soilCode not found: " + soilCode;
            return false;
        }
    }
}


bool loadSoilData(const QSqlDatabase &dbSoil, const QString &soilCode, soil::Crit3DSoil &mySoil, QString &errorStr)
{
    QSqlQuery query(dbSoil);
    query.prepare("SELECT * FROM horizons WHERE soil_code = :soil_code ORDER BY horizon_nr");
    query.bindValue(":soil_code", soilCode);

    if (! query.exec())
    {
        errorStr = "dbSoil error: " + query.lastError().text();
        return false;
    }

    if (! query.last())
    {
        // missing data
        mySoil.initialize(soilCode.toStdString(), 0);
        errorStr = "soil_code:" + soilCode + " has no horizons.";
        return false;
    }

    int nrHorizons = query.at() + 1;     // SQLITE doesn't support SIZE
    mySoil.initialize(soilCode.toStdString(), nrHorizons);

    // NEW fields for slope stability, not present in old databases
    const QList<QString> fieldList = getFields(query);
    const bool hasCohesion = fieldList.contains("effective_cohesion");
    const bool hasFriction = fieldList.contains("friction_angle");

    unsigned int i = 0;
    double sand, silt, clay;
    double organicMatter, coarseFragments, lowerDepth, upperDepth, bulkDensity, theta_sat, ksat;

    query.first();
    do
    {
        // horizon number
        mySoil.horizon[i].dbData.horizonNr = query.value("horizon_nr").toInt();

        // upper and lower depth [cm]
        getValue(query.value("upper_depth"), &upperDepth);
        getValue(query.value("lower_depth"), &lowerDepth);
        mySoil.horizon[i].dbData.upperDepth = upperDepth;
        mySoil.horizon[i].dbData.lowerDepth = lowerDepth;

        // sand silt clay [%]
        getValue(query.value("sand"), &sand);
        getValue(query.value("silt"), &silt);
        getValue(query.value("clay"), &clay);
        // check
        if (! isEqual(sand, NODATA) && ! isEqual(silt, NODATA) && ! isEqual(clay, NODATA) && (sand + silt + clay) <= 1.01)
        {
            sand *= 100;
            silt *= 100;
            clay *= 100;
        }
        mySoil.horizon[i].dbData.sand = sand;
        mySoil.horizon[i].dbData.silt = silt;
        mySoil.horizon[i].dbData.clay = clay;

        // coarse fragments and organic matter [%]
        getValue(query.value("coarse_fragment"), &coarseFragments);
        getValue(query.value("organic_matter"), &organicMatter);
        mySoil.horizon[i].dbData.coarseFragments = coarseFragments;
        mySoil.horizon[i].dbData.organicMatter = organicMatter;

        // bulk density [g/cm3]
        getValue(query.value("bulk_density"), &bulkDensity);
        mySoil.horizon[i].dbData.bulkDensity = bulkDensity;

        // theta sat [m3/m3]
        getValue(query.value("theta_sat"), &theta_sat);
        mySoil.horizon[i].dbData.thetaSat = theta_sat;

        // saturated conductivity [cm day-1]
        getValue(query.value("k_sat"), &ksat);
        mySoil.horizon[i].dbData.kSat = ksat;

        double value = NODATA;
        if (hasCohesion && getValue(query.value("effective_cohesion"), &value))
            mySoil.horizon[i].dbData.effectiveCohesion = value;

        value = NODATA;
        if (hasFriction && getValue(query.value("friction_angle"), &value))
            mySoil.horizon[i].dbData.frictionAngle = value;

        i++;

    } while(query.next());

    query.clear();

    // Read water retention data
    query.prepare("SELECT * FROM water_retention WHERE soil_code = :soil_code ORDER BY horizon_nr, water_potential");
    query.bindValue(":soil_code", soilCode);
    if (! query.exec() || ! query.last())
        return true;

    soil::Crit3DWaterRetention waterRetention;
    query.first();
    do
    {
        int horizonNr = query.value("horizon_nr").toInt();
        if (horizonNr > 0 && horizonNr <= mySoil.nrHorizons())
        {
            // water_potential must be positive
            waterRetention.water_potential = std::fabs(query.value("water_potential").toDouble());  // [kPa]
            waterRetention.water_content = query.value("water_content").toDouble();                 // [m3 m-3]

            i = horizonNr - 1;
            mySoil.horizon[i].dbData.waterRetention.push_back(waterRetention);
        }
    } while(query.next());

    query.clear();

    return true;
}


bool loadSoil(const QSqlDatabase &dbSoil, const QString &soilCode, soil::Crit3DSoil &mySoil,
              const std::vector<soil::Crit3DTextureClass> &textureClassList,
              const std::vector<soil::Crit3DGeotechnicsClass> &geotechnicsClassList,
              const soil::Crit3DFittingOptions &fittingOptions, QString& errorStr)
{
    if (! loadSoilInfo(dbSoil, soilCode, mySoil, errorStr))
    {
        return false;
    }

    if (! loadSoilData(dbSoil, soilCode, mySoil, errorStr))
    {
        return false;
    }

    errorStr = "";
    bool isFirstError = true;
    int firstWrongIndex = NODATA;
    for (int i = 0; i < mySoil.nrHorizons(); i++)
    {
        std::string horizonError;
        if (! soil::setHorizon(mySoil.horizon[i], textureClassList, geotechnicsClassList, fittingOptions, horizonError))
        {
            if (isFirstError)
            {
                firstWrongIndex = i;
                isFirstError = false;
            }
            else
            {
                if (horizonError != "")
                    errorStr += "\n";
            }

            if (horizonError != "")
            {
                errorStr += "soil_code: " + soilCode
                            + " horizon nr." + QString::number(mySoil.horizon[i].dbData.horizonNr)
                            + " " + QString::fromStdString(horizonError);
            }
        }
        else if (! horizonError.empty())
        {
            // warning (not fatal)
            if (! errorStr.isEmpty())
                errorStr += "\n";

            errorStr += "soil_code: " + soilCode
                        + " horizon nr." + QString::number(mySoil.horizon[i].dbData.horizonNr)
                        + " " + QString::fromStdString(horizonError);
        }
    }

    // check total depth
    // errors on the last horizon is tolerated (bedrock)
    if (mySoil.nrHorizons() > 0)
    {
        if (firstWrongIndex != NODATA)
        {
            if (mySoil.nrHorizons() == 1 || firstWrongIndex == 0)
            {
                return false;
            }
            else
            {
                mySoil.horizon.resize(firstWrongIndex);
            }
        }

        if (mySoil.lastHorizon() >= 0)
        {
            mySoil.totalDepth = mySoil.horizon[mySoil.lastHorizon()].lowerDepth;
        }
    }
    else
    {
        mySoil.totalDepth = 0;
        errorStr = "soil_code: " + soilCode + " has no horizons.";
    }

    return true;
}


bool updateSoilData(const QSqlDatabase &dbSoil, const QString &soilCode, soil::Crit3DSoil &mySoil, QString &errorStr)
{
    if (soilCode.isEmpty())
    {
        errorStr = "soilCode missing";
        return false;
    }

    QSqlDatabase db(dbSoil);
    QSqlQuery qry(db);

    // check slopeStability
    bool isSlopeStability = false;
    if (qry.exec("SELECT * FROM horizons LIMIT 1"))
    {
        QList<QString> fieldList = getFields(qry);
        if (fieldList.contains("effective_cohesion") && fieldList.contains("friction_angle"))
        {
            isSlopeStability = true;
        }
    }

    const bool hasTx = db.transaction();

    // delete all row from table horizons of soil:soilCode
    qry.prepare("DELETE FROM horizons WHERE soil_code = :soil_code");
    qry.bindValue(":soil_code", soilCode);

    if (! qry.exec())
    {
        errorStr = qry.lastError().text();
        if (hasTx) db.rollback();
        return false;
    }

    if (mySoil.nrHorizons() == 0)
    {
        if (hasTx) db.commit();
        return true;
    }

    // insert new rows
    if (isSlopeStability)
    {
        qry.prepare("INSERT INTO horizons (soil_code, horizon_nr, upper_depth, lower_depth, coarse_fragment, organic_matter,"
                    " sand, silt, clay, bulk_density, theta_sat, k_sat, effective_cohesion, friction_angle)"
                    " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    }
    else
    {
        qry.prepare("INSERT INTO horizons (soil_code, horizon_nr, upper_depth, lower_depth, coarse_fragment, organic_matter,"
                    " sand, silt, clay, bulk_density, theta_sat, k_sat)"
                    " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    }

    QVariantList soil_code;
    QVariantList horizon_nr;
    QVariantList upper_depth;
    QVariantList lower_depth;
    QVariantList coarse_fragment;
    QVariantList organic_matter;
    QVariantList sand;
    QVariantList silt;
    QVariantList clay;
    QVariantList bulk_density;
    QVariantList theta_sat;
    QVariantList k_sat;
    QVariantList effective_cohesion;
    QVariantList friction_angle;

    for (int i = 0; i < mySoil.nrHorizons(); i++)
    {
        soil_code << soilCode;
        horizon_nr << i + 1;
        upper_depth << mySoil.horizon[i].dbData.upperDepth;
        lower_depth << mySoil.horizon[i].dbData.lowerDepth;
        sand << mySoil.horizon[i].dbData.sand;
        silt << mySoil.horizon[i].dbData.silt;
        clay << mySoil.horizon[i].dbData.clay;

        if (! isEqual(mySoil.horizon[i].dbData.coarseFragments, NODATA))
            coarse_fragment << mySoil.horizon[i].dbData.coarseFragments;
        else
            coarse_fragment << QVariant();

        if (! isEqual(mySoil.horizon[i].dbData.organicMatter, NODATA))
            organic_matter << mySoil.horizon[i].dbData.organicMatter;
        else
            organic_matter << QVariant();

        if (! isEqual(mySoil.horizon[i].dbData.bulkDensity, NODATA))
            bulk_density << mySoil.horizon[i].dbData.bulkDensity;
        else
            bulk_density << QVariant();

        if (! isEqual(mySoil.horizon[i].dbData.thetaSat, NODATA))
            theta_sat << mySoil.horizon[i].dbData.thetaSat;
        else
            theta_sat << QVariant();

        if (! isEqual(mySoil.horizon[i].dbData.kSat, NODATA))
            k_sat << mySoil.horizon[i].dbData.kSat;
        else
            k_sat << QVariant();

        if (! isEqual(mySoil.horizon[i].dbData.effectiveCohesion, NODATA))
            effective_cohesion << mySoil.horizon[i].dbData.effectiveCohesion;
        else
            effective_cohesion << QVariant();

        if (! isEqual(mySoil.horizon[i].dbData.frictionAngle, NODATA))
            friction_angle << mySoil.horizon[i].dbData.frictionAngle;
        else
            friction_angle << QVariant();
    }

    qry.addBindValue(soil_code);
    qry.addBindValue(horizon_nr);
    qry.addBindValue(upper_depth);
    qry.addBindValue(lower_depth);
    qry.addBindValue(coarse_fragment);
    qry.addBindValue(organic_matter);
    qry.addBindValue(sand);
    qry.addBindValue(silt);
    qry.addBindValue(clay);
    qry.addBindValue(bulk_density);
    qry.addBindValue(theta_sat);
    qry.addBindValue(k_sat);
    if (isSlopeStability)
    {
        qry.addBindValue(effective_cohesion);
        qry.addBindValue(friction_angle);
    }

    if (! qry.execBatch())
    {
        errorStr = qry.lastError().text();
        if (hasTx) db.rollback();
        return false;
    }

    if (hasTx && ! db.commit())
    {
        errorStr = db.lastError().text();
        db.rollback();
        return false;
    }

    return true;
}


bool updateWaterRetentionData(QSqlDatabase &dbSoil, const QString &soilCode, soil::Crit3DSoil &mySoil, int horizonNr, QString &errorStr)
{
    if (soilCode.isEmpty())
    {
        errorStr = "soilCode missing";
        return false;
    }

    if (horizonNr < 1 || horizonNr > mySoil.nrHorizons())
    {
        errorStr = "Invalid horizonNr: " + QString::number(horizonNr);
        return false;
    }

    const bool hasTx = dbSoil.transaction();
    QSqlQuery qry(dbSoil);

    // delete rows from table water_retention of soil:soilCode and horizonNr
    qry.prepare("DELETE FROM water_retention WHERE soil_code = :soil_code AND horizon_nr = :horizon_nr");
    qry.bindValue(":soil_code", soilCode);
    qry.bindValue(":horizon_nr", horizonNr);

    if (! qry.exec())
    {
        errorStr = qry.lastError().text();
        if (hasTx) dbSoil.rollback();
        return false;
    }

    unsigned int horizon_index = unsigned(horizonNr - 1);
    if (mySoil.horizon[horizon_index].dbData.waterRetention.empty())
    {
        if (hasTx) dbSoil.commit();
        return true;
    }

    // insert new rows
    qry.prepare("INSERT INTO water_retention (soil_code, horizon_nr, water_potential, water_content)"
                " VALUES (?, ?, ?, ?)");

    QVariantList soil_code;
    QVariantList horizon_nr;
    QVariantList water_potential;
    QVariantList water_content;

    for (unsigned int i = 0; i < mySoil.horizon[horizon_index].dbData.waterRetention.size(); i++)
    {
        soil_code << soilCode;
        horizon_nr << horizonNr;
        water_potential << mySoil.horizon[horizon_index].dbData.waterRetention[i].water_potential;
        water_content << mySoil.horizon[horizon_index].dbData.waterRetention[i].water_content;
    }

    qry.addBindValue(soil_code);
    qry.addBindValue(horizon_nr);
    qry.addBindValue(water_potential);
    qry.addBindValue(water_content);

    if (! qry.execBatch())
    {
        errorStr = qry.lastError().text();
        if (hasTx) dbSoil.rollback();
        return false;
    }

    if (hasTx && ! dbSoil.commit())
    {
        errorStr = dbSoil.lastError().text();
        dbSoil.rollback();
        return false;
    }

    return true;
}


bool insertSoilData(QSqlDatabase &dbSoil, int soilID, const QString &soilCode, const QString &soilName, const QString &soilInfo, QString &errorStr)
{
    QSqlQuery qry(dbSoil);
    if (soilID == NODATA)
    {
        errorStr = "soilID missing";
        return false;
    }
    if (soilCode.isEmpty())
    {
        errorStr = "soilCode missing";
        return false;
    }
    if (soilName.isEmpty())
    {
        errorStr = "soilName missing";
        return false;
    }

    qry.prepare("INSERT INTO soils (id_soil, soil_code, name, info) VALUES (:id_soil, :soil_code, :name, :info)");
    qry.bindValue(":id_soil", soilID);
    qry.bindValue(":soil_code", soilCode);
    qry.bindValue(":name", soilName);
    qry.bindValue(":info", soilInfo);

    if (! qry.exec())
    {
        errorStr = "Insert new soil failed:\n" + qry.lastError().text();
        return false;
    }

    return true;
}


bool deleteSoilData(QSqlDatabase &dbSoil, const QString &soilCode, QString &errorStr)
{
    if (soilCode.isEmpty())
    {
        errorStr = "soilCode missing";
        return false;
    }

    const bool hasTx = dbSoil.transaction();
    QSqlQuery qry(dbSoil);

    // delete water_retention rows if table exists
    qry.prepare("DELETE FROM water_retention WHERE soil_code = :soil_code");
    qry.bindValue(":soil_code", soilCode);
    qry.exec();

    // delete all row from table horizons of soil:soilCode
    qry.prepare("DELETE FROM horizons WHERE soil_code = :soil_code");
    qry.bindValue(":soil_code", soilCode);

    if (! qry.exec())
    {
        errorStr = qry.lastError().text();
        if (hasTx) dbSoil.rollback();
        return false;
    }

    // delete all row from table soils of soil:soilCode
    qry.prepare("DELETE FROM soils WHERE soil_code = :soil_code");
    qry.bindValue(":soil_code", soilCode);

    if (! qry.exec())
    {
        errorStr = qry.lastError().text();
        if (hasTx) dbSoil.rollback();
        return false;
    }

    if (hasTx && ! dbSoil.commit())
    {
        errorStr = dbSoil.lastError().text();
        dbSoil.rollback();
        return false;
    }

    return true;
}


QString getIdSoilString(const QSqlDatabase &dbSoil, int idSoilNumber, QString &errorStr)
{
    errorStr = "";
    QSqlQuery query(dbSoil);
    query.prepare("SELECT soil_code FROM soils WHERE id_soil = :id_soil");
    query.bindValue(":id_soil", idSoilNumber);

    if (! query.exec())
    {
        errorStr = query.lastError().text();
        return "";
    }

    if (! query.next())
        return "";

    QString idSoilStr;
    getValue(query.value("soil_code"), &idSoilStr);

    return idSoilStr;
}


int getIdSoilNumeric(const QSqlDatabase &dbSoil, QString soilCode, QString &errorStr)
{
    errorStr = "";
    if (soilCode.isEmpty())
        return NODATA;

    QSqlQuery query(dbSoil);
    query.prepare("SELECT id_soil FROM soils WHERE soil_code = :soil_code");
    query.bindValue(":soil_code", soilCode);

    if (! query.exec())
    {
        errorStr = query.lastError().text();
        return NODATA;
    }

    if (! query.next())
        return NODATA;

    int idSoilNumeric = NODATA;
    getValue(query.value("id_soil"), &idSoilNumeric);

    return idSoilNumeric;
}


bool getSoilList(const QSqlDatabase &dbSoil, QList<QString> &soilList, QString &errorStr)
{
    QString queryString = "SELECT DISTINCT soil_code FROM soils ORDER BY soil_code";
    QSqlQuery query(dbSoil);

    if (! query.exec(queryString))
    {
        errorStr = query.lastError().text();
        return false;
    }

    if (! query.first())
        return false;

    QString soilCode;
    do
    {
        getValue(query.value("soil_code"), &soilCode);
        if (soilCode != "")
        {
            soilList.append(soilCode);
        }
    }
    while(query.next());

    return true;
}


bool loadAllSoils(const QString &dbSoilName, std::vector <soil::Crit3DSoil> &soilList,
                  std::vector<soil::Crit3DTextureClass> &textureClassList,
                  std::vector<soil::Crit3DGeotechnicsClass> &geotechnicsClassList,
                  const soil::Crit3DFittingOptions &fittingOptions, QString &errorStr)
{
    QString connectionName;
    bool result = false;
    {
        QSqlDatabase dbSoil;
        if (! openDbSoil(dbSoilName, dbSoil, errorStr)) return false;

        connectionName = dbSoil.connectionName();
        result = loadAllSoils(dbSoil, soilList, textureClassList, geotechnicsClassList, fittingOptions, errorStr);
        dbSoil.close();
    }
    QSqlDatabase::removeDatabase(connectionName);

    return result;
}


bool loadAllSoils(const QSqlDatabase &dbSoil, std::vector <soil::Crit3DSoil> &soilList,
                  std::vector<soil::Crit3DTextureClass> &textureClassList,
                  std::vector<soil::Crit3DGeotechnicsClass> &geotechnicsClassList,
                  const soil::Crit3DFittingOptions &fittingOptions, QString& errorStr)
{
    soilList.clear();

    if (! loadVanGenuchtenParameters(dbSoil, textureClassList, errorStr))
        return false;

    // geotechnics and driessen tables are not mandatory
    loadDriessenParameters(dbSoil, textureClassList, errorStr);
    loadGeotechnicsParameters(dbSoil, geotechnicsClassList, errorStr);
    errorStr = "";

    // query soil list
    QString queryString = "SELECT id_soil, soil_code, name FROM soils";
    QSqlQuery query(dbSoil);

    if (! query.exec(queryString) || ! query.first())
    {
        errorStr = query.lastError().text();
        return false;
    }

    // load soil properties
    QString soilCode;
    int idSoil;
    QString soilName;
    QString wrongSoilsStr = "";

    do
    {
        getValue(query.value("id_soil"), &idSoil);
        getValue(query.value("soil_code"), &soilCode);
        getValue(query.value("name"), &soilName);
        if (idSoil != NODATA && soilCode != "")
        {
            soil::Crit3DSoil mySoil;
            if (loadSoil(dbSoil, soilCode, mySoil, textureClassList, geotechnicsClassList, fittingOptions, errorStr))
            {
                mySoil.id = idSoil;
                mySoil.code = soilCode.toStdString();
                mySoil.name = soilName.toStdString();
                soilList.push_back(mySoil);
            }
            if (errorStr != "")
            {
                wrongSoilsStr += soilCode + ": " + errorStr + "\n";
            }
        }
    }
    while(query.next());

    if (soilList.size() == 0)
    {
        errorStr += "\nMissing soil properties";
        return false;
    }
    else if (wrongSoilsStr != "")
    {
        errorStr = wrongSoilsStr;
    }

    return true;
}
