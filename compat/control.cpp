#include "actions.hpp"
#include <QtCore>
#include <QtDBus>
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    auto args = app.arguments();
    bool json = args.removeAll("--json");
    QString cmd = args.value(1);
    if (!QStringList{"apps", "windows", "capabilities", "search", "groups", "overview", "control",
                     "notifications", "hide", "hideOthers", "cycle", "menubar", "commands"}
             .contains(cmd)) {
        qInfo("usage: dana-compatctl apps|windows|capabilities [--json] or "
              "search|groups|overview|control|notifications|hide|hideOthers|cycle|menubar|commands");
        return 2;
    }
    bool panel = QStringList{"search", "groups",     "overview", "control", "notifications",
                             "hide",   "hideOthers", "cycle",    "menubar", "commands"}
                     .contains(cmd);
    QDBusInterface iface(panel ? "org.danaos.Shell" : "org.danaos.Compat", panel ? "/Shell" : "/Compat",
                         panel ? "org.danaos.Shell" : "org.danaos.Compat");
    if (!iface.isValid()) {
        qWarning().noquote() << iface.lastError().message();
        return 1;
    }
    if (panel)
        return iface.call("Toggle", cmd).type() == QDBusMessage::ErrorMessage;
    QDBusReply<QString> data = iface.call("Snapshot");
    if (!data.isValid()) {
        qWarning().noquote() << data.error().message();
        return 1;
    }
    auto state = QJsonDocument::fromJson(data.value().toUtf8()).object();
    if (state["inhibited"].toBool(true))
        state.remove("windows");
    QJsonArray items;
    QSet<QString> seen;
    for (auto raw : state["windows"].toArray()) {
        auto w = raw.toObject();
        QString key = w["app"].toString();
        if (cmd == "windows") {
            items.append(w);
            continue;
        }
        if (seen.contains(key))
            continue;
        seen.insert(key);
        QJsonObject row{{"app", key}};
        if (cmd == "capabilities") {
            const auto bus = QDBusConnection::sessionBus();
            const uint pid = w["pid"].toVariant().toUInt();
            const bool native = key.startsWith("org.danaos.");
            const auto endpoint = native ? Actions::Export{} : Actions::query(bus, key, pid);
            row["menu"] = native && !Actions::verified(bus, key, pid).isEmpty() ? "DanaKit"
                          : !endpoint.owner.isEmpty()                           ? "GAction"
                                                      : "no verified application endpoint";
            if (!endpoint.owner.isEmpty())
                row["enabledActions"] = QJsonArray::fromStringList(endpoint.enabled);
            row["windowActions"] = QJsonArray{"focus", "minimize", "full", "close"};
        }
        items.append(row);
    }
    QTextStream out(stdout);
    if (json)
        out << QJsonDocument(items).toJson(QJsonDocument::Indented);
    else
        for (auto raw : items) {
            auto x = raw.toObject();
            out << x["app"].toString() << ' ' << x["id"].toVariant().toString() << ' '
                << x["menu"].toString() << ' ' << (x["active"].toBool() ? "active" : "") << Qt::endl;
        }
}
