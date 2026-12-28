#include "suite.hpp"
#include "playback.hpp"
#include <csignal>
namespace Suite {
bool Window::media() {
    if (id == "messages" || id == "calls" || id == "find" || id == "phone" || id == "contacts" ||
        id == "mirror" || id == "passwords" || id == "stocks" || id == "board" || id == "sharing" ||
        id == "bluetooth") {
        auto logo = label("");
        logo->setAlignment(Qt::AlignCenter);
        logo->setPixmap(QIcon::fromTheme("org.danaos." + id).pixmap(88, 88));
        area->addStretch();
        area->addWidget(logo);
        auto info = label("");
        info->setStyleSheet("font-size:17px;");
        info->setAlignment(Qt::AlignCenter);
        area->addWidget(info);
        auto web = [this](QString title, QString url) { action(area, title, [=] { openPage(url); }); };
        if (id == "messages") {
            info->setText(T("Connect your phone. iPhone requires your BlueBubbles server on macOS.",
                            "اختر هاتفك. للآيفون يلزم خادم BlueBubbles على ماك."));
            action(area, "iPhone · BlueBubbles", [this] { start("/opt/bluebubbles/bluebubbles"); });
            action(area, "Android · Google Messages",
                   [this] { start("brave-browser", {"--app=https://messages.google.com/web/"}); });
            action(area, T("Open contacts", "فتح جهات الاتصال"), [this] { launch("contacts"); });
            action(area, T("Phone pairing", "إقران الهاتف"), [this] { start("blueman-manager"); });
        }
        if (id == "calls") {
            auto r = row();
            auto name = field(r, T("Private meeting name", "اسم الاجتماع الخاص"),
                              "Dana-" + QUuid::createUuid().toString(QUuid::Id128));
            auto link = [=] {
                auto s = name->text().trimmed();
                if (s.startsWith("https://meet.jit.si/"))
                    s = QUrl(s).path().mid(1);
                return "https://meet.jit.si/" + urlPart(s);
            };
            action(area, T("Draft an invitation", "تحضير دعوة بالبريد"), [=] {
                if (!name->text().trimmed().isEmpty())
                    openPage("mailto:?body=" + urlPart(link()));
            });
            info->setText(T("Invite people you trust. The room opens on Jitsi Meet.",
                            "شارك الرابط مع من تثق به. يفتح الاجتماع في Jitsi Meet."));
            action(r, T("Copy link", "نسخ الرابط"), [=] { qApp->clipboard()->setText(link()); });
            action(r, T("Join", "انضمام"), [=] {
                if (!name->text().trimmed().isEmpty())
                    openPage(link());
            });
        }
        if (id == "phone") {
            info->setText(T("Pair your phone over Bluetooth before calling.",
                            "اقرن جوالك عبر البلوتوث قبل الاتصال."));
            action(area, "Bluetooth", [this] { start("blueman-manager"); });
            action(area, "Kaller", [this] { start("kaller"); });
        }
        if (id == "contacts") {
            info->setText(T("Local contacts", "جهات الاتصال المحلية"));
            auto bar = row();
            auto term = field(bar, T("Search", "بحث"));
            auto table = new QTableWidget(0, 3);
            table->setObjectName("contacts");
            table->setHorizontalHeaderLabels(
                {T("Name", "الاسم"), T("Phone", "الهاتف"), T("Email", "البريد")});
            table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
            table->setSelectionBehavior(QAbstractItemView::SelectRows);
            table->setSelectionMode(QAbstractItemView::SingleSelection);
            table->setMinimumHeight(185);
            area->addWidget(table, 4);
            auto data = [=] {
                QJsonArray items;
                for (int i = 0; i < table->rowCount(); ++i) {
                    QJsonArray card;
                    for (int j = 0; j < 3; ++j) {
                        auto item = table->item(i, j);
                        card.append(item ? item->text().trimmed() : QString());
                    }
                    if (!card.at(0).toString().isEmpty())
                        items.append(card);
                }
                return QJsonDocument(items).toJson(QJsonDocument::Compact);
            };
            auto save = [=] { db().setValue("localCards", data()); };
            auto add = [=](QJsonArray values) {
                QSignalBlocker block(table);
                int i = table->rowCount();
                table->insertRow(i);
                for (int j = 0; j < 3; ++j)
                    table->setItem(i, j, new QTableWidgetItem(values.at(j).toString()));
            };
            for (auto card : QJsonDocument::fromJson(db().value("localCards").toByteArray()).array())
                add(card.toArray());
            connect(table, &QTableWidget::cellChanged, this, save);
            connect(term, &QLineEdit::textChanged, this, [=](QString s) {
                for (int i = 0; i < table->rowCount(); i++) {
                    bool found = false;
                    for (int j = 0; j < 3; j++)
                        found |= table->item(i, j)->text().contains(s, Qt::CaseInsensitive);
                    table->setRowHidden(i, !found);
                }
            });
            action(bar, T("Add", "إضافة"), [=, this] {
                auto name = QInputDialog::getText(this, windowTitle(), T("Full name", "الاسم الكامل"))
                                .trimmed();
                if (name.isEmpty())
                    return;
                term->clear();
                add({name, "", ""});
                save();
                table->setCurrentCell(table->rowCount() - 1, 1);
                table->editItem(table->currentItem());
            });
            action(bar, T("Remove", "حذف"), [=, this] {
                if (table->currentRow() >= 0 &&
                    QMessageBox::question(this, windowTitle(),
                                          T("Delete contact?", "حذف جهة الاتصال؟")) ==
                        QMessageBox::Yes) {
                    table->removeRow(table->currentRow());
                    save();
                }
            });
            auto tools = row();
            action(tools, T("Import", "استيراد"), [=, this] {
                auto f = QFileDialog::getOpenFileName(this, {}, {}, "vCard (*.vcf)");
                if (!f.isEmpty())
                    task({"vcard", "import", f}, [=, this](QString text) {
                        auto existing = QJsonDocument::fromJson(data()).array();
                        int n = 0;
                        term->clear();
                        for (auto v : QJsonDocument::fromJson(text.toUtf8()).array())
                            if (!existing.contains(v)) {
                                add(v.toArray());
                                existing.append(v);
                                n++;
                            }
                        save();
                        showStatus(T("Imported ", "تم استيراد ") + QString::number(n));
                    });
            });
            action(tools, T("Export", "تصدير"), [=, this] {
                auto f = QFileDialog::getSaveFileName(this, {}, "contacts.vcf", "vCard (*.vcf)");
                if (!f.isEmpty())
                    task({"vcard", "export", f}, {}, data());
            });
            action(tools, T("Email", "مراسلة"), [=] {
                int i = table->currentRow();
                if (i < 0)
                    return;
                auto mail = table->item(i, 2)->text().trimmed();
                if (QRegularExpression("^[a-zA-Z0-9_.+-]+@[a-zA-Z0-9.-]+$").match(mail).hasMatch())
                    openPage("mailto:" + mail);
            });
            action(tools, T("Copy number", "نسخ الرقم"), [=] {
                if (table->currentRow() >= 0)
                    qApp->clipboard()->setText(table->item(table->currentRow(), 1)->text());
            });
            action(tools, T("Dial pad", "لوحة الاتصال"), [this] { start("kaller"); });
            action(tools, "MailCraft", [this] { start("mailcraft"); });
        }
        if (id == "board") {
            info->setText(T("Export drawings you want to keep, especially in the live session.",
                            "صدّر رسوماتك المهمة إلى ملف، خصوصًا في الجلسة التجريبية."));
            auto local = QString("/usr/share/danaos/board/");
            if (QFile::exists(local + "excalidraw.production.min.js"))
                action(area, T("Open offline board", "فتح السبورة دون إنترنت"), [=, this] {
                    start("brave-browser",
                          {"--app=file://" + local + "index.html#" + (rtl() ? "ar" : "en")});
                });
            web(T("Collaborate online", "المشاركة عبر الإنترنت"), "https://excalidraw.com/");
        }
        if (id == "stocks") {
            if (QFile::exists("/opt/TradingView/tradingview"))
                action(area, "TradingView Desktop",
                       [this] { start("/opt/TradingView/tradingview", {"--ozone-platform=x11"}); });
            web("TradingView Web", "https://www.tradingview.com/chart/");
        }
        if (id == "passwords") {
            info->setText(
                T("Open or create your vault in KeePassXC. Enable browser integration in its settings.",
                  "افتح أو أنشئ خزنتك في KeePassXC. فعّل التكامل مع المتصفح من إعداداته."));
            action(area, "KeePassXC", [this] { start("keepassxc"); });
            action(area, T("Open a password database", "فتح خزنة كلمات المرور"), [this] {
                auto f = QFileDialog::getOpenFileName(this, {}, {}, "KeePass (*.kdbx)");
                if (!f.isEmpty())
                    start("keepassxc", {QFileInfo(f).absoluteFilePath()});
            });
            action(area, T("Check Brave integration", "فحص الربط مع Brave"), [this] {
                auto path = Paths::writableLocation(Paths::GenericConfigLocation) +
                            "/BraveSoftware/Brave-Browser/NativeMessagingHosts/"
                            "org.keepassxc.keepassxc_browser.json";
                QFile f(path);
                if (f.open(QIODevice::ReadOnly) &&
                    QFileInfo(QJsonDocument::fromJson(f.readAll()).object()["path"].toString())
                        .isExecutable())
                    showStatus(T("Browser connector found. Confirm the pairing in KeePassXC.",
                                 "موصّل المتصفح موجود. أكّد الاقتران في KeePassXC."));
                else
                    showStatus(T("Enable Brave in KeePassXC browser settings",
                                 "فعّل Brave في إعدادات المتصفح داخل KeePassXC"));
            });
            web("KeePassXC-Browser · Brave", "https://keepassxc.org/download/#browser");
        }
        if (id == "find" || id == "sharing") {
            auto r = row();
            auto host =
                field(r, id == "find" ? T("Device name and last location", "اسم الجهاز وآخر موقع معروف")
                                      : T("Host name or IP", "اسم الجهاز أو عنوانه"));
            auto saved = list(records(id));
            connect(saved, &QListWidget::itemActivated, this,
                    [=](auto item) { host->setText(item->text()); });
            action(r, T("Remember", "حفظ"), [=, this] { history(saved, id, host->text()); });
            action(r, T("Remove", "إزالة"), [=, this] {
                if (!saved->currentItem())
                    return;
                auto v = records(id);
                v.removeAll(saved->currentItem()->text());
                db().setValue(id, v);
                saved->clear();
                saved->addItems(v);
            });
            if (id == "find") {
                info->setText(T("Local records only. Locations are not transmitted.",
                                "سجل محلي يدوي. لا تُرسل المواقع."));
                action(area, T("Add coordinates", "تسجيل الإحداثيات"), [=, this] {
                    bool ok = false;
                    double lat = QInputDialog::getDouble(this, windowTitle(), T("Latitude", "خط العرض"),
                                                         0, -90, 90, 6, &ok);
                    if (!ok)
                        return;
                    double lon = QInputDialog::getDouble(
                        this, windowTitle(), T("Longitude", "خط الطول"), 0, -180, 180, 6, &ok);
                    if (!ok)
                        return;
                    auto entry = host->text().section(" · ", 0, 0) + " · " +
                                 QDate::currentDate().toString(Qt::ISODate) + " · " +
                                 QString::number(lat, 'f', 6) + "," + QString::number(lon, 'f', 6);
                    host->setText(entry);
                    history(saved, id, entry);
                });
                action(area, T("Copy map link", "نسخ رابط الخريطة"), [=] {
                    auto s = host->text().section(" · ", -1);
                    if (QRegularExpression("^-?[0-9.]+,-?[0-9.]+$").match(s).hasMatch())
                        qApp->clipboard()->setText(
                            "https://www.openstreetmap.org/?mlat=" + s.section(',', 0, 0) +
                            "&mlon=" + s.section(',', 1, 1));
                });
                web("Apple Find My", "https://www.icloud.com/find");
                web("Google Find Hub", "https://android.com/find");
            } else {
                auto view = new QCheckBox(T("View only", "مشاهدة فقط"));
                view->setChecked(true);
                r->addWidget(view);
                auto full = new QCheckBox(T("Full screen", "ملء الشاشة"));
                r->addWidget(full);
                action(r, T("Connect", "اتصال"), [=, this] {
                    auto h = host->text().trimmed();
                    if (!QRegularExpression("^[a-zA-Z0-9][a-zA-Z0-9.:-]{0,245}$").match(h).hasMatch())
                        return;
                    start("xtigervncviewer",
                          {view->isChecked() ? "-ViewOnly=1" : "-ViewOnly=0",
                           full->isChecked() ? "-FullScreen=1" : "-FullScreen=0", "-Shared=1", h});
                });
            }
        }
        if (id == "bluetooth") {
            auto f = field(row(), T("File", "الملف"), fileArg);
            action(area, T("Choose file", "اختيار ملف"),
                   [=, this] { f->setText(QFileDialog::getOpenFileName(this)); });
            action(area, T("Send via Bluetooth", "إرسال بالبلوتوث"), [=, this] {
                if (QFileInfo(f->text()).isFile())
                    start("blueman-sendto", {QFileInfo(f->text()).absoluteFilePath()});
            });
            action(area, T("Receive settings", "إعدادات الاستقبال"),
                   [this] { start("blueman-services"); });
            action(area, T("Downloads", "التنزيلات"), [] {
                QDesktopServices::openUrl(
                    QUrl::fromLocalFile(Paths::writableLocation(Paths::DownloadLocation)));
            });
            action(area, T("Pair devices", "إقران الأجهزة"), [this] { start("blueman-manager"); });
        }
        if (id == "mirror") {
            info->setText(
                T("Use AirPlay on the same network or approve USB debugging on your own Android phone.",
                  "استخدم AirPlay على الشبكة نفسها أو وافق على تصحيح USB في هاتف أندرويد الخاص بك."));
            auto pr = new QProcess(this);
            auto go = [=, this](QString cmd, QStringList args) {
                if (pr->state() != QProcess::NotRunning)
                    return;
                pr->start(cmd, args);
                showStatus(T("Starting…", "جارٍ البدء…"));
            };
            connect(pr, &QProcess::readyReadStandardError, this, [=, this] {
                showStatus(QString::fromUtf8(pr->readAllStandardError()).right(180));
            });
            connect(pr, &QProcess::readyReadStandardOutput, this, [=, this] {
                showStatus(QString::fromUtf8(pr->readAllStandardOutput()).right(180));
            });
            connect(pr, &QProcess::finished, this, [=, this](int code) {
                if (!code)
                    showStatus(T("Stopped", "توقف"));
            });
            action(area, "iPhone · AirPlay", [=] { go("uxplay", {"-n", "Dana", "-pin"}); });
            auto android = row();
            auto serials = choice(android, {T("Automatic device", "اختيار تلقائي")});
            action(android, T("Find USB phones", "بحث عن الهواتف عبر USB"), [=, this] {
                run("/opt/scrcpy/adb", {"devices"}, [=, this](QString text) {
                    while (serials->count() > 1)
                        serials->removeItem(1);
                    for (auto line : text.split('\n'))
                        if (line.trimmed().endsWith("\tdevice"))
                            serials->addItem(line.section('\t', 0, 0));
                    if (serials->count() > 1)
                        serials->setCurrentIndex(1);
                    else
                        showStatus(T("No authorized devices", "لم يُعثر على هاتف مصرّح به"));
                });
            });
            auto readonly = new QCheckBox(T("View only", "عرض فقط"));
            readonly->setChecked(true);
            android->addWidget(readonly);
            action(area, "Android · scrcpy", [=] {
                QStringList a;
                if (serials->currentIndex() > 0)
                    a << "--serial" << serials->currentText();
                if (readonly->isChecked())
                    a << "--no-control";
                go("/opt/scrcpy/scrcpy", a);
            });
            action(area, T("Stop", "إيقاف"), [=] { pr->terminate(); });
        }
        area->addStretch();
        return true;
    }
    if (id == "player" || id == "dvd" || id == "memos" || id == "music" || id == "photos" ||
        id == "podcasts") {
        auto r = row();
        auto search = field(r, T("Search", "بحث"));
        bool photos = id == "photos", music = id == "music", voice = id == "memos",
             pod = id == "podcasts";
        auto folder = std::make_shared<QString>(Paths::writableLocation(photos ? Paths::PicturesLocation
                                                                        : music || voice || pod
                                                                            ? Paths::MusicLocation
                                                                            : Paths::MoviesLocation));
        if (voice)
            *folder += "/Dana/Memos";
        if (pod)
            *folder += "/Dana/Podcasts";
        auto files = list();
        Playback *video = nullptr;
        if (id == "player") {
            video = new Playback;
            files->setMaximumHeight(86);
            area->addWidget(video, 3);
            auto seek = new QSlider(Qt::Horizontal);
            seek->setRange(0, 1000);
            seek->setAccessibleName(T("Seek", "موضع التشغيل"));
            seek->setLayoutDirection(Qt::LeftToRight);
            area->addWidget(seek);
            connect(seek, &QSlider::sliderMoved, video, &Playback::jump);
            tick(33, [=] { video->advance(seek); });
            auto volume = new QSlider(Qt::Horizontal);
            volume->setRange(0, 100);
            volume->setValue(100);
            volume->setAccessibleName(T("Volume", "مستوى الصوت"));
            volume->setMaximumWidth(120);
            r->addWidget(volume);
            connect(volume, &QSlider::valueChanged, video, &Playback::volume);
            action(r, T("Full screen", "ملء الشاشة"), [this] {
                if (isFullScreen())
                    showNormal();
                else
                    showFullScreen();
            });
            connect(new QShortcut(Qt::Key_Escape, this), &QShortcut::activated, this, [this] {
                if (isFullScreen())
                    showNormal();
            });
        }
        auto pic = label("");
        pic->setAlignment(Qt::AlignCenter);
        pic->setMaximumHeight(205);
        area->addWidget(pic);
        pic->setVisible(photos || voice);
        auto path = [=] {
            return files->currentItem() ? files->currentItem()->data(Qt::UserRole).toString()
                                        : QString();
        };
        auto refresh = [=, this] {
            files->clear();
            QStringList dirs{*folder};
            if (photos)
                dirs << Paths::writableLocation(Paths::MoviesLocation) + "/Dana";
            auto stars = records("stars");
            for (auto dir : dirs) {
                QDirIterator it(dir, QDir::Files | QDir::Readable | QDir::NoSymLinks,
                                QDirIterator::Subdirectories);
                while (it.hasNext() && files->count() < 3000) {
                    auto file = it.next();
                    auto ext = QFileInfo(file).suffix().toLower();
                    if (!QStringList{"jpg", "jpeg", "webp", "png", "gif", "wav", "flac", "opus", "mp3",
                                     "m4a", "ogg", "avi", "mkv", "mp4", "webm", "mov", "aac"}
                             .contains(ext))
                        continue;
                    auto mime =
                        QMimeDatabase().mimeTypeForFile(file, QMimeDatabase::MatchExtension).name();
                    if ((voice || music || pod) && !mime.startsWith("audio/"))
                        continue;
                    if (photos && mime.startsWith("audio/"))
                        continue;
                    auto item = new QListWidgetItem(
                        (stars.contains(file) ? "★  " : "") +
                            QFileInfo(file).lastModified().date().toString(Qt::ISODate) + "    " +
                            QDir(dir).relativeFilePath(file),
                        files);
                    item->setData(Qt::UserRole, file);
                    item->setToolTip(file);
                }
            }
            files->sortItems(Qt::DescendingOrder);
            showStatus(QString::number(files->count()) + "   ·   " + *folder);
        };
        connect(files, &QListWidget::currentRowChanged, this, [=, this] {
            if (photos) {
                QImageReader reader(path());
                reader.setAutoTransform(true);
                if (reader.canRead()) {
                    reader.setScaledSize(reader.size().scaled(680, 205, Qt::KeepAspectRatio));
                    pic->setPixmap(QPixmap::fromImage(reader.read()));
                } else
                    pic->clear();
            }
            if (voice && !path().isEmpty()) {
                auto current = path();
                task({"wave", current}, [=](QString data) {
                    if (current == path())
                        pic->setPixmap(QPixmap::fromImage(
                            QImage::fromData(QByteArray::fromBase64(data.toLatin1()))));
                });
            }
        });
        connect(search, &QLineEdit::textChanged, this, [=](QString q) {
            for (int i = 0; i < files->count(); i++)
                files->item(i)->setHidden(!files->item(i)->text().contains(q, Qt::CaseInsensitive));
        });
        action(r, T("Folder", "مجلد"), [=, this] {
            auto f = QFileDialog::getExistingDirectory(this, {}, *folder);
            if (!f.isEmpty()) {
                *folder = f;
                refresh();
            }
        });
        action(r, T("Refresh", "تحديث"), refresh);
        auto play = [=, this](QString f) {
            if (f.isEmpty())
                return;
            if (QMimeDatabase().mimeTypeForFile(f).name().startsWith("image/"))
                start("dana-preview", {f});
            else if (video) {
                if (!video->play(f))
                    showStatus(T("Cannot play this file", "تعذّر تشغيل الملف"));
            } else
                start("vlc", {"--one-instance", "--", f});
        };
        connect(files, &QListWidget::itemActivated, this, [=] { play(path()); });
        auto bottom = row();
        action(bottom, T("Open", "فتح"),
               [=, this] { play(path().isEmpty() ? QFileDialog::getOpenFileName(this) : path()); });
        if (photos || music)
            action(r, "★", [=] {
                auto file = path();
                if (file.isEmpty())
                    return;
                auto saved = records("stars");
                if (saved.contains(file))
                    saved.removeAll(file);
                else
                    saved.append(file);
                db().setValue("stars", saved);
                refresh();
            });
        if (photos || music) {
            auto albums = row();
            auto key = id + "Albums";
            auto group = choice(albums, {T("All", "الكل")});
            group->addItems(records(key));
            action(albums, T("New collection", "مجموعة جديدة"), [=, this] {
                auto s = QInputDialog::getText(this, windowTitle(), T("Name", "الاسم")).trimmed();
                if (s.isEmpty() || s.contains('/') || s.contains('\\') || group->findText(s) >= 0)
                    return;
                remember(key, s);
                group->addItem(s);
            });
            auto apply = [=] {
                auto entries = records(key + "/" + group->currentText());
                for (int i = 0; i < files->count(); i++) {
                    auto item = files->item(i);
                    item->setHidden(!item->text().contains(search->text(), Qt::CaseInsensitive) ||
                                    (group->currentIndex() > 0 &&
                                     !entries.contains(item->data(Qt::UserRole).toString())));
                }
            };
            connect(group, &QComboBox::currentIndexChanged, this, apply);
            connect(search, &QLineEdit::textChanged, this, apply);
            connect(files->model(), &QAbstractItemModel::modelReset, this,
                    [=, this] { QTimer::singleShot(0, this, apply); });
            action(albums, T("Add to…", "إضافة إلى…"), [=, this] {
                auto s = QInputDialog::getItem(this, windowTitle(), T("Collection", "المجموعة"),
                                               records(key), 0, false);
                if (!s.isEmpty() && !path().isEmpty())
                    remember(key + "/" + s, path());
                apply();
            });
            action(albums, T("Remove from collection", "إزالة من المجموعة"), [=] {
                if (group->currentIndex() == 0)
                    return;
                auto k = key + "/" + group->currentText();
                auto paths = records(k);
                paths.removeAll(path());
                db().setValue(k, paths);
                apply();
            });
            if (music)
                action(albums, T("Artist / Album", "الفنان والألبوم"), [=, this] {
                    QJsonArray input;
                    for (int i = 0; i < qMin(500, files->count()); i++)
                        input.append(files->item(i)->data(Qt::UserRole).toString());
                    task(
                        {"metadata"},
                        [=](QString text) {
                            auto tags = QJsonDocument::fromJson(text.toUtf8()).object();
                            for (int i = 0; i < files->count(); i++) {
                                auto item = files->item(i);
                                auto f = item->data(Qt::UserRole).toString();
                                auto t = tags.value(f).toObject();
                                if (!t.isEmpty())
                                    item->setText(t["artist"].toString() + " · " +
                                                  t["album"].toString() + " · " +
                                                  t["title"].toString(QFileInfo(f).fileName()));
                            }
                            files->sortItems();
                            apply();
                        },
                        QJsonDocument(input).toJson(), 180000);
                });
        }
        if (photos) {
            action(bottom, T("Edit", "تحرير"), [=, this] {
                if (!path().isEmpty())
                    launch("annotate", path());
            });
            action(bottom, T("Camera", "الكاميرا"), [this] { start("dana-camera"); });
            action(bottom, T("Import", "استيراد"), [this] { launch("import"); });
        }
        if (music) {
            action(bottom, "Apple Music", [] { openPage("https://music.apple.com/"); });
            action(bottom, T("Queue", "إضافة للطابور"), [=, this] {
                if (!path().isEmpty())
                    start("vlc", {"--one-instance", "--playlist-enqueue", "--", path()});
            });
        }
        if (video) {
            action(bottom, T("Play / Pause", "تشغيل أو إيقاف"), [=] {
                if (video->current.isEmpty())
                    play(path());
                else
                    video->toggle();
            });
        } else if (!photos && !voice) {
            action(bottom, T("Play / Pause", "تشغيل أو إيقاف"),
                   [this] { run("playerctl", {"-p", "vlc", "play-pause"}); });
            action(bottom, T("Next", "التالي"), [this] { run("playerctl", {"-p", "vlc", "next"}); });
        }
        if (id == "player" || id == "dvd") {
            action(r, "DVD", [this] {
                auto drives = QDir("/dev").entryList({"sr[0-9]*"}, QDir::System);
                QStringList sources;
                for (auto d : drives)
                    sources << "/dev/" + d;
                sources << "ISO" << "VIDEO_TS";
                auto s = QInputDialog::getItem(this, "DVD", T("Disc or image", "القرص أو الصورة"),
                                               sources, 0, false);
                if (s == "ISO")
                    s = QFileDialog::getOpenFileName(this, {}, {}, "DVD (*.iso *.ISO)");
                else if (s == "VIDEO_TS")
                    s = QFileDialog::getExistingDirectory(this);
                if (!s.isEmpty()) {
                    auto url = QUrl::fromLocalFile(s);
                    url.setScheme("dvd");
                    start("vlc", {"--", url.toString(QUrl::FullyEncoded)});
                }
            });
            action(bottom, T("Screen", "الشاشة"), [this] { start("dana-capture"); });
            action(bottom, T("Camera", "الكاميرا"), [this] { start("dana-camera"); });
            action(bottom, T("Audio", "الصوت"), [this] { launch("memos"); });
        }
        if (voice) {
            auto mic = new QProcess(this);
            action(r, T("Transcribe excerpt", "تفريغ أول ١٢ ثانية"), [=, this] {
                if (!path().isEmpty())
                    task(
                        {"dictate", rtl() ? "ar" : "en", path()},
                        [=, this](QString text) {
                            if (!text.isEmpty())
                                QInputDialog::getMultiLineText(
                                    this, windowTitle(), T("Local transcript", "التفريغ المحلي"), text);
                        },
                        {}, 90000);
            });
            action(r, T("Share", "مشاركة"), [=, this] {
                if (!path().isEmpty())
                    launch("bluetooth", path());
            });
            auto pause = new QCheckBox(T("Pause", "إيقاف مؤقت"));
            bottom->addWidget(pause);
            action(bottom, T("Record", "تسجيل"), [=, this] {
                if (mic->state() != QProcess::NotRunning || !QDir().mkpath(*folder))
                    return;
                mic->start("arecord", {"-q", "-f", "S16_LE", "-r", "44100", "-c", "1",
                                       *folder + "/" + timeStamp() + ".wav"});
                showStatus(T("Recording…", "جارٍ التسجيل…"));
            });
            connect(pause, &QCheckBox::toggled, this, [=](bool p) {
                if (mic->processId() > 1)
                    ::kill(mic->processId(), p ? SIGSTOP : SIGCONT);
            });
            action(bottom, T("Stop", "إنهاء"), [=] {
                pause->setChecked(false);
                if (mic->processId() > 1)
                    ::kill(mic->processId(), SIGINT);
            });
            connect(mic, &QProcess::finished, this, [=, this](int code) {
                refresh();
                if (code)
                    showStatus(QString::fromUtf8(mic->readAllStandardError()));
            });
        }
        if (voice || id == "player") {
            action(bottom, T("Trim copy", "قصّ نسخة"), [=, this] {
                auto f = video && !video->current.isEmpty() ? video->current : path();
                if (f.isEmpty())
                    return;
                bool ok;
                double from = QInputDialog::getDouble(
                    this, windowTitle(), T("Start (s)", "البداية بالثواني"), 0, 0, 100000, 1, &ok);
                if (!ok)
                    return;
                double duration = QInputDialog::getDouble(
                    this, windowTitle(), T("Length (s)", "المدة بالثواني"), 10, 0.1, 100000, 1, &ok);
                if (!ok)
                    return;
                auto dest = *folder + "/" + timeStamp() + "." + QFileInfo(f).suffix();
                run("ffmpeg",
                    {"-nostdin", "-n", "-ss", QString::number(from), "-i", f, "-t",
                     QString::number(duration), "-c", "copy", dest},
                    [=](QString) { refresh(); });
            });
        }
        if (pod) {
            auto feed = new QComboBox;
            feed->setEditable(true);
            feed->addItems(records("feeds"));
            feed->setMinimumContentsLength(18);
            feed->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            r->addWidget(feed);
            action(r, T("Subscribe", "اشتراك"), [=, this] {
                auto url = feed->currentText();
                task({"podcast", url}, [=, this](QString text) {
                    remember("feeds", url);
                    files->clear();
                    for (auto item : QJsonDocument::fromJson(text.toUtf8()).array()) {
                        auto pair = item.toArray();
                        auto l = new QListWidgetItem(pair.at(0).toString(), files);
                        l->setData(Qt::UserRole, pair.at(1).toString());
                    }
                });
            });
            auto controls = row();
            action(controls, T("Save position", "حفظ الموضع"), [=, this] {
                run("playerctl", {"-p", "vlc", "metadata", "xesam:url"}, [=, this](QString url) {
                    auto u = QUrl(url);
                    auto src = u.isLocalFile() ? u.toLocalFile() : url;
                    if (src.isEmpty() || src != path()) {
                        showStatus(T("Select the playing episode", "حدّد الحلقة قيد التشغيل"));
                        return;
                    }
                    run("playerctl", {"-p", "vlc", "position"}, [=](QString pos) {
                        db().setValue("position/" + urlPart(src), qMax(0, int(pos.toDouble())));
                    });
                });
            });
            action(controls, T("Resume", "استئناف"), [=, this] {
                if (!path().isEmpty())
                    start("vlc",
                          {"--no-one-instance",
                           "--start-time=" +
                               QString::number(db().value("position/" + urlPart(path())).toInt()),
                           "--", path()});
            });
            action(controls, T("Unsubscribe", "إلغاء الاشتراك"), [=] {
                auto v = records("feeds");
                v.removeAll(feed->currentText());
                db().setValue("feeds", v);
                feed->clear();
                feed->addItems(v);
            });
            action(bottom, T("Download", "تنزيل"), [=, this] {
                if (path().startsWith("https://"))
                    task({"download", path(), *folder}, [=](QString) { refresh(); }, {}, 300000);
            });
        }
        refresh();
        if (!fileArg.isEmpty())
            play(fileArg);
        return true;
    }
    return false;
}
} // namespace Suite
