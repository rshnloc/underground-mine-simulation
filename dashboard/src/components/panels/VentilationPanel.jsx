import React from 'react';

export default function VentilationPanel({ simState, onCommand }) {
  const vent = simState?.ventilation || {};
  const limits = vent.limits || {};
  const fans = (simState?.fleet || []).filter((f) => f.type === 'MAIN_FAN' || f.type === 'AUX_FAN');
  const airways = (simState?.mine?.edges || []).filter((e) => !e.is_surface && e.progress > 0.05);

  return (
    <>
      <div className="card">
        <div className="card-title">
          <span>4. Ventilation, Heat & Gas Solver</span>
          <span className={`badge ${vent.alerts_active > 0 ? 'badge-danger' : 'badge-ok'}`}>
            {vent.alerts_active > 0 ? `${vent.alerts_active} LIMIT BREACH` : 'WITHIN LIMITS'}
          </span>
        </div>
        <div className="stat-grid-3">
          <div className="stat-item">
            <div className="stat-label">Total Intake</div>
            <div className="stat-value" style={{ color: '#38bdf8' }}>{(vent.total_intake_m3s || 0).toFixed(1)} m³/s</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Total Exhaust</div>
            <div className="stat-value" style={{ color: '#38bdf8' }}>{(vent.total_exhaust_m3s || 0).toFixed(1)} m³/s</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Fan ΔP / Power</div>
            <div className="stat-value">{(vent.main_fan_dp_pa || 0).toFixed(0)} Pa · {(vent.main_fan_power_kw || 0).toFixed(0)} kW</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Max CO (≤{limits.max_co_ppm || 25})</div>
            <div className="stat-value" style={{ color: (vent.max_co_ppm || 0) > 25 ? '#ef4444' : '#34d399' }}>
              {(vent.max_co_ppm || 0).toFixed(1)} ppm
            </div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Max WB (≤{limits.max_wet_bulb_c || 28.5})</div>
            <div className="stat-value" style={{ color: (vent.max_wet_bulb_c || 0) > 28.5 ? '#ef4444' : '#34d399' }}>
              {(vent.max_wet_bulb_c || 0).toFixed(1)} °C
            </div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Min Vel (≥{limits.min_velocity_ms || 0.45})</div>
            <div className="stat-value" style={{ color: (vent.min_face_vel_ms || 0) < 0.45 ? '#ef4444' : '#34d399' }}>
              {(vent.min_face_vel_ms || 0).toFixed(2)} m/s
            </div>
          </div>
        </div>
        <div style={{ fontSize: 10.5, color: 'var(--text-muted)', marginTop: 6 }}>
          Kirchhoff Nodal Imbalance: {(vent.kirchhoff_max_imbalance_m3s || 0).toExponential(2)} m³/s ·
          Max CH4: {(vent.max_ch4_pct || 0).toFixed(3)}% · Min O2: {(vent.min_o2_pct || 20.9).toFixed(2)}%
        </div>
      </div>

      <div className="card">
        <div className="card-title"><span>Fan Controls & Fault Testing</span></div>
        <div style={{ display: 'flex', flexDirection: 'column', gap: 8 }}>
          {fans.map((f) => {
            const failed = f.status === 'FAILED' || f.status === 'MAINTENANCE';
            return (
              <div key={f.id} style={{ background: 'rgba(7,11,17,0.55)', padding: 8, borderRadius: 6 }}>
                <div className="row-between">
                  <span style={{ fontWeight: 700 }}>{f.id} · {f.name}</span>
                  <span className={`badge ${failed ? 'badge-danger' : 'badge-ok'}`}>{f.status}</span>
                </div>
                <div className="row-between" style={{ marginTop: 6 }}>
                  <label style={{ display: 'flex', alignItems: 'center', gap: 6, fontSize: 11, flex: 1 }}>
                    RPM: <span style={{ fontFamily: 'var(--font-mono)' }}>{Math.round((f.rpm_ratio || 1) * 100)}%</span>
                    <input
                      type="range" min="0.2" max="1.3" step="0.05"
                      value={f.rpm_ratio || 1}
                      onChange={(e) => onCommand({ action: 'set_fan_rpm', id: f.id, rpm_ratio: parseFloat(e.target.value) })}
                    />
                  </label>
                  {!failed ? (
                    <button className="btn btn-danger btn-sm" onClick={() => onCommand({ action: 'fail_equipment', id: f.id, reason: 'Fan trip' })}>
                      Trip Fan
                    </button>
                  ) : (
                    <button className="btn btn-success btn-sm" onClick={() => onCommand({ action: 'repair_equipment', id: f.id })}>
                      Restore Fan
                    </button>
                  )}
                </div>
              </div>
            );
          })}
        </div>
      </div>

      <div className="card">
        <div className="card-title"><span>Airway Telemetry Table</span></div>
        <div style={{ maxHeight: 230, overflowY: 'auto' }}>
          <table className="data-table">
            <thead>
              <tr><th>Airway</th><th>Q m³/s</th><th>Vel</th><th>WB °C</th><th>CO</th><th>State</th></tr>
            </thead>
            <tbody>
              {airways.map((e) => (
                <tr key={e.id}>
                  <td>{e.id}</td>
                  <td>{Math.abs(e.airflow_m3s).toFixed(1)}</td>
                  <td style={{ color: e.velocity_ms < 0.45 ? '#ef4444' : '#e2e8f0' }}>{e.velocity_ms.toFixed(2)}</td>
                  <td style={{ color: e.wet_bulb_c > 28.5 ? '#ef4444' : '#e2e8f0' }}>{e.wet_bulb_c.toFixed(1)}</td>
                  <td style={{ color: e.co_ppm > 25 ? '#ef4444' : '#e2e8f0' }}>{e.co_ppm.toFixed(1)}</td>
                  <td>
                    <span className={`badge ${e.vent_ok ? 'badge-ok' : 'badge-danger'}`}>
                      {e.vent_ok ? 'OK' : 'HOLD'}
                    </span>
                  </td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </div>
    </>
  );
}
