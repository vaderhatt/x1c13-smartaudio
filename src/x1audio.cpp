#include "x1audio_core.hpp"

#include <clocale>
#include <iostream>
#include <ncurses.h>

using namespace x1audio;

static void run_tui(PwClient &pw) {
    State st;
    if (!pw.read_state(st)) {
        std::cerr << "PipeWire node '" << NODE_NAME
                  << "' not found. Run 'x1audio setup' first.\n";
        std::exit(1);
    }

    std::setlocale(LC_ALL, "");
    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    if (has_colors()) {
        start_color();
        use_default_colors();
        init_pair(1, COLOR_CYAN, -1);
        init_pair(2, COLOR_GREEN, -1);
        init_pair(3, COLOR_RED, -1);
        init_pair(4, COLOR_YELLOW, -1);
    }

    size_t sel = 0;
    std::string msg = "Native libpipewire-0.3 DSP — changes apply immediately";

    while (true) {
        erase();
        int h = 0, w = 0;
        getmaxyx(stdscr, h, w);

        attron(A_BOLD | COLOR_PAIR(1));
        mvprintw(0, 1, " X1 Carbon Gen 13 — SmartAudio Live Console (C++ / libpipewire) ");
        attroff(A_BOLD | COLOR_PAIR(1));

        attron(A_BOLD | COLOR_PAIR(st.bypassed ? 3 : 2));
        mvprintw(1, 2, "Status: %s",
                 st.bypassed ? "BYPASS (OFF — raw speakers)" : "ACTIVE (ON — SmartAudio)");
        attroff(A_BOLD | COLOR_PAIR(st.bypassed ? 3 : 2));

        int bar_w = std::max(12, std::min(32, w - 42));
        for (size_t i = 0; i < CONTROLS.size(); ++i) {
            int y = 3 + static_cast<int>(i);
            if (y >= h - 4) break;
            const auto &c = CONTROLS[i];
            double val = st.values[i];
            double frac = (val - c.min_val) / (c.max_val - c.min_val);
            int filled = static_cast<int>(std::lround(frac * bar_w));

            std::string bar;
            for (int b = 0; b < bar_w; ++b) bar += (b < filled) ? "█" : "░";

            if (i == sel) attron(A_REVERSE);
            char num[32];
            if (std::strcmp(c.unit, "dB") == 0 && val > 0.0) {
                std::snprintf(num, sizeof(num), "+%4.1f %s", val, c.unit);
            } else {
                std::snprintf(num, sizeof(num), "%5.1f %s", val, c.unit);
            }
            mvprintw(y, 1, "%s%-23s [%s] %s",
                     (i == sel) ? "> " : "  ", c.label, bar.c_str(), num);
            if (i == sel) attroff(A_REVERSE);
        }

        if (h >= 18) {
            attron(COLOR_PAIR(4));
            mvprintw(h - 3, 2, "Up/Down select | Left/Right adjust | Space: A/B Bypass | s: save | q: quit");
            attroff(COLOR_PAIR(4));
            attron(COLOR_PAIR(1));
            mvprintw(h - 2, 2, "Presets: [1] Music  [2] Chassis+  [3] Movie  [4] Voice  [5] Flat");
            attroff(COLOR_PAIR(1));
            mvprintw(h - 1, 2, "%.*s", std::max(0, w - 3), msg.c_str());
        }
        refresh();

        int ch = getch();
        if (ch == 'q' || ch == 'Q' || ch == 27) {
            break;
        } else if (ch == KEY_UP || ch == 'k') {
            sel = (sel + CONTROLS.size() - 1) % CONTROLS.size();
        } else if (ch == KEY_DOWN || ch == 'j') {
            sel = (sel + 1) % CONTROLS.size();
        } else if (ch == KEY_LEFT || ch == 'h' || ch == KEY_RIGHT || ch == 'l') {
            const auto &c = CONTROLS[sel];
            double delta = (ch == KEY_LEFT || ch == 'h') ? -c.step : c.step;
            st.values[sel] = round_2(std::clamp(st.values[sel] + delta, c.min_val, c.max_val));
            st.bypassed = false;
            pw.apply_live(st);
            msg = std::string(c.key) + " = " + std::to_string(st.values[sel]).substr(0, 5);
        } else if (ch == ' ' || ch == 'b' || ch == 'B') {
            st.bypassed = !st.bypassed;
            pw.apply_live(st);
            msg = st.bypassed ? "A/B: BYPASS (raw)" : "A/B: SmartAudio ON";
        } else if (ch >= '1' && ch <= '5') {
            const auto &p = PRESETS[static_cast<size_t>(ch - '1')];
            st.values = p.values;
            st.bypassed = false;
            pw.apply_live(st);
            msg = std::string("Preset '") + p.key + "' applied live (press 's' to save)";
        } else if (ch == 's' || ch == 'S') {
            try {
                save_to_conf(st, &pw);
                msg = "Saved to " + user_conf_path().string();
            } catch (const std::exception &e) {
                msg = std::string("Save error: ") + e.what();
            }
        }
    }
    endwin();
}

int main(int argc, char **argv) {
    PwClient pw;

    if (argc <= 1) {
        run_tui(pw);
        return 0;
    }

    std::string cmd = argv[1];
    std::vector<std::string> args(argv + 2, argv + argc);

    auto has_flag = [&](const std::string &flag) {
        return std::find(args.begin(), args.end(), flag) != args.end();
    };

    try {
        if (cmd == "-h" || cmd == "--help" || cmd == "help") {
            std::cout
                << "Usage: x1audio [setup [--sink NODE] [--no-restart] | remove [--no-restart] |\n"
                << "                status | toggle | on | off |\n"
                << "                preset <name> [--save] | set <key> <val> [...] [--save] | save]\n";
            return 0;
        }

        if (cmd == "setup") {
            std::string sink;
            for (size_t i = 0; i + 1 < args.size(); ++i) {
                if (args[i] == "--sink") sink = args[i + 1];
            }
            auto path = setup_user_filter(pw, !has_flag("--no-restart"), sink);
            std::cout << "Installed PipeWire filter config: " << path.string() << "\n";
            return 0;
        }

        if (cmd == "remove") {
            remove_user_filter(!has_flag("--no-restart"));
            std::cout << "Removed PipeWire filter config: " << user_conf_path().string() << "\n";
            return 0;
        }

        State st;
        if (!pw.read_state(st)) {
            std::cerr << "PipeWire node '" << NODE_NAME
                      << "' not found. Run 'x1audio setup' to enable the filter.\n";
            return 1;
        }

        if (cmd == "status") {
            std::cout << "Status: " << (st.bypassed ? "BYPASS" : "ACTIVE") << "\n";
            for (size_t i = 0; i < CONTROLS.size(); ++i) {
                const auto &c = CONTROLS[i];
                if (std::strcmp(c.unit, "dB") == 0) {
                    std::printf("  %-10s (%-23s): %+.1f %s\n", c.key, c.label, st.values[i], c.unit);
                } else {
                    std::printf("  %-10s (%-23s): %.1f %s\n", c.key, c.label, st.values[i], c.unit);
                }
            }
            return 0;
        }

        if (cmd == "toggle" || cmd == "bypass" || cmd == "on" || cmd == "off") {
            if (cmd == "toggle") st.bypassed = !st.bypassed;
            else if (cmd == "bypass" || cmd == "off") st.bypassed = true;
            else st.bypassed = false;
            pw.apply_live(st);
            std::cout << "SmartAudio: " << (st.bypassed ? "BYPASS (OFF)" : "ACTIVE (ON)") << "\n";
            return 0;
        }

        if (cmd == "preset") {
            if (args.empty()) {
                std::cerr << "Available presets: music, chassis, movie, voice, flat\n";
                return 1;
            }
            int idx = find_preset_index(args[0]);
            if (idx < 0) {
                std::cerr << "Unknown preset '" << args[0]
                          << "'. Available: music, chassis, movie, voice, flat\n";
                return 1;
            }
            st.values = PRESETS[static_cast<size_t>(idx)].values;
            st.bypassed = false;
            pw.apply_live(st);
            if (has_flag("--save")) save_to_conf(st, &pw);
            std::cout << "Applied preset '" << args[0] << "'\n";
            return 0;
        }

        if (cmd == "set") {
            std::vector<std::string> kv;
            for (const auto &a : args) {
                if (a != "--save") kv.push_back(a);
            }
            if (kv.size() < 2 || (kv.size() % 2) != 0) {
                std::cerr << "Usage: x1audio set <key> <value> [...] [--save]\n";
                return 1;
            }
            for (size_t i = 0; i < kv.size(); i += 2) {
                int idx = find_control_index(kv[i]);
                if (idx < 0) {
                    std::cerr << "Unknown key '" << kv[i] << "'\n";
                    return 1;
                }
                const auto &c = CONTROLS[static_cast<size_t>(idx)];
                double v = std::stod(kv[i + 1]);
                st.values[static_cast<size_t>(idx)] = round_2(std::clamp(v, c.min_val, c.max_val));
            }
            st.bypassed = false;
            pw.apply_live(st);
            if (has_flag("--save")) save_to_conf(st, &pw);
            std::cout << "Updated live.\n";
            return 0;
        }

        if (cmd == "save") {
            save_to_conf(st, &pw);
            std::cout << "Saved current live settings to " << user_conf_path().string() << "\n";
            return 0;
        }

        std::cerr << "Unknown command '" << cmd << "'. Run 'x1audio --help' for usage.\n";
        return 1;
    } catch (const std::exception &e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
