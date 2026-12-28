#pragma once
#include "native.hpp"
namespace DK {
struct RegionFormats {
    QLocale locale;
    QLocale numbers;
    QCalendar calendar;
    Qt::DayOfWeek firstDay;
    QString temperature, measurement, dateFormat;
    int adjustment = 0;
    QString adjustmentKey;
    bool twelveHour;
    QDate displayed(QDate actual) const { return actual.addDays(adjustment); }
    RegionFormats();
    void configureCalendar(QCalendarWidget &view, QDate today) const;
    QString shortDate(QDate date) const;
    QString dateTime(const QDateTime &stamp, bool menu = false) const;
    QString degrees(double celsius) const;
    QString length(double millimeters) const;
};
QComboBox *timeZoneSelector(const QString &initial);
QString territoryLabel(const QLocale &locale);
void languagePanel(Frame *owner, QVBoxLayout *page);
} // namespace DK
