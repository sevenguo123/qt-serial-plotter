#ifndef SERIALSETTINGSDIALOG_H
#define SERIALSETTINGSDIALOG_H

#include <QDialog>
#include <QSerialPort>

namespace Ui {
class SerialSettingsDialog;
}

// 串口设置结构体
struct SerialSettings {
    QString portName;
    qint32 baudRate;
    QSerialPort::DataBits dataBits;
    QSerialPort::StopBits stopBits;
    QSerialPort::Parity parity;
    QSerialPort::FlowControl flowControl;
};

class SerialSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SerialSettingsDialog(QWidget *parent = nullptr);
    ~SerialSettingsDialog();

    SerialSettings settings() const;
    void setSettings(const SerialSettings &settings);
    void refreshPortList();

private slots:
    void on_refreshPortButton_clicked();
    void accept() override;

private:
    Ui::SerialSettingsDialog *ui;
    SerialSettings currentSettings;

    // 辅助函数
    void fillPortsInfo();
    void updateSettings();
};

#endif // SERIALSETTINGSDIALOG_H
