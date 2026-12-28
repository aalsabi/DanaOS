// DanaKit — windows, sheets, dialogs and popovers.
#pragma once
#include "View.h"

namespace Dana {

class DANA_API Window : public std::enable_shared_from_this<Window> {
public:
    struct Impl;
    enum class Close { Allow, Deny }; ///< Deny keeps the window; the handler may call close(true) later
    static std::shared_ptr<Window> create(const std::string& title, Size = {820, 540});
    ~Window();
    Window(const Window&) = delete;

    uint64_t id() const; ///< unique for the life of the process; never reused
    void setTitle(const std::string&);
    std::string title() const;
    void setSubtitle(const std::string&);
    void setContent(ViewPtr);
    void setToolbar(std::shared_ptr<Toolbar>);
    void setSidebar(std::shared_ptr<Sidebar>);
    void setSidebarVisible(bool);
    bool sidebarVisible() const;
    void setMinimumSize(Size);
    void setResizable(bool);
    Size size() const;
    /// Menus shown between the application menu and Window. Without them the application menus are used.
    void setMenus(std::vector<MenuPtr>);
    /// Lets the standard Edit menu act on this window's own content when no text field has focus.
    /// Verbs: undo redo cut copy paste selectAll find.
    struct EditCommands { std::function<bool(const std::string& verb)> can; std::function<void(const std::string& verb)> run; };
    void setEditCommands(EditCommands);
    /// Marks unsaved changes (dot in the close button).
    void setEdited(bool);
    bool edited() const;

    void show();
    void activate();
    void minimize();
    void toggleFullScreen();
    bool isActive() const;
    bool isOpen() const;
    /// Asks the close handler first unless `force`.
    bool close(bool force = false);
    void onCloseRequest(std::function<Close()>);
    Signal<>& closed();
    Signal<>& activated();
    /// Renders the window's own contents to a PNG (no compositor effects).
    bool snapshot(const std::string& path);
    Impl* impl() const { return d.get(); }
private:
    Window();
    std::unique_ptr<Impl> d;
};
using WindowPtr = std::shared_ptr<Window>;

/// Panel attached to a window. It blocks that window only.
class DANA_API Sheet : public std::enable_shared_from_this<Sheet> {
public:
    static std::shared_ptr<Sheet> present(WindowPtr, ViewPtr content, Size = {420, 0}, std::function<void()> cancelled = {});
    ~Sheet();
    void dismiss();
private:
    Sheet();
    struct Impl;
    std::unique_ptr<Impl> d;
};

class DANA_API Dialog {
public:
    /// Buttons are listed from the default one. The callback receives its index; Escape selects `escape`,
    /// by itself the one called Cancel, or else the last. It must never be the one that does harm.
    static void message(WindowPtr, const std::string& title, const std::string& text, const std::vector<std::string>& buttons, std::function<void(int)>, bool destructive = false, int escape = -1);
    /// Takes the open question away without an answer, when what it asked about is over.
    static void withdraw(WindowPtr);
    static void prompt(WindowPtr, const std::string& title, const std::string& value, const std::string& confirm, std::function<void(const std::string&)>);
    /// Both panels answer once: with the chosen path, or with an empty one when they were cancelled.
    static void openFile(WindowPtr, const std::string& directory, std::function<void(const std::string& path)>);
    static void saveFile(WindowPtr, const std::string& suggested, std::function<void(const std::string& path)>);
};

class DANA_API Popover : public std::enable_shared_from_this<Popover> {
public:
    static std::shared_ptr<Popover> show(View& anchor, Rect, ViewPtr content, std::function<void()> closed = {});
    ~Popover();
    void close();
private:
    Popover();
    struct Impl;
    std::unique_ptr<Impl> d;
};

} // namespace Dana
