#include "texttools.hpp"
#include "settingsrows.hpp"

namespace DK {
namespace {
const QString translator = "/usr/libexec/danaos/dana-translate";
bool installed() {
    QDir root("/usr/lib/danaos/text");
    return QFileInfo(translator).isExecutable() && root.exists("ar_en/model/model.bin") &&
           root.exists("en_ar/model/model.bin") && root.exists("python/ctranslate2");
}
bool enabled() {
    return prefs().value("liveText", true).toBool();
}
QString selected(QPlainTextEdit *edit) {
    auto cursor = edit->textCursor();
    return cursor.hasSelection() ? cursor.selectedText().replace(QChar::ParagraphSeparator, '\n')
                                 : edit->toPlainText();
}
bool arabicText(const QString &text) {
    int balance = 0;
    for (auto c : text)
        balance += int(c.script() == QChar::Script_Arabic) - int(c.script() == QChar::Script_Latin);
    return balance > 0;
}
void recognizeLanguage(QPlainTextEdit *edit, const QString &text) {
    edit->setLayoutDirection(arabicText(text) ? Qt::RightToLeft : Qt::LeftToRight);
}
QPlainTextEdit *area(QString id, QString title, bool readOnly) {
    auto field = new QPlainTextEdit;
    field->setObjectName(id);
    field->setAccessibleName(title);
    field->setPlaceholderText(title);
    field->setReadOnly(readOnly);
    field->setTabChangesFocus(true);
    field->setStyleSheet("QPlainTextEdit{background:palette(base);padding:10px;border:1px solid "
                         "rgba(130,142,163,58);border-radius:12px;font-size:17px;}QPlainTextEdit:focus{"
                         "border-color:palette(highlight);}");
    return field;
}
QVBoxLayout *dialogBody(QDialog *dialog, QString title) {
    dialog->setWindowTitle(title);
    dialog->setModal(true);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(18, 14, 18, 16);
    layout->setSpacing(9);
    return layout;
}
// Supplying content on stdin keeps private text and images out of command
// lines, temporary files and history. The child dies with its owning window.
void runLocal(QWidget *owner, QString executable, QStringList args, QByteArray bytes,
              std::function<void(bool, QByteArray)> done) {
    auto pr = new QProcess(owner);
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("OMP_THREAD_LIMIT", "2");
    env.insert("LC_ALL", "C.UTF-8");
    env.remove("TESSDATA_PREFIX");
    pr->setProcessEnvironment(env);
    QObject::connect(owner, &QObject::destroyed, pr, [pr] {
        pr->disconnect();
        if (pr->state() != QProcess::NotRunning)
            pr->kill();
    });
    auto finish = [=](bool ok) {
        if (pr->property("handled").toBool())
            return;
        pr->setProperty("handled", true);
        auto result = pr->readAllStandardOutput();
        pr->deleteLater();
        done(ok && !result.isEmpty(), result);
    };
    QObject::connect(pr, &QProcess::errorOccurred, owner, [=](auto e) {
        if (e == QProcess::FailedToStart)
            finish(false);
    });
    QObject::connect(pr, &QProcess::finished, owner, [=](int code, QProcess::ExitStatus state) {
        finish(code == 0 && state == QProcess::NormalExit);
    });
    QTimer::singleShot(90000, pr, [pr] {
        if (pr->state() != QProcess::NotRunning)
            pr->kill();
    });
    pr->start(executable, args);
    pr->write(bytes);
    pr->closeWriteChannel();
}
struct Word {
    QRect box;
    QString text, line;
};
class TextCanvas final : public QWidget {
    QImage image;
    QList<Word> words;
    QPointF origin;
    QRectF selection;
    bool dragging = false;
    QPlainTextEdit *edit;
    QRectF bounds() const {
        auto s = image.size().scaled(size(), Qt::KeepAspectRatio);
        return QRectF((width() - s.width()) / 2., (height() - s.height()) / 2., s.width(), s.height());
    }
    QPointF point(QPointF pos) const {
        auto r = bounds();
        return {(pos.x() - r.left()) * image.width() / r.width(),
                (pos.y() - r.top()) * image.height() / r.height()};
    }
    void showSelection() {
        QString value, last;
        for (const auto &w : words) {
            if (!selection.isEmpty() && !selection.intersects(w.box))
                continue;
            if (!value.isEmpty())
                value += last == w.line ? ' ' : '\n';
            value += w.text;
            last = w.line;
        }
        recognizeLanguage(edit, value);
        edit->setPlainText(value);
        update();
    }

  public:
    TextCanvas(QImage source, QPlainTextEdit *text) : image(source), edit(text) {
        setMinimumSize(300, 120);
        setObjectName("textCanvas");
        setCursor(Qt::CrossCursor);
        setAccessibleName(tr2("Select words in the image", "تحديد الكلمات في الصورة"));
    }
    void clear() {
        words.clear();
        selectAll();
    }
    void selectAll() {
        selection = {};
        showSelection();
    }
    int load(const QByteArray &tsv) {
        clear();
        for (auto line : QString::fromUtf8(tsv).split('\n')) {
            auto data = line.split('\t');
            if (data.size() < 12 || data[0] != "5")
                continue;
            auto word = data[11].trimmed();
            auto box = QRect(data[6].toInt(), data[7].toInt(), data[8].toInt(), data[9].toInt());
            if (word.isEmpty() || !box.isValid() || !image.rect().intersects(box))
                continue;
            words.append({box, word, data.mid(1, 4).join('.')});
        }
        selectAll();
        return words.size();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        auto r = bounds();
        p.drawImage(r, image);
        p.translate(r.topLeft());
        p.scale(r.width() / image.width(), r.height() / image.height());
        QColor tint = palette().color(QPalette::Highlight);
        for (const auto &w : words) {
            if (!selection.isEmpty() && !selection.intersects(w.box))
                continue;
            tint.setAlpha(selection.isEmpty() ? 38 : 85);
            p.fillRect(w.box, tint);
        }
        if (!selection.isEmpty()) {
            tint.setAlpha(220);
            p.setPen(QPen(tint, 0));
            p.drawRect(selection);
        }
    }
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() != Qt::LeftButton || !bounds().contains(event->position()))
            return;
        dragging = true;
        origin = point(event->position());
        selection = QRectF(origin, QSizeF(1, 1));
        showSelection();
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if (!dragging)
            return;
        selection = QRectF(origin, point(event->position())).normalized().adjusted(-.5, -.5, .5, .5);
        showSelection();
    }
    void mouseReleaseEvent(QMouseEvent *) override { dragging = false; }
};
} // namespace
void translateText(QWidget *owner, QString text) {
    auto dialog = new QDialog(owner);
    dialog->setObjectName("offlineTranslation");
    dialog->resize(625, 475);
    auto body = dialogBody(dialog, tr2("Translate Offline", "الترجمة دون إنترنت"));
    auto top = new QHBoxLayout;
    body->addLayout(top);
    auto source = new QComboBox;
    source->setObjectName("translateSource");
    source->setAccessibleName(tr2("Translate from", "الترجمة من"));
    source->addItem(tr2("Detect language", "كشف اللغة"), "auto");
    source->addItem("English", "en");
    source->addItem("العربية", "ar");
    auto swap = button("⇄", tr2("Swap languages", "تبديل اللغتين"));
    auto target = label("");
    target->setStyleSheet("font-weight:600;");
    top->addWidget(source, 1);
    top->addWidget(swap);
    top->addWidget(target, 1);
    auto input = area("translationInput",
                      tr2("Enter Arabic or English text", "اكتب نصًا عربيًا أو إنجليزيًا"), false);
    auto output = area("translationResult", tr2("Translation", "الترجمة"), true);
    body->addWidget(input, 1);
    body->addWidget(output, 1);
    auto message = label("");
    auto bottom = new QHBoxLayout;
    body->addWidget(message);
    body->addLayout(bottom);
    auto copy = push(bottom, tr2("Copy Translation", "نسخ الترجمة"),
                     [=] { qApp->clipboard()->setText(selected(output)); });
    bottom->addStretch();
    auto go = new QPushButton(tr2("Translate", "ترجمة"));
    go->setObjectName("translateNow");
    go->setDefault(true);
    bottom->addWidget(go);
    auto direction = [=] {
        auto code = source->currentData().toString();
        if (code == "auto")
            code = arabicText(input->toPlainText()) ? "ar" : "en";
        return code == "ar" ? QString("ar_en") : QString("en_ar");
    };
    auto refresh = [=] {
        output->clear();
        copy->setEnabled(false);
        auto s = input->toPlainText();
        if (!s.isEmpty())
            recognizeLanguage(input, s);
        bool autoEmpty = source->currentIndex() == 0 && s.trimmed().isEmpty();
        target->setText(autoEmpty                ? tr2("Arabic or English", "العربية أو الإنجليزية")
                        : direction() == "ar_en" ? "English"
                                                 : "العربية");
        bool ready = installed();
        go->setEnabled(ready && !s.trimmed().isEmpty() && s.size() <= 5000);
        message->setText(!ready ? tr2("Translation data is missing.", "حزمة الترجمة غير متوفرة.")
                         : s.size() > 5000
                             ? tr2("Limit the text to 5,000 characters.", "الحد الأقصى ٥٠٠٠ محرف.")
                             : tr2("Processed on this device.", "تتم الترجمة على هذا الجهاز."));
    };
    QObject::connect(input, &QPlainTextEdit::textChanged, dialog, refresh);
    QObject::connect(source, &QComboBox::currentIndexChanged, dialog, refresh);
    QObject::connect(swap, &QToolButton::clicked, dialog, [=] {
        auto result = output->toPlainText();
        source->setCurrentIndex(direction() == "ar_en" ? 1 : 2);
        if (!result.isEmpty())
            input->setPlainText(result);
    });
    QObject::connect(go, &QPushButton::clicked, dialog, [=] {
        if (!go->isEnabled())
            return;
        output->clear();
        copy->setEnabled(false);
        go->setEnabled(false);
        source->setEnabled(false);
        swap->setEnabled(false);
        input->setReadOnly(true);
        message->setText(tr2("Translating…", "جارٍ الترجمة…"));
        runLocal(dialog, translator, {direction()}, input->toPlainText().toUtf8(),
                 [=](bool ok, QByteArray data) {
                     source->setEnabled(true);
                     swap->setEnabled(true);
                     input->setReadOnly(false);
                     go->setEnabled(true);
                     auto translated = QString::fromUtf8(data);
                     if (ok) {
                         recognizeLanguage(output, translated);
                         output->setPlainText(translated);
                         copy->setEnabled(true);
                     }
                     message->setText(ok ? tr2("Translated on this device.", "تمت الترجمة على الجهاز.")
                                         : tr2("Translation failed. Try a shorter sentence.",
                                               "تعذّرت الترجمة. جرّب جملة أقصر."));
                 });
    });
    input->setPlainText(text);
    refresh();
    dialog->show();
    input->setFocus();
    if (!text.isEmpty())
        go->click();
}
void liveText(QWidget *owner, const QImage &source) {
    if (!enabled() || source.isNull())
        return;
    auto dialog = new QDialog(owner);
    dialog->setObjectName("liveTextDialog");
    dialog->resize(740, 575);
    auto body = dialogBody(dialog, tr2("Live Text", "النص الحي"));
    QImage img = source;
    if (img.width() > 3100 || img.height() > 3100)
        img = img.scaled(3100, 3100, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    else if (qMax(img.width(), img.height()) < 1350)
        img = img.scaled(img.size() * 2, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QImage flat(img.size(), QImage::Format_RGB32);
    flat.fill(Qt::white);
    {
        QPainter painter(&flat);
        painter.drawImage(0, 0, img);
    }
    auto text = area("recognizedText", tr2("Recognized text", "النص المستخرج"), false);
    auto canvas = new TextCanvas(flat, text);
    auto top = new QHBoxLayout;
    auto state = label("");
    auto mode = new QComboBox;
    mode->setAccessibleName(tr2("Recognition language", "لغة التعرّف"));
    mode->addItem(tr2("English & Arabic", "العربية والإنجليزية"), "ara+eng");
    mode->addItem("العربية", "ara");
    mode->addItem("English", "eng");
    top->addWidget(state, 1);
    top->addWidget(mode);
    body->addLayout(top);
    body->addWidget(canvas, 2);
    body->addWidget(text, 1);
    auto bar = new QHBoxLayout;
    body->addLayout(bar);
    auto all = push(bar, tr2("Select All", "تحديد الكل"), [=] {
        canvas->selectAll();
        text->selectAll();
    });
    bar->addStretch();
    auto copy =
        push(bar, tr2("Copy Text", "نسخ النص"), [=] { qApp->clipboard()->setText(selected(text)); });
    copy->setObjectName("copyLiveText");
    auto translate =
        push(bar,tr2("Dictionary","القاموس"),[=]{auto word=selected(text).simplified().left(150);if(!word.isEmpty())QProcess::startDetached("dana-suite",{"dictionary",word});});
        push(bar, tr2("Translate", "ترجمة"), [=] { translateText(dialog, selected(text)); });
    translate->setObjectName("translateLiveText");
    translate->setDefault(true);
    auto sync = [=] {
        const bool valid = !text->toPlainText().isEmpty();
        copy->setEnabled(valid);
        translate->setEnabled(valid);
    };
    QObject::connect(text, &QPlainTextEdit::textChanged, dialog, sync);
    auto start = [=] {
        mode->setEnabled(false);
        all->setEnabled(false);
        canvas->clear();
        sync();
        state->setText(tr2("Recognizing text…", "جارٍ التعرّف على النص…"));
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        flat.save(&buffer, "PNG");
        runLocal(dialog, "/usr/bin/tesseract",
                 {"stdin", "stdout", "-l", mode->currentData().toString(), "--psm", "6", "tsv"},
                 buffer.data(), [=](bool ok, QByteArray data) {
                     mode->setEnabled(true);
                     bool found = ok && canvas->load(data) > 0;
                     all->setEnabled(found);
                     state->setText(!ok     ? tr2("Live Text is unavailable.", "تعذّر تشغيل النص الحي.")
                                    : found ? tr2("Drag over words to select, or edit the text below.",
                                                  "اسحب لتحديد الكلمات أو صحّح النص بالأسفل.")
                                            : tr2("No text found. Try another image or language.",
                                                  "لم يُعثر على نص. جرّب لغة أو صورة أخرى."));
                 });
    };
    QObject::connect(mode, &QComboBox::currentIndexChanged, dialog, start);
    dialog->show();
    start();
}
void textSettings(Frame *owner, QVBoxLayout *page) {
    captionRow(page, tr2("Live Text", "النص الحي"));
    auto card = group(page);
    auto on =
        new QCheckBox(tr2("Select text in images and PDF pages", "تحديد النص في الصور وصفحات PDF"));
    on->setObjectName("liveText");
    on->setChecked(enabled());
    on->setStyleSheet("padding:8px;");
    card->addWidget(on);
    divider(card);
    auto choose = push(card, tr2("Choose an Image…", "اختيار صورة…"), [=] {
        auto file = QFileDialog::getOpenFileName(
            owner, tr2("Live Text", "النص الحي"), {},
            tr2("Images (*.png *.jpg *.jpeg *.bmp *.webp)", "صور (*.png *.jpg *.jpeg *.bmp *.webp)"));
        if (file.isEmpty())
            return;
        QImageReader reader(file);
        reader.setAutoTransform(true);
        auto img = reader.read();
        if (img.isNull())
            QMessageBox::warning(owner, tr2("Live Text", "النص الحي"), reader.errorString());
        else
            liveText(owner, img);
    });
    choose->setEnabled(on->isChecked());
    QObject::connect(on, &QCheckBox::toggled, owner, [=](bool value) {
        prefs().setValue("liveText", value);
        choose->setEnabled(value);
        notifySettings();
    });
    captionRow(page, tr2("Translation Languages", "لغات الترجمة"));
    auto translations = group(page);
    detailRow(translations, tr2("Arabic ⇄ English", "العربية ⇄ الإنجليزية"),
              installed() ? tr2("On Device", "على الجهاز") : tr2("Not installed", "غير مثبّتة"));
    divider(translations);
    auto start = push(translations, tr2("Translate Offline…", "ترجمة دون إنترنت…"),
                      [=] { translateText(owner); });
    start->setObjectName("openTranslate");
    start->setEnabled(installed());
}
} // namespace DK
