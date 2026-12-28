#pragma once
#include <algorithm>
#include <string>
#include <string_view>
#include <utility>

// IDs are used only to choose a display label. Never use a translated label
// to select an executable, a desktop file, a D-Bus owner or a window.
namespace DanaNames {
inline std::string terminalIcon(std::string_view key) {
    if (key.ends_with(".desktop"))
        key.remove_suffix(8);
    if (key == "foot")
        return "Terminal";
    if (key == "footclient" || key == "foot-client")
        return "TerminalClient";
    if (key == "footserver" || key == "foot-server")
        return "TerminalServer";
    return {};
}
// Wayland app IDs often differ from Flatpak export names. These aliases are
// presentation only. Never change the ID used for focus or action delivery.
struct AppIdentity {
    std::string_view window, desktop;
    const char *english, *arabic;
};
inline const AppIdentity *identity(std::string_view key) {
    if (key.ends_with(".desktop"))
        key.remove_suffix(8);
    if (key == "google-chrome-stable")
        key = "google-chrome";
    if (key == "vscodium")
        key = "codium";
    static constexpr AppIdentity apps[] = {
        {"google-chrome", "com.google.Chrome", "Google Chrome", "جوجل كروم"},
        {"brave-browser", "com.brave.Browser", "Brave", "بريف"},
        {"microsoft-edge", "com.microsoft.Edge", "Microsoft Edge", "مايكروسوفت إيدج"},
        {"code", "com.visualstudio.code", "Visual Studio Code", "فيجوال ستوديو كود"},
        {"codium", "com.vscodium.codium", "VSCodium", "في إس كوديوم"}};
    // All callers use lowercase IDs. Exported filenames require original case.
    const auto same = [](char lower, char ch) {
        return lower == (ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : ch);
    };
    for (const auto &app : apps)
        if (key == app.window ||
            std::equal(key.begin(), key.end(), app.desktop.begin(), app.desktop.end(), same))
            return &app;
    return nullptr;
}
inline std::string arabic(std::string_view key) {
    if (key.ends_with(".desktop"))
        key.remove_suffix(8);
    if (key.starts_with("org.danaos."))
        key.remove_prefix(11);
    if (key.starts_with("dana-"))
        key.remove_prefix(5);
    if (auto app = identity(key))
        return app->arabic;
    using Pair = std::pair<std::string_view, const char *>;
    static constexpr Pair names[] = {{"apps", "التطبيقات"},
                                     {"delver", "الملفات"},
                                     {"settings", "إعدادات النظام"},
                                     {"notes", "الملاحظات"},
                                     {"preview", "المعاينة"},
                                     {"capture", "التقاط الشاشة"},
                                     {"messages", "الرسائل"},
                                     {"calls", "مكالمات دانة"},
                                     {"phone", "الهاتف"},
                                     {"contacts", "جهات الاتصال"},
                                     {"find", "العثور"},
                                     {"mirror", "مرآة دانة"},
                                     {"assistant", "مساعد دانة"},
                                     {"calendar", "تقويم دانة"},
                                     {"reminders", "تذكيرات دانة"},
                                     {"board", "السبورة"},
                                     {"journal", "يوميات دانة"},
                                     {"sticky", "الملصقات"},
                                     {"editor", "محرّر دانة"},
                                     {"dictionary", "قاموس دانة"},
                                     {"calculator", "حاسبة دانة"},
                                     {"clock", "ساعة دانة"},
                                     {"weather", "طقس دانة"},
                                     {"maps", "خرائط دانة"},
                                     {"stocks", "الأسهم"},
                                     {"passwords", "كلمات مرور دانة"},
                                     {"shortcuts", "اختصارات دانة"},
                                     {"memos", "مذكرات دانة الصوتية"},
                                     {"music", "موسيقى دانة"},
                                     {"podcasts", "بودكاست دانة"},
                                     {"photos", "صور دانة"},
                                     {"studio", "استوديو دانة"},
                                     {"player", "مشغّل دانة"},
                                     {"dvd", "مشغّل أقراص الفيديو"},
                                     {"activity", "مراقب النشاط"},
                                     {"console", "سجلات دانة"},
                                     {"hardware", "معلومات النظام"},
                                     {"migration", "مساعد النقل"},
                                     {"sharing", "مشاركة الشاشة"},
                                     {"print", "مركز الطباعة"},
                                     {"fonts", "دفتر الخطوط"},
                                     {"import", "استيراد الصور والمسح الضوئي"},
                                     {"midi", "إعداد الصوت وMIDI"},
                                     {"bluetooth", "تبادل الملفات بالبلوتوث"},
                                     {"profiles", "إدارة الألوان"},
                                     {"picker", "مقياس الألوان"},
                                     {"directory", "خدمات الدليل"},
                                     {"grapher", "راسم المعادلات"},
                                     {"batch", "المهام المتقدمة"},
                                     {"script", "محرّر السكربتات"},
                                     {"reader", "قارئ الشاشة"},
                                     {"camera", "كاميرا دانة"},
                                     {"disks", "أداة الأقراص"},
                                     {"software", "متجر البرامج"},
                                     {"shell", "سطح المكتب"},
                                     {"foot", "الطرفية"},
                                     {"footclient", "عميل الطرفية"},
                                     {"foot-client", "عميل الطرفية"},
                                     {"footserver", "خادم الطرفية"},
                                     {"foot-server", "خادم الطرفية"},
                                     {"firefox", "فايرفوكس"},
                                     {"firefox-esr", "فايرفوكس"},
                                     {"org.mozilla.firefox", "فايرفوكس"},
                                     {"chromium", "كروميوم"},
                                     {"chromium-browser", "كروميوم"},
                                     {"org.chromium.chromium", "كروميوم"},
                                     {"electron", "إلكترون"},
                                     {"org.kde.kcalc", "الآلة الحاسبة"},
                                     {"org.kde.kwrite", "محرّر النصوص"},
                                     {"org.kde.okular", "قارئ المستندات"},
                                     {"org.gnome.calculator", "الحاسبة"},
                                     {"org.gnome.clocks", "الساعات"},
                                     {"org.gnome.texteditor", "محرّر النصوص"},
                                     {"org.gnome.nautilus", "مدير الملفات"},
                                     {"org.videolan.vlc", "مشغّل الوسائط في إل سي"},
                                     {"vlc", "مشغّل الوسائط في إل سي"},
                                     {"org.telegram.desktop", "تيليجرام"},
                                     {"org.telegram", "تيليجرام"},
                                     {"telegramdesktop", "تيليجرام"},
                                     {"org.libreoffice.libreoffice", "ليبر أوفيس"},
                                     {"libreoffice-writer", "معالج النصوص"},
                                     {"libreoffice-calc", "جداول البيانات"},
                                     {"libreoffice-impress", "العروض التقديمية"},
                                     {"org.gimp.gimp", "جيمب"},
                                     {"org.inkscape.inkscape", "إنكسكيب"},
                                     {"org.blender.blender", "بلندر"},
                                     {"org.mozilla.thunderbird", "ثندربرد"},
                                     {"org.kde.dolphin", "دولفين"},
                                     {"org.kde.konsole", "كونسول"},
                                     {"com.spotify.client", "سبوتيفاي"},
                                     {"com.discordapp.discord", "ديسكورد"},
                                     {"com.valvesoftware.steam", "ستيم"},
                                     {"nm-connection-editor", "اتصالات الشبكة"},
                                     {"blueman-manager", "مدير البلوتوث"},
                                     {"pavucontrol", "التحكم بالصوت"},
                                     {"htop", "مراقب النظام"},
                                     {"vim", "محرّر فيم"},
                                     {"xterm", "طرفية إكس"},
                                     {"login", "تسجيل الدخول"}};
    for (auto [id, label] : names)
        if (id == key)
            return label;
    return {};
}
} // namespace DanaNames
