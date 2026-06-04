#include "mainwindow.h"
#include "injector.h"
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QFileDialog>
#include <QMessageBox>
#include <QVBoxLayout>
#include <QSplitter>
#include <QHeaderView>
#include <QKeyEvent>
#include <QShortcut>
#include <fstream>
#include <filesystem>
#include <unistd.h>

namespace fs = std::filesystem;

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setupUi();
    applyTheme(m_isDark);

    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, [this]() {
        m_model->updateData();
        updateDetailedInfo();
    });
    m_timer->start(1000);
}

void MainWindow::setupUi() {
    resize(1100, 750);
    setWindowTitle("Advanced Linux System Informer (Pro)");

    QMenu *settingsMenu = menuBar()->addMenu("Настройки");
    QAction *themeAction = settingsMenu->addAction("Темная тема");
    themeAction->setCheckable(true);
    themeAction->setChecked(m_isDark);
    connect(themeAction, &QAction::toggled, this, &MainWindow::onThemeToggled);

    QWidget *centralWidget = new QWidget(this);
    QVBoxLayout *mainLayout = new QVBoxLayout(centralWidget);

    // Поиск
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText("Поиск процесса (нажмите Esc для закрытия)...");
    m_searchEdit->setVisible(false);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &MainWindow::filterProcesses);
    mainLayout->addWidget(m_searchEdit);

    // Используем Splitter, чтобы пользователь мог регулировать высоту панелей
    QSplitter *splitter = new QSplitter(Qt::Vertical, this);

    // Верхняя панель: Дерево процессов
    m_treeView = new QTreeView(this);
    m_model = new ProcessModel(this);
    m_proxyModel = new QSortFilterProxyModel(this);
    m_proxyModel->setSourceModel(m_model);
    m_proxyModel->setFilterKeyColumn(0);
    m_proxyModel->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_proxyModel->setRecursiveFilteringEnabled(true);

    m_treeView->setModel(m_proxyModel);
    m_treeView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_treeView->header()->setSectionResizeMode(QHeaderView::Interactive);
    m_treeView->setSelectionBehavior(QAbstractItemView::SelectRows);
    connect(m_treeView, &QTreeView::customContextMenuRequested, this, &MainWindow::showContextMenu);
    
    // Отслеживаем выбор процесса пользователем
    connect(m_treeView->selectionModel(), &QItemSelectionModel::currentChanged, this, &MainWindow::onProcessSelected);
    splitter->addWidget(m_treeView);

    // Нижняя панель: Вкладки с инфой
    m_tabWidget = new QTabWidget(this);
    
    m_modulesTable = new QTableWidget(this);
    m_modulesTable->setColumnCount(3);
    m_modulesTable->setHorizontalHeaderLabels({"Адрес памяти", "Права", "Загруженный модуль (.dll / .so)"});
    m_modulesTable->horizontalHeader()->setStretchLastSection(true);
    
    m_filesTable = new QTableWidget(this);
    m_filesTable->setColumnCount(2);
    m_filesTable->setHorizontalHeaderLabels({"Дескриптор", "Путь к открытому файлу / сокету"});
    m_filesTable->horizontalHeader()->setStretchLastSection(true);

    m_tabWidget->addTab(m_modulesTable, "Загруженные модули / DLL");
    m_tabWidget->addTab(m_filesTable, "Открытые файлы (Handles)");
    
    splitter->addWidget(m_tabWidget);
    mainLayout->addWidget(splitter);
    
    setCentralWidget(centralWidget);

    // Горячие клавиши
    QShortcut *searchShortcut = new QShortcut(QKeySequence(Qt::ControlModifier | Qt::Key_F), this);
    connect(searchShortcut, &QShortcut::activated, this, [this]() {
        m_searchEdit->setVisible(true);
        m_searchEdit->setFocus();
        m_searchEdit->selectAll();
    });

    QShortcut *escShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escShortcut, &QShortcut::activated, this, [this]() {
        if (m_searchEdit->isVisible()) {
            m_searchEdit->clear();
            m_searchEdit->setVisible(false);
            m_treeView->setFocus();
        }
    });

    m_model->updateData();
    m_treeView->expandAll();
}

void MainWindow::onProcessSelected(const QModelIndex &current, const QModelIndex &) {
    if (!current.isValid()) return;
    QModelIndex originIndex = m_proxyModel->mapToSource(current);
    m_selectedPid = m_model->getPidAt(originIndex);
    updateDetailedInfo();
}

void MainWindow::updateDetailedInfo() {
    if (m_selectedPid <= 0) {
        m_modulesTable->setRowCount(0);
        m_filesTable->setRowCount(0);
        return;
    }
    loadModules(m_selectedPid);
    loadOpenedFiles(m_selectedPid);
}

void MainWindow::loadModules(int pid) {
    m_modulesTable->setRowCount(0);
    std::ifstream mapsFile("/proc/" + std::to_string(pid) + "/maps");
    if (!mapsFile.is_open()) return;

    std::string line;
    int row = 0;
    while (std::getline(mapsFile, line)) {
        // Парсим строку вида: 7f39b1a00000-7f39b1a28000 r-xp 00000000 08:01 123456 /usr/lib/libc.so
        std::stringstream ss(line);
        std::string address, perms, offset, dev, inode, path;
        ss >> address >> perms >> offset >> dev >> inode;
        std::getline(ss, path);
        
        // Убираем лишние пробелы
        path = QString::fromStdString(path).trimmed().toStdString();
        if (path.empty() || path[0] == '[') continue; // Пропускаем [stack], [heap] и т.д.

        // Чтобы не дублировать одинаковые библиотеки (так как они проецируются несколькими кусками)
        bool exists = false;
        for (int i = 0; i < m_modulesTable->rowCount(); ++i) {
            if (m_modulesTable->item(i, 2)->text() == QString::fromStdString(path)) {
                exists = true; break;
            }
        }
        if (exists) continue;

        m_modulesTable->insertRow(row);
        m_modulesTable->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(address)));
        m_modulesTable->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(perms)));
        m_modulesTable->setItem(row, 2, new QTableWidgetItem(QString::fromStdString(path)));
        row++;
    }
}

void MainWindow::loadOpenedFiles(int pid) {
    m_filesTable->setRowCount(0);
    std::string fdPath = "/proc/" + std::to_string(pid) + "/fd/";
    if (!fs::exists(fdPath)) return;

    int row = 0;
    try {
        for (const auto& entry : fs::directory_iterator(fdPath)) {
            std::string fdName = entry.path().filename().string();
            std::error_code ec;
            std::filesystem::path target = fs::read_symlink(entry.path(), ec);
            
            if (!ec) {
                m_filesTable->insertRow(row);
                m_filesTable->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(fdName)));
                m_filesTable->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(target.string())));
                row++;
            }
        }
    } catch (...) {}
}

void MainWindow::keyPressEvent(QKeyEvent *event) {
    QMainWindow::keyPressEvent(event);
}

void MainWindow::filterProcesses(const QString &text) {
    m_proxyModel->setFilterFixedString(text);
    if (!text.isEmpty()) {
        m_treeView->expandAll();
    }
}

void MainWindow::onThemeToggled(bool checked) {
    m_isDark = checked;
    applyTheme(m_isDark);
    m_model->setDarkMode(m_isDark);
}

void MainWindow::applyTheme(bool dark) {
    if (dark) {
        setStyleSheet(R"(
            QMainWindow { background-color: #1e1e1e; }
            QTreeView, QTableWidget { 
                background-color: #252526; 
                color: #d4d4d4; 
                gridline-color: #3f3f46;
                font-family: 'Monospace';
            }
            QTabWidget::pane { border: 1px solid #3f3f46; background: #252526; }
            QTabBar::tab { background: #2d2d30; color: #b5b5b5; padding: 8px; border: 1px solid #3f3f46; }
            QTabBar::tab:selected { background: #1e1e1e; color: #ffffff; border-bottom: none; }
            QLineEdit {
                background-color: #2d2d30;
                color: #f1f1f1;
                border: 1px solid #3f3f46;
                padding: 4px;
                border-radius: 4px;
            }
            QHeaderView::section { 
                background-color: #2d2d30; 
                color: #f1f1f1; 
                border: 1px solid #3f3f46;
                padding: 4px;
            }
            QMenuBar { background-color: #2d2d30; color: #f1f1f1; }
            QMenuBar::item:selected { background-color: #3e3e42; }
            QMenu { background-color: #1e1e1e; color: #f1f1f1; border: 1px solid #3f3f46; }
            QMenu::item:selected { background-color: #007acc; }
        )");
    } else {
        setStyleSheet("");
    }
}

void MainWindow::showContextMenu(const QPoint &pos) {
    QModelIndex proxyIndex = m_treeView->indexAt(pos);
    if (!proxyIndex.isValid()) return;

    QMenu contextMenu(this);
    QAction *injectAction = contextMenu.addAction("Внедрить DLL (Inject DLL)");
    connect(injectAction, &QAction::triggered, this, &MainWindow::onInjectDll);
    contextMenu.exec(m_treeView->viewport()->mapToGlobal(pos));
}

void MainWindow::onInjectDll() {
    QModelIndex proxyIndex = m_treeView->currentIndex();
    if (!proxyIndex.isValid()) return;

    QModelIndex originIndex = m_proxyModel->mapToSource(proxyIndex);
    int pid = m_model->getPidAt(originIndex);
    if (pid <= 0) return;

    QString dllPath = QFileDialog::getOpenFileName(this, "Выберите DLL файл для инжекта", QDir::homePath(), "Динамические библиотеки (*.dll);;Все файлы (*)");
    if (dllPath.isEmpty()) return;

    bool success = Injector::injectDll(pid, dllPath.toStdString());
    if (success) {
        QMessageBox::information(this, "Успех", QString("Запрос на инжекцию DLL в процесс PID %1 выполнен.").arg(pid));
        loadModules(pid); // Сразу обновляем список модулей, чтобы увидеть изменения!
    } else {
        QMessageBox::critical(this, "Ошибка", "Не удалось выполнить инжекцию.");
    }
}
