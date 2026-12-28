#pragma once
#include "native.hpp"
namespace DK {
void translateText(QWidget *owner, QString text = {});
void liveText(QWidget *owner, const QImage &source);
void textSettings(Frame *owner, QVBoxLayout *page);
} // namespace DK
