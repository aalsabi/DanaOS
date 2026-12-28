// QEMU 2D VirtIO only. Upload from our own software GBM allocation into
// the secondary GPU context. Never map a client-supplied DMA-BUF.
#include <linux/dma-buf.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <errno.h>
#include <stdlib.h>
#include <wlr/render/dmabuf.h>

static bool dana_sync_read(int fd, uint64_t phase) {
    struct dma_buf_sync args = { .flags = phase | DMA_BUF_SYNC_READ };
    int ret;
    do {
        ret = ioctl(fd, DMA_BUF_IOCTL_SYNC, &args);
    } while (ret < 0 && (errno == EINTR || errno == EAGAIN));
    return ret == 0;
}

static struct wlr_texture *dana_upload(struct wlr_renderer *renderer, struct wlr_buffer *src) {
    struct wlr_dmabuf_attributes d = {0};
    if (!dana_gbm_buffer(src) || !wlr_buffer_get_dmabuf(src, &d) || d.n_planes != 1 ||
            d.width <= 0 || d.height <= 0 || d.width != src->width || d.height != src->height ||
            d.width > 16384 || d.height > 16384 || d.stride[0] < 4U * d.width ||
            (d.modifier != DRM_FORMAT_MOD_LINEAR && d.modifier != DRM_FORMAT_MOD_INVALID) ||
            (d.format != DRM_FORMAT_XRGB8888 && d.format != DRM_FORMAT_ARGB8888))
        return NULL;
    uint64_t len = d.offset[0] + (uint64_t)d.height * d.stride[0];
    int fd = d.fd[0];
    struct stat st;
    if (fstat(fd, &st) || st.st_size <= 0 || len > (uint64_t)st.st_size || len > SIZE_MAX)
        return NULL;
    uint8_t *map = mmap(NULL, len, PROT_READ, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED)
        return NULL;
    struct wlr_texture *tex = NULL;
    if (dana_sync_read(fd, DMA_BUF_SYNC_START)) {
        tex = wlr_texture_from_pixels(renderer, d.format, d.stride[0],
            d.width, d.height, map + d.offset[0]);
        if (!dana_sync_read(fd, DMA_BUF_SYNC_END) && tex) {
            wlr_texture_destroy(tex);
            tex = NULL;
        }
    }
    munmap(map, len);
    return tex;
}
