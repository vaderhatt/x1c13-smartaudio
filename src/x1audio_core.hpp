#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <pipewire/pipewire.h>
#include <spa/param/props.h>
#include <spa/pod/builder.h>
#include <spa/pod/iter.h>
#include <spa/pod/parser.h>
#include <spa/utils/dict.h>

namespace x1audio {

inline constexpr const char *NODE_NAME = "effect_input.X1C13_Audio";
inline constexpr const char *DEFAULT_SINK =
    "alsa_output.pci-0000_00_1f.3-platform-sof_sdw.HiFi__Speaker__sink";

enum class ParamKind { PeqGain, PeqFreq, CalfAmt, Width, MbcOut };

struct ControlDef {
    const char *key;
    const char *label;
    const char *unit;
    double min_val;
    double max_val;
    double step;
    ParamKind kind;
    const char *port1;
    const char *port2; // optional second channel port (for PEQ L/R)
};

inline constexpr std::array<ControlDef, 11> CONTROLS = {{
    {"sub",      "Sub / Chassis (135 Hz)", "dB",  -6.0,  16.0, 0.5, ParamKind::PeqGain, "gl_1", "gr_1"},
    {"bass",     "Bass Punch (210 Hz)",    "dB",  -6.0,  12.0, 0.5, ParamKind::PeqGain, "gl_2", "gr_2"},
    {"subharm",  "SmartBass Harmonics",    "dB",   0.0,  12.0, 0.5, ParamKind::CalfAmt, "bass:amount", nullptr},
    {"mud",      "Cavity Cut (480 Hz)",    "dB",  -8.0,   4.0, 0.5, ParamKind::PeqGain, "gl_3", "gr_3"},
    {"mids",     "Mids (1.6 kHz)",         "dB",  -8.0,   6.0, 0.5, ParamKind::PeqGain, "gl_4", "gr_4"},
    {"presence", "Presence (4.2 kHz)",     "dB",  -6.0,   8.0, 0.5, ParamKind::PeqGain, "gl_5", "gr_5"},
    {"air",      "Air Shelf (7.5 kHz+)",   "dB",  -6.0,  14.0, 0.5, ParamKind::PeqGain, "gl_6", "gr_6"},
    {"sparkle",  "Air Sparkle (Exciter)",  "dB",   0.0,  10.0, 0.5, ParamKind::CalfAmt, "exciter:amount", nullptr},
    {"width",    "Stereo Width",           "%",    0.0,  60.0, 5.0, ParamKind::Width,   "stereo:stereo_base", nullptr},
    {"loudness", "Preamp / Headroom",      "dB", -12.0,   6.0, 0.5, ParamKind::MbcOut,  "mbc:g_out", nullptr},
    {"hpf",      "Sub-Sonic HPF Cutoff",   "Hz",  50.0, 110.0, 2.0, ParamKind::PeqFreq, "fl_0", "fr_0"},
}};

struct PresetDef {
    const char *key;
    const char *label;
    std::array<double, 11> values;
};

inline constexpr std::array<PresetDef, 5> PRESETS = {{
    {"music",   "Music",    { 9.0, 3.0, 4.0, -2.5, -1.5, 3.0, 6.0, 6.0, 10.0, -3.0, 65.0}},
    {"chassis", "Chassis+", {13.0, 4.0, 5.5, -3.0, -2.0, 2.5, 7.0, 3.0, 30.0, -4.5, 58.0}},
    {"movie",   "Movie",    {10.5, 3.5, 5.0, -2.0,  0.0, 3.5, 6.0, 3.0, 45.0, -3.5, 62.0}},
    {"voice",   "Voice",    { 2.0, 1.0, 0.0, -3.5,  1.5, 4.0, 3.0, 1.0, 10.0, -1.0, 90.0}},
    {"flat",    "Flat",     { 0.0, 0.0, 0.0,  0.0,  0.0, 0.0, 0.0, 0.0,  0.0,  0.0, 80.0}},
}};

struct State {
    std::array<double, 11> values = PRESETS[0].values;
    bool bypassed = false;
};

inline double db_to_lin(double db) { return std::pow(10.0, db / 20.0); }
inline double lin_to_db(double lin) { return 20.0 * std::log10(std::max(lin, 1e-6)); }

inline double round_2(double v) { return std::round(v * 100.0) / 100.0; }

inline int find_control_index(const std::string &key) {
    for (size_t i = 0; i < CONTROLS.size(); ++i) {
        if (key == CONTROLS[i].key) return static_cast<int>(i);
    }
    return -1;
}

inline int find_preset_index(const std::string &key) {
    for (size_t i = 0; i < PRESETS.size(); ++i) {
        if (key == PRESETS[i].key) return static_cast<int>(i);
    }
    return -1;
}

inline std::filesystem::path user_conf_path() {
    const char *xdg = std::getenv("XDG_CONFIG_HOME");
    std::filesystem::path base =
        (xdg && *xdg) ? std::filesystem::path(xdg)
                      : (std::filesystem::path(std::getenv("HOME") ? std::getenv("HOME") : "") / ".config");
    return base / "pipewire/pipewire.conf.d/X1C13_Audio.conf";
}

inline std::filesystem::path find_template() {
    std::vector<std::filesystem::path> cands = {
        "/usr/share/x1c13-smartaudio/X1C13_Audio.conf",
    };
    std::error_code ec;
    auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec) {
        cands.push_back(exe.parent_path().parent_path() / "config/X1C13_Audio.conf");
        cands.push_back(exe.parent_path() / "config/X1C13_Audio.conf");
    }
    for (const auto &p : cands) {
        if (std::filesystem::is_regular_file(p, ec)) return p;
    }
    throw std::runtime_error("X1C13_Audio.conf template not found in /usr/share/x1c13-smartaudio/");
}

inline std::vector<std::pair<std::string, float>> state_to_pw_pairs(const State &st) {
    std::vector<std::pair<std::string, float>> pairs;
    pairs.reserve(32);
    pairs.emplace_back("eq:enabled", st.bypassed ? 0.0f : 1.0f);
    pairs.emplace_back("bass:bypass", st.bypassed ? 1.0f : 0.0f);
    pairs.emplace_back("exciter:bypass", st.bypassed ? 1.0f : 0.0f);
    pairs.emplace_back("mbc:enabled", st.bypassed ? 0.0f : 1.0f);
    pairs.emplace_back("stereo:bypass", st.bypassed ? 1.0f : 0.0f);
    pairs.emplace_back("limiter:enabled", st.bypassed ? 0.0f : 1.0f);

    for (size_t i = 0; i < CONTROLS.size(); ++i) {
        const auto &c = CONTROLS[i];
        double val = std::clamp(st.values[i], c.min_val, c.max_val);
        switch (c.kind) {
            case ParamKind::PeqGain: {
                float lin = static_cast<float>(db_to_lin(val));
                pairs.emplace_back(std::string("eq:") + c.port1, lin);
                if (c.port2) pairs.emplace_back(std::string("eq:") + c.port2, lin);
                break;
            }
            case ParamKind::PeqFreq: {
                float f = static_cast<float>(val);
                pairs.emplace_back(std::string("eq:") + c.port1, f);
                if (c.port2) pairs.emplace_back(std::string("eq:") + c.port2, f);
                break;
            }
            case ParamKind::CalfAmt: {
                float lin = (val <= 0.05) ? 0.0f : static_cast<float>(db_to_lin(val));
                pairs.emplace_back(c.port1, lin);
                break;
            }
            case ParamKind::Width: {
                pairs.emplace_back(c.port1, static_cast<float>(val / 100.0));
                pairs.emplace_back("stereo:slev", static_cast<float>(1.0 + (val / 100.0) * 0.45));
                break;
            }
            case ParamKind::MbcOut: {
                pairs.emplace_back(c.port1, static_cast<float>(db_to_lin(val)));
                break;
            }
        }
    }
    return pairs;
}

inline State params_to_state(const std::map<std::string, double> &p) {
    State st;
    auto get_or = [&](const std::string &k, double def) {
        auto it = p.find(k);
        return (it != p.end()) ? it->second : def;
    };
    for (size_t i = 0; i < CONTROLS.size(); ++i) {
        const auto &c = CONTROLS[i];
        double v = 0.0;
        switch (c.kind) {
            case ParamKind::PeqGain:
                v = lin_to_db(get_or(std::string("eq:") + c.port1, 1.0));
                break;
            case ParamKind::PeqFreq:
                v = get_or(std::string("eq:") + c.port1, 65.0);
                break;
            case ParamKind::CalfAmt: {
                double lin = get_or(c.port1, 0.0);
                v = (lin <= 0.01) ? 0.0 : std::max(0.0, lin_to_db(lin));
                break;
            }
            case ParamKind::Width:
                v = get_or(c.port1, 0.0) * 100.0;
                break;
            case ParamKind::MbcOut:
                v = lin_to_db(get_or(c.port1, 1.0));
                break;
        }
        st.values[i] = round_2(std::clamp(v, c.min_val, c.max_val));
    }
    st.bypassed = (get_or("eq:enabled", 1.0) < 0.5);
    return st;
}

// Native libpipewire-0.3 client (zero subprocesses, zero JSON)
class PwClient {
public:
    PwClient() { pw_init(nullptr, nullptr); }

    ~PwClient() {
        disconnect();
        pw_deinit();
    }

    PwClient(const PwClient &) = delete;
    PwClient &operator=(const PwClient &) = delete;

    bool connect_and_bind() {
        disconnect();

        loop_ = pw_main_loop_new(nullptr);
        if (!loop_) return false;
        ctx_ = pw_context_new(pw_main_loop_get_loop(loop_), nullptr, 0);
        if (!ctx_) { disconnect(); return false; }
        core_ = pw_context_connect(ctx_, nullptr, 0);
        if (!core_) { disconnect(); return false; }

        pw_core_add_listener(core_, &core_listener_, &core_events_, this);
        registry_ = pw_core_get_registry(core_, PW_VERSION_REGISTRY, 0);
        if (!registry_) { disconnect(); return false; }
        pw_registry_add_listener(registry_, &reg_listener_, &reg_events_, this);

        // Roundtrip 1: discover registry objects & bind our filter node
        if (!roundtrip() || !node_) {
            disconnect();
            return false;
        }

        // Roundtrip 2: enumerate SPA_PARAM_Props on our filter node
        pw_node_add_listener(node_, &node_listener_, &node_events_, this);
        pw_node_enum_params(node_, 0, SPA_PARAM_Props, 0, UINT32_MAX, nullptr);
        if (!roundtrip()) {
            disconnect();
            return false;
        }
        return true;
    }

    void disconnect() {
        if (node_) {
            spa_hook_remove(&node_listener_);
            pw_proxy_destroy(reinterpret_cast<struct pw_proxy *>(node_));
            node_ = nullptr;
        }
        if (registry_) {
            spa_hook_remove(&reg_listener_);
            pw_proxy_destroy(reinterpret_cast<struct pw_proxy *>(registry_));
            registry_ = nullptr;
        }
        if (core_) {
            spa_hook_remove(&core_listener_);
            pw_core_disconnect(core_);
            core_ = nullptr;
        }
        if (ctx_) {
            pw_context_destroy(ctx_);
            ctx_ = nullptr;
        }
        if (loop_) {
            pw_main_loop_destroy(loop_);
            loop_ = nullptr;
        }
        node_id_ = SPA_ID_INVALID;
        core_error_ = false;
        params_.clear();
    }

    bool is_connected() const { return node_ != nullptr && !core_error_; }

    bool read_state(State &out) {
        if (!connect_and_bind()) return false;
        out = params_to_state(params_);
        return true;
    }

    bool apply_live(const State &st) {
        if (!is_connected() && !connect_and_bind()) return false;
        if (!send_params(st)) {
            // PipeWire might have restarted — reconnect once and retry
            if (!connect_and_bind()) return false;
            return send_params(st);
        }
        return true;
    }

    std::string detect_speaker_sink() {
        const char *env_sink = std::getenv("X1AUDIO_TARGET_SINK");
        if (env_sink && *env_sink) return env_sink;
        detected_sink_.clear();
        connect_and_bind();
        return detected_sink_.empty() ? std::string(DEFAULT_SINK) : detected_sink_;
    }

private:
    bool send_params(const State &st) {
        if (!node_ || !core_) return false;
        auto pairs = state_to_pw_pairs(st);
        uint8_t buf[4096];
        struct spa_pod_builder b = SPA_POD_BUILDER_INIT(buf, sizeof(buf));
        struct spa_pod_frame f_obj{}, f_st{};

        spa_pod_builder_push_object(&b, &f_obj, SPA_TYPE_OBJECT_Props, SPA_PARAM_Props);
        spa_pod_builder_prop(&b, SPA_PROP_params, 0);
        spa_pod_builder_push_struct(&b, &f_st);
        for (const auto &[k, v] : pairs) {
            spa_pod_builder_string(&b, k.c_str());
            spa_pod_builder_float(&b, v);
        }
        spa_pod_builder_pop(&b, &f_st);
        auto *pod = static_cast<struct spa_pod *>(spa_pod_builder_pop(&b, &f_obj));
        if (!pod) return false;

        int res = pw_node_set_param(node_, SPA_PARAM_Props, 0, pod);
        if (res < 0) return false;
        return roundtrip();
    }

    bool roundtrip() {
        if (!core_ || !loop_) return false;
        core_error_ = false;
        pending_seq_ = pw_core_sync(core_, PW_ID_CORE, 0);
        pw_main_loop_run(loop_);
        return !core_error_;
    }

    static void on_core_done(void *data, uint32_t id, int seq) {
        auto *self = static_cast<PwClient *>(data);
        if (id == PW_ID_CORE && seq == self->pending_seq_) {
            pw_main_loop_quit(self->loop_);
        }
    }

    static void on_core_error(void *data, uint32_t id, int seq, int res, const char *msg) {
        (void)seq; (void)res; (void)msg;
        auto *self = static_cast<PwClient *>(data);
        if (id == PW_ID_CORE || id == self->node_id_) {
            self->core_error_ = true;
            if (self->loop_) pw_main_loop_quit(self->loop_);
        }
    }

    static void on_registry_global(void *data, uint32_t id, uint32_t permissions,
                                   const char *type, uint32_t version,
                                   const struct spa_dict *props) {
        (void)permissions; (void)version;
        auto *self = static_cast<PwClient *>(data);
        if (!props || std::strcmp(type, PW_TYPE_INTERFACE_Node) != 0) return;

        const char *name = spa_dict_lookup(props, PW_KEY_NODE_NAME);
        if (!name) return;

        const char *mclass = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS);
        if (self->detected_sink_.empty() && mclass &&
            std::strcmp(mclass, "Audio/Sink") == 0 &&
            std::strstr(name, "alsa_output.") != nullptr &&
            std::strstr(name, "Speaker") != nullptr) {
            self->detected_sink_ = name;
        }

        if (!self->node_ && std::strcmp(name, NODE_NAME) == 0) {
            self->node_id_ = id;
            self->node_ = static_cast<struct pw_node *>(
                pw_registry_bind(self->registry_, id, PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, 0));
        }
    }

    static void on_node_param(void *data, int seq, uint32_t id, uint32_t index,
                              uint32_t next, const struct spa_pod *param) {
        (void)seq; (void)index; (void)next;
        auto *self = static_cast<PwClient *>(data);
        if (id != SPA_PARAM_Props || !param || !spa_pod_is_object(param)) return;

        const struct spa_pod_prop *prop = nullptr;
        SPA_POD_OBJECT_FOREACH(reinterpret_cast<const struct spa_pod_object *>(param), prop) {
            if (prop->key != SPA_PROP_params) continue;
            struct spa_pod_parser parser{};
            spa_pod_parser_pod(&parser, &prop->value);
            struct spa_pod_frame f{};
            if (spa_pod_parser_push_struct(&parser, &f) < 0) continue;

            while (true) {
                const char *key = nullptr;
                struct spa_pod *val_pod = nullptr;
                if (spa_pod_parser_get_string(&parser, &key) < 0) break;
                if (spa_pod_parser_get_pod(&parser, &val_pod) < 0) break;
                if (!key || !val_pod) continue;
                float fv = 0.0f;
                double dv = 0.0;
                int32_t iv = 0;
                bool bv = false;
                if (spa_pod_get_float(val_pod, &fv) == 0) {
                    self->params_[key] = static_cast<double>(fv);
                } else if (spa_pod_get_double(val_pod, &dv) == 0) {
                    self->params_[key] = dv;
                } else if (spa_pod_get_int(val_pod, &iv) == 0) {
                    self->params_[key] = static_cast<double>(iv);
                } else if (spa_pod_get_bool(val_pod, &bv) == 0) {
                    self->params_[key] = bv ? 1.0 : 0.0;
                }
            }
            spa_pod_parser_pop(&parser, &f);
        }
    }

    struct pw_main_loop *loop_ = nullptr;
    struct pw_context *ctx_ = nullptr;
    struct pw_core *core_ = nullptr;
    struct pw_registry *registry_ = nullptr;
    struct pw_node *node_ = nullptr;
    struct spa_hook core_listener_{};
    struct spa_hook reg_listener_{};
    struct spa_hook node_listener_{};
    uint32_t node_id_ = SPA_ID_INVALID;
    int pending_seq_ = 0;
    bool core_error_ = false;
    std::map<std::string, double> params_;
    std::string detected_sink_;

    static constexpr struct pw_core_events core_events_ = {
        .version = PW_VERSION_CORE_EVENTS,
        .info = nullptr,
        .done = on_core_done,
        .ping = nullptr,
        .error = on_core_error,
        .remove_id = nullptr,
        .bound_id = nullptr,
        .add_mem = nullptr,
        .remove_mem = nullptr,
        .bound_props = nullptr,
    };

    static constexpr struct pw_registry_events reg_events_ = {
        .version = PW_VERSION_REGISTRY_EVENTS,
        .global = on_registry_global,
        .global_remove = nullptr,
    };

    static constexpr struct pw_node_events node_events_ = {
        .version = PW_VERSION_NODE_EVENTS,
        .info = nullptr,
        .param = on_node_param,
    };
};

inline std::filesystem::path setup_user_filter(PwClient &pw, bool restart = true,
                                               const std::string &sink_override = "") {
    auto tmpl = find_template();
    std::string target = sink_override.empty() ? pw.detect_speaker_sink() : sink_override;

    std::ifstream ifs(tmpl);
    if (!ifs) throw std::runtime_error("Failed to read template: " + tmpl.string());
    std::ostringstream ss;
    ss << ifs.rdbuf();
    std::string text = ss.str();

    size_t pos = 0;
    const std::string from = DEFAULT_SINK;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), target);
        pos += target.size();
    }

    auto conf = user_conf_path();
    std::filesystem::create_directories(conf.parent_path());
    {
        std::ofstream ofs(conf);
        if (!ofs) throw std::runtime_error("Failed to write: " + conf.string());
        ofs << text;
    }

    std::string check_cmd = "spa-json-dump '" + conf.string() + "' >/dev/null";
    if (std::system(check_cmd.c_str()) != 0) {
        throw std::runtime_error("spa-json-dump validation failed for " + conf.string());
    }
    if (restart) {
        int rc = std::system("systemctl --user restart pipewire pipewire-pulse && sleep 2");
        (void)rc;
    }
    return conf;
}

inline void remove_user_filter(bool restart = true) {
    std::error_code ec;
    std::filesystem::remove(user_conf_path(), ec);
    if (restart) {
        int rc = std::system("systemctl --user restart pipewire pipewire-pulse && sleep 1");
        (void)rc;
    }
}

inline void save_to_conf(const State &st, PwClient *pw_opt = nullptr) {
    auto conf = user_conf_path();
    if (!std::filesystem::is_regular_file(conf)) {
        if (pw_opt) {
            setup_user_filter(*pw_opt, false);
        } else {
            PwClient tmp;
            setup_user_filter(tmp, false);
        }
    }

    std::ifstream ifs(conf);
    if (!ifs) throw std::runtime_error("Cannot open config: " + conf.string());
    std::ostringstream ss;
    ss << ifs.rdbuf();
    std::string text = ss.str();

    State active = st;
    active.bypassed = false;
    auto pairs = state_to_pw_pairs(active);

    for (const auto &[full_key, val] : pairs) {
        auto colon = full_key.find(':');
        if (colon == std::string::npos) continue;
        std::string node = full_key.substr(0, colon);
        std::string param = full_key.substr(colon + 1);

        std::string marker = "name = \"" + node + "\"";
        size_t node_pos = text.find(marker);
        if (node_pos == std::string::npos) continue;
        size_t next_node = text.find("name = \"", node_pos + marker.size());
        size_t end_pos = (next_node == std::string::npos) ? text.size() : next_node;

        std::string slice = text.substr(node_pos, end_pos - node_pos);
        std::regex pat("\\b" + param + "\\s*=\\s*[-+]?[0-9]*\\.?[0-9]+(?:[eE][-+]?[0-9]+)?");
        std::smatch m;
        if (std::regex_search(slice, m, pat)) {
            char numbuf[32];
            std::snprintf(numbuf, sizeof(numbuf), "%.6g", static_cast<double>(val));
            std::string rep = param + " = " + numbuf;
            text.replace(node_pos + static_cast<size_t>(m.position()),
                         static_cast<size_t>(m.length()), rep);
        }
    }

    std::ofstream ofs(conf);
    if (!ofs) throw std::runtime_error("Cannot write config: " + conf.string());
    ofs << text;
}

} // namespace x1audio
