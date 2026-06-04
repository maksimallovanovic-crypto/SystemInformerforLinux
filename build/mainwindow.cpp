#include "mainwindow.h"
#include "injector.h"
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QFileDialog>
#include <QMessageBox>
#include <QVBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QShortcut>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setupUi();
    applyTheme(m_isDark);

    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, [this]() {
        m_model->updateData();
    });
    m_timer->start(1000);
}

void MainWindow::setupUi() {
    resize(1000, 600);
    setWindowTitle("Advanced Linux System Informer");

    QMenu *settingsMenu = menuBar()->addMenu("Настройки");
    QAction *themeAction = settingsMenu->addAction("Темная тема");
    themeAction->setCheckable(true);
    themeAction->setChecked(m_isDark);
    connect(themeAction, &QAction::toggled, this, &MainWindow::onThemeToggled);

    QWidget *centralWidget = new QWidget(this);
    QVBoxLayout *layout = new QVBoxLayout(centralWidget);

    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText("Поиск процесса (нажмите Esc для закрытия)...");
    m_searchEdit->setVisible(false);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &MainWindow::filterProcesses);
    layout->addWidget(m_searchEdit);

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
    m_treeView->header()->setStretchLastSection(true);
    m_treeView->setSelectionBehavior(QAbstractItemView::SelectRows);

    connect(m_treeView, &QTreeView::customContextMenuRequested, this, &MainWindow::showContextMenu);

    layout->addWidget(m_treeView);
    setCentralWidget(centralWidget);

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
            QTreeView { 
                background-color: #252526; 
                color: #d4d4d4; 
                gridline-color: #3f3f46;
                font-family: 'Monospace';
            }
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
    
    // Кнопка ТЕПЕРЬ ВСЕГДА АКТИВНА для любого процесса в списке
    injectAction->setEnabled(true);

    connect(injectAction, &QAction::triggered, this, &MainWindow::onInjectDll);
    contextMenu.exec(m_treeView->viewport()->mapToGlobal(pos));
}

void MainWindow::onInjectDll() {
    QModelIndex proxyIndex = m_treeView->currentIndex();
    if (!proxyIndex.isValid()) return;

    QModelIndex originIndex = m_proxyModel->mapToSource(proxyIndex);
    int pid = m_model->getPidAt(originIndex);
    if (pid <= 0) return;

    // Открываем диалог выбора файла .dll
    QString dllPath = QFileDialog::getOpenFileName(this, 
        "Выберите DLL файл для инжекта", 
        QDir::homePath(), 
        "Динамические библиотеки (*.dll);;Все файлы (*)");
        
    if (dllPath.isEmpty()) return; // Если пользователь закрыл окно и ничего не выбрал

    bool success = Injector::injectDll(pid, dllPath.toStdString());
    if (success) {
        QMessageBox::information(this, "Успех", QString("Запрос на инжекцию DLL в процесс PID %1 выполнен.").arg(pid));
    } else {
        QMessageBox::critical(this, "Ошибка", "Не удалось выполнить инжекцию. Проверьте вывод терминала.");
    }
}
