import React from 'react';

export default function ProcessingPanel({ simState, onCommand }) {
  const p = simState?.plant || {};
  const grindP80 = p.grind_p80_um ?? 90;

  return (
    <>
      <div className="card">
        <div className="card-title">
          <span>6. Mineral Processing Flowsheet</span>
          <span className="badge badge-ok">Bond + Flotation</span>
        </div>

        {/* SVG Flowsheet */}
        <svg viewBox="0 0 380 95" style={{ width: '100%', height: 95, background: '#080d14', borderRadius: 6, marginBottom: 8 }}>
          <rect x="8" y="25" width="72" height="45" rx="6" fill="#1e293b" stroke="#f59e0b" />
          <text x="44" y="44" textAnchor="middle" fill="#fbbf24" fontSize="9" fontWeight="bold">ROM PAD</text>
          <text x="44" y="59" textAnchor="middle" fill="#f1f5f9" fontSize="9">{(p.rom_stockpile_t || 0).toFixed(0)} t</text>

          <line x1="80" y1="47" x2="105" y2="47" stroke="#38bdf8" strokeWidth="2" />
          <rect x="105" y="25" width="76" height="45" rx="6" fill="#1e293b" stroke="#38bdf8" />
          <text x="143" y="44" textAnchor="middle" fill="#38bdf8" fontSize="9" fontWeight="bold">CRUSHER</text>
          <text x="143" y="59" textAnchor="middle" fill="#f1f5f9" fontSize="9">{(p.crusher_tph || 0).toFixed(0)} t/h</text>

          <line x1="181" y1="47" x2="205" y2="47" stroke="#38bdf8" strokeWidth="2" />
          <rect x="205" y="25" width="76" height="45" rx="6" fill="#1e293b" stroke="#a78bfa" />
          <text x="243" y="44" textAnchor="middle" fill="#a78bfa" fontSize="9" fontWeight="bold">SAG/BALL</text>
          <text x="243" y="59" textAnchor="middle" fill="#f1f5f9" fontSize="9">{(p.mill_tph || 0).toFixed(0)} t/h</text>

          <line x1="281" y1="47" x2="302" y2="47" stroke="#10b981" strokeWidth="2" />
          <rect x="302" y="10" width="70" height="33" rx="5" fill="#1e293b" stroke="#10b981" />
          <text x="337" y="24" textAnchor="middle" fill="#34d399" fontSize="8.5" fontWeight="bold">CONC</text>
          <text x="337" y="36" textAnchor="middle" fill="#f1f5f9" fontSize="8.5">{(p.conc_cu_pct || 27).toFixed(1)}% Cu</text>

          <rect x="302" y="52" width="70" height="33" rx="5" fill="#1e293b" stroke="#64748b" />
          <text x="337" y="66" textAnchor="middle" fill="#94a3b8" fontSize="8.5" fontWeight="bold">TAILS</text>
          <text x="337" y="78" textAnchor="middle" fill="#f1f5f9" fontSize="8.5">{(p.tails_cu_pct || 0).toFixed(2)}% Cu</text>
        </svg>

        <div className="row-between" style={{ marginBottom: 4 }}>
          <span style={{ fontSize: 11 }}>Target Grind Size P80:</span>
          <span style={{ fontFamily: 'var(--font-mono)', color: '#a78bfa' }}>{grindP80.toFixed(0)} µm</span>
        </div>
        <input
          type="range" min="55" max="150" step="5"
          style={{ width: '100%' }}
          value={grindP80}
          onChange={(e) => onCommand({ action: 'set_grind_p80', grind_p80_um: parseFloat(e.target.value) })}
        />
        <div style={{ fontSize: 10.5, color: 'var(--text-muted)', marginTop: 3 }}>
          Finer grind increases Bond kWh/t energy & liberation recovery; coarser grind lowers recovery.
        </div>
      </div>

      <div className="card">
        <div className="card-title"><span>Metallurgical Mass Balance (F = C + T)</span></div>
        <div className="stat-grid">
          <div className="stat-item">
            <div className="stat-label">Cumulative Feed (F)</div>
            <div className="stat-value">{(p.total_feed_t || 0).toFixed(1)} t</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Bond Specific Energy</div>
            <div className="stat-value">{(p.bond_kwh_t || 0).toFixed(2)} kWh/t</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Concentrate (C)</div>
            <div className="stat-value" style={{ color: '#34d399' }}>{(p.total_conc_t || 0).toFixed(2)} t</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Tailings (T)</div>
            <div className="stat-value">{(p.total_tails_t || 0).toFixed(2)} t</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Cu Recovered</div>
            <div className="stat-value" style={{ color: '#fbbf24' }}>{(p.total_cu_recovered_t || 0).toFixed(2)} t ({(p.cu_recovery_pct || 0).toFixed(1)}%)</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Au Recovered</div>
            <div className="stat-value">{(p.total_au_recovered_oz || 0).toFixed(2)} oz ({(p.au_recovery_pct || 0).toFixed(1)}%)</div>
          </div>
        </div>
      </div>

      <div className="card">
        <div className="card-title"><span>Economics & CSV Export</span></div>
        <div className="stat-grid-3" style={{ marginBottom: 8 }}>
          <div className="stat-item">
            <div className="stat-label">Revenue</div>
            <div className="stat-value" style={{ color: '#34d399' }}>${(p.revenue_usd || 0).toFixed(0)}</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Operating Cost</div>
            <div className="stat-value" style={{ color: '#f59e0b' }}>${(p.opex_usd || 0).toFixed(0)}</div>
          </div>
          <div className="stat-item">
            <div className="stat-label">Net Cash Flow</div>
            <div className="stat-value" style={{ color: (p.net_cash_flow_usd || 0) >= 0 ? '#34d399' : '#ef4444' }}>
              ${(p.net_cash_flow_usd || 0).toFixed(0)}
            </div>
          </div>
        </div>
        <div className="row-wrap">
          <a className="btn btn-primary btn-sm" href="/api/export/production.csv" download="production_report.csv" style={{ textDecoration: 'none' }}>
            Download Production CSV
          </a>
          <a className="btn btn-sm" href="/api/export/ventilation.csv" download="ventilation_report.csv" style={{ textDecoration: 'none' }}>
            Download Ventilation CSV
          </a>
        </div>
      </div>
    </>
  );
}
