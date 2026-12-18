import React from 'react';

export default function InspectorPanel({ selectedItem, simState, onClose, onCommand }) {
  if (!selectedItem) return null;

  let content = null;
  let title = 'Inspector';

  if (selectedItem.kind === 'equipment') {
    const eq = simState?.fleet?.find((f) => f.id === selectedItem.id);
    if (!eq) return null;
    title = `${eq.id} · ${eq.type}`;
    const isFailed = eq.status === 'FAILED' || eq.status === 'MAINTENANCE';
    content = (
      <div style={{ display: 'flex', flexDirection: 'column', gap: 6 }}>
        <div style={{ fontWeight: 600 }}>{eq.name}</div>
        <div className="stat-grid">
          <div className="stat-item"><div className="stat-label">Status</div><div className="stat-value">{eq.status}</div></div>
          <div className="stat-item"><div className="stat-label">Health</div><div className="stat-value">{eq.health.toFixed(1)}%</div></div>
          <div className="stat-item"><div className="stat-label">Location</div><div className="stat-value">{eq.current_node_id}</div></div>
          <div className="stat-item"><div className="stat-label">Payload</div><div className="stat-value">{eq.carrying_tonnes.toFixed(1)} t</div></div>
          <div className="stat-item"><div className="stat-label">Trips</div><div className="stat-value">{eq.trips_completed}</div></div>
          <div className="stat-item"><div className="stat-label">Moved</div><div className="stat-value">{eq.tonnes_moved.toFixed(0)} t</div></div>
        </div>
        <div className="row-wrap" style={{ marginTop: 4 }}>
          {!isFailed ? (
            <button className="btn btn-danger btn-sm" onClick={() => onCommand({ action: 'fail_equipment', id: eq.id })}>
              Inject Failure
            </button>
          ) : (
            <button className="btn btn-success btn-sm" onClick={() => onCommand({ action: 'repair_equipment', id: eq.id })}>
              Repair Unit
            </button>
          )}
        </div>
      </div>
    );
  } else if (selectedItem.kind === 'edge') {
    const e = simState?.mine?.edges?.find((x) => x.id === selectedItem.id);
    if (!e) return null;
    title = `${e.id} · ${e.is_ore_heading ? 'Ore Stope' : 'Tunnel'}`;
    content = (
      <div style={{ display: 'flex', flexDirection: 'column', gap: 6 }}>
        <div style={{ fontWeight: 600 }}>{e.name}</div>
        <div className="stat-grid">
          <div className="stat-item"><div className="stat-label">Excavation</div><div className="stat-value">{(e.progress * 100).toFixed(1)}%</div></div>
          <div className="stat-item"><div className="stat-label">Cycle</div><div className="stat-value">{e.cycle_phase}</div></div>
          <div className="stat-item"><div className="stat-label">RMR / BWi</div><div className="stat-value">{e.avg_rmr.toFixed(1)} / {e.avg_bwi.toFixed(1)}</div></div>
          <div className="stat-item"><div className="stat-label">Airflow / Vel</div><div className="stat-value">{Math.abs(e.airflow_m3s).toFixed(1)} m³/s · {e.velocity_ms.toFixed(2)} m/s</div></div>
          <div className="stat-item"><div className="stat-label">CO / NO2</div><div className="stat-value">{e.co_ppm.toFixed(1)} / {e.no2_ppm.toFixed(2)} ppm</div></div>
          <div className="stat-item"><div className="stat-label">Temp DB / WB</div><div className="stat-value">{e.temp_c.toFixed(1)} / {e.wet_bulb_c.toFixed(1)} °C</div></div>
        </div>
        <div style={{ fontSize: 11, color: '#94a3b8' }}>Support: {e.support_type}</div>
        {!e.vent_ok && <div className="badge badge-danger">{e.vent_hold_reason}</div>}
        {!e.is_surface && (
          <div className="row-wrap">
            <button className="btn btn-warn btn-sm" onClick={() => onCommand({ action: 'blast_heading', edge_id: e.id })}>
              Blast Round
            </button>
            <button className="btn btn-primary btn-sm" onClick={() => onCommand({ action: 'prioritize_heading', edge_id: e.id })}>
              Prioritize Heading
            </button>
          </div>
        )}
      </div>
    );
  } else if (selectedItem.kind === 'block') {
    const b = selectedItem.data;
    if (!b) return null;
    const minedEntry = simState?.mined_blocks?.find(([id]) => id === b.id);
    const minedFrac = minedEntry ? minedEntry[1] : b.mined_frac;
    title = `Block #${b.id} · ${b.zone}`;
    content = (
      <div style={{ display: 'flex', flexDirection: 'column', gap: 6 }}>
        <div style={{ fontWeight: 600 }}>{b.lithology}</div>
        <div className="stat-grid">
          <div className="stat-item"><div className="stat-label">Coords (X,Y,Z)</div><div className="stat-value">{b.x}, {b.y}, {b.z}</div></div>
          <div className="stat-item"><div className="stat-label">Mined</div><div className="stat-value">{(minedFrac * 100).toFixed(1)}%</div></div>
          <div className="stat-item"><div className="stat-label">Cu / Au</div><div className="stat-value">{b.cu_pct.toFixed(2)}% / {b.au_gpt.toFixed(2)} g/t</div></div>
          <div className="stat-item"><div className="stat-label">RMR / BWi</div><div className="stat-value">{b.rmr.toFixed(1)} / {b.bwi.toFixed(1)}</div></div>
          <div className="stat-item"><div className="stat-label">NSR Value</div><div className="stat-value">${b.nsr_usd_t.toFixed(1)}/t</div></div>
          <div className="stat-item"><div className="stat-label">Rock Temp</div><div className="stat-value">{b.rock_temp_c.toFixed(1)} °C</div></div>
        </div>
      </div>
    );
  }

  return (
    <div
      className="hud-box"
      style={{
        position: 'absolute',
        top: 62,
        right: 12,
        width: 285,
        zIndex: 15,
        boxShadow: '0 10px 30px rgba(0,0,0,0.55)',
      }}
    >
      <div className="row-between" style={{ marginBottom: 8 }}>
        <span style={{ fontWeight: 700, fontSize: 12, color: '#38bdf8' }}>{title}</span>
        <button className="btn btn-sm" onClick={onClose}>✕</button>
      </div>
      {content}
    </div>
  );
}
