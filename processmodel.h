#pragma once

#include <QAbstractItemModel>
#include <QColor>
#include <QString>
#include <vector>
#include <unordered_map>
#include <memory>
#include <set>

struct ProcessNode {
    int pid;
    int ppid;
    QString name;
    double cpu_usage;
    double memory_rss_mb;
    QString user;
    QString cmdline;
    bool isWine;
    
    int highlightTicksLeft = 0; 
    enum HighlightType { NONE, NEW_PROC, DEAD_PROC } highlightType = NONE;

    ProcessNode* parentNode = nullptr;
    std::vector<std::unique_ptr<ProcessNode>> childNodes;
};

struct CpuSnapshot {
    unsigned long long utime;
    unsigned long long stime;
    unsigned long long sys_total;
};

class ProcessModel : public QAbstractItemModel {
    Q_OBJECT
public:
    explicit ProcessModel(QObject *parent = nullptr);
    
    void updateData();
    void setDarkMode(bool dark);
    int getPidAt(const QModelIndex &index) const;
    bool isWineAt(const QModelIndex &index) const;

    QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex &index) const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    unsigned long long getSystemTotalTicks();
    QString getProcessUser(int pid);

    std::unique_ptr<ProcessNode> m_rootNode;
    std::unordered_map<int, CpuSnapshot> m_cpuHistory;
    std::unordered_map<int, ProcessNode*> m_pidMap; 
    std::vector<std::unique_ptr<ProcessNode>> m_deadProcesses; 

    long m_numProcessors;
    uid_t m_currentUid;
    bool m_isDarkMode = true;
};