#include "geology.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace mine {

namespace {

std::vector<std::string> split_csv_line(const std::string& line) {
    std::vector<std::string> cols;
    std::string cur;
    bool in_quotes = false;
    for (char c : line) {
        if (c == '"') {
            in_quotes = !in_quotes;
        } else if (c == ',' && !in_quotes) {
            cols.push_back(cur);
            cur.clear();
        } else if (c != '\r' && c != '\n') {
            cur.push_back(c);
        }
    }
    cols.push_back(cur);
    return cols;
}

} // namespace

bool GeologyModel::load_block_model_csv(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) return false;

    blocks_.clear();
    total_initial_ore_tonnes_ = 0.0;
    total_initial_cu_tonnes_ = 0.0;
    total_initial_au_oz_ = 0.0;
    mined_ore_tonnes_ = 0.0;
    mined_waste_tonnes_ = 0.0;
    mined_cu_tonnes_ = 0.0;
    mined_au_oz_ = 0.0;

    std::string header;
    if (!std::getline(in, header)) return false;

    std::string line;
    int max_ix = 0, max_iy = 0, max_iz = 0;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        auto cols = split_csv_line(line);
        if (cols.size() < 22) continue;

        Block b;
        b.id = std::stoi(cols[0]);
        b.ix = std::stoi(cols[1]);
        b.iy = std::stoi(cols[2]);
        b.iz = std::stoi(cols[3]);
        b.x = std::stod(cols[4]);
        b.y = std::stod(cols[5]);
        b.z = std::stod(cols[6]);
        b.size = std::stod(cols[7]);
        b.cu_pct = std::stod(cols[8]);
        b.au_gpt = std::stod(cols[9]);
        b.cu_eq_pct = std::stod(cols[10]);
        b.s_pct = std::stod(cols[11]);
        b.rmr = std::stod(cols[12]);
        b.density = std::stod(cols[13]);
        b.bwi = std::stod(cols[14]);
        b.tonnage = std::stod(cols[15]);
        b.nsr_usd_t = std::stod(cols[16]);
        b.zone = cols[17];
        b.lithology = cols[18];
        b.rock_temp_c = std::stod(cols[19]);
        b.ch4_emission = std::stod(cols[20]);
        b.mined_frac = std::clamp(std::stod(cols[21]), 0.0, 1.0);

        max_ix = std::max(max_ix, b.ix);
        max_iy = std::max(max_iy, b.iy);
        max_iz = std::max(max_iz, b.iz);
        block_size_ = b.size;

        if (b.cu_eq_pct >= cutoff_cu_eq_pct_) {
            total_initial_ore_tonnes_ += b.tonnage;
            total_initial_cu_tonnes_ += b.tonnage * (b.cu_pct / 100.0);
            total_initial_au_oz_ += (b.tonnage * b.au_gpt) / 31.1035;
        }
        blocks_.push_back(std::move(b));
    }

    if (!blocks_.empty()) {
        nx_ = max_ix + 1;
        ny_ = max_iy + 1;
        nz_ = max_iz + 1;
    }
    return !blocks_.empty();
}

bool GeologyModel::load_drillholes_csv(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) return false;

    drillholes_.clear();
    std::string header;
    if (!std::getline(in, header)) return false;

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        auto cols = split_csv_line(line);
        if (cols.size() < 18) continue;
        DrillholeSample s;
        s.hole_id = cols[0];
        s.collar_x = std::stod(cols[1]);
        s.collar_y = std::stod(cols[2]);
        s.collar_z = std::stod(cols[3]);
        s.from_m = std::stod(cols[6]);
        s.to_m = std::stod(cols[7]);
        s.x = std::stod(cols[8]);
        s.y = std::stod(cols[9]);
        s.z = std::stod(cols[10]);
        s.cu_pct = std::stod(cols[11]);
        s.au_gpt = std::stod(cols[12]);
        s.rmr = std::stod(cols[14]);
        s.lithology = cols[17];
        drillholes_.push_back(std::move(s));
    }
    return !drillholes_.empty();
}

double GeologyModel::point_to_segment_dist(const Vec3& p, const Vec3& a, const Vec3& b) {
    Vec3 ab = b - a;
    double ab2 = ab.norm_sq();
    if (ab2 < 1e-9) return (p - a).norm();
    double t = std::clamp((p - a).dot(ab) / ab2, 0.0, 1.0);
    Vec3 proj = a + ab * t;
    return (p - proj).norm();
}

ExtractionResult GeologyModel::extract_from_candidates(
    const std::vector<std::pair<double, int>>& candidates,
    double target_vol_m3) {
    ExtractionResult res;
    if (candidates.empty() || target_vol_m3 <= 0.0) return res;

    // Sort closest first so excavation consumes intersecting blocks directly on the path
    auto sorted = candidates;
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });

    double remaining_vol = target_vol_m3;
    double sum_mass = 0.0;
    double sum_ore_mass = 0.0;
    double sum_waste_mass = 0.0;
    double sum_cu_mass = 0.0;
    double sum_au_g = 0.0;
    double sum_rmr = 0.0;
    double sum_bwi = 0.0;
    double sum_dens = 0.0;
    double sum_temp = 0.0;
    double sum_ch4 = 0.0;

    for (const auto& [dist, idx] : sorted) {
        if (remaining_vol <= 1e-6) break;
        Block& b = blocks_[idx];
        double block_vol = b.size * b.size * b.size;
        double avail_frac = std::max(0.0, 1.0 - b.mined_frac);
        if (avail_frac <= 1e-6) continue;

        double avail_vol = avail_frac * block_vol;
        double take_vol = std::min(remaining_vol, avail_vol);
        double delta_frac = take_vol / block_vol;
        b.mined_frac = std::min(1.0, b.mined_frac + delta_frac);
        remaining_vol -= take_vol;

        double mass = delta_frac * b.tonnage;
        sum_mass += mass;
        if (b.cu_eq_pct >= cutoff_cu_eq_pct_) {
            sum_ore_mass += mass;
            mined_ore_tonnes_ += mass;
        } else {
            sum_waste_mass += mass;
            mined_waste_tonnes_ += mass;
        }
        double cu_t = mass * (b.cu_pct / 100.0);
        double au_g = mass * b.au_gpt;
        mined_cu_tonnes_ += cu_t;
        mined_au_oz_ += au_g / 31.1035;

        sum_cu_mass += cu_t;
        sum_au_g += au_g;
        sum_rmr += mass * b.rmr;
        sum_bwi += mass * b.bwi;
        sum_dens += mass * b.density;
        sum_temp += mass * b.rock_temp_c;
        sum_ch4 += b.ch4_emission * delta_frac;
        res.blocks_touched++;
    }

    if (sum_mass > 1e-6) {
        res.tonnage = sum_mass;
        res.ore_tonnage = sum_ore_mass;
        res.waste_tonnage = sum_waste_mass;
        res.cu_pct = (sum_cu_mass / sum_mass) * 100.0;
        res.au_gpt = sum_au_g / sum_mass;
        res.rmr = sum_rmr / sum_mass;
        res.bwi = sum_bwi / sum_mass;
        res.density = sum_dens / sum_mass;
        res.rock_temp_c = sum_temp / sum_mass;
        res.ch4_emission = sum_ch4;
    }
    return res;
}

ExtractionResult GeologyModel::excavate_segment(
    const Vec3& from,
    const Vec3& to,
    double width,
    double height,
    double prev_progress,
    double new_progress,
    bool is_ore_stope) {
    prev_progress = std::clamp(prev_progress, 0.0, 1.0);
    new_progress = std::clamp(new_progress, 0.0, 1.0);
    if (new_progress <= prev_progress + 1e-7) return {};

    Vec3 p0 = from + (to - from) * prev_progress;
    Vec3 p1 = from + (to - from) * new_progress;
    double adv_len = (p1 - p0).norm();
    if (adv_len < 1e-5) return {};

    double cross_area = width * height;
    double target_vol = cross_area * adv_len * (is_ore_stope ? 1.8 : 1.0);

    double pad = is_ore_stope ? 12.0 : 8.5;
    double min_x = std::min(p0.x, p1.x) - pad;
    double max_x = std::max(p0.x, p1.x) + pad;
    double min_y = std::min(p0.y, p1.y) - pad;
    double max_y = std::max(p0.y, p1.y) + pad;
    double min_z = std::min(p0.z, p1.z) - pad;
    double max_z = std::max(p0.z, p1.z) + pad;

    double radius = is_ore_stope ? 10.5 : 7.0;
    std::vector<std::pair<double, int>> candidates;
    for (int i = 0; i < static_cast<int>(blocks_.size()); ++i) {
        const Block& b = blocks_[i];
        if (b.mined_frac >= 0.999) continue;
        if (b.x < min_x || b.x > max_x || b.y < min_y || b.y > max_y || b.z < min_z || b.z > max_z) {
            continue;
        }
        double d = point_to_segment_dist({b.x, b.y, b.z}, p0, p1);
        if (d <= radius) {
            candidates.emplace_back(d, i);
        }
    }

    auto res = extract_from_candidates(candidates, target_vol);
    if (res.tonnage <= 1e-6) {
        // Above surface / collar air or outside grid fallback: use host rock properties cleanly
        res.tonnage = target_vol * 2.74;
        res.waste_tonnage = res.tonnage;
        res.density = 2.74;
        res.rmr = 72.0;
        res.bwi = 17.0;
        res.rock_temp_c = 19.0;
    }
    return res;
}

ExtractionResult GeologyModel::excavate_stope_ring(const Vec3& center, double radius_m, double target_vol_m3) {
    std::vector<std::pair<double, int>> candidates;
    for (int i = 0; i < static_cast<int>(blocks_.size()); ++i) {
        const Block& b = blocks_[i];
        if (b.mined_frac >= 0.999) continue;
        double d = (Vec3{b.x, b.y, b.z} - center).norm();
        if (d <= radius_m) {
            candidates.emplace_back(d, i);
        }
    }
    return extract_from_candidates(candidates, target_vol_m3);
}

ExtractionResult GeologyModel::query_segment_rock(const Vec3& from, const Vec3& to, double radius_m) const {
    ExtractionResult res;
    double sum_w = 0.0;
    double sum_rmr = 0.0;
    double sum_bwi = 0.0;
    double sum_temp = 0.0;
    double sum_ch4 = 0.0;
    double sum_cu = 0.0;
    double sum_au = 0.0;

    for (const auto& b : blocks_) {
        double d = point_to_segment_dist({b.x, b.y, b.z}, from, to);
        if (d <= radius_m) {
            double w = 1.0 / (1.0 + d * 0.25);
            sum_w += w;
            sum_rmr += w * b.rmr;
            sum_bwi += w * b.bwi;
            sum_temp += w * b.rock_temp_c;
            sum_ch4 += b.ch4_emission;
            sum_cu += w * b.cu_pct;
            sum_au += w * b.au_gpt;
            res.blocks_touched++;
        }
    }

    if (sum_w > 1e-6) {
        res.rmr = sum_rmr / sum_w;
        res.bwi = sum_bwi / sum_w;
        res.rock_temp_c = sum_temp / sum_w;
        res.ch4_emission = std::max(0.0001, sum_ch4 / std::max(1, res.blocks_touched));
        res.cu_pct = sum_cu / sum_w;
        res.au_gpt = sum_au / sum_w;
    } else {
        double depth = std::max(0.0, -0.5 * (from.y + to.y));
        res.rmr = 74.0;
        res.bwi = 17.0;
        res.rock_temp_c = 18.0 + 0.032 * depth;
        res.ch4_emission = 0.0001;
    }
    return res;
}

JsonValue GeologyModel::summary_json() const {
    int ore_blocks_rem = 0;
    int mined_blocks = 0;
    double rem_ore_t = 0.0;
    double rem_cu_t = 0.0;
    double rem_au_oz = 0.0;

    for (const auto& b : blocks_) {
        if (b.mined_frac >= 0.05) mined_blocks++;
        double rem_frac = std::max(0.0, 1.0 - b.mined_frac);
        if (b.cu_eq_pct >= cutoff_cu_eq_pct_ && rem_frac > 0.01) {
            ore_blocks_rem++;
            double t = b.tonnage * rem_frac;
            rem_ore_t += t;
            rem_cu_t += t * (b.cu_pct / 100.0);
            rem_au_oz += (t * b.au_gpt) / 31.1035;
        }
    }

    JsonValue j = JsonValue::object();
    JsonValue grid = JsonValue::object();
    grid["nx"] = nx_;
    grid["ny"] = ny_;
    grid["nz"] = nz_;
    grid["block_size"] = block_size_;
    JsonValue origin = JsonValue::array();
    origin.push_back(origin_x_);
    origin.push_back(origin_y_);
    origin.push_back(origin_z_);
    grid["origin"] = std::move(origin);

    j["grid"] = std::move(grid);
    j["cutoff_cu_eq_pct"] = cutoff_cu_eq_pct_;
    j["total_blocks"] = static_cast<int>(blocks_.size());
    j["ore_blocks_remaining"] = ore_blocks_rem;
    j["mined_blocks"] = mined_blocks;
    j["initial_ore_tonnes"] = total_initial_ore_tonnes_;
    j["remaining_ore_tonnes"] = rem_ore_t;
    j["remaining_cu_tonnes"] = rem_cu_t;
    j["remaining_au_oz"] = rem_au_oz;
    j["mined_ore_tonnes"] = mined_ore_tonnes_;
    j["mined_waste_tonnes"] = mined_waste_tonnes_;
    j["mined_cu_tonnes"] = mined_cu_tonnes_;
    j["mined_au_oz"] = mined_au_oz_;
    return j;
}

JsonValue GeologyModel::blocks_json(bool mineralized_or_mined_only) const {
    JsonValue arr = JsonValue::array();
    for (const auto& b : blocks_) {
        if (mineralized_or_mined_only && b.cu_eq_pct < 0.45 && b.mined_frac < 0.01) {
            continue;
        }
        JsonValue item = JsonValue::object();
        item["id"] = b.id;
        item["x"] = b.x;
        item["y"] = b.y;
        item["z"] = b.z;
        item["size"] = b.size;
        item["cu_pct"] = b.cu_pct;
        item["au_gpt"] = b.au_gpt;
        item["cu_eq_pct"] = b.cu_eq_pct;
        item["rmr"] = b.rmr;
        item["density"] = b.density;
        item["bwi"] = b.bwi;
        item["tonnage"] = b.tonnage;
        item["nsr_usd_t"] = b.nsr_usd_t;
        item["zone"] = b.zone;
        item["lithology"] = b.lithology;
        item["rock_temp_c"] = b.rock_temp_c;
        item["mined_frac"] = b.mined_frac;
        arr.push_back(std::move(item));
    }
    return arr;
}

JsonValue GeologyModel::drillholes_json() const {
    JsonValue arr = JsonValue::array();
    for (const auto& s : drillholes_) {
        JsonValue item = JsonValue::object();
        item["hole_id"] = s.hole_id;
        item["collar_x"] = s.collar_x;
        item["collar_y"] = s.collar_y;
        item["collar_z"] = s.collar_z;
        item["from_m"] = s.from_m;
        item["to_m"] = s.to_m;
        item["x"] = s.x;
        item["y"] = s.y;
        item["z"] = s.z;
        item["cu_pct"] = s.cu_pct;
        item["au_gpt"] = s.au_gpt;
        item["rmr"] = s.rmr;
        item["lithology"] = s.lithology;
        arr.push_back(std::move(item));
    }
    return arr;
}

bool GeologyModel::export_blocks_csv(const std::string& path) const {
    std::ofstream out(path);
    if (!out.is_open()) return false;
    out << "id,ix,iy,iz,x,y,z,size,cu_pct,au_gpt,cu_eq_pct,s_pct,rmr,density,bwi,tonnage,nsr_usd_t,zone,lithology,rock_temp_c,ch4_emission,mined_frac\n";
    for (const auto& b : blocks_) {
        out << b.id << ',' << b.ix << ',' << b.iy << ',' << b.iz << ','
            << b.x << ',' << b.y << ',' << b.z << ',' << b.size << ','
            << b.cu_pct << ',' << b.au_gpt << ',' << b.cu_eq_pct << ',' << b.s_pct << ','
            << b.rmr << ',' << b.density << ',' << b.bwi << ',' << b.tonnage << ','
            << b.nsr_usd_t << ",\"" << b.zone << "\",\"" << b.lithology << "\","
            << b.rock_temp_c << ',' << b.ch4_emission << ',' << b.mined_frac << '\n';
    }
    return true;
}

} // namespace mine
