#pragma once

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iomanip>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace mine {

class JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue>;

class JsonValue {
public:
    using Variant = std::variant<std::nullptr_t, bool, double, std::string, JsonArray, JsonObject>;

    JsonValue() : data_(nullptr) {}
    JsonValue(std::nullptr_t) : data_(nullptr) {}
    JsonValue(bool b) : data_(b) {}
    JsonValue(int i) : data_(static_cast<double>(i)) {}
    JsonValue(int64_t i) : data_(static_cast<double>(i)) {}
    JsonValue(size_t i) : data_(static_cast<double>(i)) {}
    JsonValue(double d) : data_(std::isfinite(d) ? d : 0.0) {}
    JsonValue(const char* s) : data_(std::string(s ? s : "")) {}
    JsonValue(std::string s) : data_(std::move(s)) {}
    JsonValue(JsonArray a) : data_(std::move(a)) {}
    JsonValue(JsonObject o) : data_(std::move(o)) {}

    static JsonValue array() { return JsonValue(JsonArray{}); }
    static JsonValue object() { return JsonValue(JsonObject{}); }

    bool is_null() const { return std::holds_alternative<std::nullptr_t>(data_); }
    bool is_bool() const { return std::holds_alternative<bool>(data_); }
    bool is_number() const { return std::holds_alternative<double>(data_); }
    bool is_string() const { return std::holds_alternative<std::string>(data_); }
    bool is_array() const { return std::holds_alternative<JsonArray>(data_); }
    bool is_object() const { return std::holds_alternative<JsonObject>(data_); }

    bool as_bool(bool def = false) const {
        return is_bool() ? std::get<bool>(data_) : def;
    }
    double as_double(double def = 0.0) const {
        return is_number() ? std::get<double>(data_) : def;
    }
    int as_int(int def = 0) const {
        return is_number() ? static_cast<int>(std::llround(std::get<double>(data_))) : def;
    }
    const std::string& as_string() const {
        static const std::string empty;
        return is_string() ? std::get<std::string>(data_) : empty;
    }
    const JsonArray& as_array() const {
        static const JsonArray empty;
        return is_array() ? std::get<JsonArray>(data_) : empty;
    }
    JsonArray& as_array_mut() {
        if (!is_array()) data_ = JsonArray{};
        return std::get<JsonArray>(data_);
    }
    const JsonObject& as_object() const {
        static const JsonObject empty;
        return is_object() ? std::get<JsonObject>(data_) : empty;
    }
    JsonObject& as_object_mut() {
        if (!is_object()) data_ = JsonObject{};
        return std::get<JsonObject>(data_);
    }

    bool has(const std::string& key) const {
        if (!is_object()) return false;
        const auto& obj = std::get<JsonObject>(data_);
        return obj.find(key) != obj.end();
    }

    const JsonValue& get(const std::string& key) const {
        static const JsonValue null_val;
        if (!is_object()) return null_val;
        const auto& obj = std::get<JsonObject>(data_);
        auto it = obj.find(key);
        return it != obj.end() ? it->second : null_val;
    }

    JsonValue& operator[](const std::string& key) {
        return as_object_mut()[key];
    }

    void push_back(JsonValue v) {
        as_array_mut().push_back(std::move(v));
    }

    static std::string escape_str(const std::string& s) {
        std::string out;
        out.reserve(s.size() + 8);
        out.push_back('"');
        for (unsigned char c : s) {
            switch (c) {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\b': out += "\\b"; break;
                case '\f': out += "\\f"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20) {
                        char buf[8];
                        std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                        out += buf;
                    } else {
                        out.push_back(static_cast<char>(c));
                    }
            }
        }
        out.push_back('"');
        return out;
    }

    void dump_to(std::string& out) const {
        if (is_null()) {
            out += "null";
        } else if (is_bool()) {
            out += as_bool() ? "true" : "false";
        } else if (is_number()) {
            double v = as_double();
            if (!std::isfinite(v)) {
                out += "0";
            } else if (std::fabs(v - std::llround(v)) < 1e-9 && std::fabs(v) < 1e14) {
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(std::llround(v)));
                out += buf;
            } else {
                char buf[48];
                std::snprintf(buf, sizeof(buf), "%.6g", v);
                out += buf;
            }
        } else if (is_string()) {
            out += escape_str(as_string());
        } else if (is_array()) {
            out.push_back('[');
            const auto& arr = as_array();
            for (size_t i = 0; i < arr.size(); ++i) {
                if (i > 0) out.push_back(',');
                arr[i].dump_to(out);
            }
            out.push_back(']');
        } else if (is_object()) {
            out.push_back('{');
            const auto& obj = as_object();
            bool first = true;
            for (const auto& [k, v] : obj) {
                if (!first) out.push_back(',');
                first = false;
                out += escape_str(k);
                out.push_back(':');
                v.dump_to(out);
            }
            out.push_back('}');
        }
    }

    std::string dump() const {
        std::string out;
        out.reserve(256);
        dump_to(out);
        return out;
    }

    static JsonValue parse(const std::string& input) {
        size_t pos = 0;
        JsonValue val = parse_value(input, pos);
        skip_ws(input, pos);
        return val;
    }

private:
    Variant data_;

    static void skip_ws(const std::string& s, size_t& pos) {
        while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) {
            ++pos;
        }
    }

    static JsonValue parse_value(const std::string& s, size_t& pos) {
        skip_ws(s, pos);
        if (pos >= s.size()) throw std::runtime_error("Unexpected end of JSON");
        char c = s[pos];
        if (c == '{') return parse_object(s, pos);
        if (c == '[') return parse_array(s, pos);
        if (c == '"') return JsonValue(parse_string(s, pos));
        if (c == 't') {
            if (s.compare(pos, 4, "true") == 0) { pos += 4; return JsonValue(true); }
            throw std::runtime_error("Invalid token in JSON");
        }
        if (c == 'f') {
            if (s.compare(pos, 5, "false") == 0) { pos += 5; return JsonValue(false); }
            throw std::runtime_error("Invalid token in JSON");
        }
        if (c == 'n') {
            if (s.compare(pos, 4, "null") == 0) { pos += 4; return JsonValue(nullptr); }
            throw std::runtime_error("Invalid token in JSON");
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return parse_number(s, pos);
        }
        throw std::runtime_error("Unexpected character in JSON");
    }

    static std::string parse_string(const std::string& s, size_t& pos) {
        if (s[pos] != '"') throw std::runtime_error("Expected quote");
        ++pos;
        std::string out;
        while (pos < s.size()) {
            char c = s[pos++];
            if (c == '"') return out;
            if (c == '\\') {
                if (pos >= s.size()) throw std::runtime_error("Unterminated escape");
                char e = s[pos++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    default: out.push_back(e); break;
                }
            } else {
                out.push_back(c);
            }
        }
        throw std::runtime_error("Unterminated string");
    }

    static JsonValue parse_number(const std::string& s, size_t& pos) {
        size_t start = pos;
        if (s[pos] == '-') ++pos;
        while (pos < s.size() && (std::isdigit(static_cast<unsigned char>(s[pos])) ||
               s[pos] == '.' || s[pos] == 'e' || s[pos] == 'E' || s[pos] == '+' || s[pos] == '-')) {
            if ((s[pos] == '+' || s[pos] == '-') && s[pos - 1] != 'e' && s[pos - 1] != 'E') break;
            ++pos;
        }
        double val = std::stod(s.substr(start, pos - start));
        return JsonValue(val);
    }

    static JsonValue parse_array(const std::string& s, size_t& pos) {
        ++pos; // '['
        JsonArray arr;
        skip_ws(s, pos);
        if (pos < s.size() && s[pos] == ']') { ++pos; return JsonValue(std::move(arr)); }
        while (pos < s.size()) {
            arr.push_back(parse_value(s, pos));
            skip_ws(s, pos);
            if (pos < s.size() && s[pos] == ',') { ++pos; continue; }
            if (pos < s.size() && s[pos] == ']') { ++pos; return JsonValue(std::move(arr)); }
            throw std::runtime_error("Expected ',' or ']' in array");
        }
        throw std::runtime_error("Unterminated array");
    }

    static JsonValue parse_object(const std::string& s, size_t& pos) {
        ++pos; // '{'
        JsonObject obj;
        skip_ws(s, pos);
        if (pos < s.size() && s[pos] == '}') { ++pos; return JsonValue(std::move(obj)); }
        while (pos < s.size()) {
            skip_ws(s, pos);
            std::string key = parse_string(s, pos);
            skip_ws(s, pos);
            if (pos >= s.size() || s[pos] != ':') throw std::runtime_error("Expected ':'");
            ++pos;
            obj[key] = parse_value(s, pos);
            skip_ws(s, pos);
            if (pos < s.size() && s[pos] == ',') { ++pos; continue; }
            if (pos < s.size() && s[pos] == '}') { ++pos; return JsonValue(std::move(obj)); }
            throw std::runtime_error("Expected ',' or '}' in object");
        }
        throw std::runtime_error("Unterminated object");
    }
};

} // namespace mine
