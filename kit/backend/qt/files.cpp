#include <sys/stat.h>
#include <fcntl.h>
#include <dirent.h>
#include <unistd.h>
#include <atomic>
#include "native.hpp"
#include "appearance.hpp"
#include "labels.hpp"
#include "region.hpp"
namespace DK {
class Icons : public QFileIconProvider {
  public:
    QIcon icon(const QFileInfo &info) const override {
        return glyph(info.isDir() ? "folder" : "file", 64);
    }
};
// Preserve QFileSystemModel paths and raw edit names for all file operations.
class PlacesModel final : public QFileSystemModel {
  public:
    using QFileSystemModel::QFileSystemModel;
    Locations locations;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override {
        if (index.isValid() && index.column() == 0 &&
            (role == Qt::DisplayRole || role == Qt::AccessibleTextRole || role == Qt::DecorationRole) &&
            isDir(index)) {
            auto path = filePath(index);
            if (auto place = locations.places.value(path)) {
                if (role == Qt::DecorationRole)
                    return glyph("folder." + QString::fromLatin1(place->icon), 96);
                if (rtl())
                    return locations.title(path);
            }
        }
        return QFileSystemModel::data(index, role);
    }
};
class FileTool final : public QToolButton {
  public:
    enum Action { Back, Forward, Parent, Grid, List, Folder, Gallery, Tab };
    explicit FileTool(Action a, const QString &hint) : action(a) {
        setToolTip(hint);
        setAccessibleName(hint);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
        setCheckable(a == Grid || a == List || a == Gallery);
        setFixedSize(34, 32);
    }

  private:
    Action action;
    void paintEvent(QPaintEvent *event) override {
        QToolButton::paintEvent(event);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(17., 16.);
        auto ink =
            palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::ButtonText);
        p.setPen(QPen(ink, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        switch (action) {
        case Back:
        case Forward: {
            int d = (action == Back) != rtl() ? 1 : -1;
            p.drawPolyline(QPolygon{{3 * d, -6}, {-3 * d, 0}, {3 * d, 6}});
            break;
        }
        case Parent:
            p.drawPolyline(QPolygon{{-5, -1}, {0, -6}, {5, -1}});
            p.drawLine(0, -6, 0, 7);
            break;
        case Grid:
            for (int x : {-7, 2})
                for (int y : {-7, 2})
                    p.drawRoundedRect(QRectF(x, y, 5, 5), 1, 1);
            break;
        case List:
            for (int y : {-5, 0, 5}) {
                p.drawPoint(-7, y);
                p.drawLine(-3, y, 7, y);
            }
            break;
        case Folder:
            p.drawPolygon(QPolygon{{-9, -6}, {-3, -6}, {-1, -4}, {9, -4}, {9, 7}, {-9, 7}});
            p.drawLine(-3, 1, 3, 1);
            p.drawLine(0, -2, 0, 4);
            break;
        case Gallery:
            p.drawRoundedRect(QRectF(-8, -6, 16, 12), 2, 2);
            p.drawLine(2, -6, 2, 6);
            break;
        case Tab:
            p.drawLine(0, -6, 0, 6);
            p.drawLine(-6, 0, 6, 0);
            break;
        }
    }
};
class Browser : public Frame {
    PlacesModel *model = new PlacesModel(this);
    QListView *view = new QListView;
    QListWidget *side = new QListWidget;
    QLineEdit *search = new QLineEdit;
    Icons icons;
    QTabBar *tabs = new QTabBar;
    QLabel *gallery = new QLabel;
    QLabel *countLabel = new QLabel;
    FileTool *back = nullptr, *forward = nullptr, *gridMode = nullptr, *listMode = nullptr;
    void updateCount() {
        auto n = model->rowCount(view->rootIndex());
        auto selected = view->selectionModel()->selectedRows().size();
        auto loc=RegionFormats().numbers;
        auto text = selected ? tr2("%1 of %2 selected", "المحدد %1 من %2")
                                   .arg(loc.toString(selected), loc.toString(n))
                             : tr2("Items  %1", "عدد العناصر  %1").arg(loc.toString(n));
        countLabel->setText(text);
    }
    struct Transfer {
        QString from, to;
        QByteArray stamp;
        bool move;
    };
    QList<QList<Transfer>> transfers;
    double iconExtent = 55;
    void scaleIcons(double factor) {
        iconExtent = qBound(30., iconExtent * factor, 120.);
        int size = qRound(iconExtent);
        view->setIconSize({size, size});
        view->setGridSize({size + 64, size + 44});
    }
    bool eventFilter(QObject *source, QEvent *event) override {
        if (source != view->viewport())
            return Frame::eventFilter(source, event);
        if (view->viewMode() != QListView::IconMode)
            return false;
        if (event->type() == QEvent::NativeGesture) {
            auto gesture = static_cast<QNativeGestureEvent *>(event);
            if (gesture->gestureType() == Qt::ZoomNativeGesture) {
                scaleIcons(1. + gesture->value());
                return true;
            }
        }
        if (event->type() == QEvent::Wheel) {
            auto wheel = static_cast<QWheelEvent *>(event);
            if (wheel->modifiers().testFlag(Qt::ControlModifier) && wheel->angleDelta().y()) {
                scaleIcons(wheel->angleDelta().y() > 0 ? 1.1 : 1. / 1.1);
                return true;
            }
        }
        return false;
    }
    void showPreview() {
        gallery->clear();
        auto path = selected();
        if (gallery->isHidden() || path.isEmpty())
            return;
        QFileInfo info(path);
        if (info.isFile()) {
            QImageReader read(path);
            read.setAutoTransform(true);
            if (read.size().isValid()) {
                read.setScaledSize(read.size().scaled(272, 330, Qt::KeepAspectRatio));
                auto img = read.read();
                if (!img.isNull()) {
                    gallery->setPixmap(QPixmap::fromImage(img));
                    return;
                }
            }
        }
        gallery->setText(model->locations.title(path) + "\n" +
                         QMimeDatabase().mimeTypeForFile(path).comment() + "\n" +
                         (info.isDir() ? QString() : QLocale().formattedDataSize(info.size())) + "\n" +
                         RegionFormats().dateTime(info.lastModified()));
    }
    void newTab(QString path) {
        int i;
        {
            QSignalBlocker block(tabs);
            i = tabs->addTab("");
            tabs->setTabData(i, QVariantList{QStringList{path}, 0});
        }
        tabs->setCurrentIndex(i);
        if (!i)
            navigate(path);
    }
    // Capture identity and ctime recursively without dereferencing links.
    // Refuse nested mounts, unreadable directories and special files.
    static QByteArray fingerprint(const QString &path) {
        QCryptographicHash hash(QCryptographicHash::Sha256);
        quint64 mount = 0;
        std::function<bool(const QString &)> visit = [&](const QString &name) {
            struct statx s{};
            constexpr auto mask = STATX_BASIC_STATS | STATX_MNT_ID;
            auto bytes = QFile::encodeName(name);
            if (::statx(AT_FDCWD, bytes.constData(), AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT, mask, &s) ||
                !(s.stx_mask & STATX_MNT_ID) || (mount && s.stx_mnt_id != mount))
                return false;
            mount = s.stx_mnt_id;
            QByteArray record;
            QDataStream stream(&record, QIODevice::WriteOnly);
            stream << bytes << quint64(s.stx_ino) << mount << s.stx_mode << quint64(s.stx_size)
                   << qint64(s.stx_ctime.tv_sec) << s.stx_ctime.tv_nsec;
            hash.addData(record);
            if (!S_ISDIR(s.stx_mode))
                return S_ISREG(s.stx_mode) || S_ISLNK(s.stx_mode);
            if (s.stx_attributes & STATX_ATTR_MOUNT_ROOT)
                return false;
            DIR *directory = ::opendir(bytes.constData());
            if (!directory)
                return false;
            QStringList children;
            errno = 0;
            while (auto entry = readdir(directory)) {
                QByteArray child(entry->d_name);
                if (child == "." || child == "..")
                    continue;
                const auto decoded = QFile::decodeName(child);
                if (QFile::encodeName(decoded) != child) {
                    closedir(directory);
                    return false;
                }
                children.append(decoded);
                errno = 0;
            }
            const int error = errno;
            closedir(directory);
            if (error)
                return false;
            children.sort();
            for (const auto &child : children)
                if (!visit(name + "/" + child))
                    return false;
            return true;
        };
        return visit(path) ? hash.result() : QByteArray{};
    }
    void relocate(const QString &from, const QString &to) {
        auto cfg = prefs();
        const auto follows = [&](QString path) { return path == from || path.startsWith(from + "/"); };
        for (const auto &key : cfg.allKeys()) {
            if (key.startsWith("delver/tags/")) {
                auto path = QUrl::fromPercentEncoding(key.section('/', -1).toLatin1());
                if (follows(path)) {
                    cfg.setValue(tagKey(to + path.mid(from.size())), cfg.value(key));
                    cfg.remove(key);
                }
            } else if (key.startsWith("delver/queries/")) {
                auto query = cfg.value(key).toStringList();
                if (!query.isEmpty() && follows(query.first())) {
                    query[0] = to + query[0].mid(from.size());
                    cfg.setValue(key, query);
                }
            }
        }
    }
    void undoPaste() {
        if (busy || transfers.isEmpty())
            return;
        auto &batch = transfers.last();
        for (const auto &op : std::as_const(batch))
            if (!op.move && QFileInfo(op.to).isDir()) {
                if (QMessageBox::question(
                        this, tr2("Delver", "الملفات"),
                        tr2("Move copied folders and any changes inside them to Trash?",
                            "نقل المجلدات المنسوخة وأي تغييرات بداخلها إلى السلة؟"),
                        QMessageBox::Yes | QMessageBox::Cancel,
                        QMessageBox::Cancel) != QMessageBox::Yes)
                    return;
                break;
            }
        while (!batch.isEmpty()) {
            auto op = batch.last();
            QFileInfo f(op.to);
            if ((!f.isFile() && !f.isDir()) || f.isSymLink() || op.stamp.isEmpty() ||
                fingerprint(op.to) != op.stamp ||
                !(op.move ? transfer(op.to, op.from, true) : QFile::moveToTrash(op.to))) {
                problem(tr2("Undo stopped. Check the destination and any changed files.",
                            "توقف التراجع. تحقّق من الوجهة والملفات المعدّلة."));
                return;
            }
            if (op.move)
                relocate(op.to, op.from);
            batch.removeLast();
        }
        transfers.removeLast();
    }
    QStringList history;
    int position = -1;
    QString selected() {
        return view->currentIndex().isValid() &&
                       view->selectionModel()->isSelected(view->currentIndex())
                   ? model->filePath(view->currentIndex())
                   : QString();
    }
    QString folder() { return model->filePath(view->rootIndex()); }
    void navigate(QString path, bool push = true) {
        if (!QFileInfo(path).isDir())
            return;
        path = QDir(path).absolutePath();
        if (push) {
            history = history.mid(0, position + 1);
            history.append(path);
            position = history.size() - 1;
        }
        search->clear();
        view->setRootIndex(model->setRootPath(path));
        view->clearSelection();
        auto name = model->locations.title(path);
        side->setCurrentRow(-1);
        for (int i = 0; i < side->count(); ++i)
            if (side->item(i)->data(Qt::UserRole).toString() == path) {
                side->setCurrentRow(i);
                break;
            }
        back->setEnabled(position > 0);
        forward->setEnabled(position + 1 < history.size());
        updateCount();
        caption(name);
        int tab = tabs->currentIndex();
        tabs->setTabText(tab, name);
        tabs->setTabToolTip(tab, path);
        tabs->setTabData(tab, QVariantList{history, position});
        gallery->clear();
    }
    void problem(QString message) { QMessageBox::warning(this, tr2("Delver", "الملفات"), message); }
    void openSelected(bool preview = false) {
        auto path = selected();
        if (path.isEmpty())
            return;
        if (QFileInfo(path).isDir()) {
            navigate(path);
            return;
        }
        auto mime = QMimeDatabase().mimeTypeForFile(path);
        if (preview || mime.name().startsWith("image/") || mime.name() == "application/pdf")
            QProcess::startDetached("dana-preview", {path});
        else if (mime.inherits("text/plain"))
            QProcess::startDetached("dana-notes", {path});
        else
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    }
    void archive(bool extract) {
        auto items = view->selectionModel()->selectedIndexes();
        if (items.isEmpty() || (extract && items.size() != 1))
            return;
        auto dir = QDir(folder());
        auto name = model->fileName(items.first());
        if (items.size() > 1)
            name = tr2("Archive", "أرشيف");
        if (extract)
            name = QFileInfo(name).completeBaseName();
        if (name.isEmpty() || name == "." || name == "..")
            name = tr2("Archive", "أرشيف");
        auto result = dir.filePath(name + (extract ? "" : ".zip"));
        for (int i = 2; QFileInfo::exists(result) || QFileInfo(result).isSymLink(); ++i)
            result = dir.filePath(name + " " + QString::number(i) + (extract ? "" : ".zip"));
        // Write into a private directory on the same volume. Only publish successful results.
        auto tmp = std::make_shared<QTemporaryDir>(dir.filePath(".dana-XXXXXX"));
        if (!tmp->isValid()) {
            problem(tmp->errorString());
            return;
        }
        auto proc = new QProcess(this);
        proc->setWorkingDirectory(extract ? tmp->path() : dir.absolutePath());
        QStringList args;
        if (extract) {
            args << "-xkf" << model->filePath(items.first()) << "--no-same-owner"
                 << "--no-same-permissions";
        } else {
            args << "--format" << "zip" << "-cf" << tmp->filePath("out.zip") << "--";
            for (auto i : items)
                args << "./" + model->fileName(i);
        }
        connect(proc, &QProcess::errorOccurred, this, [this, proc](auto e) {
            if (e == QProcess::FailedToStart) {
                problem(proc->errorString());
                proc->deleteLater();
            }
        });
        connect(proc, &QProcess::finished, this,
                [this, proc, tmp, extract, result](int code, QProcess::ExitStatus status) {
                    proc->deleteLater();
                    bool ok = !code && status == QProcess::NormalExit && !QFileInfo(result).isSymLink();
                    if (ok && extract) {
                        ok = QDir().rename(tmp->path(), result);
                        if (ok)
                            tmp->setAutoRemove(false);
                    } else if (ok)
                        ok = QFile::rename(tmp->filePath("out.zip"), result);
                    if (!ok)
                        problem(tr2("Archive operation failed", "تعذّرت عملية الأرشفة") + "\n" +
                                QString::fromUtf8(proc->readAllStandardError()).left(200));
                });
        proc->start("bsdtar", args);
        proc->closeWriteChannel();
    }
    static bool transfer(const QString &src, const QString &dest, bool move) {
        QFileInfo in(src), out(dest);
        if (in.isSymLink() || (!in.isFile() && !in.isDir()) || out.exists() || out.isSymLink())
            return false;
        if (in.isDir()) {
            auto path = in.canonicalFilePath(), target = out.absoluteDir().canonicalPath();
            if (path.isEmpty() || target.isEmpty() || path == "/" || target == path ||
                target.startsWith(path + "/"))
                return false;
        }
        auto stamp = fingerprint(src);
        if (stamp.isEmpty())
            return false;
        auto publish = [&](const QString &file) {
            return ::renameat2(AT_FDCWD, QFile::encodeName(file).constData(), AT_FDCWD,
                               QFile::encodeName(dest).constData(), RENAME_NOREPLACE) == 0;
        };
        if (move) {
            if (publish(src))
                return true;
            if (errno != EXDEV)
                return false;
        }
        QTemporaryDir staging(out.absoluteDir().filePath(".delver-XXXXXX"));
        if (!staging.isValid())
            return false;
        auto payload = staging.filePath("payload");
        if (QProcess::execute("cp", {"-aT", "--one-file-system", "--", src, payload}) != 0 ||
            fingerprint(src) != stamp || !publish(payload))
            return false;
        // A cross-volume move commits the destination before retiring the source.
        // If the original cannot be trashed, preserve both copies and report it.
        return !move || (fingerprint(src) == stamp && QFile::moveToTrash(src));
    }
    bool busy = false;
    void paste(bool move) {
        auto mime = QApplication::clipboard()->mimeData();
        if (busy || !mime || !mime->hasUrls())
            return;
        QList<QPair<QString, QString>> job;
        QSet<QString> reserved;
        auto target = QDir(folder());
        for (auto url : mime->urls()) {
            auto src = url.toLocalFile();
            if (src.isEmpty())
                continue;
            auto info = QFileInfo(src);
            if (info.isSymLink() || (!info.isFile() && !info.isDir())) {
                problem(tr2("Select regular files or folders", "اختر ملفات أو مجلدات عادية"));
                return;
            }
            auto dest = target.filePath(info.fileName());
            while (QFileInfo::exists(dest) || QFileInfo(dest).isSymLink() || reserved.contains(dest)) {
                auto name = QInputDialog::getText(this, tr2("Delver", "الملفات"),
                                                  tr2("Choose another name", "اختر اسمًا آخر"),
                                                  QLineEdit::Normal, info.fileName());
                if (name.isEmpty() || name.contains('/') || name == "." || name == "..")
                    return;
                dest = target.filePath(name);
            }
            reserved.insert(dest);
            job.append({src, dest});
        }
        if (job.isEmpty())
            return;
        busy = true;
        auto progress = new QProgressBar;
        progress->setRange(0, job.size());
        progress->setValue(0);
        body->addWidget(progress);
        auto stop = std::make_shared<std::atomic_bool>(false);
        auto cancel = new QPushButton(tr2("Stop after current item", "التوقف بعد العنصر الحالي"));
        body->addWidget(cancel);
        connect(cancel, &QPushButton::clicked, this, [=] {
            *stop = true;
            cancel->setEnabled(false);
        });
        auto watcher = new QFutureWatcher<QList<Transfer>>(this);
        connect(watcher, &QFutureWatcherBase::progressValueChanged, progress, &QProgressBar::setValue);
        connect(watcher, &QFutureWatcherBase::finished, this,
                [this, watcher, progress, cancel, count = job.size()] {
                    auto batch = watcher->result();
                    watcher->deleteLater();
                    progress->deleteLater();
                    cancel->deleteLater();
                    busy = false;
                    if (!batch.isEmpty()) {
                        if (transfers.size() >= 20)
                            transfers.removeFirst();
                        for (const auto &op : std::as_const(batch))
                            if (op.move)
                                relocate(op.from, op.to);
                        transfers.append(batch);
                    }
                    if (batch.size() != count)
                        problem(tr2(
                            "Transfer stopped. Check both folders for copies. Completed items can be "
                            "undone.",
                            "توقف النقل. راجع النسخ في المجلدين. يمكنك التراجع عن العناصر المكتملة."));
                });
        watcher->setFuture(QtConcurrent::run([job, move, stop](QPromise<QList<Transfer>> &promise) {
            QList<Transfer> batch;
            promise.setProgressRange(0, job.size());
            for (auto [src, dest] : job) {
                if (stop->load() || !transfer(src, dest, move))
                    break;
                batch.append({src, dest, fingerprint(dest), move});
                promise.setProgressValue(batch.size());
            }
            promise.addResult(batch);
        }));
    }
    void renameGroup() {
        if (busy)
            return;
        QStringList paths;
        for (auto i : view->selectionModel()->selectedIndexes()) {
            QFileInfo file(model->filePath(i));
            if (!file.isFile() || file.isSymLink())
                return;
            paths << file.absoluteFilePath();
        }
        if (paths.isEmpty())
            return;
        auto prefix =
            QInputDialog::getText(this, tr2("Delver", "الملفات"),
                                  tr2("Prefix for numbered files", "بادئة أسماء الملفات المرقمة"));
        if (prefix.isEmpty() || prefix.contains('/'))
            return;
        paths.sort();
        QList<Transfer> plan;
        QString preview;
        for (auto &path : paths) {
            QFileInfo f(path);
            auto name = prefix + "-" + QString::number(plan.size() + 1).rightJustified(3, '0');
            if (!f.suffix().isEmpty())
                name += "." + f.suffix();
            auto dest = f.absoluteDir().filePath(name);
            if (QFileInfo::exists(dest) || QFileInfo(dest).isSymLink()) {
                problem(tr2("Name in use", "الاسم مستخدم"));
                return;
            }
            if (plan.size() < 6)
                preview += f.fileName() + " → " + name + "\n";
            plan.append({path, dest, {}, true});
        }
        QMessageBox prompt(QMessageBox::Question, tr2("Delver", "الملفات"),
                           tr2("Rename %1 files?", "تغيير أسماء %1 ملف؟").arg(plan.size()) + "\n" +
                               preview,
                           QMessageBox::Yes | QMessageBox::No, this);
        prompt.setTextFormat(Qt::PlainText);
        if (prompt.exec() != QMessageBox::Yes)
            return;
        QList<Transfer> batch;
        for (auto &op : plan) {
            if (!QFile::rename(op.from, op.to)) {
                problem(tr2("Rename stopped", "توقفت إعادة التسمية"));
                break;
            }
            op.stamp = fingerprint(op.to);
            relocate(op.from, op.to);
            batch.append(op);
        }
        if (!batch.isEmpty()) {
            if (transfers.size() >= 20)
                transfers.removeFirst();
            transfers.append(batch);
        }
    }
    QString trashBase() const {
        return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash";
    }
    QString removableTrash(const QString &root) const {
        if (!root.startsWith("/media/") && !root.startsWith("/run/media/"))
            return {};
        auto uid = QString::number(geteuid());
        for (auto path : {root + "/.Trash-" + uid, root + "/.Trash/" + uid}) {
            bool safe = true;
            for (auto p : {path, path + "/files", path + "/info"}) {
                QFileInfo dir(p);
                if (!dir.isDir() || dir.canonicalFilePath() != p || dir.ownerId() != geteuid() ||
                    (dir.permissions() & (QFileDevice::WriteGroup | QFileDevice::WriteOther)) ||
                    QStorageInfo(p).rootPath() != root) {
                    safe = false;
                    break;
                }
            }
            if (safe)
                return path;
        }
        return {};
    }
    void volumeTrash() {
        auto v = QStorageInfo(folder());
        auto base = removableTrash(v.rootPath());
        if (base.isEmpty()) {
            problem(tr2("Open a mounted drive with a private Trash folder first.",
                        "افتح أولًا وحدة مركّبة فيها سلة خاصة بحسابك."));
            return;
        }
        navigate(base + "/files");
    }
    void restoreSelected() {
        auto base = trashBase();
        auto root = QStorageInfo(folder()).rootPath();
        bool external = folder() != base + "/files";
        if (external)
            base = removableTrash(root);
        if (base.isEmpty() || folder() != base + "/files")
            return;
        QStringList paths;
        for (auto i : view->selectionModel()->selectedIndexes())
            paths << model->filePath(i);
        for (const auto &src : paths) {
            QFile info(base + "/info/" + QFileInfo(src).fileName() + ".trashinfo");
            if (QFileInfo(info).isSymLink() || !QFileInfo(info).isFile() ||
                QFileInfo(info).ownerId() != geteuid() || !info.open(QIODevice::ReadOnly) ||
                info.size() > 65536) {
                problem(tr2("Missing trash information", "معلومات السلة غير متوفرة"));
                return;
            }
            QString dest;
            for (const auto &line : info.readAll().split('\n'))
                if (line.startsWith("Path="))
                    dest = QUrl::fromPercentEncoding(line.mid(5));
            if (external) {
                if (dest.isEmpty() || QDir::isAbsolutePath(dest) || dest.split('/').contains("..") ||
                    dest.split('/').contains(".") || dest.contains(QChar::Null) ||
                    dest.contains("//")) {
                    problem(tr2("Invalid original path", "مسار الاستعادة غير صالح"));
                    return;
                }
                dest = QDir(root).filePath(dest);
                auto parent = QFileInfo(dest).absolutePath();
                if (QFileInfo(parent).canonicalFilePath() != parent ||
                    QStorageInfo(parent).rootPath() != root || dest.startsWith(base + "/") ||
                    QFileInfo(src).isSymLink()) {
                    problem(tr2("Unsafe restore location", "مكان الاستعادة غير آمن"));
                    return;
                }
            }
            if (!QDir::isAbsolutePath(dest) || dest.contains(QChar::Null) || QFileInfo::exists(dest) ||
                QFileInfo(dest).isSymLink() || !QFileInfo(QFileInfo(dest).absolutePath()).isDir() ||
                !QDir().rename(src, dest)) {
                problem(tr2("Check the original folder and any name conflicts.",
                            "تحقق من المجلد الأصلي وتعارض الأسماء."));
                return;
            }
            info.remove();
        }
    }
    QString tagKey(const QString &path) {
        return "delver/tags/" + QString::fromLatin1(QUrl::toPercentEncoding(path));
    }
    void tagSelection() {
        auto items = view->selectionModel()->selectedIndexes();
        if (items.isEmpty())
            return;
        QStringList paths;
        for (auto i : items)
            paths << model->filePath(i);
        bool ok = false;
        auto label = QInputDialog::getText(this, tr2("Delver", "الملفات"),
                                           tr2("Tag (clear to remove)", "الوسم (اتركه فارغًا للإزالة)"),
                                           QLineEdit::Normal,
                                           prefs().value(tagKey(paths.first())).toString(), &ok)
                         .trimmed();
        if (!ok)
            return;
        auto config = prefs();
        for (auto &path : paths) {
            if (label.isEmpty())
                config.remove(tagKey(path));
            else
                config.setValue(tagKey(path), label);
        }
    }
    void collections() {
        QDialog dialog(this);
        dialog.setWindowTitle(tr2("Smart folders and tags", "المجلدات الذكية والوسوم"));
        dialog.resize(620, 425);
        auto layout = new QVBoxLayout(&dialog);
        auto list = new QListWidget;
        layout->addWidget(list);
        auto remove = new QPushButton(tr2("Remove from list", "إزالة من القائمة"));
        layout->addWidget(remove);
        auto cfg = prefs();
        cfg.beginGroup("delver");
        for (auto group : {QString("queries"), QString("tags")}) {
            cfg.beginGroup(group);
            for (auto key : cfg.childKeys()) {
                auto path = QUrl::fromPercentEncoding(key.toLatin1());
                auto value = cfg.value(key).toString();
                if (group == "queries")
                    path = cfg.value(key).toStringList().value(0);
                auto item = new QListWidgetItem(
                    (group == "queries"
                         ? tr2("Search", "بحث") + "   " + QUrl::fromPercentEncoding(key.toLatin1())
                         : "#" + value) +
                        "   ·   " + path,
                    list);
                item->setData(Qt::UserRole, group + "/" + key);
                item->setData(Qt::UserRole + 1, path);
                if (!QFileInfo::exists(path))
                    item->setForeground(Qt::gray);
            }
            cfg.endGroup();
        }
        connect(remove, &QPushButton::clicked, &dialog, [&] {
            if (auto item = list->currentItem()) {
                cfg.remove(item->data(Qt::UserRole).toString());
                delete item;
            }
        });
        connect(list, &QListWidget::itemActivated, &dialog, [&](auto item) {
            auto path = item->data(Qt::UserRole + 1).toString(),
                 key = item->data(Qt::UserRole).toString();
            if (!QFileInfo::exists(path))
                return;
            dialog.accept();
            if (key.startsWith("queries/")) {
                newTab(path);
                search->setText(cfg.value(key).toStringList().value(1));
            } else if (QFileInfo(path).isDir())
                newTab(path);
            else {
                newTab(QFileInfo(path).absolutePath());
                view->setCurrentIndex(model->index(path));
            }
        });
        dialog.exec();
    }

  public:
    Browser(QString path) : Frame(tr2("Delver", "الملفات"), 920, 560) {
        guard = [this] { return !busy; };
        auto toolbar = [this](FileTool::Action mark, QString hint, auto fn) {
            auto b = new FileTool(mark, hint);
            bar->addWidget(b);
            connect(b, &QToolButton::clicked, this, fn);
            return b;
        };
        back = toolbar(FileTool::Back, tr2("Back", "رجوع"), [this] {
            if (position > 0)
                navigate(history.at(--position), false);
        });
        forward = toolbar(FileTool::Forward, tr2("Forward", "تقدم"), [this] {
            if (position + 1 < history.size())
                navigate(history.at(++position), false);
        });
        toolbar(FileTool::Parent, tr2("Parent folder", "المجلد الأعلى"),
                [this] { navigate(QDir(folder()).absoluteFilePath("..")); });
        bar->addSpacing(12);
        gridMode = toolbar(FileTool::Grid, tr2("Icons", "أيقونات"), [this] { layoutMode(true); });
        listMode = toolbar(FileTool::List, tr2("List", "قائمة"), [this] { layoutMode(false); });
        bar->addSpacing(12);
        toolbar(FileTool::Folder, tr2("New folder", "مجلد جديد"), [this] {
            auto n =
                QInputDialog::getText(this, tr2("Delver", "الملفات"), tr2("Folder name", "اسم المجلد"));
            if (n.isEmpty())
                return;
            if (n.contains('/') || !QDir(folder()).mkdir(n))
                problem(tr2("Cannot create folder", "تعذّر إنشاء المجلد"));
        });
        toolbar(FileTool::Gallery, tr2("Gallery", "المعرض"), [this] {
            gallery->setVisible(gallery->isHidden());
            showPreview();
        });
        toolbar(FileTool::Tab, tr2("New tab", "تبويب جديد"), [this] { newTab(folder()); });
        tabs->setTabsClosable(true);
        tabs->setMovable(true);
        tabs->setAutoHide(true);
        tabs->setElideMode(Qt::ElideMiddle);
        body->addWidget(tabs);
        connect(tabs, &QTabBar::currentChanged, this, [this](int i) {
            auto data = tabs->tabData(i).toList();
            if (data.size() != 2)
                return;
            history = data[0].toStringList();
            position = data[1].toInt();
            auto path = history.value(position);
            if (QFileInfo(path).isDir())
                navigate(path, false);
            else
                navigate(QDir::homePath());
        });
        connect(tabs, &QTabBar::tabCloseRequested, this, [this](int i) { tabs->removeTab(i); });
        command("file.tab", "File", tr2("New Tab", "تبويب جديد"), "Meta+T",
                [this] { newTab(folder()); });
        command("file.nextTab", "Go", tr2("Next Tab", "التبويب التالي"), "Ctrl+Tab",
                [this] { tabs->setCurrentIndex((tabs->currentIndex() + 1) % tabs->count()); });
        auto close = findChild<QAction *>("window.close");
        disconnect(close, nullptr, this, nullptr);
        connect(close, &QAction::triggered, this, [this] {
            if (tabs->count() > 1)
                tabs->removeTab(tabs->currentIndex());
            else
                this->close();
        });
        command("edit.undo", "Edit", tr2("Undo Paste or Move", "تراجع عن اللصق أو النقل"), "Meta+Z",
                [this] { undoPaste(); });
        command("view.hidden", "View",
                tr2("Show or hide hidden files", "إظهار أو إخفاء الملفات المخفية"), "Meta+Shift+.",
                [this] { model->setFilter(model->filter() ^ QDir::Hidden); });
        command("go.path", "Go", tr2("Go to Folder…", "الذهاب إلى مجلد…"), "Meta+Shift+G", [this] {
            auto path = QInputDialog::getText(this, tr2("Delver", "الملفات"), tr2("Path", "المسار"),
                                              QLineEdit::Normal, folder());
            if (QFileInfo(path).isDir())
                navigate(path);
        });
        search->setObjectName("filesSearch");
        search->setPlaceholderText(tr2("Search", "بحث"));
        search->setFixedWidth(184);
        search->setClearButtonEnabled(true);
        search->setAccessibleName(search->placeholderText());
        bar->addSpacing(16);
        bar->addWidget(search);
        auto split = new QSplitter;
        split->setHandleWidth(1);
        body->addWidget(split);
        body->setContentsMargins(8, 0, 8, 8);
        side->setIconSize(QSize(17, 17) + QSize(3, 3) * sidebarSize());
        side->setStyleSheet(
            QString("QListWidget{background:rgba(133,160,202,32);padding:8px;border-radius:16px;font-"
                    "size:%1px;}"
                    "QListWidget::item{height:%2px;padding:0 5px;border-radius:8px;}"
                    "QListWidget::item:selected{background:palette(highlight);color:white;}"
                    "QListWidget::item:disabled{font-weight:600;color:palette(placeholder-text);font-"
                    "size:12px;}")
                .arg(qApp->font().pixelSize() + sidebarSize() - 1)
                .arg(28 + sidebarSize() * 4));
        side->setAccessibleName(tr2("Places", "الأماكن"));
        split->addWidget(side);
        auto content = new QWidget;
        auto column = new QVBoxLayout(content);
        column->setSpacing(0);
        column->setContentsMargins(0, 0, 0, 0);
        column->addWidget(view, 1);
        countLabel->setAlignment(Qt::AlignCenter);
        countLabel->setObjectName("fileCount");
        countLabel->setFixedHeight(28);
        countLabel->setStyleSheet("border-top:1px solid rgba(125,130,144,45);font-size:12px;");
        column->addWidget(countLabel);
        split->addWidget(content);
        gallery->setTextFormat(Qt::PlainText);
        gallery->setWordWrap(true);
        gallery->setAlignment(Qt::AlignCenter);
        gallery->setFixedWidth(288);
        split->addWidget(gallery);
        gallery->hide();
        split->setSizes({166, 754});
        split->setStretchFactor(1, 1);
        view->setObjectName("fileView");
        view->setAccessibleName(tr2("Files", "الملفات"));
        view->setStyleSheet("QListView{padding:12px;border-bottom-right-radius:15px;}");
        view->setSelectionMode(QAbstractItemView::ExtendedSelection);
        auto headingItem = new QListWidgetItem(tr2("Favorites", "المفضلة"), side);
        headingItem->setFlags(Qt::NoItemFlags);
        auto place = [this](QString label, QString dir) {
            if (!QFileInfo(dir).isDir())
                return;
            auto f = model->locations.places.value(dir);
            auto image = f                         ? "folder." + QString::fromLatin1(f->icon)
                         : dir == QDir::homePath() ? "folder.home"
                                                   : "Disks";
            auto item = new QListWidgetItem(glyph(image, 48), label, side);
            item->setData(Qt::UserRole, dir);
        };
        place(tr2("Home folder", "المجلد الرئيسي"), QDir::homePath());
        for (const auto &dir : folders) {
            auto location = QDir::cleanPath(Place::writableLocation(dir.type));
            if (model->locations.places.value(location) == &dir)
                place(placeTitle(dir), location);
        }
        auto h = new QListWidgetItem(tr2("Locations", "المواقع"), side);
        h->setFlags(Qt::NoItemFlags);
        place(tr2("Computer", "الحاسوب"), "/");
        for (auto v : QStorageInfo::mountedVolumes())
            if (v.isReady() &&
                (v.rootPath().startsWith("/media/") || v.rootPath().startsWith("/run/media/"))) {
                place(v.displayName(), v.rootPath());
                auto trash = removableTrash(v.rootPath());
                if (!trash.isEmpty())
                    place(tr2("Trash · ", "السلة · ") + v.displayName(), trash + "/files");
            }
        auto trashItem = new QListWidgetItem(glyph("Trash", 32), tr2("Trash", "السلة"), side);
        trashItem->setData(Qt::UserRole, trashBase() + "/files");
        auto smart =
            new QListWidgetItem(glyph("folder", 32), tr2("Smart folders", "مجلدات ذكية"), side);
        connect(side, &QListWidget::itemClicked, this, [this, trashItem, smart](auto item) {
            if (item == smart)
                collections();
            if (item == trashItem) {
                auto base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
                QDir().mkpath(base);
                auto mode = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;
                QDir(base).mkdir("Trash", mode);
                QDir(trashBase()).mkdir("files", mode);
                QDir(trashBase()).mkdir("info", mode);
            }
        });
        connect(side, &QListWidget::itemClicked, this,
                [this](auto item) { navigate(item->data(Qt::UserRole).toString()); });
        model->setIconProvider(&icons);
        if (prefs().value("filesHidden").toBool())
            model->setFilter(model->filter() | QDir::Hidden);
        model->setReadOnly(false);
        model->setNameFilterDisables(false);
        model->setFilter((model->filter() | QDir::Dirs) & ~QDir::AllDirs);
        view->setModel(model);
        view->viewport()->installEventFilter(this);
        model->sort(0, Qt::AscendingOrder);
        layoutMode(!prefs().value("filesList").toBool());
        view->setDragEnabled(true);
        view->setDragDropMode(QAbstractItemView::DragOnly);
        view->setEditTriggers(QAbstractItemView::EditKeyPressed);
        connect(search, &QLineEdit::textChanged, this, [this](QString s) {
            view->clearSelection();
            view->setCurrentIndex({});
            QStringList names;
            if (!s.isEmpty()) {
                names << "*" + s + "*";
                for (auto it = model->locations.places.cbegin(); it != model->locations.places.cend();
                     ++it) {
                    QFileInfo dir(it.key());
                    if (dir.absolutePath() == folder() &&
                        placeTitle(*it.value()).contains(s, Qt::CaseInsensitive))
                        names << dir.fileName();
                }
            }
            model->setNameFilters(names);
        });
        connect(view, &QListView::doubleClicked, this, [this](auto) { openSelected(); });
        connect(view->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
            showPreview();
            updateCount();
        });
        connect(model, &QAbstractItemModel::rowsInserted, this, &Browser::updateCount);
        connect(model, &QAbstractItemModel::rowsRemoved, this, &Browser::updateCount);
        connect(model, &QAbstractItemModel::layoutChanged, this, &Browser::updateCount);
        newTab(QFileInfo(path).isDir() ? path : QDir::homePath());
        command("file.new", "File", tr2("New Window", "نافذة جديدة"), "Meta+N",
                [this] { launch(Dana::Tool::Delver, folder()); });
        command("file.open", "File", tr2("Open", "فتح"), "Meta+O", [this] { openSelected(); });
        command("go.up", "Go", tr2("Parent folder", "المجلد الأعلى"), "Meta+Up",
                [this] { navigate(QDir(folder()).absoluteFilePath("..")); });
        command("view.quick", "View", tr2("Quick Look", "معاينة سريعة"), "Space", [this] {
            if (view->hasFocus())
                openSelected(true);
        });
        command("edit.rename", "Edit", tr2("Rename", "إعادة تسمية"), "Return", [this] {
            if (view->hasFocus() && view->currentIndex().isValid())
                view->edit(view->currentIndex());
        });
        command("edit.copy", "Edit", tr2("Copy", "نسخ"), "Meta+C", [this] {
            QList<QUrl> urls;
            for (auto i : view->selectionModel()->selectedIndexes())
                urls << QUrl::fromLocalFile(model->filePath(i));
            if (!urls.isEmpty()) {
                auto m = new QMimeData;
                m->setUrls(urls);
                QApplication::clipboard()->setMimeData(m);
            }
        });
        command("edit.paste", "Edit", tr2("Paste", "لصق"), "Meta+V", [this] { paste(false); });
        command("edit.move", "Edit", tr2("Move here", "نقل إلى هنا"), "Meta+Alt+V",
                [this] { paste(true); });
        command("file.trash", "File", tr2("Move to Trash", "نقل للسلة"), "Meta+Delete", [this] {
            QStringList paths;
            for (auto i : view->selectionModel()->selectedIndexes())
                paths << model->filePath(i);
            for (const auto &path : paths)
                if (!QFile::moveToTrash(path)) {
                    problem(tr2("Trash unavailable", "السلة غير متاحة"));
                    break;
                }
        });
        command("go.volumeTrash", "Go", tr2("Trash on this drive", "سلة هذه الوحدة"), "",
                [this] { volumeTrash(); });
        command("file.restore", "File", tr2("Restore from Trash", "استعادة من السلة"), "",
                [this] { restoreSelected(); });
        command("file.empty", "File", tr2("Empty Trash…", "إفراغ السلة…"), "", [this] {
            if (QMessageBox::warning(
                    this, tr2("Delver", "الملفات"),
                    tr2("Permanently delete everything in Trash?", "حذف محتويات السلة نهائيًا؟"),
                    QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes)
                if (!QProcess::startDetached("gio", {"trash", "--empty"}))
                    problem(tr2("Trash service unavailable", "خدمة السلة غير متوفرة"));
        });
        command("file.tag", "File", tr2("Tag selection…", "وسم التحديد…"), "",
                [this] { tagSelection(); });
        command("go.smart", "Go", tr2("Smart folders and tags", "المجلدات الذكية والوسوم"), "",
                [this] { collections(); });
        command("file.smart", "File", tr2("Save search…", "حفظ البحث…"), "", [this] {
            if (search->text().isEmpty()) {
                search->setFocus();
                return;
            }
            auto name =
                QInputDialog::getText(this, tr2("Delver", "الملفات"), tr2("Search name", "اسم البحث"))
                    .trimmed();
            if (!name.isEmpty())
                prefs().setValue("delver/queries/" + QString::fromLatin1(QUrl::toPercentEncoding(name)),
                                 QStringList{folder(), search->text()});
        });
        command("edit.batch", "Edit", tr2("Rename as a sequence…", "إعادة تسمية بالتسلسل…"), "",
                [this] { renameGroup(); });
        command("file.info", "File", tr2("Get Info", "معلومات"), "Meta+I", [this] {
            auto path = selected();
            QFileInfo f(path.isEmpty() ? folder() : path);
            auto text = f.absoluteFilePath() + "\n" + f.owner() + "  ·  " + f.group() + "\n" +
                        RegionFormats().dateTime(f.lastModified()) + "\n" +
                        (f.isDir() ? QString() : QLocale().formattedDataSize(f.size()) + "\n") +
                        tr2("Read / Write / Execute", "قراءة / كتابة / تنفيذ") + "   " +
                        (f.isReadable() ? "✓" : "–") + "   " + (f.isWritable() ? "✓" : "–") + "   " +
                        (f.isExecutable() ? "✓" : "–");
            QMessageBox box(QMessageBox::Information, tr2("Delver", "الملفات"), text, QMessageBox::Ok,
                            this);
            box.setTextFormat(Qt::PlainText);
            box.exec();
        });
        command("file.alias", "File", tr2("Make Alias", "إنشاء اختصار"), "Meta+Alt+A", [this] {
            auto path = selected();
            if (!path.isEmpty() && !QFile::link(path, path + tr2(" alias", " اختصار")))
                problem(tr2("Cannot create alias", "تعذّر إنشاء الاختصار"));
        });
        command("file.zip", "File", tr2("Compress as ZIP", "ضغط بصيغة ZIP"), "",
                [this] { archive(false); });
        command("file.extract", "File", tr2("Extract here", "فك الضغط هنا"), "",
                [this] { archive(true); });
        view->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(view, &QListView::customContextMenuRequested, this, [this](QPoint pt) {
            QMenu menu(this);
            for (auto id :
                 {"file.open", "file.info", "file.tab", "file.alias", "file.zip", "file.extract",
                  "edit.rename", "edit.batch", "file.tag", "file.smart", "file.restore", "edit.copy",
                  "edit.paste", "edit.move", "edit.undo", "file.trash"})
                menu.addAction(findChild<QAction *>(id));
            menu.exec(view->viewport()->mapToGlobal(pt));
        });
        command("edit.find", "Edit", tr2("Search", "بحث"), "Meta+F", [this] {
            search->setFocus();
            search->selectAll();
        });
        view->setFocus();
    }
    void layoutMode(bool grid) {
        gridMode->setChecked(grid);
        listMode->setChecked(!grid);
        view->setViewMode(grid ? QListView::IconMode : QListView::ListMode);
        view->setMovement(QListView::Static);
        view->setResizeMode(QListView::Adjust);
        if (grid)
            scaleIcons(1);
        else {
            view->setIconSize(QSize(25, 25));
            view->setGridSize(QSize());
        }
    }
    ~Browser() override {
        view->viewport()->removeEventFilter(this);
        view->setModel(nullptr);
        delete model;
    }
};
Frame *files(QString path) {
    return new Browser(path);
}
} // namespace DK
