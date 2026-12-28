// Compositor popups cannot be parented to a layer surface. All menu columns
// share one keyboard grab, one output and the original guarded QAction tree.
class CommandRow : public QStyledItemDelegate {
  public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &i) const override {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        QRect r = opt.rect;
        auto fg = opt.palette.color(QPalette::Text);
        if (i.data(Qt::UserRole).toBool()) {
            fg.setAlpha(42);
            p->fillRect(QRect(r.x() + 10, r.center().y(), r.width() - 20, 1), fg);
            p->restore();
            return;
        }
        bool selected = opt.state.testFlag(QStyle::State_Selected);
        if (selected) {
            p->setPen(Qt::NoPen);
            p->setBrush(opt.palette.color(QPalette::Highlight));
            p->drawRoundedRect(r.adjusted(0, 1, 0, -1), 8, 8);
            fg = Qt::white;
        }
        if (!i.flags().testFlag(Qt::ItemIsEnabled))
            fg.setAlpha(110);
        auto area = [&](int x, int w) {
            return QRect(rtl() ? r.right() + 1 - x - w : r.x() + x, r.y(), w, r.height());
        };
        p->setFont(opt.font);
        p->setPen(fg);
        if (i.data(Qt::UserRole + 1).toBool()) {
            p->setPen(QPen(fg, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            auto c = area(5, 16).center();
            p->drawPolyline(QPolygon{c + QPoint(-4, 0), c + QPoint(-1, 3), c + QPoint(5, -4)});
        } else {
            paintCommandSymbol(p, area(5, 16).center(), fg, i.data(Qt::UserRole + 5).toString());
        }
        auto key = i.data(Qt::UserRole + 2).toString();
        int trail = 15;
        if (i.data(Qt::UserRole + 3).toBool()) {
            auto c = area(r.width() - 22, 14).center();
            int d = rtl() ? -1 : 1;
            p->setPen(QPen(fg, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->drawPolyline(
                QPolygon{c + QPoint(-2 * d, -4), c + QPoint(2 * d, 0), c + QPoint(-2 * d, 4)});
            trail = 28;
        } else if (!key.isEmpty()) {
            QColor faded = fg;
            if (!selected)
                faded.setAlpha(qMin(165, fg.alpha()));
            p->setPen(faded);
            int width = qMin(r.width() / 2, opt.fontMetrics.horizontalAdvance(key) + 4);
            p->drawText(area(r.width() - width - 12, width), Qt::AlignCenter,
                        QString(QChar(0x200e)) + key);
            trail += width + 14;
        }
        p->setPen(fg);
        auto label = area(24, qMax(1, r.width() - 24 - trail));
        p->drawText(label, Qt::AlignLeading | Qt::AlignVCenter | Qt::TextSingleLine,
                    opt.fontMetrics.elidedText(i.data().toString(), Qt::ElideRight, label.width()));
        p->restore();
    }
};
class MenuLayer : public Panel {
    struct Column {
        Glass *card;
        QListWidget *list;
        QList<QPointer<QAction>> actions;
        QPointer<QAction> parent;
    };
    QList<Column> columns;
    QPointer<QMenuBar> bar;
    QPointer<QAction> section;
    QTimer hover;
    QRect highlight;
    QLineEdit *search = nullptr;
    void trim(int size) {
        hover.stop();
        while (columns.size() > size) {
            auto card = columns.takeLast().card;
            card->hide();
            card->deleteLater();
        }
        if (!size)
            search = nullptr;
        update();
    }
    void highlightFirst(QListWidget *list) {
        for (int i = 0; i < list->count(); ++i)
            if (list->item(i)->flags().testFlag(Qt::ItemIsEnabled) && !list->item(i)->isHidden()) {
                list->setCurrentRow(i);
                return;
            }
        list->setCurrentRow(-1);
    }
    void choose(int depth, int index, bool openOnly = false) {
        if (depth < 0 || depth >= columns.size())
            return;
        auto &column = columns[depth];
        auto a = column.actions.value(index);
        if (!a || !a->isEnabled() || !a->isVisible() || a->isSeparator())
            return;
        if (auto m = a->menu()) {
            if (columns.size() > depth + 1 && columns[depth + 1].parent == a) {
                if (!openOnly)
                    columns[depth + 1].list->setFocus();
                return;
            }
            trim(depth + 1);
            column.list->scrollToItem(column.list->item(index));
            auto r = column.list->visualItemRect(column.list->item(index));
            add(m, column.card->geometry(), column.list->viewport()->mapTo(this, r.topLeft()).y() - 6,
                !openOnly);
        } else if (!openOnly && invoke)
            invoke(a);
    }
    void collect(QMenu *m, QString path) {
        for (auto a : m->actions()) {
            if (a->isSeparator() || !a->isVisible() || !a->isEnabled())
                continue;
            auto label = a->text().section('\t', 0, 0);
            if (a->menu())
                collect(a->menu(), path + " › " + label);
            else
                addEntry(a, path + " › " + label, true);
        }
    }
    void addEntry(QAction *a, QString text, bool result = false) {
        auto &c = columns.last();
        auto item = new QListWidgetItem(text, c.list);
        c.actions.append(a);
        item->setData(Qt::UserRole, a->isSeparator());
        item->setData(Qt::UserRole + 1, a->isChecked());
        item->setData(Qt::UserRole + 2, a->text().section('\t', 1).left(30));
        item->setData(Qt::UserRole + 3, !!a->menu());
        item->setData(Qt::UserRole + 4, result);
        item->setData(Qt::UserRole + 5, a->property("commandSymbol"));
        item->setSizeHint({0, a->isSeparator() ? 9 : qMax(30, c.list->fontMetrics().height() + 10)});
        if (!a->isEnabled() || a->isSeparator())
            item->setFlags(Qt::NoItemFlags);
        item->setHidden(result);
    }
    void add(QMenu *m, QRect parent, int y, bool keyboard) {
        const int depth = columns.size();
        auto card = new Glass;
        card->setParent(this);
        card->radius = 18;
        card->alpha = dark() ? 225 : 229;
        auto layout = new QVBoxLayout(card);
        layout->setContentsMargins(6, 6, 6, 6);
        layout->setSpacing(3);
        auto list = new QListWidget;
        list->setItemDelegate(new CommandRow(list));
        list->setAccessibleName(m->title());
        list->setMouseTracking(true);
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        list->setStyleSheet("QListWidget{background:transparent;border:0;outline:none;padding:0;}"
                            "QScrollBar:vertical{width:6px;background:transparent;}");
        columns.append({card, list, {}, m->menuAction()});
        bool help = !depth && m->property("commandSearch").toBool();
        if (help) {
            search = new QLineEdit;
            search->setPlaceholderText(tr2("Search menu commands", "البحث في أوامر القوائم"));
            search->setAccessibleName(search->placeholderText());
            search->installEventFilter(this);
            layout->addWidget(search);
        }
        layout->addWidget(list);
        int h = 12, w = help ? 390 : 224;
        for (auto a : m->actions()) {
            if (!a->isVisible())
                continue;
            auto label = a->text().section('\t', 0, 0);
            addEntry(a, label);
            auto fm = list->fontMetrics();
            w = qMax(w, 84 + fm.horizontalAdvance(label) +
                            fm.horizontalAdvance(a->text().section('\t', 1)));
            h += list->item(list->count() - 1)->sizeHint().height();
        }
        if (help) {
            for (auto a : bar->actions())
                if (a->menu() && a->menu() != m)
                    collect(a->menu(), a->text().replace("&&", "&"));
            h += search->sizeHint().height() + 5;
            connect(search, &QLineEdit::textChanged, card, [this, card, list, h](QString text) {
                if (columns.isEmpty() || columns.first().card != card)
                    return;
                trim(1);
                text = text.trimmed();
                int total = 0;
                for (int i = 0; i < list->count(); ++i) {
                    auto item = list->item(i);
                    bool result = item->data(Qt::UserRole + 4).toBool();
                    item->setHidden(text.isEmpty()
                                        ? result
                                        : !result || !item->text().contains(text, Qt::CaseInsensitive));
                    if (!item->isHidden())
                        total += item->sizeHint().height();
                }
                card->resize(card->width(),
                             qMin(height() - 39, text.isEmpty() ? h : qMin(480, total + 54)));
                highlightFirst(list);
                update();
            });
        }
        w = qMin(qMin(w, 490), width() - 10);
        h = qMin(h, height() - 39);
        int x = rtl() ? parent.right() + 1 - w : parent.x();
        if (depth) {
            x = rtl() ? parent.left() - w + 3 : parent.right() - 2;
            if (x < 3 || x + w > width() - 3)
                x = rtl() ? parent.right() - 2 : parent.left() - w + 3;
        }
        card->setGeometry(qBound(4, x, width() - w - 4), qBound(31, y, height() - h - 4), w, h);
        connect(list, &QListWidget::itemEntered, card, [this, list, depth](QListWidgetItem *item) {
            if (depth >= columns.size() || columns[depth].list != list)
                return;
            int row = list->row(item);
            if (columns.size() > depth + 1 &&
                columns[depth + 1].parent != columns[depth].actions.value(row))
                trim(depth + 1);
            hover.stop();
            if (!item->flags().testFlag(Qt::ItemIsEnabled))
                return;
            list->setCurrentItem(item);
            hover.disconnect();
            connect(&hover, &QTimer::timeout, list, [=, this] { choose(depth, row, true); });
            hover.start(170);
        });
        connect(list, &QListWidget::itemClicked, card, [this, list, depth](QListWidgetItem *item) {
            if (depth < columns.size() && columns[depth].list == list)
                choose(depth, list->row(item));
        });
        list->installEventFilter(this);
        card->show();
        card->raise();
        if (help)
            search->setFocus();
        else if (keyboard) {
            list->setFocus();
            highlightFirst(list);
        } else if (!depth)
            list->setFocus();
        update();
    }
    void cycle(int delta) {
        if (!bar)
            return;
        auto tabs = bar->actions();
        int pos = tabs.indexOf(section);
        for (int n = 0; n < tabs.size(); n++) {
            pos = (pos + delta + tabs.size()) % tabs.size();
            if (tabs[pos]->isEnabled() && tabs[pos]->isVisible()) {
                open(bar, tabs[pos], true);
                break;
            }
        }
    }
    bool eventFilter(QObject *obj, QEvent *event) override {
        if (event->type() != QEvent::KeyPress || columns.isEmpty())
            return false;
        auto key = static_cast<QKeyEvent *>(event);
        int code = key->key();
        int depth = columns.size() - 1;
        auto list = columns.last().list;
        hover.stop();
        if (code == Qt::Key_Escape) {
            if (depth) {
                trim(depth);
                columns.last().list->setFocus();
            } else if (dismiss)
                dismiss();
            return true;
        }
        if (code == Qt::Key_Enter || code == Qt::Key_Return || (!search && code == Qt::Key_Space)) {
            choose(depth, list->currentRow());
            return true;
        }
        if (search && obj == search && (code == Qt::Key_Down || code == Qt::Key_Up)) {
            list->setFocus();
            if (list->currentRow() < 0)
                highlightFirst(list);
            return true;
        }
        if (search && obj == search && !search->text().isEmpty())
            return false;
        if (code == Qt::Key_Left || code == Qt::Key_Right) {
            bool forward = (code == Qt::Key_Right) != rtl();
            if (!forward && depth) {
                trim(depth);
                columns.last().list->setFocus();
            } else if (forward && columns.last().actions.value(list->currentRow()) &&
                       columns.last().actions.value(list->currentRow())->menu())
                choose(depth, list->currentRow());
            else
                cycle(forward ? 1 : -1);
            return true;
        }
        return false;
    }

  public:
    std::function<void(QAction *)> invoke;
    MenuLayer() {
        hover.setSingleShot(true);
        setMouseTracking(true);
    }
    void open(QMenuBar *b, QAction *s, bool keyboard) {
        if (!b || !s || !s->menu() || !s->isEnabled())
            return;
        trim(0);
        bar = b;
        section = s;
        auto r = b->actionGeometry(s);
        highlight = QRect(b->mapTo(b->window(), r.topLeft()), r.size());
        add(s->menu(), highlight, 32, keyboard);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (live())
            p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(rect(), Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setPen(Qt::NoPen);
        p.setBrush(dark() ? QColor(255, 255, 255, 36) : QColor(12, 31, 54, 35));
        p.drawRoundedRect(highlight.adjusted(0, 1, 0, -1), 7, 7);
        for (auto &c : columns) {
            QRectF r = c.card->geometry();
            for (int n = 12; n > 0; --n) {
                p.setBrush(QColor(7, 14, 28, n < 5 ? 10 : 3));
                p.drawRoundedRect(r.adjusted(-n, 4 - n, n, 4 + n), 18 + n, 18 + n);
            }
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!bar || e->pos().y() > 30)
            return;
        auto a = bar->actionAt(bar->mapFrom(bar->window(), e->pos()));
        if (a && a != section)
            open(bar, a, false);
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (childAt(e->pos()))
            return;
        auto a =
            bar && e->pos().y() <= 30 ? bar->actionAt(bar->mapFrom(bar->window(), e->pos())) : nullptr;
        if (a && a != section)
            open(bar, a, false);
        else if (dismiss)
            dismiss();
    }
};
