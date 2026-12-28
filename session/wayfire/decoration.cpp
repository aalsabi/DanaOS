// DanaOS window decorations. Scene and transaction lifecycle adapted from
// Wayfire 0.9.0 plugins/decor, copyright 2018 Iliya Bozhinov (LICENSE.wayfire).
#include "wayfire/geometry.hpp"
#include "wayfire/scene-input.hpp"
#include "wayfire/scene-operations.hpp"
#include "wayfire/scene-render.hpp"
#include "wayfire/scene.hpp"
#include "wayfire/signal-provider.hpp"
#include "wayfire/toplevel.hpp"
#include <memory>
#include <fcntl.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>
#define GLM_FORCE_RADIANS
#include <glm/gtc/matrix_transform.hpp>

#include <linux/input-event-codes.h>

#include <wayfire/nonstd/wlroots.hpp>
#include <wayfire/output.hpp>
#include <wayfire/opengl.hpp>
#include <wayfire/core.hpp>
#include <wayfire/util.hpp>
#include <wayfire/view-transform.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/toplevel-view.hpp>
#include "wayfire/object.hpp"

class dana_decoration_node_t;
namespace wf {
/**
 * A decorator object attached as custom data to a toplevel object.
 */
class dana_decorator_t : public wf::custom_data_t {
    wayfire_toplevel_view view;
    std::shared_ptr<dana_decoration_node_t> deco;

    wf::signal::connection_t<wf::view_activated_state_signal> on_view_activated;
    wf::signal::connection_t<wf::view_geometry_changed_signal> on_view_geometry_changed;
    wf::signal::connection_t<wf::view_fullscreen_signal> on_view_fullscreen;

  public:
    void themeChanged();
    wf::wl_timer<false> firstSize;
    dana_decorator_t(wayfire_toplevel_view view);
    ~dana_decorator_t();
    wf::decoration_margins_t get_margins(const wf::toplevel_state_t &state);
};
} // namespace wf

#include "frame.hpp"
#include <wayfire/nonstd/wlroots-full.hpp>
#include <cmath>
#include "layout-menu.hpp"
#include <wayfire/seat.hpp>
#include <wayfire/plugins/grid.hpp>
#include <wayfire/window-manager.hpp>

#include <wayfire/plugins/common/cairo-util.hpp>

#include <cairo.h>

class dana_decoration_node_t : public wf::scene::node_t,
                               public wf::pointer_interaction_t,
                               public wf::touch_interaction_t {
    std::weak_ptr<wf::toplevel_view_interface_t> _view;
    wf::signal::connection_t<wf::view_title_changed_signal> title_set =
        [this](wf::view_title_changed_signal *) {
            if (auto view = _view.lock()) {
                view->damage();
            }
        };

    wf::simple_texture_t texture, popup;
    wf::wl_timer<false> delay;
    bool showing = false, menuDirty = true;
    double popupScale = 0;
    wf::geometry_t menuBox{0, Frame::Height, Frame::MenuWidth, Frame::MenuHeight};

    void hideMenu() {
        delay.disconnect();
        if (!showing)
            return;
        showing = false;
        cached_region ^= menuBox;
        cached_region |= wf::geometry_t{menuBox.x == 0 ? 0 : size.width - Frame::Border, Frame::Height,
                                        Frame::Border, Frame::MenuHeight};
        redraw();
    }

    void offerMenu() {
        if (dialog || size.width < Frame::MenuWidth + Frame::Border ||
            size.height < Frame::Height + Frame::MenuHeight + Frame::Border)
            return;
        delay.set_timeout(430, [this] {
            auto v = _view.lock();
            if (!v || !v->activated || !v->is_mapped() || !v->get_output() ||
                v->get_output()->is_inhibited() || v->pending_fullscreen() || !current_titlebar ||
                hover != Frame::Zoom || pressed != Frame::None || dragging)
                return;
            menuBox.x = Frame::isRTL() ? size.width - Frame::MenuWidth : 0;
            showing = true;
            cached_region |= menuBox;
            // Wayland clients can attach their content node after decoration setup.
            if (parent())
                wf::scene::raise_to_front(shared_from_this());
            redraw();
        });
    }
    Frame::Button hover = Frame::None, pressed = Frame::None;
    bool dragging = false, dirty = true, wasActive = false, wasTiled = false, dialog = false;
    int64_t lastClick = 0;
    wf::point_t point{0, 0}, start{0, 0};
    uint32_t edges = 0;
    std::string lastTitle;
    int current_thickness = Frame::Border, current_titlebar = Frame::Height;
    wf::region_t cached_region;
    wf::dimensions_t size{};

    void redraw() {
        menuDirty = true;
        dirty = true;
        wf::scene::damage_node(shared_from_this(), get_bounding_box());
    }

  public:
    explicit dana_decoration_node_t(wayfire_toplevel_view view) : node_t(false) {
        _view = view->weak_from_this();
        dialog = bool(view->parent);
        view->connect(&title_set);
    }
    wf::point_t get_offset() { return {-current_thickness, -current_titlebar}; }
    void render_scissor_box(const wf::render_target_t &fb, wf::point_t origin, const wlr_box &scissor) {
        auto v = _view.lock();
        if (!v || !current_titlebar || size.width < 1 || size.height < 1)
            return;
        bool tiled = v->pending_tiled_edges() != 0;
        int width = std::clamp(int(size.width * fb.scale), 1, 8192);
        int height = std::clamp(int(Frame::Height * fb.scale), 1, 256);
        auto title = v->get_title().substr(0, 1024);
        OpenGL::render_begin(fb);
        fb.logic_scissor(scissor);
        if (dirty || wasActive != v->activated || wasTiled != tiled || title != lastTitle ||
            texture.width != width || texture.height != height) {
            auto image = Frame::paint(width, height, size.width, title, v->activated, tiled, dialog,
                                      hover, pressed);
            if (cairo_surface_status(image) == CAIRO_STATUS_SUCCESS) {
                cairo_surface_upload_to_texture(image, texture);
                dirty = false;
                wasActive = v->activated;
                wasTiled = tiled;
                lastTitle = title;
            }
            cairo_surface_destroy(image);
        }
        if (texture.tex != GLuint(-1))
            OpenGL::render_texture(texture.tex, fb, {origin.x, origin.y, size.width, Frame::Height},
                                   glm::vec4(1.0f), OpenGL::TEXTURE_TRANSFORM_INVERT_Y);
        if (showing) {
            double scale = std::clamp(double(fb.scale), .5, 4.);
            if (menuDirty || popupScale != scale) {
                auto image = Frame::layoutMenu(scale, hover, tiled, Frame::isRTL());
                if (cairo_surface_status(image) == CAIRO_STATUS_SUCCESS) {
                    cairo_surface_upload_to_texture(image, popup);
                    popupScale = scale;
                    menuDirty = false;
                }
                cairo_surface_destroy(image);
            }
            if (!menuDirty)
                OpenGL::render_texture(popup.tex, fb,
                                       {origin.x + menuBox.x, origin.y + Frame::Height,
                                        Frame::MenuWidth, Frame::MenuHeight},
                                       glm::vec4(1.0f), OpenGL::TEXTURE_TRANSFORM_INVERT_Y);
        }
        OpenGL::render_end();
    }

    std::optional<wf::scene::input_node_t> find_node_at(const wf::pointf_t &at) override {
        if (auto view = _view.lock()) {
            wf::pointf_t local = at - wf::pointf_t{get_offset()};
            if (cached_region.contains_pointf(local) && view->is_mapped()) {
                return wf::scene::input_node_t{
                    .node = this,
                    .local_coords = local,
                };
            }
        }

        return {};
    }

    pointer_interaction_t &pointer_interaction() override { return *this; }

    touch_interaction_t &touch_interaction() override { return *this; }

    class decoration_render_instance_t : public wf::scene::render_instance_t {
        std::shared_ptr<dana_decoration_node_t> self;
        wf::scene::damage_callback push_damage;

        wf::signal::connection_t<wf::scene::node_damage_signal> on_surface_damage =
            [this](wf::scene::node_damage_signal *data) { push_damage(data->region); };

      public:
        decoration_render_instance_t(dana_decoration_node_t *self,
                                     wf::scene::damage_callback push_damage) {
            this->self = std::dynamic_pointer_cast<dana_decoration_node_t>(self->shared_from_this());
            this->push_damage = push_damage;
            self->connect(&on_surface_damage);
        }

        void schedule_instructions(std::vector<wf::scene::render_instruction_t> &instructions,
                                   const wf::render_target_t &target, wf::region_t &damage) override {
            auto our_region = self->cached_region + self->get_offset();
            wf::region_t our_damage = damage & our_region;
            if (!our_damage.empty()) {
                instructions.push_back(wf::scene::render_instruction_t{
                    .instance = this,
                    .target = target,
                    .damage = std::move(our_damage),
                });
            }
        }

        void render(const wf::render_target_t &target, const wf::region_t &region) override {
            for (const auto &box : region) {
                self->render_scissor_box(target, self->get_offset(), wlr_box_from_pixman_box(box));
            }
        }
    };

    void gen_render_instances(std::vector<wf::scene::render_instance_uptr> &instances,
                              wf::scene::damage_callback push_damage,
                              wf::output_t * = nullptr) override {
        instances.push_back(std::make_unique<decoration_render_instance_t>(this, push_damage));
    }

    wf::geometry_t get_bounding_box() override { return wf::construct_box(get_offset(), size); }

    void handle_pointer_enter(wf::pointf_t p) override { handle_pointer_motion(p, 0); }
    void handle_pointer_leave() override {
        hideMenu();
        pressed = hover = Frame::None;
        dragging = false;
        edges = 0;
        lastClick = 0;
        redraw();
    }
    void handle_pointer_motion(wf::pointf_t p, uint32_t) override {
        p -= wf::pointf_t{get_offset()};
        point = {int(p.x), int(p.y)};
        int x = point.x, y = point.y;
        edges = (x < Frame::Border ? WLR_EDGE_LEFT : 0) |
                (x >= size.width - Frame::Border ? WLR_EDGE_RIGHT : 0) |
                (y < Frame::Border ? WLR_EDGE_TOP : 0) |
                (y >= size.height - Frame::Border ? WLR_EDGE_BOTTOM : 0);
        wf::get_core().set_cursor(edges ? wlr_xcursor_get_resize_name(wlr_edges(edges)) : "default");
        auto next = Frame::button(size.width, x, y, dialog);
        if (showing) {
            if (y >= Frame::Height)
                next = Frame::option(x - menuBox.x, y);
            else if (next != Frame::Zoom && (Frame::logicalX(size.width, x) < 40 ||
                                             Frame::logicalX(size.width, x) > 90 || y < 28))
                hideMenu();
        }
        if (hover != next) {
            delay.disconnect();
            if (next == Frame::Zoom && !showing && !dragging)
                offerMenu();
            hover = next;
            redraw();
        }
        if (dragging && (abs(start.x - x) > 3 || abs(start.y - y) > 3)) {
            dragging = false;
            lastClick = 0;
            if (auto v = _view.lock())
                wf::get_core().default_wm->move_request(v);
        }
    }
    void handle_pointer_button(const wlr_pointer_button_event &ev) override {
        if (ev.button == BTN_LEFT)
            click(ev.state == WL_POINTER_BUTTON_STATE_PRESSED);
    }
    void click(bool down) {
        auto v = _view.lock();
        if (!v || !v->is_mapped() || !current_titlebar || !v->get_output() ||
            v->get_output()->is_inhibited())
            return;
        auto &wm = wf::get_core().default_wm;
        if (down) {
            delay.disconnect();
            pressed = hover;
            if (showing && point.y >= Frame::Height && pressed == Frame::None)
                return;
            if (edges) {
                lastClick = 0;
                wm->resize_request(v, edges);
                return;
            }
            if (pressed != Frame::None) {
                lastClick = 0;
                redraw();
                return;
            }
            auto now = wf::get_current_time();
            if (lastClick && now - lastClick < 320 && abs(start.x - point.x) < 5 &&
                abs(start.y - point.y) < 5) {
                lastClick = 0;
                wm->tile_request(v, v->pending_tiled_edges() ? 0 : wf::TILED_EDGES_ALL);
            } else {
                lastClick = now;
                dragging = true;
                start = point;
            }
            return;
        }
        dragging = false;
        auto action = pressed;
        pressed = Frame::None;
        redraw();
        if (action != hover)
            return;
        hideMenu();
        if (action == Frame::Close)
            v->close();
        else if (action == Frame::Minimize)
            wm->minimize_request(v, true);
        else if (action == Frame::FullScreen ||
                 (action == Frame::Zoom && !dialog &&
                  !(wf::get_core().seat->get_keyboard_modifiers() & WLR_MODIFIER_ALT)))
            wm->fullscreen_request(v, v->get_output(), true);
        else if (action == Frame::Zoom || action == Frame::Fill)
            wm->tile_request(v, v->pending_tiled_edges() ? 0 : wf::TILED_EDGES_ALL);
        else if (action == Frame::Left || action == Frame::Right)
            wm->tile_request(v, wf::grid::get_tiled_edges_for_slot(action == Frame::Left
                                                                       ? wf::grid::SLOT_LEFT
                                                                       : wf::grid::SLOT_RIGHT));
    }
    void handle_touch_down(uint32_t t, int id, wf::pointf_t p) override {
        if (id == 0) {
            handle_pointer_motion(p, t);
            click(true);
        }
    }
    void handle_touch_motion(uint32_t t, int id, wf::pointf_t p) override {
        if (id == 0)
            handle_pointer_motion(p, t);
    }
    void handle_touch_up(uint32_t, int id, wf::pointf_t) override {
        if (id == 0) {
            click(false);
            handle_pointer_leave();
        }
    }
    void resize(wf::dimensions_t dims) {
        auto v = _view.lock();
        if (!v)
            return;
        v->damage();
        hideMenu();
        size = dims;
        cached_region.clear();
        auto full = v->toplevel()->current().fullscreen;
        current_titlebar = full ? 0 : Frame::Height;
        current_thickness = full ? 0 : Frame::Border;
        if (!full && size.width > 0 && size.height > Frame::Height) {
            int b = Frame::Border;
            cached_region |= wf::geometry_t{0, 0, size.width, Frame::Height};
            cached_region |= wf::geometry_t{0, Frame::Height, b, size.height - Frame::Height};
            cached_region |=
                wf::geometry_t{size.width - b, Frame::Height, b, size.height - Frame::Height};
            cached_region |= wf::geometry_t{0, size.height - b, size.width, b};
        }
        dirty = true;
        v->damage();
    }
};
wf::dana_decorator_t::dana_decorator_t(wayfire_toplevel_view view) {
    this->view = view;
    deco = std::make_shared<dana_decoration_node_t>(view);
    deco->resize(wf::dimensions(view->get_pending_geometry()));
    wf::scene::add_front(view->get_surface_root_node(), deco);

    view->connect(&on_view_activated);
    view->connect(&on_view_geometry_changed);
    view->connect(&on_view_fullscreen);

    on_view_activated = [this](auto) {
        if (!this->view->activated)
            deco->handle_pointer_leave();
        wf::scene::damage_node(deco, deco->get_bounding_box());
    };

    on_view_geometry_changed = [this](auto) {
        deco->resize(wf::dimensions(this->view->get_geometry()));
    };

    on_view_fullscreen = [this](auto) { deco->resize(wf::dimensions(this->view->get_geometry())); };
}

void wf::dana_decorator_t::themeChanged() {
    // Cancel stale presses or a pending zoom menu on a direction change.
    deco->handle_pointer_leave();
    view->damage();
}

wf::dana_decorator_t::~dana_decorator_t() {
    wf::scene::remove_child(deco);
}

wf::decoration_margins_t wf::dana_decorator_t::get_margins(const wf::toplevel_state_t &state) {
    if (state.fullscreen) {
        return {0, 0, 0, 0};
    }

    const int thickness = Frame::Border;
    const int titlebar = Frame::Height;
    return wf::decoration_margins_t{
        .left = thickness,
        .right = thickness,
        .bottom = thickness,
        .top = titlebar,
    };
}
#include <wayfire/view.hpp>
#include <wayfire/workarea.hpp>
#include <wayfire/workspace-set.hpp>
#include <wayfire/txn/transaction-manager.hpp>

#include "wayfire/core.hpp"
#include "wayfire/plugin.hpp"
#include "wayfire/toplevel-view.hpp"

class DanaFrame : public wf::plugin_interface_t {
    int watch = -1;
    wl_event_source *events = nullptr;
    std::string path;
    void loadMode() {
        int file = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
        if (file < 0)
            return;
        struct stat st{};
        char state = 0;
        bool valid = fstat(file, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == geteuid() &&
                     st.st_size == 1 && read(file, &state, 1) == 1 && state >= '0' && state <= '7';
        close(file);
        if (!valid || Frame::mode == state - '0')
            return;
        Frame::mode = state - '0';
        for (auto base : wf::get_core().get_all_views())
            if (auto view = wf::toplevel_cast(base))
                if (auto frame = view->toplevel()->get_data<wf::dana_decorator_t>())
                    frame->themeChanged();
    }
    void followAppearance() {
        const auto dir = std::getenv("XDG_RUNTIME_DIR");
        if (!dir || *dir != '/')
            return;
        path = std::string(dir) + "/dana-frame-mode";
        watch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        if (watch < 0 || inotify_add_watch(watch, dir, IN_MOVED_TO | IN_CLOSE_WRITE) < 0)
            return;
        events = wl_event_loop_add_fd(
            wf::get_core().ev_loop, watch, WL_EVENT_READABLE,
            [](int fd, uint32_t, void *owner) -> int {
                alignas(inotify_event) char buffer[4096];
                const auto n = read(fd, buffer, sizeof(buffer));
                for (ssize_t offset = 0; offset < n;) {
                    auto e = reinterpret_cast<inotify_event *>(buffer + offset);
                    if ((e->len && !strcmp(e->name, "dana-frame-mode")) || (e->mask & IN_Q_OVERFLOW)) {
                        static_cast<DanaFrame *>(owner)->loadMode();
                        break;
                    }
                    offset += sizeof(inotify_event) + e->len;
                }
                return 0;
            },
            this);
        loadMode();
    }

    wf::signal::connection_t<wf::txn::new_transaction_signal> on_new_tx =
        [this](wf::txn::new_transaction_signal *ev) {
            // For each transaction, we need to consider what happens with participating views
            for (const auto &obj : ev->tx->get_objects()) {
                if (auto toplevel = std::dynamic_pointer_cast<wf::toplevel_t>(obj)) {
                    // First check whether the toplevel already has decoration
                    // In that case, we should just set the correct margins
                    if (auto deco = toplevel->get_data<wf::dana_decorator_t>()) {
                        toplevel->pending().margins = deco->get_margins(toplevel->pending());
                        continue;
                    }

                    // Second case: the view is already mapped, or the transaction does not map it.
                    // The view is not being decorated, so nothing to do here.
                    if (toplevel->current().mapped || !toplevel->pending().mapped) {
                        continue;
                    }

                    // Third case: the transaction will map the toplevel.
                    auto view = wf::find_view_for_toplevel(toplevel);
                    wf::dassert(view != nullptr,
                                "Mapping a toplevel means there must be a corresponding view!");
                    if (should_decorate_view(view)) {
                        adjust_new_decorations(view);
                    }
                }
            }
        };

    wf::signal::connection_t<wf::view_decoration_state_updated_signal> on_decoration_state_changed =
        [this](wf::view_decoration_state_updated_signal *ev) { update_view_decoration(ev->view); };

    // Wayland clients may commit their saved size after the mapping transaction.
    // Only settle oversized initial windows. Never constrain subsequent resizes.
    wf::signal::connection_t<wf::view_mapped_signal> on_mapped = [](wf::view_mapped_signal *ev) {
        auto view = wf::toplevel_cast(ev->view);
        if (!view || !view->get_output() || view->parent || view->pending_fullscreen() ||
            view->pending_tiled_edges())
            return;
        auto deco = view->toplevel()->get_data<wf::dana_decorator_t>();
        if (!deco)
            return;
        deco->firstSize.set_timeout(360, [weak = view->weak_from_this()] {
            auto v = weak.lock();
            if (!v || !v->is_mapped() || !v->get_output() || v->get_output()->is_inhibited() ||
                v->pending_fullscreen() || v->pending_tiled_edges() || v->minimized)
                return;
            auto g = v->get_pending_geometry();
            auto area = v->get_output()->workarea->get_workarea();
            auto minimum = v->toplevel()->get_min_size();
            if ((g.width > area.width || g.height > area.height) &&
                minimum.width + 2 * Frame::Border <= area.width &&
                minimum.height + Frame::Height + Frame::Border <= area.height &&
                g.x < area.x + area.width && g.x + g.width > area.x && g.y < area.y + area.height &&
                g.y + g.height > area.y) {
                g.width = std::min(g.width, area.width);
                g.height = std::min(g.height, area.height);
                v->set_geometry(wf::clamp(g, area));
            }
        });
    };
    wf::signal::connection_t<wf::view_tiled_signal> on_view_tiled = [this](wf::view_tiled_signal *ev) {
        update_view_decoration(ev->view);
    };

  public:
    void init() override {
        followAppearance();
        wf::get_core().connect(&on_decoration_state_changed);
        wf::get_core().tx_manager->connect(&on_new_tx);
        wf::get_core().connect(&on_view_tiled);
        wf::get_core().connect(&on_mapped);

        for (auto &view : wf::get_core().get_all_views()) {
            update_view_decoration(view);
        }
    }

    void fini() override {
        if (events)
            wl_event_source_remove(events);
        if (watch >= 0)
            close(watch);
        Frame::mode = -1;
        for (auto view : wf::get_core().get_all_views()) {
            if (auto toplevel = wf::toplevel_cast(view)) {
                if (!toplevel->toplevel()->get_data<wf::dana_decorator_t>())
                    continue;
                remove_decoration(toplevel);
                wf::get_core().tx_manager->schedule_object(toplevel->toplevel());
            }
        }
    }

    bool should_decorate_view(wayfire_toplevel_view view) {
        return view->should_be_decorated() && view->role == wf::VIEW_ROLE_TOPLEVEL;
    }

    void adjust_new_decorations(wayfire_toplevel_view view) {
        auto toplevel = view->toplevel();

        toplevel->store_data(std::make_unique<wf::dana_decorator_t>(view));
        auto deco = toplevel->get_data<wf::dana_decorator_t>();
        auto &pending = toplevel->pending();
        pending.margins = deco->get_margins(pending);

        if (!pending.fullscreen && !pending.tiled_edges) {
            pending.geometry = wf::expand_geometry_by_margins(pending.geometry, pending.margins);
            if (view->get_output()) {
                pending.geometry =
                    wf::clamp(pending.geometry, view->get_output()->workarea->get_workarea());
            }
        }
    }

    void remove_decoration(wayfire_toplevel_view view) {
        view->toplevel()->erase_data<wf::dana_decorator_t>();
        auto &pending = view->toplevel()->pending();
        if (!pending.fullscreen && !pending.tiled_edges) {
            pending.geometry = wf::shrink_geometry_by_margins(pending.geometry, pending.margins);
        }

        pending.margins = {0, 0, 0, 0};
    }

    void update_view_decoration(wayfire_view view) {
        if (auto toplevel = wf::toplevel_cast(view)) {
            if (should_decorate_view(toplevel) ==
                bool(toplevel->toplevel()->get_data<wf::dana_decorator_t>()))
                return;
            if (should_decorate_view(toplevel)) {
                adjust_new_decorations(toplevel);
            } else {
                remove_decoration(toplevel);
            }

            wf::get_core().tx_manager->schedule_object(toplevel->toplevel());
        }
    }
};

DECLARE_WAYFIRE_PLUGIN(DanaFrame);
