#include "region.hpp"
#include "texttools.hpp"
#include "settingsrows.hpp"
#include "labels.hpp"
#include "../../languages.hpp"
namespace DK {
namespace {
const QJsonObject &localeNames() {
    static const QJsonObject names = [] {
        QFile f(":/danaos/locale-ar.json");
        if (!f.open(QIODevice::ReadOnly))
            return QJsonObject{};
        return QJsonDocument::fromJson(f.readAll()).object();
    }();
    return names;
}
QString localized(const QString &code, const QString &fallback) {
    return rtl() ? localeNames().value(code).toString(fallback) : fallback;
}
QString languageName(QString code) {
    auto locale = QLocale(code);
    auto name = localized(code, QLocale::languageToString(locale.language()));
    auto native = code == "en" ? QString("English") : locale.nativeLanguageName();
    return native.isEmpty() || !name.compare(native, Qt::CaseInsensitive) ? name
                                                                          : name + "   –   " + native;
}
QStringList languageOptions() {
    QStringList result = {"ar", "en"};
    for (const auto &loc :
         QLocale::matchingLocales(QLocale::AnyLanguage, QLocale::AnyScript, QLocale::AnyTerritory)) {
        auto code = QLocale::languageToCode(loc.language());
        if (code.size() == 2 && !result.contains(code))
            result << code;
    }
    QCollator collator(rtl() ? QLocale("ar_SA") : QLocale("en_US"));
    std::sort(result.begin() + 2, result.end(),
              [&](auto &a, auto &b) { return collator.compare(languageName(a), languageName(b)) < 0; });
    return result;
}
class Choice final : public QComboBox {
  public:
    Choice(QString key) {
        setObjectName(key);
        setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        setMaximumWidth(290);
        setMaxVisibleItems(14);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
        setView(new QListView);
        view()->setStyleSheet("QListView::item{padding:5px 10px;border-radius:6px;}");
        connect(this, &QComboBox::currentTextChanged, this, [this] {
            setToolTip(currentText());
            updateGeometry();
        });
    }
    QSize sizeHint() const override {
        return {qBound(75, fontMetrics().horizontalAdvance(currentText()) + 51, 290),
                qMax(28, fontMetrics().height() + 9)};
    }
    QSize minimumSizeHint() const override { return {75, sizeHint().height()}; }
    void showPopup() override {
        if (count() < 20) {
            QComboBox::showPopup();
            return;
        }
        QDialog dialog(this);
        dialog.setWindowTitle(accessibleName());
        dialog.resize(405, 450);
        auto box = new QVBoxLayout(&dialog);
        auto query = new QLineEdit;
        query->setObjectName("choiceSearch");
        query->setPlaceholderText(tr2("Search", "بحث"));
        box->addWidget(query);
        auto options = new QListWidget;
        options->setStyleSheet("QListWidget::item{padding:7px;border-radius:6px;}");
        for (int i = 0; i < count(); ++i) {
            auto item = new QListWidgetItem(itemIcon(i), itemText(i), options);
            QString index = itemText(i) + " " + itemData(i).toString();
            if (objectName() == "region" && i > 0) {
                auto country = QLocale(itemData(i).toString()).territory();
                auto code = QLocale::territoryToCode(country);
                index += " " + QLocale::territoryToString(country) + " " +
                         localeNames().value(code).toString();
            }
            item->setData(Qt::UserRole, index);
        }
        options->setCurrentRow(currentIndex());
        options->scrollToItem(options->currentItem(), QAbstractItemView::PositionAtCenter);
        box->addWidget(options, 1);
        auto actions = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        box->addWidget(actions);
        connect(actions, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(actions, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(options, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
        connect(query, &QLineEdit::textChanged, options, [=, this](QString s) {
            int first = -1;
            s = s.trimmed();
            for (int i = 0; i < count(); ++i) {
                auto item = options->item(i);
                item->setHidden(!item->data(Qt::UserRole).toString().contains(s, Qt::CaseInsensitive));
                if (!item->isHidden() && (first < 0 || itemData(i).toString().section('_', -1).compare(
                                                           s, Qt::CaseInsensitive) == 0))
                    first = i;
            }
            options->setCurrentRow(first);
            actions->button(QDialogButtonBox::Ok)->setEnabled(first >= 0);
        });
        if (dialog.exec() == QDialog::Accepted && options->currentRow() >= 0)
            setCurrentIndex(options->currentRow());
        hidePopup();
    }
    void wheelEvent(QWheelEvent *e) override { e->ignore(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        auto box = rect().adjusted(1, 1, -1, -1);
        p.setPen(hasFocus() ? QPen(palette().highlight(), 1.5) : QPen(Qt::NoPen));
        p.setBrush(QColor(126, 140, 161, underMouse() ? 46 : 23));
        p.drawRoundedRect(box, 8, 8);
        auto ink = palette().color(QPalette::Text);
        p.setPen(ink);
        auto content = QStyle::visualRect(layoutDirection(), rect(), rect().adjusted(10, 0, -30, 0));
        p.drawText(content, Qt::AlignCenter,
                   fontMetrics().elidedText(currentText(), Qt::ElideRight, content.width()));
        int x = layoutDirection() == Qt::RightToLeft ? 14 : width() - 14;
        p.translate(x, height() / 2.);
        p.setPen(QPen(ink, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        for (int s : {-1, 1})
            p.drawPolyline(QPolygonF{QPointF(-3, s * 1.8), QPointF(0, s * 4.6), QPointF(3, s * 1.8)});
    }
};
QLabel *hint(QBoxLayout *page, QString text) {
    auto l = label(text);
    l->setStyleSheet("color:palette(placeholder-text);padding:0 6px;");
    page->addWidget(l);
    return l;
}
QToolButton *action(QBoxLayout *bar, QString id, QString icon, QString text) {
    auto b = button(icon, text);
    b->setObjectName(id);
    b->setAccessibleName(text);
    b->setFixedSize(32, 27);
    b->setFocusPolicy(Qt::StrongFocus);
    b->setStyleSheet("QToolButton{padding:0;font-size:19px;border-radius:6px;}QToolButton:disabled{"
                     "color:rgba(127,137,150,100);}");
    bar->addWidget(b);
    return b;
}
QDialogButtonBox *actions(QDialog *dialog, QBoxLayout *body) {
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Ok);
    buttons->button(QDialogButtonBox::Ok)->setText(tr2("Add", "إضافة"));
    buttons->button(QDialogButtonBox::Ok)->setDefault(true);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    body->addWidget(buttons);
    return buttons;
}
QString chooseLanguage(QWidget *owner, const QStringList &used) {
    QDialog dialog(owner);
    dialog.setWindowTitle(tr2("Add a language", "إضافة لغة"));
    dialog.resize(425, 480);
    auto body = new QVBoxLayout(&dialog);
    auto search = new QLineEdit;
    search->setObjectName("languageSearch");
    search->setPlaceholderText(tr2("Search languages", "البحث عن لغة"));
    body->addWidget(search);
    auto options = new QListWidget;
    options->setObjectName("languageChoices");
    options->setStyleSheet("QListWidget::item{padding:7px 9px;}");
    body->addWidget(options, 1);
    for (auto code : languageOptions()) {
        auto title = languageName(code);
        auto item = new QListWidgetItem(title, options);
        item->setData(Qt::UserRole, code);
        item->setData(Qt::UserRole + 1,
                      title + " " + code + " " + QLocale::languageToString(QLocale(code).language()));
        if (used.contains(code))
            item->setFlags(Qt::NoItemFlags);
    }
    hint(body, tr2("DanaOS supports English and Arabic. Other languages are used by compatible apps.",
                   "تدعم واجهة دانة العربية والإنجليزية. تستخدم التطبيقات المتوافقة اللغات الأخرى."));
    auto ok = actions(&dialog, body)->button(QDialogButtonBox::Ok);
    ok->setEnabled(false);
    QObject::connect(options, &QListWidget::currentItemChanged, ok, [=](QListWidgetItem *item) {
        ok->setEnabled(item && !item->isHidden() && item->flags().testFlag(Qt::ItemIsEnabled));
    });
    QObject::connect(search, &QLineEdit::textChanged, options, [=](QString query) {
        int first = -1;
        for (int i = 0; i < options->count(); ++i) {
            auto entry = options->item(i);
            entry->setHidden(!entry->data(Qt::UserRole + 1)
                                  .toString()
                                  .contains(query.trimmed(), Qt::CaseInsensitive));
            if (first < 0 && !entry->isHidden() && entry->flags().testFlag(Qt::ItemIsEnabled))
                first = i;
        }
        options->setCurrentRow(first);
    });
    QObject::connect(options, &QListWidget::itemDoubleClicked, &dialog, [=, &dialog] {
        if (ok->isEnabled())
            dialog.accept();
    });
    if (dialog.exec() != QDialog::Accepted || !ok->isEnabled() || !options->currentItem())
        return {};
    return options->currentItem()->data(Qt::UserRole).toString();
}
void publish(Frame *owner) {
    bool before = rtl();
    notifySettings();
    // Frame titles, actions and sidebar strings are constructed in the UI language.
    if (before != rtl() && current() == owner)
        QTimer::singleShot(0, owner, [owner] {
            if (!owner->isVisible())
                return;
            launch(Dana::Tool::Settings, "language");
            if (current() && current() != owner) {
                current()->resize(owner->size());
                owner->close();
            }
        });
}
class LanguageRow : public QStyledItemDelegate {
  public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &o, const QModelIndex &) const override {
        return {150, qMax(36, o.fontMetrics.height() + 16)};
    }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override {
        p->save();
        QRect box = o.rect.adjusted(3, 2, -3, -2);
        const bool active = o.state & QStyle::State_Selected;
        auto ink = o.palette.color(active ? QPalette::HighlightedText : QPalette::Text);
        auto subtle = active ? ink : o.palette.color(QPalette::PlaceholderText);
        if (active) {
            p->setPen(Qt::NoPen);
            p->setBrush(o.palette.highlight());
            p->setRenderHint(QPainter::Antialiasing);
            p->drawRoundedRect(box, 7, 7);
        }
        auto inside = [&](int x, int width) {
            return QStyle::visualRect(o.direction, box,
                                      QRect(box.left() + x, box.top(), width, box.height()));
        };
        p->setPen(subtle);
        auto handle = inside(box.width() - 27, 13);
        for (int y : {-4, 0, 4})
            p->drawLine(handle.left(), handle.center().y() + y, handle.right(),
                        handle.center().y() + y);
        auto tag = i.row() == 0 ? tr2("Primary", "الرئيسية") : QString();
        int end = o.fontMetrics.horizontalAdvance(tag) + 50;
        p->drawText(inside(box.width() - end, end - 36), Qt::AlignCenter, tag);
        p->setPen(ink);
        QRect title = inside(11, box.width() - end - 16);
        p->drawText(title, Qt::AlignLeading | Qt::AlignVCenter,
                    o.fontMetrics.elidedText(i.data().toString(), Qt::ElideRight, title.width()));
        p->restore();
    }
};
void preferred(Frame *owner, QVBoxLayout *page) {
    captionRow(page, tr2("Preferred Languages", "اللغات المفضلة"));
    auto card = group(page);
    auto list = new QListWidget;
    list->setObjectName("preferredLanguages");
    list->setAccessibleName(tr2("Preferred Languages", "اللغات المفضلة"));
    list->setFrameShape(QFrame::NoFrame);
    list->setStyleSheet("QListWidget{background:transparent;outline:none;}");
    list->setItemDelegate(new LanguageRow(list));
    list->setDragDropMode(QAbstractItemView::InternalMove);
    list->setDefaultDropAction(Qt::MoveAction);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    auto insert = [=](QString code) {
        auto entry = new QListWidgetItem(languageName(code), list);
        entry->setData(Qt::UserRole, code);
        entry->setFlags(entry->flags() & ~Qt::ItemIsDropEnabled);
    };
    for (auto code : preferredLanguages(prefs()))
        insert(code);
    card->addWidget(list);
    divider(card);
    auto bar = new QHBoxLayout;
    bar->setContentsMargins(5, 3, 5, 3);
    bar->setSpacing(1);
    card->addLayout(bar);
    auto add = action(bar, "languageAdd", "+", tr2("Add a language", "إضافة لغة"));
    auto del = action(bar, "languageRemove", "−", tr2("Remove language", "إزالة اللغة"));
    bar->addStretch();
    auto up = action(bar, "languageUp", "↑", tr2("Move up", "نقل لأعلى"));
    auto down = action(bar, "languageDown", "↓", tr2("Move down", "نقل لأسفل"));
    hint(page,
         tr2("Drag languages into the order you prefer. DanaOS uses the first supported language.",
             "اسحب اللغات لترتيبها حسب تفضيلك. تستخدم دانة أول لغة تدعمها في القائمة."));
    auto codes = [=] {
        QStringList values;
        for (int i = 0; i < list->count(); ++i)
            values << list->item(i)->data(Qt::UserRole).toString();
        return values;
    };
    auto update = [=] {
        int i = list->currentRow();
        auto rest = codes();
        if (i >= 0)
            rest.removeAt(i);
        del->setEnabled(i >= 0 && (rest.contains("ar") || rest.contains("en")));
        up->setEnabled(i > 0);
        down->setEnabled(i >= 0 && i + 1 < list->count());
        list->setFixedHeight(qBound(2, list->count(), 5) * qMax(36, list->fontMetrics().height() + 16) +
                             2);
        list->viewport()->update();
    };
    auto save = [=] {
        update();
        auto values = codes();
        auto cfg = prefs();
        cfg.setValue("preferredLanguages", values);
        for (auto code : values)
            if (danaLanguage(code)) {
                cfg.setValue("arabic", code == "ar");
                break;
            }
        cfg.sync();
        publish(owner);
    };
    QObject::connect(list, &QListWidget::currentRowChanged, owner, update);
    QObject::connect(list->model(), &QAbstractItemModel::rowsMoved, owner, save);
    QObject::connect(add, &QToolButton::clicked, owner, [=] {
        auto code = chooseLanguage(owner, codes());
        if (code.isEmpty())
            return;
        insert(code);
        list->setCurrentRow(list->count() - 1);
        save();
    });
    QObject::connect(del, &QToolButton::clicked, owner, [=] {
        int i = list->currentRow();
        if (i < 0 || !del->isEnabled())
            return;
        delete list->takeItem(i);
        list->setCurrentRow(qMin(i, list->count() - 1));
        save();
    });
    auto move = [=](int step) {
        int i = list->currentRow();
        if (i < 0 || i + step < 0 || i + step >= list->count())
            return;
        list->model()->moveRow({}, i, {}, i + (step > 0 ? 2 : -1));
        list->setCurrentRow(i + step);
        update();
    };
    QObject::connect(up, &QToolButton::clicked, owner, [=] { move(-1); });
    QObject::connect(down, &QToolButton::clicked, owner, [=] { move(1); });
    update();
}
void formats(Frame *owner, QVBoxLayout *page) {
    auto card = group(page);
    auto row = [&](QString key, QString title) {
        if (card->count())
            divider(card);
        auto combo = new Choice(key);
        settingRow(card, title, combo);
        return combo;
    };
    auto region = row("region", tr2("Region", "المنطقة"));
    region->addItem(tr2("System default", "إعداد النظام") + " · " + territoryLabel(rtl() ? QLocale("ar_SA") : QLocale::system()),
                    "");
    // A territory has many locale variants. Keep the saved variant, including
    // old installations with a region different from the desktop language.
    QMap<QString, QString> countries;
    auto saved = prefs().value("region").toString();
    auto territoryLanguages = localeNames().value("defaults").toObject();
    for (const auto &locale :
         QLocale::matchingLocales(QLocale::AnyLanguage, QLocale::AnyScript, QLocale::AnyTerritory)) {
        auto code = QLocale::territoryToCode(locale.territory());
        if (code.size() != 2 || locale.language() == QLocale::C)
            continue;
        if (!countries.contains(code) ||
            territoryLanguages.value(code).toString() == QLocale::languageToCode(locale.language()))
            countries[code] = locale.name();
    }
    if (!saved.isEmpty() && QLocale(saved).language() != QLocale::C)
        countries[QLocale::territoryToCode(QLocale(saved).territory())] = saved;
    auto values = countries.values();
    QCollator collator(rtl() ? QLocale("ar_SA") : QLocale("en_US"));
    std::sort(values.begin(), values.end(), [&](auto a, auto b) {
        return collator.compare(territoryLabel(QLocale(a)), territoryLabel(QLocale(b))) < 0;
    });
    for (auto name : values)
        region->addItem(territoryLabel(QLocale(name)), name);
    region->setCurrentIndex(qMax(0, region->findData(saved)));
    auto calendar = row("calendar", tr2("Calendar", "التقويم"));
    calendar->addItem(tr2("Gregorian", "الميلادي"), "gregorian");
    calendar->addItem(tr2("Islamic (Civil)", "الهجري (المدني)"), "islamic-civil");
    calendar->addItem(tr2("Persian", "الفارسي"), "persian");
    auto adjustment = row("dateAdjustment", tr2("Date adjustment", "تعديل التاريخ"));
    adjustment->addItem(tr2("No adjustment", "بدون تعديل"), 0);
    adjustment->addItem(tr2("+1 day", "تقديم يوم (⁦+1⁩)"), 1);
    adjustment->addItem(tr2("−1 day", "تأخير يوم (⁦−1⁩)"), -1);
    adjustment->setAccessibleDescription(
        tr2("Display only, for this calendar. The system clock is unchanged.",
            "لتاريخ هذا التقويم فقط. لا يتغيّر وقت الجهاز."));
    auto temp = row("temperature", tr2("Temperature", "درجة الحرارة"));
    temp->addItem(tr2("Celsius (°C)", "مئوية (⁦°C⁩)"), "C");
    temp->addItem(tr2("Fahrenheit (°F)", "فهرنهايت (⁦°F⁩)"), "F");
    auto units = row("measurement", tr2("Measurement system", "نظام القياس"));
    units->addItem(tr2("Metric", "متري"), "metric");
    units->addItem(tr2("US", "أمريكي"), "US");
    units->addItem(tr2("UK", "بريطاني"), "UK");
    auto day = row("firstDay", tr2("First day of week", "أول أيام الأسبوع"));
    auto date = row("dateFormat", tr2("Date format", "تنسيق التاريخ"));
    auto number = row("numberFormat", tr2("Number format", "تنسيق الأرقام"));
    auto previewBox = panel(page);
    auto preview = label("");
    preview->setObjectName("formatPreview");
    preview->setAccessibleName(tr2("Format preview", "معاينة التنسيقات"));
    preview->setTextInteractionFlags(Qt::TextSelectableByMouse);
    previewBox->addWidget(preview);
    auto footer = new QHBoxLayout;
    auto title = label(tr2("Examples", "أمثلة"));
    title->setStyleSheet("font-weight:600;color:palette(placeholder-text);");
    footer->addWidget(title, 1);
    auto reset = push(footer, tr2("Restore Defaults", "استعادة الإعدادات الافتراضية"), [] {});
    reset->setObjectName("resetFormats");
    previewBox->insertLayout(0, footer);
    const QList<Choice *> fields{calendar, adjustment, temp, units, day, date, number};
    auto showExample = [=](const RegionFormats &f, const QDateTime &today) {
        preview->setText(f.dateTime(today) + "    ·    " + day->currentText() + "\n" +
                         f.numbers.toString(1234567.89, 'f', 2) + "    ·    " +
                         f.numbers.toCurrencyString(1234.50, f.locale.currencySymbol()) + "\n" +
                         f.degrees(20) + "    ·    " + f.length(254) + "    ·    " +
                         units->currentText());
    };
    auto timer = new QTimer(preview);
    QObject::connect(timer, &QTimer::timeout, preview, [=] {
        if (preview->isVisible() && !preview->hasSelectedText())
            showExample(RegionFormats(), QDateTime::currentDateTime());
    });
    timer->start(15000);
    auto refresh = [=] {
        RegionFormats f;
        const auto today = QDateTime::currentDateTime();
        auto config = prefs();
        bool customized = false;
        QLocale ui(rtl() ? "ar_SA" : "en_US");
        for (auto field : fields) {
            QSignalBlocker block(field);
            auto key = field == adjustment ? f.adjustmentKey : field->objectName();
            if (field == day) {
                day->clear();
                for (int i = 1; i <= 7; ++i)
                    day->addItem(ui.standaloneDayName(i), i);
            }
            if (field == date) {
                date->clear();
                date->addItem(
                    tr2("Default", "افتراضي") + " · " +
                        f.locale.toString(f.displayed(today.date()), QLocale::ShortFormat, f.calendar),
                    "");
                for (QString pattern :
                     {"d/M/yyyy", "M/d/yyyy", "yyyy-MM-dd", "dd.MM.yyyy", "d MMM yyyy", "MMMM d, yyyy"})
                    date->addItem(
                        f.locale.toString(f.displayed(today.date()), QStringView(pattern), f.calendar),
                        pattern);
            }
            if (field == number) {
                number->clear();
                number->addItem(
                    tr2("Default", "افتراضي") + " · " + f.locale.toString(1234567.89, 'f', 2), "");
                for (QString name : {"en_US", "fr_FR", "de_DE", "de_CH", "ar_SA", "en_IN"})
                    if (QLocale(name).toString(1234567.89, 'f', 2) !=
                        f.locale.toString(1234567.89, 'f', 2))
                        number->addItem(QLocale(name).toString(1234567.89, 'f', 2), name);
            }
            QVariant selection = config.value(key);
            customized |= config.contains(key);
            if (field == adjustment)
                selection = f.adjustment;
            if (field == day)
                selection = int(f.firstDay);
            if (field == temp)
                selection = f.temperature;
            if (field == units)
                selection = f.measurement;
            field->setCurrentIndex(qMax(0, field->findData(selection)));
        }
        reset->setEnabled(customized);
        showExample(f, today);
        if (auto l = owner->findChild<QLabel *>("regionSummary"))
            l->setText(territoryLabel(f.locale));
        if (auto twelve = owner->findChild<QCheckBox *>("clock12")) {
            QSignalBlocker block(twelve);
            twelve->setChecked(f.twelveHour);
        }
    };
    auto defaults = [=] {
        auto cfg = prefs();
        for (auto c : fields)
            cfg.remove(c->objectName());
        for (QString key : {"gregorianAdjustment", "hijriAdjustment", "persianAdjustment"})
            cfg.remove(key);
        cfg.sync();
        refresh();
        notifySettings();
    };
    QObject::connect(reset, &QPushButton::clicked, owner, defaults);
    QObject::connect(region, &QComboBox::currentIndexChanged, owner, [=] {
        prefs().setValue("region", region->currentData());
        defaults();
    });
    for (auto field : fields)
        QObject::connect(field, &QComboBox::currentIndexChanged, owner, [=] {
            auto cfg = prefs();
            auto key = field == adjustment ? RegionFormats().adjustmentKey : field->objectName();
            if (field->currentData().toString().isEmpty() ||
                (field == adjustment && field->currentData().toInt() == 0))
                cfg.remove(key);
            else
                cfg.setValue(key, field->currentData());
            cfg.sync();
            refresh();
            notifySettings();
        });
    if (auto stack = owner->findChild<QStackedWidget *>("settingsPages"))
        QObject::connect(stack, &QStackedWidget::currentChanged, owner, [=](int i) {
            if (i >= 0 && stack->widget(i)->objectName() == "language")
                refresh();
        });
    refresh();
}
struct Program {
    QString id, title;
    QIcon icon;
    bool native = false;
};
QList<Program> programs() {
    QList<Program> entries;
    for (QString name : {"Delver", "Notes", "Preview", "Capture", "Camera", "Software", "Disks", "Settings"}) {
        QString id = "org.danaos." + name;
        auto title = name == "Settings"  ? "System Settings"
                     : name == "Disks"   ? "Disk Utility"
                     : name == "Capture" ? "Screen Capture"
                                         : name;
        entries.append(Program{id, appTitle(id, title), glyph(name, 48), true});
    }
    QSet<QString> seen;
    for (auto root : Place::standardLocations(Place::ApplicationsLocation)) {
        QDir dir(root);
        for (auto file : dir.entryList({"*.desktop"}, QDir::Files | QDir::Readable)) {
            const auto id = file.chopped(8);
            if (seen.contains(id) || id.startsWith("org.danaos.") || id.contains('=') || id.isEmpty())
                continue;
            seen.insert(id);
            QSettings entry(dir.filePath(file), QSettings::IniFormat);
            entry.beginGroup("Desktop Entry");
            auto name = entry.value("Name").toString();
            if (name.isEmpty() || entry.value("Type") != "Application" ||
                entry.value("Hidden").toBool() || entry.value("NoDisplay").toBool())
                continue;
            auto icon = QIcon::fromTheme(entry.value("Icon").toString());
            entries.append(Program{id, appTitle(file, name, entry.value("Name[ar]").toString()),
                                   icon.isNull() ? glyph("Software", 48) : icon});
        }
    }
    return entries;
}
void applications(Frame *owner, QVBoxLayout *page) {
    captionRow(page, tr2("Applications", "التطبيقات"));
    auto card = group(page);
    auto list = new QListWidget;
    list->setFrameShape(QFrame::NoFrame);
    list->setObjectName("applicationLanguages");
    list->setAccessibleName(tr2("Application languages", "لغات التطبيقات"));
    list->setIconSize({24, 24});
    list->setStyleSheet("QListWidget{background:transparent;outline:none;}QListWidget::item{padding:"
                        "7px;border-radius:7px;}");
    auto empty = hint(
        card, tr2("All apps follow your preferred languages.", "تتبع جميع التطبيقات لغاتك المفضلة."));
    empty->setMinimumHeight(44);
    empty->setAlignment(Qt::AlignCenter);
    card->addWidget(list);
    divider(card);
    auto bar = new QHBoxLayout;
    bar->setContentsMargins(5, 3, 5, 3);
    bar->setSpacing(1);
    card->addLayout(bar);
    auto add = action(bar, "appLanguageAdd", "+", tr2("Add application", "إضافة تطبيق"));
    auto del =
        action(bar, "appLanguageRemove", "−", tr2("Use preferred languages", "استخدام اللغات المفضلة"));
    bar->addStretch();
    auto edit = push(bar, tr2("Edit…", "تحرير…"), [] {});
    edit->setObjectName("appLanguageEdit");
    hint(page, tr2("Reopen apps to apply changes. External apps may use their own language settings.",
                   "أعد فتح التطبيقات لتطبيق التغييرات. قد تستخدم التطبيقات الخارجية إعدادات اللغة "
                   "الخاصة بها."));
    auto reload = [=] {
        list->clear();
        auto entries = prefs().value("appLanguages").toStringList();
        if (!entries.isEmpty()) {
            auto apps = programs();
            for (auto entry : entries) {
                QString id = entry.section('=', 0, 0);
                auto found = std::find_if(apps.cbegin(), apps.cend(),
                                          [&](const auto &app) { return app.id == id; });
                auto title = found == apps.cend() ? id : found->title;
                auto icon = found == apps.cend() ? glyph("Software") : found->icon;
                auto row = new QListWidgetItem(
                    icon, title + "    ·    " + languageName(entry.section('=', 1, 1)), list);
                row->setData(Qt::UserRole, id);
            }
        }
        empty->setVisible(!list->count());
        list->setVisible(list->count());
        list->setFixedHeight(4 +
                             qBound(1, list->count(), 4) * qMax(39, list->fontMetrics().height() + 16));
        edit->setEnabled(false);
        del->setEnabled(false);
    };
    auto save = [=](QString id, QString code) {
        auto cfg = prefs();
        auto entries = cfg.value("appLanguages").toStringList();
        entries.removeIf([&](const QString &row) { return row.startsWith(id + '='); });
        if (!code.isEmpty())
            entries << id + "=" + code;
        cfg.setValue("appLanguages", entries);
        cfg.sync();
        reload();
        publish(owner);
    };
    auto pick = [=](QString initial) {
        QDialog dialog(owner);
        dialog.setWindowTitle(tr2("Application language", "لغة التطبيق"));
        dialog.setMinimumWidth(410);
        auto layout = new QVBoxLayout(&dialog);
        auto box = group(layout);
        auto apps = new Choice("languageApp");
        auto codes = new Choice("languageAppChoice");
        settingRow(box, tr2("Application", "التطبيق"), apps);
        divider(box);
        settingRow(box, tr2("Language", "اللغة"), codes);
        for (const auto &entry : programs()) {
            if (initial.isEmpty() && !appLanguage(prefs(), entry.id).isEmpty())
                continue;
            if (!initial.isEmpty() && entry.id != initial)
                continue;
            apps->addItem(entry.icon, entry.title, entry.id);
            apps->setItemData(apps->count() - 1, entry.native, Qt::UserRole + 1);
        }
        if (!apps->count())
            return;
        apps->setEnabled(initial.isEmpty());
        auto update = [=] {
            codes->clear();
            for (auto code : languageOptions()) {
                if (apps->currentData(Qt::UserRole + 1).toBool() && !danaLanguage(code))
                    continue;
                codes->addItem(languageName(code), code);
            }
            codes->setCurrentIndex(
                qMax(0, codes->findData(appLanguage(prefs(), apps->currentData().toString()))));
        };
        QObject::connect(apps, &QComboBox::currentIndexChanged, codes, update);
        update();
        auto buttons = actions(&dialog, layout);
        if (!initial.isEmpty())
            buttons->button(QDialogButtonBox::Ok)->setText(tr2("Done", "تم"));
        if (dialog.exec() == QDialog::Accepted)
            save(apps->currentData().toString(), codes->currentData().toString());
    };
    QObject::connect(list, &QListWidget::currentRowChanged, owner, [=](int i) {
        del->setEnabled(i >= 0);
        edit->setEnabled(i >= 0);
    });
    QObject::connect(add, &QToolButton::clicked, owner, [=] { pick({}); });
    QObject::connect(del, &QToolButton::clicked, owner, [=] {
        if (list->currentItem())
            save(list->currentItem()->data(Qt::UserRole).toString(), {});
    });
    QObject::connect(edit, &QPushButton::clicked, owner, [=] {
        if (list->currentItem())
            pick(list->currentItem()->data(Qt::UserRole).toString());
    });
    QObject::connect(list, &QListWidget::itemDoubleClicked, owner,
                     [=](QListWidgetItem *item) { pick(item->data(Qt::UserRole).toString()); });
    reload();
}
} // namespace
QString territoryLabel(const QLocale &locale) {
    if (locale.language() == QLocale::C)
        return territoryLabel(QLocale("en_US"));
    return localized(QLocale::territoryToCode(locale.territory()),
                     QLocale::territoryToString(locale.territory()));
}
void languagePanel(Frame *owner, QVBoxLayout *page) {
    preferred(owner, page);
    formats(owner, page);
    textSettings(owner, page);
    applications(owner, page);
}
} // namespace DK
