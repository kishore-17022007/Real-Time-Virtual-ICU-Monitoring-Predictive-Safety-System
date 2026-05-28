
# Real-Time Virtual ICU Monitoring & Predictive Safety System

A lightweight simulation of a real-time Intensive Care Unit (ICU) that demonstrates multi-threaded patient simulation, alert escalation, and a live web dashboard for visualization and testing predictive safety ideas.

This repository includes a C++ backend that simulates patient vitals and a small frontend that visualizes patients, vitals, and alerts in real time.

Core goals
- Demonstrate safe concurrent simulation of patient devices and alert aggregation.
- Provide a simple predictive engine for early-warning trends.
- Offer an interactive frontend that visualizes patient state and alert escalation.

Quick repo layout

```
backend/        # C++ backend simulator (sources, headers, CMakeLists)
frontend/       # Static web dashboard (HTML, CSS, JS)
bridge_server.py # (optional) Python bridge for future integration
README.md
```

Highlights
- Multi-threaded C++ backend: one thread per patient, synchronized alert queue.
- Prediction engine: lightweight trend detection and auto-escalation.
- Continuous logging: CSV per-patient history + runtime log stream.
- Frontend: real-time vitals cards, ICU bed grid, alert stream, and small line charts.

Prerequisites
- Linux / macOS with a C++17 toolchain (g++ or clang)
- CMake (optional, for out-of-source builds)
- Python 3 (for serving the frontend during development)

Build & run (backend)

Option A — quick single-command build with g++ (good for demo):

```bash
cd backend
g++ -std=c++17 -pthread -Iinclude src/*.cpp -o virtual_icu
./virtual_icu
```

Option B — out-of-source CMake build (recommended for development):

```bash
cd backend
cmake -S . -B build
cmake --build build -j
./build/virtual_icu
```

Run the frontend (development)

Open `frontend/index.html` directly in a browser, or serve it locally:

```bash
cd frontend
python3 -m http.server 8080
# then open http://localhost:8080
```

Project notes
- Logs and per-patient CSVs are written to `backend/logs/` during simulation.
- Configuration values (update interval, thresholds) are defined in the backend sources.
- The frontend currently consumes simulated state produced inside the JS; it can be wired to a real backend endpoint or WebSocket bridge.

Contributing
- Bug reports and PRs are welcome. For small local changes, follow these steps:

```bash
git fork <repo>
git clone <your-fork>
create a feature branch
make changes
git commit -m "feat: short description"
git push
open a PR
```

License
- This repository does not include a license file. Add one (e.g., MIT) if you plan to open-source it.

Contact / Next steps
- If you'd like, I can:
  - add a `CMake` target for tests,
  - create a `.gitignore` and recommended `clang-format` config,
  - wire the frontend to a simple Flask or lightweight HTTP JSON endpoint for live updates.

Enjoy exploring the virtual ICU simulator!
