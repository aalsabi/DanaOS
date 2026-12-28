#pragma once
#include <QtCore>
#include <QtDBus>

namespace Actions {
// An exclusive layer temporarily owns the keyboard. Only the same, still
// mapped top-level may keep its menu across the resulting neutral snapshot.
inline bool holdsMenu(const QJsonObject &previous, const QJsonObject &state) {
    if (state["inhibited"].toBool(true) || !previous["id"].toInt())
        return false;
    bool found = false;
    for (auto raw : state["windows"].toArray()) {
        auto w = raw.toObject();
        if (w["active"].toBool())
            return false;
        if (w["id"] == previous["id"] && w["pid"] == previous["pid"] && w["app"] == previous["app"] &&
            w.value("xid") == previous.value("xid") &&
            w.value("menuPid") == previous.value("menuPid") && !w["minimized"].toBool())
            found = true;
    }
    return found;
}

// Wayland has no XID. Read the snapshot as const to avoid creating null keys.
inline QJsonObject focus(const QJsonObject &active, const QJsonObject &state) {
    auto key = active["app"].toString();
    if (key.isEmpty() || key.startsWith("org.danaos.") || state["inhibited"].toBool(true))
        return {};
    auto xid = active["xid"].toVariant().toUInt();
    auto pid = active[xid ? "menuPid" : "pid"].toVariant().toUInt();
    if (!pid || !active["active"].toBool() || !active["id"].toVariant().toUInt())
        return {};
    int siblings = 0;
    for (auto v : state["windows"].toArray())
        if (v.toObject().value("pid") == active["pid"])
            ++siblings;
    return {{"id", active["id"]}, {"app", key},           {"pid", qint64(pid)},
            {"xid", qint64(xid)}, {"siblings", siblings}, {"strict", true}};
}

struct Export {
    QString owner, path;
    QStringList enabled;
};

inline QString verified(const QDBusConnection &bus, const QString &service, uint pid) {
    static const QRegularExpression valid("^[A-Za-z_][A-Za-z0-9_-]*(?:[.][A-Za-z_][A-Za-z0-9_-]*)+$");
    if (!pid || !bus.interface() || service.size() > 255 || !valid.match(service).hasMatch())
        return {};
    auto owner = bus.interface()->serviceOwner(service).value();
    if (owner.isEmpty() || bus.interface()->servicePid(owner).value() != pid)
        return {};
    return owner;
}
inline Export query(const QDBusConnection &bus, const QString &service, uint pid) {
    Export found;
    found.owner = verified(bus, service, pid);
    if (found.owner.isEmpty())
        return {};
    found.path = "/" + QString(service).replace('.', '/').replace('-', '_');
    auto call =
        QDBusMessage::createMethodCall(found.owner, found.path, "org.gtk.Actions", "DescribeAll");
    call.setAutoStartService(false);
    auto reply = bus.call(call, QDBus::Block, 150);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.signature() != "a{s(bgav)}")
        return {};
    const auto map = reply.arguments().first().value<QDBusArgument>();
    static const QRegularExpression valid("^[A-Za-z0-9][A-Za-z0-9.-]{0,79}$");
    map.beginMap();
    int count = 0;
    while (!map.atEnd() && ++count <= 256) {
        QString name;
        bool on = false;
        QDBusSignature parameter;
        QVariantList state;
        map.beginMapEntry();
        map >> name;
        map.beginStructure();
        map >> on >> parameter >> state;
        map.endStructure();
        map.endMapEntry();
        if (on && parameter.signature().isEmpty() && state.isEmpty() && valid.match(name).hasMatch())
            found.enabled.append(name);
    }
    map.endMap();
    found.enabled.removeDuplicates();
    found.enabled.sort();
    return found;
}
inline bool invoke(const QDBusConnection &bus, const QString &service, uint pid, const QString &owner,
                   const QString &name) {
    auto actual = query(bus, service, pid);
    if (owner.isEmpty() || actual.owner != owner || !actual.enabled.contains(name))
        return false;
    auto call = QDBusMessage::createMethodCall(owner, actual.path, "org.gtk.Actions", "Activate");
    call.setAutoStartService(false);
    call << name << QVariantList{} << QVariantMap{};
    return bus.send(call);
}
} // namespace Actions
