// DanaKit — application lifecycle, documents, settings, localisation and timing.
#pragma once
#include "Window.h"

namespace Dana {

struct AppInfo {
    std::string id;      ///< reverse-DNS; must match the .desktop file name
    std::string name;    ///< display name, translated with tr()
    std::string icon;
    bool documentBased = false; ///< stays available after its last window closes
    bool singleInstance = true;
    bool permanent = false; ///< part of the session: it has no Quit command and stays when asked to quit
    bool agent = false;  ///< no menus, no Dock presence (shell components)
};

class DANA_API Application {
public:
    struct Impl;
    Application(int& argc, char** argv, AppInfo);
    ~Application();
    Application(const Application&) = delete;
    static Application& get();
    const AppInfo& info() const;
    const std::vector<std::string>& arguments() const;

    /// Returns the process exit code. Hands over to a running instance when there is one.
    int run();
    /// Graceful: every window may veto. Cancelling keeps all documents open.
    void quit();
    /// Leaves without asking. For agents and tests.
    void exit(int code = 0);

    std::vector<WindowPtr> windows() const;
    WindowPtr activeWindow() const;
    /// Builds the full menu bar for the active context (application, custom, Edit, Window).
    std::vector<MenuPtr> menuBar() const;
    void setMenus(std::vector<MenuPtr>);
    /// Adds entries to the application menu, above Services/Hide.
    void setApplicationMenuItems(std::vector<ActionPtr>);
    /// Edit-menu commands used when no window is active, for applications that also own the desktop.
    void setEditCommands(Window::EditCommands);
    /// Finds and runs a published command. Fails when `context` is no longer the active window.
    bool invoke(const std::string& actionId, uint64_t context);
    /// Re-publish menus after state read by validators changed.
    void menusChanged();

    Signal<>& reopen();     ///< Dock click or activation with no window open
    Signal<>& newWindow();
    /// Absolute paths, plus any command-line options (they start with '-'), also when a second launch hands over.
    Signal<const std::vector<std::string>&>& openFiles();

    static std::string dataDir();   ///< per-application, private
    static std::string configDir();
    static std::string stateDir();
    Impl* impl_() const { return d.get(); } ///< internal
private:
    std::unique_ptr<Impl> d;
};

/// A document with atomic saving, an edited flag and crash recovery.
class DANA_API Document : public std::enable_shared_from_this<Document> {
public:
    using Read = std::function<std::string()>;
    using Write = std::function<void(const std::string&)>;
    /// `read` returns the current contents, `write` replaces them in the user interface.
    static std::shared_ptr<Document> create(Read read, Write write);
    ~Document();
    /// Ties edited state, title and the close confirmation to a window.
    void attach(WindowPtr);
    bool open(const std::string& path, std::string* error = nullptr);
    /// Saves to the current path, or asks for one. `done(true)` only after the data is on disk.
    void save(std::function<void(bool)> done = {});
    void saveAs(std::function<void(bool)> done = {});
    bool saveTo(const std::string& path, std::string* error = nullptr);
    void touch(); ///< call on every edit
    bool edited() const;
    const std::string& path() const;
    std::string displayName() const;
    /// Unsaved work left by a crash; each entry can be restored once.
    static std::vector<std::string> recoverable();
    bool restore(const std::string& recoveryFile);
private:
    Document();
    struct Impl;
    std::unique_ptr<Impl> d;
};

/// Desktop-wide preferences, stored atomically as JSON data and watched for changes.
class DANA_API Settings {
public:
    static std::string getString(const std::string& key, const std::string& fallback = {});
    static double getNumber(const std::string& key, double fallback = 0);
    static bool getBool(const std::string& key, bool fallback = false);
    static std::vector<std::string> getList(const std::string& key, const std::vector<std::string>& fallback = {});
    static bool set(const std::string& key, const std::string&);
    static bool set(const std::string& key, const char* v) { return set(key, std::string(v)); }
    static bool set(const std::string& key, double);
    static bool set(const std::string& key, bool);
    static bool set(const std::string& key, const std::vector<std::string>&);
    static Signal<>& changed();
};

/// The clipboard. Files travel as text/uri-list, so other applications understand them.
class DANA_API Clipboard {
public:
    static std::string text();
    static void setText(const std::string&);
    static std::vector<std::string> files();
    static void setFiles(const std::vector<std::string>& paths);
    static void setImage(const Image&);
    static Signal<>& changed();
};

/// Reports, at most every 100 ms, that something inside one folder changed.
class DANA_API FolderWatch {
public:
    static std::shared_ptr<FolderWatch> create(const std::string& folder, std::function<void()>);
    ~FolderWatch();
private:
    FolderWatch();
    struct Impl;
    std::unique_ptr<Impl> d;
};

/// Translates an English source string. Catalogues are JSON data files.
DANA_API std::string tr(const std::string& english);
/// A number with its noun: counted(3, "%1 item", "%1 items"). The catalogue may give each plural form of a language under "%1 items|few" and the like.
DANA_API std::string counted(long long n, const std::string& one, const std::string& many);
/// The size of a file or a disk in decimal units, as file managers show it: "1 byte", "340 KB", "2.4 GB".
DANA_API std::string sizeText(double bytes);
DANA_API std::string language(); ///< "ar", "en"
DANA_API bool isRtl();

class DANA_API Timer {
public:
    static std::shared_ptr<Timer> repeating(int ms, std::function<void()>);
    static std::shared_ptr<Timer> once(int ms, std::function<void()>);
    ~Timer();
    void stop();
    void restart();
private:
    Timer();
    struct Impl;
    std::unique_ptr<Impl> d;
};

/// Time-based animation. to() may be called mid-flight; it continues from the current value.
class DANA_API Animation {
public:
    static std::shared_ptr<Animation> create(double value, std::function<void(double)> step);
    ~Animation();
    void to(double target, int ms, std::function<void()> done = {});
    void jump(double value);
    double value() const;
    bool running() const;
private:
    Animation();
    struct Impl;
    std::unique_ptr<Impl> d;
};

/// Runs `work` on a worker thread and `done` on the interface thread. Set the token to cancel.
using CancelToken = std::shared_ptr<bool>;
DANA_API CancelToken runAsync(std::function<void()> work, std::function<void()> done = {});
/// Queues a call on the interface thread, from any thread.
DANA_API void post(std::function<void()>);

} // namespace Dana
