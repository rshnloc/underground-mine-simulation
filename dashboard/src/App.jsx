import React, { useState } from 'react';
import { useMineSocket } from './hooks/useMineSocket';
import TopBar from './components/TopBar';
import MineViewport3D from './components/MineViewport3D';
import InspectorPanel from './components/InspectorPanel';
import OverviewPanel from './components/panels/OverviewPanel';
import GeologyPanel from './components/panels/GeologyPanel';
import TunnelsPanel from './components/panels/TunnelsPanel';
import DrillBlastHaulPanel from './components/panels/DrillBlastHaulPanel';
import VentilationPanel from './components/panels/VentilationPanel';
import ScheduleFleetPanel from './components/panels/ScheduleFleetPanel';
import ProcessingPanel from './components/panels/ProcessingPanel';

const TABS = [
  { id: 'overview', label: 'Live' },
  { id: 'geology', label: '1.Geo' },
  { id: 'tunnels', label: '2.Tunnel' },
  { id: 'haulage', label: '3.Blast' },
  { id: 'vent', label: '4.Vent' },
  { id: 'schedule', label: '5.Plan' },
  { id: 'plant', label: '6.Plant' },
];

export default function App() {
  const { simState, blocksData, drillholes, connected, sendCommand } = useMineSocket();
  const [activeTab, setActiveTab] = useState('overview');
  const [selectedItem, setSelectedItem] = useState(null);

  return (
    <div className="app-shell">
      <TopBar simState={simState} connected={connected} onCommand={sendCommand} />

      <div className="main-workspace">
        <div style={{ position: 'relative', width: '100%', height: '100%', minHeight: 0 }}>
          <MineViewport3D
            simState={simState}
            blocksData={blocksData}
            drillholes={drillholes}
            selectedItem={selectedItem}
            onSelectItem={setSelectedItem}
          />
          <InspectorPanel
            selectedItem={selectedItem}
            simState={simState}
            onClose={() => setSelectedItem(null)}
            onCommand={sendCommand}
          />
        </div>

        <aside className="sidebar-pane">
          <nav className="session-tabs">
            {TABS.map((t) => (
              <button
                key={t.id}
                className={`session-tab ${activeTab === t.id ? 'active' : ''}`}
                onClick={() => setActiveTab(t.id)}
              >
                {t.label}
              </button>
            ))}
          </nav>

          <div className="sidebar-content">
            {!simState ? (
              <div className="card">
                <div className="card-title"><span>Connecting to C++ Engine...</span></div>
                <div style={{ color: 'var(--text-secondary)', lineHeight: 1.5 }}>
                  Waiting for live WebSocket telemetry stream at <code>/ws</code>. Make sure <code>mine_engine</code> is running on port 8080.
                </div>
              </div>
            ) : (
              <>
                {activeTab === 'overview' && <OverviewPanel simState={simState} onCommand={sendCommand} />}
                {activeTab === 'geology' && (
                  <GeologyPanel
                    simState={simState}
                    blocksData={blocksData}
                    drillholes={drillholes}
                    onCommand={sendCommand}
                  />
                )}
                {activeTab === 'tunnels' && (
                  <TunnelsPanel simState={simState} onCommand={sendCommand} onSelectItem={setSelectedItem} />
                )}
                {activeTab === 'haulage' && <DrillBlastHaulPanel simState={simState} onCommand={sendCommand} />}
                {activeTab === 'vent' && <VentilationPanel simState={simState} onCommand={sendCommand} />}
                {activeTab === 'schedule' && <ScheduleFleetPanel simState={simState} onCommand={sendCommand} />}
                {activeTab === 'plant' && <ProcessingPanel simState={simState} onCommand={sendCommand} />}
              </>
            )}
          </div>
        </aside>
      </div>
    </div>
  );
}
