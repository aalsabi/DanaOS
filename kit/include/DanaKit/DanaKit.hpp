#pragma once
#include <functional>
#include <memory>
#include <string>
namespace Dana {
using String = std::string; // UTF-8
struct Action {
    String id, menu, label, shortcut;
    std::function<void()> invoke;
};
enum class Tool { Delver, Notes, Preview, Settings, Capture, Software, Disks, Camera };
class Application {
    struct Impl;
    std::unique_ptr<Impl> impl;

  public:
    Application(int &argc, char **argv, String id, String name);
    ~Application();
    int run();
    int launch(Tool);
    static void quit();
};
class Window {
    struct Impl;
    std::unique_ptr<Impl> impl;

  public:
    explicit Window(String title, int width = 680, int height = 520);
    ~Window();
    void show();
    void title(String);
    void action(Action);
    void enable(const String &id, bool enabled);
    void addButton(String label, std::function<void()> clicked);
    void addTextField(String hint, std::function<void(String)> changed, bool secure = false);
    void addSwitch(String label, bool initial, std::function<void(bool)> changed);
    void addSlider(int value, std::function<void(int)> changed);
    void addEditor(String initial = {});
    void setText(String text);
    String text() const;
    void confirmClose(std::function<bool()>);
    void message(String title, String body);
    bool open();
    bool save();
};
} // namespace Dana
