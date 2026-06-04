#pragma once

#include <QMainWindow>
#include <QTreeView>
#include <QTableWidget>
#include <QTimer>
#include <QLineEdit>
#include <QSortFilterProxyModel>
#include <QTabWidget>
#include "processmodel.h"

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void onThemeToggled(bool checked);
    void showContextMenu(const QPoint &pos);
    void onInjectDll();
    void filterProcesses(const QString &text);
    void onProcessSelected(const QModelIndex &current, const QModelIndex &previous);
    void updateDetailedInfo();

private:
    void setupUi();
    void applyTheme(bool dark);
    void loadModules(int pid);
    void loadOpenedFiles(int pid);

    QTreeView *m_treeView;
    ProcessModel *m_model;
    QSortFilterProxyModel *m_proxyModel;
    QLineEdit *m_searchEdit;
    QTimer *m_timer;
    
    // Новые виджеты для детальной информации
    QTabWidget *m_tabWidget;
    QTableWidget *m_modulesTable;
    QTableWidget *m_filesTable;
    
    int m_selectedPid = -1;
    bool m_isDark = true;
};
