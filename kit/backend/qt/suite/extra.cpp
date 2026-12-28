#include "suite.hpp"
namespace Suite {
bool Window::extra() {
    if (id == "grapher" || id == "studio" || id == "picker") {
        auto bar = row();
        auto image = label("");
        area->addWidget(image, 1);
        image->setAlignment(Qt::AlignCenter);
        image->setMinimumHeight(290);
        auto showImage = [=, this](QString file) {
            QPixmap p(file);
            if (!p.isNull()) {
                image->setPixmap(p.scaled(820, 390, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                showStatus(file);
            }
        };
        if (id == "picker") {
            auto lens = label("");
            lens->setAlignment(Qt::AlignCenter);
            image->setMinimumHeight(64);
            area->addWidget(lens);
            auto colors = list(records("colors"));
            colors->setMaximumHeight(125);
            auto choose = [=, this] {
                run("slurp", {"-p", "-f", "%x,%y 1x1"}, [=, this](QString point) {
                    auto out =
                        storage() + "/pixel-" + QUuid::createUuid().toString(QUuid::Id128) + ".png";
                    int x = point.section(',', 0, 0).toInt(),
                        y = point.section(',', 1, 1).section(' ', 0, 0).toInt();
                    auto screen = QGuiApplication::screenAt(QPoint(x, y));
                    QRect box(x - 9, y - 9, 19, 19);
                    if (screen)
                        box = box.intersected(screen->geometry());
                    auto region = QString("%1,%2 %3x%4")
                                      .arg(box.x())
                                      .arg(box.y())
                                      .arg(box.width())
                                      .arg(box.height());
                    run("grim", {"-s", "1", "-g", region, out}, [=, this](QString) {
                        QImage im(out);
                        QFile::remove(out);
                        if (im.isNull())
                            return;
                        auto pos = QPoint(x, y) - box.topLeft();
                        if (!im.rect().contains(pos))
                            return;
                        auto c = im.pixelColor(pos);
                        auto zoom = QPixmap::fromImage(im).scaled(im.size() * 12, Qt::KeepAspectRatio,
                                                                  Qt::FastTransformation);
                        QPainter marker(&zoom);
                        marker.setPen(QPen(Qt::white, 2));
                        marker.drawRect(QRect(pos * 12, QSize(12, 12)));
                        marker.setPen(QPen(Qt::black, 1));
                        marker.drawRect(QRect(pos * 12 - QPoint(1, 1), QSize(14, 14)));
                        marker.end();
                        lens->setPixmap(zoom);
                        auto line =
                            c.name().toUpper() + QString("    RGB(%1, %2, %3)    HSL(%4°, %5%, %6%)")
                                                     .arg(c.red())
                                                     .arg(c.green())
                                                     .arg(c.blue())
                                                     .arg(qMax(0, c.hslHue()))
                                                     .arg(qRound(c.hslSaturationF() * 100))
                                                     .arg(qRound(c.lightnessF() * 100));
                        image->setStyleSheet(
                            "font-size:22px;border-radius:16px;background:" + c.name() +
                            ";color:" + (c.lightness() > 128 ? "black" : "white"));
                        image->setText(line);
                        history(colors, "colors", line);
                        qApp->clipboard()->setText(c.name());
                    });
                });
            };
            action(bar, T("Pick a pixel", "اختيار نقطة"), choose);
            action(bar, T("Screen Capture", "التقاط الشاشة"), [this] { start("dana-capture"); });
            connect(colors, &QListWidget::itemActivated, this,
                    [](auto i) { qApp->clipboard()->setText(i->text()); });
            return true;
        }
        if (id == "studio") {
            auto prompt = field(bar, T("Describe an image", "صِف الصورة"));
            auto kind =
                choice(bar, {T("Photo", "صورة"), T("Ink", "حبر"), T("Watercolor", "ألوان مائية")});
            auto m = row();
            auto model = field(m, T("Local model", "النموذج المحلي"), db().value("model").toString());
            action(m, T("Select model", "اختيار النموذج"), [=, this] {
                auto f = QFileDialog::getOpenFileName(this, {}, {}, "Model (*.safetensors *.gguf)");
                if (!f.isEmpty()) {
                    model->setText(f);
                    db().setValue("model", f);
                }
            });
            auto resources = row();
            action(resources, T("About this model", "معلومات النموذج وشروطه"), [] {
                openPage("https://huggingface.co/stable-diffusion-v1-5/stable-diffusion-v1-5");
            });
            action(resources, T("Download SD 1.5 · 4.27 GB", "تنزيل SD 1.5 · ٤٫٢٧ غ.ب"), [=, this] {
                if (QMessageBox::question(
                        this, windowTitle(),
                        T("Download the SD 1.5 model from Hugging Face for your account? Review the "
                          "model terms first. Keep this window open until verification finishes.",
                          "تنزيل نموذج SD 1.5 من Hugging Face لحسابك؟ راجع شروط النموذج أولًا. أبقِ "
                          "النافذة مفتوحة حتى اكتمال التحقق."),
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
                    return;
                task(
                    {"studio-download"},
                    [=, this](QString f) {
                        model->setText(f);
                        db().setValue("model", f);
                        showStatus(T("Model verified", "تم التحقق من النموذج"));
                    },
                    {}, 7200000);
            });
            action(bar, T("Generate", "توليد"), [=, this] {
                if (!QFileInfo(model->text()).isFile() || prompt->text().isEmpty() ||
                    Paths::findExecutable("sd-cli").isEmpty()) {
                    showStatus(T("Requires stable-diffusion.cpp (sd-cli) and a local model.",
                                 "يتطلب sd-cli ونموذجًا محليًا."));
                    return;
                }
                auto dir = Paths::writableLocation(Paths::PicturesLocation) + "/Dana";
                if (!QDir().mkpath(dir))
                    return;
                auto f = dir + "/" + timeStamp() + ".png";
                run(
                    "sd-cli",
                    {"-m", model->text(), "-p",
                     QStringList{"photo", "ink drawing", "watercolor"}.at(kind->currentIndex()) + ", " +
                         prompt->text(),
                     "-W", "384", "-H", "384", "--steps", "15", "-o", f},
                    [=](QString) { showImage(f); }, {}, 900000);
            });
            showStatus(T("Select a local model. The description stays on this device.",
                         "اختر نموذجًا محليًا. يبقى الوصف على جهازك."));
            return true;
        }
        auto expr = field(bar, "f(x) = ", fileArg.isEmpty() ? "sin(x)" : fileArg);
        auto dim = choice(bar, {"2D", "3D"});
        auto scale = new QSpinBox;
        scale->setRange(1, 80);
        scale->setValue(8);
        bar->addWidget(scale);
        auto angle = new QSpinBox;
        angle->setRange(-180, 180);
        angle->setSuffix("°");
        angle->setSingleStep(15);
        angle->setAccessibleName(T("Rotation", "التدوير"));
        bar->addWidget(angle);
        angle->hide();
        connect(dim, &QComboBox::currentIndexChanged, this, [=](int v) { angle->setVisible(v == 1); });
        auto graph = [=, this] {
            task({"plot", expr->text(), dim->currentText(), QString::number(scale->value()),
                  QString::number(angle->value())},
                 showImage);
        };
        auto debounce = new QTimer(this);
        debounce->setSingleShot(true);
        connect(debounce, &QTimer::timeout, this, graph);
        connect(angle, &QSpinBox::valueChanged, this, [=] { debounce->start(220); });
        action(bar, T("Plot", "رسم"), graph);
        connect(expr, &QLineEdit::returnPressed, this, graph);
        action(bar, T("Export PNG", "تصدير PNG"), [=, this] {
            auto f = QFileDialog::getSaveFileName(this, {}, "graph.png");
            if (!f.isEmpty() && !QFile::copy(storage() + "/plot.png", f))
                showStatus(T("Choose a new name", "اختر اسمًا جديدًا"));
        });
        graph();
        return true;
    }
    if (id == "shortcuts") {
        auto r = row();
        auto name = field(r, T("Shortcut name", "اسم الاختصار"));
        auto choices = new QComboBox;
        for (auto line :
             readFile(QCoreApplication::applicationDirPath() + "/../share/danaos/entries.tsv")
                 .split('\n')) {
            auto e = line.split('\t');
            if (e.size() == 6 && e[1] != id)
                choices->addItem(e[rtl() ? 3 : 2], e[1]);
        }
        r->addWidget(choices);
        auto steps = list();
        steps->setDragDropMode(QAbstractItemView::InternalMove);
        auto add = [=](QString k) {
            auto i = choices->findData(k);
            if (i < 0)
                return;
            auto item = new QListWidgetItem(choices->itemText(i), steps);
            item->setData(Qt::UserRole, k);
        };
        action(r, T("Add", "إضافة"), [=] { add(choices->currentData().toString()); });
        action(r, T("Remove", "إزالة"), [=] { delete steps->takeItem(steps->currentRow()); });
        auto bottom = row();
        auto rules = row();
        auto condition =
            field(rules, T("Optional file required to run", "ملف يشترط وجوده للتشغيل (اختياري)"));
        action(rules, T("Choose", "اختيار"),
               [=, this] { condition->setText(QFileDialog::getOpenFileName(this)); });
        auto loops = new QSpinBox;
        loops->setRange(1, 3);
        loops->setSuffix(" ×");
        rules->addWidget(loops);
        auto presets = choice(bottom, records("workflows"));
        presets->addItem(T("Plan my day", "تنظيم اليوم"));
        auto load = [=](QString key) {
            steps->clear();
            name->setText(key);
            condition->setText(db().value("requires/" + key).toString());
            loops->setValue(db().value("loops/" + key, 1).toInt());
            auto items = records("flow/" + key);
            if (items.isEmpty())
                items = {"calendar", "reminders", "weather"};
            for (auto s : items)
                add(s);
        };
        connect(presets, &QComboBox::textActivated, this, load);
        if (!fileArg.isEmpty() && presets->findText(fileArg) >= 0)
            presets->setCurrentText(fileArg);
        load(presets->currentText());
        action(bottom, T("Save", "حفظ"), [=] {
            auto key = name->text().trimmed();
            if (key.isEmpty() || key.contains('/'))
                return;
            QStringList items;
            for (int i = 0; i < steps->count(); i++)
                items << steps->item(i)->data(Qt::UserRole).toString();
            if (items.isEmpty())
                return;
            db().setValue("requires/" + key, condition->text());
            db().setValue("loops/" + key, loops->value());
            db().setValue("flow/" + key, items);
            remember("workflows", key);
            if (presets->findText(key) < 0)
                presets->addItem(key);
        });
        action(bottom, T("Run", "تشغيل"), [=, this] {
            if (!condition->text().isEmpty() && !QFileInfo(condition->text()).isFile()) {
                showStatus(T("Required file missing", "الملف المطلوب غير موجود"));
                return;
            }
            for (int i = 0; i < qMin(12, steps->count() * loops->value()); i++) {
                auto k = steps->item(i % steps->count())->data(Qt::UserRole).toString();
                auto arg = k == "script" ? db().value("scriptFile/" + name->text().trimmed()).toString()
                                         : QString();
                QTimer::singleShot(i * 450, this, [this, k, arg] { launch(k, arg); });
            }
        });
        action(bottom, T("Batch", "دفعة ملفات"), [this] { launch("batch"); });
        showStatus(T("Drag steps into order. Up to 12 launches per run.",
                     "اسحب الخطوات لترتيبها. حتى ١٢ تطبيقًا في كل تشغيل."));
        return true;
    }
    if (id == "migration" || id == "import" || id == "batch") {
        auto bar = row();
        auto src = field(bar, T("Source folder", "مجلد المصدر"));
        action(bar, T("Browse", "تصفّح"),
               [=, this] { src->setText(QFileDialog::getExistingDirectory(this)); });
        auto dest = field(bar, T("Destination", "الوجهة"),
                          id == "import" ? Paths::writableLocation(Paths::PicturesLocation) + "/Dana"
                                         : QDir::homePath() + "/Dana-" + timeStamp());
        action(bar, T("Choose", "اختيار"), [=, this] {
            auto f = QFileDialog::getExistingDirectory(this);
            if (!f.isEmpty())
                dest->setText(f);
        });
        auto files = list();
        auto bottom = row();
        auto suffix = choice(bottom, {T("Copy", "نسخ"), "PNG", "JPEG"});
        suffix->setVisible(id == "batch");
        auto prefix = field(bottom, T("Name prefix", "بادئة الاسم"));
        prefix->setVisible(id == "batch");
        auto preview = [=, this] {
            files->clear();
            if (!QDir::isAbsolutePath(src->text()))
                return;
            QDir source(src->text());
            auto all = source.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot |
                                            QDir::NoSymLinks);
            for (auto f : all) {
                if (id == "import" && !f.isDir() &&
                    !QMimeDatabase().mimeTypeForFile(f.absoluteFilePath()).name().startsWith("image/"))
                    continue;
                auto i = new QListWidgetItem(f.fileName(), files);
                i->setCheckState(Qt::Unchecked);
            }
            showStatus(T("Select items. Existing files will never be overwritten.",
                         "حدّد العناصر. لن تُستبدل الملفات الموجودة."));
        };
        connect(src, &QLineEdit::textChanged, this, preview);
        action(bottom, T("Select all", "تحديد الكل"), [=] {
            for (int i = 0; i < files->count(); i++)
                files->item(i)->setCheckState(Qt::Checked);
        });
        action(bottom, T("Copy selected", "نسخ المحدد"), [=, this] {
            auto input = QJsonArray();
            for (int i = 0; i < files->count(); i++)
                if (files->item(i)->checkState() == Qt::Checked)
                    input.append(files->item(i)->text());
            if (input.isEmpty() || !QDir::isAbsolutePath(dest->text()))
                return;
            if (QMessageBox::question(this, windowTitle(),
                                      QString::number(input.size()) + " → " + dest->text() + " ?") !=
                QMessageBox::Yes)
                return;
            task({"copy", src->text(), dest->text(), prefix->text(),
                  suffix->currentIndex() ? suffix->currentText() : "copy"},
                 {}, QJsonDocument(input).toJson(), 900000);
        });
        if (id == "migration") {
            auto net = row();
            action(net, T("Find nearby shares", "البحث عن مجلدات على الشبكة"), [this] {
                task({"nearby"}, [this](QString hosts) {
                    auto shares = hosts.split('\n', Qt::SkipEmptyParts);
                    shares.removeDuplicates();
                    if (shares.isEmpty()) {
                        showStatus(T("No shares found", "لم يتم العثور على مجلدات"));
                        return;
                    }
                    auto url = QInputDialog::getItem(this, windowTitle(), T("Connect", "اتصال"), shares,
                                                     0, false);
                    if (!url.isEmpty())
                        run("gio", {"mount", url}, [this](QString) {
                            showStatus(T("Select the mounted folder", "حدّد المجلد المتصل"));
                        });
                });
            });
            action(net, T("Connected folders", "المجلدات المتصلة"), [=, this] {
                auto f = QFileDialog::getExistingDirectory(
                    this, {}, Paths::writableLocation(Paths::RuntimeLocation) + "/gvfs");
                if (!f.isEmpty())
                    src->setText(f);
            });
        }
        if (id == "batch") {
            auto rules = row();
            auto ext = field(rules, T("Extension e.g. png", "الامتداد مثل png"));
            auto min = new QSpinBox;
            min->setRange(0, 1000000);
            min->setSuffix(" KiB");
            rules->addWidget(min);
            action(rules, T("Select matching files", "تحديد الملفات المطابقة"), [=, this] {
                int count = 0;
                for (int i = 0; i < files->count(); ++i) {
                    auto item = files->item(i);
                    QFileInfo info(src->text() + "/" + item->text());
                    bool match =
                        info.isFile() && info.size() >= 1024LL * min->value() &&
                        (ext->text().isEmpty() ||
                         info.suffix().compare(ext->text().trimmed(), Qt::CaseInsensitive) == 0);
                    item->setCheckState(match ? Qt::Checked : Qt::Unchecked);
                    count += match;
                }
                showStatus(T("Selected ", "العناصر المحددة ") + QString::number(count));
            });
        }
        if (id == "import") {
            auto scan = row();
            action(scan, T("Scanners", "الماسحات"), [this] {
                run("scanimage", {"-L"},
                    [this](QString s) { QMessageBox::information(this, windowTitle(), s); });
            });
            action(scan, T("Scan to PDF", "مسح إلى PDF"),
                   [=, this] { task({"scan", dest->text()}, {}, {}, 180000); });
            action(scan, T("Camera list", "صور الكاميرا"), [=, this] {
                run("gphoto2", {"--list-files"}, [=](QString s) {
                    files->clear();
                    files->addItems(s.split('\n'));
                });
            });
            action(scan, T("Import camera", "استيراد من الكاميرا"),
                   [=, this] { task({"gphoto", dest->text()}, {}, {}, 900000); });
        }
        return true;
    }
    if (id == "fonts") {
        auto r = row();
        auto font = new QFontComboBox;
        r->addWidget(font);
        auto size = new QSpinBox;
        size->setRange(10, 140);
        size->setValue(35);
        r->addWidget(size);
        auto sample = new QTextEdit;
        sample->setPlainText(
            "دانة · أهلاً بالعالم\nDana · The quick brown fox\n٠١٢٣٤٥٦٧٨٩  ABC  0123456789");
        area->addWidget(sample, 1);
        auto update = [=] {
            auto f = font->currentFont();
            f.setPointSize(size->value());
            sample->setFont(f);
        };
        connect(font, &QFontComboBox::currentFontChanged, this, update);
        connect(size, &QSpinBox::valueChanged, this, update);
        update();
        auto collections = row();
        auto named = choice(collections, records("fontFavorites"));
        named->setMinimumWidth(120);
        connect(named, &QComboBox::textActivated, this,
                [=](QString family) { font->setCurrentFont(QFont(family)); });
        action(collections, T("Favorite", "تفضيل"), [=] {
            auto f = font->currentFont().family();
            remember("fontFavorites", f);
            if (named->findText(f) < 0)
                named->addItem(f);
            named->setCurrentText(f);
        });
        auto enabled = choice(collections, {T("Enabled", "مفعّل"), T("Disabled", "معطّل")});
        auto managed = choice(collections, {});
        managed->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        managed->setMinimumContentsLength(12);
        auto refresh = [=] {
            managed->clear();
            auto path = enabled->currentIndex()
                            ? storage() + "/disabled-fonts"
                            : Paths::writableLocation(Paths::GenericDataLocation) + "/fonts";
            managed->addItems(QDir(path).entryList({"*.ttf", "*.otf"}, QDir::Files | QDir::NoSymLinks));
        };
        connect(enabled, &QComboBox::currentIndexChanged, this, refresh);
        refresh();
        action(collections, T("Toggle", "تبديل الحالة"), [=, this] {
            if (!managed->currentText().isEmpty())
                task({"font-enable", managed->currentText(), enabled->currentIndex() ? "1" : "0"},
                     [=](QString) { refresh(); });
        });
        auto source = std::make_shared<QString>();
        action(r, T("Preview file", "معاينة خط"), [=, this] {
            auto path = QFileDialog::getOpenFileName(this, {}, {}, "Fonts (*.otf *.ttf)");
            int i = QFontDatabase::addApplicationFont(path);
            if (i < 0)
                return;
            *source = path;
            font->setCurrentFont(QFont(QFontDatabase::applicationFontFamilies(i).value(0)));
            update();
        });
        action(r, T("Install", "تثبيت"), [=, this] {
            if (!source->isEmpty())
                task({"font", *source}, [=](QString) { refresh(); });
        });
        return true;
    }
    return false;
}
} // namespace Suite
