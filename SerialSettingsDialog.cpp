#include "SerialSettingsDialog.h"
#include "ui_SerialSettingsDialog.h"
#include <QtSerialPort/QSerialPortInfo>
#include <QMessageBox>

SerialSettingsDialog::SerialSettingsDialog(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::SerialSettingsDialog)
{
    ui->setupUi(this);
    fillPortsInfo();

    // 设置默认选项
    ui->baudComboBox->setCurrentText("115200");
    ui->dataBitsComboBox->setCurrentText("8");
    ui->stopBitsComboBox->setCurrentText("1");
    ui->parityComboBox->setCurrentIndex(0);  // 无校验
    ui->flowControlComboBox->setCurrentIndex(0);  // 无流控制
}

SerialSettingsDialog::~SerialSettingsDialog()
{
    delete ui;
}

SerialSettings SerialSettingsDialog::settings() const
{
    return currentSettings;
}

void SerialSettingsDialog::setSettings(const SerialSettings &settings)
{
    currentSettings = settings;

    // 设置端口
    int portIndex = ui->portComboBox->findText(settings.portName);
    if (portIndex != -1) {
        ui->portComboBox->setCurrentIndex(portIndex);
    }

    // 设置波特率
    int baudIndex = ui->baudComboBox->findText(QString::number(settings.baudRate));
    if (baudIndex != -1) {
        ui->baudComboBox->setCurrentIndex(baudIndex);
    }

    // 设置数据位
    switch (settings.dataBits) {
    case QSerialPort::Data5: ui->dataBitsComboBox->setCurrentText("5"); break;
    case QSerialPort::Data6: ui->dataBitsComboBox->setCurrentText("6"); break;
    case QSerialPort::Data7: ui->dataBitsComboBox->setCurrentText("7"); break;
    case QSerialPort::Data8: ui->dataBitsComboBox->setCurrentText("8"); break;
    default: ui->dataBitsComboBox->setCurrentText("8");
    }

    // 设置停止位
    switch (settings.stopBits) {
    case QSerialPort::OneStop: ui->stopBitsComboBox->setCurrentText("1"); break;
    case QSerialPort::OneAndHalfStop: ui->stopBitsComboBox->setCurrentText("1.5"); break;
    case QSerialPort::TwoStop: ui->stopBitsComboBox->setCurrentText("2"); break;
    default: ui->stopBitsComboBox->setCurrentText("1");
    }

    // 设置校验位
    ui->parityComboBox->setCurrentIndex(static_cast<int>(settings.parity));

    // 设置流控制
    ui->flowControlComboBox->setCurrentIndex(static_cast<int>(settings.flowControl));
}

void SerialSettingsDialog::refreshPortList()
{
    fillPortsInfo();
}

void SerialSettingsDialog::on_refreshPortButton_clicked()
{
    fillPortsInfo();
}

void SerialSettingsDialog::accept()
{
    updateSettings();

    // 检查是否选择了串口
    if (currentSettings.portName.isEmpty()) {
        QMessageBox::warning(this, tr("警告"), tr("请选择一个串口!"));
        return;
    }

    QDialog::accept();
}

void SerialSettingsDialog::fillPortsInfo()
{
    ui->portComboBox->clear();

    const auto infos = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : infos) {
        QString portText = info.portName();
        // 添加串口描述信息（如果有）
        if (!info.description().isEmpty()) {
            portText += " (" + info.description() + ")";
        }
        ui->portComboBox->addItem(portText, info.portName());
    }
}

void SerialSettingsDialog::updateSettings()
{
    // 获取端口名
    int currentIndex = ui->portComboBox->currentIndex();
    if (currentIndex != -1) {
        currentSettings.portName = ui->portComboBox->itemData(currentIndex).toString();
    } else {
        currentSettings.portName = "";
    }

    // 获取波特率
    currentSettings.baudRate = ui->baudComboBox->currentText().toInt();

    // 获取数据位
    QString dataBits = ui->dataBitsComboBox->currentText();
    if (dataBits == "5") currentSettings.dataBits = QSerialPort::Data5;
    else if (dataBits == "6") currentSettings.dataBits = QSerialPort::Data6;
    else if (dataBits == "7") currentSettings.dataBits = QSerialPort::Data7;
    else currentSettings.dataBits = QSerialPort::Data8;

    // 获取停止位
    QString stopBits = ui->stopBitsComboBox->currentText();
    if (stopBits == "1.5") currentSettings.stopBits = QSerialPort::OneAndHalfStop;
    else if (stopBits == "2") currentSettings.stopBits = QSerialPort::TwoStop;
    else currentSettings.stopBits = QSerialPort::OneStop;

    // 获取校验位
    int parityIndex = ui->parityComboBox->currentIndex();
    switch (parityIndex) {
    case 0: currentSettings.parity = QSerialPort::NoParity; break;
    case 1: currentSettings.parity = QSerialPort::OddParity; break;
    case 2: currentSettings.parity = QSerialPort::EvenParity; break;
    case 3: currentSettings.parity = QSerialPort::SpaceParity; break;
    case 4: currentSettings.parity = QSerialPort::MarkParity; break;
    default: currentSettings.parity = QSerialPort::NoParity;
    }

    // 获取流控制
    int flowControlIndex = ui->flowControlComboBox->currentIndex();
    switch (flowControlIndex) {
    case 0: currentSettings.flowControl = QSerialPort::NoFlowControl; break;
    case 1: currentSettings.flowControl = QSerialPort::HardwareControl; break;
    case 2: currentSettings.flowControl = QSerialPort::SoftwareControl; break;
    default: currentSettings.flowControl = QSerialPort::NoFlowControl;
    }
}
