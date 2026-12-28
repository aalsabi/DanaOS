#include "native.hpp"
#include "maintenance.hpp"
#include "volumecheck.hpp"
#include <linux/fs.h>
#include <atomic>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
namespace DK {
static bool nativeCheck(const QString &type) {
    return type == "nilfs2" || type == "udf";
}
Frame *disks() {
    auto w = new Frame(tr2("Disk Utility", "أداة الأقراص"), 850, 530);
    auto tree = new QTreeWidget;
    tree->setObjectName("volumes");
    tree->setIconSize({24, 24});
    tree->setStyleSheet(
        "QTreeWidget{border:1px solid rgba(135,142,158,38);border-radius:13px;padding:7px;}"
        "QTreeWidget::item{height:39px;padding:0 5px;}");
    auto summary = new QHBoxLayout;
    auto art = new QLabel;
    art->setPixmap(glyph("Disks", 160).pixmap(64, 64));
    summary->addWidget(art);
    auto title = new QLabel;
    title->setTextFormat(Qt::PlainText);
    title->setStyleSheet("font-weight:650;font-size:19px;padding:8px;");
    summary->addWidget(title, 1);
    auto capacity = new QLabel;
    capacity->setTextFormat(Qt::PlainText);
    summary->addWidget(capacity);
    w->body->addLayout(summary);
    tree->setHeaderLabels({tr2("Device", "الجهاز"), tr2("Label", "الاسم"), tr2("Format", "التهيئة"),
                           tr2("Capacity", "السعة"), tr2("Mounted at", "نقطة التركيب")});
    tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    tree->setAlternatingRowColors(true);
    auto status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    auto usage = new QProgressBar;
    usage->setVisible(false);
    auto row = new QHBoxLayout;
    auto refresh = new QPushButton(tr2("Refresh", "تحديث"));
    refresh->setObjectName("refreshVolumes");
    summary->addWidget(partitionEditor(w,status,refresh));
    auto open = new QPushButton(tr2("Open folder", "فتح المجلد"));
    auto mount = new QPushButton;
    auto check = new QPushButton(tr2("Check", "فحص"));
    auto repair = new QPushButton(tr2("Repair…", "إصلاح…"));
    check->setObjectName("checkVolume");
    repair->setObjectName("repairVolume");
    auto external = Qt::UserRole + 1, dirty = Qt::UserRole + 2, authorization = Qt::UserRole + 3;
    auto cancel = new QPushButton(tr2("Cancel", "إلغاء"));
    cancel->hide();
    row->addWidget(cancel);
    w->guard = [=] { return tree->isEnabled(); };
    row->addWidget(check);
    row->addWidget(repair);
    w->body->setContentsMargins(16, 6, 16, 16);
    w->body->setSpacing(10);
    w->body->addWidget(tree);
    w->body->addWidget(usage);
    w->body->addWidget(status);
    w->body->addLayout(row);
    row->addWidget(refresh);
    row->addStretch();
    row->addWidget(open);
    row->addWidget(mount);
    auto process = new QProcess(w);
    auto update = [=] {
        auto item = tree->currentItem();
        auto dir = item ? item->text(4) : QString();
        title->setText(item ? title->fontMetrics().elidedText(item->text(1).isEmpty() ? item->text(0)
                                                                                      : item->text(1),
                                                              Qt::ElideMiddle, 380)
                            : tr2("Devices & volumes", "الأجهزة ووحدات التخزين"));
        capacity->setText(item ? item->text(2) + "   " + item->text(3)
                               : tr2("%1 devices", "%1 أجهزة").arg(tree->topLevelItemCount()));
        const bool attached = dir.startsWith('/');
        open->setEnabled(attached);
        bool canCheck = item && item->data(0, external).toBool() && !attached && refresh->isEnabled();
        check->setEnabled(canCheck);
        // Never offer destructive btrfs check --repair on a general-purpose volume.
        repair->setEnabled(canCheck && item->text(2) != "btrfs" && item->data(0, dirty).toBool());
        check->setToolTip(item && nativeCheck(item->text(2))
                              ? tr2("Read every sector and validate filesystem structures",
                                    "قراءة جميع القطاعات وفحص بنية نظام الملفات")
                              : QString());
        mount->setText(attached ? tr2("Unmount", "فصل") : tr2("Mount", "تركيب"));
        mount->setEnabled(item && item->data(0, Qt::UserRole).toBool() &&
                          process->state() == QProcess::NotRunning &&
                          !QStandardPaths::findExecutable("udisksctl").isEmpty());
        usage->hide();
        if (!attached) {
            status->setText(tr2("Select a mounted volume to see free space.",
                                "حدد وحدة مركّبة لعرض المساحة المتاحة."));
            return;
        }
        QStorageInfo disk(dir);
        if (disk.isValid() && disk.isReady() && disk.bytesTotal() > 0) {
            usage->setValue(qRound(100.0 * (1 - double(disk.bytesFree()) / disk.bytesTotal())));
            usage->show();
            status->setText(QLocale().formattedDataSize(disk.bytesAvailable()) +
                            tr2(" available", " متاحة"));
        }
    };
    QObject::connect(tree, &QTreeWidget::itemSelectionChanged, w, update);
    QObject::connect(open, &QPushButton::clicked, w, [=] {
        if (auto i = tree->currentItem())
            QProcess::startDetached("dana-delver", {i->text(4)});
    });
    auto scan = [=] {
        auto selected = tree->currentItem();
        process->setProperty("lastPath", selected ? selected->text(0) : QString());
        process->setProperty("lastUuid", selected ? selected->data(1, Qt::UserRole) : QVariant());
        tree->clear();
        check->setEnabled(false);
        repair->setEnabled(false);
        open->setEnabled(false);
        refresh->setEnabled(false);
        mount->setEnabled(false);
        usage->hide();
        status->setText(tr2("Reading devices…", "قراءة الأجهزة…"));
        process->start("lsblk", {"--json", "--bytes", "--paths", "--output",
                                 "NAME,LABEL,FSTYPE,SIZE,MOUNTPOINT,TYPE,TRAN,RM,RO,UUID"});
    };
    // Filesystem maintenance is restricted to unmounted removable partitions.
    // UDisks rechecks the mount status, selects the helper and authorizes via Polkit.
    auto maintain = [=](bool write) {
        auto item = tree->currentItem();
        if (!item || !tree->isEnabled() || !(write ? repair : check)->isEnabled())
            return;
        QString path = item->text(0), uuid = item->data(1, Qt::UserRole).toString();
        if (write &&
            QMessageBox::warning(
                w, w->windowTitle(),
                tr2("Back up your data first. Automatically repair detected errors on ",
                    "خذ نسخة احتياطية أولًا. هل تريد إصلاح الأخطاء تلقائيًا على ") +
                    path + "?",
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        const QString service = "org.freedesktop.UDisks2";
        const QString object = "/org/freedesktop/UDisks2/block_devices/" + path.mid(5);
        auto bus = QDBusConnection::systemBus();
        QDBusInterface block(service, object, service + ".Block", bus);
        auto device = block.property("Device").toByteArray();
        if (device.endsWith(char(0)))
            device.chop(1);
        if (block.property("IdType").toString() != item->text(2) || device != path.toUtf8() ||
            block.property("IdUUID").toString() != uuid || block.property("HintSystem").toBool() ||
            block.property("ReadOnly").toBool()) {
            status->setText(tr2("Device unavailable or changed. Refresh the list.",
                                "الجهاز غير متاح أو تغيّر. حدّث القائمة."));
            return;
        }
        if (nativeCheck(item->text(2))) {
            auto stamp = write ? item->data(0, authorization).toByteArray() : QByteArray{};
            if (write && stamp.isEmpty())
                return;
            item->setData(0, authorization, QByteArray());
            item->setData(0, dirty, false);
            const auto number = block.property("DeviceNumber").toULongLong();
            const auto bytes = block.property("Size").toULongLong();
            const bool nilfs = item->text(2) == "nilfs2";
            auto stop = std::make_shared<std::atomic_bool>(false);
            auto value = std::make_shared<std::atomic_int>(0);
            auto timer = new QTimer(w);
            auto stopSlot = QObject::connect(cancel, &QPushButton::clicked, w, [=] {
                *stop = true;
                cancel->setEnabled(false);
            });
            const auto finish = [=](const QString &message) {
                QObject::disconnect(stopSlot);
                timer->stop();
                timer->deleteLater();
                cancel->hide();
                usage->hide();
                tree->setEnabled(true);
                refresh->setEnabled(true);
                update();
                status->setText(message);
            };
            tree->setEnabled(false);
            for (auto button : {check, repair, mount, refresh})
                button->setEnabled(false);
            usage->setRange(0, 100);
            usage->setValue(0);
            usage->show();
            cancel->setEnabled(true);
            cancel->setVisible(!write);
            QObject::connect(timer, &QTimer::timeout, w, [=] { usage->setValue(value->load()); });
            timer->start(150);
            status->setText(
                write ? tr2("Rechecking, repairing and verifying…", "إعادة الفحص والإصلاح والتحقق…")
                      : tr2("Reading the entire partition and checking structures…",
                            "قراءة القسم كاملًا وفحص البنية…"));
            auto call =
                QDBusMessage::createMethodCall(service, object, service + ".Block", "OpenDevice");
            call << QString(write ? "rw" : "r")
                 << QVariantMap{{"flags", int(O_EXCL | O_CLOEXEC | (write ? O_SYNC : 0))}};
            auto job = new QDBusPendingCallWatcher(bus.asyncCall(call, 120000), w);
            QObject::connect(job, &QDBusPendingCallWatcher::finished, w, [=] {
                QDBusPendingReply<QDBusUnixFileDescriptor> reply = *job;
                job->deleteLater();
                if (reply.isError()) {
                    finish(reply.error().message());
                    return;
                }
                auto fd = reply.value();
                auto watcher = new QFutureWatcher<VolumeCheck::Report>(w);
                QObject::connect(watcher, &QFutureWatcherBase::finished, w, [=] {
                    auto report = watcher->result();
                    watcher->deleteLater();
                    using enum VolumeCheck::State;
                    switch (report.state) {
                    case Clean:
                        finish(tr2("Scan complete. All sectors read. Verified %1 structures.",
                                   "اكتمل الفحص. قُرئت كل القطاعات وتحققنا من %1 بنية.")
                                   .arg(report.checked));
                        break;
                    case Repairable:
                        item->setData(0, dirty, true);
                        item->setData(0, authorization, report.stamp);
                        finish(tr2(
                            "Recoverable metadata error. Choose Repair to correct it automatically.",
                            "خطأ قابل للاستعادة. اختر «إصلاح» لتصحيحه تلقائيًا."));
                        break;
                    case Repaired:
                        finish(tr2("Repair completed and verified across the entire partition.",
                                   "اكتمل الإصلاح وتم التحقق من القسم كاملًا."));
                        break;
                    case Changed:
                        finish(tr2("Contents changed. Scan again.", "تغيّر محتوى القسم. أعد الفحص."));
                        break;
                    case Unsafe:
                        finish(tr2("Inconsistency found. Cannot repair safely.",
                                   "اكتُشف خلل لا يمكن إصلاحه بأمان."));
                        break;
                    case Cancelled:
                        finish(tr2("Scan cancelled.", "أُلغي الفحص."));
                        break;
                    case RolledBack:
                        finish(tr2("Verification failed. Original bytes restored.",
                                   "تعذّر التحقق. أُعيدت البيانات الأصلية."));
                        break;
                    case WriteError:
                        finish(tr2("Write or rollback failed. Stop using this volume.",
                                   "فشلت الكتابة أو الاستعادة. توقف عن استخدام القسم."));
                        break;
                    default:
                        finish(tr2("Scan incomplete. Read error or unsupported layout.",
                                   "الفحص غير مكتمل. خطأ قراءة أو بنية غير مدعومة."));
                    }
                });
                watcher->setFuture(QtConcurrent::run([fd, number, bytes, nilfs, stamp, stop, value] {
                    struct stat st{};
                    uint64_t size = 0;
                    int handle = fd.fileDescriptor();
                    if (!number || fstat(handle, &st) || !S_ISBLK(st.st_mode) || st.st_rdev != number ||
                        ioctl(handle, BLKGETSIZE64, &size) < 0 || size != bytes)
                        return VolumeCheck::Report{};
                    return VolumeCheck::inspect(handle, size, nilfs, stamp, [=](int percent) {
                        *value = percent;
                        return !stop->load();
                    });
                }));
            });
            return;
        }
        auto support =
            QDBusMessage::createMethodCall(service, "/org/freedesktop/UDisks2/Manager",
                                           service + ".Manager", write ? "CanRepair" : "CanCheck");
        support << item->text(2);
        const auto reply = bus.call(support, QDBus::Block, 2500);
        if (reply.signature() != "(bs)") {
            status->setText(
                tr2("Service cannot verify this filesystem.", "تعذّر التحقق من دعم نظام الملفات."));
            return;
        }
        const auto capability = reply.arguments().first().value<QDBusArgument>();
        bool available = false;
        QString helper;
        capability.beginStructure();
        capability >> available >> helper;
        capability.endStructure();
        if (!available) {
            status->setText(tr2("Missing filesystem tool: ", "أداة نظام الملفات مفقودة: ") + helper);
            return;
        }
        item->setData(0, dirty, false);
        tree->setEnabled(false);
        refresh->setEnabled(false);
        mount->setEnabled(false);
        check->setEnabled(false);
        repair->setEnabled(false);
        status->setText(write ? tr2("Repairing…", "جارٍ الإصلاح…") : tr2("Checking…", "جارٍ الفحص…"));
        auto call = QDBusMessage::createMethodCall(service, object, service + ".Filesystem",
                                                   write ? "Repair" : "Check");
        call << QVariantMap{};
        auto job = new QDBusPendingCallWatcher(bus.asyncCall(call, 3600000), w);
        QObject::connect(job, &QDBusPendingCallWatcher::finished, w, [=] {
            QDBusPendingReply<bool> reply = *job;
            job->deleteLater();
            tree->setEnabled(true);
            refresh->setEnabled(true);
            item->setData(0, dirty, !reply.isError() && !write && !reply.value());
            update();
            if (reply.isError())
                status->setText(reply.error().message());
            else if (write)
                status->setText(reply.value()
                                    ? tr2("Repair completed. Check again.", "اكتمل الإصلاح. أعد الفحص.")
                                    : tr2("Repair failed", "تعذر الإصلاح"));
            else
                status->setText(reply.value() ? tr2("Filesystem is clean", "نظام الملفات سليم")
                                              : tr2("Errors detected", "اكتشف الفحص أخطاء"));
        });
    };
    QObject::connect(check, &QPushButton::clicked, w, [=] { maintain(false); });
    QObject::connect(repair, &QPushButton::clicked, w, [=] { maintain(true); });
    QObject::connect(refresh, &QPushButton::clicked, w, scan);
    QObject::connect(mount, &QPushButton::clicked, w, [=] {
        auto i = tree->currentItem();
        if (!i || !mount->isEnabled())
            return;
        QString device = i->text(0), verb = i->text(4).isEmpty() ? "mount" : "unmount";
        if (QMessageBox::question(w, w->windowTitle(), mount->text() + " " + device + "?") !=
            QMessageBox::Yes)
            return;
        refresh->setEnabled(false);
        mount->setEnabled(false);
        status->setText(tr2("Waiting for UDisks…", "بانتظار خدمة الأقراص…"));
        check->setEnabled(false);
        repair->setEnabled(false);
        process->start("udisksctl", {verb, "--block-device", device, "--no-user-interaction"});
    });
    QObject::connect(process, &QProcess::errorOccurred, w, [=](auto error) {
        if (error == QProcess::FailedToStart) {
            refresh->setEnabled(true);
            status->setText(process->errorString());
        }
    });
    QObject::connect(process, &QProcess::finished, w, [=](int code, QProcess::ExitStatus exit) {
        refresh->setEnabled(true);
        auto out = process->readAllStandardOutput();
        auto err = process->readAllStandardError();
        if (code || exit != QProcess::NormalExit) {
            update();
            status->setText(err.isEmpty() ? tr2("Operation failed", "تعذرت العملية")
                                          : QString::fromUtf8(err).left(400));
            return;
        }
        if (process->program() != "lsblk") {
            scan();
            return;
        }
        auto add = [&](auto &&self, QTreeWidgetItem *parent, QJsonArray list) -> void {
            for (auto value : list) {
                auto dev = value.toObject();
                auto path = dev["name"].toString(), dir = dev["mountpoint"].toString();
                auto fs = dev["fstype"].toString();
                auto item = new QTreeWidgetItem(
                    parent, {path, dev["label"].toString(), fs,
                             QLocale().formattedDataSize(dev["size"].toInteger()), dir});
                item->setIcon(0, glyph(dev["type"] == "disk" ? "Disks" : "folder", 64));
                bool userVolume =
                    dir.isEmpty() || dir.startsWith("/media/") || dir.startsWith("/run/media/");
                item->setData(0, Qt::UserRole,
                              userVolume && path.startsWith("/dev/") && dev["type"] == "part" &&
                                  !fs.isEmpty() && fs != "swap" && dev["children"].toArray().isEmpty());
                const bool removable =
                    dev["rm"].toBool() || dev["tran"] == "usb" || parent->data(1, external).toBool();
                item->setData(1, external, removable);
                const auto uuid = dev["uuid"].toString();
                item->setData(1, Qt::UserRole, uuid);
                item->setData(0, external,
                              removable && dir.isEmpty() && !dev["ro"].toBool() && !uuid.isEmpty() &&
                                  item->data(0, Qt::UserRole).toBool() &&
                                  QRegularExpression("^/dev/[a-zA-Z0-9]+$").match(path).hasMatch() &&
                                  QStringList{"ext2", "ext3", "ext4", "vfat", "exfat", "ntfs", "xfs",
                                              "btrfs", "f2fs", "nilfs2", "udf"}
                                      .contains(fs));
                self(self, item, dev["children"].toArray());
            }
        };
        add(add, tree->invisibleRootItem(), QJsonDocument::fromJson(out)["blockdevices"].toArray());
        if (prefs().value("disksExpanded", true).toBool())
            tree->expandAll();
        // Re-select the same filesystem only. A new device can reuse the path.
        auto uuid = process->property("lastUuid").toString();
        if (!uuid.isEmpty()) {
            const auto matches = tree->findItems(process->property("lastPath").toString(),
                                                 Qt::MatchExactly | Qt::MatchRecursive);
            if (matches.size() == 1 && matches.first()->data(1, Qt::UserRole).toString() == uuid)
                tree->setCurrentItem(matches.first());
        }
        update();
        if (!tree->topLevelItemCount())
            status->setText(tr2("No devices detected", "لم يتم العثور على أجهزة"));
    });
    scan();
    return w;
}
} // namespace DK
