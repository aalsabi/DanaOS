#include "region.hpp"
namespace DK {
QComboBox *timeZoneSelector(const QString &initial) {
    auto list = new QComboBox;
    list->setObjectName("timeZone");
    list->setAccessibleName(tr2("Time zone", "المنطقة الزمنية"));
    list->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    list->setMinimumContentsLength(18);
    list->setMaxVisibleItems(12);
    list->addItem(tr2("Riyadh · Asia/Riyadh", "الرياض · Asia/Riyadh"), "Asia/Riyadh");
    list->addItem(tr2("Universal time · UTC", "التوقيت العالمي · UTC"), "Etc/UTC");
    for (auto raw : QTimeZone::availableTimeZoneIds()) {
        if (!raw.contains('/') || raw == "Asia/Riyadh" || raw == "Etc/UTC")
            continue;
        auto id = QString::fromUtf8(raw);
        list->addItem(id, id);
    }
    int row = list->findData(initial);
    list->setCurrentIndex(row < 0 ? 1 : row);
    return list;
}

RegionFormats::RegionFormats() {
    auto cfg = prefs();
    QString name = cfg.value("region").toString();
    locale = name.isEmpty() ? (rtl() ? QLocale("ar_SA") : QLocale::system()) : QLocale(name);
    if (locale.language() == QLocale::C)
        locale = QLocale("en_US");
    auto value = [&](QString key) { return cfg.value(key).toString(); };
    auto cal = value("calendar");
    if (cal == "islamic-civil")
        calendar = QCalendar(QCalendar::System::IslamicCivil);
    else if (cal == "persian")
        calendar = QCalendar(QCalendar::System::Jalali);
    adjustmentKey = calendar.isGregorian()   ? "gregorianAdjustment"
                    : cal == "islamic-civil" ? "hijriAdjustment"
                                             : "persianAdjustment";
    adjustment = value(adjustmentKey).toInt();
    if (adjustment < -1 || adjustment > 1)
        adjustment = 0;
    int day = value("firstDay").toInt();
    firstDay = (day >= 1 && day <= 7) ? Qt::DayOfWeek(day) : locale.firstDayOfWeek();
    auto number = value("numberFormat");
    numbers = number.isEmpty() ? locale : QLocale(number);
    if (numbers.language() == QLocale::C)
        numbers = locale;
    temperature = value("temperature");
    if (temperature != "F" && temperature != "C")
        temperature = locale.measurementSystem() == QLocale::ImperialUSSystem ? "F" : "C";
    measurement = value("measurement");
    if (!QStringList{"US", "UK", "metric"}.contains(measurement))
        measurement = locale.measurementSystem() == QLocale::ImperialUSSystem   ? "US"
                      : locale.measurementSystem() == QLocale::ImperialUKSystem ? "UK"
                                                                                : "metric";
    dateFormat = value("dateFormat");
    if (!QStringList{"d/M/yyyy", "M/d/yyyy", "yyyy-MM-dd", "dd.MM.yyyy", "d MMM yyyy", "MMMM d, yyyy"}
             .contains(dateFormat))
        dateFormat.clear();
    twelveHour =
        cfg.value("clock12",
                  !name.isEmpty() &&
                      locale.timeFormat(QLocale::ShortFormat).contains("AP", Qt::CaseInsensitive))
            .toBool();
}
namespace {
// The date correction changes day numbers, not the weekday on the user's clock.
// The first grid column is advanced by the correction, with real weekday labels.
class WeekdayLabels final : public QStyledItemDelegate {
    QLocale locale;
    int first;

  public:
    WeekdayLabels(QObject *owner, QLocale loc, int start)
        : QStyledItemDelegate(owner), locale(loc), first(start) {}
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &index) const override {
        int day = (first - 1 + index.column()) % 7 + 1;
        auto label = locale.standaloneDayName(day, QLocale::ShortFormat);
        if (o.fontMetrics.horizontalAdvance(label) > o.rect.width() - 2)
            label = locale.standaloneDayName(day, QLocale::NarrowFormat);
        p->save();
        p->setPen(locale.weekdays().contains(Qt::DayOfWeek(day)) ? o.palette.color(QPalette::Text)
                                                                 : QColor("#db4742"));
        p->drawText(o.rect, Qt::AlignCenter, label);
        p->restore();
    }
};
} // namespace
void RegionFormats::configureCalendar(QCalendarWidget &view, QDate today) const {
    view.setGridVisible(false);
    view.setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    view.setLocale(locale);
    today = displayed(today);
    view.setFirstDayOfWeek(Qt::DayOfWeek((int(firstDay) + adjustment + 6) % 7 + 1));
    if (auto grid = view.findChild<QTableView *>()) {
        if (auto prior = grid->itemDelegateForRow(0)) {
            grid->setItemDelegateForRow(0, nullptr);
            if (prior->parent() == grid && prior->objectName() == "danaWeekdays")
                prior->deleteLater();
        }
        if (adjustment) {
            auto header = new WeekdayLabels(grid, locale, int(firstDay));
            header->setObjectName("danaWeekdays");
            grid->setItemDelegateForRow(0, header);
        }
    }
    for (int d = 1; d <= 7; ++d) {
        auto original = Qt::DayOfWeek((d - adjustment + 6) % 7 + 1);
        QTextCharFormat style;
        if (!locale.weekdays().contains(original))
            style.setForeground(QColor("#db4742"));
        view.setWeekdayTextFormat(Qt::DayOfWeek(d), style);
    }
    view.setCalendar(calendar);
    // Qt 6.8 can retain the old grid cell after the calendar changes even
    // when selectedDate() already reports today. Re-select on the new grid.
    if (view.selectedDate() == today)
        view.setSelectedDate(today.addDays(1));
    view.setSelectedDate(today);
}
QString RegionFormats::shortDate(QDate date) const {
    date = displayed(date);
    return dateFormat.isEmpty() ? locale.toString(date, QLocale::ShortFormat, calendar)
                                : locale.toString(date, QStringView(dateFormat), calendar);
}
QString RegionFormats::dateTime(const QDateTime &stamp, bool menu) const {
    QString date;
    if (!menu || prefs().value("menuDate", true).toBool()) {
        date = menu && dateFormat.isEmpty()
                   ? locale.toString(stamp.date(), u"ddd") + " " +
                         locale.toString(displayed(stamp.date()), u"d MMM", calendar)
                   : shortDate(stamp.date());
        date += "  ";
    }
    return date + locale.toString(stamp.time(), twelveHour ? "h:mm AP" : "HH:mm");
}
QString RegionFormats::degrees(double celsius) const {
    return numbers.toString(temperature == "F" ? celsius * 1.8 + 32 : celsius, 'f', 0) + " °" +
           temperature;
}
QString RegionFormats::length(double mm) const {
    if (measurement == "metric")
        return numbers.toString(mm / 10, 'f', 1) + tr2(" cm", " سم");
    return numbers.toString(mm / 25.4, 'f', 1) + tr2(" in", " بوصة");
}
} // namespace DK
