import React from 'react';

export default function OverviewPanel({ simState, onCommand }) {
  const geo = simState?.geology_summary || {};
  const vent = simState?.ventilation || {};
  const sched = simState?.schedule || {};
  const plant = simState?.plant || {};
  const events = simState?.events || [];
  const hist = simState?.history || [];

  const maxMill = Math.max(120, ...hist.map((h) => h.mill_tph || 0));

  return (
    <>
      <div className="card">
        <div className="card-title">
          <span>Coupled Mine System Status</span>
          <span className={`badge ${vent.alerts_active > 0 ? 'badge-warn' : 'badge-ok'}`}>
            {vent.alerts_active > 0 ? `${vent.alerts_active} VENT ALERTS` : 'NOMINAL'}
          </span>
        </div>
        <div className="stat-grid">
          <div className="stat-item">
            <div className="stat-label">Ore Extracted</div>
            <div className="stat-value" style={{ color: '#fbbf24' }}>{(geo.mined_ore_tonnes || 0).toFixed(0)} t</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Contained Cu Mined</div>
            <div className="stat-value">{(geo.mined_cu_tonnes || 0).toFixed(1)} t</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">ROM Stockpile</div>
            <div className="stat-value">{(plant.rom_stockpile_t || 0).toFixed(0)} t ({(plant.rom_cu_pct || 0).toFixed(2)}% Cu)</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Mill Feed / Cu Rec</div>
            <div className="stat-value" style={{ color: '#34d399' }}>
              {(plant.mill_tph || 0).toFixed(1)} t/h · {(plant.cu_recovery_pct || 0).toFixed(1)}%
            </div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Kirchhoff Imbalance</div>
            <div className="stat-value" style={{ color: '#38bdf8' }}>
              {(vent.kirchhoff_max_imbalance_m3s || 0).toExponential(2)} m³/s
            </div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Schedule Re-plans</div>
            <div className="stat-value">{sched.replan_count || 0}</div>
          </div>
        </div>
      </div>

      <div className="card">
        <div className="card-title"><span>Live Integration Scenarios</span></div>
        <div className="row-wrap">
          <button
            className="btn btn-danger btn-sm"
            onClick={() => onCommand({ action: 'fail_equipment', id: 'LHD-01', reason: 'Hydraulic line rupture' })}
          >
            Fail LHD-01
          </button>
          <button
            className="btn btn-danger btn-sm"
            onClick={() => onCommand({ action: 'fail_equipment', id: 'FAN-AUX-01', reason: 'Booster motor trip' })}
          >
            Trip Aux Fan L1
          </button>
          <button
            className="btn btn-danger btn-sm"
            onClick={() => onCommand({ action: 'fail_equipment', id: 'FAN-MAIN-01', reason: 'Main exhaust trip' })}
          >
            Trip Main Fan
          </button>
          <button
            className="btn btn-warn btn-sm"
            onClick={() => onCommand({ action: 'blast_heading', edge_id: 'E_L2_ST1' })}
          >
            Blast Stope B1
          </button>
          <button
            className="btn btn-success btn-sm"
            onClick={() => {
              (simState?.fleet || [])
                .filter((e) => e.status === 'FAILED' || e.status === 'MAINTENANCE')
                .forEach((e) => onCommand({ action: 'repair_equipment', id: e.id }));
            }}
          >
            Repair All Faults
          </button>
          <button
            className="btn btn-primary btn-sm"
            onClick={() => onCommand({ action: 'export_reports' })}
          >
            Export CSV Reports
          </button>
        </div>
      </div>

      {hist.length > 2 && (
        <div className="card">
          <div className="card-title"><span>Mill Throughput & Intake Airflow Trend</span></div>
          <svg viewBox="0 0 380 85" style={{ width: '100%', height: 85, background: '#080d14', borderRadius: 6 }}>
            <polyline
              fill="none"
              stroke="#10b981"
              strokeWidth="2"
              points={hist.map((h, i) => {
                const x = (i / Math.max(1, hist.length - 1)) * 370 + 5;
                const y = 78 - ((h.mill_tph || 0) / maxMill) * 65;
                return `${x},${y}`;
              }).join(' ')}
            />
            <polyline
              fill="none"
              stroke="#38bdf8"
              strokeWidth="2"
              points={hist.map((h, i) => {
                const x = (i / Math.max(1, hist.length - 1)) * 370 + 5;
                const y = 78 - Math.min(1, (h.intake_m3s || 0) / 180) * 65;
                return `${x},${y}`;
              }).join(' ')}
            />
          </svg>
          <div className="row-between" style={{ fontSize: 10, color: 'var(--text-muted)', marginTop: 4 }}>
            <span style={{ color: '#10b981' }}>● Mill Feed (t/h)</span>
            <span style={{ color: '#38bdf8' }}>● Total Intake Airflow (m³/s)</span>
          </div>
        </div>
      )}

      <div className="card" style={{ flex: 1, minHeight: 160 }}>
        <div className="card-title"><span>Coupled System Event Feed</span></div>
        <div style={{ display: 'flex', flexDirection: 'column', gap: 6, maxHeight: 240, overflowY: 'auto' }}>
          {events.slice(0, 18).map((ev, idx) => (
            <div key={idx} className={`event-item ${ev.severity}`}>
              <div className="row-between" style={{ marginBottom: 2 }}>
                <span style={{ fontWeight: 700, fontSize: 10, color: '#94a3b8' }}>[{ev.category}]</span>
                <span style={{ fontFamily: 'var(--font-mono)', fontSize: 10, color: '#64748b' }}>
                  T+{Math.floor(ev.sim_time_s)}s
                </span>
              </div>
              <div>{ev.message}</div>
            </div>
          ))}
        </div>
      </div>
    </>
  );
}
