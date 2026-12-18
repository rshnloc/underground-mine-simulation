import React from 'react';

export default function DrillBlastHaulPanel({ simState, onCommand }) {
  const edges = (simState?.mine?.edges || []).filter((e) => !e.is_surface);
  const muckEdges = edges.filter((e) => e.muck_tonnes > 0.2 || e.is_ore_heading || e.cycle_phase !== 'INACTIVE');
  const fleet = (simState?.fleet || []).filter((f) => ['JUMBO', 'LHD', 'TRUCK'].includes(f.type));
  const plant = simState?.plant || {};

  return (
    <>
      <div className="card">
        <div className="card-title">
          <span>3. Drill, Blast & Haulage Summary</span>
          <span className="badge badge-warn">Kuz-Ram + Dijkstra</span>
        </div>
        <div className="stat-grid">
          <div className="stat-item">
            <div className="stat-label">Surface ROM Ore Pad</div>
            <div className="stat-value" style={{ color: '#fbbf24' }}>{(plant.rom_stockpile_t || 0).toFixed(1)} t</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">ROM Avg Frag P80</div>
            <div className="stat-value">{(plant.rom_p80_mm || 0).toFixed(0)} mm</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">ROM Grade Cu / Au</div>
            <div className="stat-value">{(plant.rom_cu_pct || 0).toFixed(2)}% / {(plant.rom_au_gpt || 0).toFixed(2)} g/t</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Surface Waste Dump</div>
            <div className="stat-value">{(plant.waste_dump_t || 0).toFixed(1)} t</div>
          </div>
        </div>
      </div>

      <div className="card">
        <div className="card-title"><span>Active Faces, Fragmentation & Muckpiles</span></div>
        <table className="data-table">
          <thead>
            <tr><th>Heading</th><th>Phase</th><th>P80 mm</th><th>Muck t</th><th>Cu%</th><th></th></tr>
          </thead>
          <tbody>
            {muckEdges.slice(0, 10).map((e) => (
              <tr key={e.id}>
                <td>{e.id}</td>
                <td>
                  <span className={`badge ${e.cycle_phase === 'VENT_CLEAR' ? 'badge-danger' : 'badge-info'}`}>
                    {e.cycle_phase}
                  </span>
                </td>
                <td>{e.last_p80_mm.toFixed(0)}</td>
                <td style={{ color: e.muck_tonnes > 0 ? '#fbbf24' : '#64748b' }}>{e.muck_tonnes.toFixed(0)}</td>
                <td>{e.muck_cu_pct.toFixed(2)}%</td>
                <td>
                  {(e.progress < 0.999 || e.stope_rings_remaining > 0) && (
                    <button className="btn btn-warn btn-sm" onClick={() => onCommand({ action: 'blast_heading', edge_id: e.id })}>
                      Blast
                    </button>
                  )}
                </td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>

      <div className="card">
        <div className="card-title"><span>Mobile Haulage & Drill Fleet Telemetry</span></div>
        <table className="data-table">
          <thead>
            <tr><th>Unit</th><th>Status</th><th>Target</th><th>Load</th><th>Moved</th></tr>
          </thead>
          <tbody>
            {fleet.map((f) => (
              <tr key={f.id}>
                <td>{f.id}</td>
                <td>
                  <span className={`badge ${
                    f.status === 'FAILED' ? 'badge-danger'
                    : f.status === 'VENT_HOLD' ? 'badge-warn'
                    : 'badge-ok'
                  }`}>{f.status}</span>
                </td>
                <td>{f.assigned_edge_id || f.target_node_id || '—'}</td>
                <td>{f.carrying_tonnes > 0 ? `${f.carrying_tonnes.toFixed(0)}t ${f.carrying_is_ore ? 'ORE' : 'WST'}` : 'Empty'}</td>
                <td>{f.tonnes_moved.toFixed(0)} t</td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>
    </>
  );
}
