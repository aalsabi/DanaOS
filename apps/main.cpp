#include <DanaKit/DanaKit.hpp>
int main(int argc, char **argv) {
    Dana::Application app(argc, argv, APP_ID, APP_NAME);
    return app.launch(Dana::Tool::APP_TOOL);
}
