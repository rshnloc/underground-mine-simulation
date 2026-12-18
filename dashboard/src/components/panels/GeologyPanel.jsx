import React, { useMemo } from 'react';

export default function GeologyPanel({ simState, blocksData, drillholes, onCommand }) {
  const geo = simState?.geology_summary || {};
  const cutoff = geo.cutoff_cu_eq_pct ?? 0.85;

  const curve = useMemo(() => {
    const blocks = blocksData?.blocks || [];
    if (!blocks.length) return [];
    const cuts = [0.4, 0.6, 0.85, 1.1, 1.4, 1.8, 2.2];
    return cuts.map((c) => {
      const sel = blocks.filter((b) => b.cu_eq_pct >= c);
      const t = sel.reduce((a, b) => a + b.tonnage, 0);
      const cu = t > 0 ? sel.reduce((a, b) => a + b.tonnage * b.cu_pct, 0) / t : 0;
      const au = t > 0 ? sel.reduce((a, b) => a + b.tonnage * b.au_gpt, 0) / t : 0;
      return { c, t, cu, au };
    });
  }, [blocksData]);

  const maxT = Math.max(1, ...curve.map((p) => p.t));

  return (
    <>
      <div className="card">
        <div className="card-title">
          <span>1. Geological Block Model & Reserves</span>
          <span className="badge badge-info">3D Ordinary Kriging</span>
        </div>
        <div className="stat-grid">
          <div className="stat-item">
            <div className="stat-label">Total / Ore Blocks</div>
            <div className="stat-value">{geo.total_blocks || 6912} / {geo.ore_blocks_remaining || 0}</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Blocks Intersected</div>
            <div className="stat-value" style={{ color: '#38bdf8' }}>{geo.mined_blocks || 0}</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Remaining Ore Reserve</div>
            <div className="stat-value" style={{ color: '#fbbf24' }}>
              {((geo.remaining_ore_tonnes || 0) / 1000).toFixed(1)} kt
            </div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Remaining Cu / Au</div>
            <div className="stat-value">
              {(geo.remaining_cu_tonnes || 0).toFixed(0)} t / {(geo.remaining_au_oz || 0).toFixed(0)} oz
            </div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Mined Ore / Waste</div>
            <div className="stat-value">
              {(geo.mined_ore_tonnes || 0).toFixed(0)} t / {(geo.mined_waste_tonnes || 0).toFixed(0)} t
            </div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Exploration Samples</div>
            <div className="stat-value">{drillholes.length} assays (18 holes)</div>
          </div>
        </div>
      </div>

      <div className="card">
        <div className="card-title">
          <span>Economic Cutoff Grade</span>
          <span style={{ fontFamily: 'var(--font-mono)', color: '#fbbf24' }}>{cutoff.toFixed(2)}% CuEq</span>
        </div>
        <input
          type="range"
          min="0.30"
          max="2.00"
          step="0.05"
          style={{ width: '100%' }}
          value={cutoff}
          onChange={(e) => onCommand({ action: 'set_cutoff', cutoff_cu_eq_pct: parseFloat(e.target.value) })}
        />
        <div style={{ fontSize: 11, color: 'var(--text-muted)', marginTop: 4 }}>
          Dynamically reclassifies excavated rock as Ore (to Crusher) vs Waste (to Surface Waste Dump).
        </div>
      </div>

      <div className="card">
        <div className="card-title"><span>Grade–Tonnage Curve</span></div>
        {curve.length > 0 ? (
          <>
            <svg viewBox="0 0 380 120" style={{ width: '100%', height: 120, background: '#080d14', borderRadius: 6 }}>
              <polyline
                fill="none"
                stroke="#f59e0b"
                strokeWidth="2.5"
                points={curve.map((p, i) => {
                  const x = (i / (curve.length - 1)) * 340 + 20;
                  const y = 105 - (p.t / maxT) * 85;
                  return `${x},${y}`;
                }).join(' ')}
              />
              <polyline
                fill="none"
                stroke="#38bdf8"
                strokeWidth="2.5"
                points={curve.map((p, i) => {
                  const x = (i / (curve.length - 1)) * 340 + 20;
                  const y = 105 - Math.min(1, p.cu / 2.6) * 85;
                  return `${x},${y}`;
                }).join(' ')}
              />
            </svg>
            <table className="data-table" style={{ marginTop: 6 }}>
              <thead>
                <tr><th>Cutoff</th><th>Ore kt</th><th>Avg Cu%</th><th>Avg Au g/t</th></tr>
              </thead>
              <tbody>
                {curve.map((p) => (
                  <tr key={p.c}>
                    <td>{p.c.toFixed(2)}%</td>
                    <td>{(p.t / 1000).toFixed(1)}</td>
                    <td>{p.cu.toFixed(2)}%</td>
                    <td>{p.au.toFixed(2)}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </>
        ) : (
          <div style={{ color: 'var(--text-muted)' }}>Loading block model statistics...</div>
        )}
      </div>
    </>
  );
}
