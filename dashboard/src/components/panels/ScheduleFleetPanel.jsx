import React from 'react';

export default function ScheduleFleetPanel({ simState, onCommand }) {
  const sched = simState?.schedule || {};
  const fleet = simState?.fleet || [];
  const tasks = sched.tasks || [];

  return (
    <>
      <div className="card">
        <div className="card-title">
          <span>5. Production Plan & Dynamic Re-Scheduler</span>
          <span className="badge badge-info">Re-plans: {sched.replan_count || 0}</span>
        </div>
        <div className="stat-grid">
          <div className="stat-item">
            <div className="stat-label">Shift Target / Forecast</div>
            <div className="stat-value" style={{
              color: (sched.forecast_shift_tonnes || 0) < (sched.shift_target_tonnes || 1400) * 0.85 ? '#f59e0b' : '#34d399'
            }}>
              {(sched.forecast_shift_tonnes || 0).toFixed(0)} / {(sched.shift_target_tonnes || 1400).toFixed(0)} t
            </div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Stochastic MTBF Faults</div>
            <div className="row-between" style={{ marginTop: 2 }}>
              <span style={{ fontWeight: 600 }}>{sched.auto_faults_enabled ? 'ENABLED' : 'MANUAL'}</span>
              <button
                className={`btn btn-sm ${sched.auto_faults_enabled ? 'btn-warn' : ''}`}
                onClick={() => onCommand({ action: 'set_auto_faults', enabled: !sched.auto_faults_enabled })}
              >
                {sched.auto_faults_enabled ? 'Disable' : 'Enable'}
              </button>
            </div>
          </div>
        </div>
        <div style={{ fontSize: 11, color: '#94a3b8', marginTop: 6 }}>
          Last Re-plan Cause: <strong style={{ color: '#e2e8f0' }}>{sched.last_replan_reason}</strong>
        </div>
      </div>

      <div className="card">
        <div className="card-title"><span>Live Task Queue (Auto-Adjusted on Faults/Holds)</span></div>
        <table className="data-table">
          <thead>
            <tr><th>Heading</th><th>Operation</th><th>Assigned</th><th>Tonnes</th><th>Status</th></tr>
          </thead>
          <tbody>
            {tasks.map((t) => (
              <tr key={t.task_id}>
                <td>{t.edge_id}</td>
                <td>{t.operation.replace(/_/g, ' ')}</td>
                <td>{t.assigned_equip_id}</td>
                <td>{t.target_tonnes.toFixed(0)}</td>
                <td>
                  <span className={`badge ${
                    t.status === 'ACTIVE' ? 'badge-ok'
                    : t.status === 'VENT_HOLD' ? 'badge-danger'
                    : 'badge-warn'
                  }`}>{t.status}</span>
                </td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>

      <div className="card">
        <div className="card-title"><span>Fleet Health & Fault Injection</span></div>
        <div style={{ display: 'flex', flexDirection: 'column', gap: 6, maxHeight: 280, overflowY: 'auto' }}>
          {fleet.map((eq) => {
            const failed = eq.status === 'FAILED' || eq.status === 'MAINTENANCE';
            return (
              <div key={eq.id} className="row-between" style={{ background: 'rgba(7,11,17,0.55)', padding: '6px 8px', borderRadius: 6 }}>
                <div>
                  <div style={{ fontWeight: 700, fontSize: 11.5 }}>{eq.id} <span style={{ color: '#94a3b8', fontWeight: 400 }}>· {eq.type}</span></div>
                  <div style={{ fontSize: 10, color: 'var(--text-muted)' }}>
                    Health {eq.health.toFixed(0)}% · {eq.assigned_edge_id || eq.current_node_id}
                    {failed && eq.repair_remaining_s > 0 ? ` · ETA ${Math.ceil(eq.repair_remaining_s / 60)}m` : ''}
                  </div>
                </div>
                <div className="row-wrap">
                  <span className={`badge ${failed ? 'badge-danger' : eq.status === 'VENT_HOLD' ? 'badge-warn' : 'badge-ok'}`}>
                    {eq.status}
                  </span>
                  {!failed ? (
                    <button className="btn btn-danger btn-sm" onClick={() => onCommand({ action: 'fail_equipment', id: eq.id })}>
                      Fail
                    </button>
                  ) : (
                    <button className="btn btn-success btn-sm" onClick={() => onCommand({ action: 'repair_equipment', id: eq.id })}>
                      Repair
                    </button>
                  )}
                </div>
              </div>
            );
          })}
        </div>
      </div>
    </>
  );
}
