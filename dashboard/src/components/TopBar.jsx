import React from 'react';

function fmtTime(sec) {
  const s = Math.floor(sec || 0);
  const h = Math.floor(s / 3600);
  const m = Math.floor((s % 3600) / 60);
  const rem = s % 60;
  return `${String(h).padStart(2, '0')}:${String(m).padStart(2, '0')}:${String(rem).padStart(2, '0')}`;
}

export default function TopBar({ simState, connected, onCommand }) {
  const geo = simState?.geology_summary;
  const vent = simState?.ventilation;
  const plant = simState?.plant;
  const sched = simState?.schedule;

  const running = simState?.running ?? false;
  const speed = simState?.speed_multiplier ?? 1;
  const alerts = vent?.alerts_active ?? 0;

  return (
    <header className="topbar">
      <div className="brand">
        <span className={`brand-dot ${connected ? '' : 'offline'}`} />
        <div>
          <div style={{ fontSize: 13.5, lineHeight: 1.1 }}>SubSurface Twin</div>
          <div style={{ fontSize: 10, color: 'var(--text-muted)', fontWeight: 500 }}>
            {connected ? 'LIVE WS' : 'RECONNECTING'} · T+{fmtTime(simState?.sim_time_s)}
          </div>
        </div>
      </div>

      <div className="kpi-strip">
        <div className="kpi-pill">
          <span className="kpi-label">Mined Ore</span>
          <span className="kpi-val warn">{(geo?.mined_ore_tonnes || 0).toFixed(0)} t</span>
        </div>
        <div className="kpi-pill">
          <span className="kpi-label">Cu / Au Rec</span>
          <span className="kpi-val ok">
            {(plant?.cu_recovery_pct || 0).toFixed(1)}% / {(plant?.au_recovery_pct || 0).toFixed(1)}%
          </span>
        </div>
        <div className="kpi-pill">
          <span className="kpi-label">Airflow In/Out</span>
          <span className="kpi-val cyan">
            {(vent?.total_intake_m3s || 0).toFixed(1)} m³/s
          </span>
        </div>
        <div className="kpi-pill">
          <span className="kpi-label">Vent Alerts</span>
          <span className={`kpi-val ${alerts > 0 ? 'danger' : 'ok'}`}>
            {alerts === 0 ? 'ALL CLEAR' : `${alerts} ACTIVE`}
          </span>
        </div>
        <div className="kpi-pill">
          <span className="kpi-label">Shift Forecast</span>
          <span className="kpi-val">
            {(sched?.forecast_shift_tonnes || 0).toFixed(0)} / {(sched?.shift_target_tonnes || 1400).toFixed(0)} t
          </span>
        </div>
        <div className="kpi-pill">
          <span className="kpi-label">Net Cash Flow</span>
          <span className={`kpi-val ${(plant?.net_cash_flow_usd || 0) >= 0 ? 'ok' : 'danger'}`}>
            ${((plant?.net_cash_flow_usd || 0) / 1000).toFixed(1)}k
          </span>
        </div>
      </div>

      <div className="controls-bar">
        <button
          className={`btn ${running ? 'btn-warn' : 'btn-success'}`}
          onClick={() => onCommand({ action: running ? 'pause' : 'play' })}
        >
          {running ? 'Pause' : 'Play'}
        </button>
        <button className="btn" onClick={() => onCommand({ action: 'step', ticks: 5, dt: 5.0 })}>
          +Step
        </button>
        <select
          value={speed}
          onChange={(e) => onCommand({ action: 'set_speed', speed: parseFloat(e.target.value) })}
          aria-label="Simulation speed"
        >
          <option value="0.5">0.5x</option>
          <option value="1">1x</option>
          <option value="3">3x</option>
          <option value="8">8x</option>
          <option value="20">20x</option>
        </select>
        <button className="btn btn-danger" onClick={() => onCommand({ action: 'reset' })}>
          Reset
        </button>
      </div>
    </header>
  );
}
