#include "suite.hpp"
namespace Suite {
class Pad : public QLabel {
  public:
    QImage im, original;
    QPoint last;
    bool select = false;
    QRect crop;
    QColor ink = "#127fe9";
    Pad() {
        setMinimumSize(360, 220);
        setAlignment(Qt::AlignCenter);
    }
    QRect bounds() const {
        QRect r(QPoint(), im.size().scaled(size(), Qt::KeepAspectRatio));
        r.moveCenter(rect().center());
        return r;
    }
    QPoint at(QMouseEvent *e) {
        auto b = bounds();
        return ((e->position() - b.topLeft()) * im.width() / qMax(1, b.width())).toPoint();
    }
    void mousePressEvent(QMouseEvent *e) override {
        last = at(e);
        crop = {};
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (im.isNull() || !(e->buttons() & Qt::LeftButton))
            return;
        auto now = at(e);
        if (select)
            crop = QRect(last, now).normalized().intersected(im.rect());
        else {
            QPainter p(&im);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(ink, qMax(2, im.width() / 380), Qt::SolidLine, Qt::RoundCap));
            p.drawLine(last, now);
            last = now;
        }
        update();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(bounds(), im);
        if (!crop.isEmpty()) {
            p.setPen(QPen(Qt::red, 2, Qt::DashLine));
            p.translate(bounds().topLeft());
            p.scale(double(bounds().width()) / im.width(), double(bounds().height()) / im.height());
            p.drawRect(crop);
        }
    }
};
class Highlight : public QSyntaxHighlighter {
  public:
    Highlight(QTextDocument *d) : QSyntaxHighlighter(d) {}
    void highlightBlock(const QString &text) override {
        static const QRegularExpression pattern(
            R"(\b(def|for|in|class|from|import|if|else|while|return|try|except|async|await|const|let|var|function|echo|then|fi|done|do|export)\b|('[^']*'|"[^"]*")|(#.*|//.*))");
        auto it = pattern.globalMatch(text);
        while (it.hasNext()) {
            auto m = it.next();
            setFormat(m.capturedStart(), m.capturedLength(),
                      QColor(m.hasCaptured(1)   ? "#2980dc"
                             : m.hasCaptured(2) ? "#1d9b7e"
                                                : "#9097a5"));
        }
    }
};
bool Window::documents() {
    if (id == "annotate") {
        auto top = row();
        auto pad = new Pad;
        area->addWidget(pad, 1);
        auto f = std::make_shared<QString>(fileArg);
        auto nav = row();
        auto page = new QSpinBox;
        page->setRange(1, 1);
        page->setPrefix(T("Page ", "الصفحة "));
        nav->addWidget(page);
        auto rendered = std::make_shared<int>(1);
        auto request = std::make_shared<int>(0);
        auto load = [=, this](QString path, int number) {
            if (path.isEmpty())
                return;
            auto generation = ++*request;
            *f = QFileInfo(path).absoluteFilePath();
            pad->crop = {};
            pad->original = {};
            pad->im = {};
            pad->update();
            bool pdf = f->endsWith(".pdf", Qt::CaseInsensitive);
            page->setVisible(pdf);
            if (pdf) {
                task({"pdfpage", *f, QString::number(number)}, [=, this](QString data) {
                    if (generation != *request)
                        return;
                    int cut = data.indexOf(' ');
                    if (cut <= 0)
                        return;
                    page->setMaximum(data.left(cut).toInt());
                    page->setValue(number);
                    page->setSuffix(" / " + QString::number(page->maximum()));
                    *rendered = number;
                    pad->im = QImage::fromData(QByteArray::fromBase64(data.mid(cut + 1).toLatin1()))
                                  .convertToFormat(QImage::Format_ARGB32);
                    pad->original = pad->im;
                    pad->update();
                    showStatus(T(
                        "Annotations preserve searchable text. Cropping or resizing flattens the page.",
                        "تبقى النصوص قابلة للبحث مع التعليقات. القص وتغيير الحجم يحوّلان الصفحة إلى "
                        "صورة."));
                });
            } else {
                pad->im = QImage(*f).convertToFormat(QImage::Format_ARGB32);
                pad->update();
            }
        };
        auto change = action(nav, T("Load page", "عرض الصفحة"), [=, this] {
            if (page->value() == *rendered)
                return;
            if (QMessageBox::question(this, windowTitle(),
                                      T("Discard unsaved edits on the current page?",
                                        "تجاهل التعديلات غير المحفوظة على الصفحة الحالية؟"),
                                      QMessageBox::Yes | QMessageBox::No,
                                      QMessageBox::No) == QMessageBox::Yes)
                load(*f, page->value());
        });
        change->setVisible(f->endsWith(".pdf", Qt::CaseInsensitive));
        page->setVisible(!change->isHidden());
        nav->addStretch();
        action(top, T("Open", "فتح"), [=, this] {
            auto name = QFileDialog::getOpenFileName(this);
            if (!name.isEmpty()) {
                change->setVisible(name.endsWith(".pdf", Qt::CaseInsensitive));
                load(name, 1);
            }
        });
        load(*f, 1);
        action(nav, T("New drawing", "رسم جديد"), [=, this] {
            if (!pad->im.isNull() &&
                QMessageBox::question(this, windowTitle(),
                                      T("Discard this image?", "تجاهل الصورة الحالية؟")) !=
                    QMessageBox::Yes)
                return;
            ++*request;
            f->clear();
            page->hide();
            change->hide();
            pad->crop = {};
            pad->im = QImage(1200, 800, QImage::Format_ARGB32);
            pad->im.fill(Qt::white);
            pad->update();
        });
        action(top, T("Ink", "قلم"), [=, this] {
            auto color = QColorDialog::getColor(pad->ink, this);
            if (color.isValid())
                pad->ink = color;
            pad->select = false;
        });
        action(top, T("Select", "تحديد"), [=] { pad->select = true; });
        action(top, T("Crop", "قص"), [=] {
            if (!pad->crop.isEmpty()) {
                pad->im = pad->im.copy(pad->crop);
                pad->crop = {};
                pad->select = false;
                pad->update();
            }
        });
        action(top, T("Width", "العرض"), [=, this] {
            if (pad->im.isNull())
                return;
            bool ok;
            int width = QInputDialog::getInt(this, T("Resize", "التحجيم"), "px", pad->im.width(), 16,
                                             6000, 1, &ok);
            if (ok && qint64(width) * width * pad->im.height() / pad->im.width() < 40000000) {
                pad->im = pad->im.scaledToWidth(width, Qt::SmoothTransformation);
                pad->update();
            }
        });
        action(top, T("Text", "كتابة"), [=, this] {
            auto s = QInputDialog::getText(this, T("Text", "كتابة"), T("Caption", "النص"));
            if (s.isEmpty())
                return;
            QPainter p(&pad->im);
            p.setPen(pad->ink);
            p.setFont(QFont("Sans", 22));
            p.drawText(pad->last.isNull() ? QPoint(50, 60) : pad->last, s);
            pad->update();
        });
        action(top, T("Restore", "استعادة"), [=] { load(*f, *rendered); });
        action(top, T("Save copy", "حفظ نسخة"), [=, this] {
            auto dest = QFileDialog::getSaveFileName(this, {}, {}, "PNG (*.png);;PDF (*.pdf)");
            if (dest.isEmpty() || pad->im.isNull() || QFileInfo(dest) == QFileInfo(*f))
                return;
            if (dest.endsWith(".pdf", Qt::CaseInsensitive)) {
                if (f->endsWith(".pdf", Qt::CaseInsensitive)) {
                    if (!pad->original.isNull() && pad->original.size() == pad->im.size()) {
                        QImage overlay = pad->im.convertToFormat(QImage::Format_ARGB32);
                        for (int y = 0; y < overlay.height(); ++y) {
                            auto dst = reinterpret_cast<QRgb *>(overlay.scanLine(y));
                            auto src = reinterpret_cast<const QRgb *>(pad->original.constScanLine(y));
                            for (int x = 0; x < overlay.width(); ++x)
                                if (src[x] == dst[x])
                                    dst[x] = 0;
                        }
                        QByteArray bytes;
                        QBuffer buffer(&bytes);
                        if (!buffer.open(QIODevice::WriteOnly))
                            return;
                        {
                            QPdfWriter stamp(&buffer);
                            stamp.setResolution(72);
                            stamp.setPageSize(QPageSize(overlay.size()));
                            stamp.setPageMargins(QMarginsF());
                            QPainter painter(&stamp);
                            painter.drawImage(QRect(0, 0, stamp.width(), stamp.height()), overlay);
                        }
                        task({"pdfoverlay", *f, QString::number(*rendered), dest}, {}, bytes);
                        return;
                    }
                    QByteArray png;
                    QBuffer buffer(&png);
                    if (buffer.open(QIODevice::WriteOnly) && pad->im.save(&buffer, "PNG"))
                        task({"pdfcopy", *f, QString::number(*rendered), dest}, {}, png);
                    return;
                }
                QPdfWriter pdf(dest);
                QPainter p(&pdf);
                if (p.isActive())
                    p.drawImage(QRect(QPoint(), pad->im.size().scaled(pdf.width(), pdf.height(),
                                                                      Qt::KeepAspectRatio)),
                                pad->im);
            } else if (!pad->im.save(dest, "PNG"))
                showStatus(T("Save failed", "تعذّر الحفظ"));
        });
        showStatus(T("Drag to draw or sign, then save a new copy.",
                     "اسحب للرسم والتوقيع ثم احفظ نسخة باسم جديد."));
        return true;
    }
    if (id == "sticky") {
        resize(410, 344);
        auto key =
            fileArg.isEmpty()
                ? QString("main")
                : QString::fromLatin1(
                      QCryptographicHash::hash(fileArg.toUtf8(), QCryptographicHash::Sha256).toHex());
        auto path = storage() + "/sticky-" + key;
        auto linked = std::make_shared<QString>(readFile(fileArg));
        auto text = new QPlainTextEdit;
        area->addWidget(text, 1);
        text->setPlainText(QFile::exists(path) ? readFile(path) : readFile(fileArg));
        if (!fileArg.isEmpty() && QFileInfo(fileArg).isFile()) {
            auto sync = row();
            action(sync, T("Reload note", "قراءة الأصل"), [=, this] {
                if (QMessageBox::question(this, windowTitle(),
                                          T("Replace the sticky with the saved note?",
                                            "استبدال الملصق بالملاحظة المحفوظة؟")) ==
                    QMessageBox::Yes) {
                    *linked = readFile(fileArg);
                    text->setPlainText(*linked);
                }
            });
            action(sync, T("Update note", "تحديث الأصل"), [=, this] {
                if (!QFileInfo(fileArg).isFile() || QFileInfo(fileArg).size() > 4194304 ||
                    QFileInfo(fileArg).isSymLink() || readFile(fileArg) != *linked) {
                    showStatus(
                        T("The source changed. Reload it first.", "تغيّر الأصل. أعد قراءته أولًا."));
                    return;
                }
                if (QMessageBox::question(this, windowTitle(),
                                          T("Replace the saved note with this text?",
                                            "استبدال الملاحظة المحفوظة بهذا النص؟"),
                                          QMessageBox::Yes | QMessageBox::No,
                                          QMessageBox::No) != QMessageBox::Yes)
                    return;
                if (writeData(fileArg, text->toPlainText().toUtf8())) {
                    *linked = text->toPlainText();
                    showStatus(T("Saved", "حُفظت"));
                }
            });
        }
        auto color = choice(
            row(), {T("Yellow", "أصفر"), T("Mint", "نعناعي"), T("Blue", "أزرق"), T("Rose", "وردي")});
        auto style = [=](int i) {
            text->setStyleSheet(
                "background:" + QStringList{"#fff2ac", "#bdecd4", "#c3e3ff", "#ffd1e1"}[i] +
                ";color:#172733;font-size:18px;");
            db().setValue("color/" + key, i);
        };
        color->setCurrentIndex(db().value("color/" + key, 0).toInt());
        style(color->currentIndex());
        connect(color, &QComboBox::currentIndexChanged, this, style);
        connect(text, &QPlainTextEdit::textChanged, this, [=, this] {
            if (!writeData(path, text->toPlainText().toUtf8()))
                showStatus(T("Could not save", "تعذّر الحفظ"));
        });
        restoreGeometry(db().value("geometry/" + key).toByteArray());
        setWindowFlag(Qt::WindowStaysOnTopHint);
        guard = [=, this] {
            db().setValue("geometry/" + key, saveGeometry());
            return true;
        };
        return true;
    }
    if (id == "editor" || id == "script" || id == "journal") {
        bool script = id == "script", journal = id == "journal";
        auto bar = row();
        auto editor = new QTextEdit;
        area->addWidget(editor, 1);
        editor->setAcceptRichText(!script);
        auto bottom = row();
        auto find = field(bottom, T("Find", "بحث"));
        auto replacement = field(bottom, T("Replace with", "استبدال بـ"));
        action(bottom, T("Next", "التالي"), [=] {
            if (!editor->find(find->text())) {
                editor->moveCursor(QTextCursor::Start);
                editor->find(find->text());
            }
        });
        action(bottom, T("Replace", "استبدال"), [=] {
            if (editor->textCursor().hasSelection())
                editor->insertPlainText(replacement->text());
        });
        auto path = std::make_shared<QString>(journal ? "" : fileArg);
        auto load = [=, this](QString p) {
            if (p.isEmpty())
                return;
            if (editor->document()->isModified() &&
                QMessageBox::question(this, windowTitle(),
                                      T("Discard unsaved edits?", "تجاهل التعديلات غير المحفوظة؟")) !=
                    QMessageBox::Yes)
                return;
            QFile in(p);
            if (!in.open(QIODevice::ReadOnly) || in.size() > 16777216) {
                showStatus(T("Cannot open file", "تعذّر فتح الملف"));
                return;
            }
            *path = p;
            auto content = QString::fromUtf8(in.readAll());
            if (!script && p.endsWith(".html", Qt::CaseInsensitive))
                editor->setHtml(content);
            else
                editor->setPlainText(content);
            editor->document()->setModified(false);
            showStatus(p);
        };
        auto save = [=, this](bool ask) {
            auto dest = *path;
            if (dest.isEmpty() || ask)
                dest = QFileDialog::getSaveFileName(this, T("Save", "حفظ"), dest,
                                                    script ? "Scripts (*)"
                                                           : "HTML (*.html);;Text (*.txt)");
            if (dest.isEmpty())
                return false;
            if (!script && !journal && !dest.endsWith(".html", Qt::CaseInsensitive) &&
                editor->document()->isModified() && editor->toHtml().contains("<img")) {
                if (QMessageBox::question(this, windowTitle(),
                                          T("Saving as plain text discards images. Save text only?",
                                            "الحفظ كنص يحذف الصور. هل تريد النص فقط؟"),
                                          QMessageBox::Yes | QMessageBox::No,
                                          QMessageBox::No) != QMessageBox::Yes)
                    return false;
            }
            auto rich = !script && dest.endsWith(".html", Qt::CaseInsensitive);
            if (!writeData(dest, (rich ? editor->toHtml() : editor->toPlainText()).toUtf8())) {
                showStatus(T("Save failed", "تعذّر الحفظ"));
                return false;
            }
            *path = dest;
            editor->document()->setModified(false);
            showStatus(dest);
            return true;
        };
        if (journal) {
            auto day = new QDateEdit(QDate::fromString(fileArg, Qt::ISODate).isValid()
                                         ? QDate::fromString(fileArg, Qt::ISODate)
                                         : QDate::currentDate());
            day->setCalendarPopup(true);
            bar->addWidget(day);
            auto mood = choice(bar, {T("Mood", "المزاج"), T("Happy", "سعيد"), T("Calm", "هادئ"),
                                     T("Sad", "حزين"), T("Tired", "متعب")});
            auto journalPath = [=] {
                return storage() + "/" + day->date().toString(Qt::ISODate) + ".html";
            };
            auto readDay = [=, this] {
                *path = journalPath();
                editor->setHtml(readFile(*path, 16777216));
                editor->document()->setModified(false);
                mood->setCurrentIndex(db().value("mood/" + day->date().toString(Qt::ISODate)).toInt());
                showStatus(RegionFormats().shortDate(day->date()));
            };
            connect(day, &QDateEdit::dateChanged, this, [=](QDate) {
                if (editor->document()->isModified() && !save(false)) {
                    QSignalBlocker block(day);
                    day->setDate(QDate::fromString(QFileInfo(*path).baseName(), Qt::ISODate));
                    return;
                }
                readDay();
            });
            readDay();
            connect(mood, &QComboBox::currentIndexChanged, this, [=](int mood) {
                db().setValue("mood/" + day->date().toString(Qt::ISODate), mood);
            });
            action(bar, T("Private entry", "يومية خاصة"), [=, this] {
                auto date = day->date().toString(Qt::ISODate);
                bool exists = QFileInfo::exists(storage() + "/private/" + date + ".dnj");
                QDialog dlg(this);
                dlg.setWindowTitle(T("Encrypted journal", "يوميات مشفّرة") + " · " + date);
                dlg.resize(670, 490);
                QVBoxLayout layout(&dlg);
                auto status = label(T("Separate encrypted entry. Public notes remain unchanged. Lost "
                                      "passwords cannot be recovered.",
                                      "مدخل مشفّر منفصل. تبقى اليوميات العادية كما هي. لا يمكن استرجاع "
                                      "كلمة المرور المنسية."));
                layout.addWidget(status);
                auto key = new QLineEdit;
                key->setEchoMode(QLineEdit::Password);
                key->setPlaceholderText(T("Password", "كلمة المرور"));
                layout.addWidget(key);
                auto check = new QLineEdit;
                check->setPlaceholderText(T("Confirm password", "تأكيد كلمة المرور"));
                check->setEchoMode(QLineEdit::Password);
                check->setVisible(!exists);
                layout.addWidget(check);
                auto moodBox = new QComboBox;
                for (int i = 0; i < mood->count(); i++)
                    moodBox->addItem(mood->itemText(i));
                layout.addWidget(moodBox);
                auto body = new QTextEdit;
                body->setReadOnly(exists);
                layout.addWidget(body);
                QString revision;
                auto request = [&](QString operation) {
                    QJsonObject data{{"date", date},
                                     {"password", key->text()},
                                     {"html", body->toHtml()},
                                     {"mood", moodBox->currentIndex()},
                                     {"revision", revision}};
                    QProcess worker;
                    worker.start(helper(), {operation});
                    worker.write(QJsonDocument(data).toJson(QJsonDocument::Compact));
                    worker.closeWriteChannel();
                    if (!worker.waitForFinished(15000) || worker.exitStatus() != QProcess::NormalExit ||
                        worker.exitCode() != 0) {
                        status->setText(
                            T("Wrong password, damaged entry or conflicting edit.",
                              "تحقّق من كلمة المرور وسلامة الملف وعدم تعديله في نافذة أخرى."));
                        return false;
                    }
                    auto output = QJsonDocument::fromJson(worker.readAllStandardOutput()).object();
                    revision = output["revision"].toString();
                    if (revision.isEmpty())
                        return false;
                    if (operation == "unlock") {
                        body->setHtml(output["html"].toString());
                        body->setReadOnly(false);
                        key->setEnabled(false);
                        moodBox->setCurrentIndex(output["mood"].toInt());
                    }
                    return true;
                };
                if (exists) {
                    auto unlock = push(&layout, T("Unlock", "فتح القفل"), [&] {
                        if (body->isReadOnly() && request("unlock"))
                            status->setText(T("Unlocked", "مفتوحة"));
                    });
                    connect(key, &QLineEdit::returnPressed, unlock, &QPushButton::click);
                }
                push(&layout, T("Save and lock", "حفظ وقفل"), [&] {
                    if (body->isReadOnly())
                        return;
                    if (!exists && (key->text().size() < 10 || key->text() != check->text())) {
                        status->setText(T("Use at least 10 matching characters.",
                                          "أدخل ١٠ محارف متطابقة على الأقل."));
                        return;
                    }
                    if (request("seal"))
                        dlg.accept();
                });
                dlg.exec();
            });
            action(bar, T("Lock session", "قفل الجلسة"), [=, this] {
                if (save(false))
                    start("dana-lock");
            });
        } else {
            action(bar, T("Open", "فتح"), [=, this] { load(QFileDialog::getOpenFileName(this)); });
            load(*path);
            if (!script)
                action(bar, T("PDF", "تصدير PDF"), [=, this] {
                    auto out = QFileDialog::getSaveFileName(this, {}, {}, "PDF (*.pdf)");
                    if (out.isEmpty() || QFileInfo(out) == QFileInfo(*path))
                        return;
                    QSaveFile target(out);
                    if (!target.open(QIODevice::WriteOnly))
                        return;
                    {
                        QPdfWriter writer(&target);
                        editor->document()->print(&writer);
                    }
                    if (!target.commit())
                        showStatus(T("Export failed", "فشل التصدير"));
                });
            if (script)
                action(bar, T("Shortcut", "اختصار"), [=, this] {
                    if (!save(false))
                        return;
                    auto name = T("Script", "سكربت") + " · " + QFileInfo(*path).fileName();
                    db().setValue("flow/" + name, QStringList{"script"});
                    db().setValue("scriptFile/" + name, *path);
                    remember("workflows", name);
                    launch("shortcuts", name);
                });
            action(bar, T("Save as", "حفظ باسم"), [=] { save(true); });
        }
        action(bar, T("Save", "حفظ"), [=] { save(false); });
        guard = [=, this] {
            if (!editor->document()->isModified())
                return true;
            auto pick =
                QMessageBox::question(this, windowTitle(), T("Save your changes?", "حفظ التغييرات؟"),
                                      QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
            return pick == QMessageBox::Discard || (pick == QMessageBox::Save && save(false));
        };
        if (script) {
            editor->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
            editor->setLayoutDirection(Qt::LeftToRight);
            new Highlight(editor->document());
            auto language = choice(bar, {"Python", "Bash", "JavaScript"});
            auto result = output();
            result->setLayoutDirection(Qt::LeftToRight);
            result->setMaximumHeight(175);
            auto pr = new QProcess(this);
            pr->setWorkingDirectory(QDir::homePath());
            pr->setProcessChannelMode(QProcess::MergedChannels);
            connect(pr, &QProcess::readyRead, this, [=] {
                auto data = pr->readAll();
                if (result->document()->characterCount() > 1000000)
                    pr->kill();
                else
                    result->appendPlainText(QString::fromUtf8(data));
            });
            connect(pr, &QProcess::finished, this, [=, this](int code) {
                showStatus(T("Exit code ", "رمز الخروج ") + QString::number(code));
            });
            action(bar, T("Run", "تشغيل"), [=, this] {
                if (pr->state() != QProcess::NotRunning ||
                    QMessageBox::question(this, windowTitle(),
                                          T("Run this code with your account permissions?",
                                            "تشغيل هذا النص البرمجي بصلاحيات حسابك؟"),
                                          QMessageBox::Yes | QMessageBox::No,
                                          QMessageBox::No) != QMessageBox::Yes)
                    return;
                result->clear();
                pr->start(QStringList{"python3", "bash", "node"}[language->currentIndex()],
                          QStringList{"-"});
                pr->write(editor->toPlainText().toUtf8());
                pr->closeWriteChannel();
            });
            action(bar, T("Stop", "إيقاف"), [=] { pr->kill(); });
        } else {
            action(bar, "B", [=] {
                editor->setFontWeight(editor->fontWeight() == QFont::Bold ? QFont::Normal
                                                                          : QFont::Bold);
            });
            action(bar, "I", [=] { editor->setFontItalic(!editor->fontItalic()); });
            action(bar, T("Color", "اللون"), [=, this] {
                auto c = QColorDialog::getColor(editor->textColor(), this);
                if (c.isValid())
                    editor->setTextColor(c);
            });
            action(bar, T("Image", "صورة"), [=, this] {
                QImage img(QFileDialog::getOpenFileName(this));
                if (img.isNull())
                    return;
                QBuffer b;
                b.open(QIODevice::WriteOnly);
                img.scaled(750, 520, Qt::KeepAspectRatio).save(&b, "PNG");
                editor->insertHtml("<img src=\"data:image/png;base64," +
                                   QString::fromLatin1(b.data().toBase64()) + "\">");
            });
            action(bar, T("Draw", "رسم"), [this] { launch("annotate"); });
            action(bar, T("Meaning", "المعنى"),
                   [=, this] { launch("dictionary", editor->textCursor().selectedText()); });
        }
        return true;
    }
    return false;
}
} // namespace Suite
