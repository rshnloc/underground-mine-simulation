#include "ventilation.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace mine {

double VentilationSolver::stull_wet_bulb(double temp_c, double rh_pct) {
    double rh = std::clamp(rh_pct, 5.0, 100.0);
    double t = temp_c;
    return t * std::atan(0.151977 * std::sqrt(rh + 8.313659))
         + std::atan(t + rh)
         - std::atan(rh - 1.676331)
         + 0.00391838 * std::pow(rh, 1.5) * std::atan(0.023101 * rh)
         - 4.686035;
}

double VentilationSolver::compute_atkinson_r(const MineEdge& e) {
    double len = std::max(2.0, e.length * std::clamp(e.progress, 0.05, 1.0));
    double area = std::max(1.0, e.area);
    double perim = std::max(4.0, e.perimeter);
    double r_fric = (e.friction_k * len * perim) / (area * area * area);
    return r_fric * 1.15 + std::max(0.0, e.regulator_r);
}

bool VentilationSolver::solve_linear_system(std::vector<std::vector<double>>& A, std::vector<double>& b) {
    int n = static_cast<int>(b.size());
    if (n == 0) return true;
    for (int col = 0; col < n; ++col) {
        int piv = col;
        double max_val = std::fabs(A[col][col]);
        for (int r = col + 1; r < n; ++r) {
            double v = std::fabs(A[r][col]);
            if (v > max_val) {
                max_val = v;
                piv = r;
            }
        }
        if (max_val < 1e-14) return false;
        if (piv != col) {
            std::swap(A[col], A[piv]);
            std::swap(b[col], b[piv]);
        }
        double inv = 1.0 / A[col][col];
        for (int c = col; c < n; ++c) A[col][c] *= inv;
        b[col] *= inv;
        for (int r = 0; r < n; ++r) {
            if (r == col) continue;
            double f = A[r][col];
            if (std::fabs(f) < 1e-15) continue;
            for (int c = col; c < n; ++c) A[r][c] -= f * A[col][c];
            b[r] -= f * b[col];
        }
    }
    return true;
}

VentSummary VentilationSolver::solve(
    double dt_s,
    std::vector<MineNode>& nodes,
    std::vector<MineEdge>& edges,
    const std::vector<Equipment>& equipment) {

    VentSummary summary;
    const int num_nodes = static_cast<int>(nodes.size());
    const int num_edges = static_cast<int>(edges.size());

    const Equipment* main_fan = nullptr;
    std::unordered_map<std::string, const Equipment*> aux_fans;
    for (const auto& eq : equipment) {
        if (eq.type == EquipType::MAIN_FAN) main_fan = &eq;
        if (eq.type == EquipType::AUX_FAN) aux_fans[eq.id] = &eq;
    }

    bool main_fan_ok = main_fan && main_fan->status == EquipStatus::OPERATING && main_fan->rpm_ratio > 0.05;
    double main_rpm = main_fan_ok ? main_fan->rpm_ratio : 0.0;

    // 1. Identify active underground airways and prune dead-end branches iteratively
    std::vector<bool> active_edge(num_edges, false);
    for (int ei = 0; ei < num_edges; ++ei) {
        auto& e = edges[ei];
        e.resistance = compute_atkinson_r(e);
        if (!e.is_surface && e.progress > 0.05 && e.from_idx >= 0 && e.to_idx >= 0) {
            active_edge[ei] = true;
        } else {
            e.airflow_m3s = 0.0;
            e.velocity_ms = 0.0;
            e.delta_p_pa = 0.0;
            e.is_dead_end = false;
        }
    }

    std::vector<bool> in_backbone = active_edge;
    std::vector<int> dead_end_edges;
    bool pruned = true;
    while (pruned) {
        pruned = false;
        std::vector<int> deg(num_nodes, 0);
        std::vector<int> last_ei(num_nodes, -1);
        for (int ei = 0; ei < num_edges; ++ei) {
            if (!in_backbone[ei]) continue;
            deg[edges[ei].from_idx]++;
            deg[edges[ei].to_idx]++;
            last_ei[edges[ei].from_idx] = ei;
            last_ei[edges[ei].to_idx] = ei;
        }
        for (int ni = 0; ni < num_nodes; ++ni) {
            if (!nodes[ni].is_surface && deg[ni] == 1) {
                int ei = last_ei[ni];
                if (ei >= 0 && in_backbone[ei]) {
                    in_backbone[ei] = false;
                    dead_end_edges.push_back(ei);
                    pruned = true;
                }
            }
        }
    }

    for (int ei = 0; ei < num_edges; ++ei) {
        edges[ei].is_dead_end = active_edge[ei] && !in_backbone[ei];
    }

    // 2. Build unknown internal node list for Kirchhoff nodal-pressure solver
    int exh_top_idx = -1;
    std::vector<int> node_to_var(num_nodes, -1);
    std::vector<int> var_to_node;
    std::vector<bool> node_in_backbone(num_nodes, false);
    for (int ei = 0; ei < num_edges; ++ei) {
        if (in_backbone[ei]) {
            node_in_backbone[edges[ei].from_idx] = true;
            node_in_backbone[edges[ei].to_idx] = true;
        }
    }

    for (int ni = 0; ni < num_nodes; ++ni) {
        if (!node_in_backbone[ni]) {
            nodes[ni].pressure_pa = 0.0;
            continue;
        }
        if (nodes[ni].is_surface) {
            if (nodes[ni].type == "EXHAUST") exh_top_idx = ni;
            nodes[ni].pressure_pa = 0.0;
        } else {
            node_to_var[ni] = static_cast<int>(var_to_node.size());
            var_to_node.push_back(ni);
        }
    }

    const int nvars = static_cast<int>(var_to_node.size());
    double fan_dp_pa = 0.0;

    // Helper: solve internal nodal pressures cleanly for a given exhaust collar suction pressure
    auto solve_network_for_suction = [&](double p_exh_collar) -> double {
        nodes[exh_top_idx].pressure_pa = p_exh_collar;

        // Warm-start with linear conductance solve so every branch starts with physically consistent sign
        {
            std::vector<std::vector<double>> L(nvars, std::vector<double>(nvars, 0.0));
            std::vector<double> rhs(nvars, 0.0);
            for (int ei = 0; ei < num_edges; ++ei) {
                if (!in_backbone[ei]) continue;
                const auto& e = edges[ei];
                int u = e.from_idx, v = e.to_idx;
                double g = 1.0 / std::sqrt(std::max(1e-5, e.resistance));
                double dy = nodes[v].pos.y - nodes[u].pos.y;
                double nvp = (dy > 1.0) ? (0.28 * dy) : 0.0;

                int vu = node_to_var[u];
                int vv = node_to_var[v];
                if (vu >= 0) {
                    L[vu][vu] += g;
                    if (vv >= 0) L[vu][vv] -= g;
                    else rhs[vu] += g * nodes[v].pressure_pa;
                    rhs[vu] -= g * nvp;
                }
                if (vv >= 0) {
                    L[vv][vv] += g;
                    if (vu >= 0) L[vv][vu] -= g;
                    else rhs[vv] += g * nodes[u].pressure_pa;
                    rhs[vv] += g * nvp;
                }
            }
            for (int i = 0; i < nvars; ++i) L[i][i] += 1e-9;
            if (solve_linear_system(L, rhs)) {
                for (int i = 0; i < nvars; ++i) nodes[var_to_node[i]].pressure_pa = rhs[i];
            }
        }

        // Exact damped Newton-Raphson with backtracking line search on quadratic Atkinson law
        auto eval_residual = [&](std::vector<double>& F) -> double {
            std::fill(F.begin(), F.end(), 0.0);
            for (int ei = 0; ei < num_edges; ++ei) {
                if (!in_backbone[ei]) continue;
                const auto& e = edges[ei];
                int u = e.from_idx, v = e.to_idx;
                double r = std::max(1e-5, e.resistance);
                double dy = nodes[v].pos.y - nodes[u].pos.y;
                double nvp = (dy > 1.0) ? (0.28 * dy) : 0.0;
                double dp = nodes[u].pressure_pa - nodes[v].pressure_pa + nvp;
                double eps = 1e-4 * r;
                double q = dp / std::sqrt(r * std::fabs(dp) + eps);
                int vu = node_to_var[u], vv = node_to_var[v];
                if (vu >= 0) F[vu] += q;
                if (vv >= 0) F[vv] -= q;
            }
            double n2 = 0.0;
            for (double x : F) n2 += x * x;
            return n2;
        };

        std::vector<double> F(nvars, 0.0);
        for (int iter = 0; iter < 40; ++iter) {
            double err2 = eval_residual(F);
            double max_imb = 0.0;
            for (double f : F) max_imb = std::max(max_imb, std::fabs(f));
            if (max_imb < 1e-6) break;

            std::vector<std::vector<double>> J(nvars, std::vector<double>(nvars, 0.0));
            for (int ei = 0; ei < num_edges; ++ei) {
                if (!in_backbone[ei]) continue;
                const auto& e = edges[ei];
                int u = e.from_idx, v = e.to_idx;
                double r = std::max(1e-5, e.resistance);
                double dy = nodes[v].pos.y - nodes[u].pos.y;
                double nvp = (dy > 1.0) ? (0.28 * dy) : 0.0;
                double dp = nodes[u].pressure_pa - nodes[v].pressure_pa + nvp;
                double eps = 1e-4 * r;
                double denom = std::sqrt(r * std::fabs(dp) + eps);
                double dq_ddp = (0.5 * r * std::fabs(dp) + eps) / (denom * denom * denom);

                int vu = node_to_var[u], vv = node_to_var[v];
                if (vu >= 0) {
                    J[vu][vu] += dq_ddp;
                    if (vv >= 0) J[vu][vv] -= dq_ddp;
                }
                if (vv >= 0) {
                    J[vv][vv] += dq_ddp;
                    if (vu >= 0) J[vv][vu] -= dq_ddp;
                }
            }
            std::vector<double> delta(nvars);
            for (int i = 0; i < nvars; ++i) {
                delta[i] = -F[i];
                J[i][i] += 1e-9;
            }
            if (!solve_linear_system(J, delta)) break;

            std::vector<double> p_saved(nvars);
            for (int i = 0; i < nvars; ++i) p_saved[i] = nodes[var_to_node[i]].pressure_pa;

            double alpha = 1.0;
            bool accepted = false;
            for (int ls = 0; ls < 8; ++ls) {
                for (int i = 0; i < nvars; ++i) {
                    nodes[var_to_node[i]].pressure_pa = p_saved[i] + alpha * delta[i];
                }
                double new_err2 = eval_residual(F);
                if (new_err2 <= err2) {
                    accepted = true;
                    break;
                }
                alpha *= 0.5;
            }
            if (!accepted) {
                for (int i = 0; i < nvars; ++i) nodes[var_to_node[i]].pressure_pa = p_saved[i];
                break;
            }
        }

        // Compute total exhaust flow reaching exh_top_idx
        double q_exh = 0.0;
        for (int ei = 0; ei < num_edges; ++ei) {
            if (!in_backbone[ei]) continue;
            const auto& e = edges[ei];
            double r = std::max(1e-5, e.resistance);
            double dy = nodes[e.to_idx].pos.y - nodes[e.from_idx].pos.y;
            double nvp = (dy > 1.0) ? (0.28 * dy) : 0.0;
            double dp = nodes[e.from_idx].pressure_pa - nodes[e.to_idx].pressure_pa + nvp;
            double q = dp / std::sqrt(r * std::fabs(dp) + 1e-4 * r);
            if (e.to_idx == exh_top_idx) q_exh += q;
            if (e.from_idx == exh_top_idx) q_exh -= q;
        }
        return q_exh;
    };

    // 3. Monotonic Bisection for the exact Main Fan <-> Mine Resistance Operating Point
    if (nvars > 0 && exh_top_idx >= 0) {
        if (main_fan_ok) {
            double shutoff_dp = 2800.0 * main_rpm * main_rpm;
            double lo = 10.0;
            double hi = shutoff_dp;
            for (int b = 0; b < 18; ++b) {
                double mid = 0.5 * (lo + hi);
                double q_mine = solve_network_for_suction(-mid);
                double q_eff = std::max(0.0, q_mine) / main_rpm;
                double p_fan = std::max(0.0, (2800.0 - 0.14 * q_eff * q_eff) * main_rpm * main_rpm);
                if (p_fan > mid) lo = mid;
                else hi = mid;
            }
            fan_dp_pa = 0.5 * (lo + hi);
            solve_network_for_suction(-fan_dp_pa);
        } else {
            fan_dp_pa = 12.0; // Minimal natural draft when main fan failed
            solve_network_for_suction(-fan_dp_pa);
        }
    }

    // Record exact backbone airway flows & verify Kirchhoff conservation
    std::vector<double> node_imbalance(num_nodes, 0.0);
    for (int ei = 0; ei < num_edges; ++ei) {
        if (!in_backbone[ei]) continue;
        auto& e = edges[ei];
        double r = std::max(1e-5, e.resistance);
        double dy = nodes[e.to_idx].pos.y - nodes[e.from_idx].pos.y;
        double nvp = (dy > 1.0) ? (0.28 * dy) : 0.0;
        double dp = nodes[e.from_idx].pressure_pa - nodes[e.to_idx].pressure_pa + nvp;
        double q = dp / std::sqrt(r * std::fabs(dp) + 1e-4 * r);

        e.airflow_m3s = q;
        e.delta_p_pa = dp;
        e.velocity_ms = std::fabs(q) / std::max(1.0, e.area);

        node_imbalance[e.from_idx] -= q;
        node_imbalance[e.to_idx] += q;

        if (nodes[e.from_idx].is_surface && nodes[e.from_idx].type != "EXHAUST") {
            summary.total_intake_m3s += std::max(0.0, q);
        } else if (nodes[e.to_idx].is_surface && nodes[e.to_idx].type != "EXHAUST") {
            summary.total_intake_m3s += std::max(0.0, -q);
        }
        if (nodes[e.to_idx].is_surface && nodes[e.to_idx].type == "EXHAUST") {
            summary.total_exhaust_m3s += std::max(0.0, q);
        } else if (nodes[e.from_idx].is_surface && nodes[e.from_idx].type == "EXHAUST") {
            summary.total_exhaust_m3s += std::max(0.0, -q);
        }
    }

    for (int ni = 0; ni < num_nodes; ++ni) {
        if (node_in_backbone[ni] && !nodes[ni].is_surface) {
            summary.kirchhoff_max_imbalance_m3s = std::max(
                summary.kirchhoff_max_imbalance_m3s,
                std::fabs(node_imbalance[ni]));
        }
    }

    summary.main_fan_dp_pa = fan_dp_pa;
    summary.main_fan_power_kw = main_fan_ok
        ? (summary.total_exhaust_m3s * fan_dp_pa) / (1000.0 * 0.72)
        : 0.0;

    // 4. Dead-end auxiliary duct airflow calculation
    std::vector<double> node_inflow_sum(num_nodes, 0.0);
    for (int ei = 0; ei < num_edges; ++ei) {
        if (!in_backbone[ei]) continue;
        const auto& e = edges[ei];
        if (e.airflow_m3s >= 0.0) node_inflow_sum[e.to_idx] += e.airflow_m3s;
        else node_inflow_sum[e.from_idx] += -e.airflow_m3s;
    }

    for (int ei : dead_end_edges) {
        auto& e = edges[ei];
        int parent = node_in_backbone[e.from_idx] ? e.from_idx : e.to_idx;
        double parent_supply = node_inflow_sum[parent];
        double active_len = std::max(4.0, e.length * e.progress);

        double aux_rpm = 0.0;
        if (!e.aux_fan_id.empty()) {
            auto it = aux_fans.find(e.aux_fan_id);
            if (it != aux_fans.end() && it->second->status == EquipStatus::OPERATING) {
                aux_rpm = it->second->rpm_ratio;
            }
        } else {
            aux_rpm = main_fan_ok ? 0.92 : 0.0;
        }

        double q_aux = 0.0;
        if (aux_rpm > 0.05 && parent_supply > 4.0) {
            double duct_q = aux_rpm * (19.5 / std::sqrt(1.0 + 0.008 * active_len));
            q_aux = std::min(duct_q, parent_supply * 0.78);
        } else {
            q_aux = std::min(1.5, parent_supply * 0.05);
        }

        e.airflow_m3s = (parent == e.from_idx) ? q_aux : -q_aux;
        e.velocity_ms = q_aux / std::max(1.0, e.area);
        e.delta_p_pa = aux_rpm > 0.05 ? (180.0 * aux_rpm * aux_rpm) : 5.0;
    }

    // 5. Compute diesel heat & gas source per edge from active equipment
    std::vector<double> edge_diesel_kw(num_edges, 0.0);
    std::unordered_map<std::string, int> edge_lookup;
    for (int ei = 0; ei < num_edges; ++ei) edge_lookup[edges[ei].id] = ei;

    for (const auto& eq : equipment) {
        if (eq.status != EquipStatus::OPERATING && eq.status != EquipStatus::TRAVELLING) continue;
        if (eq.diesel_kw <= 1.0) continue;
        if (!eq.assigned_edge_id.empty()) {
            auto it = edge_lookup.find(eq.assigned_edge_id);
            if (it != edge_lookup.end()) {
                edge_diesel_kw[it->second] += eq.diesel_kw * 0.45;
            }
        }
        if (eq.type == EquipType::TRUCK && eq.route_seg_idx + 1 < eq.route_nodes.size()) {
            int na = eq.route_nodes[eq.route_seg_idx];
            int nb = eq.route_nodes[eq.route_seg_idx + 1];
            for (int ei = 0; ei < num_edges; ++ei) {
                if ((edges[ei].from_idx == na && edges[ei].to_idx == nb) ||
                    (edges[ei].from_idx == nb && edges[ei].to_idx == na)) {
                    edge_diesel_kw[ei] += eq.diesel_kw * 0.6;
                    break;
                }
            }
        }
    }

    // 6. Gas advection-dilution & thermal/psychrometric update
    const double fume_decay = std::exp(-dt_s / 45.0);
    for (auto& e : edges) {
        e.blast_co_source_m3s *= fume_decay;
        e.blast_no2_source_m3s *= fume_decay;
        if (e.blast_co_source_m3s < 1e-8) e.blast_co_source_m3s = 0.0;
        if (e.blast_no2_source_m3s < 1e-9) e.blast_no2_source_m3s = 0.0;
    }

    for (auto& n : nodes) {
        if (n.is_surface && n.type != "EXHAUST") {
            n.temp_c = 18.0;
            n.rh_pct = 55.0;
            n.wet_bulb_c = stull_wet_bulb(n.temp_c, n.rh_pct);
            n.o2_pct = 20.9;
            n.ch4_pct = 0.0;
            n.co_ppm = 0.0;
            n.no2_ppm = 0.0;
        }
    }

    for (int sweep = 0; sweep < 5; ++sweep) {
        for (int ei = 0; ei < num_edges; ++ei) {
            if (!active_edge[ei]) continue;
            auto& e = edges[ei];
            int in_node = (e.airflow_m3s >= 0.0) ? e.from_idx : e.to_idx;
            int out_node = (e.airflow_m3s >= 0.0) ? e.to_idx : e.from_idx;
            double q = std::max(0.35, std::fabs(e.airflow_m3s));

            const auto& nin = nodes[in_node];
            double active_len = std::max(4.0, e.length * e.progress);
            double vol = std::max(25.0, e.area * active_len);

            // Tier-4 underground diesel emission rates (~2.8e-7 m3/s CO per kW, ~2.2e-8 m3/s NO2 per kW)
            double diesel_co = edge_diesel_kw[ei] * 2.8e-7;
            double diesel_no2 = edge_diesel_kw[ei] * 2.2e-8;
            double total_co_src = diesel_co + e.blast_co_source_m3s;
            double total_no2_src = diesel_no2 + e.blast_no2_source_m3s;
            double ch4_src = e.ch4_emission_rate * (active_len / 20.0);

            double target_co_ppm = nin.co_ppm + (total_co_src / q) * 1e6;
            double target_no2_ppm = nin.no2_ppm + (total_no2_src / q) * 1e6;
            double target_ch4_pct = nin.ch4_pct + (ch4_src / q) * 100.0;
            double target_o2_pct = std::max(15.0, nin.o2_pct - (target_ch4_pct * 0.25) - (edge_diesel_kw[ei] * 0.0002 / q));

            double dy_drop = std::max(0.0, nodes[in_node].pos.y - nodes[out_node].pos.y);
            double auto_comp_c = 0.0098 * dy_drop;
            double wall_area = e.perimeter * active_len;
            double h_wall = 0.008;
            double air_heat_cap = 1.2 * 1.005 * q;
            double rock_heat_kw = h_wall * wall_area * std::max(0.0, e.rock_temp_c - nin.temp_c);
            double diesel_heat_kw = edge_diesel_kw[ei] * 0.24;
            double target_temp = std::min(44.0, nin.temp_c + auto_comp_c + (rock_heat_kw + diesel_heat_kw) / std::max(6.0, air_heat_cap));

            double target_rh = std::min(88.0, nin.rh_pct + (active_len * 0.06) + (edge_diesel_kw[ei] > 1.0 ? 1.5 : 0.0));
            double target_wb = stull_wet_bulb(target_temp, target_rh);

            if (sweep == 4) {
                double alpha = std::clamp((dt_s * q) / vol, 0.14, 0.92);
                e.co_ppm += alpha * (target_co_ppm - e.co_ppm);
                e.no2_ppm += alpha * (target_no2_ppm - e.no2_ppm);
                e.ch4_pct += alpha * (target_ch4_pct - e.ch4_pct);
                e.o2_pct += alpha * (target_o2_pct - e.o2_pct);
                e.temp_c += alpha * (target_temp - e.temp_c);
                e.rh_pct += alpha * (target_rh - e.rh_pct);
                e.wet_bulb_c = stull_wet_bulb(e.temp_c, e.rh_pct);
            } else {
                e.co_ppm = target_co_ppm;
                e.no2_ppm = target_no2_ppm;
                e.ch4_pct = target_ch4_pct;
                e.o2_pct = target_o2_pct;
                e.temp_c = target_temp;
                e.rh_pct = target_rh;
                e.wet_bulb_c = target_wb;
            }
        }

        for (int ni = 0; ni < num_nodes; ++ni) {
            if (nodes[ni].is_surface && nodes[ni].type != "EXHAUST") continue;
            double q_in_sum = 0.0;
            double w_temp = 0.0, w_rh = 0.0, w_o2 = 0.0, w_ch4 = 0.0, w_co = 0.0, w_no2 = 0.0;
            for (int ei = 0; ei < num_edges; ++ei) {
                if (!in_backbone[ei]) continue;
                const auto& e = edges[ei];
                bool enters_ni = (e.airflow_m3s >= 0.0 && e.to_idx == ni) || (e.airflow_m3s < 0.0 && e.from_idx == ni);
                if (!enters_ni) continue;
                double q = std::fabs(e.airflow_m3s);
                if (q < 1e-4) continue;
                q_in_sum += q;
                w_temp += q * e.temp_c;
                w_rh += q * e.rh_pct;
                w_o2 += q * e.o2_pct;
                w_ch4 += q * e.ch4_pct;
                w_co += q * e.co_ppm;
                w_no2 += q * e.no2_ppm;
            }
            if (q_in_sum > 1e-4) {
                nodes[ni].temp_c = w_temp / q_in_sum;
                nodes[ni].rh_pct = w_rh / q_in_sum;
                nodes[ni].wet_bulb_c = stull_wet_bulb(nodes[ni].temp_c, nodes[ni].rh_pct);
                nodes[ni].o2_pct = w_o2 / q_in_sum;
                nodes[ni].ch4_pct = w_ch4 / q_in_sum;
                nodes[ni].co_ppm = w_co / q_in_sum;
                nodes[ni].no2_ppm = w_no2 / q_in_sum;
            }
        }
    }

    // 7. Check Regulatory Safety Limits & Set Heading Vent Interlocks
    double min_vel = 99.0;
    for (int ei = 0; ei < num_edges; ++ei) {
        if (!active_edge[ei]) {
            edges[ei].vent_ok = true;
            edges[ei].vent_hold_reason.clear();
            continue;
        }
        auto& e = edges[ei];
        e.vent_ok = true;
        e.vent_hold_reason.clear();

        if (e.velocity_ms < MIN_FACE_VELOCITY_MS) {
            e.vent_ok = false;
            e.vent_hold_reason = "Low Air Velocity (" + std::to_string(e.velocity_ms).substr(0, 4) + " m/s < 0.45)";
        }
        if (e.co_ppm > MAX_CO_PPM) {
            e.vent_ok = false;
            e.vent_hold_reason = "High CO (" + std::to_string(static_cast<int>(e.co_ppm)) + " ppm > 25)";
        }
        if (e.no2_ppm > MAX_NO2_PPM) {
            e.vent_ok = false;
            e.vent_hold_reason = "High NO2 (" + std::to_string(e.no2_ppm).substr(0, 4) + " ppm > 3.0)";
        }
        if (e.ch4_pct > MAX_CH4_PCT) {
            e.vent_ok = false;
            e.vent_hold_reason = "High CH4 (" + std::to_string(e.ch4_pct).substr(0, 4) + "% > 1.0%)";
        }
        if (e.o2_pct < MIN_O2_PCT) {
            e.vent_ok = false;
            e.vent_hold_reason = "Low O2 (" + std::to_string(e.o2_pct).substr(0, 4) + "% < 19.5%)";
        }
        if (e.wet_bulb_c > MAX_WET_BULB_C) {
            e.vent_ok = false;
            e.vent_hold_reason = "Heat Stress WB (" + std::to_string(e.wet_bulb_c).substr(0, 4) + " C > 28.5)";
        }

        summary.max_co_ppm = std::max(summary.max_co_ppm, e.co_ppm);
        summary.max_ch4_pct = std::max(summary.max_ch4_pct, e.ch4_pct);
        summary.max_no2_ppm = std::max(summary.max_no2_ppm, e.no2_ppm);
        summary.max_wet_bulb_c = std::max(summary.max_wet_bulb_c, e.wet_bulb_c);
        summary.min_o2_pct = std::min(summary.min_o2_pct, e.o2_pct);
        min_vel = std::min(min_vel, e.velocity_ms);

        if (!e.vent_ok) {
            summary.alerts_active++;
            summary.alert_reasons.push_back(e.id + ": " + e.vent_hold_reason);
        }
    }
    summary.min_face_vel_ms = (min_vel > 90.0) ? 0.0 : min_vel;

    return summary;
}

JsonValue VentilationSolver::summary_json(const VentSummary& s) const {
    JsonValue j = JsonValue::object();
    j["total_intake_m3s"] = s.total_intake_m3s;
    j["total_exhaust_m3s"] = s.total_exhaust_m3s;
    j["main_fan_dp_pa"] = s.main_fan_dp_pa;
    j["main_fan_power_kw"] = s.main_fan_power_kw;
    j["max_co_ppm"] = s.max_co_ppm;
    j["max_ch4_pct"] = s.max_ch4_pct;
    j["max_no2_ppm"] = s.max_no2_ppm;
    j["max_wet_bulb_c"] = s.max_wet_bulb_c;
    j["min_o2_pct"] = s.min_o2_pct;
    j["min_face_vel_ms"] = s.min_face_vel_ms;
    j["kirchhoff_max_imbalance_m3s"] = s.kirchhoff_max_imbalance_m3s;
    j["alerts_active"] = s.alerts_active;
    JsonValue alerts = JsonValue::array();
    for (const auto& r : s.alert_reasons) alerts.push_back(r);
    j["alert_reasons"] = std::move(alerts);
    JsonValue limits = JsonValue::object();
    limits["min_velocity_ms"] = MIN_FACE_VELOCITY_MS;
    limits["max_co_ppm"] = MAX_CO_PPM;
    limits["max_no2_ppm"] = MAX_NO2_PPM;
    limits["max_ch4_pct"] = MAX_CH4_PCT;
    limits["min_o2_pct"] = MIN_O2_PCT;
    limits["max_wet_bulb_c"] = MAX_WET_BULB_C;
    j["limits"] = std::move(limits);
    return j;
}

} // namespace mine
