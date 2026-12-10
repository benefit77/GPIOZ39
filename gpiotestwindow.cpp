#include "gpiotestwindow.h"

#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

GpioTestWindow::GpioTestWindow(QWidget *parent)
    : QWidget(parent)
{
    setupUi();
    resize(760, 680);

    QString error;
    if (device.open(&error)) {
        refreshOutputs();
        showStatus(QString("Z39 GPIO 已连接（%1）").arg(device.interfaceName()));
    } else {
        gpioOpenErrorShown = true;
        showStatus(QString("%1；请确认 Z39 驱动和动态库已正确部署").arg(error), true);
    }

    pollTimer = new QTimer(this);
    connect(pollTimer, &QTimer::timeout, this, &GpioTestWindow::updateInputs);
    pollTimer->start(200);
}

GpioTestWindow::~GpioTestWindow()
{
    device.close();
}

void GpioTestWindow::setupUi()
{
    setWindowTitle("东莞市拓朗工控设备有限公司 TL-Z39 GPIO和看门狗测试程序");

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(20, 18, 20, 10);

    auto *gpioLayout = new QHBoxLayout();

    auto *outputGroup = new QGroupBox("输出 DO（GPIO70-77）", this);
    auto *outputLayout = new QGridLayout(outputGroup);
    outputLayout->setHorizontalSpacing(16);
    outputLayout->setVerticalSpacing(8);
    for (int channel = 0; channel < Z39Device::OutputCount; ++channel) {
        auto *label = new QLabel(
            QString("OUT%1  (GPIO%2)").arg(channel + 1).arg(Z39Device::outputPin(channel)),
            outputGroup);
        btnOut[channel] = new QPushButton("--", outputGroup);
        btnOut[channel]->setFixedSize(120, 30);
        btnOut[channel]->setProperty("channel", channel);
        outputLayout->addWidget(label, channel, 0);
        outputLayout->addWidget(btnOut[channel], channel, 1);
        connect(btnOut[channel], &QPushButton::clicked,
                this, &GpioTestWindow::onOutButtonClicked);
    }

    auto *inputGroup = new QGroupBox("输入 DI（GPIO80-87）", this);
    auto *inputLayout = new QGridLayout(inputGroup);
    inputLayout->setHorizontalSpacing(16);
    inputLayout->setVerticalSpacing(8);
    for (int channel = 0; channel < Z39Device::InputCount; ++channel) {
        auto *label = new QLabel(
            QString("IN%1  (GPIO%2)").arg(channel + 1).arg(Z39Device::inputPin(channel)),
            inputGroup);
        lblIn[channel] = new QLabel("--", inputGroup);
        lblIn[channel]->setAlignment(Qt::AlignCenter);
        lblIn[channel]->setFixedSize(120, 30);
        inputLayout->addWidget(label, channel, 0);
        inputLayout->addWidget(lblIn[channel], channel, 1);
    }

    gpioLayout->addWidget(outputGroup);
    gpioLayout->addSpacing(24);
    gpioLayout->addWidget(inputGroup);
    mainLayout->addLayout(gpioLayout);

    auto *line = new QFrame(this);
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    mainLayout->addSpacing(14);
    mainLayout->addWidget(line);
    mainLayout->addSpacing(10);

    auto *watchdogGroup = new QGroupBox("看门狗测试", this);
    auto *watchdogLayout = new QHBoxLayout(watchdogGroup);
    watchdogLayout->addWidget(new QLabel("超时时间（秒）:", watchdogGroup));
    timeoutEdit = new QLineEdit("60", watchdogGroup);
    timeoutEdit->setFixedWidth(72);
    timeoutEdit->setValidator(new QIntValidator(1, 15300, timeoutEdit));
    watchdogLayout->addWidget(timeoutEdit);
    watchdogLayout->addSpacing(12);

    btnWatchdogStart = new QPushButton("设置并启动", watchdogGroup);
    btnWatchdogFeed = new QPushButton("喂狗", watchdogGroup);
    btnWatchdogStop = new QPushButton("停止看门狗", watchdogGroup);
    watchdogLayout->addWidget(btnWatchdogStart);
    watchdogLayout->addWidget(btnWatchdogFeed);
    watchdogLayout->addWidget(btnWatchdogStop);
    watchdogLayout->addStretch();
    connect(btnWatchdogStart, &QPushButton::clicked,
            this, &GpioTestWindow::onWatchdogStartClicked);
    connect(btnWatchdogFeed, &QPushButton::clicked,
            this, &GpioTestWindow::onWatchdogFeedClicked);
    connect(btnWatchdogStop, &QPushButton::clicked,
            this, &GpioTestWindow::onWatchdogStopClicked);
    mainLayout->addWidget(watchdogGroup);

    mainLayout->addStretch();
    auto *bottomLayout = new QHBoxLayout();
    bottomLayout->addStretch();
    auto *btnClose = new QPushButton("关闭", this);
    btnClose->setFixedWidth(100);
    connect(btnClose, &QPushButton::clicked, this, &QWidget::close);
    bottomLayout->addWidget(btnClose);
    mainLayout->addLayout(bottomLayout);

    statusLabel = new QLabel("就绪", this);
    statusLabel->setFrameStyle(QFrame::Panel | QFrame::Sunken);
    statusLabel->setMinimumHeight(26);
    statusLabel->setWordWrap(true);
    mainLayout->addWidget(statusLabel);
}

void GpioTestWindow::showStatus(const QString &msg, bool isError)
{
    statusLabel->setStyleSheet(isError
        ? "padding: 3px; color: #B71C1C; font-weight: bold;"
        : "padding: 3px; color: #1B5E20;");
    statusLabel->setText(msg);
}

void GpioTestWindow::refreshOutputs()
{
    for (int channel = 0; channel < Z39Device::OutputCount; ++channel) {
        bool high = false;
        if (device.readPin(channel, &high)) {
            updateOutputButton(channel, high);
        }
    }
}

void GpioTestWindow::updateOutputButton(int channel, bool value)
{
    QPushButton *button = btnOut[channel];
    button->setText(value ? "亮  1（高）" : "灭  0（低）");
    button->setStyleSheet(value
        ? "QPushButton { background-color: #C8E6C9; border: 1px solid #4CAF50; "
          "padding: 4px; font-weight: bold; }"
        : "QPushButton { background-color: #ECEFF1; border: 1px solid #78909C; "
          "padding: 4px; font-weight: bold; }");
}

void GpioTestWindow::onOutButtonClicked()
{
    auto *button = qobject_cast<QPushButton *>(sender());
    if (!button) {
        return;
    }

    const int channel = button->property("channel").toInt();
    if (!device.isOpen()) {
        QString error;
        if (!device.open(&error)) {
            showStatus(QString("GPIO 不可用：%1").arg(error), true);
            return;
        }
        refreshOutputs();
    }

    bool currentHigh = false;
    QString error;
    if (!device.readPin(channel, &currentHigh, &error)) {
        showStatus(QString("读取 OUT%1 失败：%2").arg(channel + 1).arg(error), true);
        return;
    }

    const bool targetHigh = !currentHigh;
    if (!device.setOutput(channel, targetHigh, &error)) {
        showStatus(QString("设置 OUT%1 失败：%2").arg(channel + 1).arg(error), true);
        return;
    }

    bool readBack = targetHigh;
    if (!device.readPin(channel, &readBack, &error)) {
        showStatus(QString("OUT%1 已写入，但回读失败：%2").arg(channel + 1).arg(error), true);
        return;
    }
    updateOutputButton(channel, readBack);
    showStatus(QString("OUT%1（GPIO%2）已设置为 %3，指示灯%4")
                   .arg(channel + 1)
                   .arg(Z39Device::outputPin(channel))
                   .arg(readBack ? "高电平" : "低电平")
                   .arg(readBack ? "亮" : "灭"));
}

void GpioTestWindow::updateInputs()
{
    if (!device.isOpen()) {
        QString error;
        if (!device.open(&error)) {
            for (QLabel *label : lblIn) {
                label->setText("--");
            }
            if (!gpioOpenErrorShown) {
                showStatus(QString("GPIO 不可用：%1").arg(error), true);
                gpioOpenErrorShown = true;
            }
            return;
        }
        gpioOpenErrorShown = false;
        refreshOutputs();
        showStatus(QString("Z39 GPIO 已连接（%1）").arg(device.interfaceName()));
    }

    for (int channel = 0; channel < Z39Device::InputCount; ++channel) {
        bool high = false;
        if (device.readPin(Z39Device::OutputCount + channel, &high)) {
            lblIn[channel]->setText(high ? "1  高" : "0  低");
            lblIn[channel]->setStyleSheet(high
                ? "background-color: #C8E6C9; color: #1B5E20; font-weight: bold;"
                : "background-color: #ECEFF1; color: #263238; font-weight: bold;");
        } else {
            lblIn[channel]->setText("ERR");
            lblIn[channel]->setStyleSheet(
                "background-color: #FFCDD2; color: #B71C1C; font-weight: bold;");
        }
    }
}

void GpioTestWindow::onWatchdogStartClicked()
{
    bool ok = false;
    const int seconds = timeoutEdit->text().toInt(&ok);
    if (!ok || seconds <= 0) {
        showStatus("请输入有效的看门狗超时时间", true);
        return;
    }

    int actualSeconds = seconds;
    QString error;
    if (!device.watchdogStart(seconds, &actualSeconds, &error)) {
        showStatus(QString("启动看门狗失败：%1").arg(error), true);
        return;
    }
    showStatus(QString("看门狗已启动，实际超时时间 %1 秒").arg(actualSeconds));
}

void GpioTestWindow::onWatchdogFeedClicked()
{
    QString error;
    if (!device.watchdogKeepAlive(&error)) {
        showStatus(QString("喂狗失败：%1").arg(error), true);
        return;
    }
    showStatus("喂狗成功，看门狗计时器已重置");
}

void GpioTestWindow::onWatchdogStopClicked()
{
    QString error;
    if (!device.watchdogStop(&error)) {
        showStatus(QString("停止看门狗失败：%1").arg(error), true);
        return;
    }
    showStatus("看门狗已停止");
}
