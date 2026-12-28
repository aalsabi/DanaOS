#include <DanaKit/DanaKit.h>
#include <DanaKit/Surface.h>
#include <cmath>
#include "../../kit/appnames.hpp"

#include <gio/gdesktopappinfo.h>
#include <wayland-client.h>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include "../../kit/launcherart.hpp"

using namespace Dana;
using std::string;

namespace {
constexpr auto appId = "org.danaos.Apps";
string text(const char *s) { return s ? s : ""; }
string take(char *s) { string value = text(s); g_free(s); return value; }
string folded(const string &s) { return take(g_utf8_casefold(s.c_str(), -1)); }
string local(const char *en, const char *ar) { return language() == "ar" ? ar : en; }

string iconPath(const string &name) {
    if (name.empty() || name.starts_with("app:") || name.find('/') != string::npos)
        return name;
    if (name.starts_with("org.danaos.")) {
        const auto rendered = string(g_get_user_cache_dir()) + "/danaos/icons/" + name + ".png";
        if (g_file_test(rendered.c_str(), G_FILE_TEST_IS_REGULAR)) return rendered;
    }
    std::vector<string> roots{g_get_user_data_dir()};
    for (auto dir = g_get_system_data_dirs(); *dir; ++dir) roots.emplace_back(*dir);
    for (const auto &root : roots) {
        for (auto size : {"128x128","256x256","512x512","96x96","64x64","scalable","48x48","32x32"}) {
            auto path = root + "/icons/hicolor/" + size + "/apps/" + name +
                        (std::string_view(size) == "scalable" ? ".svg" : ".png");
            if (g_file_test(path.c_str(),G_FILE_TEST_IS_REGULAR)) return path;
        }
        auto path = root + "/pixmaps/" + name + ".png";
        if (g_file_test(path.c_str(),G_FILE_TEST_IS_REGULAR)) return path;
    }
    return name;
}

// Query only the globals published to this client by its own compositor.
// A missing layer-shell global must never create an ordinary desktop window.
bool layerAvailable() {
    if (std::getenv("WAYLAND_SOCKET")) {
        std::cerr << "Apps needs a named Wayland display for its protocol check.\n";
        return false;
    }
    auto display = wl_display_connect(nullptr);
    if (!display) return false;
    auto registry = wl_display_get_registry(display);
    bool available = false;
    static const wl_registry_listener listener{
        [](void *data, wl_registry *, uint32_t, const char *name, uint32_t version) {
            if (std::string_view(name) == "zwlr_layer_shell_v1" && version >= 1)
                *static_cast<bool *>(data) = true;
        },
        [](void *, wl_registry *, uint32_t) {}
    };
    if (registry) {
        if (wl_registry_add_listener(registry, &listener, &available) < 0 ||
            wl_display_roundtrip(display) < 0) available = false;
        wl_registry_destroy(registry);
    }
    wl_display_disconnect(display);
    return available;
}

struct Entry {
    Item item;
    string index;
    std::shared_ptr<GAppInfo> info;
};

std::vector<Entry> catalog(bool arabic, const std::vector<string>& aliases={}) {
    std::vector<Entry> entries;
    GList *apps = g_app_info_get_all();
    for (auto it = apps; it; it = it->next) {
        auto info = G_APP_INFO(it->data);
        string id = text(g_app_info_get_id(info));
        if (id.empty() || id == "local.dana.Apps.desktop" || id == "org.danaos.Apps.desktop" || !g_app_info_should_show(info))
            continue;
        Item item;
        item.id = id;
        item.title = text(g_app_info_get_name(info));
        if (auto icon = g_app_info_get_icon(info)) {
            if (G_IS_THEMED_ICON(icon))
                item.icon = iconPath(text(g_themed_icon_get_names(G_THEMED_ICON(icon))[0]));
            else if (G_IS_FILE_ICON(icon))
                item.icon = take(g_file_get_path(g_file_icon_get_file(G_FILE_ICON(icon))));
        }
        if (item.icon.empty()) item.icon = "application-x-executable";
        if (item.id=="firefox-esr.desktop") item.title="Firefox";
        string index = item.title + " " + id + " " + text(g_app_info_get_display_name(info));
        if (G_IS_DESKTOP_APP_INFO(info)) {
            auto desktop = G_DESKTOP_APP_INFO(info);
            auto file = g_desktop_app_info_get_filename(desktop);
            auto keys = g_key_file_new();
            if (file && g_key_file_load_from_file(keys, file, G_KEY_FILE_KEEP_TRANSLATIONS, nullptr)) {
                auto ar = take(g_key_file_get_string(keys, "Desktop Entry", "Name[ar]", nullptr));
                auto en = take(g_key_file_get_string(keys, "Desktop Entry", "Name", nullptr));
                index += " " + ar + " " + en;
                if (arabic && !ar.empty()) item.title = ar;
            }
            g_key_file_unref(keys);
            for (auto k = g_desktop_app_info_get_keywords(desktop); k && *k; ++k)
                index += " " + string(*k);
        }
        auto key=folded(id);
        const auto terminal=DanaNames::terminalIcon(key);
        if (!terminal.empty()) {
            const auto image=iconPath("org.danaos."+terminal);
            if (image.starts_with("/")) item.icon=image;
        }
        const auto known=DanaNames::arabic(key);
        index+=" "+known;
        if(arabic){
            if (!known.empty()) item.title=known;
            for(const auto &alias:aliases)
                if(alias.starts_with(id+"=") && alias.size()>id.size()+1) {
                    item.title=alias.substr(id.size()+1);
                    break;
                }
            index+=" "+item.title;
        }
        entries.push_back({item, folded(index), std::shared_ptr<GAppInfo>(
            G_APP_INFO(g_object_ref(info)), g_object_unref)});
    }
    g_list_free_full(apps, g_object_unref);
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        return g_utf8_collate(a.item.title.c_str(), b.item.title.c_str()) < 0;
    });
    return entries;
}

int category(const Entry &e) {
    auto info = e.info.get();
    auto c = G_IS_DESKTOP_APP_INFO(info) ? text(g_desktop_app_info_get_categories(G_DESKTOP_APP_INFO(info))) : "";
    auto has = [&](const char *key){ return c.find(key)!=string::npos; };
    if (has("Network") || has("Chat")) return 1;
    if (has("Graphics") || has("Video") || has("Audio") || e.item.id=="org.danaos.Capture.desktop") return 2;
    if (has("Office") || has("Development") || has("TextEditor") || has("FileManager")) return 3;
    if (has("Game")) return 4;
    return 5;
}

struct Browser final : Canvas {
    std::vector<Entry> apps = catalog(isRtl(),Settings::getList("arabicAppNames"));
    std::vector<string> tabs{local("All","الكل"),local("Social","التواصل"),
        local("Photo & Video","الصور والفيديو"),local("Productivity","الإنتاجية"),
        local("Games","الألعاب"),local("Utilities","الأدوات")};
    std::vector<int> suggestions, matches;
    std::vector<std::pair<Rect,int>> hits;
    string query, error;
    LauncherArtwork tiles;
    const string &artwork(int index) {
        const auto &entry=apps[index].item;
        if (entry.id.starts_with("org.danaos.") || !DanaNames::terminalIcon(folded(entry.id)).empty())
            return entry.icon;
        return tiles.resolve(entry.id,entry.icon);
    }
    const string launcherIcon=iconPath(appId);
    Point pointer{};
    int tab=0, selected=-1, hover=-1, cols=6;
    double scroll=0, limit=0, available=0, line=104;
    bool list=false, menu=false, selectAll=false;
    Rect panel;
    bool suggest() const { return !tab && query.empty() && !list; }
    static constexpr int more=100000, toggle=100001, clear=100002, field=100003, cat=100010;
    Browser() {
        list=Settings::getBool("appsList",false);
        setTracking(true);
        setAcceptsFocus(true);
        setAccessible(local("Apps","التطبيقات"));
        auto recent=Settings::getList("dock.recentApps");
        auto pins=Settings::getList("dock.pinned",{"org.danaos.Delver","firefox-esr","org.danaos.Notes","org.danaos.Settings","org.danaos.Software","org.danaos.Preview"});
        recent.insert(recent.end(),pins.begin(),pins.end());
        for (auto &id:recent)
            for (int i=0;i<int(apps.size());++i)
                if (apps[i].item.id==id+".desktop" && std::find(suggestions.begin(),suggestions.end(),i)==suggestions.end())
                    suggestions.push_back(i);
        for (int i=0;i<int(apps.size()) && suggestions.size()<6;++i)
            if (std::find(suggestions.begin(),suggestions.end(),i)==suggestions.end()) suggestions.push_back(i);
        filter();
    }
    void filter() {
        matches.clear(); scroll=0; hover=-1; menu=false; error.clear();
        auto key=folded(query);
        for (int i=0;i<int(apps.size());++i)
            if ((!tab || category(apps[i])==tab) && apps[i].index.find(key)!=string::npos)
                matches.push_back(i);
        selected=query.empty() || matches.empty() ? -1 : 0;
        update();
    }
    void close() { Application::get().exit(); }
    void action(int id) {
        if (id==more) { menu=!menu; update(); return; }
        if (menu && id!=toggle) {menu=false;update();return;}
        if (id==toggle) { list=!list; filter(); return; }
        if (id==clear) { query.clear();filter();return; }
        if (id==field) {focus();selectAll=false;update();return;}
        if (id>=cat) {tab=id-cat;filter();return;}
        if (id<0 || id>=int(apps.size())) return;
        GError *err=nullptr;
        auto info=apps[id].info.get();
        if (G_IS_DESKTOP_APP_INFO(info) && tiles.launchStyled(g_desktop_app_info_get_filename(G_DESKTOP_APP_INFO(info)))) {
            close();return;
        }
        auto context=g_app_launch_context_new();
        auto langs=tiles.languages(apps[id].item.id);
        if (!langs.empty()) {
            g_app_launch_context_setenv(context,"LANGUAGE",langs.c_str());
            auto locale=tiles.messageLocale(langs);
            if (!locale.empty()) {
                g_app_launch_context_unsetenv(context,"LC_ALL");
                g_app_launch_context_setenv(context,"LC_MESSAGES",locale.c_str());
                g_app_launch_context_setenv(context,"LANG",locale.c_str());
            }
        }
        bool launched=g_app_info_launch(info,nullptr,context,&err);
        g_object_unref(context);
        if (launched) close();
        else {
            error=err ? err->message : local("Could not open app","تعذر فتح التطبيق");
            g_clear_error(&err); update();
        }
    }
    int hit(Point at) const {
        for (auto it=hits.rbegin();it!=hits.rend();++it)
            if (it->first.contains(at)) return it->second;
        return -1;
    }
    void mouseMove(const MouseEvent &e) override {
        pointer=e.pos;
        int id=hit(pointer);
        if (id!=hover) {hover=id;update();}
    }
    void mouseLeave() override { hover=-1; update(); }
    void mousePress(const MouseEvent &e) override {
        if (!panel.contains(e.pos)) {close();return;}
        focus();action(hit(e.pos));
    }
    void wheel(Point,double,double dy) override {
        scroll=std::clamp(scroll-dy,0.,limit);hover=-1;update();
    }
    bool keyPress(const KeyEvent &e) override {
        using K=KeyEvent;
        if (e.key==K::Escape) {close();return true;}
        if (e.key==K::Return) {
            if (!matches.empty()) action(matches[std::max(0,selected)]);
            return true;
        }
        if (e.key==K::Up || e.key==K::Down || e.key==K::Left || e.key==K::Right) {
            if (matches.empty()) return true;
            int step=e.key==K::Up ? -cols : e.key==K::Down ? cols : ((e.key==K::Left)!=isRtl() ? -1:1);
            selected=std::clamp(selected<0 ? 0:selected+step,0,int(matches.size())-1);
            double y=(suggest()?150:0)+selected/cols*line;
            scroll=std::clamp(scroll,std::max(0.,y+line-available),std::max(y,y+line-available));
            scroll=std::min(scroll,limit);
            hover=-1; update();return true;
        }
        if (e.key==K::Space && e.text.empty()) {
            query+=" ";filter();return true;
        }
        if (e.key==K::Backspace || e.key==K::Delete) {
            if (selectAll) query.clear();
            else if (!query.empty()) query.resize(g_utf8_prev_char(query.c_str()+query.size())-query.c_str());
        } else {
            auto typed=e.text;
            if (e.modifiers & (Control|Command)) {
                if (folded(typed)=="a") {selectAll=true; update();return true;}
                if (folded(typed)!="v") return false;
                typed=Clipboard::text();
            }
            if (typed.empty() || !g_utf8_validate(typed.c_str(),-1,nullptr)) return false;
            if (selectAll) query.clear();
            for (auto p=typed.c_str();*p && query.size()<256;p=g_utf8_next_char(p))
                if (g_unichar_isprint(g_utf8_get_char(p))) query.append(p,g_utf8_next_char(p)-p);
        }
        selectAll=false;filter();return true;
    }
    void paint(Painter &p,Rect) override {
        hits.clear();
        std::vector<Part> parts;
        const auto &theme=Theme::current();
        const bool dark=theme.dark, rtl=isRtl();
        const auto fg=theme.text, sub=theme.textSecondary, accent=theme.accent;
        const auto wash=Color::hex(dark?0xffffff:0x111827,.085);
        // The compositor filters the backdrop. Keep the application pixels transparent.
        const double tint=std::clamp(theme.glassTint,0.,1.);
        const bool solid=theme.reduceTransparency || theme.increaseContrast;
        const auto vm=std::getenv("DANA_VIRTUAL_DISPLAY");
        const bool unfiltered=vm && std::string_view(vm)=="1";
        const double alpha=solid?1.:unfiltered?.95:(dark?.54:.61)+.22*tint;
        const auto bg=Color::hex(dark?0x181a20:0xf5f7fd,alpha);
        const auto scale=std::clamp(theme.textScale,.85,1.35);
        auto font=[&](double n,Weight weight=Weight::Regular){return Font{n*scale,weight};};
        double w=std::min(788.,size().w-4), h=std::min(654.,size().h-4);
        if (w<230 || h<200) return;
        panel={(size().w-w)/2,(size().h-h)/2,w,h};
        auto box=[&](double x,double y,double width,double height) {
            return Rect{panel.x+(rtl?w-x-width:x),panel.y+y,width,height};
        };
        auto target=[&](Rect r,int id,string name) {
            hits.emplace_back(r,id);
            parts.push_back({name,"button",r,[this,id]{action(id);}});
        };
        // Only shade the perimeter. Stacking full-panel shadows obscures the blur.
        for (int i=1;i<=3;++i) {
            auto shadow=panel.inset(-i*.5); shadow.y+=.5;
            p.strokeRoundedRect(shadow,26+i*.5,Color::hex(0,.085),1);
        }
        p.fillRoundedRect(panel,26,bg);
        if (!solid)
            p.fillGradient(panel,26,Color::hex(0xffffff,dark?.075:.20),Color::hex(0x879bcf,.04));
        p.strokeRoundedRect(panel.inset(.5),26,Color::hex(0xffffff,dark?.30:.84),1);
        p.strokeRoundedRect(panel.inset(1.5),25,Color::hex(0x202940,dark?.13:.09),1);
        p.save();p.clip(panel,26);
        auto search=box(8,7,w-16,54);
        p.fillRoundedRect(search,21,Color::hex(dark?0x080a10:0xe3e5ee,dark?.24:.44));
        p.strokeRoundedRect(search.inset(.5),21,Color::hex(0xffffff,dark?.09:.45),1);
        auto lens=box(26,23,19,19);
        p.strokeRoundedRect(lens,10,sub,2.4);
        p.line({lens.x+16,lens.y+16},{lens.x+23,lens.y+23},sub,2.6);
        auto badge=box(63,18,33,33);
        if (launcherIcon!=appId) p.icon(launcherIcon,badge);
        else {
            p.fillGradient(badge,9,Color::hex(0x328fff),Color::hex(0x4831a8));
            constexpr int colors[]{0xff696e,0xffcf52,0x58df90,0x5edafa,0xf9fcfe,0xef7bce,0xe4a7ff,0x8fb0ff,0x67e0dd};
            for(int i=0;i<9;i++) p.fillRoundedRect({badge.x+6+(i%3)*7.,badge.y+6+(i/3)*7.,6,6},2,Color::hex(colors[i]));
        }
        auto input=box(106,10,w-175,48);
        if (selectAll && !query.empty()) p.fillRoundedRect(input,6,accent.alpha(.32));
        p.text(input,query.empty()?local("Applications","التطبيقات"):query,font(23,Weight::Medium),query.empty()?sub:fg,Align::Leading);
        if(query.empty()) {
            auto caret=box(100,22,2,25);p.fillRoundedRect(caret,1,accent);
        }
        target(search,field,local("Search apps","بحث"));
        if(!query.empty()) {
            auto x=box(w-55,22,24,24);
            p.fillEllipse(x,wash);
            p.line({x.x+7,x.y+7},{x.x+17,x.y+17},sub,1.6);
            p.line({x.x+17,x.y+7},{x.x+7,x.y+17},sub,1.6);
            target(x,clear,local("Clear","مسح"));
        }
        double offset=20;
        int shown=0;
        double needed=0;
        for (int i=0;i<int(tabs.size());++i) {
            if (i && std::none_of(apps.begin(),apps.end(),[i](auto &a){return category(a)==i;})) continue;
            ++shown;
            needed+=p.measure(tabs[i],font(14,Weight::Medium)).w+26;
        }
        const bool compact=needed>w-86;
        const double tabWidth=(w-86)/shown;
        for (int i=0;i<int(tabs.size());++i) {
            if (i && std::none_of(apps.begin(),apps.end(),[i](auto &a){return category(a)==i;})) continue;
            auto f=font(compact?12:14,Weight::Medium);
            double length=compact?tabWidth-2:p.measure(tabs[i],f).w+24;
            auto r=box(offset,73,length,30);
            if (tab==i || hover==cat+i) p.fillRoundedRect(r,15,tab==i?accent:wash);
            p.text(r,tabs[i],f,tab==i?Color::hex(0xffffff):sub,Align::Center,compact);
            target(r,cat+i,tabs[i]);offset+=length+2;
        }
        auto dots=box(w-53,73,32,30);
        if(hover==more || menu) p.fillRoundedRect(dots,14,wash);
        for(int i=0;i<3;i++) p.fillEllipse({dots.x+6+i*8.,dots.y+13,4,4},sub);
        target(dots,more,local("More","المزيد"));
        cols=list?1:std::clamp(int((w-36)/(116*scale)),1,6);
        double cell=(w-38)/cols;
        line=list?51:105*scale;
        double top=113;
        available=h-top-14;
        const bool suggested=suggest() && !suggestions.empty();
        double extra=suggested?45+line:0;
        limit=std::max(0.,extra+std::ceil(double(matches.size())/cols)*line-available);
        scroll=std::min(scroll,limit);
        p.save();p.clip(box(0,top,w,available));
        auto tile=[&](int id,int col,double y,bool active) {
            if (y+line<=top || y>=top+available) return;
            auto &a=apps[id].item;
            auto r=box(19+cell*col,y,cell,line);
            auto clipped=r;
            clipped.y=std::max(r.y,panel.y+top);
            clipped.h=std::min(r.y+r.h,panel.y+top+available)-clipped.y;
            target(clipped,id,a.title);
            if (active || (hover==id && clipped.contains(pointer))) p.fillRoundedRect(r.inset(3,2),14,active?accent.alpha(.23):wash);
            double side=list?36:std::min(62.,cell-16.);
            auto icon=box(19+cell*col+(list?12:(cell-side)/2),y+(list?7:9),side,side);
            p.icon(artwork(id),icon);
            auto label=list?box(80,y,w-112,line):box(23+cell*col,y+side+12,cell-8,line-side-14);
            p.text(label,a.title,font(list?15:13,Weight::Medium),fg,list?(Align::Leading):Align::Center,!list);
        };
        double y=top-scroll;
        if (suggested) {
            p.text(box(30,y,w-60,25),local("Suggestions","اقتراحات"),font(14,Weight::Semibold),sub,Align::Leading);
            for (int i=0;i<std::min(cols,int(suggestions.size()));++i) tile(suggestions[i],i,y+25,false);
            p.fillRect(box(30,y+line+33,w-60,1),fg.alpha(.12));y+=extra;
        }
        for(int i=0;i<int(matches.size());++i) tile(matches[i],i%cols,y+(i/cols)*line,selected==i);
        if(matches.empty()) p.text(box(24,top+40,w-48,50),local("No results","لا توجد نتائج"),font(17),sub,Align::Center);
        p.restore();
        if(limit>0) {
            auto len=available*available/(limit+available);
            p.fillRoundedRect(box(w-10,top+(available-len)*scroll/limit,4,len),2,fg.alpha(.24));
        }
        if(menu) {
            auto r=box(w-196,105,174,86);
            p.fillRoundedRect(r.inset(-3),16,Color::hex(0,.12));
            p.fillRoundedRect(r,14,Color::hex(dark?0x393a3f:0xffffff));
            for(int i=0;i<2;i++) {
                auto row=box(w-190,110+i*38,162,37);
                auto label=i?local("List","قائمة"):local("Grid","شبكة");
                int id=i==int(list)?more:toggle;
                if(i==int(list)) p.fillRoundedRect(row,10,accent.alpha(.17));
                p.text(row.inset(14,0),(i==int(list)?"✓   ":"     ")+label,font(15),fg);
                target(row,id,label);
            }
        }
        if(!error.empty()) p.text(box(20,h-54,w-40,44),error,font(14),theme.danger,Align::Center);
        p.restore();
        setParts(std::move(parts));
    }
};
}

int main(int argc,char **argv) {
    if (argc==2 && (std::string_view(argv[1])=="--list" || std::string_view(argv[1])=="--list-ar")) {
        for (auto &e:catalog(std::string_view(argv[1])=="--list-ar")) std::cout<<e.item.id<<"\t"<<e.item.title<<'\n';
        return 0;
    }
    bool probe=argc==2 && std::string_view(argv[1])=="--probe";
    bool test=argc==3 && std::string_view(argv[1])=="--snapshot";
    string path=test?argv[2]:"";
    if (!test) {
        if (!layerAvailable()) {
            std::cerr << "Apps: this session does not advertise zwlr_layer_shell_v1 to Apps. "
                         "No xdg-shell window was created.\n";
            return 78;
        }
        if (argc==2 && std::string_view(argv[1])=="--check-layer") {
            std::cout << "zwlr_layer_shell_v1 available\n";
            return 0;
        }
        // Require the dedicated Qt backend. Do not inherit a shell fallback list.
        setenv("QT_QPA_PLATFORM","wayland",1);
        setenv("QT_WAYLAND_SHELL_INTEGRATION","layer-shell",1);
    } else {
        setenv("QT_QPA_PLATFORM","offscreen",1);
    }
    if(test || probe) argc=1;
    Application app(argc,argv,{test?"org.danaos.Apps.Test":appId,"Apps",appId,false,!test,false,true});
    auto view=std::make_shared<Browser>();
    Surface::Options o;
    o.scope="dana-apps";
    o.layer=Layer::Overlay;
    o.reserve=-1;
    o.keyboard=Keyboard::Exclusive;
    // Limit compositor blur to the panel, including on smaller outputs.
    o.size={792,658};
    if (!test) {
        for (const auto &screen : screens()) {
            if (screen.geometry.w>0 && screen.geometry.h>0) {
                o.size.w=std::clamp(screen.geometry.w-32.,260.,792.);
                o.size.h=std::clamp(screen.geometry.h-132.,240.,658.);
            }
            if (screen.primary) break;
        }
    }
    // Keep the layer-shell backend process-local. Child applications need their own roles.
    auto surface=Surface::create(o,view);
    unsetenv("QT_WAYLAND_SHELL_INTEGRATION");
    if (!surface) return 1;
    surface->onDismiss([&]{app.exit();});
    surface->show();
    view->focus();
    bool hadFocus=false;
    auto focusWatch=Timer::repeating(180,[&]{
        if (test || probe) return;
        if (surface->hasKeyboard()) hadFocus=true;
        else if (hadFocus) app.exit();
    });
    auto timer=Timer::once(probe?800:300,[&]{
        view->focus();
        if (probe) {
            std::cout << "Keyboard=" << surface->hasKeyboard() << " panel=" << view->panel.w << "x" << view->panel.h << std::endl;
            app.exit(surface->hasKeyboard() && view->panel.w>0 ? 0 : 1);
            return;
        }
        if (!test) return;
        bool ok=surface->snapshot(path);
        view->action(Browser::more);
        const bool wasList=view->list;
        view->action(Browser::toggle);
        ok=ok && view->list!=wasList;
        view->action(Browser::cat+5);
        ok=ok && view->tab==5;
        view->action(Browser::cat);
        view->keyPress({KeyEvent::Other,"D"});
        view->keyPress({KeyEvent::Backspace,{}});
        ok=ok && view->query.empty();
        view->query="ملاحظات";view->filter();
        bool match=!view->matches.empty();
        view->query="DanaNotes";view->filter();
        match=match && !view->matches.empty();
        std::cout<<view->apps.size()<<" apps, search="<<match<<", dark="<<Theme::current().dark<<std::endl;
        app.exit(ok && match?0:1);
    });
    return app.run();
}
