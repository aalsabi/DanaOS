#include <DanaKit/DanaKit.hpp>
int main(int argc, char **argv) {
    Dana::Application app(argc, argv, "org.danaos.Example", "Editor");
    Dana::Window window("Editor");
    window.addEditor("مرحبًا بك في DanaOS\n");
    window.action({"file.open", "File", "Open", "Meta+O", [&] { window.open(); }});
    window.action({"file.save", "File", "Save", "Meta+S", [&] { window.save(); }});
    window.addButton("Save / حفظ", [&] { window.save(); });
    window.show();
    return app.run();
}
