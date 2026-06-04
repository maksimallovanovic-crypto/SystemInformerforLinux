#include "processmodel.h"
#include "injector.h"
#include <fstream>
#include <algorithm>
#include <filesystem>
#include <unistd.h>
#include <sys/stat.h>
#include <pwd.h>

namespace fs = std::filesystem;

ProcessModel::ProcessModel(QObject *parent) : QAbstractItemModel(parent) {
    m_rootNode = std::make_unique<ProcessNode>();
    m_rootNode->pid = 0;
    m_numProcessors = sysconf(_SC_NPROCESSORS_ONLN);
    m_currentUid = getuid();
}

void ProcessModel::setDarkMode(bool dark) {
    m_isDarkMode = dark;
    emit dataChanged(index(0, 0), index(rowCount() - 1, columnCount() - 1));
}

int ProcessModel::getPidAt(const QModelIndex &index) const {
    if (!index.isValid()) return -1;
    return static_cast<ProcessNode*>(index.internalPointer())->pid;
}

bool ProcessModel::isWineAt(const QModelIndex &index) const {
    if (!index.isValid()) return false;
    return static_cast<ProcessNode*>(index.internalPointer())->isWine;
}

unsigned long long ProcessModel::getSystemTotalTicks() {
    std::ifstream file("/proc/stat");
    std::string cpu;
    unsigned long long u, n, s, i, io, irq, soft, steal;
    if (file >> cpu >> u >> n >> s >> i >> io >> irq >> soft >> steal) {
        return u + n + s + i + io + irq + soft + steal;
    }
    return 0;
}

QString ProcessModel::getProcessUser(int pid) {
    struct stat st;
    if (stat(("/proc/" + std::to_string(pid)).c_str(), &st) == 0) {
        if (struct passwd *pw = getpwuid(st.st_uid)) return QString::fromUtf8(pw->pw_name);
    }
    return "unknown";
}

void ProcessModel::updateData() {
    unsigned long long sys_total = getSystemTotalTicks();
    if (sys_total == 0) return;

    std::set<int> currentPids;

    // Обработка исчезающих («мертвых») строк
    for (auto it = m_deadProcesses.begin(); it != m_deadProcesses.end();) {
        (*it)->highlightTicksLeft--;
        if ((*it)->highlightTicksLeft <= 0) {
            int row = std::distance(m_deadProcesses.begin(), it);
            int realRow = m_rootNode->childNodes.size() + row; 
            
            beginRemoveRows(QModelIndex(), realRow, realRow);
            it = m_deadProcesses.erase(it);
            endRemoveRows();
        } else {
            ++it;
        }
    }

    // Сброс старой подсветки у живых процессов
    for (auto& [pid, node] : m_pidMap) {
        if (node->highlightType == ProcessNode::NEW_PROC) {
            node->highlightTicksLeft--;
            if (node->highlightTicksLeft <= 0) {
                node->highlightType = ProcessNode::NONE;
            }
        }
    }

    // Сканирование /proc
    for (const auto& entry : fs::directory_iterator("/proc")) {
        if (!entry.is_directory()) continue;
        std::string filename = entry.path().filename().string();
        if (!std::all_of(filename.begin(), filename.end(), ::isdigit)) continue;

        int pid = std::stoi(filename);
        currentPids.insert(pid);

        std::ifstream statFile("/proc/" + filename + "/stat");
        if (!statFile.is_open()) continue;

        int dummy, ppid;
        std::string name, state;
        statFile >> dummy;

        char ch; statFile >> ch; // '('
        while (statFile.get(ch) && ch != ')') name += ch;
        statFile >> state >> ppid;

        for (int i = 0; i < 10; ++i) statFile >> state;
        unsigned long long utime, stime;
        statFile >> utime >> stime;

        // Дифференциальный расчет CPU
        double cpu_usage = 0.0;
        if (m_cpuHistory.count(pid) && sys_total > m_cpuHistory[pid].sys_total) {
            unsigned long long p_diff = (utime + stime) - (m_cpuHistory[pid].utime + m_cpuHistory[pid].stime);
            unsigned long long s_diff = sys_total - m_cpuHistory[pid].sys_total;
            if (s_diff > 0) {
                cpu_usage = (static_cast<double>(p_diff) / s_diff) * 100.0 * m_numProcessors;
            }
        }
        m_cpuHistory[pid] = {utime, stime, sys_total};

        // Чтение памяти RSS
        double rss_mb = 0.0;
        std::ifstream statmFile("/proc/" + filename + "/statm");
        long pages; 
        if (statmFile >> pages >> pages) {
            rss_mb = (pages * sysconf(_SC_PAGESIZE)) / 1024.0 / 1024.0;
        }

        if (m_pidMap.count(pid)) {
            // Инкрементальное обновление существующего процесса
            ProcessNode* existingNode = m_pidMap[pid];
            existingNode->cpu_usage = cpu_usage;
            existingNode->memory_rss_mb = rss_mb;
            
            ProcessNode* parentNode = existingNode->parentNode;
            auto it = std::find_if(parentNode->childNodes.begin(), parentNode->childNodes.end(),
                                   [existingNode](const std::unique_ptr<ProcessNode>& ptr) { return ptr.get() == existingNode; });
            int row = std::distance(parentNode->childNodes.begin(), it);
            
            QModelIndex parentIndex = (parentNode == m_rootNode.get()) ? QModelIndex() : createIndex(row, 0, parentNode);
            emit dataChanged(index(row, 0, parentIndex), index(row, 5, parentIndex));
        } else {
            // Аккуратное добавление нового узла в дерево
            std::ifstream cmdFile("/proc/" + filename + "/cmdline");
            std::string cmdline; std::getline(cmdFile, cmdline);
            std::replace(cmdline.begin(), cmdline.end(), '\0', ' ');

            auto newNode = std::make_unique<ProcessNode>();
            newNode->pid = pid;
            newNode->ppid = ppid;
            newNode->name = QString::fromStdString(name);
            newNode->cpu_usage = cpu_usage;
            newNode->memory_rss_mb = rss_mb;
            newNode->cmdline = QString::fromStdString(cmdline);
            newNode->user = getProcessUser(pid);
            newNode->isWine = Injector::isWineProcess(pid);
            newNode->highlightType = ProcessNode::NEW_PROC;
            newNode->highlightTicksLeft = 2;

            ProcessNode* targetParent = m_rootNode.get();
            QModelIndex parentModelIndex = QModelIndex();
            
            if (m_pidMap.count(ppid) && ppid != pid) {
                targetParent = m_pidMap[ppid];
                ProcessNode* grandParent = targetParent->parentNode;
                auto it = std::find_if(grandParent->childNodes.begin(), grandParent->childNodes.end(),
                                       [targetParent](const std::unique_ptr<ProcessNode>& ptr) { return ptr.get() == targetParent; });
                int pRow = std::distance(grandParent->childNodes.begin(), it);
                parentModelIndex = createIndex(pRow, 0, targetParent);
            }

            int newRow = targetParent->childNodes.size();
            
            beginInsertRows(parentModelIndex, newRow, newRow);
            newNode->parentNode = targetParent;
            m_pidMap[pid] = newNode.get();
            targetParent->childNodes.push_back(std::move(newNode));
            endInsertRows();
        }
    }

    // Перевод закрытых процессов в состояние затухания
    for (auto it = m_pidMap.begin(); it != m_pidMap.end(); ) {
        int oldPid = it->first;
        ProcessNode* oldNode = it->second;

        if (currentPids.find(oldPid) == currentPids.end()) {
            // Фикс ошибки: Копируем только информационные поля, не задействуя unique_ptr
            auto deadNode = std::make_unique<ProcessNode>();
            deadNode->pid = oldNode->pid;
            deadNode->ppid = oldNode->ppid;
            deadNode->name = oldNode->name;
            deadNode->cpu_usage = oldNode->cpu_usage;
            deadNode->memory_rss_mb = oldNode->memory_rss_mb;
            deadNode->user = oldNode->user;
            deadNode->cmdline = oldNode->cmdline;
            deadNode->isWine = oldNode->isWine;
            
            deadNode->highlightType = ProcessNode::DEAD_PROC;
            deadNode->highlightTicksLeft = 2;

            ProcessNode* parentNode = oldNode->parentNode;
            auto childIt = std::find_if(parentNode->childNodes.begin(), parentNode->childNodes.end(),
                                        [oldNode](const std::unique_ptr<ProcessNode>& ptr) { return ptr.get() == oldNode; });
            int row = std::distance(parentNode->childNodes.begin(), childIt);
            
            QModelIndex parentModelIndex = (parentNode == m_rootNode.get()) ? QModelIndex() : createIndex(row, 0, parentNode);
            
            beginRemoveRows(parentModelIndex, row, row);
            parentNode->childNodes.erase(childIt);
            endRemoveRows();

            int deadRow = m_rootNode->childNodes.size() + m_deadProcesses.size();
            beginInsertRows(QModelIndex(), deadRow, deadRow);
            deadNode->parentNode = m_rootNode.get();
            m_deadProcesses.push_back(std::move(deadNode));
            endInsertRows();

            m_cpuHistory.erase(oldPid);
            it = m_pidMap.erase(it);
        } else {
            ++it;
        }
    }
}

QModelIndex ProcessModel::index(int row, int column, const QModelIndex &parent) const {
    if (!hasIndex(row, column, parent)) return QModelIndex();
    ProcessNode *parentCtx = parent.isValid() ? static_cast<ProcessNode*>(parent.internalPointer()) : m_rootNode.get();
    if (row < static_cast<int>(parentCtx->childNodes.size())) {
        return createIndex(row, column, parentCtx->childNodes[row].get());
    }
    return QModelIndex();
}

QModelIndex ProcessModel::parent(const QModelIndex &index) const {
    if (!index.isValid()) return QModelIndex();
    ProcessNode *childNode = static_cast<ProcessNode*>(index.internalPointer());
    ProcessNode *parentNode = childNode->parentNode;
    if (parentNode == m_rootNode.get() || parentNode == nullptr) return QModelIndex();

    ProcessNode *grandParent = parentNode->parentNode;
    auto it = std::find_if(grandParent->childNodes.begin(), grandParent->childNodes.end(),
                           [parentNode](const std::unique_ptr<ProcessNode>& ptr) { return ptr.get() == parentNode; });
    return createIndex(std::distance(grandParent->childNodes.begin(), it), 0, parentNode);
}

int ProcessModel::rowCount(const QModelIndex &parent) const {
    if (parent.column() > 0) return 0;
    ProcessNode *parentCtx = parent.isValid() ? static_cast<ProcessNode*>(parent.internalPointer()) : m_rootNode.get();
    return parentCtx->childNodes.size();
}

int ProcessModel::columnCount(const QModelIndex &) const { return 6; }

QVariant ProcessModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid()) return QVariant();
    ProcessNode *node = static_cast<ProcessNode*>(index.internalPointer());

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
            case 0: return node->name;
            case 1: return node->pid;
            case 2: return QString("%1%").arg(node->cpu_usage, 0, 'f', 1);
            case 3: return QString("%1 MB").arg(node->memory_rss_mb, 0, 'f', 1);
            case 4: return node->user;
            case 5: return node->cmdline;
        }
    }
    
    if (role == Qt::BackgroundRole) {
        if (node->highlightType == ProcessNode::NEW_PROC) {
            return m_isDarkMode ? QColor(25, 75, 25) : QColor(205, 245, 205);
        }
        if (node->highlightType == ProcessNode::DEAD_PROC) {
            return m_isDarkMode ? QColor(95, 25, 25) : QColor(245, 205, 205);
        }
        if (node->isWine) {
            return m_isDarkMode ? QColor(55, 25, 75) : QColor(235, 205, 245);
        }
        if (node->user == QString::fromUtf8(getpwuid(m_currentUid)->pw_name)) {
            return m_isDarkMode ? QColor(25, 45, 75) : QColor(215, 235, 255);
        }
    }
    return QVariant();
}

QVariant ProcessModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole) {
        switch (section) {
            case 0: return "Имя процесса";
            case 1: return "PID";
            case 2: return "CPU";
            case 3: return "Память (RSS)";
            case 4: return "Пользователь";
            case 5: return "Командная строка";
        }
    }
    return QVariant();
}
