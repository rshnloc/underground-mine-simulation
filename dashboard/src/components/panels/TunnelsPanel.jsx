import React from 'react';

export default function TunnelsPanel({ simState, onCommand, onSelectItem }) {
  const edges = (simState?.mine?.edges || []).filter((e) => !e.is_surface);

  return (
    <>
      <div className="card">
        <div className="card-title">
          <span>2. Underground Tunnels & Stopes</span>
          <span className="badge badge-info">{edges.length} Airways / Headings</span>
        </div>
        <div style={{ fontSize: 11, color: 'var(--text-secondary)', marginBottom: 8 }}>
          Excavation directly extracts intersecting 3D blocks and assigns ground support from block RMR.
        </div>

        <div style={{ display: 'flex', flexDirection: 'column', gap: 8, maxHeight: 540, overflowY: 'auto' }}>
          {edges.map((e) => (
            <div
              key={e.id}
              onClick={() => onSelectItem({ kind: 'edge', id: e.id })}
              style={{
                background: 'rgba(7,11,17,0.65)',
                border: `1px solid ${!e.vent_ok ? 'rgba(239,68,68,0.5)' : 'rgba(148,163,184,0.14)'}`,
                borderRadius: 6,
                padding: 8,
                cursor: 'pointer',
              }}
            >
              <div className="row-between">
                <span style={{ fontWeight: 700, color: e.is_ore_heading ? '#fbbf24' : '#e2e8f0' }}>
                  {e.id} · {e.name}
                </span>
                <span className={`badge ${e.progress >= 0.999 ? 'badge-ok' : 'badge-info'}`}>
                  {(e.progress * 100).toFixed(0)}%
                </span>
              </div>
              <div className="progress-track" style={{ margin: '6px 0' }}>
                <div className={`progress-fill ${e.is_ore_heading ? 'ore' : ''}`} style={{ width: `${e.progress * 100}%` }} />
              </div>
              <div className="row-between" style={{ fontSize: 10.5, color: 'var(--text-secondary)' }}>
                <span>RMR {e.avg_rmr.toFixed(0)} · {e.support_type}</span>
                <span>{e.excavated_tonnes.toFixed(0)} t mined</span>
              </div>
              <div className="row-between" style={{ marginTop: 5 }}>
                <span style={{ fontSize: 10, color: '#94a3b8' }}>
                  Cycle: <strong style={{ color: '#38bdf8' }}>{e.cycle_phase}</strong>
                  {e.is_ore_heading ? ` · Stope rings: ${e.stope_rings_remaining}` : ''}
                </span>
                <div className="row-wrap">
                  <button
                    className="btn btn-sm"
                    onClick={(ev) => {
                      ev.stopPropagation();
                      onCommand({ action: 'prioritize_heading', edge_id: e.id });
                    }}
                  >
                    {e.priority_boost ? '★ Priority' : 'Prioritize'}
                  </button>
                  {(e.progress < 0.999 || e.stope_rings_remaining > 0) && (
                    <button
                      className="btn btn-warn btn-sm"
                      onClick={(ev) => {
                        ev.stopPropagation();
                        onCommand({ action: 'blast_heading', edge_id: e.id });
                      }}
                    >
                      Blast
                    </button>
                  )}
                </div>
              </div>
            </div>
          ))}
        </div>
      </div>
    </>
  );
}
