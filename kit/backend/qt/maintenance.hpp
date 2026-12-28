#pragma once
#include "native.hpp"
namespace DK {
Frame *installWindow();
QPushButton *partitionEditor(Frame *, QLabel *, QPushButton *);
QString secureBootText();
void setWakeTimer(Frame *, QLabel *, int, std::function<void(bool)>);
void firmwareCheck(Frame *, QLabel *, QPlainTextEdit *, QPushButton *);
void updatePanel(Frame *, QBoxLayout *);
void accountPanel(Frame *, QBoxLayout *, QLabel *, std::function<void()>);
void connectionsPanel(Frame *, QBoxLayout *);
void bluetoothPanel(Frame *, QBoxLayout *);
void joinHiddenNetwork(Frame *, QLabel *, std::function<void(bool)>);
void joinAccessPoint(Frame *, QString, QString, QString, QLabel *, std::function<void(bool)>);
} // namespace DK
