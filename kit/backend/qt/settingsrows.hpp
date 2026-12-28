#pragma once
#include "controls.hpp"
namespace DK {
inline QVBoxLayout *group(QBoxLayout *parent) {
    auto card = new QFrame;
    card->setObjectName("group");
    card->setStyleSheet("QFrame#group{border:1px solid "
                        "rgba(138,149,169,48);border-radius:15px;background:palette(base);}");
    auto box = new QVBoxLayout(card);
    box->setContentsMargins(4, 3, 4, 3);
    box->setSpacing(0);
    parent->addWidget(card);
    return box;
}
inline QVBoxLayout *panel(QBoxLayout *page) {
    auto card = group(page);
    card->setContentsMargins(14, 12, 14, 12);
    card->setSpacing(9);
    return card;
}
inline void divider(QBoxLayout *box) {
    auto line = new QWidget;
    line->setFixedHeight(1);
    line->setStyleSheet("background:rgba(140,145,160,40);margin:0 12px;");
    box->addWidget(line);
}
inline void captionRow(QBoxLayout *parent, QString text, QString app = {}) {
    auto line = new QHBoxLayout;
    line->setContentsMargins(5, 5, 6, 0);
    if (!app.isEmpty()) {
        auto icon = new QLabel;
        icon->setPixmap(glyph(app, 96).pixmap(31, 31));
        line->addWidget(icon);
    }
    auto caption = label(text);
    caption->setStyleSheet("font-weight:650;font-size:15px;");
    line->addWidget(caption, 1);
    parent->addLayout(line);
}
inline void settingRow(QBoxLayout *box, QString text, QWidget *control) {
    auto row = new QHBoxLayout;
    row->setContentsMargins(12, 6, 10, 6);
    auto name = label(text);
    name->setBuddy(control);
    if (control->accessibleName().isEmpty())
        control->setAccessibleName(text);
    row->addWidget(name, 1);
    row->addWidget(control);
    box->addLayout(row);
}
inline void detailRow(QBoxLayout *box, QString text, QString value) {
    if (box->count())
        divider(box);
    auto item = label(value);
    item->setAlignment(Qt::AlignTrailing | Qt::AlignVCenter);
    item->setStyleSheet("color:palette(placeholder-text);padding:5px 0;");
    item->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    item->setMaximumWidth(300);
    settingRow(box, text, item);
}
} // namespace DK
