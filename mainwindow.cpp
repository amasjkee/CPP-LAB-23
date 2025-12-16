#include "mainwindow.h"
#include <QtWidgets/QApplication>
#include <QtCore/QFileInfo>
#include <QtCore/QTimer>
#include <QtCore/QFile>
#include <QtCore/QDataStream>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , imageHandler(nullptr)
    , loadCommand(nullptr)
{
    setupUI();
    imageHandler = ImageHandler::createHandler(ImageHandler::Progressive);
}

MainWindow::~MainWindow()
{
    delete imageHandler;
    delete loadCommand;
}

void MainWindow::setupUI()
{
    setWindowTitle("JPEG Viewer with Info & Progressive Loading");
    setMinimumSize(1200, 900);
    resize(1200, 900);

    statusBar()->showMessage("Ready");

    QWidget* centralWidget = new QWidget(this);
    setCentralWidget(centralWidget);

    QVBoxLayout* mainLayout = new QVBoxLayout(centralWidget);

    QHBoxLayout* buttonLayout = new QHBoxLayout();
    loadButton = new QPushButton("Load JPEG", this);
    saveButton = new QPushButton("Save JPEG", this);

    infoButton = new QPushButton("Image Info", this);
    infoButton->setEnabled(false);

    nextScanButton = new QPushButton(">", this);
    nextScanButton->setEnabled(false);
    nextScanButton->setMaximumWidth(50);

    buttonLayout->addWidget(loadButton);
    buttonLayout->addWidget(saveButton);
    buttonLayout->addWidget(infoButton); // Добавляем кнопку на панель
    buttonLayout->addWidget(nextScanButton);
    buttonLayout->addStretch();

    mainLayout->addLayout(buttonLayout);

    imageLabel = new QLabel(this);
    imageLabel->setAlignment(Qt::AlignCenter);
    imageLabel->setStyleSheet("QLabel { border: 2px solid gray; background-color: #2b2b2b; }");
    imageLabel->setMinimumSize(1000, 700);
    imageLabel->setText("No image loaded");
    imageLabel->setScaledContents(false);
    mainLayout->addWidget(imageLabel);

    QHBoxLayout* saveOptionsLayout = new QHBoxLayout();

    progressiveCheckBox = new QCheckBox("Progressive", this);
    saveOptionsLayout->addWidget(progressiveCheckBox);

    saveOptionsLayout->addWidget(new QLabel("DCT Method:", this));
    dctComboBox = new QComboBox(this);
    dctComboBox->addItem("Integer", 0);
    dctComboBox->addItem("Fast", 1);
    dctComboBox->addItem("Float", 2);
    saveOptionsLayout->addWidget(dctComboBox);

    saveOptionsLayout->addWidget(new QLabel("Quality:", this));
    qualitySlider = new QSlider(Qt::Horizontal, this);
    qualitySlider->setRange(0, 100);
    qualitySlider->setValue(75);
    saveOptionsLayout->addWidget(qualitySlider);

    qualitySpinBox = new QSpinBox(this);
    qualitySpinBox->setRange(0, 100);
    qualitySpinBox->setValue(75);
    saveOptionsLayout->addWidget(qualitySpinBox);

    saveOptionsLayout->addStretch();

    mainLayout->addLayout(saveOptionsLayout);
    mainLayout->addStretch();

    connect(loadButton, &QPushButton::clicked, this, &MainWindow::onLoadButtonClicked);
    connect(saveButton, &QPushButton::clicked, this, &MainWindow::onSaveButtonClicked);
    connect(infoButton, &QPushButton::clicked, this, &MainWindow::onInfoButtonClicked); // Подключаем слот
    connect(nextScanButton, &QPushButton::clicked, this, &MainWindow::onNextScanButtonClicked);
    connect(qualitySlider, &QSlider::valueChanged, this, &MainWindow::onQualityChanged);
    connect(qualitySpinBox, QOverload<int>::of(&QSpinBox::valueChanged),
            qualitySlider, &QSlider::setValue);
    connect(qualitySlider, &QSlider::valueChanged,
            qualitySpinBox, &QSpinBox::setValue);
}

void MainWindow::onLoadButtonClicked()
{
    QString filename = QFileDialog::getOpenFileName(this,
                                                    "Load JPEG Image", "", "JPEG Images (*.jpg *.jpeg)");

    if (filename.isEmpty()) {
        return;
    }

    // Сохраняем путь к файлу для последующего анализа
    currentFilePath = filename;

    QFileInfo fileInfo(filename);
    ImageHandler::HandlerType handlerType = ImageHandler::Progressive;

    if (imageHandler) {
        delete imageHandler;
    }
    imageHandler = ImageHandler::createHandler(handlerType);

    if (loadCommand) {
        delete loadCommand;
    }
    loadCommand = new LoadImageCommand(imageHandler, filename, this);
    loadCommand->execute();

    updateNextScanButton();
}

// слот с информацией об изображдении
void MainWindow::onInfoButtonClicked()
{
    if (currentImage.isNull()) {
        QMessageBox::warning(this, "Info", "No image loaded.");
        return;
    }

    int width = currentImage.width();
    int height = currentImage.height();
    int quality = estimateJpegQuality(currentFilePath);

    QString qualStr = (quality == -1) ? "Unknown" : QString::number(quality);

    QString infoText = QString(
                           "File: %1\n\n"
                           "Width: %2 pixels\n"
                           "Height: %3 pixels\n"
                           "Estimated Quality: %4")
                           .arg(QFileInfo(currentFilePath).fileName())
                           .arg(width)
                           .arg(height)
                           .arg(qualStr);

    QMessageBox::information(this, "JPEG Information", infoText);
}

// функции оценки качества jpeg
int MainWindow::estimateJpegQuality(const QString& filename)
{
    QFile file(filename);
    if (!file.open(QIODevice::ReadOnly)) return -1;

    QDataStream stream(&file);
    quint8 byte1, byte2;

    // Стандартная таблица яркости (JPEG Standard Luminance Quantization Table)
    const int std_luminance_quant_tbl[64] = {
        16, 11, 10, 16, 24, 40, 51, 61,
        12, 12, 14, 19, 26, 58, 60, 55,
        14, 13, 16, 24, 40, 57, 69, 56,
        14, 17, 22, 29, 51, 87, 80, 62,
        18, 22, 37, 56, 68, 109, 103, 77,
        24, 35, 55, 64, 81, 104, 113, 92,
        49, 64, 78, 87, 103, 121, 120, 101,
        72, 92, 95, 98, 112, 100, 103, 99
    };

    // Пропускаем SOI маркер (FF D8)
    stream >> byte1 >> byte2;
    if (byte1 != 0xFF || byte2 != 0xD8) return -1; // Не JPEG

    while (!stream.atEnd()) {
        quint8 marker;
        quint8 id;

        stream >> marker;
        while (marker != 0xFF && !stream.atEnd()) {
            stream >> marker; // Ищем маркер (0xFF)
        }
        stream >> id;

        if (id == 0xD9) break; // EOI (Конец изображения)
        if (id == 0xDA) break; // SOS (Начало сканирования - дальше идут данные)

        // DQT (Define Quantization Table) - Маркер 0xFFDB
        if (id == 0xDB) {
            quint16 length;
            stream >> length; // Длина сегмента

            // DQT может содержать несколько таблиц.
            // Нам нужна таблица яркости (обычно ID 0).
            qint64 bytesLeft = length - 2;

            while (bytesLeft > 0) {
                quint8 precisionAndId;
                stream >> precisionAndId;
                bytesLeft--;

                int tableId = precisionAndId & 0x0F;
                int precision = (precisionAndId >> 4) == 0 ? 8 : 16;

                if (tableId == 0 && precision == 8) {
                    // Нашли таблицу яркости (ID=0, 8 bit)
                    // Читаем первые несколько значений для оценки
                    // Обычно достаточно сравнить 1-й элемент или среднее

                    long totalParams = 0;
                    long totalStandard = 0;

                    for (int i = 0; i < 64; i++) {
                        quint8 val;
                        stream >> val;
                        // Используем первые 3 коэффициента (ZigZag 0,1,2 - DC и низкие частоты)
                        // Это дает наиболее точную оценку для стандартных алгоритмов
                        if (i < 3) {
                            totalParams += val;
                            totalStandard += std_luminance_quant_tbl[i];
                        }
                    }

                    // Расчет качества на основе масштабирования
                    // Если значения равны стандартным, качество = 50.
                    // Если все 1, качество = 100.

                    if (totalParams == 0) return 100;

                    double averageScale = (double)totalParams / totalStandard;
                    int quality;

                    if (averageScale <= 1.0) {
                        quality = 100 - (averageScale * 50.0);

                        if (averageScale <= 0.02) quality = 100;
                    } else {
                        quality = 50.0 / averageScale;
                    }

                    return qBound(1, quality, 100);
                } else {
                    // Пропускаем эту таблицу (64 байта для 8-бит)
                    int skip = (precision == 8) ? 64 : 128;
                    for(int k=0; k<skip; k++) {
                        quint8 dummy;
                        stream >> dummy;
                    }
                    bytesLeft -= skip;
                }
            }
        } else {
            // Пропускаем другие маркеры
            quint16 length;
            stream >> length;
            // Пропускаем данные маркера (длина включает 2 байта длины)
            for(int k=0; k<length-2; k++) {
                quint8 dummy;
                stream >> dummy;
            }
        }
    }

    file.close();
    return -1; // Не удалось найти DQT или рассчитать
}

void MainWindow::onSaveButtonClicked()
{
    if (currentImage.isNull()) {
        QMessageBox::warning(this, "Warning", "No image to save");
        return;
    }

    QString filename = QFileDialog::getSaveFileName(this,
                                                    "Save JPEG Image", "", "JPEG Images (*.jpg *.jpeg)");

    if (filename.isEmpty()) {
        return;
    }

    int quality = qualitySlider->value();
    bool progressive = progressiveCheckBox->isChecked();
    int dctMethod = dctComboBox->currentData().toInt();

    SaveImageCommand saveCommand(imageHandler, filename, currentImage,
                                 quality, progressive, dctMethod);

    if (saveCommand.execute()) {
        QMessageBox::information(this, "Success", "Image saved successfully");
    } else {
        QMessageBox::critical(this, "Error", "Failed to save image");
    }
}

void MainWindow::onNextScanButtonClicked()
{
    if (loadCommand && loadCommand->canLoadNextScan()) {
        loadCommand->executeNextScan();
        updateNextScanButton();
        statusBar()->showMessage(QString("Loaded next scan. Click '>' to load more."), 2000);
    } else {
        statusBar()->showMessage("No more scans available", 2000);
    }
}

void MainWindow::onQualityChanged(int value)
{
    Q_UNUSED(value);
}

void MainWindow::onImageLoaded(const QImage& image)
{
    currentImage = image;
    infoButton->setEnabled(true); // Активируем кнопку информации
    updateImageDisplay(image);
    updateNextScanButton();
}

void MainWindow::onLoadError(const QString& error)
{
    QMessageBox::critical(this, "Error", error);
    currentImage = QImage();
    infoButton->setEnabled(false); // Деактивируем кнопку
    updateImageDisplay(QImage());
    updateNextScanButton();
}

void MainWindow::updateImageDisplay(const QImage& image)
{
    if (image.isNull()) {
        imageLabel->setText("No image loaded");
        imageLabel->setPixmap(QPixmap());
        return;
    }

    QPixmap pixmap = QPixmap::fromImage(image);
    QSize labelSize = imageLabel->size();
    QSize scaledSize = pixmap.size();
    scaledSize.scale(labelSize, Qt::KeepAspectRatio);

    if (scaledSize != pixmap.size()) {
        pixmap = pixmap.scaled(scaledSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    imageLabel->setPixmap(pixmap);
    imageLabel->setText("");
}

void MainWindow::updateNextScanButton()
{
    if (loadCommand && imageHandler) {
        bool canLoad = loadCommand->canLoadNextScan();
        nextScanButton->setEnabled(canLoad);
    } else {
        nextScanButton->setEnabled(false);
    }
}
