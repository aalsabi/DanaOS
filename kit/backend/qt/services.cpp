#include "native.hpp"
#include "controls.hpp"

namespace DK {
// Apple authentication runs in rclone. Google and merchant sessions stay in
// the browser. DanaKit never asks for a provider password or a card number.
namespace {
void cloudSync(Frame *w, QVBoxLayout *box, QCheckBox *automatic) {
    const QString helper = "/usr/libexec/danaos/dana-cloud";
    const auto folder =
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/danaos/cloud/";
    const auto key =
        QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/dana-cloud/unlock";
    auto modeBox = new QComboBox;
    modeBox->setObjectName("cloudMode");
    modeBox->setAccessibleName(tr2("Sync folders", "مجلدا المزامنة"));
    modeBox->addItem(tr2("This computer  ↔  Google Drive", "هذا الجهاز  ↔  Google Drive"));
    modeBox->addItem("iCloud Drive  ↔  Google Drive");
    box->addWidget(modeBox);
    auto location = label("");
    location->setObjectName("cloudLocation");
    location->setStyleSheet("font-weight:600;");
    box->addWidget(location);
    box->addWidget(label(tr2(
        "Replaced files are kept in Versions. Deletions and conflicting changes are not propagated.",
        "تُحفظ النسخ السابقة في Versions. لا ينتقل الحذف أو التعديل المتعارض للطرف الآخر.")));
    auto profile = label("");
    profile->setStyleSheet("font-weight:600;");
    box->addWidget(profile);
    auto actions = new QHBoxLayout;
    box->addLayout(actions);
    auto setup = new QPushButton;
    setup->setObjectName("cloudConnect");
    auto once = new QPushButton(tr2("Sync now", "مزامنة الآن"));
    once->setObjectName("cloudOnce");
    auto unlink = new QPushButton(tr2("Disconnect…", "فصل الربط…"));
    for (auto item : {setup, once, unlink})
        actions->addWidget(item);
    automatic->setObjectName("cloudAutomatic");
    box->addWidget(automatic);
    auto outcome = label("");
    outcome->setObjectName("cloudOutcome");
    box->addWidget(outcome);
    auto problems = new QListWidget;
    problems->setObjectName("cloudProblems");
    problems->setMaximumHeight(120);
    problems->setAccessibleName(tr2("Files to review", "ملفات تحتاج إلى مراجعة"));
    box->addWidget(problems);
    auto resolve = new QPushButton(tr2("Review file…", "مراجعة الملف…"));
    resolve->setObjectName("cloudResolve");
    resolve->hide();
    box->addWidget(resolve);
    auto tip = label("");
    box->addWidget(tip);
    auto describe = [=] {
        const bool google = modeBox->currentIndex() == 0;
        location->setText(google ? tr2("DanaOS-Google/Sync in your home folder and on Google Drive",
                                       "مجلد DanaOS-Google/Sync داخل مجلدك الشخصي وفي Google Drive")
                                 : tr2("DanaOS/Sync on iCloud and Google Drive",
                                       "مجلد DanaOS/Sync في iCloud وGoogle Drive"));
        tip->setText(
            google ? tr2("Create a local sync passphrase in Terminal. Sign in to Google only "
                         "in the browser. If rclone reaches its limit, use your own Google "
                         "Desktop client ID in Terminal.",
                         "أنشئ عبارة مرور محلية في الطرفية، وسجّل الدخول إلى Google في المتصفح "
                         "فقط. إذا بلغ rclone حدّه، استخدم معرّف تطبيق سطح المكتب الخاص بك في الطرفية.")
                   : tr2("Use rclone in Terminal for Apple sign-in and 2FA, then Google in "
                         "your browser. Unlock once per session.",
                         "أكمل تسجيل Apple والتحقق بخطوتين في rclone بالطرفية، ثم Google في "
                         "المتصفح. افتح الملف مرة لكل جلسة."));
    };
    describe();
    QObject::connect(modeBox, &QComboBox::currentIndexChanged, w, describe);
    auto errors = label("");
    box->addWidget(errors);
    auto process = new QProcess(w);
    process->setStandardErrorFile(QProcess::nullDevice());
    process->setStandardOutputFile(QProcess::nullDevice());
    auto refresh = [=] {
        auto exists = [](QString path) {
            QFileInfo info(path);
            return info.isFile() && !info.isSymLink();
        };
        bool paired = exists(folder + "pair.conf");
        if (paired) {
            QFile type(folder + "profile");
            const bool local = type.open(QIODevice::ReadOnly) && type.read(12).trimmed() == "google";
            modeBox->setCurrentIndex(local ? 0 : 1);
        }
        bool unlocked = paired && exists(key);
        bool available = QFileInfo(helper).isExecutable();
        bool busy = process->state() != QProcess::NotRunning;
        modeBox->setEnabled(!paired && !busy);
        profile->setText(!available ? tr2("Cloud service unavailable", "خدمة المزامنة غير متوفرة")
                         : !paired  ? tr2("Not connected", "غير مرتبط")
                         : unlocked ? tr2("Profile unlocked", "ملف الربط مفتوح")
                                    : tr2("Profile locked", "ملف الربط مقفل"));
        setup->setText(!paired    ? tr2("Connect…", "ربط…")
                       : unlocked ? tr2("Lock", "قفل")
                                  : tr2("Unlock…", "فتح القفل…"));
        setup->setEnabled(available && !busy);
        unlink->setEnabled(available && paired && !busy);
        once->setEnabled(available && unlocked && !busy);
        QSignalBlocker guard(automatic);
        automatic->setChecked(exists(folder + "enabled"));
        automatic->setEnabled(available && !busy && (unlocked || automatic->isChecked()));
        resolve->setEnabled(available && !busy && unlocked && problems->currentItem() &&
                            !problems->property("review").toString().isEmpty());
        QFile log(folder + "status.json");
        auto data = log.open(QIODevice::ReadOnly) ? log.read(4 * 1024 * 1024) : QByteArray();
        if (outcome->property("previous").toByteArray() == data &&
            outcome->property("previous").isValid())
            return;
        outcome->setProperty("previous", data);
        auto result = QJsonDocument::fromJson(data).object();
        auto state = result["state"].toString();
        auto stamp = QDateTime::fromSecsSinceEpoch(result["time"].toInteger())
                         .toLocalTime()
                         .toString("dd/MM HH:mm");
        problems->setProperty("review", result["review"].toString());
        problems->clear();
        resolve->setEnabled(false);
        QString message;
        if (state == "paused")
            message = tr2("Paused after current file", "توقفت المزامنة بعد الملف الحالي");
        else if (state == "running")
            message = tr2("Checking both folders…", "جارٍ فحص المجلدين…");
        else if (state == "done") {
            for (auto tag : {"conflicts", "missing"}) {
                for (auto item : result[tag].toArray()) {
                    auto prefix = QString(tag) == "conflicts"
                                      ? tr2("Conflict", "تعارض")
                                      : tr2("Missing on one side", "مفقود في أحد الطرفين");
                    auto row = new QListWidgetItem(prefix + "  ·  " + item.toString(), problems);
                    row->setData(Qt::UserRole, item.toString());
                    row->setData(Qt::UserRole + 1, QString(tag));
                }
            }
            message = tr2("%1 files copied · %2 to review", "نُسخ %1 ملف · للمراجعة %2")
                          .arg(result["copied"].toInt())
                          .arg(problems->count());
            if (problems->count())
                message += "\n" + tr2("Select a file to restore it or keep both versions.",
                                      "اختر ملفًا لاستعادة نسخة مفقودة أو الاحتفاظ بالنسختين.");
        } else if (state == "error")
            message = tr2("Sync incomplete. Check your network, account access and duplicate names.",
                          "لم تكتمل المزامنة. تحقق من الشبكة وصلاحيات الوصول والأسماء المكررة.");
        else if (state == "locked")
            message =
                tr2("Unlock to resume automatic sync.", "افتح القفل لاستئناف المزامنة التلقائية.");
        else if (state == "ready")
            message = tr2("Ready to sync", "جاهز للمزامنة");
        problems->setVisible(problems->count() > 0);
        resolve->setVisible(problems->count() > 0);
        outcome->setText(message.isEmpty() ? QString() : stamp + "   " + message);
    };
    QObject::connect(problems, &QListWidget::currentItemChanged, w, [=](QListWidgetItem *row) {
        resolve->setText(row && row->data(Qt::UserRole + 1).toString() == "conflicts"
                             ? tr2("Keep both versions…", "احتفظ بالنسختين…")
                             : tr2("Restore missing copy…", "استعادة النسخة المفقودة…"));
        refresh();
    });
    QObject::connect(resolve, &QPushButton::clicked, w, [=] {
        auto row = problems->currentItem();
        if (!row || process->state() != QProcess::NotRunning)
            return;
        const auto file = row->data(Qt::UserRole).toString();
        const auto review = problems->property("review").toString();
        const bool conflict = row->data(Qt::UserRole + 1).toString() == "conflicts";
        auto details = conflict ? tr2("Save the Drive version under a new name on both sides, then use "
                                      "the other version under the original name?",
                                      "حفظ نسخة Google Drive باسم جديد في المجلدين واستخدام النسخة "
                                      "الأخرى بالاسم الأصلي؟")
                                : tr2("Copy the remaining file to the side where it is missing?",
                                      "نسخ الملف المتبقي إلى المجلد الذي يفتقده؟");
        QMessageBox dialog(QMessageBox::Question, resolve->text(), details + "\n" + file,
                           QMessageBox::Yes | QMessageBox::Cancel, w);
        dialog.setDefaultButton(QMessageBox::Cancel);
        dialog.setTextFormat(Qt::PlainText);
        if (dialog.exec() != QMessageBox::Yes || process->state() != QProcess::NotRunning)
            return;
        errors->clear();
        process->setProperty("action", "resolve");
        process->start(helper, {"resolve"});
        process->write(QJsonDocument(QJsonObject{{"name", file}, {"review", review}})
                           .toJson(QJsonDocument::Compact));
        process->closeWriteChannel();
        refresh();
    });
    auto start = [=](QString action) {
        errors->clear();
        process->setProperty("action", action);
        if (action == "once")
            process->start("/usr/bin/systemctl",
                           {"--user", "start", "--no-block", "dana-cloud-once.service"});
        else
            process->start(helper, {action});
        refresh();
    };
    QObject::connect(process, &QProcess::finished, w, [=](int code, QProcess::ExitStatus st) {
        if ((code || st != QProcess::NormalExit) && process->property("action") == "resolve")
            errors->setText(tr2("File changed or unavailable. Sync again before retrying.",
                                "تغيّر الملف أو تعذّر الوصول إليه. أعد المزامنة قبل المحاولة."));
        else if (code || st != QProcess::NormalExit)
            errors->setText(code == 75 ? tr2("A sync or setup is already in progress.",
                                             "هناك إعداد أو مزامنة قيد التنفيذ.")
                                       : tr2("Action failed. Check the profile and session service.",
                                             "تعذر التنفيذ. تحقق من ملف الربط وخدمة الجلسة."));
        else if (process->property("action") == "enable") {
            process->setProperty("action", "started");
            process->start("/usr/bin/systemctl",
                           {"--user", "start", "--no-block", "dana-cloud.timer", "dana-cloud.service"});
        }
        refresh();
    });
    QObject::connect(process, &QProcess::errorOccurred, w, [=](auto) {
        errors->setText(tr2("Cannot start sync service.", "تعذر تشغيل خدمة المزامنة."));
        refresh();
    });
    QObject::connect(automatic, &QCheckBox::clicked, w, [=](bool on) {
        if (on &&
            QMessageBox::question(w, tr2("Cloud Sync", "المزامنة السحابية"),
                                  tr2("Copy files both ways now and every 10 minutes while unlocked?",
                                      "نسخ الملفات بالاتجاهين الآن وكل ١٠ دقائق أثناء فتح ملف الربط؟"),
                                  QMessageBox::Yes | QMessageBox::Cancel,
                                  QMessageBox::Cancel) != QMessageBox::Yes) {
            refresh();
            return;
        }
        start(on ? "enable" : "pause");
    });
    QObject::connect(once, &QPushButton::clicked, w, [=] { start("once"); });
    QObject::connect(unlink, &QPushButton::clicked, w, [=] {
        if (QMessageBox::question(w, tr2("Disconnect sync profile", "فصل المزامنة"),
                                  tr2("Remove this local sync profile and history? Remote files stay "
                                      "in place. Revoke provider access separately.",
                                      "حذف ملف الربط المحلي وسجل المزامنة؟ تبقى الملفات السحابية. ألغِ "
                                      "التفويض لدى المزوّدين بشكل منفصل."),
                                  QMessageBox::Yes | QMessageBox::Cancel,
                                  QMessageBox::Cancel) == QMessageBox::Yes)
            start("forget");
    });
    QObject::connect(setup, &QPushButton::clicked, w, [=] {
        QString mode = "unlock";
        if (QFileInfo::exists(folder + "pair.conf")) {
            if (QFileInfo::exists(key)) {
                start("lock");
                return;
            }
        } else {
            QMessageBox consent(w);
            auto google = modeBox->currentIndex() == 0;
            consent.setWindowTitle(tr2("Connect", "ربط الحساب"));
            consent.setText(
                google
                    ? tr2("Link Google Drive through rclone? A local passphrase protects the "
                          "authorization token. Enter your Google password only on Google's website.",
                          "ربط Google Drive باستخدام rclone؟ تحمي عبارة المرور المحلية رمز التفويض. "
                          "أدخل كلمة مرور Google في موقع Google فقط.")
                    : tr2("rclone needs your normal Apple password and 2FA. Your Apple credentials and "
                          "Google tokens are stored in an encrypted profile. Continue only if you "
                          "trust rclone.",
                          "يحتاج rclone كلمة مرور Apple العادية والتحقق بخطوتين. تُحفظ بيانات الحسابين "
                          "في ملف مشفّر. تابع فقط إذا كنت تثق بالأداة."));
            consent.setInformativeText(location->text() + "\n" +
                                       tr2("Limited access sees only files created via rclone. Full "
                                           "access allows reading and changing all Google Drive files.",
                                           "الوصول المحدود يرى ملفات Drive المنشأة عبر rclone فقط. "
                                           "الوصول الكامل يمنح قراءة وتعديل كل ملفات Google Drive."));
            auto small = consent.addButton(tr2("Limited", "محدود"), QMessageBox::AcceptRole);
            auto all = consent.addButton(tr2("Full access", "وصول كامل"), QMessageBox::ActionRole);
            consent.setDefaultButton(consent.addButton(QMessageBox::Cancel));
            consent.exec();
            if (consent.clickedButton() != small && consent.clickedButton() != all)
                return;
            mode = google ? "setup-google" : "setup";
            if (consent.clickedButton() == all)
                mode += "-full";
        }
        errors->clear();
        if (!QProcess::startDetached("/usr/bin/foot", {helper, mode}))
            errors->setText(tr2("Cannot open Terminal.", "تعذّر فتح الطرفية."));
    });
    auto watch = new QTimer(w);
    QObject::connect(watch, &QTimer::timeout, w, [=] {
        if (profile->isVisible())
            refresh();
    });
    watch->start(1500);
    refresh();
}
QUrl checkoutUrl(const QString &text) {
    auto url = QUrl(text, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.port(443) != 443 ||
        url.authority().contains('@') || text.size() > 2048 || text.contains('\\') ||
        !QRegularExpression("^[a-zA-Z0-9.-]+[.][a-zA-Z]{2,63}$").match(url.host()).hasMatch())
        return {};
    return url;
}

void walletSettings(Frame *w, QVBoxLayout *box) {
    auto message = label("");
    auto preferred = new QComboBox;
    preferred->setObjectName("walletPreference");
    preferred->setAccessibleName(tr2("Preferred checkout guide", "دليل الدفع المفضّل"));
    preferred->addItems({"Apple Pay", "Google Pay"});
    preferred->setCurrentIndex(prefs().value("preferredWallet", "apple").toString() == "google");
    auto row = new QHBoxLayout;
    row->addWidget(label(tr2("Preferred checkout guide", "دليل الدفع المفضّل")), 1);
    row->addWidget(preferred);
    box->addLayout(row);
    auto info = label("");
    box->addWidget(info);
    auto update = [=] {
        info->setText(preferred->currentIndex() == 0
                          ? tr2("At a participating store, choose Apple Pay. Scan the code shown by "
                                "the store with your iPhone or iPad and confirm there.",
                                "اختر Apple Pay في متجر يدعمه. امسح الرمز الذي يعرضه المتجر بكاميرا "
                                "iPhone أو iPad وأكّد العملية عليه.")
                          : tr2("At a participating store, choose Google Pay. Review your payment "
                                "method and total in the Google payment sheet.",
                                "اختر Google Pay في متجر يدعمه. راجع وسيلة الدفع والمجموع في نافذة "
                                "Google قبل التأكيد."));
    };
    update();
    QObject::connect(preferred, &QComboBox::currentIndexChanged, w, [=](int index) {
        prefs().setValue("preferredWallet", index ? "google" : "apple");
        update();
    });
    auto links = [=](QString title, const QList<QPair<QString, QString>> &items) {
        auto heading = label(title);
        heading->setStyleSheet("font-size:16px;font-weight:600;margin-top:6px;");
        box->addWidget(heading);
        auto group = new QHBoxLayout;
        box->addLayout(group);
        for (const auto &item : items) {
            QUrl url(item.second);
            auto b = push(group, item.first + "  ↗", [=] {
                if (!QDesktopServices::openUrl(url))
                    message->setText(tr2("Cannot open browser.", "تعذر فتح المتصفح."));
            });
            b->setObjectName("demo." + url.host());
            b->setProperty("target", url);
            b->setToolTip(url.host());
        }
    };
    links(tr2("Manage your wallet", "إدارة المحفظة"),
          {{tr2("Apple Wallet cards", "بطاقات Apple Wallet"), "https://support.apple.com/en-us/118219"},
           {"Google Wallet", "https://wallet.google.com/"}});
    links(tr2("Official web demos", "تجارب الدفع الرسمية"),
          {{"Apple Pay", "https://applepaydemo.apple.com/"},
           {"Google Pay",
            "https://developers.google.com/pay-wallet/products/payments/pay-api/web/samples/demos"}});
    box->addWidget(
        label(tr2("Open a checkout link from a store you trust. DanaOS does not verify the store, "
                  "store cards or submit payments. Choosing a guide does not change store settings.",
                  "افتح رابط الدفع من متجر تثق به. لا يتحقق نظام دانة من المتجر ولا يخزّن البطاقات أو يرسل "
                  "دفعات. اختيار الدليل لا يغيّر إعدادات المتجر.")));
    auto merchant = new QLineEdit;
    merchant->setObjectName("merchantUrl");
    merchant->setLayoutDirection(Qt::LeftToRight);
    merchant->setMaxLength(2049);
    merchant->setPlaceholderText("https://…");
    merchant->setAccessibleName(tr2("Store checkout link", "رابط الدفع من المتجر"));
    auto checkout = new QHBoxLayout;
    checkout->addWidget(merchant, 1);
    box->addLayout(checkout);
    auto open = push(checkout, tr2("Review link…", "مراجعة الرابط…"), [=] {
        auto url = checkoutUrl(merchant->text());
        if (url.isEmpty())
            return;
        QMessageBox confirm(QMessageBox::Question, tr2("Open store", "فتح المتجر"),
                            tr2("Open this site in the browser? Check the exact domain.",
                                "فتح الموقع في المتصفح؟ تحقق من اسم النطاق.") +
                                "\n\n" + QString::fromLatin1(QUrl::toAce(url.host())),
                            QMessageBox::Open | QMessageBox::Cancel, w);
        confirm.setTextFormat(Qt::PlainText);
        confirm.setDefaultButton(QMessageBox::Cancel);
        if (confirm.exec() == QMessageBox::Open) {
            merchant->clear();
            if (!QDesktopServices::openUrl(url))
                message->setText(tr2("Cannot open browser.", "تعذر فتح المتصفح."));
        }
    });
    open->setObjectName("merchantOpen");
    open->setEnabled(false);
    QObject::connect(merchant, &QLineEdit::textChanged, w,
                     [=](QString t) { open->setEnabled(!checkoutUrl(t).isEmpty()); });
    box->addWidget(message);
}
} // namespace

void onlineServices(Frame *w, QVBoxLayout *box, QVBoxLayout *sync, QVBoxLayout *wallet,
                    QCheckBox *automatic) {
    cloudSync(w, sync, automatic);
    walletSettings(w, wallet);
    auto status = label("");
    auto web = [=](QBoxLayout *group, QString id, QString caption, QString target) {
        auto b = push(group, caption + "  ↗", [=] {
            const QUrl url(target);
            if (!QDesktopServices::openUrl(url) &&
                !QProcess::startDetached("/usr/bin/firefox-esr", {url.toString()}))
                status->setText(tr2("Could not open browser", "تعذّر فتح المتصفح"));
        });
        b->setObjectName("service." + id);
        b->setProperty("target", QUrl(target));
        b->setToolTip(QUrl(target).host());
        return b;
    };
    auto section = [=](QString title) {
        auto caption = label(title);
        caption->setStyleSheet("font-weight:600;font-size:15px;");
        box->addWidget(caption);
        auto row = new QHBoxLayout;
        box->addLayout(row);
        return row;
    };
    auto clouds = section(tr2("Cloud storage", "التخزين السحابي"));
    web(clouds, "icloud", "iCloud Drive", "https://www.icloud.com/iclouddrive/");
    web(clouds, "drive", "Google Drive", "https://drive.google.com/");
    box->addWidget(
        label(tr2("Open Cloud Sync above to link both accounts, or use manual transfers below.",
                  "اربط الحسابين في المزامنة السحابية أعلاه أو استخدم النقل اليدوي أدناه.")));
    auto pay = section(tr2("Wallets & payments", "المحافظ والدفع"));
    web(pay, "wallet", tr2("Manage Google Pay", "إدارة Google Pay"), "https://wallet.google.com/");
    web(pay, "applepay", tr2("Apple Pay guide", "دليل Apple Pay"), "https://support.apple.com/102626");
    box->addWidget(label(tr2("Confirm payments at a supported checkout. Apple Pay may require an "
                             "iPhone or iPad. DanaOS does not store cards.",
                             "تُؤكّد المدفوعات عند الشراء في المتاجر المدعومة. قد تحتاج Apple Pay إلى "
                             "iPhone أو iPad. لا يحفظ نظام دانة البطاقات.")));
    auto heading = section(tr2("Google Drive transfers", "نقل الملفات عبر Google Drive"));
    auto drives = new QComboBox;
    drives->setObjectName("cloudDrives");
    drives->setAccessibleName("Google Drive");
    auto link = new QPushButton;
    link->setObjectName("linkDrive");
    heading->addWidget(drives, 1);
    heading->addWidget(link);
    auto files = new QComboBox;
    files->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    files->setMinimumContentsLength(16);
    files->setObjectName("remoteFiles");
    files->setPlaceholderText(tr2("Choose a file", "اختر ملفًا"));
    files->setAccessibleName(tr2("Files in DanaOS", "ملفات دانة"));
    box->addWidget(files);
    auto row = new QHBoxLayout;
    box->addLayout(row);
    auto upload = new QPushButton(tr2("Upload a file…", "رفع ملف…"));
    auto download = new QPushButton(tr2("Download…", "تنزيل…"));
    auto refresh = new QPushButton(tr2("Refresh", "تحديث"));
    auto cancel = new QPushButton(tr2("Cancel", "إلغاء"));
    cancel->hide();
    upload->setObjectName("backupToDrive");
    download->setObjectName("downloadDrive");
    refresh->setObjectName("refreshDrive");
    for (auto b : {upload, refresh, download, cancel})
        row->addWidget(b);
    box->addWidget(status);
    auto runner = new QProcess(w);
    runner->setProcessChannelMode(QProcess::SeparateChannels);
    runner->setStandardErrorFile(QProcess::nullDevice());
    auto folder =
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/danaos/cloud";
    auto config = folder + "/drive.conf";
    auto tool = QStandardPaths::findExecutable("rclone");
    const QString remote = "dana:DanaOS/";
    auto update = [=] {
        bool ready = QFileInfo(config).isFile() && !QFileInfo(config).isSymLink() &&
                     QFileInfo(config).size() > 0;
        bool busy = runner->state() != QProcess::NotRunning;
        bool enabled = ready && !tool.isEmpty() && !busy;
        drives->clear();
        if (ready)
            drives->addItem("Google Drive  ·  DanaOS");
        else
            drives->setPlaceholderText(tr2("Not linked", "غير مرتبط"));
        link->setText(ready ? tr2("Unlink…", "فصل الحساب…") : tr2("Link account…", "ربط الحساب…"));
        link->setEnabled(!busy && !tool.isEmpty());
        files->setEnabled(enabled);
        upload->setEnabled(enabled);
        refresh->setEnabled(enabled);
        download->setEnabled(enabled && files->currentIndex() >= 0);
        cancel->setVisible(busy);
        if (tool.isEmpty())
            status->setText(
                tr2("Install rclone to enable transfers.", "يتطلب نقل الملفات تثبيت rclone."));
    };
    auto start = [=](QString op, QStringList args, QString cfg) {
        if (runner->state() != QProcess::NotRunning || tool.isEmpty())
            return;
        runner->setProperty("operation", op);
        runner->setProperty("aborted", false);
        runner->setProperty("overflow", false);
        runner->setProperty("response", QByteArray());
        runner->setStandardInputFile(QProcess::nullDevice());
        status->setText(op == "link"
                            ? tr2("Finish sign-in in the browser…", "أكمل تسجيل الدخول في المتصفح…")
                            : tr2("Working…", "جارٍ التنفيذ…"));
        runner->start(tool, QStringList{"--config", cfg, "--retries", "1", "--timeout", "45s"} + args);
        update();
    };
    auto list = [=] {
        files->clear();
        start("list", {"lsjson", remote, "--files-only", "--max-depth", "1"}, config);
    };
    auto pending = std::make_shared<std::unique_ptr<QTemporaryDir>>();
    auto cleanup = [=] {
        pending->reset();
        update();
    };
    QObject::connect(files, &QComboBox::currentIndexChanged, w, [=] { update(); });
    QObject::connect(cancel, &QPushButton::clicked, w, [=] {
        runner->setProperty("aborted", true);
        runner->kill();
    });
    QObject::connect(runner, &QProcess::readyReadStandardOutput, w, [=] {
        // rclone config create can print OAuth tokens. Discard its entire output.
        auto chunk = runner->readAllStandardOutput();
        if (runner->property("operation") != "list")
            return;
        auto data = runner->property("response").toByteArray();
        if (data.size() + chunk.size() > 4 * 1024 * 1024) {
            runner->setProperty("overflow", true);
            runner->kill();
            return;
        }
        runner->setProperty("response", data + chunk);
    });
    QObject::connect(runner, &QProcess::errorOccurred, w, [=](auto error) {
        if (error == QProcess::FailedToStart) {
            cleanup();
            status->setText(tr2("Transfer tool unavailable", "أداة النقل غير متاحة"));
        }
    });
    QObject::connect(runner, &QProcess::finished, w, [=](int code, QProcess::ExitStatus exit) {
        auto op = runner->property("operation").toString();
        bool ok = !code && exit == QProcess::NormalExit && !runner->property("overflow").toBool();
        if (ok && op == "link") {
            auto staged = (*pending)->filePath("drive.conf");
            ok = QFileInfo(staged).size() > 0 &&
                 QFile::setPermissions(staged, QFileDevice::ReadOwner | QFileDevice::WriteOwner) &&
                 QFile::rename(staged, config);
        } else if (ok && op == "download") {
            auto saved = runner->property("saveAs").toString();
            ok = QFile::rename((*pending)->filePath("file"), saved);
        } else if (ok && op == "list") {
            auto data = QJsonDocument::fromJson(runner->property("response").toByteArray());
            ok = data.isArray();
            for (auto v : data.array()) {
                auto name = v.toObject()["Name"].toString();
                if (!name.isEmpty() && name != "." && name != ".." && !name.contains('/') &&
                    !name.contains(QChar::Null) && !name.contains('\n'))
                    files->addItem(name, name);
            }
            if (files->count())
                files->setCurrentIndex(0);
        }
        cleanup();
        if (runner->property("aborted").toBool())
            status->setText(tr2("Cancelled", "أُلغيت العملية"));
        else if (!ok)
            status->setText(tr2("Operation failed. Check sign-in, network and destination.",
                                "تعذرت العملية. تحقق من الحساب والشبكة والوجهة."));
        else if (op == "list")
            status->setText(tr2("%1 files", "عدد الملفات %1").arg(files->count()));
        else if (op == "link")
            status->setText(tr2("Account linked. Upload a file to get started.",
                                "تم ربط الحساب. ارفع ملفًا للبدء."));
        else if (op == "upload")
            list();
        else
            status->setText(tr2("Download complete", "اكتمل التنزيل"));
    });
    QObject::connect(link, &QPushButton::clicked, w, [=] {
        if (drives->count()) {
            if (QMessageBox::question(
                    w, "Google Drive",
                    tr2("Remove the local connection? To revoke access, also remove rclone in your "
                        "Google Account.",
                        "إزالة الاتصال المحلي؟ لإلغاء التفويض أزل rclone من حساب Google أيضًا."),
                    QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes) {
                if (QFile::remove(config)) {
                    files->clear();
                    status->clear();
                    update();
                } else
                    status->setText(tr2("Cannot remove connection", "تعذّر فصل الحساب"));
            }
            return;
        }
        if (QMessageBox::question(w, "Google Drive",
                                  tr2("Allow rclone to access files created through it? An "
                                      "authorization token will be saved locally for this user.",
                                      "هل تسمح لـ rclone بالوصول للملفات التي ينشئها؟ سيُحفظ رمز "
                                      "التفويض محليًا لهذا المستخدم."),
                                  QMessageBox::Yes | QMessageBox::Cancel,
                                  QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        if (QFileInfo(folder).isSymLink() || !QDir().mkpath(folder) ||
            !QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) {
            status->setText(
                tr2("Cannot create private settings folder", "تعذر إنشاء مجلد خاص بالإعدادات"));
            return;
        }
        *pending = std::make_unique<QTemporaryDir>(folder + "/link-XXXXXX");
        if (!(*pending)->isValid()) {
            status->setText((*pending)->errorString());
            cleanup();
            return;
        }
        start("link",
              {"config", "create", "dana", "drive", "scope", "drive.file", "config_is_local", "true"},
              (*pending)->filePath("drive.conf"));
    });
    QObject::connect(refresh, &QPushButton::clicked, w, list);
    QObject::connect(upload, &QPushButton::clicked, w, [=] {
        auto file = QFileDialog::getOpenFileName(w, tr2("Select file", "تحديد ملف"));
        if (file.isEmpty() || !QFileInfo(file).isFile() || QFileInfo(file).isSymLink())
            return;
        if (QMessageBox::question(w, "Google Drive",
                                  tr2("Upload to DanaOS on Google Drive?\n",
                                      "هل تريد الرفع إلى DanaOS على Google Drive؟\n") +
                                      file,
                                  QMessageBox::Yes | QMessageBox::Cancel,
                                  QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        auto name =
            QUuid::createUuid().toString(QUuid::Id128).left(12) + "-" + QFileInfo(file).fileName();
        start("upload", {"copyto", "--immutable", "--", file, remote + name}, config);
    });
    QObject::connect(download, &QPushButton::clicked, w, [=] {
        auto name = files->currentData().toString();
        if (name.isEmpty())
            return;
        auto path = QFileDialog::getSaveFileName(w, tr2("Save a copy", "حفظ نسخة"),
                                                 QDir::home().filePath(name));
        if (path.isEmpty())
            return;
        if (QFileInfo(path).exists() || QFileInfo(path).isSymLink()) {
            status->setText(tr2("Choose an unused filename.", "اختر اسم ملف جديدًا."));
            return;
        }
        *pending = std::make_unique<QTemporaryDir>(QFileInfo(path).absolutePath() + "/.drive-XXXXXX");
        if (!(*pending)->isValid()) {
            status->setText((*pending)->errorString());
            cleanup();
            return;
        }
        runner->setProperty("saveAs", path);
        start("download", {"copyto", "--immutable", "--", remote + name, (*pending)->filePath("file")},
              config);
    });
    w->guard = [=] {
        if (runner->state() == QProcess::NotRunning)
            return true;
        status->setText(tr2("Wait or cancel the transfer first.", "انتظر أو ألغِ النقل أولًا."));
        return false;
    };
    update();
}
} // namespace DK
