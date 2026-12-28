#pragma once
#include "controls.hpp"

namespace DK {
inline void loadAudioDevices(QWidget *w, QComboBox *items, QLabel *status, bool input) {
    const auto token = items->property("scan").toUInt() + 1;
    items->setProperty("scan", token);
    run(w, "pw-dump", {}, status, [=](bool ok, QString text) {
        if (token != items->property("scan").toUInt())
            return;
        const QString previous = items->currentData().toString();

        items->clear();
        items->addItem(tr2("System default", "افتراضي النظام"), QString());
        const auto nodes = QJsonDocument::fromJson(text.toUtf8()).array();
        auto type = input ? QString("Audio/Source") : QString("Audio/Sink");
        for (auto raw : nodes) {
            auto node = raw.toObject();
            auto properties = node["info"].toObject()["props"].toObject();
            auto kind = properties["media.class"].toString();
            auto name = properties["node.name"].toString();
            int id = node["id"].toInt(-1);
            if (node["type"].toString() != "PipeWire:Interface:Node" || id <= 0 ||
                (kind != type && kind != type + "/Virtual") || name.isEmpty() ||
                name.endsWith(".monitor") || items->findData(name) >= 0)
                continue;
            auto title = properties["node.description"].toString(name);
            items->addItem(title.left(90), name);
            items->setItemData(items->count() - 1, id, Qt::UserRole + 1);
        }
        items->setCurrentIndex(qMax(0, items->findData(previous)));
        status->setText(!ok ? tr2("Audio service unavailable", "خدمة الصوت غير متاحة")
                        : items->count() < 2
                            ? tr2("No devices detected", "لم تُكتشف أجهزة")
                            : tr2("%1 devices", "عدد الأجهزة %1").arg(items->count() - 1));
    });
}
} // namespace DK
