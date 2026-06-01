#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QMessageBox>
#include <QFileDialog>
#include <QDebug>
#include <QColorDialog>
#include <QSettings>
#include <QRandomGenerator>
#include <QInputDialog>
#include <QRegularExpression>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , serialPort(nullptr)
    , serialSettingsDialog(nullptr)
    , plotTimer(nullptr)
    , dataPointCount(0)
    , isPlotting(false)
    , sendTimer(nullptr)
{
    ui->setupUi(this);
    // 初始化组件
    initSerialPort();
    initCustomPlot();
    initStatusBar();
    connectSignals();

    // 加载设置
    loadSettings();

    // 设置窗口标题
    setWindowTitle(tr("Qt串口示波器"));
}

MainWindow::~MainWindow()
{
    // 保存设置
    saveSettings();

    // 关闭串口
    if (serialPort && serialPort->isOpen()) {
        serialPort->close();
    }

    // 停止定时器
    if (plotTimer && plotTimer->isActive()) {
        plotTimer->stop();
    }

    if (sendTimer && sendTimer->isActive()) {
        sendTimer->stop();
    }

    // 释放资源
    delete ui;
    delete serialPort;
    delete serialSettingsDialog;
    delete plotTimer;
    delete sendTimer;
}

// 初始化串口
void MainWindow::initSerialPort()
{
    serialPort = new QSerialPort(this);
    serialSettingsDialog = new SerialSettingsDialog(this);

    // 初始化操作状态
    ui->actionOpenPort->setEnabled(true);
    ui->actionClosePort->setEnabled(false);

    // 连接串口信号
    connect(serialPort, &QSerialPort::readyRead, this, &MainWindow::readSerialData);
    connect(serialPort, &QSerialPort::errorOccurred, this, &MainWindow::handleSerialError);

    // 创建发送定时器
    sendTimer = new QTimer(this);
    sendTimer->setTimerType(Qt::PreciseTimer); // 使用精确定时器
    connect(sendTimer, &QTimer::timeout, this, &MainWindow::sendRepeatData);
}

// 初始化图表
void MainWindow::initCustomPlot()
{
    // Configure QCustomPlot
    ui->customPlot->axisRect()->setupFullAxesBox();

    // Important: Make sure we have exactly the interactions needed
    ui->customPlot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectPlottables | QCP::iSelectAxes);

    // Allow dragging and zooming in all directions
    ui->customPlot->axisRect()->setRangeDrag(Qt::Horizontal | Qt::Vertical);
    ui->customPlot->axisRect()->setRangeZoom(Qt::Horizontal | Qt::Vertical);

    // Set appropriate zoom factor
    ui->customPlot->axisRect()->setRangeZoomFactor(0.85);

    // Critical: Explicitly set selection rect mode to zoom
    ui->customPlot->setSelectionRectMode(QCP::srmZoom);

    // Set selection rect appearance
    if (ui->customPlot->selectionRect()) {
        ui->customPlot->selectionRect()->setPen(QPen(Qt::blue, 1, Qt::DashLine));
        ui->customPlot->selectionRect()->setBrush(QBrush(QColor(0, 0, 255, 50)));
    }

    // Set x and y axis labels
    //ui->customPlot->xAxis->setLabel("时间/样本点");
    //ui->customPlot->yAxis->setLabel("值");

    // Set plot refresh timer
    plotTimer = new QTimer(this);
    plotTimer->setInterval(100); // Default 100ms refresh rate
    connect(plotTimer, &QTimer::timeout, this, &MainWindow::updatePlot);

    // Set plotting state
    isPlotting = false;
    ui->actionStartPlot->setEnabled(true);
    ui->actionPausePlot->setEnabled(false);

    // Initialize cursor tracer
    initCursorTracer();
    ui->customPlot->rescaleAxes();
    initialXRange = ui->customPlot->xAxis->range();
    initialYRange = ui->customPlot->yAxis->range();
    autoScroll = true;
    // 1. Optimize processing by reducing quality for interactions
    ui->customPlot->setNoAntialiasingOnDrag(true);

    // 2. Only paint visible data points
    ui->customPlot->setPlottingHint(QCP::phFastPolylines, true);

    // 3. Optimize the ticker to update less frequently
    ui->customPlot->xAxis->ticker()->setTickCount(5); // Reduce number of ticks
    ui->customPlot->yAxis->ticker()->setTickCount(5);

    // 4. Set the plotting to use adaptive sampling (reduces points in invisible areas)
    for (QCPGraph* graph : curves) {
        if (graph) {
            graph->setAdaptiveSampling(true);
        }
    }

    // Connect to axis range change signals to detect when zoom occurs
    connect(ui->customPlot->xAxis,
            static_cast<void (QCPAxis::*)(const QCPRange &)>(&QCPAxis::rangeChanged),
            this, &MainWindow::onAxisRangeChanged);

    // Connect to mouse press on the plot to handle selection rectangle
    connect(ui->customPlot, &QCustomPlot::mousePress, this, &MainWindow::onPlotMousePress);
}

void MainWindow::onAxisRangeChanged(const QCPRange &newRange)
{
    // This slot is called whenever the x-axis range changes
    // This could be due to selection rect zoom, mouse wheel, etc.

    // Ignore programmatic changes during auto-scroll
    if (autoScroll && !userManualZoom)
        return;

    // Store the new manual range
    manualRange = newRange;

    // If the range changed and we're not in double-click timeout,
    // switch to manual zoom mode
    if (!doubleClickTimer.isValid() || doubleClickTimer.elapsed() > doubleClickTimeout) {
        autoScroll = false;
        userManualZoom = true;

        //qDebug() << "Range changed to:" << newRange.lower << "-" << newRange.upper;
    }
}

void MainWindow::onPlotMousePress(QMouseEvent *event)
{
    // Check if this is a selection rectangle operation
    bool isSelectionRectOp = event->button() == Qt::RightButton ||
                             (event->button() == Qt::LeftButton &&
                              event->modifiers() & Qt::ShiftModifier);

    if (isSelectionRectOp) {
        // This is the start of a selection rectangle operation
        // Mark that we're in selection mode
        //qDebug() << "Selection rectangle operation started";
    }
}

void MainWindow::handleSelectionRectChanged(QRect rect, QMouseEvent *event)
{
    // This will be called whenever the selection rectangle changes
    // We don't need to do anything here as QCustomPlot handles the zooming automatically
    // but this keeps track of when selection rectangle operations occur

    // Only respond to non-empty rectangles when they're finalized (on mouse release)
    if (!rect.isEmpty() && event && event->type() == QEvent::MouseButtonRelease) {
        // Set flags to indicate we're in manual zoom mode
        autoScroll = false;
        userManualZoom = true;

        // Store the current range for future reference
        manualRange = ui->customPlot->xAxis->range();

        qDebug() << "Selection rectangle zoom applied, new range:"
                 << manualRange.lower << "to" << manualRange.upper;
    }
}

// 初始化游标追踪器
void MainWindow::initCursorTracer()
{
    // 初始化十字游标线 - 垂直线
    QCPItemStraightLine *vLine = new QCPItemStraightLine(ui->customPlot);
    vLine->setPen(QPen(QColor(0, 0, 0, 150), 1, Qt::DashLine));
    vLine->setVisible(false);

    // 初始化十字游标线 - 水平线
    QCPItemStraightLine *hLine = new QCPItemStraightLine(ui->customPlot);
    hLine->setPen(QPen(QColor(0, 0, 0, 150), 1, Qt::DashLine));
    hLine->setVisible(false);

    // 初始化追踪器
    cursorTracer = new QCPItemTracer(ui->customPlot);
    cursorTracer->setInterpolating(true);
    cursorTracer->setStyle(QCPItemTracer::tsCircle);
    cursorTracer->setPen(QPen(Qt::black));
    cursorTracer->setBrush(QBrush(Qt::white));
    cursorTracer->setSize(7);
    cursorTracer->setVisible(false);

    // 初始化标签
    cursorLabel = new QCPItemText(ui->customPlot);
    cursorLabel->setPositionAlignment(Qt::AlignLeft | Qt::AlignTop);
    cursorLabel->setPadding(QMargins(5, 5, 5, 5));
    cursorLabel->setBrush(QBrush(QColor(255, 255, 255, 200)));
    cursorLabel->setPen(QPen(Qt::black));
    cursorLabel->setVisible(false);

    // 保存引用
    vCursorLine = vLine;
    hCursorLine = hLine;

    // 初始化变量
    closestGraph = -1;
    tracerVisible = false;
    cursorInPlot = false;

    // 连接鼠标移动信号
    connect(ui->customPlot, &QCustomPlot::mouseMove, this, &MainWindow::onMouseMove);

    // 安装事件过滤器来处理鼠标进入和离开事件
    ui->customPlot->installEventFilter(this);
}

// 事件过滤器实现
bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == ui->customPlot && event->type() == QEvent::MouseButtonDblClick) {
        // Reset zoom to show all data
        autoScroll = true;
        userManualZoom = false;  // Cancel manual zoom state

        // Reset the axes to show all data
        int dataCount = dataBuffer.isEmpty() ? 0 : dataBuffer[0].size();
        if (dataCount >= 1000)
            ui->customPlot->xAxis->setRange(dataCount - 1000, dataCount);
        else
            ui->customPlot->xAxis->setRange(0, dataCount);

        // Force an immediate update
        updatePlot();

        // Start the timer to ignore the subsequent MouseButtonRelease event
        doubleClickTimer.start();

        return true;
    }

    if (watched == ui->customPlot && event->type() == QEvent::MouseButtonPress) {
        QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);

        // Check if this is a selection rectangle operation
        // (usually Right mouse button or Shift+Left in QCustomPlot)
        bool isSelectionRectOp = mouseEvent->button() == Qt::RightButton ||
                                 (mouseEvent->button() == Qt::LeftButton &&
                                  mouseEvent->modifiers() & Qt::ShiftModifier);

        if (!isSelectionRectOp) {
            // For normal left-click (outside of double-click timeout), disable auto-scroll
            if (mouseEvent->button() == Qt::LeftButton &&
                (!doubleClickTimer.isValid() || doubleClickTimer.elapsed() > doubleClickTimeout)) {
                autoScroll = false;
            }
        }

        // Let QCustomPlot handle the event
        return false;
    }

    if (watched == ui->customPlot && event->type() == QEvent::MouseButtonRelease) {
        QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);

        // First check if we're within the double-click timeout period
        if (doubleClickTimer.isValid() && doubleClickTimer.elapsed() <= doubleClickTimeout) {
            // Within double-click timeout, don't change the zoom state
            return false;
        }

        // Get the Qt version and check if we can directly access the selection rect
        QRect selectionRect;
        bool hasSelection = false;

        // Check if we can access the selection rect directly
        if (ui->customPlot->selectionRect()) {
            selectionRect = ui->customPlot->selectionRect()->rect();
            hasSelection = !selectionRect.isEmpty();
        }

        // If this was a selection rectangle operation that completed (non-empty rect)
        if (hasSelection) {
            // A selection zoom operation just completed
            autoScroll = false;
            userManualZoom = true;
            manualRange = ui->customPlot->xAxis->range();

            // Debug output
            qDebug() << "Selection zoom applied, new range:"
                     << manualRange.lower << "to" << manualRange.upper;

            // Give time for the plot to update
            QTimer::singleShot(10, this, [this]() {
                this->updatePlot();
            });
        }
        else if (mouseEvent->button() == Qt::LeftButton) {
            // Just a normal left-button release (not part of selection zoom)
            // Set manual zoom when the left mouse is released
            QCPRange currentRange = ui->customPlot->xAxis->range();
            manualRange = currentRange;
            userManualZoom = true;
        }

        // Let QCustomPlot handle the event
        return false;
    }

    if (watched == ui->customPlot && event->type() == QEvent::Wheel) {
        QWheelEvent *wheelEvent = static_cast<QWheelEvent*>(event);
        QPointF pos = wheelEvent->position();
        double x = ui->customPlot->xAxis->pixelToCoord(pos.x());
        double y = ui->customPlot->yAxis->pixelToCoord(pos.y());
        double factor = (wheelEvent->angleDelta().y() > 0) ? 0.9 : 1.1;
        QCPRange xRange = ui->customPlot->xAxis->range();
        double newXLower = x - (x - xRange.lower) * factor;
        double newXUpper = x + (xRange.upper - x) * factor;
        ui->customPlot->xAxis->setRange(newXLower, newXUpper);
        QCPRange yRange = ui->customPlot->yAxis->range();
        double newYLower = y - (y - yRange.lower) * factor;
        double newYUpper = y + (yRange.upper - y) * factor;
        ui->customPlot->yAxis->setRange(newYLower, newYUpper);

        // After wheel zoom, set manual zoom mode
        autoScroll = false;
        userManualZoom = true;
        manualRange = ui->customPlot->xAxis->range();

        ui->customPlot->replot();
        return true;
    }

    if (watched == ui->customPlot) {
        if (event->type() == QEvent::Enter) {
            cursorInPlot = true;
            vCursorLine->setVisible(true);
            hCursorLine->setVisible(true);
            ui->customPlot->replot();
            return true;
        } else if (event->type() == QEvent::Leave) {
            cursorInPlot = false;
            vCursorLine->setVisible(false);
            hCursorLine->setVisible(false);
            cursorTracer->setVisible(false);
            cursorLabel->setVisible(false);
            tracerVisible = false;
            ui->customPlot->replot();
            return true;
        }
    }

    return QMainWindow::eventFilter(watched, event);
}

// 鼠标移动事件处理
void MainWindow::onMouseMove(QMouseEvent *event)
{
    // If the mouse is not in the plot, do not process
    if (!cursorInPlot) {
        return;
    }

    // Get chart coordinates at mouse position
    double mouseX = ui->customPlot->xAxis->pixelToCoord(event->pos().x());
    double mouseY = ui->customPlot->yAxis->pixelToCoord(event->pos().y());

    // Update crosshair lines position
    vCursorLine->point1->setCoords(mouseX, ui->customPlot->yAxis->range().lower);
    vCursorLine->point2->setCoords(mouseX, ui->customPlot->yAxis->range().upper);
    hCursorLine->point1->setCoords(ui->customPlot->xAxis->range().lower, mouseY);
    hCursorLine->point2->setCoords(ui->customPlot->xAxis->range().upper, mouseY);

    // If no curves or data, just show crosshair, do not perform snapping
    if (curves.isEmpty() || dataBuffer.isEmpty()) {
        ui->customPlot->replot();
        return;
    }

    // Find closest data point and graph
    double minDistance = std::numeric_limits<double>::max();
    closestGraph = -1;
    QPointF closestPoint;

    for (int i = 0; i < curves.size(); ++i) {
        if (!curveVisible[i] || dataBuffer[i].isEmpty()) continue;

        // For each visible curve, find the point closest to the mouse X coordinate
        double closestX = mouseX;  // Start from mouse X position
        double closestY = 0;
        double minXDistance = std::numeric_limits<double>::max();

        // Find closest X value
        for (int j = 0; j < dataBuffer[i].size(); ++j) {
            double dataX = j; // X coordinate is the data index
            double dataY = dataBuffer[i][j];
            double xDistance = qAbs(dataX - mouseX);

            if (xDistance < minXDistance) {
                minXDistance = xDistance;
                closestX = dataX;
                closestY = dataY;
            }
        }

        // Calculate total distance to mouse
        double distance = qSqrt(qPow(closestX - mouseX, 2) + qPow(closestY - mouseY, 2));

        // Update closest point
        if (distance < minDistance) {
            minDistance = distance;
            closestGraph = i;
            closestPoint = QPointF(closestX, closestY);
        }
    }

    // Always show tracer, but use closest point
    if (closestGraph >= 0) {
        // Set tracer's graph and position
        cursorTracer->setGraph(curves[closestGraph]);
        cursorTracer->setGraphKey(closestPoint.x());
        cursorTracer->setPen(QPen(curveColors[closestGraph]));
        cursorTracer->setBrush(QBrush(curveColors[closestGraph]));
        cursorTracer->setVisible(true);

        // Create tooltip text
        QString labelText = QString("X: %1\nY: %2\n%3")
                                .arg(closestPoint.x(), 0, 'f', 2)
                                .arg(closestPoint.y(), 0, 'f', 2)
                                .arg(curveNames[closestGraph]);

        // Improve tooltip positioning to prevent clipping
        // Convert to pixel coordinates for better positioning decisions
        int pixelX = ui->customPlot->xAxis->coordToPixel(closestPoint.x());
        int pixelY = ui->customPlot->yAxis->coordToPixel(closestPoint.y());

        // Get viewport dimensions
        QRect viewport = ui->customPlot->viewport();
        int plotWidth = viewport.width();
        int plotHeight = viewport.height();

        // Choose the best alignment based on screen position
        Qt::Alignment align;

        // Check if we're too close to right edge
        if (pixelX > plotWidth - 100) {
            align = Qt::AlignRight; // Align right side of tooltip to the point
        } else {
            align = Qt::AlignLeft; // Align left side of tooltip to the point
        }

        // Check if we're too close to top edge
        if (pixelY < 100) {
            align |= Qt::AlignTop; // Align top of tooltip to the point
        } else {
            align |= Qt::AlignBottom; // Align bottom of tooltip to the point
        }

        // Set the alignment
        cursorLabel->setPositionAlignment(align);

        // Add a small offset (in data coordinates) to prevent overlap with cursor
        double offsetX = ui->customPlot->xAxis->range().size() * 0.01;
        double offsetY = ui->customPlot->yAxis->range().size() * 0.01;

        if (align & Qt::AlignRight) offsetX = -offsetX;
        if (align & Qt::AlignBottom) offsetY = -offsetY;

        cursorLabel->position->setCoords(closestPoint.x() + offsetX, closestPoint.y() + offsetY);
        cursorLabel->setText(labelText);
        cursorLabel->setVisible(true);

        tracerVisible = true;
    } else {
        cursorTracer->setVisible(false);
        cursorLabel->setVisible(false);
        tracerVisible = false;
    }

    // Redraw the plot to show updated tracer and label
    ui->customPlot->replot();
}

// 初始化状态栏
void MainWindow::initStatusBar()
{
    serialStatusLabel = new QLabel(tr("串口: 关闭"), this);
    statusBar()->addWidget(serialStatusLabel);
}

// 连接信号与槽
void MainWindow::connectSignals()
{
    // 首先断开所有可能的连接
    disconnect(ui->importDataButton, nullptr, this, nullptr);
    connect(ui->hexDisplayCheckBox, &QCheckBox::toggled, [this](bool checked) {
        // 如果有数据，则刷新显示
        if (!receiveBuffer.isEmpty()) {
            if (checked) {
                ui->receiveTextEdit->setPlainText(byteArrayToHexString(receiveBuffer));
            } else {
                ui->receiveTextEdit->setPlainText(QString::fromUtf8(receiveBuffer));
            }
        }
    });

    // 重新连接导入按钮
    connect(ui->importDataButton, &QPushButton::clicked, this, &MainWindow::on_importDataButton_clicked);
}

void MainWindow::on_importDataButton_clicked()
{
    // 防止重复调用
    if (importDialogActive) {
        return;
    }

    // 设置标志
    importDialogActive = true;

    // 使用QFileDialog的静态方法
    QString fileName = QFileDialog::getOpenFileName(this,
                                                    tr("导入数据"),
                                                    QDir::homePath(),
                                                    tr("文本文件 (*.txt);;CSV文件 (*.csv);;所有文件 (*.*)"));

    // 处理用户选择的文件
    if (!fileName.isEmpty()) {
        if (importDataFromFile(fileName)) {
            ui->receiveTextEdit->append(tr("[%1] 成功导入数据: %2")
                                            .arg(QDateTime::currentDateTime().toString("hh:mm:ss"))
                                            .arg(fileName));
        } else {
            QMessageBox::critical(this, tr("导入失败"),
                                  tr("无法打开文件: %1").arg(fileName));
        }
    }

    // 重置标志
    importDialogActive = false;
}

// 更新串口状态显示
void MainWindow::updateSerialPortStatus(bool isOpen)
{
    if (isOpen) {
        ui->actionOpenPort->setEnabled(false);
        ui->actionClosePort->setEnabled(true);
        serialStatusLabel->setText(tr("串口: %1 已打开").arg(serialPort->portName()));
    } else {
        ui->actionOpenPort->setEnabled(true);
        ui->actionClosePort->setEnabled(false);
        serialStatusLabel->setText(tr("串口: 关闭"));
    }
}

// 处理串口设置按钮点击
void MainWindow::on_actionSerialSettings_triggered()
{
    // 如果串口已打开，不允许修改设置
    if (serialPort->isOpen()) {
        QMessageBox::warning(this, tr("警告"), tr("请先关闭串口再修改设置！"));
        return;
    }

    // 刷新串口列表
    serialSettingsDialog->refreshPortList();

    // 显示对话框
    if (serialSettingsDialog->exec() == QDialog::Accepted) {
        SerialSettings settings = serialSettingsDialog->settings();

        // 应用设置到串口对象
        serialPort->setPortName(settings.portName);
        serialPort->setBaudRate(settings.baudRate);
        serialPort->setDataBits(settings.dataBits);
        serialPort->setStopBits(settings.stopBits);
        serialPort->setParity(settings.parity);
        serialPort->setFlowControl(settings.flowControl);
    }
}

// 打开串口
void MainWindow::on_actionOpenPort_triggered()
{
    if (!serialPort->portName().isEmpty()) {
        // 关闭可能已打开的串口
        if (serialPort->isOpen()) {
            serialPort->clear();
            serialPort->close();
        }

        // 配置串口参数
        serialPort->setReadBufferSize(16384); // 设置较大的读缓冲区

        // 尝试打开串口
        if (serialPort->open(QIODevice::ReadWrite)) {
            updateSerialPortStatus(true);

            // 清空接收缓冲区
            receiveBuffer.clear();
            lineBuffer.clear();
            ui->receiveTextEdit->clear();

            ui->receiveTextEdit->append(tr("[%1] 串口打开成功")
                                            .arg(QDateTime::currentDateTime().toString("hh:mm:ss")));
        } else {
            QMessageBox::critical(this, tr("错误"),
                                  tr("无法打开串口: %1\n错误: %2")
                                      .arg(serialPort->portName())
                                      .arg(serialPort->errorString()));
        }
    } else {
        QMessageBox::warning(this, tr("警告"), tr("请先设置串口参数！"));
        on_actionSerialSettings_triggered();
    }
}

// 关闭串口
void MainWindow::on_actionClosePort_triggered()
{
    if (serialPort->isOpen()) {
        serialPort->close();
        updateSerialPortStatus(false);
        ui->receiveTextEdit->append(tr("[%1] 串口已关闭").arg(QDateTime::currentDateTime().toString("hh:mm:ss")));
    }
}

// 读取串口数据
void MainWindow::readSerialData()
{
    try {
        // 防抖处理，避免短时间内重复处理
        static QElapsedTimer debounceTimer;
        if (debounceTimer.isValid() && debounceTimer.elapsed() < 1) {
            return; // 1ms内不重复处理
        }
        debounceTimer.restart();

        // 一次性读取所有可用数据
        QByteArray data = serialPort->readAll();
        if (!data.isEmpty()) {
            processReceivedData(data);
        }
    } catch (const std::exception& e) {

    }
}

// 增强错误处理
void MainWindow::handleSerialError(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError) {
        return;
    }

    QString errorMsg;
    switch (error) {
    case QSerialPort::ResourceError:
        errorMsg = "资源错误，串口可能已被拔出";
        break;
    case QSerialPort::WriteError:
        errorMsg = "写入错误";
        break;
    case QSerialPort::ReadError:
        errorMsg = "读取错误";
        break;
    case QSerialPort::TimeoutError:
        errorMsg = "操作超时";
        break;
    default:
        errorMsg = serialPort->errorString();
    }

    qDebug() << "串口错误:" << errorMsg;

    // 自动尝试重新连接
    if (error == QSerialPort::ResourceError && serialPort->isOpen()) {
        serialPort->close();
        QTimer::singleShot(1000, this, [this]() {
            if (!serialPort->open(QIODevice::ReadWrite)) {
                QMessageBox::critical(this, tr("串口错误"),
                                      tr("无法重新打开串口: %1").arg(serialPort->errorString()));
            } else {
                ui->receiveTextEdit->append(tr("[%1] 串口已重新连接")
                                                .arg(QDateTime::currentDateTime().toString("hh:mm:ss")));
            }
        });
    }
}

// 处理接收到的数据
void MainWindow::processReceivedData(const QByteArray &data)
{
    // 防止处理过程中重复触发
    static bool isProcessing = false;
    if (isProcessing) return;
    isProcessing = true;

    // 将新接收的数据转换为字符串
    QString newData;
    if (ui->hexDisplayCheckBox->isChecked()) {
        newData = byteArrayToHexString(data);
    } else {
        newData = QString::fromUtf8(data);
    }

    // 累积到缓冲区，用于文件保存
    receiveBuffer.append(data);

    // 限制接收缓冲区大小，避免内存占用过大
    const int MAX_BUFFER_SIZE = 1000000; // 1MB
    if (receiveBuffer.size() > MAX_BUFFER_SIZE) {
        receiveBuffer = receiveBuffer.right(MAX_BUFFER_SIZE / 2);
    }

    // 处理行数据
    lineBuffer.append(newData);

    // 使用Set进行行去重
    QSet<QString> uniqueLines;
    QStringList lines;

    while (lineBuffer.contains('\n')) {
        int newlinePos = lineBuffer.indexOf('\n');
        QString line = lineBuffer.left(newlinePos).trimmed();
        if (!line.isEmpty() && !uniqueLines.contains(line)) {
            lines.append(line);
            uniqueLines.insert(line);
        }
        lineBuffer = lineBuffer.mid(newlinePos + 1);
    }

    // 显示并处理去重后的行
    for (const QString &line : lines) {
        QString displayLine;
        if (ui->timestampCheckBox->isChecked()) {
            QString timestamp = QString("[%1] ").arg(QDateTime::currentDateTime().toString("hh:mm:ss.zzz"));
            displayLine = timestamp + line;
        } else {
            displayLine = line;
        }

        ui->receiveTextEdit->append(displayLine);

        if (isPlotting) {
            parseDataForPlot(line);
        }
    }

    // 自动滚动
    if (ui->autoScrollCheckBox->isChecked()) {
        QTextCursor cursor = ui->receiveTextEdit->textCursor();
        cursor.movePosition(QTextCursor::End);
        ui->receiveTextEdit->setTextCursor(cursor);
    }

    isProcessing = false;
}

// 解析数据用于绘图
void MainWindow::parseDataForPlot(const QString &data)
{
    // 尝试从行数据中提取数值，忽略时间戳
    QString parsedData = data;

    // 移除时间戳部分 [HH:MM:SS.zzz] 如果存在
    QRegularExpression timeStampRegex("\\[\\d{2}:\\d{2}:\\d{2}\\.\\d{3}\\]\\s*");
    parsedData.remove(timeStampRegex);

    // 尝试将行分割为多个数值（支持空格分隔或逗号分隔）
    QStringList valueStrings = parsedData.split(QRegularExpression("[,\\s]+"), Qt::SkipEmptyParts);
    QVector<double> values;

    // 将字符串转换为数值
    for (const QString &valueStr : valueStrings) {
        bool ok;
        double value = valueStr.toDouble(&ok);
        if (ok) {
            values.append(value);
        }
    }

    // 如果解析到了数值，则添加到图表
    if (!values.isEmpty()) {
        addDataToPlot(values);
    }
}

// 添加数据到图表
void MainWindow::addDataToPlot(const QVector<double> &values)
{
    // Existing code for adding data
    while (curves.size() < values.size()) {
        // Create new curve
        QString curveName = tr("曲线 %1").arg(curves.size() + 1);

        // Generate random color
        QColor color;
        color.setHsv(QRandomGenerator::global()->bounded(360),
                     QRandomGenerator::global()->bounded(128, 256),
                     QRandomGenerator::global()->bounded(128, 256));

        // Create curve
        QCPGraph *graph = ui->customPlot->addGraph();
        graph->setName(curveName);
        graph->setPen(QPen(color));

        // Add to management lists
        curves.append(graph);
        curveNames.append(curveName);
        curveColors.append(color);
        curveVisible.append(true);
        dataBuffer.append(QVector<double>());

        // Add to tree widget
        QTreeWidgetItem *item = new QTreeWidgetItem(ui->curveTreeWidget);
        item->setText(0, curveName);
        item->setText(1, "是");
        item->setBackground(2, QBrush(color));
        item->setText(3, "-");
        ui->curveTreeWidget->addTopLevelItem(item);
    }

    // Add data to each curve
    for (int i = 0; i < values.size() && i < curves.size(); ++i) {
        dataBuffer[i].append(values[i]);

        // Update tree widget data range
        double min = values[i], max = values[i];
        if (!dataBuffer[i].isEmpty()) {
            for (double val : dataBuffer[i]) {
                min = qMin(min, val);
                max = qMax(max, val);
            }
        }
        QTreeWidgetItem *item = ui->curveTreeWidget->topLevelItem(i);
        if (item) {
            item->setText(3, QString("%1 ~ %2").arg(min).arg(max));
        }
    }

    // Increment data point count
    dataPointCount++;

    // If we're in auto-scroll mode, trigger an immediate update
    // This is important to ensure continuous update with new data
    if (isPlotting && autoScroll && !userManualZoom) {
        // Only update the plot if it's not already scheduled
        if (!plotTimer->isActive() || plotTimer->remainingTime() > plotTimer->interval() / 2) {
            updatePlot();
        }
    }
}

// 更新图表
void MainWindow::updatePlot()
{
    if (curves.isEmpty() || dataBuffer.isEmpty())
        return;
    if (replotTimer.isValid() && replotTimer.elapsed() < minReplotInterval) {
        // Schedule another update call
        QTimer::singleShot(minReplotInterval - replotTimer.elapsed(), this, &MainWindow::updatePlot);
        return;
    }

    // Reset timer
    replotTimer.restart();

    // Clear all curve data
    // Instead of clearing and re-adding all data, just update what's changed
    static QVector<int> lastDataIndices(curves.size(), 0);

    // Ensure lastDataIndices has the correct size
    if (lastDataIndices.size() != curves.size())
        lastDataIndices.resize(curves.size());

    // Only add new data points since last update
    for (int i = 0; i < dataBuffer.size() && i < curves.size(); ++i)
    {
        if (curveVisible[i])
        {
            // Only add data that hasn't been added yet
            for (int j = lastDataIndices[i]; j < dataBuffer[i].size(); ++j)
                curves[i]->addData(j, dataBuffer[i][j]);

            // Update the last processed index
            lastDataIndices[i] = dataBuffer[i].size();
        }
    }

    int dataCount = dataBuffer.isEmpty() ? 0 : dataBuffer[0].size();

    // Handle auto-scrolling - critically important for continuous updates
    if (autoScroll && !userManualZoom)
    {
        // Debug print to confirm we're in auto-scroll mode
        qDebug() << "Auto-scrolling active, dataCount =" << dataCount;

        // Always update the range when in auto-scroll mode
        if (dataCount >= 1000)
            ui->customPlot->xAxis->setRange(dataCount - 1000, dataCount);
        else
            ui->customPlot->xAxis->setRange(0, dataCount);
    }
    else if (userManualZoom && manualRange.size() > 0)
    {
        // In manual mode, maintain the fixed range the user selected
        ui->customPlot->xAxis->setRange(manualRange);

        // Debug print to confirm we're in manual zoom mode
        qDebug() << "Manual zoom active, range =" << manualRange.lower << "to" << manualRange.upper;
    }

    // Update Y axis range (with 10% margin)
    double globalMin = std::numeric_limits<double>::max();
    double globalMax = std::numeric_limits<double>::lowest();
    bool foundData = false;

    for (int i = 0; i < dataBuffer.size(); ++i)
    {
        if (!curveVisible[i] || dataBuffer[i].isEmpty())
            continue;

        // Only consider data points within the current view for Y-axis scaling
        QCPRange xRange = ui->customPlot->xAxis->range();
        int startIdx = qMax(0, qRound(xRange.lower));
        int endIdx = qMin(dataBuffer[i].size() - 1, qRound(xRange.upper));

        for (int j = startIdx; j <= endIdx && j < dataBuffer[i].size(); ++j)
        {
            double value = dataBuffer[i][j];
            if (value < globalMin) globalMin = value;
            if (value > globalMax) globalMax = value;
            foundData = true;
        }
    }

    if (foundData)
    {
        double margin = (globalMax - globalMin) * 0.1;
        if (margin == 0) margin = 1.0;
        ui->customPlot->yAxis->setRange(globalMin - margin, globalMax + margin);
    }

    // Make sure the replot is performed
    ui->customPlot->replot(QCustomPlot::rpQueuedReplot);
}


// 开始绘图
void MainWindow::on_actionStartPlot_triggered()
{
    isPlotting = true;

    // Set auto-scrolling if not in manual zoom mode
    if (!userManualZoom) {
        autoScroll = true;
    }

    // Ensure the timer is stopped before starting it
    if (plotTimer->isActive()) {
        plotTimer->stop();
    }

    // Start the timer with the configured interval
    plotTimer->start();

    // Update UI states
    ui->actionStartPlot->setEnabled(false);
    ui->actionPausePlot->setEnabled(true);

    // Force an initial update
    updatePlot();
}

// 暂停绘图
void MainWindow::on_actionPausePlot_triggered()
{
    isPlotting = false;
    plotTimer->stop();
    ui->actionStartPlot->setEnabled(true);
    ui->actionPausePlot->setEnabled(false);
}

// 清空图表
void MainWindow::on_actionClearGraph_triggered()
{
    // 清空数据
    for (QVector<double> &data : dataBuffer) {
        data.clear();
    }

    // 清空图表
    for (QCPGraph *graph : curves) {
        graph->data()->clear();
    }

    // 更新树形控件中的数据范围
    for (int i = 0; i < ui->curveTreeWidget->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = ui->curveTreeWidget->topLevelItem(i);
        if (item) {
            item->setText(3, "-");
        }
    }

    // 隐藏追踪器
    if (cursorTracer) {
        cursorTracer->setVisible(false);
        cursorLabel->setVisible(false);
        tracerVisible = false;
    }

    // 重置数据点计数
    dataPointCount = 0;

    // 重绘
    ui->customPlot->replot();
}

// 添加曲线
void MainWindow::on_addCurveButton_clicked()
{
    // 创建新曲线
    QString curveName = tr("曲线 %1").arg(curves.size() + 1);

    // 随机生成颜色
    QColor color;
    color.setHsv(QRandomGenerator::global()->bounded(360),
                 QRandomGenerator::global()->bounded(128, 256),
                 QRandomGenerator::global()->bounded(128, 256));

    // 创建曲线
    QCPGraph *graph = ui->customPlot->addGraph();
    graph->setName(curveName);
    graph->setPen(QPen(color));

    // 添加到管理列表
    curves.append(graph);
    curveNames.append(curveName);
    curveColors.append(color);
    curveVisible.append(true);
    dataBuffer.append(QVector<double>());

    // 添加到树形控件
    QTreeWidgetItem *item = new QTreeWidgetItem(ui->curveTreeWidget);
    item->setText(0, curveName);
    item->setText(1, "是");
    item->setBackground(2, QBrush(color));
    item->setText(3, "-");
    ui->curveTreeWidget->addTopLevelItem(item);

    // 更新图表
    ui->customPlot->replot();
}

// 移除曲线
void MainWindow::on_removeCurveButton_clicked()
{
    // 获取当前选中项
    QTreeWidgetItem *selectedItem = ui->curveTreeWidget->currentItem();
    if (!selectedItem) {
        QMessageBox::warning(this, tr("警告"), tr("请先选择要移除的曲线！"));
        return;
    }

    // 获取选中曲线的索引
    int index = ui->curveTreeWidget->indexOfTopLevelItem(selectedItem);
    if (index >= 0 && index < curves.size()) {
        // 移除曲线
        ui->customPlot->removeGraph(curves[index]);
        curves.removeAt(index);
        curveNames.removeAt(index);
        curveColors.removeAt(index);
        curveVisible.removeAt(index);
        dataBuffer.removeAt(index);

        // 移除树形控件项
        delete ui->curveTreeWidget->takeTopLevelItem(index);

        // 更新图表
        ui->customPlot->replot();
    }
}

// 编辑曲线
void MainWindow::on_editCurveButton_clicked()
{
    // 获取当前选中项
    QTreeWidgetItem *selectedItem = ui->curveTreeWidget->currentItem();
    if (!selectedItem) {
        QMessageBox::warning(this, tr("警告"), tr("请先选择要编辑的曲线！"));
        return;
    }

    // 获取选中曲线的索引
    int index = ui->curveTreeWidget->indexOfTopLevelItem(selectedItem);
    if (index >= 0 && index < curves.size()) {
        // 获取新名称
        bool ok;
        QString newName = QInputDialog::getText(this, tr("编辑曲线"),
                                                tr("曲线名称:"), QLineEdit::Normal,
                                                curveNames[index], &ok);
        if (ok && !newName.isEmpty()) {
            curveNames[index] = newName;
            curves[index]->setName(newName);
            selectedItem->setText(0, newName);
        }

        // 获取新颜色
        QColor newColor = QColorDialog::getColor(curveColors[index], this, tr("选择曲线颜色"));
        if (newColor.isValid()) {
            curveColors[index] = newColor;
            curves[index]->setPen(QPen(newColor));
            selectedItem->setBackground(2, QBrush(newColor));
        }

        // 更新图表
        ui->customPlot->replot();
    }
}

// 导出图表
void MainWindow::on_exportGraphButton_clicked()
{
    QString fileName = QFileDialog::getSaveFileName(this, tr("导出图表"),
                                                    QDir::homePath(),
                                                    tr("PNG图片 (*.png);;JPG图片 (*.jpg);;PDF文档 (*.pdf)"));
    if (!fileName.isEmpty()) {
        // 导出图表
        if (fileName.endsWith(".png", Qt::CaseInsensitive)) {
            ui->customPlot->savePng(fileName);
        } else if (fileName.endsWith(".jpg", Qt::CaseInsensitive) ||
                   fileName.endsWith(".jpeg", Qt::CaseInsensitive)) {
            ui->customPlot->saveJpg(fileName);
        } else if (fileName.endsWith(".pdf", Qt::CaseInsensitive)) {
            ui->customPlot->savePdf(fileName);
        } else {
            // 默认为PNG
            ui->customPlot->savePng(fileName + ".png");
        }

        // 提示成功
        QMessageBox::information(this, tr("导出成功"),
                                 tr("图表已成功导出到: %1").arg(fileName));
    }
}

// 发送数据
// 发送数据
void MainWindow::on_sendButton_clicked()
{
    // 检查串口是否打开
    if (!serialPort->isOpen()) {
        QMessageBox::warning(this, tr("警告"), tr("请先打开串口！"));
        return;
    }

    // 获取发送数据
    QString text = ui->sendTextEdit->toPlainText();
    if (text.isEmpty()) {
        return;
    }

    QByteArray data;

    // 根据HEX发送选项处理数据
    if (ui->hexSendCheckBox->isChecked()) {
        data = hexStringToByteArray(text);
    } else {
        data = text.toUtf8();
    }

    // 添加换行符
    data.append('\n');

    // 发送数据
    qint64 bytesWritten = serialPort->write(data);

    // 检查发送结果
    if (bytesWritten == -1) {
        QMessageBox::warning(this, tr("发送失败"),
                             tr("数据发送失败: %1").arg(serialPort->errorString()));
    } else if (bytesWritten != data.size()) {
        QMessageBox::warning(this, tr("发送不完整"),
                             tr("只有 %1 字节数据被发送 (共 %2 字节)")
                                 .arg(bytesWritten).arg(data.size()));
    }

    // 启动重复发送
    if (ui->repeatSendCheckBox->isChecked() && !sendTimer->isActive()) {
        int interval = ui->repeatIntervalSpinBox->value();
        sendTimer->setInterval(interval);
        sendTimer->start();
    }
}

// 清空发送区
void MainWindow::on_clearSendButton_clicked()
{
    ui->sendTextEdit->clear();

    // 如果在重复发送，则停止
    if (sendTimer->isActive()) {
        sendTimer->stop();
    }
}

// 重复发送数据
void MainWindow::sendRepeatData()
{
    // 检查串口是否打开
    if (!serialPort->isOpen() || !ui->repeatSendCheckBox->isChecked()) {
        sendTimer->stop();
        return;
    }

    // 直接发送数据，避免调用UI事件函数
    QString text = ui->sendTextEdit->toPlainText();
    if (text.isEmpty()) {
        return;
    }

    QByteArray data;
    if (ui->hexSendCheckBox->isChecked()) {
        data = hexStringToByteArray(text);
    } else {
        data = text.toUtf8();
    }

    data.append('\n');

    // 发送数据并刷新
    serialPort->write(data);
    serialPort->flush(); // 确保立即发送
}

// 清空接收区
void MainWindow::on_clearReceiveButton_clicked()
{
    ui->receiveTextEdit->clear();
    receiveBuffer.clear();
}

// 保存接收数据
// 修复保存数据对话框的方法
void MainWindow::on_saveDataButton_clicked()
{
    // 创建自定义对话框获取保存选项
    QDialog saveDialog(this);
    saveDialog.setWindowTitle(tr("保存数据"));
    saveDialog.setMinimumWidth(400);

    // 创建布局
    QFormLayout* formLayout = new QFormLayout(&saveDialog);

    // 文件格式选择
    QComboBox* formatComboBox = new QComboBox(&saveDialog);
    formatComboBox->addItem(tr("文本文件 (*.txt)"), "txt");
    formatComboBox->addItem(tr("CSV文件 (*.csv)"), "csv");
    formLayout->addRow(tr("文件格式:"), formatComboBox);

    // 自动生成文件名选项
    QCheckBox* autoNameCheckBox = new QCheckBox(tr("自动生成带时间戳的文件名"), &saveDialog);
    autoNameCheckBox->setChecked(true);
    formLayout->addRow(autoNameCheckBox);

    // 路径选择
    QLineEdit* pathEdit = new QLineEdit(QDir::homePath(), &saveDialog);
    QPushButton* browseButton = new QPushButton(tr("浏览..."), &saveDialog);
    QHBoxLayout* pathLayout = new QHBoxLayout();
    pathLayout->addWidget(pathEdit);
    pathLayout->addWidget(browseButton);
    formLayout->addRow(tr("保存位置:"), pathLayout);

    // 按钮
    QDialogButtonBox* buttonBox = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &saveDialog);
    formLayout->addRow(buttonBox);

    // 连接信号
    connect(browseButton, &QPushButton::clicked, [&]() {
        QString dir = QFileDialog::getExistingDirectory(&saveDialog,
                                                        tr("选择保存目录"), pathEdit->text());
        if (!dir.isEmpty()) {
            pathEdit->setText(dir);
        }
    });

    connect(buttonBox, &QDialogButtonBox::accepted, &saveDialog, &QDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, &saveDialog, &QDialog::reject);

    // 显示对话框
    if (saveDialog.exec() != QDialog::Accepted) {
        return;
    }

    // 获取选项
    QString format = formatComboBox->currentData().toString();
    bool autoName = autoNameCheckBox->isChecked();
    QString basePath = pathEdit->text();

    QString fileName;
    if (autoName) {
        fileName = generateTimestampedFilename(basePath, format);
    } else {
        QString filter;
        if (format == "txt") {
            filter = tr("文本文件 (*.txt);;所有文件 (*.*)");
        } else {
            filter = tr("CSV文件 (*.csv);;所有文件 (*.*)");
        }

        fileName = QFileDialog::getSaveFileName(this, tr("保存数据"),
                                                basePath + "/data." + format,
                                                filter);
        if (fileName.isEmpty()) {
            return;
        }
    }

    // 保存文件
    bool asCSV = format == "csv";
    if (saveDataToFile(fileName, asCSV)) {
        QMessageBox::information(this, tr("保存成功"),
                                 tr("数据已成功保存到: %1").arg(fileName));
    } else {
        QMessageBox::critical(this, tr("保存失败"),
                              tr("无法保存文件: %1").arg(fileName));
    }
}

// 转换十六进制字符串为字节数组
QByteArray MainWindow::hexStringToByteArray(const QString &hexString)
{
    QByteArray result;

    // 移除所有空白字符
    QString hexStr = hexString;
    hexStr.remove(QRegularExpression("\\s"));

    // 确保长度是偶数
    if (hexStr.length() % 2 != 0) {
        hexStr.append('0');
    }

    // 转换为字节数组
    for (int i = 0; i < hexStr.length(); i += 2) {
        QString byteStr = hexStr.mid(i, 2);
        bool ok;
        char byte = static_cast<char>(byteStr.toInt(&ok, 16));
        if (ok) {
            result.append(byte);
        }
    }

    return result;
}

// 转换字节数组为十六进制字符串
QString MainWindow::byteArrayToHexString(const QByteArray &data)
{
    QString result;

    // 转换为十六进制字符串
    for (char byte : data) {
        result.append(QString("%1 ").arg(static_cast<quint8>(byte), 2, 16, QLatin1Char('0')));
    }

    return result.trimmed();
}

// 加载设置
void MainWindow::loadSettings()
{
    QSettings settings("MyCompany", "SerialPlot");

    // 加载窗口位置和大小
    if (settings.contains("MainWindow/geometry")) {
        restoreGeometry(settings.value("MainWindow/geometry").toByteArray());
    }

    // 加载串口设置
    SerialSettings serialSettings;
    serialSettings.portName = settings.value("Serial/portName", "").toString();
    serialSettings.baudRate = settings.value("Serial/baudRate", 115200).toInt();
    serialSettings.dataBits = static_cast<QSerialPort::DataBits>(settings.value("Serial/dataBits", QSerialPort::Data8).toInt());
    serialSettings.stopBits = static_cast<QSerialPort::StopBits>(settings.value("Serial/stopBits", QSerialPort::OneStop).toInt());
    serialSettings.parity = static_cast<QSerialPort::Parity>(settings.value("Serial/parity", QSerialPort::NoParity).toInt());
    serialSettings.flowControl = static_cast<QSerialPort::FlowControl>(settings.value("Serial/flowControl", QSerialPort::NoFlowControl).toInt());

    if (!serialSettings.portName.isEmpty()) {
        serialSettingsDialog->setSettings(serialSettings);

        // 应用设置到串口对象
        serialPort->setPortName(serialSettings.portName);
        serialPort->setBaudRate(serialSettings.baudRate);
        serialPort->setDataBits(serialSettings.dataBits);
        serialPort->setStopBits(serialSettings.stopBits);
        serialPort->setParity(serialSettings.parity);
        serialPort->setFlowControl(serialSettings.flowControl);
    }

    // 加载界面设置
    ui->hexDisplayCheckBox->setChecked(settings.value("UI/hexDisplay", false).toBool());
    ui->autoScrollCheckBox->setChecked(settings.value("UI/autoScroll", true).toBool());
    ui->timestampCheckBox->setChecked(settings.value("UI/timestamp", false).toBool());
    ui->hexSendCheckBox->setChecked(settings.value("UI/hexSend", false).toBool());
    ui->repeatIntervalSpinBox->setValue(settings.value("UI/repeatInterval", 1000).toInt());
}

// 保存数据到文件
bool MainWindow::saveDataToFile(const QString &fileName, bool asCSV) {
    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }

    QTextStream out(&file);

    if (asCSV) {
        // 如果曲线数据为空，则直接保存接收缓冲区
        if (dataBuffer.isEmpty()) {
            QString textData;
            if (ui->hexDisplayCheckBox->isChecked()) {
                textData = byteArrayToHexString(receiveBuffer);
            } else {
                textData = QString::fromUtf8(receiveBuffer);
            }

            // 行分割，并导出为CSV格式
            QStringList lines = textData.split('\n', Qt::SkipEmptyParts);
            for (const QString &line : lines) {
                out << line.trimmed() << "\n";
            }
        } else {
            // 导出曲线数据为CSV
            // 首先写入表头
            for (int i = 0; i < curveNames.size(); ++i) {
                out << (i > 0 ? "," : "") << curveNames[i];
            }
            out << "\n";

            // 写入数据行
            int maxDataPoints = 0;
            for (const QVector<double> &data : dataBuffer) {
                maxDataPoints = qMax(maxDataPoints, data.size());
            }

            for (int row = 0; row < maxDataPoints; ++row) {
                for (int col = 0; col < dataBuffer.size(); ++col) {
                    if (col > 0) out << ",";
                    if (row < dataBuffer[col].size()) {
                        out << QString::number(dataBuffer[col][row], 'f', 6);
                    }
                }
                out << "\n";
            }
        }
    } else {
        // 保存为普通文本格式
        if (ui->hexDisplayCheckBox->isChecked()) {
            out << byteArrayToHexString(receiveBuffer);
        } else {
            out << QString::fromUtf8(receiveBuffer);
        }
    }

    file.close();
    return true;
}

// 从文件导入数据
bool MainWindow::importDataFromFile(const QString &fileName) {
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }

    QTextStream in(&file);
    QString fileContent = in.readAll();
    file.close();

    bool isCsv = fileName.toLower().endsWith(".csv");
    parseImportedData(fileContent, isCsv);

    return true;
}

// 解析导入的数据
void MainWindow::parseImportedData(const QString &fileContent, bool isCsv) {
    // 清空当前接收缓冲区
    receiveBuffer.clear();
    ui->receiveTextEdit->clear();

    // 清空曲线数据，以便重新绘制
    on_actionClearGraph_triggered();

    if (isCsv) {
        QStringList lines = fileContent.split('\n', Qt::SkipEmptyParts);

        // 第一行可能是表头
        bool hasHeader = !lines.isEmpty() && lines[0].contains(',');
        int startLine = hasHeader ? 1 : 0;

        // 处理每一行数据
        for (int i = startLine; i < lines.size(); ++i) {
            QString line = lines[i].trimmed();
            if (line.isEmpty()) continue;

            // 显示到接收窗口
            if (ui->timestampCheckBox->isChecked()) {
                QString timestamp = QString("[%1] ").arg(QDateTime::currentDateTime().toString("hh:mm:ss.zzz"));
                ui->receiveTextEdit->append(timestamp + line);
            } else {
                ui->receiveTextEdit->append(line);
            }

            // 添加到接收缓冲区
            receiveBuffer.append(line.toUtf8());
            receiveBuffer.append('\n');

            // 解析数据用于绘图
            parseDataForPlot(line);
        }
    } else {
        // 纯文本格式，直接显示
        ui->receiveTextEdit->setPlainText(fileContent);

        // 添加到缓冲区
        receiveBuffer = fileContent.toUtf8();

        // 按行解析数据用于绘图
        QStringList lines = fileContent.split('\n', Qt::SkipEmptyParts);
        for (const QString &line : lines) {
            parseDataForPlot(line);
        }
    }

    // 更新图表
    if (!dataBuffer.isEmpty() && !dataBuffer[0].isEmpty()) {
        // 启动绘图
        if (!isPlotting) {
            on_actionStartPlot_triggered();
        } else {
            updatePlot();
        }
    }
}

// 保存设置
void MainWindow::saveSettings()
{
    QSettings settings("MyCompany", "SerialPlot");

    // 保存窗口位置和大小
    settings.setValue("MainWindow/geometry", saveGeometry());

    // 保存串口设置
    settings.setValue("Serial/portName", serialPort->portName());
    settings.setValue("Serial/baudRate", serialPort->baudRate());
    settings.setValue("Serial/dataBits", serialPort->dataBits());
    settings.setValue("Serial/stopBits", serialPort->stopBits());
    settings.setValue("Serial/parity", serialPort->parity());
    settings.setValue("Serial/flowControl", serialPort->flowControl());

    // 保存界面设置
    settings.setValue("UI/hexDisplay", ui->hexDisplayCheckBox->isChecked());
    settings.setValue("UI/autoScroll", ui->autoScrollCheckBox->isChecked());
    settings.setValue("UI/timestamp", ui->timestampCheckBox->isChecked());
    settings.setValue("UI/hexSend", ui->hexSendCheckBox->isChecked());
    settings.setValue("UI/repeatInterval", ui->repeatIntervalSpinBox->value());
}

QString MainWindow::generateTimestampedFilename(const QString &basePath, const QString &extension) {
    QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
    QString fileName = basePath + "/data_" + timestamp + "." + extension;
    return fileName;
}
