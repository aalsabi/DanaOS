#include "maintenance.hpp"
#include "region.hpp"
#include "controls.hpp"
#include <QRandomGenerator>
#include <QRadioButton>
namespace DK {
namespace {
const QString admin = "/usr/libexec/danaos/dana-admin";
bool liveSession() {
    return QFileInfo("/run/live/rootfs/filesystem.squashfs").isDir();
}
QLineEdit *field(QString name, bool secret = false) {
    auto edit = new QLineEdit;
    edit->setObjectName(name);
    edit->setMinimumHeight(30);
    if (secret) {
        edit->setMaxLength(256);
        edit->setEchoMode(QLineEdit::Password);
        edit->setInputMethodHints(Qt::ImhHiddenText | Qt::ImhNoPredictiveText);
    }
    return edit;
}
QString stateText(QString step) {
    static const QMap<QString, QPair<const char *, const char *>> labels{
        {"@medium", {"Verifying the installation image…", "جارٍ التحقق من سلامة صورة التثبيت…"}},
        {"!medium", {"Check the installation medium. No disk changes made.", "تحقق من وسيط التثبيت. لم يتغيّر القرص."}},
        {"!power", {"Connect AC power before continuing.", "وصّل الشاحن قبل المتابعة."}},
        {"!pending", {"Restore the interrupted update first.", "استرد التحديث المنقطع أولًا."}},
        {"!precheck", {"Check available space and package status.", "تحقق من المساحة المتاحة وحالة الحزم."}},
        {"!checkpoint", {"A verified restore point is unavailable.", "تعذّر التحقق من نقطة الاسترداد."}},
        {"!release", {"Incomplete or inconsistent release.", "حزم الإصدار ناقصة أو غير متطابقة."}},
        {"@restore", {"Restoring DanaOS packages…", "جارٍ استرداد حزم دانة…"}},
        {"!rolledback", {"Update failed. Previous version restored.", "تعثّر التحديث واستُعيد الإصدار السابق."}},
        {"@erase",
         {"Replacing the selected disk layout…", "جارٍ حذف الأقسام القديمة وإنشاء أقسام دانة…"}},
        {"!busy",
         {"Close the partition editor or installer first.", "أغلق محرّر الأقسام أو المثبّت أولًا."}},
        {"!nointernal", {"No writable internal disk found.", "لم يُعثر على قرص داخلي قابل للكتابة."}},
        {"!editor", {"Unable to start GParted.", "تعذّر تشغيل محرّر الأقسام."}},
        {"@inspect",
         {"Checking the existing disk and boot loader…", "جارٍ فحص الأقسام ومحمّل الإقلاع السابق…"}},
        {"@shrink", {"Shrinking the checked ext4 filesystem…", "جارٍ تقليص قسم ext4 بعد فحصه…"}},
        {"@recovery", {"Verifying the recovery key…", "جارٍ التحقق من مفتاح الاسترداد…"}},
        {"!recovery", {"Check the independent recovery key.", "تحقق من مفتاح الاسترداد المستقل."}},
        {"!efi", {"Restart the live system in UEFI mode.", "أعد تشغيل الوسيط الحي في وضع UEFI."}},
        {"@verify",
         {"Checking every sector for existing data…", "جارٍ فحص جميع القطاعات للتأكد من خلوّ القرص…"}},
        {"@encrypt", {"Creating the LUKS2 container…", "جارٍ إنشاء حاوية LUKS2…"}},
        {"@volumes", {"Creating logical volumes…", "جارٍ إنشاء وحدات التخزين المنطقية…"}},
        {"!layout", {"Invalid partition sizes.", "أحجام الأقسام غير صالحة."}},
        {"!phrase", {"Check the disk passphrase.", "تحقق من عبارة مرور القرص."}},
        {"@partition", {"Preparing partitions…", "جارٍ إعداد الأقسام…"}},
        {"@copy", {"Copying the system from the live image…", "جارٍ نسخ النظام من وسيط التثبيت…"}},
        {"timezone", {"Choose a valid time zone.", "اختر منطقة زمنية صالحة."}},
        {"@account", {"Creating the administrator account…", "جارٍ إنشاء حساب المسؤول…"}},
        {"@boot", {"Preparing and verifying startup files…", "جارٍ تجهيز ملفات الإقلاع والتحقق منها…"}},
        {"@refresh", {"Refreshing signed update indexes…", "جارٍ تحديث فهارس التحديثات الموقّعة…"}},
        {"@download", {"Downloading the reviewed updates…", "جارٍ تنزيل التحديثات التي راجعتها…"}},
        {"@apply",
         {"Installing updates. Keep your computer on.",
          "جارٍ تثبيت التحديثات. أبقِ الجهاز قيد التشغيل."}},
        {"!occupied",
         {"This disk contains data. No changes made.", "القرص يحتوي على بيانات. لم يتغيّر شيء."}},
        {"!changed", {"The update list changed. Check again.", "تغيّرت قائمة الحزم. أعد الفحص."}},
        {"!exists",
         {"This account or its home folder already exists.", "الحساب أو مجلده الشخصي موجود مسبقًا."}},
        {"!disk", {"The selected disk changed. Scan again.", "تغيّر القرص المحدد. أعد الفحص."}},
        {"!password",
         {"Check the length and characters of the password.", "تحقق من طول كلمة المرور وأحرفها."}}};
    if (!labels.contains(step))
        return {};
    auto pair = labels.value(step);
    return tr2(pair.first, pair.second);
}
using Result = std::function<void(bool, QByteArray)>;
void task(Frame *w, QLabel *status, QString program, QStringList args, QByteArray data, Result done) {
    auto p = new QProcess(w);
    p->setProcessChannelMode(QProcess::MergedChannels);
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("LC_ALL", "C.UTF-8");
    p->setProcessEnvironment(env);
    auto output = std::make_shared<QByteArray>();
    auto read = [=] {
        *output += p->readAll();
        if (output->size() > 1024 * 1024)
            *output = output->right(1024 * 1024);
        for (const auto &line : output->split('\n')) {
            const auto txt = stateText(QString::fromUtf8(line.trimmed()));
            if (!txt.isEmpty())
                status->setText(txt);
        }
    };
    auto finish = [=](bool ok) {
        if (p->property("reported").toBool())
            return;
        p->setProperty("reported", true);
        read();
        if (!ok) {
            status->setText(
                tr2("The action failed or was cancelled.", "تعذّر التنفيذ أو أُلغيت العملية."));
            for (const auto &line : output->split('\n')) {
                if (line.startsWith('!')) {
                    auto detail = stateText(QString::fromUtf8(line.trimmed()));
                    if (!detail.isEmpty())
                        status->setText(detail);
                }
            }
        }
        p->deleteLater();
        done(ok, *output);
    };
    QObject::connect(p, &QProcess::readyRead, w, read);
    QObject::connect(p, &QProcess::errorOccurred, w, [=](auto err) {
        if (err == QProcess::FailedToStart)
            finish(false);
    });
    QObject::connect(p, &QProcess::finished, w, [=](int code, QProcess::ExitStatus exit) {
        finish(code == 0 && exit == QProcess::NormalExit);
    });
    status->setText(tr2("Working…", "جارٍ التنفيذ…"));
    p->start(program, args);
    if (!data.isEmpty()) {
        p->write(data);
        data.fill(0);
    }
    p->closeWriteChannel();
}
void authorized(Frame *w, QLabel *status, QStringList args, QByteArray data, Result done) {
    const auto live = liveSession() && QFileInfo("/usr/bin/sudo").isExecutable();
    task(w, status, live ? "/usr/bin/sudo" : "/usr/bin/pkexec",
         QStringList{live ? "-n" : "--disable-internal-agent", admin} + args, data, done);
}
bool validUser(const QString &user) {
    return user != "root" && QRegularExpression("^[a-z][a-z0-9_-]{0,30}$").match(user).hasMatch();
}
bool validSecret(QString a, QString b) {
    return a == b && a.size() >= 12 && !a.contains(':') && !a.contains('\n') && !a.contains('\r');
}
QString rules() {
    return tr2(
        "Use a lowercase login name and matching passwords of at least 12 characters without a colon.",
        "استخدم اسمًا بحروف لاتينية صغيرة وكلمتي مرور متطابقتين من 12 حرفًا على الأقل دون نقطتين "
        "رأسيتين.");
}
QLabel *title(QString text) {
    auto l = label(text);
    l->setStyleSheet("font-size:21px;font-weight:650;");
    return l;
}
} // namespace
void setWakeTimer(Frame *w, QLabel *status, int minutes, std::function<void(bool)> done) {
    authorized(w, status, {"wake", minutes == 0 ? QString("cancel") : QString::number(minutes)}, {},
               [=](bool ok, QByteArray output) {
                   if (ok)
                       status->clear();
                   else if (output.contains("!lightwake"))
                       status->setText(tr2("Light-sleep wake is unavailable in this VM. Use the DanaOS power lab with a supported kernel or select deep sleep.",
                                           "تعذّر الإيقاظ من السكون الخفيف في هذا المحاكي. استخدم محاكي طاقة دانة بنواة مدعومة أو اختر السكون العميق."));
                   else if (output.contains("!noclock"))
                       status->setText(tr2("No wake alarm is available.", "لا يدعم الجهاز مؤقّت الإيقاظ."));
                   else
                       status->setText(tr2("The timer could not be changed. Check authorization and retry.",
                                           "تعذّر تغيير المؤقّت. تحقّق من الإذن وأعد المحاولة."));
                   done(ok);
               });
}
QString secureBootText() {
    QFile flag("/sys/firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c");
    if (flag.open(QIODevice::ReadOnly)) {
        auto bytes = flag.read(5);
        if (bytes.size() == 5 && bytes.at(4) == 1)
            return tr2("Secure Boot is active. Signed Debian boot files are used.",
                       "الإقلاع الآمن مفعّل. تُستخدم ملفات إقلاع دبيان الموقّعة.");
        if (bytes.size() == 5 && bytes.at(4) == 0)
            return tr2("Secure Boot is off. Enable it in UEFI to enforce signature checks.",
                       "الإقلاع الآمن متوقف. فعّله في UEFI للتحقق من التواقيع.");
    }
    return tr2("Signed UEFI boot files. Secure Boot status unavailable in this session.",
               "ملفات UEFI موقّعة. حالة الإقلاع الآمن غير متاحة في هذه الجلسة.");
}
static QString recoveryDialog(QWidget *parent) {
    QStringList blocks;
    for (int i = 0; i < 5; ++i)
        blocks << QString::number(QRandomGenerator::system()->generate(), 16).rightJustified(8, '0');
    const auto value = blocks.join('-');
    QDialog dlg(parent);
    dlg.setWindowTitle(tr2("Disk recovery key", "مفتاح استرداد القرص"));
    auto box = new QVBoxLayout(&dlg);
    box->setContentsMargins(24, 22, 24, 22);
    box->setSpacing(16);
    box->addWidget(title(dlg.windowTitle()));
    auto hint =
        label(tr2("Write down all five groups with the hyphens. Store them away from this computer. "
                  "Anyone with this key can unlock the disk. DanaOS will not keep a copy.",
                  "اكتب المجموعات الخمس مع الشرطات واحفظها خارج الجهاز. من يملك المفتاح يمكنه فتح "
                  "القرص. لن تحتفظ دانة بنسخة منه."));
    hint->setWordWrap(true);
    box->addWidget(hint);
    auto display = field("recoveryDisplay", true);
    display->setReadOnly(true);
    display->setContextMenuPolicy(Qt::NoContextMenu);
    display->setLayoutDirection(Qt::LeftToRight);
    display->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    display->setMinimumWidth(display->fontMetrics().horizontalAdvance(value) + 48);
    display->setText(value);
    box->addWidget(display);
    auto reveal = new QCheckBox(tr2("Show recovery key", "إظهار مفتاح الاسترداد"));
    auto saved =
        new QCheckBox(tr2("I saved the complete key offline", "حفظت المفتاح كاملًا خارج الجهاز"));
    saved->setEnabled(false);
    box->addWidget(reveal);
    box->addWidget(saved);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto accept = buttons->button(QDialogButtonBox::Ok);
    accept->setEnabled(false);
    box->addWidget(buttons);
    QObject::connect(reveal, &QCheckBox::toggled, &dlg, [=](bool show) {
        display->setEchoMode(show ? QLineEdit::Normal : QLineEdit::Password);
        if (show)
            saved->setEnabled(true);
    });
    QObject::connect(saved, &QCheckBox::toggled, accept, &QPushButton::setEnabled);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    bool accepted = dlg.exec() == QDialog::Accepted && saved->isChecked();
    display->clear();
    return accepted ? value : QString();
}

QPushButton *partitionEditor(Frame *w, QLabel *status, QPushButton *scan) {
    auto button = new QPushButton(tr2("Partition editor…", "محرّر الأقسام…"));
    button->setObjectName("partitionEditor");
    button->setToolTip("GParted");
    button->setVisible(liveSession());
    QObject::connect(button, &QPushButton::clicked, w, [=] {
        if (!scan->isEnabled() || !liveSession())
            return;
        auto prev = w->guard;
        w->guard = [] { return false; };
        w->setEnabled(false);
        task(w, status, admin, {"editor", rtl() ? "ar" : "en"}, {}, [=](bool ok, QByteArray) {
            w->guard = prev;
            w->setEnabled(true);
            if (ok)
                scan->click();
        });
        status->setText(
            tr2("Close GParted to rescan the disks.", "أغلق محرّر الأقسام لإعادة فحص الأقراص."));
    });
    return button;
}

Frame *installWindow() {
    auto w = new Frame(tr2("Install DanaOS", "تثبيت دانة"), 750, 590);
    w->setMinimumSize(624, 520);
    auto body = w->body;
    body->setContentsMargins(36, 8, 36, 24);
    body->setSpacing(12);
    auto hero = new QHBoxLayout;
    auto logo = new QLabel;
    logo->setPixmap(glyph("Disks", 128).pixmap(64, 64));
    hero->addWidget(logo);
    hero->addSpacing(12);
    auto stack = new QStackedWidget;
    auto headline = title({});
    hero->addWidget(headline, 1);
    auto count = label("");
    hero->addWidget(count);
    body->addLayout(hero);
    auto line = new QProgressBar;
    line->setRange(0, 4);
    line->setTextVisible(false);
    line->setFixedHeight(6);
    line->setStyleSheet("QProgressBar{border:0;border-radius:3px;background:rgba(123,128,143,50)}"
                        "QProgressBar::chunk{border-radius:3px;background:#1679ed}");
    body->addWidget(line);
    body->addWidget(stack, 1);
    auto page = [&] {
        auto pane = new QWidget;
        auto area = new QVBoxLayout(pane);
        area->setContentsMargins(0, 4, 0, 4);
        area->setSpacing(10);
        stack->addWidget(pane);
        return area;
    };
    auto disks = page();
    auto choice = new QHBoxLayout;
    auto emptyDisk = new QRadioButton(tr2("Use an empty disk", "تثبيت على قرص فارغ"));
    emptyDisk->setObjectName("installEmpty");
    emptyDisk->setChecked(true);
    disks->addWidget(emptyDisk);
    auto erase = new QRadioButton(tr2("Erase the entire internal disk and install DanaOS",
                                      "مسح القرص الداخلي بالكامل وتثبيت دانة"));
    erase->setObjectName("eraseDisk");
    disks->addWidget(erase);
    auto alongside =
        new QRadioButton(tr2("Install alongside an existing system", "التثبيت بجانب نظام موجود"));
    alongside->setObjectName("installAlongside");
    choice->addWidget(alongside);
    choice->addStretch();
    auto reserve = new QSpinBox;
    reserve->setRange(16, 65536);
    reserve->setValue(20);
    reserve->setSuffix(" GiB");
    reserve->setObjectName("reserveGiB");
    reserve->setLayoutDirection(Qt::LeftToRight);
    auto minimum = label(tr2("Minimum for DanaOS", "الحد الأدنى لدانة"));
    minimum->setBuddy(reserve);
    reserve->hide();
    minimum->hide();
    choice->addWidget(minimum);
    choice->addWidget(reserve);
    disks->addLayout(choice);
    auto diskHint = label("");
    diskHint->setWordWrap(true);
    disks->addWidget(diskHint);
    auto list = new QListWidget;
    list->setObjectName("installTargets");
    list->setSpacing(4);
    list->setAlternatingRowColors(true);
    disks->addWidget(list, 1);
    auto recovery = std::make_shared<QString>();
    auto storage = page();
    auto state = label(secureBootText());
    state->setObjectName("secureBootState");
    storage->addWidget(state);
    auto manual = new QCheckBox(tr2("Manual partitioning · GPT and LVM", "تقسيم يدوي · GPT وLVM"));
    manual->setObjectName("manualLayout");
    storage->addWidget(manual);
    auto custom = new QWidget;
    auto sizes = new QGridLayout(custom);
    sizes->setContentsMargins(0, 0, 0, 0);
    auto number = [=](int i, QString id, QString text, int min, int max, int value) {
        auto spin = new QSpinBox;
        spin->setObjectName(id);
        spin->setRange(min, max);
        spin->setValue(value);
        spin->setSuffix(i < 2 ? " MiB" : " GiB");
        spin->setLayoutDirection(Qt::LeftToRight);
        spin->setAccessibleName(text);
        sizes->addWidget(label(text), i / 2, 2 * (i % 2));
        sizes->addWidget(spin, i / 2, 2 * (i % 2) + 1);
        return spin;
    };
    auto esp = number(0, "espMiB", "EFI", 512, 2048, 512);
    auto boot = number(1, "bootMiB", tr2("Boot", "الإقلاع"), 1024, 4096, 1536);
    auto root = number(2, "rootGiB", tr2("System", "النظام"), 10, 65536, 10);
    auto home = number(3, "homeGiB", tr2("Home", "المستخدمون"), 0, 65536, 0);
    auto swap = number(4, "swapGiB", tr2("Swap", "التبديل"), 0, 256, 0);
    auto left = label("");
    sizes->addWidget(left, 2, 2, 1, 2);
    storage->addWidget(custom);
    custom->hide();
    auto note = label("");
    storage->addWidget(note);
    auto encrypt = new QCheckBox(
        tr2("Encrypt system and user data with LUKS2", "تشفير النظام وبيانات المستخدم باستخدام LUKS2"));
    encrypt->setObjectName("useLuks");
    storage->addWidget(encrypt);
    auto keys = new QWidget;
    auto keygrid = new QFormLayout(keys);
    keygrid->setContentsMargins(0, 0, 0, 0);
    auto phrase = field("diskSecret", true), repeat = field("diskRepeat", true);
    for (auto edit : {phrase, repeat}) {
        edit->setMaxLength(128);
        edit->setLayoutDirection(Qt::LeftToRight);
    }
    keygrid->addRow(tr2("Disk passphrase", "عبارة مرور القرص"), phrase);
    keygrid->addRow(tr2("Repeat passphrase", "تأكيد العبارة"), repeat);
    keygrid->addRow(
        label(tr2("Use 12–128 printable English keyboard characters. Keep it separate from the login "
                  "password. Save the recovery key next. Boot files stay unencrypted.",
                  "استخدم 12 إلى 128 محرفًا من لوحة المفاتيح الإنجليزية تختلف عن كلمة مرور الحساب. "
                  "احفظ مفتاح الاسترداد في الخطوة التالية. تبقى ملفات الإقلاع دون تشفير.")));
    storage->addWidget(keys);
    keys->hide();
    storage->addStretch();
    auto freeMiB = [=]() -> qint64 {
        if (!list->currentItem())
            return -1;
        auto bytes = list->currentItem()->data(Qt::UserRole).toJsonObject()["size"].toInteger();
        return bytes / (1024 * 1024) - esp->value() - boot->value() - 128 -
               1024LL * (root->value() + home->value() + swap->value());
    };
    auto storageValid = [=] {
        return (!manual->isChecked() || freeMiB() >= 0) &&
               (!encrypt->isChecked() ||
                (phrase->text() == repeat->text() &&
                 QRegularExpression("^[ -~]{12,128}$").match(phrase->text()).hasMatch()));
    };
    auto details = page();
    details->addWidget(
        label(tr2("Create the administrator you will use to sign in. No files or accounts are copied "
                  "from this session.",
                  "أنشئ حساب المسؤول لتسجيل الدخول. لن تُنقل حسابات هذه الجلسة أو ملفاتها.")));
    auto grid = new QFormLayout;
    grid->setVerticalSpacing(12);
    auto user = field("installUser"), password = field("installSecret", true),
         again = field("installRepeat", true);
    user->setMaxLength(31);
    grid->addRow(tr2("Username", "اسم المستخدم"), user);
    grid->addRow(tr2("Password", "كلمة المرور"), password);
    grid->addRow(tr2("Confirm password", "تأكيد كلمة المرور"), again);
    details->addLayout(grid);
    details->addWidget(label(rules()));
    auto language = new QComboBox;
    language->setObjectName("installLanguage");
    language->addItems({"English", "العربية"});
    language->setCurrentIndex(int(rtl()));
    grid->addRow(tr2("System and boot language", "لغة النظام والإقلاع"), language);
    const auto hostZone = QString::fromUtf8(QTimeZone::systemTimeZoneId());
    auto zone = timeZoneSelector(rtl() ? "Asia/Riyadh" : hostZone);
    grid->addRow(tr2("Time zone", "المنطقة الزمنية"), zone);
    QObject::connect(zone, &QComboBox::activated, zone, [zone] { zone->setProperty("chosen", true); });
    QObject::connect(language, &QComboBox::currentIndexChanged, zone, [=](int index) {
        if (!zone->property("chosen").toBool()) {
            int row = zone->findData(index ? QString("Asia/Riyadh") : hostZone);
            zone->setCurrentIndex(row < 0 ? 1 : row);
        }
    });
    details->addStretch();
    auto review = page();
    auto summary = label("");
    review->addWidget(summary);
    summary->setTextFormat(Qt::PlainText);
    auto warning = label("");
    warning->setWordWrap(true);
    review->addWidget(warning);
    auto backup = new QCheckBox(tr2("I backed up my files and approve these changes",
                                    "نسخت ملفاتي احتياطيًا وأوافق على هذه التغييرات"));
    backup->setObjectName("backupConfirmed");
    review->addWidget(backup);
    auto prompt = label("");
    review->addWidget(prompt);
    auto confirm = field("installDiskName");
    confirm->setLayoutDirection(Qt::LeftToRight);
    prompt->setTextFormat(Qt::PlainText);
    review->addWidget(confirm);
    review->addStretch();
    auto progress = page();
    auto spinner = new QProgressBar;
    spinner->setRange(0, 0);
    progress->addStretch();
    progress->addWidget(spinner);
    auto result = label("");
    progress->addWidget(result);
    progress->addStretch();
    auto status = label("");
    status->setObjectName("installStatus");
    body->addWidget(status);
    auto actions = new QHBoxLayout;
    body->addLayout(actions);
    auto scan = new QPushButton(tr2("Rescan", "إعادة الفحص"));
    auto back = new QPushButton(tr2("Back", "رجوع"));
    auto next = new QPushButton(tr2("Continue", "متابعة"));
    auto install = new QPushButton(tr2("Install DanaOS", "تثبيت دانة"));
    install->setObjectName("installConfirm");
    install->setEnabled(false);
    install->setStyleSheet(
        "QPushButton:enabled{background:#106fdd;color:white;border-radius:14px;padding:7px 24px}");
    auto editor = partitionEditor(w, status, scan);
    actions->addWidget(scan);
    actions->addWidget(editor);
    actions->addStretch();
    actions->addWidget(back);
    actions->addWidget(next);
    actions->addWidget(install);
    auto selected = [=] {
        return list->currentItem() ? list->currentItem()->data(Qt::UserRole).toJsonObject()
                                   : QJsonObject{};
    };
    auto refresh = [=] {
        int index = stack->currentIndex();
        headline->setText(QStringList{
            tr2("Choose a disk", "اختيار القرص"), tr2("Storage and security", "التخزين والأمان"),
            tr2("Your account", "حسابك"), tr2("Review installation", "مراجعة التثبيت"),
            tr2("Installing DanaOS", "جارٍ تثبيت دانة")}
                              .at(index));
        count->setText(index < 4 ? QString("%1 / 4").arg(index + 1) : "");
        line->setValue(qMin(index + 1, 4));
        scan->setVisible(!index);
        editor->setVisible(!index && liveSession());
        editor->setEnabled(scan->isEnabled());
        diskHint->setStyleSheet(erase->isChecked() ? "font-weight:600;color:#d84538" : "");
        diskHint->setText(
            erase->isChecked() ? tr2("All partitions and files on the selected disk will be deleted, "
                                     "including encrypted systems. Back up first.",
                                     "ستُحذف كل الأقسام والملفات على القرص المحدد، بما فيها الأنظمة "
                                     "المشفّرة. احفظ نسخة احتياطية أولًا.")
            : alongside->isChecked()
                ? tr2("UEFI and GPT only. Free space at the end is used first. If needed, only the "
                      "last unmounted ext4 partition can shrink. Rescan after changing the size.",
                      "يتطلب UEFI وGPT. تُستخدم المساحة الفارغة في نهاية القرص أولًا. عند الحاجة يُقلّص "
                      "آخر قسم ext4 غير موصول فقط. أعد الفحص بعد تغيير الحجم.")
                : tr2("Choose an empty disk of at least 16 GiB. The entire disk is checked before "
                      "writing.",
                      "اختر قرصًا فارغًا بسعة 16 غيغابايت على الأقل. يفحص المثبّت القرص كاملًا قبل "
                      "الكتابة."));
        back->setVisible(index == 1 || index == 2 || index == 3);
        next->setVisible(index < 3);
        auto available = freeMiB();
        left->setText(available < 0 ? tr2("Insufficient space", "المساحة غير كافية")
                                    : tr2("Free · %1 MiB", "المتبقي · %1 MiB").arg(available));
        note->setText(
            manual->isChecked()
                ? tr2("Zero keeps home on the system volume or omits swap. Unused space stays free.",
                      "الصفر يضع ملفات المستخدم مع النظام أو يلغي التبديل. تُترك المساحة المتبقية "
                      "فارغة.")
                : tr2("Automatic · EFI 512 MiB, boot 1536 MiB, remaining space for the system.",
                      "تلقائي · 512 MiB لقسم EFI و1536 MiB للإقلاع وباقي المساحة للنظام."));
        bool distinct = !encrypt->isChecked() || password->text() != phrase->text();
        if (index == 2)
            status->setText(distinct ? QString()
                                     : tr2("Use a different login password.",
                                           "استخدم كلمة مرور للحساب تختلف عن عبارة القرص."));
        next->setEnabled(index == 0   ? list->currentItem() != nullptr
                         : index == 1 ? storageValid()
                                      : validUser(user->text()) &&
                                            validSecret(password->text(), again->text()) && distinct);
        install->setVisible(index == 3);
        auto d = selected();
        install->setText(d["erase"].toBool() ? tr2("Erase disk and install", "مسح القرص والتثبيت")
                                             : tr2("Install DanaOS", "تثبيت دانة"));
        install->setEnabled(index == 3 && storageValid() && !d.isEmpty() &&
                            (!encrypt->isChecked() || !recovery->isEmpty()) &&
                            ((!d.contains("reserve") && !d["erase"].toBool()) || backup->isChecked()) &&
                            d.value("confirm").toString(d.value("name").toString()) == confirm->text());
    };
    auto navigate = [=](int index) {
        status->clear();
        confirm->clear();
        stack->setCurrentIndex(index);
        refresh();
        if (index == 2)
            user->setFocus();
        if (index == 3)
            confirm->setFocus();
    };
    QObject::connect(backup, &QCheckBox::toggled, w, refresh);
    for (auto edit : {phrase, repeat})
        QObject::connect(edit, &QLineEdit::textChanged, w, [=] { recovery->clear(); });
    for (auto input : {user, password, again, confirm, phrase, repeat})
        QObject::connect(input, &QLineEdit::textChanged, w, refresh);
    for (auto spin : {esp, boot, root, home, swap})
        QObject::connect(spin, &QSpinBox::valueChanged, w, refresh);
    QObject::connect(manual, &QCheckBox::toggled, w, [=](bool enabled) {
        custom->setVisible(enabled);
        refresh();
    });
    QObject::connect(encrypt, &QCheckBox::toggled, w, [=](bool enabled) {
        keys->setVisible(enabled);
        if (!enabled) {
            phrase->clear();
            repeat->clear();
        } else
            phrase->setFocus();
        refresh();
    });
    QObject::connect(list, &QListWidget::currentRowChanged, w, [=] {
        recovery->clear();
        refresh();
    });
    QObject::connect(back, &QPushButton::clicked, w, [=] { navigate(stack->currentIndex() - 1); });
    QObject::connect(next, &QPushButton::clicked, w, [=] {
        if (!list->currentItem())
            return;
        if (stack->currentIndex() == 1 && encrypt->isChecked() && recovery->isEmpty()) {
            *recovery = recoveryDialog(w);
            if (recovery->isEmpty())
                return;
        }
        if (stack->currentIndex() < 2) {
            navigate(stack->currentIndex() + 1);
            return;
        }
        const auto disk = list->currentItem()->data(Qt::UserRole).toJsonObject();
        auto sizes = manual->isChecked()
                         ? tr2("EFI %1 MiB · Boot %2 MiB · System %3 GiB · Home %4 GiB · Swap %5 GiB",
                               "EFI %1 MiB · الإقلاع %2 MiB · النظام %3 GiB · المستخدمون %4 GiB · "
                               "التبديل %5 GiB")
                               .arg(esp->value())
                               .arg(boot->value())
                               .arg(root->value())
                               .arg(home->value())
                               .arg(swap->value())
                         : tr2("Automatic partitioning", "تقسيم تلقائي");
        summary->setText(list->currentItem()->text() + "\n" + tr2("Administrator", "المسؤول") + "    " +
                         user->text() + "    ·    " + language->currentText() + " · " + zone->currentData().toString() + "\n" + sizes + "\n" +
                         (encrypt->isChecked() ? tr2("LUKS2 encryption", "تشفير LUKS2")
                                               : tr2("Unencrypted data", "البيانات غير مشفّرة")));
        const bool dual = disk.contains("reserve");
        const bool replace = disk["erase"].toBool();
        backup->setVisible(dual || replace);
        backup->setText(
            replace ? tr2("I backed up my files and approve deleting all partitions on this disk",
                          "نسخت ملفاتي احتياطيًا وأوافق على حذف جميع أقسام هذا القرص")
                    : tr2("I backed up my files and approve these changes",
                          "نسخت ملفاتي احتياطيًا وأوافق على هذه التغييرات"));
        warning->setStyleSheet(replace ? "font-weight:600;color:#d84538" : "");
        install->setStyleSheet(replace ? "QPushButton:enabled{background:#bb2626;color:white;border-"
                                         "radius:14px;padding:7px 24px}"
                                       : "QPushButton:enabled{background:#106fdd;color:white;border-"
                                         "radius:14px;padding:7px 24px}");
        backup->setChecked(false);
        warning->setText(
            replace ? tr2("This permanently removes every partition on /dev/%1. The existing system "
                          "and all files on this disk will be lost.",
                          "ستُحذف جميع أقسام القرص ‎/dev/%1‎ نهائيًا، وستفقد النظام الحالي وكل "
                          "الملفات على هذا القرص.")
                          .arg(disk["name"].toString())
            : dual
                ? tr2("DanaOS adds its own EFI partition and becomes the first boot option. Keep power "
                      "connected. Resizing can cause data loss. Keep any existing recovery keys.",
                      "تضيف دانة قسم إقلاع مستقلًا وتصبح الخيار الأول. أبقِ الجهاز متصلًا بالطاقة. قد "
                      "يتسبب التقليص بفقدان البيانات. احتفظ بمفاتيح استرداد النظام السابق.")
                : tr2("The empty disk will receive a GPT partition table and signed UEFI boot files.",
                      "سيُجهّز القرص الفارغ بجدول GPT وملفات إقلاع UEFI موقّعة."));
        prompt->setText(tr2("To confirm, type ", "للتأكيد اكتب ") + QChar(0x2066) +
                        disk.value("confirm").toString(disk["name"].toString()) + QChar(0x2069));
        navigate(3);
    });
    QObject::connect(install, &QPushButton::clicked, w, [=] {
        if (!list->currentItem() || !install->isEnabled())
            return;
        auto disk = list->currentItem()->data(Qt::UserRole).toJsonObject();
        QJsonObject layout;
        if (manual->isChecked())
            layout = {{"manual", true},        {"esp", esp->value()},   {"boot", boot->value()},
                      {"root", root->value()}, {"home", home->value()}, {"swap", swap->value()}};
        QJsonObject form{{"layout", layout},
                         {"recovery", *recovery},
                         {"passphrase", encrypt->isChecked() ? phrase->text() : QString("")},
                         {"token", disk["token"].toString()},
                         {"user", user->text()},
                         {"password", password->text()},
                         {"confirm", confirm->text()},
                         {"timezone", zone->currentData().toString()},
                         {"arabic", bool(language->currentIndex())}};
        if (disk["erase"].toBool()) {
            form.insert("erase", true);
            form.insert("backedUp", backup->isChecked());
        }
        if (disk.contains("reserve")) {
            form.insert("reserve", disk.value("reserve"));
            form.insert("backedUp", backup->isChecked());
        }
        auto payload = QJsonDocument(form).toJson(QJsonDocument::Compact);
        recovery->clear();
        password->clear();
        again->clear();
        navigate(4);
        phrase->clear();
        repeat->clear();
        w->guard = [] { return false; };
        authorized(w, status, {"install"}, payload, [=](bool ok, QByteArray) {
            w->guard = {};
            spinner->hide();
            headline->setText(ok ? tr2("DanaOS is installed", "اكتمل تثبيت دانة")
                                 : tr2("Installation stopped", "توقّف التثبيت"));
            if (ok)
                status->clear();
            result->setText(
                ok ? tr2("Shut down, remove the installation medium and start the computer to sign in.",
                         "أوقف تشغيل الجهاز، وأزل وسيط التثبيت، ثم شغّله لتسجيل الدخول.")
                   : tr2("Check the disk and start the installer again. A partially written disk may "
                         "require manual recovery.",
                         "تحقق من القرص وأعد بدء المثبّت. قد يحتاج القرص المكتوب جزئيًا إلى استعادة "
                         "يدوية."));
            push(actions, tr2("Close", "إغلاق"), [w] { w->close(); });
        });
        payload.fill(0);
    });
    for (auto mode : {emptyDisk, erase, alongside}) {
        mode->setEnabled(liveSession());
        QObject::connect(mode, &QRadioButton::toggled, w, [=](bool enabled) {
            if (!enabled)
                return;
            reserve->setVisible(mode == alongside);
            minimum->setVisible(mode == alongside);
            scan->click();
        });
    }
    QObject::connect(reserve, &QSpinBox::valueChanged, w, [=] {
        list->clear();
        status->setText(tr2("Rescan to review the new sizes.", "أعد الفحص لمراجعة الأحجام الجديدة."));
        refresh();
    });
    QObject::connect(scan, &QPushButton::clicked, w, [=] {
        list->clear();
        scan->setEnabled(false);
        for (auto mode : {emptyDisk, erase, alongside})
            mode->setEnabled(false);
        reserve->setEnabled(false);
        refresh();
        auto result = [=](bool ok, QByteArray out) {
            for (auto mode : {emptyDisk, erase, alongside})
                mode->setEnabled(true);
            reserve->setEnabled(true);
            scan->setEnabled(true);
            for (auto value : QJsonDocument::fromJson(out).array()) {
                auto disk = value.toObject();
                auto item =
                    new QListWidgetItem(QString("%1    ·    %2 GiB    ·    /dev/%3\n%4")
                                            .arg(disk["model"].toString())
                                            .arg(disk["size"].toDouble() / 1073741824., 0, 'f', 1)
                                            .arg(disk["name"].toString(), disk["serial"].toString()),
                                        list);
                if (disk.contains("reserve")) {
                    QString change =
                        disk["shrink"].toString().isEmpty()
                            ? tr2("Use free space without shrinking",
                                  "استخدام المساحة الفارغة دون تقليص")
                            : tr2("Shrink %1 from %2 to %3 MiB", "تقليص %1 من %2 إلى %3 MiB")
                                  .arg(disk["shrink"].toString())
                                  .arg(disk["oldMiB"].toInt())
                                  .arg(disk["keepMiB"].toInt());
                    item->setText(QString("/dev/%1  ·  %2  ·  %3  ·  %4 GiB\n%5")
                                      .arg(disk["name"].toString(), disk["serial"].toString(),
                                           disk["previous"].toString())
                                      .arg(disk["size"].toDouble() / 1073741824., 0, 'f', 1)
                                      .arg(change));
                }
                if (disk["erase"].toBool()) {
                    item->setText(
                        item->text() +
                        tr2("  ·  %1 partitions", "  ·  عدد الأقسام %1")
                            .arg(disk["partitions"].toInt()) +
                        (disk["encrypted"].toBool() ? tr2("  ·  Encrypted", "  ·  مشفّر") : QString()));
                }
                item->setSizeHint({0, 64});
                item->setData(Qt::UserRole, disk);
            }
            if (ok)
                status->setText(
                    list->count() ? QString()
                    : erase->isChecked()
                        ? tr2("No idle internal disk. Unmount partitions and close any unlocked "
                              "drives.",
                              "لا يوجد قرص داخلي متاح. افصل الأقسام وأغلق وحدات التشفير المفتوحة أولًا.")
                    : alongside->isChecked()
                        ? tr2("No eligible disk. Check the free space, EFI loader and mounted volumes.",
                              "لا يوجد قرص مناسب. تحقق من المساحة ومحمّل الإقلاع والأقسام الموصولة.")
                        : tr2("No empty disk. To replace an existing system, select Erase above.",
                              "لا يوجد قرص فارغ. لاستبدال نظام موجود اختر مسح القرص بالأعلى."));
            refresh();
        };
        if (alongside->isChecked())
            authorized(w, status, {"alongside", QString::number(reserve->value())}, {}, result);
        else
            task(w, status, admin,
                 erase->isChecked() ? QStringList{"targets", "erase"} : QStringList{"targets"}, {},
                 result);
    });
    refresh();
    if (liveSession())
        scan->click();
    else {
        scan->setEnabled(false);
        status->setText(
            tr2("Boot from the live image to install DanaOS.", "أقلع من الصورة الحية لتثبيت دانة."));
    }
    return w;
}
void firmwareCheck(Frame *w, QLabel *status, QPlainTextEdit *report, QPushButton *start) {
    start->setEnabled(false);
    task(w, status, admin, {"diagnose"}, {}, [=](bool ok, QByteArray out) {
        start->setEnabled(true);
        if (!ok)
            return;
        auto info = QJsonDocument::fromJson(out).object();
        if (!info.contains("missing")) {
            status->setText(tr2("Hardware check failed.", "تعذّر فحص الأجهزة."));
            return;
        }
        QStringList missing, unbound;
        for (auto item : info["missing"].toArray())
            missing << item.toString();
        for (auto item : info["devices"].toArray()) {
            auto obj = item.toObject();
            if (obj["driver"].toString().isEmpty())
                unbound << obj["id"].toString();
        }
        if (!unbound.isEmpty())
            report->appendPlainText(tr2("Without a driver  ", "أجهزة بلا تعريف  ") + unbound.join(", "));
        status->setText(missing.isEmpty()
            ? tr2("No missing packages found for recognized devices.",
                  "لم يُظهر الفحص حزمًا ناقصة للأجهزة المعروفة.")
            : tr2("Missing firmware packages", "حزم الأجهزة الناقصة"));
        if (missing.isEmpty())
            return;
        report->appendPlainText(missing.join("\n"));
        if (QMessageBox::question(w, tr2("Device firmware", "حزم الأجهزة"),
                tr2("Download and install these packages from Debian? Restart afterwards.",
                    "هل تود تنزيل هذه الحزم من دبيان وتثبيتها؟ أعد التشغيل بعدها.") +
                    "\n\n" + missing.join("\n"),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        start->setEnabled(false);
        authorized(w, status, {"firmware",info["token"].toString()}, {}, [=](bool done, QByteArray) {
            start->setEnabled(true);
            if (done)
                status->setText(tr2("Firmware installed. Restart your computer.",
                                    "ثُبّتت حزم الأجهزة. أعد تشغيل الكمبيوتر."));
        });
    });
}

void updatePanel(Frame *w, QBoxLayout *box) {
    if (liveSession())
        box->addWidget(
            label(tr2("Live session updates are temporary. They do not change the installation image.",
                      "تحديثات الجلسة الحية مؤقتة ولا تغيّر صورة التثبيت.")));
    auto status = label("");
    status->setObjectName("updateStatus");
    auto packages = new QPlainTextEdit;
    packages->setObjectName("reviewUpdates");
    packages->setReadOnly(true);
    packages->setFixedHeight(130);
    packages->setFrameShape(QFrame::NoFrame);
    packages->setPlaceholderText(tr2("No updates checked yet.", "لم يُجرَ الفحص بعد."));
    auto online = new QPushButton(tr2("Check for Updates", "البحث عن تحديثات"));
    auto offline = new QPushButton(tr2("Local index", "الفهرس المحلي"));
    auto apply = new QPushButton(tr2("Install Updates…", "تثبيت التحديثات…"));
    online->setObjectName("checkOnline");
    apply->setObjectName("applyUpgrade");
    apply->setEnabled(false);
    auto danaRow = new QHBoxLayout;
    auto dana = new QPushButton(tr2("Update DanaOS…", "تحديث دانة…"));
    auto restore = new QPushButton(tr2("Restore Previous Version…", "استرداد الإصدار السابق…"));
    auto automatic = new QCheckBox(tr2("Update DanaOS daily on AC power", "تحديث دانة يوميًا عند توصيل الشاحن"));
    dana->setObjectName("danaUpdate");
    restore->setObjectName("danaRestore");
    automatic->setObjectName("danaAutomatic");
    automatic->setVisible(!liveSession());
    auto checkpoint = label("");
    checkpoint->setObjectName("danaCheckpoint");
    auto refreshState = [=] {
        const auto read = [](QString path) {
            QFile f(path);
            return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.read(80)).trimmed() : QString();
        };
        auto version = read("/usr/share/doc/dana-apps/build-version");
        auto prev = read("/var/lib/dana-updates/previous");
        auto pending = read("/var/lib/dana-updates/pending");
        auto suffix = !pending.isEmpty()
            ? tr2("Interrupted update. Restore %1.", "انقطع التحديث. استرد الإصدار %1.").arg(pending)
            : prev.isEmpty()
            ? tr2("A restore point is saved before updating.", "تُحفظ نقطة استرداد قبل التحديث.")
            : tr2("Restore point  %1", "نقطة الاسترداد  %1").arg(prev);
        checkpoint->setText(tr2("DanaOS  ", "دانة  ") + version + "\n" + suffix);
        restore->setEnabled(!pending.isEmpty() || !prev.isEmpty());
        dana->setEnabled(pending.isEmpty());
        online->setEnabled(pending.isEmpty());
        automatic->setChecked(QFileInfo::exists("/etc/systemd/system/timers.target.wants/dana-update.timer"));
    };
    danaRow->addWidget(dana);
    danaRow->addWidget(restore);
    box->addWidget(checkpoint);
    box->addLayout(danaRow);
    box->addWidget(automatic);
    box->addWidget(status);
    box->addWidget(label(tr2("Debian updates", "تحديثات دبيان")));
    refreshState();
    auto row = new QHBoxLayout;
    box->addLayout(row);
    for (auto b : {online, offline, apply})
        row->addWidget(b);
    box->addWidget(packages);
    auto busy = [=](bool value) {
        dana->setEnabled(!value);
        restore->setEnabled(!value);
        automatic->setEnabled(!value);
        online->setEnabled(!value);
        offline->setEnabled(!value);
        apply->setEnabled(false);
        if (value)
            w->guard = [] { return false; };
        else
            w->guard = {};
        if (!value)
            refreshState();
    };
    auto runDana = [=](QString mode) {
        busy(true);
        authorized(w, status, {mode}, {}, [=](bool ok, QByteArray out) {
            busy(false);
            if (!ok)
                return;
            const auto text = out.contains("@current")
                ? tr2("DanaOS is up to date.", "تستخدم أحدث إصدار متاح لدانة.")
                : mode == "auto-on" ? tr2("Daily updates enabled.", "فُعّلت التحديثات اليومية.")
                : mode == "auto-off" ? tr2("Daily updates disabled.", "أُوقفت التحديثات اليومية.")
                : mode == "restore" ? tr2("Restored. Restart when ready.", "اكتمل الاسترداد. أعد التشغيل عند الاستعداد.")
                : tr2("DanaOS updated. Restart when ready.", "اكتمل تحديث دانة. أعد التشغيل عند الاستعداد.");
            status->setText(text);
        });
    };
    QObject::connect(automatic, &QCheckBox::clicked, w, [=](bool checked) {
        runDana(checked ? "auto-on" : "auto-off");
    });
    QObject::connect(dana, &QPushButton::clicked, w, [=] {
        if (QMessageBox::question(w, dana->text(),
                tr2("Save your work. Install the latest signed DanaOS desktop packages?",
                    "احفظ عملك. هل تود تثبيت آخر حزم سطح مكتب دانة الموقّعة؟"),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes)
            runDana("dana-update");
    });
    QObject::connect(restore, &QPushButton::clicked, w, [=] {
        if (QMessageBox::question(w, restore->text(),
                tr2("Restore the saved DanaOS packages? Your documents and Debian packages stay unchanged.",
                    "هل تود استرداد حزم دانة المحفوظة؟ تبقى مستنداتك وحزم دبيان دون تغيير."),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes)
            runDana("restore");
    });
    auto check = [=](bool network) {
        busy(true);
        packages->clear();
        packages->setPlaceholderText({});
        apply->setProperty("token", QString());
        Result result = [=](bool ok, QByteArray out) {
            busy(false);
            if (!ok) {
                packages->setPlainText(QString::fromUtf8(out.right(900)));
                return;
            }
            auto obj = QJsonDocument::fromJson(out.trimmed().split('\n').last()).object();
            if (!obj.contains("items")) {
                status->setText(tr2("Unable to read the update list.", "تعذّرت قراءة قائمة التحديثات."));
                return;
            }
            for (auto item : obj["items"].toArray())
                packages->appendPlainText(item.toString());
            auto n = obj["count"].toInt();
            status->setText(
                n == 1    ? tr2("One package available", "تتوفر حزمة واحدة")
                : n       ? tr2("%1 packages available", "عدد الحزم المتاحة %1").arg(n)
                : network ? tr2("No system updates available.", "لا توجد تحديثات متاحة للنظام.")
                          : tr2("No updates in the local index.", "لا توجد تحديثات في الفهرس المحلي."));
            if (network && n > 0 && !obj["token"].toString().isEmpty()) {
                apply->setProperty("token", obj["token"].toString());
                apply->setEnabled(true);
            }
        };
        if (network)
            authorized(w, status, {"refresh"}, {}, result);
        else
            task(w, status, admin, {"preview"}, {}, result);
    };
    QObject::connect(online, &QPushButton::clicked, w, [=] { check(true); });
    QObject::connect(offline, &QPushButton::clicked, w, [=] { check(false); });
    QObject::connect(apply, &QPushButton::clicked, w, [=] {
        const auto token = apply->property("token").toString();
        if (token.isEmpty() ||
            QMessageBox::question(
                w, tr2("Install Updates", "تثبيت التحديثات"),
                tr2("Install the listed updates now? Save your work and keep the computer on.",
                    "هل تريد تثبيت التحديثات المعروضة الآن؟ احفظ عملك وأبقِ الجهاز قيد التشغيل."),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        busy(true);
        authorized(w, status, {"upgrade", token}, {}, [=](bool ok, QByteArray out) {
            busy(false);
            if (!ok) {
                packages->setPlainText(QString::fromUtf8(out.right(900)));
                return;
            }
            status->setText(out.contains("@restart")
                                ? tr2("Updates installed. Restart when ready.",
                                      "ثُبّتت التحديثات. أعد التشغيل عندما تكون جاهزًا.")
                                : tr2("Updates installed successfully.", "اكتمل تثبيت التحديثات."));
        });
    });
    push(box, tr2("Open Software", "فتح متجر البرامج"),
         [] { QProcess::startDetached("dana-software", {}); });
}

void accountPanel(Frame *w, QBoxLayout *box, QLabel *status, std::function<void()> reload) {
    auto dialog = [=](bool create) {
        QDialog d(w);
        d.setMinimumWidth(380);
        d.setWindowTitle(create ? tr2("Create a standard account", "إنشاء حساب عادي")
                                : tr2("Change my password", "تغيير كلمة مروري"));
        auto form = new QFormLayout(&d);
        auto first = field("identity", !create), password = field("newSecret", true),
             again = field("repeatSecret", true);
        form->addRow(create ? tr2("Username", "اسم المستخدم")
                            : tr2("Current password", "كلمة المرور الحالية"),
                     first);
        form->addRow(tr2("New password", "كلمة المرور الجديدة"), password);
        form->addRow(tr2("Confirm password", "تأكيد كلمة المرور"), again);
        form->addRow(label(create
                               ? rules()
                               : tr2("Enter your current password, then repeat the new password.",
                                     "أدخل كلمة المرور الحالية، ثم أدخل كلمة المرور الجديدة مرتين.")));
        auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        form->addRow(buttons);
        auto validate = [=] {
            bool valid = create
                             ? validUser(first->text()) && validSecret(password->text(), again->text())
                             : !first->text().isEmpty() && !password->text().isEmpty() &&
                                   password->text() == again->text();
            buttons->button(QDialogButtonBox::Ok)->setEnabled(valid);
        };
        for (auto f : {first, password, again})
            QObject::connect(f, &QLineEdit::textChanged, &d, validate);
        validate();
        QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
        if (d.exec() != QDialog::Accepted)
            return;
        Result done = [=](bool ok, QByteArray) {
            status->setText(ok ? (create ? tr2("Account created.", "أُنشئ الحساب.")
                                         : tr2("Password changed.", "تغيّرت كلمة المرور."))
                               : tr2("Request declined. Check your credentials or account policy.",
                                     "تعذّر التنفيذ. تحقق من البيانات أو سياسة الحساب."));
            if (ok && create)
                reload();
        };
        if (create) {
            auto data =
                QJsonDocument(QJsonObject{{"user", first->text()}, {"password", password->text()}})
                    .toJson(QJsonDocument::Compact);
            authorized(w, status, {"create"}, data, done);
            data.fill(0);
        } else {
            auto data =
                (first->text() + "\n" + password->text() + "\n" + again->text() + "\n").toUtf8();
            task(w, status, "/usr/bin/setsid", {"--wait", "/usr/bin/passwd"}, data, done);
            data.fill(0);
        }
    };
    push(box, tr2("Change my password…", "تغيير كلمة مروري…"), [=] {
        dialog(false);
    })->setObjectName("passwordDialog");
    push(box, tr2("Create a standard account…", "إنشاء حساب عادي…"), [=] {
        dialog(true);
    })->setObjectName("createAccount");
}
void joinHiddenNetwork(Frame *w, QLabel *status, std::function<void(bool)> done) {
    QDialog dialog(w);
    dialog.setWindowTitle(tr2("Join a hidden network", "الاتصال بشبكة مخفية"));
    dialog.setMinimumWidth(410);
    auto layout = new QVBoxLayout(&dialog);
    auto name = field("hiddenSSID");
    auto security = new QComboBox;
    security->setObjectName("hiddenSecurity");
    security->addItem(tr2("WPA / WPA2 Personal", "WPA / WPA2 شخصي"), "wpa-psk");
    security->addItem(tr2("WPA3 Personal", "WPA3 شخصي"), "sae");
    security->addItem(tr2("Open (no encryption)", "مفتوحة (بلا تشفير)"), "open");
    auto password = field("hiddenPassword", true);
    auto form = new QFormLayout;
    form->addRow(tr2("Network name", "اسم الشبكة"), name);
    form->addRow(tr2("Security", "الحماية"), security);
    form->addRow(tr2("Password", "كلمة المرور"), password);
    layout->addLayout(form);
    auto hint = label("");
    layout->addWidget(hint);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Cancel)->setText(tr2("Cancel", "إلغاء"));
    auto join = buttons->button(QDialogButtonBox::Ok);
    join->setText(tr2("Join", "اتصال"));
    layout->addWidget(buttons);
    auto validate = [=] {
        const auto code = security->currentData().toString();
        bool open = code == "open";
        password->setEnabled(!open);
        int n = password->text().toUtf8().size();
        bool validName = !name->text().isEmpty() && name->text().toUtf8().size() <= 32;
        bool validKey = open || ((code == "sae" ? n >= 1 : n >= 8) && n <= 63) ||
                        (code == "wpa-psk" &&
                         QRegularExpression("^[0-9A-Fa-f]{64}$").match(password->text()).hasMatch());
        join->setEnabled(validName && validKey);
        hint->setText(!validName  ? tr2("Enter the exact network name (up to 32 bytes).",
                                        "أدخل اسم الشبكة بالضبط (حتى ٣٢ بايت).")
                      : !validKey ? tr2("Enter the password for the selected security type.",
                                        "أدخل كلمة المرور المناسبة لنوع الحماية.")
                                  : tr2("This network will reconnect automatically.",
                                        "سيُعاد الاتصال بهذه الشبكة تلقائيًا."));
    };
    QObject::connect(name, &QLineEdit::textChanged, &dialog, validate);
    QObject::connect(password, &QLineEdit::textChanged, &dialog, validate);
    QObject::connect(security, &QComboBox::currentIndexChanged, &dialog, [=] {
        password->clear();
        validate();
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    validate();
    if (dialog.exec() != QDialog::Accepted || !join->isEnabled())
        return done(false);
    QJsonObject data{{"name", name->text()},
                     {"security", security->currentData().toString()},
                     {"password", password->text()}};
    password->clear();
    task(w, status, "/usr/libexec/danaos/dana-hidden-wifi", {},
         QJsonDocument(data).toJson(QJsonDocument::Compact), [=](bool ok, QByteArray result) {
             if (!ok)
                 status->setText(
                     result.contains("!hidden5")
                         ? tr2("Connected. Enable automatic connection in the network profile.",
                               "تم الاتصال. فعّل الاتصال التلقائي من ملف الشبكة.")
                     : result.contains("!hidden6")
                         ? tr2("Check saved connections before retrying.",
                               "تحقق من الاتصالات المحفوظة قبل إعادة المحاولة.")
                         : tr2("Could not connect. Check the name, security and password.",
                               "تعذّر الاتصال. تحقق من الاسم والحماية وكلمة المرور."));
             done(ok);
         });
}
void joinAccessPoint(Frame *w, QString addr, QString security, QString name, QLabel *status,
                     std::function<void(bool)> done) {
    if (!QRegularExpression("^(?:[A-Fa-f0-9]{2}:){5}[A-Fa-f0-9]{2}$").match(addr).hasMatch())
        return done(false);
    if (security.contains("802.1X") || security.contains("WEP")) {
        status->setText(tr2("Configure enterprise or legacy Wi-Fi with NetworkManager.",
                            "اضبط شبكات المؤسسات والشبكات القديمة عبر مدير الشبكات."));
        return done(false);
    }
    QByteArray input;
    if (!security.isEmpty() && security != "--" && security != "OWE") {
        bool accepted = false;
        auto value = QInputDialog::getText(w, tr2("Wi-Fi", "واي فاي"),
                                           tr2("Password for ", "كلمة مرور الشبكة ") + name,
                                           QLineEdit::Password, {}, &accepted);
        if (!accepted)
            return done(false);
        if (value.isEmpty() || value.contains('\n') || value.contains('\r')) {
            value.fill(QChar(0));
            status->setText(tr2("Enter a valid password.", "أدخل كلمة مرور صالحة."));
            return done(false);
        }
        input = value.toUtf8() + "\n";
        value.fill(QChar(0));
    }
    task(w, status, "/usr/bin/nmcli", {"--ask", "--wait", "70", "device", "wifi", "connect", addr},
         input, [=](bool ok, QByteArray) {
             if (!ok)
                 status->setText(tr2("Unable to connect. Check the password and network.",
                                     "تعذّر الاتصال. تحقق من كلمة المرور والشبكة."));
             done(ok);
         });
    input.fill(0);
}
void connectionsPanel(Frame *w, QBoxLayout *box) {
    auto list = w->findChild<QComboBox *>("networkProfiles");
    auto status = label("");
    auto details = new QPlainTextEdit;
    details->setObjectName("connectionDetails");
    details->setReadOnly(true);
    details->setLayoutDirection(Qt::LeftToRight);
    details->setFixedHeight(130);
    details->setFrameShape(QFrame::NoFrame);
    details->hide();
    auto display = push(box, tr2("Connection details…", "تفاصيل الاتصال…"), [=] {
        auto id = list->currentData().toString();
        if (QUuid(id).isNull())
            return;
        run(w, "nmcli",
            {"-f",
             "connection.type,ipv4.method,ipv6.method,IP4.ADDRESS,IP4.GATEWAY,IP4.DNS,IP6.ADDRESS,IP6."
             "DNS",
             "connection", "show", "uuid", id},
            status, [=](bool ok, QString text) {
                status->clear();
                if (list->currentData().toString() != id)
                    return;
                details->setPlainText(
                    ok ? text : tr2("Connection details unavailable.", "تفاصيل الاتصال غير متاحة."));
                details->show();
            });
    });
    display->setObjectName("manageConnections");
    display->setEnabled(false);
    QObject::connect(list, &QComboBox::currentIndexChanged, w, [=](int index) {
        details->hide();
        status->clear();
        display->setEnabled(index >= 0);
    });
    box->addWidget(status);
    box->addWidget(details);
}
void bluetoothPanel(Frame *w, QBoxLayout *box) {
    auto list = new QComboBox;
    list->setAccessibleName(tr2("Nearby devices", "الأجهزة القريبة"));
    box->addWidget(list);
    auto status = label("");
    auto row = new QHBoxLayout;
    box->addLayout(row);
    box->addWidget(status);
    auto scan = new QPushButton(tr2("Scan", "بحث"));
    scan->setObjectName("scanBluetooth");
    row->addWidget(scan);
    QObject::connect(scan, &QPushButton::clicked, w, [=] {
        scan->setEnabled(false);
        list->clear();
        run(w, "bluetoothctl", {"--timeout", "6", "scan", "on"}, status, [=](bool, QString) {
            run(w, "bluetoothctl", {"devices"}, status, [=](bool ok, QString text) {
                scan->setEnabled(true);
                QRegularExpression device(R"(Device ((?:[0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}) (.+))");
                for (auto line : text.split('\n')) {
                    auto m = device.match(line);
                    if (m.hasMatch())
                        list->addItem(m.captured(2) + "   " + m.captured(1), m.captured(1).toUpper());
                }
                status->setText(ok ? (list->count() ? tr2("Select a device.", "اختر جهازًا.")
                                                    : tr2("No devices found.", "لم يُعثر على أجهزة."))
                                   : tr2("Bluetooth unavailable.", "البلوتوث غير متاح."));
            });
        });
    });
    auto pair = new QPushButton(tr2("Pair…", "اقتران…"));
    pair->setObjectName("pairDevice");
    row->addWidget(pair);
    QObject::connect(pair, &QPushButton::clicked, w, [=] {
        if (list->currentIndex() < 0)
            return;
        auto address = list->currentData().toString();
        auto title = tr2("Pair device", "اقتران جهاز");
        auto p = new QProcess(w);
        pair->setEnabled(false);
        list->setEnabled(false);
        scan->setEnabled(false);
        status->setText(tr2("Pairing…", "جارٍ الاقتران…"));
        QObject::connect(p, &QProcess::readyReadStandardOutput, w, [=] {
            while (p->canReadLine()) {
                auto line = QString::fromUtf8(p->readLine()).trimmed();
                if (line.startsWith("display ")) {
                    status->setText(tr2("Enter on the other device: ", "أدخل في الجهاز الآخر ") +
                                    line.mid(8));
                    continue;
                }
                bool accept = false;
                QString reply;
                if (line.startsWith("confirm")) {
                    auto message = line == "confirm" ? tr2("Allow pairing?", "السماح بالاقتران؟")
                                                     : tr2("Do the codes match?", "هل يتطابق الرمزان؟");
                    accept =
                        QMessageBox::question(w, title, message + "\n" + address + "\n" + line.mid(8),
                                              QMessageBox::Yes | QMessageBox::Cancel,
                                              QMessageBox::Cancel) == QMessageBox::Yes;
                    reply = "yes";
                } else if (line == "pin" || line == "number") {
                    reply = QInputDialog::getText(w, title,
                                                  tr2("Pairing code", "رمز الاقتران") + "\n" + address,
                                                  QLineEdit::Password, {}, &accept);
                }
                if (p->state() == QProcess::Running)
                    p->write(accept ? reply.toUtf8() + "\n" : QByteArray("\n"));
            }
        });
        auto finished = [=](bool ok) {
            pair->setEnabled(list->currentIndex() >= 0);
            list->setEnabled(true);
            scan->setEnabled(true);
            if (ok) {
                if (auto refresh = w->findChild<QToolButton *>("pairedDevicesRefresh"))
                    refresh->click();
            }
            status->setText(ok ? tr2("Paired.", "تم الاقتران.")
                               : tr2("Pairing failed or cancelled.", "تعذّر الاقتران أو أُلغي."));
            p->deleteLater();
        };
        QObject::connect(p, &QProcess::finished, w, [=](int code, QProcess::ExitStatus exit) {
            finished(code == 0 && exit == QProcess::NormalExit);
        });
        QObject::connect(p, &QProcess::errorOccurred, w, [=](auto e) {
            if (e == QProcess::FailedToStart)
                finished(false);
        });
        p->start("/usr/libexec/danaos/dana-pair", {address});
    });
    QObject::connect(list, &QComboBox::currentIndexChanged, w,
                     [=](int i) { pair->setEnabled(i >= 0); });
    pair->setEnabled(false);
}
} // namespace DK
