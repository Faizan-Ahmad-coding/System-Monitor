## Objective

A console-based System Resource Monitor \& Performance Analyzer built in C++11 for Windows that tracks CPU, memory, disk, and process activity in real time, logs performance data in the background, and raises alerts when configurable thresholds are exceeded.

\---

## Features

### 1\. System Information

* Retrieves OS name, version, and build number
* Detects CPU model and core count
* Reports total/available RAM and disk capacity
* Displays host name and system uptime

### 2\. CPU Monitoring

* Real-time CPU usage percentage (system-wide)
* Active core count
* Rolling usage history (last 60 samples)

### 3\. Memory Monitoring

* Total, used, and available physical memory
* Memory usage percentage
* Page file (swap) total/used/free

### 4\. Disk Monitoring

* Total, used, and free disk space (drive-configurable)
* Disk usage percentage

### 5\. Process Manager

* View all running processes (PID, name, user, threads, CPU%, memory)
* Search processes by name or PID
* Sort processes by CPU usage or memory usage
* View detailed info for a single process
* Terminate a process by PID

### 6\. Background Monitoring

* Runs on a separate thread at a configurable interval
* Continuously logs CPU, memory, disk, and process count
* Automatically checks thresholds and raises alerts

### 7\. Performance Logging \& Statistics

* Logs are stored per-day in CSV-style log files
* View recent log entries
* Filter logs by specific date
* Calculate min/avg/max statistics for CPU, memory, disk
* Analyze resource usage trends (increasing/decreasing/stable)

### 8\. Alert System

* Configurable thresholds for CPU, memory, and disk usage
* Alerts logged to file with timestamp, value, and threshold
* View full alert history from within the app

### 9\. Configuration

* Load/save settings from `config.json`
* Configurable: monitoring interval, CPU/memory/disk thresholds, log directory, report export directory

\---

## Project Structure

```
SystemResourceMonitor/
├── task3.cpp            # Main source code (all classes in one file)
├── config.json          # Optional configuration file
├── logs/                # Auto-generated performance logs \\\& alerts
├── reports/             # Exported reports
└── README.md            # This file
```

\---

## How to Compile \& Run

### Requirements

* Windows OS
* A C++11 compatible compiler (Dev C++ / TDM-GCC-64 recommended)
* Links against `psapi` (Process Status API)

### Compile (Dev C++)

```
Project Options → Parameters → Linker:
-lpsapi
```

### Compile (Command Line)

```bash
g++ task3.cpp -o task3.exe -std=c++11 -lpsapi
```

### Run

```bash
task3.exe
```

\---

## How to Test Each Feature

### View System Information

```
Main Menu → 1 (System Information)
Shows: OS, CPU model, cores, RAM, disk capacity, host name, uptime
```

### CPU Monitoring

```
Main Menu → 2 (CPU Monitoring)
Output: current CPU usage %, active cores, recent usage history
```

### Memory Monitoring

```
Main Menu → 3 (Memory Monitoring)
Output: total/used/available RAM, usage %, page file stats
```

### Disk Monitoring

```
Main Menu → 4 (Disk Monitoring)
Output: total/used/free space on C:, usage %
```

### Process Manager

```
Main Menu → 5 (Process Manager)
1. View Running Processes
2. Search Processes
3. Sort by CPU Usage
4. Sort by Memory Usage
5. View Process Details (enter PID)
6. Terminate Process (enter PID)
```

### Start Background Monitoring

```
Main Menu → 6 (Start/Stop Background Monitoring) → 1 (Start)
Output: monitoring runs on interval set in config.json, logs to ./logs/
```

### View Performance Logs \& Statistics

```
Main Menu → 7 (Performance Logging \\\& Search)
1. View Recent Logs
2. Filter Logs by Date
3. View Performance Statistics
4. Analyze Resource Trends
```

### View Alert History \& Set Thresholds

```
Main Menu → 9 (Alert System)
1. View Alert History
2. Set CPU Threshold
3. Set Memory Threshold
4. Set Disk Threshold
```

### Update Configuration

```
Main Menu → 10 (Configuration)
Update interval, thresholds, log/report directories
7. Save Configuration
8. Reload Configuration
```

\---

## Sample `config.json`

```json
{
    "monitoringInterval": 2,
    "cpuThreshold": 80.0,
    "memoryThreshold": 85.0,
    "diskThreshold": 90.0,
    "logFileLocation": "./logs/",
    "reportExportDirectory": "./reports/"
}
```

\---

## OOP Design

|Class|Responsibility|
|-|-|
|`SystemConfig`|Data struct holding all configurable settings|
|`ConfigManager`|Loads and saves settings from/to `config.json`|
|`SystemInformation`|Data struct for static system info|
|`SystemInfo`|Gathers OS, CPU, RAM, disk, host, and uptime info|
|`CPUData`|Data struct for CPU usage snapshot|
|`CPUMonitor`|Computes real-time CPU usage from system times|
|`MemoryData`|Data struct for memory usage snapshot|
|`MemoryMonitor`|Computes physical memory and page file usage|
|`DiskData`|Data struct for disk usage snapshot|
|`DiskMonitor`|Computes disk space usage for a given drive|
|`ProcessInfo`|Data struct for a single process's stats|
|`ProcessManager`|Enumerates, searches, sorts, and terminates processes|
|`LogEntry`|Data struct for one performance log record|
|`PerformanceLogger`|Writes and reads daily performance logs|
|`Alert`|Data struct for a generated threshold alert|
|`AlertSystem`|Checks thresholds and logs/records alerts|
|`PerformanceStats`|Data struct for aggregated min/avg/max statistics|
|`ResourceTrend`|Data struct for resource usage trend analysis|
|`SearchStats`|Filters logs by date/range and computes stats/trends|
|`ResourceMonitor`|Main CLI menu loop — orchestrates all components|

**Principles used:** Encapsulation, single-responsibility classes, STL (`vector`, `map`), multi-threading (`std::thread`, `std::mutex`, `std::atomic`)

\---

## Author

**Name: Faizan Ahmad**

