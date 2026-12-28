// DanaKit — commands shared by menus, shortcuts, buttons and search.
#pragma once
#include "Core.h"

namespace Dana {

/// Identifies the window (and therefore document) a command was offered for. 0 = application scope.
struct ActionContext { uint64_t window = 0; };

class DANA_API Action {
public:
    using Handler = std::function<void(const ActionContext&)>;
    /// `shortcut` is written with role names: "Command+Shift+S", "Control+Command+F", "Command+,".
    static std::shared_ptr<Action> create(std::string id, std::string title, std::string shortcut, Handler h);
    static std::shared_ptr<Action> create(std::string id, std::string title, Handler h) { return create(std::move(id), std::move(title), {}, std::move(h)); }
    ~Action();

    const std::string& id() const;
    const std::string& title() const;
    const std::string& shortcut() const;
    const std::string& icon() const;
    bool enabled() const;
    bool checkable() const;
    bool checked() const;

    Action& setTitle(std::string);
    Action& setIcon(std::string);
    Action& setEnabled(bool);
    Action& setChecked(bool);
    /// Evaluated each time menus are published, so state follows the current selection.
    Action& setValidator(std::function<bool()>);
    /// A second key for the same command, such as Space beside Command+Y. Menus show the first one.
    Action& setSecondShortcut(std::string);
    const std::string& secondShortcut() const;
    /// Takes this command's place in an open menu while Option is held.
    Action& setAlternate(std::shared_ptr<Action>);
    const std::shared_ptr<Action>& alternate() const;

    /// Runs the command. Returns false when disabled.
    bool trigger(const ActionContext& = {});
    Signal<>& changed();
private:
    Action();
    struct Impl;
    std::unique_ptr<Impl> d;
};
using ActionPtr = std::shared_ptr<Action>;

class DANA_API Menu : public std::enable_shared_from_this<Menu> {
public:
    struct Entry { ActionPtr action; std::shared_ptr<Menu> submenu; }; ///< both null = separator
    static std::shared_ptr<Menu> create(std::string title = {});
    ~Menu();
    Menu& add(ActionPtr);
    Menu& addSeparator();
    Menu& addMenu(std::shared_ptr<Menu>);
    void clear();
    const std::string& title() const;
    const std::vector<Entry>& entries() const;
    /// Show as a context menu at a point in global coordinates (or relative to the pointer's surface).
    void popup(Point global, std::function<void()> closed = {});
    /// Opens relative to a surface; used by the menu bar. `below` is in the surface's coordinates.
    void popupFrom(class View& anchor, Rect below, std::function<void()> closed = {});
    void close();
    bool isOpen() const;
    /// Left (-1) or Right (+1) pressed where the menu itself has no use for it; lets a menu bar move on.
    void onSideways(std::function<void(int)>);
private:
    Menu();
    struct Impl;
    std::unique_ptr<Impl> d;
};
using MenuPtr = std::shared_ptr<Menu>;

} // namespace Dana
