#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QtSerialPort/QSerialPort>
#include <QtSerialPort/QSerialPortInfo>
#include <QVector>
#include <QTimer>
#include <QDateTime>
#include <QLabel>
#include "qcustomplot.h"  // 添加这个头文件来解决QCPGraph未声明的问题
#include "SerialSettingsDialog.h"
#include <QElapsedTimer>

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    // 串口控制相关槽函数
    void on_actionSerialSettings_triggered();
    void on_actionOpenPort_triggered();
    void on_actionClosePort_triggered();
    void readSerialData();
    void handleSerialError(QSerialPort::SerialPortError error);

    // 数据发送相关槽函数
    void on_sendButton_clicked();
    void on_clearSendButton_clicked();
    void sendRepeatData();

    // 数据接收相关槽函数
    void on_clearReceiveButton_clicked();
    void on_saveDataButton_clicked();
    void on_importDataButton_clicked();  // 新增导入数据槽函数

    // 图表控制相关槽函数
    void on_actionStartPlot_triggered();
    void on_actionPausePlot_triggered();
    void on_actionClearGraph_triggered();
    void on_addCurveButton_clicked();
    void on_removeCurveButton_clicked();
    void on_editCurveButton_clicked();
    void on_exportGraphButton_clicked();

    // 图表更新
    void updatePlot();
    void onMouseMove(QMouseEvent *event);
    void initCursorTracer();
    void handleSelectionRectChanged(QRect rect, QMouseEvent *event);
    void onAxisRangeChanged(const QCPRange &newRange);
    void onPlotMousePress(QMouseEvent *event);

protected:
    // 事件过滤器
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    Ui::MainWindow *ui;

    // 串口相关成员
    QSerialPort *serialPort;
    SerialSettingsDialog *serialSettingsDialog;
    QLabel *serialStatusLabel;
    QByteArray receiveBuffer;
    QString lineBuffer;         // 用于暂存不完整的行

    // 图表相关成员
    QTimer *plotTimer;
    QVector<QVector<double>> dataBuffer;    // 存储各曲线的数据
    QVector<QString> curveNames;            // 曲线名称
    QVector<QColor> curveColors;            // 曲线颜色
    QVector<bool> curveVisible;             // 曲线是否可见
    QVector<QCPGraph*> curves;              // 曲线指针
    int dataPointCount;                     // 数据点计数
    bool isPlotting;                        // 是否正在绘图

    // 数据发送相关成员
    QTimer *sendTimer;                      // 重复发送定时器

    // 初始化函数
    void initSerialPort();
    void initCustomPlot();
    void initStatusBar();
    void connectSignals();

    // 辅助函数
    void updateSerialPortStatus(bool isOpen);
    void processReceivedData(const QByteArray &data);
    void parseDataForPlot(const QString &data);
    void addDataToPlot(const QVector<double> &values);
    QByteArray hexStringToByteArray(const QString &hexString);
    QString byteArrayToHexString(const QByteArray &data);
    void loadSettings();
    void saveSettings();


    // 新增文件处理函数
    QString generateTimestampedFilename(const QString &basePath, const QString &extension);
    bool saveDataToFile(const QString &fileName, bool asCSV = false);
    bool importDataFromFile(const QString &fileName);
    void parseImportedData(const QString &fileContent, bool isCsv);

    static bool firstPlot;
    // 游标相关
    QCPItemTracer *cursorTracer;       // 曲线追踪器
    QCPItemText *cursorLabel;          // 坐标显示标签
    QCPItemStraightLine *vCursorLine;  // 垂直光标线
    QCPItemStraightLine *hCursorLine;  // 水平光标线
    int closestGraph;                  // 最近的图像索引
    bool tracerVisible= false;                // 追踪器是否可见
    bool cursorInPlot= false;                 // 光标是否在图表内
    QCPRange initialXRange;
    QCPRange initialYRange;
    bool autoScroll= true;
    bool userManualZoom = false;
    QCPRange manualRange;            // 记录用户放大时的 X 轴范围
    int lastDataCountAtManualZoom = 0; // 记录放大时的第一个数据点索引（通常为 dataBuffer[0].size()）
    QElapsedTimer doubleClickTimer; // Timer to track double click events
    const int doubleClickTimeout = 500; // milliseconds
    QElapsedTimer replotTimer;
    const int minReplotInterval = 50; // ms, adjust based on your needs
    bool importDialogActive = false;
};

#endif // MAINWINDOW_H
