// DanaOS compositor bridge. The private socket is inherited by exactly one broker.
#include <wayfire/plugin.hpp>
#include <wayfire/core.hpp>
#include <wayfire/seat.hpp>
#include <wayfire/output.hpp>
#include <wayfire/render-manager.hpp>
#include <wayfire/output-layout.hpp>
#include <wayfire/toplevel-view.hpp>
#include <wayfire/window-manager.hpp>
#include <wayfire/workspace-set.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/nonstd/wlroots-full.hpp>
extern "C" {
#include <wlr/render/swapchain.h>
}
#include "../../compat/commands.hpp"
#include <wayfire/util.hpp>
#include <cstdlib>
#include "resume.hpp"
#include <cstdio>
#include <json/json.h>
#include <sys/socket.h>
#include <spawn.h>
#include <unistd.h>
#include <sstream>
#include <cerrno>
#include <memory>
class DanaSession : public wf::plugin_interface_t {
    int fd = -1;
    wl_event_source *channel = nullptr, *timer = nullptr;
    uint32_t revision = 0;
    bool queued = false;
    bool paused = true;
    wl_event_source *guard = nullptr;
    // After sleep the active framebuffer may have lost pixels outside the
    // compositor's incremental damage region. Repaint the existing scene,
    // including the session-lock layer, without changing input or lock state.
    wl_event_source *repaintTimer = nullptr;
    size_t repaintStep = 0;
    bool previouslyInhibited = false;
    ResumeScanouts scanouts;
    void repaintOutputs() {
        for (auto output : core.output_layout->get_outputs()) {
            auto handle = output->handle;
            // Use the same DRM test path for physical cards and virtual
            // scanouts, without touching nested or disconnected outputs.
            if (scanouts.restore(handle, handle && wlr_output_is_drm(handle),
                    [handle](wlr_swapchain **chain) {
                        return wlr_output_configure_primary_swapchain(handle, nullptr, chain);
                    }, wlr_swapchain_destroy))
                std::fprintf(stderr, "DanaOS: restored DRM scanout %s on attempt %zu\n",
                             handle->name ? handle->name : "unknown", repaintStep + 1);
            output->render->damage_whole_idle();
            output->render->schedule_redraw();
        }
        // Allow for modesets completing after the logind wake signal.
        constexpr int delays[] = {100, 300, 700, 1000};
        if (repaintTimer && repaintStep < std::size(delays))
            wl_event_source_timer_update(repaintTimer, delays[repaintStep++]);
        else
            scanouts.finish();
    }
    void refreshOutputs() {
        repaintStep = 0;
        if (repaintTimer)
            wl_event_source_timer_update(repaintTimer, 1);
    }
    wf::signal::connection_t<wf::output_layout_configuration_changed_signal> layoutChanged =
        [this](auto *) {
            refreshOutputs();
            change();
        };
    bool inhibited() {
        if (!core.seat->get_active_output())
            return true;
        for (auto output : core.output_layout->get_outputs())
            if (output->is_inhibited())
                return true;
        return false;
    }
    wf::compositor_core_t &core = wf::get_core();
    void change() {
        if (timer && !queued) {
            queued = true;
            wl_event_source_timer_update(timer, 16);
        }
    }
    wf::signal::connection_t<wf::view_mapped_signal> created = [this](auto *) { change(); };
    wf::signal::connection_t<wf::view_unmapped_signal> gone = [this](auto *) { change(); };
    wf::signal::connection_t<wf::view_minimized_signal> mini = [this](auto *) { change(); };
    wf::signal::connection_t<wf::view_fullscreen_signal> full = [this](auto *) { change(); };
    wf::signal::connection_t<wf::view_title_changed_signal> title = [this](auto *) { change(); };
    wf::signal::connection_t<wf::keyboard_focus_changed_signal> focus = [this](auto *) { change(); };
    wf::signal::connection_t<wf::workspace_changed_signal> moved = [this](auto *) { change(); };
    wf::signal::connection_t<wf::view_geometry_changed_signal> geometry = [this](auto *) { change(); };
    void disconnect() {
        if (channel)
            wl_event_source_remove(channel);
        channel = nullptr;
        if (fd >= 0)
            close(fd);
        fd = -1;
    }
    bool start() {
        int pair[2];
        if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, pair))
            return false;
        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_adddup2(&actions, pair[1], 3);
        char cmd[] = "dana-compatd", arg[] = "--session-fd=3";
        char *argv[] = {cmd, arg, nullptr};
        pid_t pid;
        int error = posix_spawnp(&pid, cmd, &actions, nullptr, argv, environ);
        posix_spawn_file_actions_destroy(&actions);
        close(pair[1]);
        if (error) {
            close(pair[0]);
            return false;
        }
        fd = pair[0];
        channel = wl_event_loop_add_fd(
            core.ev_loop, fd, WL_EVENT_READABLE,
            [](int, uint32_t mask, void *ptr) {
                auto self = static_cast<DanaSession *>(ptr);
                if ((mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR)) || !self->receive()) {
                    self->disconnect();
                    self->queued = true;
                    wl_event_source_timer_update(self->timer, 2000);
                }
                return 0;
            },
            this);
        if (!channel) {
            disconnect();
            return false;
        }
        return true;
    }
    void publish() {
        queued = false;
        if (fd < 0 && !start()) {
            queued = true;
            wl_event_source_timer_update(timer, 3000);
            return;
        }
        Json::Value state;
        state["version"] = 1;
        state["revision"] = ++revision;
        auto out = core.seat->get_active_output();
        paused = inhibited();
        state["inhibited"] = paused;
        if (!paused && out && out->wset()) {
            auto set = out->wset();
            state["workspace"] = set->get_current_workspace().x;
            state["count"] = set->get_workspace_grid_size().width;
        }
        auto &list = state["windows"];
        list = Json::arrayValue;
        for (auto base : core.get_all_views()) {
            if (paused)
                break;
            auto v = wf::toplevel_cast(base);
            if (!v || !v->is_mapped() || v->role != wf::VIEW_ROLE_TOPLEVEL)
                continue;
            Json::Value item;
            item["id"] = v->get_id();
            item["app"] = v->get_app_id().substr(0, 192);
            item["active"] = base == core.seat->get_active_view();
            item["minimized"] = v->minimized;
            item["fullscreen"] = v->pending_fullscreen();
            item["tiled"] = v->pending_tiled_edges() != 0;
            item["frame"] = v->should_be_decorated();
            item["parent"] = v->parent ? v->parent->get_id() : 0;
            if (auto output = v->get_output(); output && output->handle && output->handle->name) {
                item["output"] = output->handle->name;
                auto bounds = output->get_layout_geometry();
                item["originX"] = bounds.x;
                item["originY"] = bounds.y;
            }
            auto g = v->get_geometry();
            item["x"] = g.x;
            item["y"] = g.y;
            item["width"] = g.width;
            item["height"] = g.height;
            if (auto output = v->get_output(); output && output->wset())
                item["workspace"] = output->wset()->get_view_main_workspace(v).x;
            if (auto s = v->get_wlr_surface(); s && s->resource) {
                pid_t pid = 0;
                wl_client_get_credentials(wl_resource_get_client(s->resource), &pid, nullptr, nullptr);
                item["pid"] = pid;
#if WF_HAS_XWAYLAND
                if (auto x = wlr_xwayland_surface_try_from_wlr_surface(s)) {
                    item["xid"] = x->window_id;
                    item["menuPid"] = int(x->pid);
                }
#endif
            }
            list.append(item);
            if (list.size() >= 384)
                break;
        }
        Json::StreamWriterBuilder writer;
        writer["indentation"] = "";
        auto body = Json::writeString(writer, state);
        if (send(fd, body.data(), body.size(), MSG_NOSIGNAL) < 0 && errno == EAGAIN)
            change();
    }
    void menuCommand(wayfire_toplevel_view v, const std::string &name) {
        if (paused || inhibited() || v->minimized || core.seat->get_active_view() != v)
            return;
        const auto entry = Commands::lookup(Commands::kind(v->get_app_id()), name);
        auto seat = core.get_current_seat();
        auto surface = v->get_wlr_surface();
        if (!entry || !surface || !seat || seat->keyboard_state.focused_surface != surface ||
            wlr_seat_keyboard_has_grab(seat))
            return;
        auto keyboard = wlr_seat_get_keyboard(seat);
        if (!keyboard || !keyboard->keymap || keyboard->modifiers.depressed ||
            keyboard->modifiers.latched || keyboard->num_keycodes)
            return;
        auto original = keyboard->modifiers;
        auto mods = original;
        for (unsigned i = 0; i < 3; i++) {
            const int indices[] = {2, 0, 3}; // WLR_MODIFIER_CTRL, SHIFT, ALT
            if (!(entry->mods & (1u << i)))
                continue;
            auto bit = keyboard->mod_indexes[indices[i]];
            if (bit >= 32)
                return;
            mods.depressed |= 1u << bit;
        }
        // Send the single fixed accelerator to the exact focused surface,
        // with no global hotkeys, synthetic device, or persistent state.
        auto now = static_cast<uint32_t>(wf::get_current_time());
        wlr_seat_keyboard_send_modifiers(seat, &mods);
        wlr_seat_keyboard_send_key(seat, now, entry->key, WL_KEYBOARD_KEY_STATE_PRESSED);
        wlr_seat_keyboard_send_key(seat, now, entry->key, WL_KEYBOARD_KEY_STATE_RELEASED);
        wlr_seat_keyboard_send_modifiers(seat, &original);
    }
    bool receive() {
        char bytes[96];
        ssize_t n = recv(fd, bytes, sizeof bytes, 0);
        if (n <= 0)
            return n < 0 && errno == EAGAIN;
        std::istringstream input(std::string(bytes, n));
        std::string op;
        unsigned version, id;
        if (!(input >> version >> op >> id) || version != 1)
            return true;
        // Only a visual refresh may run during a lock. No view data is returned.
        if (op == "repaint" && id == 0) {
            scanouts.begin();
            refreshOutputs();
            return true;
        }
        auto out = core.seat->get_active_output();
        if (op == "sync") {
            change();
            return true;
        }
        // Enforce at dispatch, including commands queued before the lock.
        if (paused || inhibited()) {
            change();
            return true;
        }
        if (op == "workspace" || op == "count") {
            if (out && out->wset() && id <= 16) {
                auto ws = out->wset();
                if (op == "count" && id >= 1 && id >= (unsigned)ws->get_workspace_grid_size().width)
                    ws->set_workspace_grid_size({int(id), 1});
                if (op == "workspace" && ws->is_workspace_valid({int(id), 0}))
                    ws->request_workspace({int(id), 0});
            }
            change();
            return true;
        }
        for (auto base : core.get_all_views()) {
            auto v = wf::toplevel_cast(base);
            if (!v || v->get_id() != id || !v->is_mapped() || v->role != wf::VIEW_ROLE_TOPLEVEL)
                continue;
            if (op == "target") {
                int x, y;
                if (auto output = v->get_output(); output && (input >> x >> y)) {
                    auto size = output->get_screen_size();
                    if (x >= 0 && y >= 0 && x < size.width && y < size.height)
                        v->set_minimize_hint({x, y, 42, 42});
                }
                return true;
            }
            if (op == "command") {
                std::string name;
                if (input >> name)
                    menuCommand(v, name);
                return true;
            }
            if (op == "zoom" && !v->pending_fullscreen())
                core.default_wm->tile_request(v, v->pending_tiled_edges() ? 0 : wf::TILED_EDGES_ALL);
            if (op == "focus") {
                if (v->minimized)
                    core.default_wm->minimize_request(v, false);
                core.default_wm->focus_raise_view(base, true);
            }
            if (op == "minimize")
                core.default_wm->minimize_request(v, true);
            if (op == "full")
                core.default_wm->fullscreen_request(v, v->get_output(), !v->pending_fullscreen());
            if (op == "close")
                v->close();
            change();
            break;
        }
        return true;
    }

  public:
    void init() override {
        timer = wl_event_loop_add_timer(
            core.ev_loop,
            [](void *d) {
                static_cast<DanaSession *>(d)->publish();
                return 0;
            },
            this);
        if (!timer)
            return;
        repaintTimer = wl_event_loop_add_timer(
            core.ev_loop,
            [](void *data) {
                static_cast<DanaSession *>(data)->repaintOutputs();
                return 0;
            },
            this);
        core.output_layout->connect(&layoutChanged);
        // Inhibition can change without any new view or keyboard focus event.
        guard = wl_event_loop_add_timer(
            core.ev_loop,
            [](void *data) {
                auto self = static_cast<DanaSession *>(data);
                bool locked = self->inhibited();
                if (locked != self->previouslyInhibited) {
                    self->previouslyInhibited = locked;
                    self->refreshOutputs();
                }
                if (self->paused != locked)
                    self->change();
                wl_event_source_timer_update(self->guard, 250);
                return 0;
            },
            this);
        if (guard)
            wl_event_source_timer_update(guard, 250);
        core.connect(&created);
        core.connect(&gone);
        core.connect(&mini);
        core.connect(&full);
        core.connect(&title);
        core.connect(&focus);
        core.connect(&moved);
        core.connect(&geometry);
        change();
    }
    void fini() override {
        layoutChanged.disconnect();
        if (repaintTimer)
            wl_event_source_remove(repaintTimer);
        repaintTimer = nullptr;
        if (guard)
            wl_event_source_remove(guard);
        guard = nullptr;
        if (timer)
            wl_event_source_remove(timer);
        timer = nullptr;
        disconnect();
    }
};
DECLARE_WAYFIRE_PLUGIN(DanaSession)
