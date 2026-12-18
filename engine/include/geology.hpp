#pragma once

#include "json.hpp"
#include "types.hpp"
#include <string>
#include <vector>

namespace mine {

class GeologyModel {
public:
    bool load_block_model_csv(const std::string& path);
    bool load_drillholes_csv(const std::string& path);

    ExtractionResult excavate_segment(
        const Vec3& from,
        const Vec3& to,
        double width,
        double height,
        double prev_progress,
        double new_progress,
        bool is_ore_stope);

    ExtractionResult excavate_stope_ring(const Vec3& center, double radius_m, double target_vol_m3);

    ExtractionResult query_segment_rock(const Vec3& from, const Vec3& to, double radius_m = 6.0) const;

    JsonValue summary_json() const;
    JsonValue blocks_json(bool mineralized_or_mined_only = false) const;
    JsonValue drillholes_json() const;
    bool export_blocks_csv(const std::string& path) const;

    const std::vector<Block>& blocks() const { return blocks_; }
    const std::vector<DrillholeSample>& drillholes() const { return drillholes_; }

    double cutoff_cu_eq_pct() const { return cutoff_cu_eq_pct_; }
    void set_cutoff_cu_eq_pct(double c) { cutoff_cu_eq_pct_ = c; }

    double mined_ore_tonnes() const { return mined_ore_tonnes_; }
    double mined_waste_tonnes() const { return mined_waste_tonnes_; }
    double mined_cu_tonnes() const { return mined_cu_tonnes_; }
    double mined_au_oz() const { return mined_au_oz_; }

private:
    std::vector<Block> blocks_;
    std::vector<DrillholeSample> drillholes_;

    int nx_ = 24;
    int ny_ = 16;
    int nz_ = 18;
    double block_size_ = 8.0;
    double origin_x_ = 0.0;
    double origin_y_ = -128.0;
    double origin_z_ = 0.0;
    double cutoff_cu_eq_pct_ = 0.85;

    double total_initial_ore_tonnes_ = 0.0;
    double total_initial_cu_tonnes_ = 0.0;
    double total_initial_au_oz_ = 0.0;
    double mined_ore_tonnes_ = 0.0;
    double mined_waste_tonnes_ = 0.0;
    double mined_cu_tonnes_ = 0.0;
    double mined_au_oz_ = 0.0;

    static double point_to_segment_dist(const Vec3& p, const Vec3& a, const Vec3& b);
    ExtractionResult extract_from_candidates(
        const std::vector<std::pair<double, int>>& candidates,
        double target_vol_m3);
};

} // namespace mine
