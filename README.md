# Underground Mine Digital Twin & Coupled Simulation

A complete desktop-scale underground mine simulation spanning mineral exploration through mineral processing, built with:
- **C++20 Simulation Engine** (`engine/`): Coupled 3D block-model excavation, Kuz-Ram blasting, Dijkstra haulage routing, Kirchhoff/Hardy-Cross ventilation + gas/psychrometric solver, dynamic production rescheduling, mineral processing (Bond's Law + flotation mass balance), and an embedded HTTP + RFC 6455 WebSocket server.
- **React.js + Three.js 3D Dashboard** (`dashboard/`): Interactive 3D digital twin viewport (`InstancedMesh` geological block model, drillholes, tunnels, airflow particles, animated fleet) and 6 session control panels.
- **Python Scientific Tooling & Tests** (`python/`): Pure-Python 3D Ordinary Kriging geological generator (`generate_model.py`), analytical engineering math library (`mine_math.py`), and `unittest` verification suite (`python/tests/`).
- **No Docker required**, zero external credentials or API keys.

## Architecture (6 Coupled Sessions)

1. **Geological Modelling & Ore Deposits** (`python/geology/generate_model.py`, `engine/src/geology.cpp`)
   - 18 synthetic diamond drillholes (`data/drillholes.csv`) interpolated via 3D Ordinary Kriging into a `24 × 16 × 18` (`6,912` blocks, `8m` cubes) Cu-Au sulfide block model (`data/block_model.csv`, `data/block_model.json`) with RMR, Bond Work Index (`BWi`), density, geothermal rock gradient, and strata gas emission.
2. **Tunnel Planning & Excavation** (`data/mine_layout.json`, `engine/src/mining.cpp`)
   - Spiral decline ramp (`~13%` grade), fresh air intake raise, main exhaust raise, 3 production levels (`-40m`, `-72m`, `-104m`), and stope crosscuts. Advancing a heading excavates exact intersecting 3D geological blocks and sets ground support from rock mass rating (`RMR`).
3. **Drilling, Blasting & Material Transport** (`engine/src/mining.cpp`, `engine/src/scheduler.cpp`)
   - Drill-charge-blast-vent-muck cycle with Kuz-Ram fragmentation (`X50`, `P80`), post-blast CO/NO2 fume plumes, LHD loading, and haul trucks navigating shortest excavated 3D paths to the surface Primary Crusher (ore) or Waste Dump.
4. **Ventilation, Heat & Gas Simulation** (`engine/src/ventilation.cpp`)
   - Atkinson airway resistance, nodal-pressure Newton-Raphson + fan-curve bisection Kirchhoff airflow solver, auxiliary duct ventilation for dead-end stopes, gas advection-dilution (`CO`, `NO2`, `CH4`, `O2`), geothermal + diesel heat, and Stull wet-bulb psychrometrics. Enforces safety limits and automatically triggers `VENT_HOLD` interlocks.
5. **Equipment & Production Scheduling** (`engine/src/scheduler.cpp`)
   - 12-unit equipment fleet (`JUMBO`, `LHD`, `TRUCK`, `MAIN_FAN`, `AUX_FAN`, `CRUSHER`, `MILL`). Equipment failures or ventilation holds trigger automatic schedule re-planning, task reassignment, and updated shift forecasts.
6. **Mineral Processing, Recovery & Final Testing** (`engine/src/processing.cpp`, `python/tests/`)
   - Primary Crusher throughput coupled to blast `P80`, SAG/Ball Mill sizing via Bond's Comminution Law, flotation recovery vs grind `P80` and head grade, exact two-product metallurgical mass/metal balance (`F = C + T`), economics, and CSV/JSON reports.

## Quick Start

```bash
# 1. Build C++ engine & verify everything with Python test suite
make engine
make test

# 2. Launch C++ simulation engine + React/Three.js dashboard together
chmod +x scripts/start_dev.sh
./scripts/start_dev.sh
```

Then open **http://localhost:5173** in your browser.

### Headless Simulation & CSV Export

```bash
./engine/mine_engine --headless --data-dir data --ticks 120 --dt 5.0 --export-dir data/exports
```
