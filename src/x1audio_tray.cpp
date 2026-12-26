#include "x1audio_core.hpp"

#include <csignal>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QColor>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMenu>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QPushButton>
#include <QSlider>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

using namespace x1audio;

static constexpr const char *SOCKET_NAME = "x1audio-tray-single-instance";

struct Tr {
    QString subtitle;
    QString preset;
    QString grp_bass;
    QString grp_tone;
    QString grp_stage;
    QString on_btn;
    QString off_btn;
    QString save;
    QString save_tip;
    QString hide;
    QString ready;
    QString connected;
    QString live_applied;
    QString ab_on;
    QString ab_off;
    QString preset_applied;
    QString saved;
    QString save_err;
    QString pw_err;
    QString pw_missing;
    QString enable_filter;
    QString menu_open;
    QString menu_toggle;
    QString menu_presets;
    QString menu_save;
    QString menu_quit;
    QString tip_on;
    QString tip_off;
    QString tip_missing;
};

static Tr get_strings(bool ru) {
    if (ru) {
        return {
            "ThinkPad X1 Carbon Gen 13 • Live PipeWire DSP (C++)",
            "Пресет:",
            "Бас и резонанс корпуса",
            "Тональный баланс и воздух",
            "Объём и запас громкости",
            "● ВКЛ (SmartAudio)",
            "○ ВЫКЛ (Bypass)",
            "Сохранить",
            "Сохранить настройки в X1C13_Audio.conf (переживут перезагрузку)",
            "Скрыть",
            "Готово",
            "Подключено к PipeWire",
            "Применено на лету (нажми «Сохранить» для автозагрузки)",
            "Режим A/B: SmartAudio ВКЛ",
            "Режим A/B: ВЫКЛ (оригинал)",
            "Пресет «%1» применён на лету",
            "Сохранено в X1C13_Audio.conf",
            "Ошибка сохранения: %1",
            "Ошибка PipeWire: %1",
            "Фильтр не активен — нажми «Включить фильтр» или x1audio setup",
            "Включить фильтр",
            "Открыть настройки",
            "SmartAudio активен (A/B)",
            "Пресеты",
            "Сохранить в конфиг",
            "Выход",
            "X1C13 SmartAudio — ВКЛ (ЛКМ: настройки, СКМ: A/B)",
            "X1C13 SmartAudio — ВЫКЛ / Bypass (ЛКМ: настройки, СКМ: A/B)",
            "X1C13 SmartAudio — фильтр PipeWire не активен",
        };
    }
    return {
        "ThinkPad X1 Carbon Gen 13 • Live PipeWire DSP (C++)",
        "Preset:",
        "Bass & Chassis Resonance",
        "Tonal Balance & Air",
        "Stage & Headroom",
        "● ON (SmartAudio)",
        "○ OFF (Bypass)",
        "Save",
        "Persist settings to X1C13_Audio.conf across reboots",
        "Hide",
        "Ready",
        "Connected to PipeWire",
        "Applied live (click Save to persist)",
        "A/B Mode: SmartAudio ON",
        "A/B Mode: OFF (raw speakers)",
        "Preset '%1' applied live",
        "Saved to X1C13_Audio.conf",
        "Save error: %1",
        "PipeWire error: %1",
        "Filter not active — click 'Enable Filter' or run 'x1audio setup'",
        "Enable Filter",
        "Open Settings",
        "SmartAudio Active (A/B)",
        "Presets",
        "Save to Config",
        "Quit",
        "X1C13 SmartAudio — ON (LMB: settings, MMB: A/B)",
        "X1C13 SmartAudio — OFF / Bypass (LMB: settings, MMB: A/B)",
        "X1C13 SmartAudio — PipeWire filter not active",
    };
}

static bool detect_russian(int argc, char **argv) {
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--lang") == 0) {
            return std::strcmp(argv[i + 1], "ru") == 0;
        }
    }
    for (const char *var : {"LC_ALL", "LC_MESSAGES", "LANGUAGE", "LANG"}) {
        const char *val = std::getenv(var);
        if (val && *val) {
            return (std::strncmp(val, "ru", 2) == 0 || std::strncmp(val, "RU", 2) == 0);
        }
    }
    return false;
}

static QIcon make_tray_icon(bool active) {
    constexpr int sz = 64;
    QPixmap pm(sz, sz);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    QColor bg(active ? "#16202e" : "#2a2d32");
    QColor border(active ? "#38bdf8" : "#64748b");
    p.setBrush(bg);
    p.setPen(QPen(border, 2.5));
    p.drawRoundedRect(4, 4, sz - 8, sz - 8, 14, 14);

    p.setBrush(QColor(active ? "#38bdf8" : "#64748b"));
    p.setPen(Qt::NoPen);
    const int bars[4][3] = {{14, 30, 18}, {24, 18, 30}, {34, 24, 24}, {44, 14, 34}};
    for (const auto &b : bars) {
        p.drawRoundedRect(b[0], b[1], 6, b[2], 3, 3);
    }

    if (!active) {
        QPen slash(QColor("#f87171"), 4.5, Qt::SolidLine, Qt::RoundCap);
        p.setPen(slash);
        p.drawLine(14, 50, 50, 14);
    }
    p.end();
    return QIcon(pm);
}

static QString format_val(double val, const char *unit) {
    if (std::strcmp(unit, "dB") == 0) return QString("%1%2 dB").arg(val > 0.0 ? "+" : "").arg(val, 0, 'f', 1);
    if (std::strcmp(unit, "%") == 0) return QString("%1 %").arg(std::lround(val));
    return QString("%1 %2").arg(std::lround(val)).arg(unit);
}

class SmartAudioApp;

class SmartAudioWindow : public QWidget {
public:
    SmartAudioWindow(SmartAudioApp *ctrl, const Tr &tr);
    void sync_ui(const State &st, const QString &status, bool missing);
    void set_status(const QString &msg) { status_lbl_->setText(msg); }

protected:
    void keyPressEvent(QKeyEvent *ev) override {
        if (ev->key() == Qt::Key_Escape) {
            hide();
            return;
        }
        QWidget::keyPressEvent(ev);
    }
    void closeEvent(QCloseEvent *ev) override {
        ev->ignore();
        hide();
    }

private:
    SmartAudioApp *ctrl_;
    Tr tr_;
    bool updating_ = false;
    QPushButton *toggle_btn_ = nullptr;
    QPushButton *setup_btn_ = nullptr;
    QLabel *status_lbl_ = nullptr;
    std::array<QSlider *, 11> sliders_{};
    std::array<QLabel *, 11> val_lbls_{};
};

class SmartAudioApp {
public:
    SmartAudioApp(QApplication &app, const Tr &tr) : app_(app), tr_(tr) {
        win_ = new SmartAudioWindow(this, tr_);
        tray_ = new QSystemTrayIcon(make_tray_icon(true), &app_);
        tray_->setToolTip("X1C13 SmartAudio");

        apply_timer_ = new QTimer(&app_);
        apply_timer_->setSingleShot(true);
        apply_timer_->setInterval(12); // Direct libpipewire IPC — super snappy!
        QObject::connect(apply_timer_, &QTimer::timeout, [this] { flush_live(); });

        retry_timer_ = new QTimer(&app_);
        retry_timer_->setSingleShot(true);
        retry_timer_->setInterval(2000);
        QObject::connect(retry_timer_, &QTimer::timeout, [this] { retry_connect(); });

        auto *menu = new QMenu();
        act_open_ = menu->addAction(tr_.menu_open);
        auto font = act_open_->font();
        font.setBold(true);
        act_open_->setFont(font);
        QObject::connect(act_open_, &QAction::triggered, [this] { show_window(); });

        act_toggle_ = menu->addAction(tr_.menu_toggle);
        act_toggle_->setCheckable(true);
        QObject::connect(act_toggle_, &QAction::triggered,
                         [this](bool checked) { set_bypass(!checked); });

        menu->addSeparator();
        auto *pmenu = menu->addMenu(tr_.menu_presets);
        for (size_t i = 0; i < PRESETS.size(); ++i) {
            auto *act = pmenu->addAction(PRESETS[i].label);
            QObject::connect(act, &QAction::triggered, [this, i] { apply_preset(i); });
        }

        auto *act_save = menu->addAction(tr_.menu_save);
        QObject::connect(act_save, &QAction::triggered, [this] { save(); });

        menu->addSeparator();
        auto *act_quit = menu->addAction(tr_.menu_quit);
        QObject::connect(act_quit, &QAction::triggered, &app_, &QApplication::quit);

        tray_->setContextMenu(menu);
        QObject::connect(tray_, &QSystemTrayIcon::activated,
                         [this](QSystemTrayIcon::ActivationReason r) { on_tray_activated(r); });

        QLocalServer::removeServer(SOCKET_NAME);
        server_ = new QLocalServer(&app_);
        server_->listen(SOCKET_NAME);
        QObject::connect(server_, &QLocalServer::newConnection, [this] {
            if (auto *sock = server_->nextPendingConnection()) {
                sock->waitForReadyRead(150);
                sock->close();
                sock->deleteLater();
            }
            show_window();
        });

        if (!refresh()) retry_timer_->start();
        tray_->show();
    }

    ~SmartAudioApp() { delete win_; }

    void show_window() {
        refresh();
        win_->show();
        win_->raise();
        win_->activateWindow();
    }

    bool refresh() {
        if (pw_.read_state(state_)) {
            sync_indicators(tr_.connected, false);
            return true;
        }
        sync_indicators(tr_.pw_missing, true);
        return false;
    }

    void update_param(size_t idx, double val) {
        state_.values[idx] = val;
        state_.bypassed = false;
        apply_timer_->start();
    }

    void set_bypass(bool bypassed) {
        state_.bypassed = bypassed;
        if (pw_.apply_live(state_)) {
            sync_indicators(bypassed ? tr_.ab_off : tr_.ab_on, false);
        } else {
            sync_indicators(tr_.pw_missing, true);
        }
    }

    void apply_preset(size_t idx) {
        state_.values = PRESETS[idx].values;
        state_.bypassed = false;
        if (pw_.apply_live(state_)) {
            sync_indicators(tr_.preset_applied.arg(PRESETS[idx].label), false);
        } else {
            sync_indicators(tr_.pw_missing, true);
        }
    }

    void save() {
        try {
            save_to_conf(state_, &pw_);
            win_->set_status(tr_.saved);
        } catch (const std::exception &e) {
            win_->set_status(tr_.save_err.arg(e.what()));
        }
    }

    void setup_filter() {
        try {
            setup_user_filter(pw_, true);
            refresh();
        } catch (const std::exception &e) {
            win_->set_status(tr_.pw_err.arg(e.what()));
        }
    }

private:
    void flush_live() {
        if (pw_.apply_live(state_)) {
            sync_indicators(tr_.live_applied, false);
        } else {
            sync_indicators(tr_.pw_missing, true);
        }
    }

    void retry_connect() {
        if (refresh()) return;
        if (++startup_retries_ < 5) retry_timer_->start();
    }

    void on_tray_activated(QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger) {
            if (win_->isVisible()) win_->hide();
            else show_window();
        } else if (reason == QSystemTrayIcon::MiddleClick) {
            set_bypass(!state_.bypassed);
        }
    }

    void sync_indicators(const QString &status, bool missing) {
        bool active = !state_.bypassed && !missing;
        tray_->setIcon(make_tray_icon(active));
        tray_->setToolTip(missing ? tr_.tip_missing : (active ? tr_.tip_on : tr_.tip_off));
        act_toggle_->setChecked(active);
        win_->sync_ui(state_, status, missing);
    }

    QApplication &app_;
    Tr tr_;
    PwClient pw_;
    State state_;
    SmartAudioWindow *win_ = nullptr;
    QSystemTrayIcon *tray_ = nullptr;
    QAction *act_open_ = nullptr;
    QAction *act_toggle_ = nullptr;
    QTimer *apply_timer_ = nullptr;
    QTimer *retry_timer_ = nullptr;
    QLocalServer *server_ = nullptr;
    int startup_retries_ = 0;
};

SmartAudioWindow::SmartAudioWindow(SmartAudioApp *ctrl, const Tr &tr)
    : ctrl_(ctrl), tr_(tr) {
    setWindowTitle("X1C13 SmartAudio");
    setWindowIcon(make_tray_icon(true));
    setMinimumWidth(470);
    setMaximumWidth(560);

    auto *root = new QVBoxLayout(this);
    root->setSpacing(10);
    root->setContentsMargins(14, 14, 14, 14);

    auto *header = new QHBoxLayout();
    auto *tbox = new QVBoxLayout();
    tbox->setSpacing(1);
    auto *title = new QLabel("X1C13 SmartAudio");
    title->setStyleSheet("font-size: 15pt; font-weight: 700;");
    auto *sub = new QLabel(tr_.subtitle);
    sub->setStyleSheet("color: palette(placeholder-text); font-size: 9pt;");
    tbox->addWidget(title);
    tbox->addWidget(sub);
    header->addLayout(tbox, 1);

    toggle_btn_ = new QPushButton();
    toggle_btn_->setCheckable(true);
    toggle_btn_->setMinimumHeight(34);
    toggle_btn_->setMinimumWidth(160);
    QObject::connect(toggle_btn_, &QPushButton::clicked, [this] {
        if (!updating_) ctrl_->set_bypass(!toggle_btn_->isChecked());
    });
    header->addWidget(toggle_btn_);
    root->addLayout(header);

    auto *prow = new QHBoxLayout();
    prow->setSpacing(6);
    auto *plbl = new QLabel(tr_.preset);
    plbl->setStyleSheet("font-weight: 600;");
    prow->addWidget(plbl);
    for (size_t i = 0; i < PRESETS.size(); ++i) {
        auto *btn = new QPushButton(PRESETS[i].label);
        btn->setMinimumHeight(28);
        QObject::connect(btn, &QPushButton::clicked, [this, i] { ctrl_->apply_preset(i); });
        prow->addWidget(btn);
    }
    root->addLayout(prow);

    const std::vector<std::pair<QString, std::vector<size_t>>> groups = {
        {tr_.grp_bass,  {0, 1, 2, 10}},
        {tr_.grp_tone,  {3, 4, 5, 6, 7}},
        {tr_.grp_stage, {8, 9}},
    };

    for (const auto &[gtitle, idxs] : groups) {
        auto *box = new QGroupBox(gtitle);
        auto *grid = new QGridLayout(box);
        grid->setHorizontalSpacing(10);
        grid->setVerticalSpacing(6);
        int row = 0;
        for (size_t idx : idxs) {
            const auto &c = CONTROLS[idx];
            auto *nlbl = new QLabel(c.label);
            nlbl->setMinimumWidth(165);

            auto *sl = new QSlider(Qt::Horizontal);
            sl->setMinimum(static_cast<int>(std::lround(c.min_val / c.step)));
            sl->setMaximum(static_cast<int>(std::lround(c.max_val / c.step)));
            sl->setSingleStep(1);
            sl->setPageStep(2);

            auto *vlbl = new QLabel();
            vlbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            vlbl->setMinimumWidth(68);
            vlbl->setStyleSheet("font-family: monospace; font-weight: 600;");

            QObject::connect(sl, &QSlider::valueChanged, [this, idx](int raw) {
                if (updating_) return;
                const auto &cd = CONTROLS[idx];
                double val = round_2(raw * cd.step);
                val_lbls_[idx]->setText(format_val(val, cd.unit));
                ctrl_->update_param(idx, val);
            });

            grid->addWidget(nlbl, row, 0);
            grid->addWidget(sl, row, 1);
            grid->addWidget(vlbl, row, 2);
            sliders_[idx] = sl;
            val_lbls_[idx] = vlbl;
            ++row;
        }
        root->addWidget(box);
    }

    auto *line = new QFrame();
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    root->addWidget(line);

    auto *footer = new QHBoxLayout();
    status_lbl_ = new QLabel(tr_.ready);
    status_lbl_->setStyleSheet("color: palette(placeholder-text); font-size: 9pt;");
    footer->addWidget(status_lbl_, 1);

    setup_btn_ = new QPushButton(tr_.enable_filter);
    setup_btn_->setMinimumHeight(30);
    setup_btn_->hide();
    QObject::connect(setup_btn_, &QPushButton::clicked, [this] { ctrl_->setup_filter(); });
    footer->addWidget(setup_btn_);

    auto *save_btn = new QPushButton(tr_.save);
    save_btn->setToolTip(tr_.save_tip);
    save_btn->setMinimumHeight(30);
    QObject::connect(save_btn, &QPushButton::clicked, [this] { ctrl_->save(); });
    footer->addWidget(save_btn);

    auto *hide_btn = new QPushButton(tr_.hide);
    hide_btn->setMinimumHeight(30);
    QObject::connect(hide_btn, &QPushButton::clicked, this, &QWidget::hide);
    footer->addWidget(hide_btn);
    root->addLayout(footer);
}

void SmartAudioWindow::sync_ui(const State &st, const QString &status, bool missing) {
    updating_ = true;
    for (size_t i = 0; i < CONTROLS.size(); ++i) {
        const auto &c = CONTROLS[i];
        sliders_[i]->setValue(static_cast<int>(std::lround(st.values[i] / c.step)));
        val_lbls_[i]->setText(format_val(st.values[i], c.unit));
    }
    setup_btn_->setVisible(missing);
    bool active = !st.bypassed && !missing;
    toggle_btn_->setChecked(active);
    if (active) {
        toggle_btn_->setText(tr_.on_btn);
        toggle_btn_->setStyleSheet(
            "QPushButton { background-color: #0369a1; color: #e0f2fe; "
            "border-radius: 6px; font-weight: 700; padding: 4px 10px; }");
    } else {
        toggle_btn_->setText(tr_.off_btn);
        toggle_btn_->setStyleSheet(
            "QPushButton { background-color: #7f1d1d; color: #fecaca; "
            "border-radius: 6px; font-weight: 700; padding: 4px 10px; }");
    }
    setWindowIcon(make_tray_icon(active));
    if (!status.isEmpty()) status_lbl_->setText(status);
    updating_ = false;
}

int main(int argc, char **argv) {
    QLocalSocket probe;
    probe.connectToServer(SOCKET_NAME);
    if (probe.waitForConnected(150)) {
        probe.write("show");
        probe.flush();
        probe.waitForBytesWritten(150);
        probe.close();
        return 0;
    }

    QApplication app(argc, argv);
    app.setApplicationName("X1C13 SmartAudio");
    app.setDesktopFileName("x1audio-tray");
    app.setQuitOnLastWindowClosed(false);

    std::signal(SIGINT, [](int) { QApplication::quit(); });
    std::signal(SIGTERM, [](int) { QApplication::quit(); });

    bool show = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--show") == 0) show = true;
    }

    SmartAudioApp ctrl(app, get_strings(detect_russian(argc, argv)));
    if (show) ctrl.show_window();
    return app.exec();
}
