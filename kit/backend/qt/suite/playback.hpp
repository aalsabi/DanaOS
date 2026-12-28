#pragma once
#include <vlc/vlc.h>
#include <cstdlib>
#include <cstring>

namespace Suite {
// VLC renders into aligned memory. Only the GUI thread touches widgets.
class Playback final : public QLabel {
    struct Frame {
        Playback *owner;
        uchar *pixels;
        int width, height, stride;
    };
    QMutex mutex;
    QImage latest;
    libvlc_instance_t *engine = nullptr;
    libvlc_media_player_t *player = nullptr;
    static unsigned setup(void **opaque, char *fourcc, unsigned *w, unsigned *h, unsigned *pitch,
                          unsigned *lines) {
        if (!*w || !*h || *w > 16384 || *h > 16384)
            return 0;
        auto size = QSize(*w, *h).scaled(1280, 720, Qt::KeepAspectRatio);
        if (size.width() < int(*w)) {
            *w = qMax(1, size.width());
            *h = qMax(1, size.height());
        }
        std::memcpy(fourcc, "RV32", 4);
        *pitch = (*w * 4 + 31) & ~31u;
        *lines = (*h + 31) & ~31u;
        auto p = static_cast<uchar *>(std::aligned_alloc(32, *pitch * *lines));
        if (!p)
            return 0;
        *opaque = new Frame{static_cast<Playback *>(*opaque), p, int(*w), int(*h), int(*pitch)};
        return 1;
    }
    static void cleanup(void *opaque) {
        auto frame = static_cast<Frame *>(opaque);
        std::free(frame->pixels);
        delete frame;
    }
    static void *lock(void *opaque, void **planes) {
        auto frame = static_cast<Frame *>(opaque);
        *planes = frame->pixels;
        return frame;
    }
    static void unlock(void *, void *picture, void *const *) {
        auto frame = static_cast<Frame *>(picture);
        QImage im(frame->pixels, frame->width, frame->height, frame->stride, QImage::Format_RGB32);
        QMutexLocker guard(&frame->owner->mutex);
        frame->owner->latest = im.copy();
    }

  public:
    void volume(int value) {
        if (player)
            libvlc_audio_set_volume(player, value);
    }
    QString current;
    Playback() {
        setObjectName("vlcVideo");
        setAlignment(Qt::AlignCenter);
        setMinimumSize(220, 160);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        setStyleSheet("background:#121820;color:white;border-radius:10px");
        setText(T("Open a video or audio file", "افتح ملف فيديو أو صوت"));
    }
    ~Playback() override {
        if (player) {
            libvlc_media_player_stop(player);
            libvlc_media_player_release(player);
        }
        if (engine)
            libvlc_release(engine);
    }
    bool play(QString file) {
        if (!QFileInfo(file).isFile())
            return false;
        if (!engine) {
            const char *args[] = {"--no-video-title-show", "--no-snapshot-preview",
                                  "--avcodec-hw=none"};
            engine = libvlc_new(3, args);
        }
        if (!engine)
            return false;
        if (!player) {
            player = libvlc_media_player_new(engine);
            if (!player)
                return false;
            libvlc_video_set_callbacks(player, lock, unlock, nullptr, this);
            libvlc_video_set_format_callbacks(player, setup, cleanup);
        } else {
            libvlc_media_player_stop(player);
        }
        auto media = libvlc_media_new_path(
            engine, QFile::encodeName(QFileInfo(file).absoluteFilePath()).constData());
        if (!media)
            return false;
        current = file;
        setTextFormat(Qt::PlainText);
        setText(QFileInfo(file).fileName());
        {
            QMutexLocker guard(&mutex);
            latest = {};
        }
        libvlc_media_player_set_media(player, media);
        libvlc_media_release(media);
        return libvlc_media_player_play(player) == 0;
    }
    void advance(QSlider *seek) {
        if (!player)
            return;
        QImage next;
        {
            QMutexLocker guard(&mutex);
            next.swap(latest);
        }
        if (!next.isNull())
            setPixmap(
                QPixmap::fromImage(next.scaled(size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        if (!seek->isSliderDown())
            seek->setValue(qRound(libvlc_media_player_get_position(player) * 1000));
        if (libvlc_media_player_get_state(player) == libvlc_Error)
            setText(T("Could not decode file", "تعذّر تشغيل الملف"));
    }
    void toggle() {
        if (!player)
            return;
        if (libvlc_media_player_get_state(player) == libvlc_Ended)
            play(current);
        else
            libvlc_media_player_pause(player);
    }
    void jump(int position) {
        if (player && libvlc_media_player_is_seekable(player))
            libvlc_media_player_set_position(player, position / 1000.f);
    }
};
} // namespace Suite
