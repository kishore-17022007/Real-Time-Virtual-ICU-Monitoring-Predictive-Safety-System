# Real-Time Virtual ICU Monitoring & Predictive Safety System

This project simulates a real-time ICU environment with:
- C++ multi-threaded backend for patient vitals simulation
- Live web dashboard (HTML/CSS/JS) for ICU visualization and alerts

## Folder Structure

```text
icu/
  backend/
    include/
      Alert.h
      DataStore.h
      Device.h
      Exceptions.h
      ICUManager.h
      Logger.h
      Patient.h
      PredictionEngine.h
    src/
      Device.cpp
      ICUManager.cpp
      Logger.cpp
      Patient.cpp
      PredictionEngine.cpp
      main.cpp
    logs/
      icu.log
      patient_*.csv
    CMakeLists.txt
  frontend/
    index.html
    styles.css
    app.js
  README.md
```

## Backend Features (C++)

- Multi-threading: one thread per patient
- Synchronization with mutex and shared alert queue
- Continuous monitoring loop with 1-2 second updates
- OOP design with abstract `Device` and derived monitor classes
- Dynamic memory with device pointers and ICU 2D bed pointer grid
- Template `DataStore<T>` for patient storage
- STL usage: vector, map, set, priority_queue
- Exception handling for invalid data, full ICU, device failure
- Continuous file logging: ICU event logs + patient history CSV
- Prediction engine for simple trend warnings
- Auto-escalation when instability persists

## Run Backend

### Option 1: g++ (available on most systems)
```bash
cd backend
g++ -std=c++17 -pthread -Iinclude src/*.cpp -o virtual_icu
./virtual_icu
```

### Option 2: CMake
```bash
cd backend
cmake -S . -B build
cmake --build build -j
./build/virtual_icu
```

## Frontend Features

- Real-time vital cards (HR, O2, BP)
- ICU bed grid with color-coded patient severity
- Alert stream with escalating priority
- Toast pop-up critical notifications
- Smooth transitions, blinking critical states, progress bars
- Line chart (last 10 readings, focused patient)
- Real-time log stream
- Start/Stop simulation controls
- Live triage strip with auto-focus rotation to the highest-risk patient
- Simulated API-style JSON update flow via JavaScript state

## Run Frontend

Open `frontend/index.html` in a browser.

For a local static server:
```bash
cd frontend
python3 -m http.server 8080
```
Then open `http://localhost:8080`.

## Viva Notes

- The backend models realistic ICU behavior using concurrency and threshold checks.
- The frontend simulates streaming updates with `setInterval` every second.
- Alert escalation is based on persistent critical streaks (delay-based severity rise).
- The architecture can be extended to real socket/REST integration by replacing JS simulation data with backend endpoints.
# Real-Time-Virtual-ICU-Monitoring-Predictive-Safety-System
