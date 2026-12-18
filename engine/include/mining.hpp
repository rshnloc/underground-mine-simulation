#pragma once

#include "geology.hpp"
#include "json.hpp"
#include "types.hpp"
#include <string>
#include <vector>

namespace mine {

class MineOperations {
public:
    bool load_layout_json(const std::string& path, GeologyModel& geology);

    int find_node(const std::string& id) const;
    int find_edge(const std::string& id) const;

    bool is_node_reachable_for_vehicles(int target_node_idx) const;
    bool is_heading_ready_for_work(int edge_idx) const;
    std::vector<int> shortest_vehicle_path(int start_idx, int goal_idx) const;
    int nearest_loading_node_for_edge(int edge_idx) const;

    void execute_blast(int edge_idx, GeologyModel& geology, std::vector<ScheduleEvent>& events, double sim_time_s);
    bool prioritize_heading(const std::string& edge_id);
    bool manual_blast_heading(const std::string& edge_id, GeologyModel& geology, std::vector<ScheduleEvent>& events, double sim_time_s);

    std::vector<MineNode>& nodes() { return nodes_; }
    const std::vector<MineNode>& nodes() const { return nodes_; }
    std::vector<MineEdge>& edges() { return edges_; }
    const std::vector<MineEdge>& edges() const { return edges_; }

    JsonValue layout_json() const;

    static std::string support_from_rmr(double rmr);

private:
    std::vector<MineNode> nodes_;
    std::vector<MineEdge> edges_;

    void compute_kuz_ram(double rmr, double blast_vol_m3, double explosive_kg,
                         double& out_x50_mm, double& out_p80_mm) const;
};

} // namespace mine
