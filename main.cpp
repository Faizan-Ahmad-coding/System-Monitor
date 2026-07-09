/*
 * ============================================================
 *  SYSTEM RESOURCE MONITOR & PERFORMANCE ANALYZER
 *  Single-File Windows Version for Dev C++
 * ============================================================
 *  Build: Dev C++ -> Project Options -> Parameters:
 *    C++ Compiler: -std=c++11
 *    Linker:       -lpsapi
 *  Then: Execute -> Compile & Run (F11)
 * ============================================================
 */

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#include <iomanip>
#include <numeric>
#include <limits>
#include <ctime>
#include <cmath>
#include <map>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
#include <direct.h>    // Windows _mkdir
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>

using namespace std;

// ================================================================
//                     UTILITY FUNCTIONS
// ================================================================

string getCurrentTimestamp() {
    time_t now = time(nullptr);
    struct tm t;
    localtime_s(&t, &now);
    char buf[64];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
    return string(buf);
}

string getCurrentDate() {
    time_t now = time(nullptr);
    struct tm t;
    localtime_s(&t, &now);
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%d", &t);
    return string(buf);
}

string formatBytes(ULONGLONG bytes) {
    ostringstream oss;
    oss << fixed << setprecision(2);
    double gb = 1073741824.0, mb = 1048576.0, kb = 1024.0;
    if (bytes >= gb)       oss << (double)bytes / gb << " GB";
    else if (bytes >= mb)  oss << (double)bytes / mb << " MB";
    else if (bytes >= kb)  oss << (double)bytes / kb << " KB";
    else                   oss << bytes << " B";
    return oss.str();
}

string formatUptime(DWORD seconds) {
    int d = seconds / 86400; seconds %= 86400;
    int h = seconds / 3600;  seconds %= 3600;
    int m = seconds / 60;
    ostringstream oss;
    oss << d << "d " << h << "h " << m << "m";
    return oss.str();
}

string trim(const string& s) {
    size_t f = s.find_first_not_of(" \t\n\r");
    if (f == string::npos) return "";
    size_t l = s.find_last_not_of(" \t\n\r");
    return s.substr(f, l - f + 1);
}

void ensureDir(const string& dir) {
    _mkdir(dir.c_str());  // OK if already exists
}

ULONGLONG fileTimeToUll(const FILETIME& ft) {
    ULARGE_INTEGER li;
    li.LowPart = ft.dwLowDateTime;
    li.HighPart = ft.dwHighDateTime;
    return li.QuadPart;
}

// ================================================================
//                     CONFIG MANAGER
// ================================================================

struct SystemConfig {
    int    monitoringInterval    = 2;
    double cpuThreshold          = 80.0;
    double memoryThreshold       = 85.0;
    double diskThreshold         = 90.0;
    string logFileLocation       = "./logs/";
    string reportExportDirectory = "./reports/";
};

class ConfigManager {
    string configPath_;
    SystemConfig config_;
public:
    explicit ConfigManager(const string& path = "config.json")
        : configPath_(path) {}

    bool loadConfig() {
        ifstream f(configPath_);
        if (!f.is_open()) {
            cout << "[Config] File not found: " << configPath_
                 << " — using defaults.\n";
            return false;
        }
        string line;
        while (getline(f, line)) {
            line = trim(line);
            if (line.empty() || line[0]=='{' || line[0]=='}') continue;
            if (!line.empty() && line.back()==',') line.pop_back();
            size_t c = line.find(':');
            if (c == string::npos) continue;
            string key   = trim(line.substr(0, c));
            string value = trim(line.substr(c + 1));
            if (key.size()>=2 && key.front()=='"'  && key.back()=='"')
                key = key.substr(1, key.size()-2);
            if (value.size()>=2 && value.front()=='"' && value.back()=='"')
                value = value.substr(1, value.size()-2);

            if      (key=="monitoringInterval")    config_.monitoringInterval    = stoi(value);
            else if (key=="cpuThreshold")           config_.cpuThreshold          = stod(value);
            else if (key=="memoryThreshold")        config_.memoryThreshold       = stod(value);
            else if (key=="diskThreshold")          config_.diskThreshold         = stod(value);
            else if (key=="logFileLocation")        config_.logFileLocation       = value;
            else if (key=="reportExportDirectory")  config_.reportExportDirectory = value;
        }
        f.close();
        cout << "[Config] Loaded from " << configPath_ << "\n";
        return true;
    }

    bool saveConfig() {
        ofstream f(configPath_);
        if (!f.is_open()) return false;
        f << "{\n";
        f << "    \"monitoringInterval\": "      << config_.monitoringInterval    << ",\n";
        f << "    \"cpuThreshold\": "             << config_.cpuThreshold          << ",\n";
        f << "    \"memoryThreshold\": "          << config_.memoryThreshold       << ",\n";
        f << "    \"diskThreshold\": "            << config_.diskThreshold         << ",\n";
        f << "    \"logFileLocation\": \""        << config_.logFileLocation       << "\",\n";
        f << "    \"reportExportDirectory\": \""  << config_.reportExportDirectory << "\"\n";
        f << "}\n";
        f.close();
        cout << "[Config] Saved to " << configPath_ << "\n";
        return true;
    }

    SystemConfig getConfig() const { return config_; }
    void setConfig(const SystemConfig& c) { config_ = c; }

    void updateMonitoringInterval(int v)    { config_.monitoringInterval = v; }
    void updateCpuThreshold(double v)       { config_.cpuThreshold = v; }
    void updateMemoryThreshold(double v)    { config_.memoryThreshold = v; }
    void updateDiskThreshold(double v)      { config_.diskThreshold = v; }
    void updateLogFileLocation(const string& v)       { config_.logFileLocation = v; }
    void updateReportExportDir(const string& v)       { config_.reportExportDirectory = v; }
};

// ================================================================
//                     SYSTEM INFORMATION
// ================================================================

struct SystemInformation {
    string operatingSystem;
    string cpuModel;
    int    cpuCores = 0;
    ULONGLONG totalRAM = 0;
    ULONGLONG availableRAM = 0;
    ULONGLONG diskCapacity = 0;
    string hostName;
    DWORD  uptimeSeconds = 0;
};

class SystemInfo {
public:
    SystemInformation gatherSystemInfo() {
        SystemInformation info;
        info.operatingSystem = getOSInfo();
        info.cpuModel        = getCPUModel();
        info.cpuCores        = getCPUCores();
        info.totalRAM        = getTotalRAM();
        info.availableRAM    = getAvailableRAM();
        info.diskCapacity    = getDiskCapacity("C:\\");
        info.hostName        = getHostName();
        info.uptimeSeconds   = getUptime();
        return info;
    }

    static void displaySystemInfo(const SystemInformation& i) {
        cout << "\n============ SYSTEM INFORMATION ============\n";
        cout << "Operating System  : " << i.operatingSystem << "\n";
        cout << "CPU Model         : " << i.cpuModel << "\n";
        cout << "CPU Cores         : " << i.cpuCores << "\n";
        cout << "Total RAM         : " << formatBytes(i.totalRAM) << "\n";
        cout << "Available RAM     : " << formatBytes(i.availableRAM) << "\n";
        cout << "Disk Capacity (C:): " << formatBytes(i.diskCapacity) << "\n";
        cout << "Host Name         : " << i.hostName << "\n";
        cout << "System Uptime     : " << formatUptime(i.uptimeSeconds) << "\n";
        cout << "============================================\n";
    }

private:
    static string getOSInfo() {
        HKEY hKey;
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE,
            "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
            0, KEY_READ, &hKey) != ERROR_SUCCESS)
            return "Windows (Unknown)";

        char name[256] = {}, ver[64] = {}, build[64] = {};
        DWORD sz;
        sz = 256; RegQueryValueExA(hKey, "ProductName", NULL, NULL, (LPBYTE)name, &sz);
        sz = 64;  RegQueryValueExA(hKey, "CurrentVersion", NULL, NULL, (LPBYTE)ver, &sz);
        sz = 64;  RegQueryValueExA(hKey, "CurrentBuildNumber", NULL, NULL, (LPBYTE)build, &sz);
        RegCloseKey(hKey);
        return string(name) + " (v" + ver + ", Build " + build + ")";
    }

    static string getCPUModel() {
        HKEY hKey;
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE,
            "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
            0, KEY_READ, &hKey) != ERROR_SUCCESS)
            return "Unknown";
        char name[256] = {};
        DWORD sz = 256;
        RegQueryValueExA(hKey, "ProcessorNameString", NULL, NULL, (LPBYTE)name, &sz);
        RegCloseKey(hKey);
        return trim(string(name));
    }

    static int getCPUCores() {
        SYSTEM_INFO si; GetSystemInfo(&si);
        return (int)si.dwNumberOfProcessors;
    }

    static ULONGLONG getTotalRAM() {
        MEMORYSTATUSEX ms; ms.dwLength = sizeof(ms);
        GlobalMemoryStatusEx(&ms);
        return ms.ullTotalPhys;
    }

    static ULONGLONG getAvailableRAM() {
        MEMORYSTATUSEX ms; ms.dwLength = sizeof(ms);
        GlobalMemoryStatusEx(&ms);
        return ms.ullAvailPhys;
    }

    static ULONGLONG getDiskCapacity(const string& drive) {
        ULARGE_INTEGER total;
        if (GetDiskFreeSpaceExA(drive.c_str(), NULL, &total, NULL))
            return total.QuadPart;
        return 0;
    }

    static string getHostName() {
        char buf[256]; DWORD sz = 256;
        if (GetComputerNameA(buf, &sz)) return string(buf);
        return "Unknown";
    }

    static DWORD getUptime() {
        return GetTickCount() / 1000;
    }
};

// ================================================================
//                     CPU MONITOR
// ================================================================

struct CPUData {
    double usagePercent = 0.0;
    int    activeCores  = 0;
    vector<double> usageHistory;
};

class CPUMonitor {
    ULARGE_INTEGER prevIdle_, prevKernel_, prevUser_;
    bool hasPrev_ = false;
    vector<double> history_;
    int historySize_ = 60;
    double lastUsage_ = 0.0;

public:
    CPUMonitor() {
        prevIdle_.QuadPart = prevKernel_.QuadPart = prevUser_.QuadPart = 0;
    }

    // Non-blocking update (for background thread)
    void update() {
        FILETIME idle, kernel, user;
        if (!GetSystemTimes(&idle, &kernel, &user)) return;

        ULARGE_INTEGER id, kr, us;
        id.LowPart = idle.dwLowDateTime;   id.HighPart = idle.dwHighDateTime;
        kr.LowPart = kernel.dwLowDateTime; kr.HighPart = kernel.dwHighDateTime;
        us.LowPart = user.dwLowDateTime;   us.HighPart = user.dwHighDateTime;

        if (hasPrev_) {
            ULONGLONG sys = (kr.QuadPart - prevKernel_.QuadPart)
                          + (us.QuadPart - prevUser_.QuadPart);
            ULONGLONG idl = id.QuadPart - prevIdle_.QuadPart;
            if (sys > 0)
                lastUsage_ = (1.0 - (double)idl / (double)sys) * 100.0;
            history_.push_back(lastUsage_);
            if ((int)history_.size() > historySize_)
                history_.erase(history_.begin());
        }
        prevIdle_ = id; prevKernel_ = kr; prevUser_ = us;
        hasPrev_ = true;
    }

    // Blocking measurement (for on-demand)
    CPUData getCPUData() {
        update();
        Sleep(500);
        update();
        CPUData d;
        d.usagePercent = lastUsage_;
        SYSTEM_INFO si; GetSystemInfo(&si);
        d.activeCores = (int)si.dwNumberOfProcessors;
        d.usageHistory = history_;
        return d;
    }

    double getLastUsage() const { return lastUsage_; }
    CPUData getCurrentData() const {
        CPUData d;
        d.usagePercent = lastUsage_;
        SYSTEM_INFO si; GetSystemInfo(&si);
        d.activeCores = (int)si.dwNumberOfProcessors;
        d.usageHistory = history_;
        return d;
    }

    static void displayCPUData(const CPUData& d) {
        cout << "\n============ CPU MONITORING ============\n";
        cout << fixed << setprecision(1);
        cout << "CPU Usage       : " << d.usagePercent << "%\n";
        cout << "Active Cores    : " << d.activeCores << "\n";
        cout << "Usage History   : ";
        int n = min((int)d.usageHistory.size(), 20);
        for (int i = (int)d.usageHistory.size() - n;
             i < (int)d.usageHistory.size(); ++i)
            cout << setprecision(0) << d.usageHistory[i] << "% ";
        cout << "\n========================================\n";
    }
};

// ================================================================
//                     MEMORY MONITOR
// ================================================================

struct MemoryData {
    ULONGLONG totalMemory = 0;
    ULONGLONG usedMemory  = 0;
    ULONGLONG availableMemory = 0;
    double    usagePercent = 0.0;
    ULONGLONG swapTotal   = 0;
    ULONGLONG swapUsed    = 0;
    ULONGLONG swapFree    = 0;
};

class MemoryMonitor {
public:
    MemoryData getMemoryData() {
        MemoryData d;
        MEMORYSTATUSEX ms; ms.dwLength = sizeof(ms);
        if (GlobalMemoryStatusEx(&ms)) {
            d.totalMemory    = ms.ullTotalPhys;
            d.availableMemory = ms.ullAvailPhys;
            d.usedMemory     = d.totalMemory - d.availableMemory;
            d.usagePercent   = (d.totalMemory > 0)
                ? (double)d.usedMemory / d.totalMemory * 100.0 : 0.0;
            // Page file = swap equivalent
            d.swapTotal = ms.ullTotalPageFile;
            d.swapFree  = ms.ullAvailPageFile;
            d.swapUsed  = d.swapTotal - d.swapFree;
        }
        return d;
    }

    double getCurrentUsagePercent() {
        return getMemoryData().usagePercent;
    }

    static void displayMemoryData(const MemoryData& d) {
        cout << "\n============ MEMORY MONITORING ============\n";
        cout << "Total Memory     : " << formatBytes(d.totalMemory) << "\n";
        cout << "Used Memory      : " << formatBytes(d.usedMemory) << "\n";
        cout << "Available Memory : " << formatBytes(d.availableMemory) << "\n";
        cout << fixed << setprecision(2);
        cout << "Usage Percentage : " << d.usagePercent << "%\n";
        if (d.swapTotal > 0) {
            cout << "Page File Total  : " << formatBytes(d.swapTotal) << "\n";
            cout << "Page File Used   : " << formatBytes(d.swapUsed) << "\n";
            cout << "Page File Free   : " << formatBytes(d.swapFree) << "\n";
        } else {
            cout << "Page File        : Not available\n";
        }
        cout << "===========================================\n";
    }
};

// ================================================================
//                     DISK MONITOR
// ================================================================

struct DiskData {
    string   mountPoint;
    ULONGLONG totalSpace = 0;
    ULONGLONG usedSpace  = 0;
    ULONGLONG freeSpace  = 0;
    double   usagePercent = 0.0;
};

class DiskMonitor {
    string drive_ = "C:\\";
public:
    explicit DiskMonitor(const string& drive = "C:\\") : drive_(drive) {}

    DiskData getDiskData() {
        DiskData d;
        d.mountPoint = drive_;
        ULARGE_INTEGER freeAvail, total, freeBytes;
        if (GetDiskFreeSpaceExA(drive_.c_str(), &freeAvail, &total, &freeBytes)) {
            d.totalSpace   = total.QuadPart;
            d.freeSpace    = freeBytes.QuadPart;
            d.usedSpace    = d.totalSpace - d.freeSpace;
            d.usagePercent = (d.totalSpace > 0)
                ? (double)d.usedSpace / d.totalSpace * 100.0 : 0.0;
        }
        return d;
    }

    double getCurrentUsagePercent() { return getDiskData().usagePercent; }
    void setDrive(const string& d) { drive_ = d; }
    string getDrive() const { return drive_; }

    static void displayDiskData(const DiskData& d) {
        cout << "\n============ DISK MONITORING ============\n";
        cout << "Drive           : " << d.mountPoint << "\n";
        cout << "Total Space     : " << formatBytes(d.totalSpace) << "\n";
        cout << "Used Space      : " << formatBytes(d.usedSpace) << "\n";
        cout << "Free Space      : " << formatBytes(d.freeSpace) << "\n";
        cout << fixed << setprecision(2);
        cout << "Usage Percentage: " << d.usagePercent << "%\n";
        cout << "=========================================\n";
    }
};

// ================================================================
//                     PROCESS MANAGER
// ================================================================

struct ProcessInfo {
    DWORD    pid = 0;
    string   name;
    string   user;
    double   cpuUsage     = 0.0;
    SIZE_T   memoryKB     = 0;
    SIZE_T   virtualMemKB = 0;
    DWORD    threads      = 0;
    LONG     priority     = 0;
    // Internal tracking
    ULONGLONG kernelTime  = 0;
    ULONGLONG userTime    = 0;
};

class ProcessManager {
    // For delta-based CPU calculation
    ULONGLONG prevSysKernel_ = 0, prevSysUser_ = 0;
    map<DWORD, pair<ULONGLONG, ULONGLONG>> prevProcTimes_;
    bool hasPrev_ = false;

public:
    vector<ProcessInfo> getProcessList() {
        vector<ProcessInfo> procs;

        // Get current system times
        FILETIME sysIdle, sysKernel, sysUser;
        GetSystemTimes(&sysIdle, &sysKernel, &sysUser);
        ULONGLONG curSysKernel = fileTimeToUll(sysKernel);
        ULONGLONG curSysUser   = fileTimeToUll(sysUser);

        // Enumerate processes
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return procs;

        PROCESSENTRY32 pe; pe.dwSize = sizeof(pe);
        if (Process32First(snap, &pe)) {
            do {
                ProcessInfo info;
                info.pid      = pe.th32ProcessID;
                info.name     = pe.szExeFile;
                info.threads  = pe.cntThreads;
                info.priority = pe.pcPriClassBase;

                HANDLE hProc = OpenProcess(
                    PROCESS_QUERY_INFORMATION | PROCESS_VM_READ,
                    FALSE, pe.th32ProcessID);

                if (hProc) {
                    // Memory info
                    PROCESS_MEMORY_COUNTERS pmc;
                    if (GetProcessMemoryInfo(hProc, &pmc, sizeof(pmc))) {
                        info.memoryKB     = pmc.WorkingSetSize / 1024;
                        info.virtualMemKB = pmc.PagefileUsage  / 1024;
                    }

                    // CPU times
                    FILETIME creation, exitTime, kern, user;
                    if (GetProcessTimes(hProc, &creation, &exitTime, &kern, &user)) {
                        info.kernelTime = fileTimeToUll(kern);
                        info.userTime   = fileTimeToUll(user);
                    }

                    // User name (optional - can be slow)
                    HANDLE hToken;
                    if (OpenProcessToken(hProc, TOKEN_QUERY, &hToken)) {
                        DWORD needed = 0;
                        GetTokenInformation(hToken, TokenUser, NULL, 0, &needed);
                        if (needed > 0) {
                            vector<BYTE> buf(needed);
                            if (GetTokenInformation(hToken, TokenUser,
                                    buf.data(), needed, &needed)) {
                                TOKEN_USER* tu = (TOKEN_USER*)buf.data();
                                char name[128], domain[128];
                                DWORD nameLen = 128, domLen = 128;
                                SID_NAME_USE sidType;
                                if (LookupAccountSidA(NULL, tu->User.Sid,
                                        name, &nameLen, domain, &domLen, &sidType)) {
                                    info.user = string(name);
                                }
                            }
                        }
                        CloseHandle(hToken);
                    }

                    CloseHandle(hProc);
                }

                if (info.user.empty()) info.user = "?";

                // Calculate CPU% using delta
                if (hasPrev_) {
                    ULONGLONG sysDelta = (curSysKernel - prevSysKernel_)
                                       + (curSysUser   - prevSysUser_);
                    auto it = prevProcTimes_.find(info.pid);
                    if (it != prevProcTimes_.end() && sysDelta > 0) {
                        ULONGLONG prevTotal = it->second.first + it->second.second;
                        ULONGLONG currTotal = info.kernelTime + info.userTime;
                        if (currTotal >= prevTotal) {
                            ULONGLONG procDelta = currTotal - prevTotal;
                            info.cpuUsage = (double)procDelta
                                          / (double)sysDelta * 100.0;
                        }
                    }
                }

                procs.push_back(info);
            } while (Process32Next(snap, &pe));
        }
        CloseHandle(snap);

        // Store current values for next delta
        prevSysKernel_ = curSysKernel;
        prevSysUser_   = curSysUser;
        prevProcTimes_.clear();
        for (auto& p : procs)
            prevProcTimes_[p.pid] = {p.kernelTime, p.userTime};
        hasPrev_ = true;

        return procs;
    }

    ProcessInfo getProcessDetails(DWORD pid) {
        ProcessInfo info;
        info.pid = pid;

        HANDLE hProc = OpenProcess(
            PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
        if (!hProc) {
            info.name = "<Access Denied>";
            return info;
        }

        // Name
        char nameBuf[MAX_PATH];
        if (GetModuleFileNameExA(hProc, NULL, nameBuf, MAX_PATH))
            info.name = nameBuf;
        else
            info.name = "<Unknown>";

        // Extract just the exe name from full path
        size_t slash = info.name.find_last_of("\\/");
        if (slash != string::npos)
            info.name = info.name.substr(slash + 1);

        // Memory
        PROCESS_MEMORY_COUNTERS pmc;
        if (GetProcessMemoryInfo(hProc, &pmc, sizeof(pmc))) {
            info.memoryKB     = pmc.WorkingSetSize  / 1024;
            info.virtualMemKB = pmc.PagefileUsage    / 1024;
        }

        // CPU times
        FILETIME creation, exitTime, kern, user;
        if (GetProcessTimes(hProc, &creation, &exitTime, &kern, &user)) {
            info.kernelTime = fileTimeToUll(kern);
            info.userTime   = fileTimeToUll(user);
        }

        // User
        HANDLE hToken;
        if (OpenProcessToken(hProc, TOKEN_QUERY, &hToken)) {
            DWORD needed = 0;
            GetTokenInformation(hToken, TokenUser, NULL, 0, &needed);
            if (needed > 0) {
                vector<BYTE> buf(needed);
                if (GetTokenInformation(hToken, TokenUser,
                        buf.data(), needed, &needed)) {
                    TOKEN_USER* tu = (TOKEN_USER*)buf.data();
                    char nm[128], dom[128];
                    DWORD nml = 128, dl = 128;
                    SID_NAME_USE st;
                    if (LookupAccountSidA(NULL, tu->User.Sid,
                            nm, &nml, dom, &dl, &st))
                        info.user = string(nm);
                }
            }
            CloseHandle(hToken);
        }
        if (info.user.empty()) info.user = "?";

        CloseHandle(hProc);
        return info;
    }

    int getActiveProcessCount() {
        int count = 0;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return 0;
        PROCESSENTRY32 pe; pe.dwSize = sizeof(pe);
        if (Process32First(snap, &pe)) {
            do { count++; } while (Process32Next(snap, &pe));
        }
        CloseHandle(snap);
        return count;
    }

    static bool terminateProcess(int pid) {
        HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
        if (!h) return false;
        bool ok = TerminateProcess(h, 1) != 0;
        CloseHandle(h);
        return ok;
    }

    static vector<ProcessInfo> searchProcesses(
            const vector<ProcessInfo>& procs, const string& query) {
        vector<ProcessInfo> result;
        string q = query;
        transform(q.begin(), q.end(), q.begin(), ::tolower);
        for (const auto& p : procs) {
            string n = p.name;
            transform(n.begin(), n.end(), n.begin(), ::tolower);
            if (n.find(q) != string::npos ||
                to_string(p.pid) == query)
                result.push_back(p);
        }
        return result;
    }

    static vector<ProcessInfo> sortByCPU(vector<ProcessInfo> procs) {
        sort(procs.begin(), procs.end(),
            [](const ProcessInfo& a, const ProcessInfo& b) {
                return a.cpuUsage > b.cpuUsage;
            });
        return procs;
    }

    static vector<ProcessInfo> sortByMemory(vector<ProcessInfo> procs) {
        sort(procs.begin(), procs.end(),
            [](const ProcessInfo& a, const ProcessInfo& b) {
                return a.memoryKB > b.memoryKB;
            });
        return procs;
    }

    static void displayProcessList(const vector<ProcessInfo>& procs,
                                    int maxDisplay = 20) {
        cout << "\n============ RUNNING PROCESSES ============\n";
        cout << left << setw(8)  << "PID"
             << setw(25) << "NAME"
             << setw(12) << "USER"
             << setw(8)  << "THR"
             << right << setw(10) << "CPU%"
             << setw(12) << "MEM(KB)"
             << "\n";
        cout << string(75, '-') << "\n";

        int count = 0;
        for (const auto& p : procs) {
            if (++count > maxDisplay) break;
            string nm = p.name.size() > 24 ? p.name.substr(0,24) : p.name;
            string us = p.user.size() > 11 ? p.user.substr(0,11) : p.user;
            cout << left << setw(8)  << p.pid
                 << setw(25) << nm
                 << setw(12) << us
                 << setw(8)  << p.threads
                 << right << fixed << setprecision(2) << setw(10) << p.cpuUsage
                 << setw(12) << p.memoryKB << "\n";
        }
        cout << "Showing " << min((int)procs.size(), maxDisplay)
             << " of " << procs.size() << " processes\n";
        cout << "===========================================\n";
    }

    static void displayProcessDetails(const ProcessInfo& p) {
        cout << "\n============ PROCESS DETAILS ============\n";
        cout << "PID              : " << p.pid << "\n";
        cout << "Name             : " << p.name << "\n";
        cout << "User             : " << p.user << "\n";
        cout << fixed << setprecision(2);
        cout << "CPU Usage        : " << p.cpuUsage << "%\n";
        cout << "Memory (RSS)     : " << formatBytes(p.memoryKB * 1024) << "\n";
        cout << "Virtual Memory   : " << formatBytes(p.virtualMemKB * 1024) << "\n";
        cout << "Threads          : " << p.threads << "\n";
        cout << "Priority         : " << p.priority << "\n";
        cout << "=========================================\n";
    }
};

// ================================================================
//                  PERFORMANCE LOGGER
// ================================================================

struct LogEntry {
    string timestamp;
    double cpuUsage     = 0;
    double memoryUsage  = 0;
    double diskUsage    = 0;
    int    activeProcesses = 0;
};

class PerformanceLogger {
    string logDir_;
    string currentFile_;
    ofstream logStream_;
    mutex   logMutex_;

public:
    explicit PerformanceLogger(const string& dir = "./logs/") : logDir_(dir) {
        ensureDir(logDir_);
        openFile();
    }

    ~PerformanceLogger() {
        if (logStream_.is_open()) logStream_.close();
    }

    void log(double cpu, double mem, double disk, int procs) {
        lock_guard<mutex> lk(logMutex_);
        string today = getCurrentDate();
        if (currentFile_.find(today) == string::npos) openFile();
        if (logStream_.is_open()) {
            logStream_ << getCurrentTimestamp() << ","
                       << fixed << setprecision(2)
                       << cpu << "," << mem << "," << disk
                       << "," << procs << "\n";
            logStream_.flush();
        }
    }

    vector<LogEntry> getLogs(const string& date = "") {
        string target = date.empty() ? getCurrentDate() : date;
        string file = logDir_ + "perf_" + target + ".log";
        vector<LogEntry> entries;
        ifstream f(file);
        if (!f.is_open()) return entries;
        string line;
        while (getline(f, line)) {
            if (line.empty()) continue;
            LogEntry e;
            istringstream iss(line);
            string tok;
            if (getline(iss, e.timestamp, ',') &&
                getline(iss, tok, ','))  e.cpuUsage = stod(tok);
            else continue;
            if (getline(iss, tok, ','))  e.memoryUsage = stod(tok);
            if (getline(iss, tok, ','))  e.diskUsage   = stod(tok);
            if (getline(iss, tok, ','))  e.activeProcesses = stoi(tok);
            entries.push_back(e);
        }
        f.close();
        return entries;
    }

    vector<LogEntry> getLogsInRange(const string& start,
                                     const string& end) {
        auto a = getLogs(start);
        auto b = getLogs(end);
        a.insert(a.end(), b.begin(), b.end());
        return a;
    }

    void setLogDirectory(const string& dir) {
        lock_guard<mutex> lk(logMutex_);
        logDir_ = dir;
        ensureDir(logDir_);
        openFile();
    }

    void flush() {
        lock_guard<mutex> lk(logMutex_);
        if (logStream_.is_open()) logStream_.flush();
    }

private:
    void openFile() {
        if (logStream_.is_open()) logStream_.close();
        currentFile_ = logDir_ + "perf_" + getCurrentDate() + ".log";
        logStream_.open(currentFile_, ios::app);
    }
};

// ================================================================
//                   REPORT GENERATOR
// ================================================================

enum class ReportFormat { CSV, TXT };

class ReportGenerator {
    string exportDir_;

public:
    explicit ReportGenerator(const string& dir = "./reports/")
        : exportDir_(dir) { ensureDir(exportDir_); }

    bool generateDailyReport(PerformanceLogger& logger,
                              ReportFormat fmt = ReportFormat::TXT) {
        auto entries = logger.getLogs();
        if (entries.empty()) {
            cout << "[Report] No log data for today.\n"; return false;
        }
        ostringstream oss;
        if (fmt == ReportFormat::CSV) {
            oss << "Timestamp,CPU%,Memory%,Disk%,Processes\n";
            for (const auto& e : entries)
                oss << e.timestamp << "," << fixed << setprecision(2)
                    << e.cpuUsage << "," << e.memoryUsage << ","
                    << e.diskUsage << "," << e.activeProcesses << "\n";
        } else {
            oss << "=== DAILY PERFORMANCE REPORT ===\n";
            oss << "Date: " << entries.front().timestamp.substr(0,10) << "\n";
            oss << "Total Entries: " << entries.size() << "\n\n";
            for (const auto& e : entries)
                oss << e.timestamp << " | CPU:" << fixed << setprecision(1)
                    << e.cpuUsage << "% | Mem:" << e.memoryUsage
                    << "% | Dsk:" << e.diskUsage
                    << "% | Procs:" << e.activeProcesses << "\n";
        }
        string fn = exportDir_ + "daily_report_"
                  + getCurrentTimestamp() + ext(fmt);
        return writeReport(fn, oss.str());
    }

    bool generateSystemHealthReport(CPUMonitor& cpuMon,
            MemoryMonitor& memMon, DiskMonitor& diskMon,
            PerformanceLogger& logger, ReportFormat fmt = ReportFormat::TXT) {
        auto cpuD  = cpuMon.getCurrentData();
        auto memD  = memMon.getMemoryData();
        auto diskD = diskMon.getDiskData();
        auto logs  = logger.getLogs();

        ostringstream oss;
        oss << "=== SYSTEM HEALTH REPORT ===\n";
        oss << "Generated: " << getCurrentTimestamp() << "\n\n";
        oss << "--- Current Status ---\n";
        oss << fixed << setprecision(2);
        oss << "CPU Usage    : " << cpuD.usagePercent << "%\n";
        oss << "Memory Usage : " << memD.usagePercent << "%\n";
        oss << "Disk Usage   : " << diskD.usagePercent << "%\n\n";

        if (!logs.empty()) {
            double aC=0,aM=0,aD=0,mC=0,mM=0,mD=0;
            for (const auto& e : logs) {
                aC+=e.cpuUsage; aM+=e.memoryUsage; aD+=e.diskUsage;
                mC=max(mC,e.cpuUsage); mM=max(mM,e.memoryUsage);
                mD=max(mD,e.diskUsage);
            }
            int n = (int)logs.size();
            oss << "--- Today's Summary ---\n";
            oss << "Avg CPU: " << aC/n << "%  Max: " << mC << "%\n";
            oss << "Avg Mem: " << aM/n << "%  Max: " << mM << "%\n";
            oss << "Avg Dsk: " << aD/n << "%  Max: " << mD << "%\n";
        }

        string fn = exportDir_ + "health_report_"
                  + getCurrentTimestamp() + ext(fmt);
        return writeReport(fn, oss.str());
    }

    bool generateCPUUsageSummary(PerformanceLogger& logger,
                                  ReportFormat fmt = ReportFormat::TXT) {
        auto entries = logger.getLogs();
        if (entries.empty()) {
            cout << "[Report] No data.\n"; return false;
        }
        ostringstream oss;
        double mn=1e9, mx=0, sum=0;
        if (fmt == ReportFormat::CSV) {
            oss << "Timestamp,CPU%\n";
            for (const auto& e : entries) {
                oss << e.timestamp << "," << fixed << setprecision(2)
                    << e.cpuUsage << "\n";
                mn=min(mn,e.cpuUsage); mx=max(mx,e.cpuUsage); sum+=e.cpuUsage;
            }
        } else {
            for (const auto& e : entries)
                mn=min(mn,e.cpuUsage), mx=max(mx,e.cpuUsage), sum+=e.cpuUsage;
            oss << "=== CPU USAGE SUMMARY ===\n";
            oss << "Entries: " << entries.size() << "\n";
            oss << fixed << setprecision(2);
            oss << "Min: " << mn << "%  Max: " << mx
                << "%  Avg: " << sum/entries.size() << "%\n";
        }
        string fn = exportDir_ + "cpu_summary_"
                  + getCurrentTimestamp() + ext(fmt);
        return writeReport(fn, oss.str());
    }

    bool generateMemoryUsageSummary(PerformanceLogger& logger,
                                     ReportFormat fmt = ReportFormat::TXT) {
        auto entries = logger.getLogs();
        if (entries.empty()) {
            cout << "[Report] No data.\n"; return false;
        }
        ostringstream oss;
        double mn=1e9, mx=0, sum=0;
        if (fmt == ReportFormat::CSV) {
            oss << "Timestamp,Memory%\n";
            for (const auto& e : entries) {
                oss << e.timestamp << "," << fixed << setprecision(2)
                    << e.memoryUsage << "\n";
                mn=min(mn,e.memoryUsage); mx=max(mx,e.memoryUsage);
                sum+=e.memoryUsage;
            }
        } else {
            for (const auto& e : entries)
                mn=min(mn,e.memoryUsage), mx=max(mx,e.memoryUsage),
                sum+=e.memoryUsage;
            oss << "=== MEMORY USAGE SUMMARY ===\n";
            oss << "Entries: " << entries.size() << "\n";
            oss << fixed << setprecision(2);
            oss << "Min: " << mn << "%  Max: " << mx
                << "%  Avg: " << sum/entries.size() << "%\n";
        }
        string fn = exportDir_ + "memory_summary_"
                  + getCurrentTimestamp() + ext(fmt);
        return writeReport(fn, oss.str());
    }

    bool generateResourceConsumptionReport(PerformanceLogger& logger,
            ReportFormat fmt = ReportFormat::TXT) {
        auto entries = logger.getLogs();
        if (entries.empty()) {
            cout << "[Report] No data.\n"; return false;
        }
        ostringstream oss;
        if (fmt == ReportFormat::CSV) {
            oss << "Timestamp,CPU%,Memory%,Disk%,Processes\n";
            for (const auto& e : entries)
                oss << e.timestamp << "," << fixed << setprecision(2)
                    << e.cpuUsage << "," << e.memoryUsage << ","
                    << e.diskUsage << "," << e.activeProcesses << "\n";
        } else {
            oss << "=== RESOURCE CONSUMPTION REPORT ===\n";
            for (const auto& e : entries)
                oss << e.timestamp << "  CPU:" << fixed << setprecision(1)
                    << e.cpuUsage << "%  Mem:" << e.memoryUsage
                    << "%  Dsk:" << e.diskUsage
                    << "%  Procs:" << e.activeProcesses << "\n";
        }
        string fn = exportDir_ + "resource_report_"
                  + getCurrentTimestamp() + ext(fmt);
        return writeReport(fn, oss.str());
    }

    void setExportDirectory(const string& dir) {
        exportDir_ = dir; ensureDir(exportDir_);
    }

private:
    static string ext(ReportFormat f) {
        return (f == ReportFormat::CSV) ? ".csv" : ".txt";
    }

    bool writeReport(const string& fn, const string& content) {
        ensureDir(exportDir_);
        ofstream f(fn);
        if (!f.is_open()) {
            cerr << "[Report] Cannot write to " << fn << "\n";
            return false;
        }
        f << content;
        f.close();
        cout << "[Report] Generated: " << fn << "\n";
        return true;
    }
};

// ================================================================
//                     ALERT SYSTEM
// ================================================================

struct Alert {
    string timestamp;
    string type;
    double value     = 0;
    double threshold = 0;
    string message;
};

class AlertSystem {
    double cpuThresh_, memThresh_, diskThresh_;
    string alertFile_;
    vector<Alert> history_;
    mutable mutex  alertMutex_;

public:
    AlertSystem(double cpuT=80, double memT=85, double diskT=90,
                const string& file = "./logs/alerts.log")
        : cpuThresh_(cpuT), memThresh_(memT), diskThresh_(diskT),
          alertFile_(file) { ensureDir("./logs/"); }

    void checkThresholds(double cpu, double mem, double disk) {
        lock_guard<mutex> lk(alertMutex_);

        if (cpu > cpuThresh_) {
            Alert a{getCurrentTimestamp(), "CPU", cpu, cpuThresh_,
                    "CPU usage exceeded threshold!"};
            history_.push_back(a);
            logAlert(a);
            cout << "\n*** ALERT: CPU " << fixed << setprecision(1)
                 << cpu << "% > " << cpuThresh_ << "% ***\n";
        }
        if (mem > memThresh_) {
            Alert a{getCurrentTimestamp(), "MEMORY", mem, memThresh_,
                    "Memory usage exceeded threshold!"};
            history_.push_back(a);
            logAlert(a);
            cout << "\n*** ALERT: Memory " << fixed << setprecision(1)
                 << mem << "% > " << memThresh_ << "% ***\n";
        }
        if (disk > diskThresh_) {
            Alert a{getCurrentTimestamp(), "DISK", disk, diskThresh_,
                    "Disk usage exceeded threshold!"};
            history_.push_back(a);
            logAlert(a);
            cout << "\n*** ALERT: Disk " << fixed << setprecision(1)
                 << disk << "% > " << diskThresh_ << "% ***\n";
        }
    }

    vector<Alert> getAlertHistory() const {
        lock_guard<mutex> lk(alertMutex_);
        return history_;
    }

    static void displayAlerts(const vector<Alert>& alerts) {
        if (alerts.empty()) { cout << "\nNo alerts.\n"; return; }
        cout << "\n============ ALERT HISTORY ============\n";
        for (const auto& a : alerts)
            cout << a.timestamp << " [" << a.type << "] "
                 << fixed << setprecision(1) << a.value << "% / "
                 << a.threshold << "% -- " << a.message << "\n";
        cout << "=======================================\n";
    }

    void setCpuThreshold(double t)    { cpuThresh_  = t; }
    void setMemThreshold(double t)    { memThresh_  = t; }
    void setDiskThreshold(double t)   { diskThresh_ = t; }
    double getCpuThreshold()  const { return cpuThresh_;  }
    double getMemThreshold()  const { return memThresh_;  }
    double getDiskThreshold() const { return diskThresh_; }
    void setAlertFile(const string& f) { alertFile_ = f; }

private:
    void logAlert(const Alert& a) {
        ofstream f(alertFile_, ios::app);
        if (f.is_open()) {
            f << a.timestamp << " [" << a.type << "] "
              << a.value << "% (threshold: " << a.threshold
              << "%) -- " << a.message << "\n";
            f.close();
        }
    }
};

// ================================================================
//                    SEARCH & STATISTICS
// ================================================================

struct PerformanceStats {
    double avgCPU=0, maxCPU=0, minCPU=0;
    double avgMem=0, maxMem=0, minMem=0;
    double avgDsk=0, maxDsk=0, minDsk=0;
    int    totalDataPoints = 0;
};

struct ResourceTrend {
    string resource;
    string trend;
    double startVal=0, endVal=0, changePct=0;
};

class SearchStats {
public:
    static vector<LogEntry> filterByDate(PerformanceLogger& logger,
                                          const string& date) {
        return logger.getLogs(date);
    }

    static vector<LogEntry> filterByDateRange(PerformanceLogger& logger,
            const string& start, const string& end) {
        return logger.getLogsInRange(start, end);
    }

    static PerformanceStats calculateStats(
            const vector<LogEntry>& entries) {
        PerformanceStats s{};
        if (entries.empty()) return s;
        s.totalDataPoints = (int)entries.size();
        s.minCPU = s.minMem = s.minDsk = 1e9;
        for (const auto& e : entries) {
            s.avgCPU += e.cpuUsage;
            s.minCPU = min(s.minCPU, e.cpuUsage);
            s.maxCPU = max(s.maxCPU, e.cpuUsage);
            s.avgMem += e.memoryUsage;
            s.minMem = min(s.minMem, e.memoryUsage);
            s.maxMem = max(s.maxMem, e.memoryUsage);
            s.avgDsk += e.diskUsage;
            s.minDsk = min(s.minDsk, e.diskUsage);
            s.maxDsk = max(s.maxDsk, e.diskUsage);
        }
        s.avgCPU /= entries.size();
        s.avgMem /= entries.size();
        s.avgDsk /= entries.size();
        return s;
    }

    static void displayStats(const PerformanceStats& s) {
        cout << "\n============ PERFORMANCE STATISTICS ============\n";
        cout << "Data Points : " << s.totalDataPoints << "\n";
        cout << fixed << setprecision(2);
        cout << "CPU    -- Avg: " << s.avgCPU << "%  Min: " << s.minCPU
             << "%  Max: " << s.maxCPU << "%\n";
        cout << "Memory -- Avg: " << s.avgMem << "%  Min: " << s.minMem
             << "%  Max: " << s.maxMem << "%\n";
        cout << "Disk   -- Avg: " << s.avgDsk << "%  Min: " << s.minDsk
             << "%  Max: " << s.maxDsk << "%\n";
        cout << "================================================\n";
    }

    static vector<ResourceTrend> analyzeTrends(
            const vector<LogEntry>& entries) {
        vector<ResourceTrend> trends;
        if (entries.size() < 2) return trends;

        size_t mid = entries.size() / 2;
        auto avg = [&](size_t from, size_t to,
                       double LogEntry::* field) -> double {
            double s = 0;
            for (size_t i = from; i < to; ++i) s += entries[i].*field;
            return s / (to - from);
        };

        struct D { string n; double LogEntry::* f; };
        D defs[] = {
            {"CPU",    &LogEntry::cpuUsage},
            {"Memory", &LogEntry::memoryUsage},
            {"Disk",   &LogEntry::diskUsage}
        };
        for (auto& d : defs) {
            ResourceTrend t;
            t.resource  = d.n;
            t.startVal  = avg(0, mid, d.f);
            t.endVal    = avg(mid, entries.size(), d.f);
            t.changePct = (t.startVal > 0)
                ? (t.endVal - t.startVal) / t.startVal * 100.0 : 0.0;
            t.trend = (t.changePct > 5.0)  ? "Increasing"
                    : (t.changePct < -5.0) ? "Decreasing" : "Stable";
            trends.push_back(t);
        }
        return trends;
    }

    static void displayTrends(const vector<ResourceTrend>& trends) {
        if (trends.empty()) {
            cout << "\nNot enough data for trend analysis.\n"; return;
        }
        cout << "\n============ RESOURCE TRENDS ============\n";
        for (const auto& t : trends)
            cout << t.resource << ": " << t.trend
                 << " (" << fixed << setprecision(2) << t.startVal
                 << "% -> " << t.endVal << "%, "
                 << showpos << t.changePct << noshowpos << "%)\n";
        cout << "=========================================\n";
    }
};

// ================================================================
//                    RESOURCE MONITOR (MAIN APP)
// ================================================================

class ResourceMonitor {
    ConfigManager      configMgr_;
    SystemInfo         sysInfo_;
    CPUMonitor         cpuMon_;
    MemoryMonitor      memMon_;
    DiskMonitor        diskMon_;
    ProcessManager     procMgr_;
    PerformanceLogger  logger_;
    ReportGenerator    reporter_;
    AlertSystem        alerts_;
    SearchStats        stats_;

    atomic<bool> monitoring_{false};
    thread       monitorThread_;
    mutex        dataMutex_;

public:
    ResourceMonitor()
        : logger_(configMgr_.getConfig().logFileLocation),
          reporter_(configMgr_.getConfig().reportExportDirectory),
          alerts_(configMgr_.getConfig().cpuThreshold,
                  configMgr_.getConfig().memoryThreshold,
                  configMgr_.getConfig().diskThreshold) {
        configMgr_.loadConfig();
        // Re-apply config
        logger_.setLogDirectory(configMgr_.getConfig().logFileLocation);
        reporter_.setExportDirectory(configMgr_.getConfig().reportExportDirectory);
        alerts_.setCpuThreshold(configMgr_.getConfig().cpuThreshold);
        alerts_.setMemThreshold(configMgr_.getConfig().memoryThreshold);
        alerts_.setDiskThreshold(configMgr_.getConfig().diskThreshold);
    }

    ~ResourceMonitor() {
        stopMonitoring();
    }

    void run() {
        cout << "========================================\n";
        cout << " System Resource Monitor & Analyzer\n";
        cout << " Starting up...\n";
        cout << "========================================\n";

        // Initial CPU baseline
        cpuMon_.update();
        Sleep(600);
        cpuMon_.update();

        // Initial process baseline for CPU%
        procMgr_.getProcessList();
        Sleep(600);

        while (true) {
            displayMenu();
            int choice;
            cin >> choice;
            if (cin.fail()) {
                cin.clear();
                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                cout << "Invalid input. Try again.\n";
                continue;
            }

            switch (choice) {
                case 1:  handleSystemInfo();     break;
                case 2:  handleCPUMonitor();     break;
                case 3:  handleMemoryMonitor();  break;
                case 4:  handleDiskMonitor();    break;
                case 5:  handleProcessManager(); break;
                case 6:  handleMonitoring();     break;
                case 7:  handleLogging();        break;
                case 8:  handleReports();        break;
                case 9:  handleAlertSystem();    break;
                case 10: handleConfiguration();  break;
                case 0:
                    stopMonitoring();
                    cout << "\nGoodbye!\n";
                    return;
                default:
                    cout << "Invalid choice. Try again.\n";
            }
        }
    }

private:
    void displayMenu() {
        cout << "\n+==========================================+\n";
        cout << "|   SYSTEM RESOURCE MONITOR & ANALYZER     |\n";
        cout << "+==========================================+\n";
        cout << "|  1.  System Information                  |\n";
        cout << "|  2.  CPU Monitoring                      |\n";
        cout << "|  3.  Memory Monitoring                   |\n";
        cout << "|  4.  Disk Monitoring                     |\n";
        cout << "|  5.  Process Manager                     |\n";
        cout << "|  6.  Start/Stop Background Monitoring    |\n";
        cout << "|  7.  Performance Logging & Search        |\n";
        cout << "|  8.  Report Generation                   |\n";
        cout << "|  9.  Alert System                        |\n";
        cout << "|  10. Configuration                       |\n";
        cout << "|  0.  Exit                                |\n";
        cout << "+==========================================+\n";
        if (monitoring_)
            cout << "  >> Monitoring ACTIVE\n";
        cout << "Choice: ";
    }

    void handleSystemInfo() {
        auto info = sysInfo_.gatherSystemInfo();
        SystemInfo::displaySystemInfo(info);
    }

    void handleCPUMonitor() {
        cout << "\nSampling CPU usage (1 second)...\n";
        auto data = cpuMon_.getCPUData();
        CPUMonitor::displayCPUData(data);
    }

    void handleMemoryMonitor() {
        auto data = memMon_.getMemoryData();
        MemoryMonitor::displayMemoryData(data);
    }

    void handleDiskMonitor() {
        auto data = diskMon_.getDiskData();
        DiskMonitor::displayDiskData(data);
    }

    void handleProcessManager() {
        int sub;
        while (true) {
            cout << "\n--- Process Manager ---\n";
            cout << "1. View Running Processes\n";
            cout << "2. Search Processes\n";
            cout << "3. Sort by CPU Usage\n";
            cout << "4. Sort by Memory Usage\n";
            cout << "5. View Process Details\n";
            cout << "6. Terminate Process\n";
            cout << "0. Back\nChoice: ";
            cin >> sub;
            if (cin.fail()) {
                cin.clear();
                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                continue;
            }
            if (sub == 0) break;

            // For accurate CPU%, take two snapshots
            cout << "Sampling processes...\n";
            procMgr_.getProcessList();  // first snapshot
            Sleep(800);
            auto procs = procMgr_.getProcessList();  // second with deltas

            switch (sub) {
                case 1:
                    ProcessManager::displayProcessList(procs);
                    break;
                case 2: {
                    cout << "Search query: ";
                    string q; cin >> q;
                    auto r = ProcessManager::searchProcesses(procs, q);
                    cout << "Found " << r.size() << " processes.\n";
                    ProcessManager::displayProcessList(r, 50);
                    break;
                }
                case 3:
                    ProcessManager::displayProcessList(
                        ProcessManager::sortByCPU(std::move(procs)));
                    break;
                case 4:
                    ProcessManager::displayProcessList(
                        ProcessManager::sortByMemory(std::move(procs)));
                    break;
                case 5: {
                    cout << "Enter PID: ";
                    DWORD pid; cin >> pid;
                    auto p = procMgr_.getProcessDetails(pid);
                    ProcessManager::displayProcessDetails(p);
                    break;
                }
                case 6: {
                    cout << "Enter PID to terminate: ";
                    int pid; cin >> pid;
                    if (ProcessManager::terminateProcess(pid))
                        cout << "Process " << pid << " terminated.\n";
                    else
                        cout << "Failed. Need admin rights?\n";
                    break;
                }
                default: cout << "Invalid.\n";
            }
        }
    }

    void handleMonitoring() {
        int sub;
        cout << "\n--- Background Monitoring ---\n";
        cout << "1. Start Monitoring\n";
        cout << "2. Stop Monitoring\n";
        cout << "0. Back\nChoice: ";
        cin >> sub;
        if (sub == 1) startMonitoring();
        else if (sub == 2) stopMonitoring();
    }

    void startMonitoring() {
        if (monitoring_) {
            cout << "Already running.\n"; return;
        }
        monitoring_ = true;
        int interval = configMgr_.getConfig().monitoringInterval;
        monitorThread_ = thread([this, interval]() {
            while (monitoring_) {
                cpuMon_.update();
                double cpu  = cpuMon_.getLastUsage();
                double mem  = memMon_.getCurrentUsagePercent();
                double disk = diskMon_.getCurrentUsagePercent();
                int procs   = procMgr_.getActiveProcessCount();

                logger_.log(cpu, mem, disk, procs);
                alerts_.checkThresholds(cpu, mem, disk);

                for (int i = 0; i < interval * 10 && monitoring_; ++i)
                    Sleep(100);
            }
        });
        cout << "[Monitor] Started (interval: "
             << interval << "s, logging to "
             << configMgr_.getConfig().logFileLocation << ")\n";
    }

    void stopMonitoring() {
        if (!monitoring_) return;
        monitoring_ = false;
        if (monitorThread_.joinable()) monitorThread_.join();
        logger_.flush();
        cout << "[Monitor] Stopped.\n";
    }

    void handleLogging() {
        int sub;
        while (true) {
            cout << "\n--- Performance Logging & Search ---\n";
            cout << "1. View Recent Logs\n";
            cout << "2. Filter Logs by Date\n";
            cout << "3. View Performance Statistics\n";
            cout << "4. Analyze Resource Trends\n";
            cout << "0. Back\nChoice: ";
            cin >> sub;
            if (cin.fail()) {
                cin.clear();
                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                continue;
            }
            if (sub == 0) break;

            switch (sub) {
                case 1: {
                    auto logs = logger_.getLogs();
                    if (logs.empty()) {
                        cout << "No logs yet. Start monitoring first!\n";
                        break;
                    }
                    int show = min((int)logs.size(), 20);
                    cout << "Last " << show << " entries:\n";
                    for (int i = (int)logs.size()-show;
                         i < (int)logs.size(); ++i)
                        cout << logs[i].timestamp << "  CPU:"
                             << fixed << setprecision(1)
                             << logs[i].cpuUsage << "%  Mem:"
                             << logs[i].memoryUsage << "%  Dsk:"
                             << logs[i].diskUsage << "%  Procs:"
                             << logs[i].activeProcesses << "\n";
                    break;
                }
                case 2: {
                    cout << "Date (YYYY-MM-DD): ";
                    string d; cin >> d;
                    auto logs = SearchStats::filterByDate(logger_, d);
                    cout << "Found " << logs.size() << " entries.\n";
                    for (const auto& e : logs)
                        cout << e.timestamp << "  CPU:"
                             << fixed << setprecision(1)
                             << e.cpuUsage << "%  Mem:"
                             << e.memoryUsage << "%\n";
                    break;
                }
                case 3: {
                    auto logs = logger_.getLogs();
                    if (logs.empty()) {
                        cout << "No data.\n"; break;
                    }
                    auto s = SearchStats::calculateStats(logs);
                    SearchStats::displayStats(s);
                    break;
                }
                case 4: {
                    auto logs = logger_.getLogs();
                    if (logs.size() < 2) {
                        cout << "Need more data points.\n"; break;
                    }
                    auto trends = SearchStats::analyzeTrends(logs);
                    SearchStats::displayTrends(trends);
                    break;
                }
                default: cout << "Invalid.\n";
            }
        }
    }

    void handleReports() {
        int sub;
        while (true) {
            cout << "\n--- Report Generation ---\n";
            cout << "1. Daily Performance Report (TXT)\n";
            cout << "2. Daily Performance Report (CSV)\n";
            cout << "3. System Health Report\n";
            cout << "4. CPU Usage Summary\n";
            cout << "5. Memory Usage Summary\n";
            cout << "6. Resource Consumption Report\n";
            cout << "0. Back\nChoice: ";
            cin >> sub;
            if (cin.fail()) {
                cin.clear();
                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                continue;
            }
            if (sub == 0) break;

            switch (sub) {
                case 1: reporter_.generateDailyReport(logger_,
                            ReportFormat::TXT); break;
                case 2: reporter_.generateDailyReport(logger_,
                            ReportFormat::CSV); break;
                case 3: reporter_.generateSystemHealthReport(
                            cpuMon_, memMon_, diskMon_, logger_); break;
                case 4: {
                    int f; cout << "Format (1=TXT 2=CSV): "; cin >> f;
                    reporter_.generateCPUUsageSummary(logger_,
                        f==2 ? ReportFormat::CSV : ReportFormat::TXT);
                    break;
                }
                case 5: {
                    int f; cout << "Format (1=TXT 2=CSV): "; cin >> f;
                    reporter_.generateMemoryUsageSummary(logger_,
                        f==2 ? ReportFormat::CSV : ReportFormat::TXT);
                    break;
                }
                case 6: reporter_.generateResourceConsumptionReport(
                            logger_, ReportFormat::TXT); break;
                default: cout << "Invalid.\n";
            }
        }
    }

    void handleAlertSystem() {
        int sub;
        while (true) {
            cout << "\n--- Alert System ---\n";
            cout << "1. View Alert History\n";
            cout << "2. Set CPU Threshold     (current: "
                 << alerts_.getCpuThreshold()  << "%)\n";
            cout << "3. Set Memory Threshold  (current: "
                 << alerts_.getMemThreshold()  << "%)\n";
            cout << "4. Set Disk Threshold    (current: "
                 << alerts_.getDiskThreshold() << "%)\n";
            cout << "0. Back\nChoice: ";
            cin >> sub;
            if (cin.fail()) {
                cin.clear();
                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                continue;
            }
            if (sub == 0) break;

            switch (sub) {
                case 1: {
                    auto a = alerts_.getAlertHistory();
                    AlertSystem::displayAlerts(a);
                    break;
                }
                case 2: {
                    double t; cout << "New CPU threshold: "; cin >> t;
                    alerts_.setCpuThreshold(t);
                    cout << "Updated.\n";
                    break;
                }
                case 3: {
                    double t; cout << "New Memory threshold: "; cin >> t;
                    alerts_.setMemThreshold(t);
                    cout << "Updated.\n";
                    break;
                }
                case 4: {
                    double t; cout << "New Disk threshold: "; cin >> t;
                    alerts_.setDiskThreshold(t);
                    cout << "Updated.\n";
                    break;
                }
                default: cout << "Invalid.\n";
            }
        }
    }

    void handleConfiguration() {
        int sub;
        while (true) {
            auto cfg = configMgr_.getConfig();
            cout << "\n--- Configuration ---\n";
            cout << "1. Monitoring Interval    : " << cfg.monitoringInterval    << " sec\n";
            cout << "2. CPU Threshold          : " << cfg.cpuThreshold          << "%\n";
            cout << "3. Memory Threshold       : " << cfg.memoryThreshold       << "%\n";
            cout << "4. Disk Threshold         : " << cfg.diskThreshold         << "%\n";
            cout << "5. Log File Location      : " << cfg.logFileLocation       << "\n";
            cout << "6. Report Export Directory: " << cfg.reportExportDirectory << "\n";
            cout << "7. Save Configuration\n";
            cout << "8. Reload Configuration\n";
            cout << "0. Back\nChoice: ";
            cin >> sub;
            if (cin.fail()) {
                cin.clear();
                cin.ignore(numeric_limits<streamsize>::max(), '\n');
                continue;
            }
            if (sub == 0) break;

            switch (sub) {
                case 1: {
                    int v; cout << "New interval (sec): "; cin >> v;
                    configMgr_.updateMonitoringInterval(v);
                    cout << "Updated.\n"; break;
                }
                case 2: {
                    double v; cout << "New CPU threshold: "; cin >> v;
                    configMgr_.updateCpuThreshold(v);
                    alerts_.setCpuThreshold(v);
                    cout << "Updated.\n"; break;
                }
                case 3: {
                    double v; cout << "New Memory threshold: "; cin >> v;
                    configMgr_.updateMemoryThreshold(v);
                    alerts_.setMemThreshold(v);
                    cout << "Updated.\n"; break;
                }
                case 4: {
                    double v; cout << "New Disk threshold: "; cin >> v;
                    configMgr_.updateDiskThreshold(v);
                    alerts_.setDiskThreshold(v);
                    cout << "Updated.\n"; break;
                }
                case 5: {
                    string v; cout << "New log dir: "; cin >> v;
                    configMgr_.updateLogFileLocation(v);
                    logger_.setLogDirectory(v);
                    cout << "Updated.\n"; break;
                }
                case 6: {
                    string v; cout << "New report dir: "; cin >> v;
                    configMgr_.updateReportExportDir(v);
                    reporter_.setExportDirectory(v);
                    cout << "Updated.\n"; break;
                }
                case 7:
                    configMgr_.saveConfig();
                    break;
                case 8: {
                    configMgr_.loadConfig();
                    auto c = configMgr_.getConfig();
                    alerts_.setCpuThreshold(c.cpuThreshold);
                    alerts_.setMemThreshold(c.memoryThreshold);
                    alerts_.setDiskThreshold(c.diskThreshold);
                    logger_.setLogDirectory(c.logFileLocation);
                    reporter_.setExportDirectory(c.reportExportDirectory);
                    break;
                }
                default: cout << "Invalid.\n";
            }
        }
    }
};

// ================================================================
//                         MAIN
// ================================================================

int main() {
    ResourceMonitor monitor;
    monitor.run();
    return 0;
}