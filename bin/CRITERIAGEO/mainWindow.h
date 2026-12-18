#ifndef MAINWINDOW_H
#define MAINWINDOW_H

    #include <QMainWindow>
    #include <QtWidgets>

    #include "tileSources/WebTileSource.h"
    #include "Position.h"
    #include "rubberBand.h"

    #include "mapGraphicsRasterUtm.h"
    #include "mapGraphicsShapeObject.h"
    #include "colorLegend.h"
    #include "criteriaGeoProject.h"
    #include "dialogShapeProperties.h"

    namespace Ui
    {
        class MainWindow;
    }


    /*!
     * \brief The MainWindow class
     */
    class MainWindow : public QMainWindow
    {
        Q_OBJECT

    public:

        explicit MainWindow(QWidget *parent = nullptr);
        ~MainWindow() override;

    private slots:
        void updateMaps();
        void mouseMove(QPoint eventPos);

        void on_actionLoadRaster_triggered();
        void on_actionLoadShapefile_triggered();

        void on_actionCompute_Ucm_prevailing_triggered();
        void on_actionCompute_Ucm_intersection_triggered();

        void on_actionExtract_Unit_Crop_Map_list_triggered();
        void on_actionCreate_Shape_file_from_Csv_triggered();

        void on_actionMapOpenStreetMap_triggered();
        void on_actionMapESRISatellite_triggered();
        void on_actionMapStamenTerrain_triggered();
        void on_actionMapGoogle_triggered();
        void on_actionMapGoogleSatellite_triggered();
        void on_actionMapGoogleHybridSatellite_triggered();
        void on_actionMapGoogleTerrain_triggered();
        void on_actionLoadProject_triggered();
        void on_actionOutput_Map_triggered();
        void on_actionClose_Project_triggered();
        void closeGeoProject();

        void on_actionCompute_anomaly_triggered();

        void on_actionAssign_IDCase_triggered();

        // raster
        void on_action_Raster_map_algebra_triggered();

        void on_actionClipRaster_cut_null_values_triggered();
        void on_actionClipRaster_with_raster_mask_triggered();
        void on_actionClipRaster_via_bounding_box_triggered();

        void on_actionReplace_values_with_raster_mask_triggered();
        void on_actionDelete_a_range_of_values_raster_triggered();

        // shape
        void on_actionRasterizeShape_whole_shapefile_triggered();
        void on_actionRasterizeShape_with_raster_mask_triggered();

        void on_actionAssign_shape_prevailing_value_raster_triggered();

        void onActionBreach_depressionsTriggered();

        void onActionExtract_basinTriggered();

    protected:
        /*!
         * \brief mouseReleaseEvent call moveCenter
         * \param event
         */
        void mouseReleaseEvent(QMouseEvent *event) override;

        /*!
         * \brief mouseDoubleClickEvent implements zoom In and zoom Out
         * \param event
         */
        void mouseDoubleClickEvent(QMouseEvent * event) override;

        void mousePressEvent(QMouseEvent *event) override;

        void resizeEvent(QResizeEvent * event) override;

    private:
        Ui::MainWindow* ui;

        // shape info
        QDialog shapeInfoDialog;
        QTextBrowser shapeInfoBrowser;

        // rubber band
        RubberBand *rubberBand;
        QRect rubberBandRect;

        bool isDoubleClick;

        Position* startCenter;
        MapGraphicsScene* mapScene;
        MapGraphicsView* mapView;
        std::vector<RasterUtmObject *> rasterObjList;
        std::vector<MapGraphicsShapeObject *> shapeObjList;

        void setTileSource(WebTileSource::WebTileType tileType);

        bool getRubberBandRect(const QPoint& position, QRect &rect);

        void addRasterObject(GisObject* myObject);
        void addNetcdfObject(GisObject* myObject);
        bool addShapeObject(GisObject* myObject);

        void itemClicked(QListWidgetItem* item);
        void contextMenuRequested(const QPoint &localPos);
        void itemMenuRequested(const QPoint &point);

        void saveRaster(GisObject* myObject);
        void saveShape(GisObject* myObject);
        void removeRaster(GisObject* myObject);
        void removeShape(GisObject* myObject);
        void setShapeStyle(GisObject* myObject, std::string fieldName);
        void setShapeStyle_GUI(GisObject* myObject);
        bool selectShape(const QPoint &screenPos);
        bool exportShapeToRaster_gdal(GisObject* myObject);
        bool exportToNetCDF(GisObject* myObject);

        void rasterStatisticalSummary(GisObject* myObject);

        MapGraphicsShapeObject* getShapeObject(GisObject* myObject);
        RasterUtmObject* getRasterObject(GisObject* myObject);

        QPoint getMapPos(const QPoint& screenPos);
        bool isInsideMap(const QPoint& pos);

        bool moveObject(int index, int direction);

        int getRasterIndex(GisObject *myObject);
        int getShapeIndex(GisObject* myObject);
        int getObjectIndex(GisObject * obj);

        qreal getZValue(GisObject* obj);
        bool setZValue(GisObject* obj, qreal zValue);
        bool swapZValue(GisObject* obj1, GisObject* obj2);

        int getSelectedShapePos();
        int getSelectedRasterPos(bool isInfo);

        void zoomToRaster(GisObject* myObject);
        void zoomToShape(GisObject* myObject);

        gis::Crit3DRasterGrid* selectRaster(const QString &title, QString &rasterFileName, bool &isOk);
    };


#endif // MAINWINDOW_H
