#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "KeyBindDialog.h"
#include "StyleManager.h"
#include "Clicker.h"
#include "TrayManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QMessageBox>
#include <QSettings>
#include <QTimer>
#include <QGuiApplication>
#include <QStyleHints>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent), ui(new Ui::MainWindow) {
    ui->setupUi(this);
    this->setWindowIcon(QIcon(":/sources/iconDefault.ico"));

    bool isDark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    ui->labelClickerStateValue->setAlignment(Qt::AlignCenter);
    ui->labelWarningValue->setAlignment(Qt::AlignCenter);
    StyleManager::setStyleState(ui->labelClickerStateValue, Clicker::ClickerState::BindingKey, isDark);
    StyleManager::setStyleWarning(ui->labelWarningValue, Clicker::Warning::ZeroCps, isDark);

    // Ручная отрисовка QMovie с учётом devicePixelRatio
    // фикс размытия гифки при масштабе Windows 125%
    _movie = new QMovie(":/sources/sigma.gif", QByteArray(), this);
    qreal dpr = this->devicePixelRatioF();
    _movie->setScaledSize(QSize(128 * dpr, 128 * dpr));
    connect(_movie, &QMovie::frameChanged, this, [this, dpr](int) {
        QPixmap frame = _movie->currentPixmap();
        frame.setDevicePixelRatio(dpr);
        ui->labelSigmaGif->setPixmap(frame);
    });
    _movie->start();

    _clicker = new Clicker(this);

    connect(_clicker, &Clicker::modeChanged, this, [this](Clicker::ActivationMode mode) {
        ui->comboBoxActivationMode->setCurrentIndex(static_cast<int>(mode));
        if (_isConfigLoaded) _configManager.write(*_clicker);
    });

    connect(_clicker, &Clicker::bindChanged, this, [this](InputBinding bind) {
        ui->pushButtonActivationKey->setText(bind.toString());
        if (_isConfigLoaded) _configManager.write(*_clicker);
        if (_clicker->getBind().isValid())
            QTimer::singleShot(0, this, [this]() { _clicker->startHook(); });
    });

    connect(_clicker, &Clicker::mouseButtonChanged, this, [this](Qt::MouseButton mouseButton) {
        int index = 0;

        switch (mouseButton) {
        case Qt::MouseButton::LeftButton: index = 0; break;
        case Qt::MouseButton::RightButton: index = 1; break;
        case Qt::MouseButton::MiddleButton: index = 2; break;
        default: break;
        }

        ui->comboBoxMouseButton->setCurrentIndex(index);
        if (_isConfigLoaded) _configManager.write(*_clicker);
    });

    connect(_clicker, &Clicker::clicksPerSecondChanged, this, [this](unsigned clicks) {
        ui->spinBoxClicksPerSecond->setValue(clicks);
        if (_isConfigLoaded) _configManager.write(*_clicker);
    });

    connect(_clicker, &Clicker::clickDutyCycleChanged, this, [this](double value) {
        ui->doubleSpinBoxClickDutyCycle->setValue(value);
        if (_isConfigLoaded) _configManager.write(*_clicker);
    });

    connect(_clicker, &Clicker::stateChanged, this, [this](Clicker::ClickerState state) {
        bool isDark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
        StyleManager::setStyleState(ui->labelClickerStateValue, state, isDark);
        switch(state) {
        case Clicker::ClickerState::BindingKey: _setAppIcon(QIcon(":/sources/iconDefault.ico")); break;
        case Clicker::ClickerState::Ready: _setAppIcon(QIcon(":/sources/iconDefault.ico")); break;
        case Clicker::ClickerState::Active: _setAppIcon(QIcon(":/sources/iconActive.ico")); break;
        }
    });

    connect(_clicker, &Clicker::warningChanged, this, [this](Clicker::Warning warning) {
        bool isDark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
        StyleManager::setStyleWarning(ui->labelWarningValue, warning, isDark);
    });

    connect(_clicker, &Clicker::themeChanged, this, [this](Clicker::Theme theme) {
        switch(theme) {
        case Theme::System: QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Unknown); break;
        case Theme::Light: QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light); break;
        case Theme::Dark: QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark); break;
        }

        bool isDark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
        StyleManager::setStyleState(ui->labelClickerStateValue, _clicker->getState(), isDark);
        StyleManager::setStyleWarning(ui->labelWarningValue, _clicker->getWarning(), isDark);

        ui->comboBoxTheme->setCurrentIndex(static_cast<int>(theme));
        if (_isConfigLoaded) _configManager.write(*_clicker);
    });

    connect(_clicker, &Clicker::autoRunChanged, this, [this](bool arg1) {
        ui->checkBoxAutostartWithWindows->setCheckState(arg1 ? Qt::CheckState::Checked : Qt::CheckState::Unchecked);
        if (_isConfigLoaded) _configManager.write(*_clicker);
    });

    connect(_clicker, &Clicker::runInTrayChanged, this, [this](bool arg1) {
        ui->checkBoxRunInSystemTray->setCheckState(arg1 ? Qt::CheckState::Checked : Qt::CheckState::Unchecked);

        // При включении работы в трее так же включаем возможность включать приложение в свернутом режиме,
        // Аналогично при выключении трея выключаем опцию запуска в свернутом режиме, а так же делаем ее некликабельной
        ui->checkBoxStartMinimizedToTray->setEnabled(arg1);
        if (arg1 == false && _clicker->getStartInTray() == true) _clicker->setStartInTray(false);

        if (_isConfigLoaded) _configManager.write(*_clicker);
    });

    connect(_clicker, &Clicker::startInTrayChanged, this, [this](bool arg1) {
        ui->checkBoxStartMinimizedToTray->setCheckState(arg1 ? Qt::CheckState::Checked : Qt::CheckState::Unchecked);
        if (_isConfigLoaded) _configManager.write(*_clicker);
    });

    _clicker->loadConfig(_configManager);
    _isConfigLoaded = true;
}

MainWindow::~MainWindow() { delete ui; }

void MainWindow::run() {
    // форсируем ранюю инициализацию окна, чтобы при первом show() по клику в трее у нас не лагал UI
    setAttribute(Qt::WA_DontShowOnScreen, true);
    show();
    hide();
    setAttribute(Qt::WA_DontShowOnScreen, false);

    if (!(_clicker->getRunInTray() && _clicker->getStartInTray()))
        show();
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if (QApplication::activeModalWidget()) {
        // Пока открыт модальный диалог (например, KeyBindDialog),
        // не даём закрыть MainWindow — иначе quit() уйдёт во вложенный
        // event loop диалога, а не во внешний, и приложение зависнет.
        event->ignore();
        return;
    }
    if (_trayManager && _trayManager->isVisible()) {
        this->hide();
        event->ignore();
    }
    else event->accept();
}


void MainWindow::on_comboBoxActivationMode_currentIndexChanged(int index) {
    _clicker->setMode(static_cast<Clicker::ActivationMode>(index));
}

void MainWindow::on_pushButtonActivationKey_clicked() {
    KeyBindDialog dialog(_clicker->getMouseButton(), this);

    dialog.adjustSize(); // Обновляем размеры окна, чтобы расчеты были точными
    QPoint parentCenter = this->geometry().center();
    dialog.move(parentCenter.x() - dialog.width() / 2, parentCenter.y() - dialog.height() / 1.6);

    dialog.exec();

    if (dialog.isSelected()) {
        _clicker->setBind(dialog.getBind());
        ui->pushButtonActivationKey->setText(dialog.getBind().toString());
    }
}

void MainWindow::on_comboBoxMouseButton_currentIndexChanged(int index) {
    Qt::MouseButton mouseButton = Qt::MouseButton::NoButton;
    switch (index) {
    case 0: mouseButton = Qt::MouseButton::LeftButton; break;
    case 1: mouseButton = Qt::MouseButton::RightButton; break;
    case 2: mouseButton = Qt::MouseButton::MiddleButton; break;
    default: break;
    }

    if (mouseButton == _clicker->getBind().getMouseButton()) {
        QSignalBlocker blocker(ui->comboBoxMouseButton);
        ui->comboBoxMouseButton->setCurrentIndex(_lastValidMouseButtonIndex);

        QMessageBox::warning(this, "QClicker",
            "Can't set click button same as activation bind.");

        return;
    }

    _lastValidMouseButtonIndex = index;
    _clicker->setMouseButton(mouseButton);
}

void MainWindow::on_spinBoxClicksPerSecond_editingFinished() { ui->spinBoxClicksPerSecond->clearFocus(); }
void MainWindow::on_spinBoxClicksPerSecond_valueChanged(int arg1) {
    _clicker->setClicksPerSecond(arg1);

    if (arg1 > 0)
        _clicker->setWarning(Clicker::Warning::None);
    else
        _clicker->setWarning(Clicker::Warning::ZeroCps);
}

void MainWindow::on_doubleSpinBoxClickDutyCycle_editingFinished() { ui->doubleSpinBoxClickDutyCycle->clearFocus(); }
void MainWindow::on_doubleSpinBoxClickDutyCycle_valueChanged(double arg1) {
    _clicker->setClickDutyCycle(arg1);
}

void MainWindow::on_comboBoxTheme_currentIndexChanged(int index) {
    _clicker->setTheme(static_cast<Clicker::Theme>(index));
}

void MainWindow::on_pushButtonResetSettings_clicked() {
    _clicker->setMode(Clicker::ActivationMode::Hold);
    _clicker->setBind(InputBinding());
    _clicker->setMouseButton(Qt::LeftButton);
    _clicker->setClicksPerSecond(0);
    _clicker->setClickDutyCycle(0.0);
}

void MainWindow::on_pushButtonExit_clicked() { qApp->quit(); }

void MainWindow::on_pushButtonOk_clicked() { this->showMinimized(); }

void MainWindow::on_checkBoxAutostartWithWindows_checkStateChanged(const Qt::CheckState &arg1) {
    QSettings settings("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run", QSettings::NativeFormat);
    QString appName = "QClicker";

    if (arg1 == Qt::CheckState::Checked) {
        _clicker->setAutoRun(true);
        QString appPath = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
        settings.setValue(appName, "\"" + appPath + "\"");
    }
    else {
        settings.remove(appName);
        _clicker->setAutoRun(false);
    }
}

void MainWindow::on_checkBoxRunInSystemTray_checkStateChanged(const Qt::CheckState &arg1) {
    if (arg1 == Qt::CheckState::Checked) {
        _clicker->setRunInTray(true);
        _trayManager = new TrayManager(this, this);
        connect(this, &MainWindow::iconChanged, _trayManager, &TrayManager::setTrayIcon);
    }

    else {
        if (_trayManager) {
            _clicker->setRunInTray(false);
            delete _trayManager;
            _trayManager = nullptr;
        }
    }
}

void MainWindow::on_checkBoxStartMinimizedToTray_checkStateChanged(const Qt::CheckState &arg1) {
    if (arg1 == Qt::CheckState::Checked) {
        _clicker->setStartInTray(true);
    }
    else {
        _clicker->setStartInTray(false);
    }
}

void MainWindow::_setAppIcon(const QIcon &icon) {
    setWindowIcon(icon);                  // Меняем у главного окна
    emit iconChanged(icon);    // Рассылаем сигнал всем заинтересованным
}


