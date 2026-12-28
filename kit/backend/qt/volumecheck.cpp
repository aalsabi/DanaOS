#include "volumecheck.hpp"
#include <algorithm>
#include <QCryptographicHash>
#include <bit>
#include <vector>
#include <set>
#include <optional>
#include <array>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

namespace DK::VolumeCheck {
namespace {
using Block = std::array<uint8_t, 4096>;
using enum Result;
uint16_t u16(const uint8_t *p) {
    return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}
uint32_t u32(const uint8_t *p) {
    return u16(p) | (uint32_t(u16(p + 2)) << 16);
}
uint64_t u64(const uint8_t *p) {
    return u32(p) | (uint64_t(u32(p + 4)) << 32);
}
struct Patch {
    uint64_t pos;
    uint8_t before, after;
    bool operator==(const Patch &) const = default;
};
struct Reader {
    int fd;
    uint64_t size;
    std::optional<Patch> patch{};
    bool read(uint64_t offset, Block &block, size_t bytes) const {
        if (!(bytes <= block.size() && offset <= size && bytes <= size - offset &&
              pread(fd, block.data(), bytes, offset) == static_cast<ssize_t>(bytes)))
            return false;
        if (patch && patch->pos >= offset && patch->pos - offset < bytes) {
            if (block[patch->pos - offset] != patch->before)
                return false;
            block[patch->pos - offset] = patch->after;
        }
        return true;
    }
};
// The NILFS on-disk format stores an uncomplemented CRC seeded by s_crc_seed.
uint32_t crc32le(uint32_t crc, const uint8_t *p, size_t len) {
    static constexpr auto table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t n = 0; n < t.size(); ++n) {
            auto c = n;
            for (int b = 0; b < 8; ++b)
                c = (c >> 1) ^ ((c & 1) ? 0xedb88320U : 0);
            t[n] = c;
        }
        return t;
    }();
    for (size_t i = 0; i < len; ++i)
        crc = (crc >> 8) ^ table[(crc ^ p[i]) & 255];
    return crc;
}
bool validSuper(Block sb) {
    const size_t bytes = u16(&sb[8]);
    if (u32(&sb[0]) != 2 || u16(&sb[6]) != 0x3434 || bytes < 256 || bytes > 1024)
        return false;
    auto stored = u32(&sb[16]);
    std::fill_n(&sb[16], 4, 0);
    return crc32le(u32(&sb[12]), sb.data(), bytes) == stored;
}
Result checkNilfs(const Reader &disk) {
    Block sb{}, copy{}, data{};
    if (!disk.read(1024, sb, 1024) || !disk.read((disk.size & ~4095ULL) - 4096, copy, 1024))
        return Incomplete;
    if (!validSuper(sb) || !validSuper(copy) || memcmp(&sb[152], &copy[152], 16) != 0)
        return InvalidMetadata;
    if (u64(&copy[56]) > u64(&sb[56]) ||
        (u64(&copy[56]) == u64(&sb[56]) && u64(&copy[104]) > u64(&sb[104])))
        sb.swap(copy);
    const uint32_t shift = u32(&sb[20]);
    if (shift > 2 || u64(&sb[272]) != 0)
        return Incomplete;
    const uint32_t bs = 1024U << shift, seed = u32(&sb[12]);
    const auto last = u64(&sb[64]), size = u64(&sb[32]);
    if ((u16(&sb[116]) & 3) != 1 || size > disk.size || size < bs || last < u64(&sb[40]) ||
        last >= size / bs)
        return InvalidMetadata;
    if (!disk.read(last * bs, data, bs))
        return Incomplete;
    const auto blocks = u32(&data[40]), summary = u32(&data[48]);
    if (u32(&data[8]) != 0x1eaffa11 || !(u16(&data[14]) & 4) || u64(&data[16]) != u64(&sb[72]) ||
        blocks < 2 || blocks > size / bs - last || blocks > u32(&sb[48]) || summary < 64 ||
        summary > uint64_t(blocks - 1) * bs)
        return InvalidMetadata;
    if (uint64_t(blocks) * bs > 128 * 1024 * 1024)
        return Incomplete;
    const uint32_t wantData = u32(&data[0]), wantSummary = u32(&data[4]);
    uint32_t sumData = seed, sumSummary = seed;
    for (uint32_t n = 0; n < blocks; ++n) {
        if (n && !disk.read((last + n) * bs, data, bs))
            return Incomplete;
        const auto skip = n ? 0U : 4U;
        sumData = crc32le(sumData, &data[skip], bs - skip);
        if (n * bs < summary)
            sumSummary =
                crc32le(sumSummary, &data[2 * skip], std::min(bs, summary - n * bs) - 2 * skip);
    }
    const auto rootBytes = u16(&data[4]);
    return sumData == wantData && sumSummary == wantSummary && rootBytes >= 16 && rootBytes <= bs &&
                   crc32le(seed, &data[4], rootBytes - 4) == u32(&data[0])
               ? ValidMetadata
               : InvalidMetadata;
}
// ECMA-167 descriptor tag checksum, location and CRC-16 (initial value 0).
bool descriptor(const Block &data, uint32_t sector, uint32_t bs) {
    auto len = u16(&data[10]);
    if (len > bs - 16 || u32(&data[12]) != sector || (u16(&data[2]) != 2 && u16(&data[2]) != 3))
        return false;
    uint8_t sum = 0;
    for (int i = 0; i < 16; ++i)
        if (i != 4)
            sum += data[i];
    if (sum != data[4])
        return false;
    uint16_t crc = 0;
    for (int i = 16; i < 16 + len; ++i) {
        crc ^= uint16_t(data[i]) << 8;
        for (int j = 0; j < 8; ++j)
            crc = (crc << 1) ^ ((crc & 0x8000) ? 0x1021 : 0);
    }
    return crc == u16(&data[8]);
}
Result checkUdf(const Reader &disk) {
    Block anchor{}, data{};
    uint32_t bs = 0;
    for (uint32_t size : {512U, 1024U, 2048U, 4096U}) {
        if (disk.read(256 * size, anchor, size) && u16(&anchor[0]) == 2 && u32(&anchor[12]) == 256) {
            bs = size;
            break;
        }
    }
    if (!bs)
        return Incomplete;
    if (!descriptor(anchor, 256, bs) || u16(&anchor[10]) < 16)
        return InvalidMetadata;
    const auto sectors = disk.size / bs;
    bool backup = false;
    for (auto n : {sectors - 257, sectors - 1}) {
        if (n <= 256 || n > UINT32_MAX || !disk.read(n * bs, data, bs))
            continue;
        if (u16(&data[0]) == 2) {
            if (!descriptor(data, n, bs) || u16(&data[10]) < 16 ||
                memcmp(&data[16], &anchor[16], 16) != 0)
                return InvalidMetadata;
            backup = true;
        }
    }
    if (!backup)
        return Incomplete;
    uint32_t integrity = 0, integritySize = 0;
    for (int offset : {16, 24}) {
        const uint32_t extent = u32(&anchor[offset]), start = u32(&anchor[offset + 4]);
        if (!extent || extent % bs || uint64_t(start) + extent / bs > sectors)
            return InvalidMetadata;
        if (extent / bs > 512)
            return Incomplete;
        bool primary = false, logical = false, partition = false, end = false;
        for (uint32_t i = 0; i < extent / bs; ++i) {
            const uint64_t sector = uint64_t(start) + i;
            if (sector > UINT32_MAX || !disk.read(sector * bs, data, bs))
                return Incomplete;
            if (!descriptor(data, sector, bs))
                return InvalidMetadata;
            const auto id = u16(&data[0]), len = u16(&data[10]);
            if (id == 8) {
                end = true;
                break;
            }
            if (id == 1)
                primary = len >= 496;
            if (id == 5)
                partition = len >= 180 && uint64_t(u32(&data[188])) + u32(&data[192]) <= sectors;
            if (id == 6) {
                if (len < 424 || u32(&data[212]) != bs)
                    return InvalidMetadata;
                auto position = u32(&data[436]), bytes = u32(&data[432]);
                if (integrity && (position != integrity || bytes != integritySize))
                    return InvalidMetadata;
                integrity = position;
                integritySize = bytes;
                logical = true;
            }
        }
        if (!(end && primary && partition && logical))
            return InvalidMetadata;
    }
    if (!integrity || !integritySize || integritySize % bs ||
        uint64_t(integrity) + integritySize / bs > sectors)
        return InvalidMetadata;
    if (integritySize / bs > 1024)
        return Incomplete;
    bool seen = false, closed = false;
    for (uint32_t i = 0; i < integritySize / bs; ++i) {
        const uint64_t sector = uint64_t(integrity) + i;
        if (sector > UINT32_MAX || !disk.read(sector * bs, data, bs))
            return Incomplete;
        if (std::all_of(data.begin(), data.begin() + bs, [](auto v) { return v == 0; }))
            break;
        if (!descriptor(data, sector, bs))
            return InvalidMetadata;
        if (u16(&data[0]) == 8)
            break;
        if (u16(&data[0]) != 9 || u16(&data[10]) < 64)
            return InvalidMetadata;
        if (u32(&data[32]))
            return Incomplete;
        seen = true;
        closed = u32(&data[28]) == 1;
    }
    return seen && closed ? ValidMetadata : InvalidMetadata;
}
// Require a single independently corroborated correction. No replay, state-bit
// clearing, reformatting or substitution of a potentially stale checkpoint.
std::optional<Patch> difference(uint64_t off, const Block &bad, const Block &good, size_t count) {
    std::optional<Patch> out;
    for (size_t i = 0; i < count; ++i) {
        if (bad[i] == good[i])
            continue;
        if (out || !std::has_single_bit(unsigned(bad[i] ^ good[i])))
            return {};
        out = Patch{off + i, bad[i], good[i]};
    }
    return out;
}
std::optional<Patch> nilfsCorrection(const Reader &d) {
    uint64_t off = (d.size & ~4095ULL) - 4096;
    Block a{}, b{};
    if (!d.read(1024, a, 1024) || !d.read(off, b, 1024) || validSuper(a) == validSuper(b))
        return {};
    if (!validSuper(a)) {
        a.swap(b);
        off = 1024;
    }
    if (u16(&a[8]) != 280 || u64(&a[32]) != d.size)
        return {};
    // Checkpoints, state and timestamps legitimately differ. Only restore one
    // differing static byte if it also restores the original stored CRC.
    std::optional<Patch> found;
    for (size_t i = 0; i < 280; i++) {
        if ((i >= 16 && i < 20) || (i >= 56 && i < 140) || i >= 168)
            continue;
        auto mask = unsigned(a[i] ^ b[i]);
        if (!std::has_single_bit(mask))
            continue;
        auto trial = b;
        trial[i] = a[i];
        if (!validSuper(trial))
            continue;
        if (found)
            return {};
        found = Patch{off + i, b[i], a[i]};
    }
    return found;
}
uint32_t sectorSize(const Reader &d) {
    Block a{};
    for (uint32_t size : {512U, 1024U, 2048U, 4096U})
        if (d.size % size == 0 && d.size / size > 512 && d.size / size <= UINT32_MAX &&
            d.read(256 * size, a, size) && u16(a.data()) == 2 && u16(&a[10]) >= 16 &&
            descriptor(a, 256, size))
            return size;
    return 0;
}
void relocate(Block &b, uint32_t sector) {
    for (unsigned j = 0; j < 4; j++)
        b[12 + j] = sector >> (8 * j);
    b[4] = 0;
    uint8_t sum = 0;
    for (int i = 0; i < 16; i++)
        sum += b[i];
    b[4] = sum;
}
std::optional<Patch> udfCorrection(const Reader &d) {
    auto bs = sectorSize(d);
    if (!bs)
        return {};
    Block anchor{}, a{}, b{};
    if (!d.read(256 * bs, anchor, bs))
        return {};
    const auto sectorCount = d.size / bs;
    auto start = u32(&anchor[20]), reserve = u32(&anchor[28]), len = u32(&anchor[16]);
    if (len != u32(&anchor[24]) || len % bs || len / bs > 512 || start < 32 || reserve <= 256 ||
        uint64_t(start) + len / bs > reserve || uint64_t(reserve) + len / bs >= sectorCount)
        return {};
    // Validate the anchor independently before trusting its extent addresses.
    if (!d.read(d.size - bs, b, bs) || u16(b.data()) != 2 || !descriptor(b, sectorCount - 1, bs) ||
        u16(&b[10]) < 16 || memcmp(&b[16], &anchor[16], 16))
        return {};
    std::optional<Patch> fix;
    for (uint32_t i = 0; i < len / bs; i++) {
        if (!d.read(uint64_t(start + i) * bs, a, bs) || !d.read(uint64_t(reserve + i) * bs, b, bs))
            return {};
        bool av = descriptor(a, start + i, bs), bv = descriptor(b, reserve + i, bs);
        if (!av && !bv)
            return {};
        auto target = reserve + i;
        if (!av) {
            target = start + i;
            a.swap(b);
        }
        relocate(a, target);
        const auto used = 16U + u16(&a[10]);
        if (!av || !bv) {
            if (fix || u16(a.data()) < 1 || u16(a.data()) > 8)
                return {};
            fix = difference(uint64_t(target) * bs, b, a, used);
            if (!fix)
                return {};
        } else if (memcmp(a.data(), b.data(), used))
            return {};
        if (u16(a.data()) == 8)
            return fix;
    }
    return {};
}
// Resolve direct and B-tree block maps. DAT uses physical addresses.
// The checkpoint and usage files store virtual addresses translated via DAT.
struct Nilfs {
    const Reader &d;
    uint32_t bs;
    uint64_t limit;
    Block root{};
    bool load(uint64_t n, Block &blk) const { return n > 0 && n < limit && d.read(n * bs, blk, bs); }
    uint64_t translate(uint64_t addr) const {
        if (!addr || addr > limit * 8)
            return 0;
        const uint64_t group = addr / (bs * 8), per = bs / 4, stride = 1 + 8 * 32;
        auto index = (group / per) * (1 + per * stride) + 1 + (group % per) * stride + 1 +
                     (addr % (bs * 8)) / (bs / 32);
        Block dat{};
        if (!load(lookup(0, index), dat))
            return 0;
        return u64(&dat[(addr % (bs / 32)) * 32]);
    }
    uint64_t lookup(unsigned file, uint64_t key) const {
        const auto *map = &root[16 + 128 * file + 56];
        auto physical = [&](uint64_t n) { return file ? translate(n) : n; };
        if (!map[0])
            return key < 6 ? physical(u64(map + 8 + key * 8)) : 0;
        if (map[0] != 1 || !map[1] || map[1] >= 14)
            return 0;
        Block node{};
        bool inner = false;
        for (unsigned level = map[1]; level; --level) {
            auto count = u16(map + 2);
            unsigned cap = inner ? (bs - 16) / 16 : 3;
            auto keys = map + (inner ? 16 : 8);
            if (!count || count > cap || map[1] != level || u64(keys) > key)
                return 0;
            unsigned i = 0;
            while (i + 1 < count && u64(keys + 8 * (i + 1)) <= key)
                i++;
            auto ptr = physical(u64(keys + 8 * (cap + i)));
            if (level == 1)
                return u64(keys + i * 8) == key ? ptr : 0;
            if (!load(ptr, node))
                return 0;
            map = node.data();
            inner = true;
        }
        return 0;
    }
    bool segment(uint64_t block, uint64_t end, uint32_t seed, uint64_t last, bool &found,
                 uint64_t &checked, const Progress &progress) const {
        Block data{};
        while (block < end) {
            if (!load(block, data) || u32(&data[8]) != 0x1eaffa11 || u16(&data[12]) != 64)
                return false;
            auto n = u32(&data[40]), sumbytes = u32(&data[48]);
            auto flags = u16(&data[14]);
            auto want = u32(data.data()), summary = u32(&data[4]);
            if (n < 2 || n > end - block || sumbytes < 64 || sumbytes > uint64_t(n - 1) * bs)
                return false;
            uint32_t crc = seed, sc = seed;
            for (uint64_t i = 0; i < n; i++) {
                if (i && !load(block + i, data))
                    return false;
                if (i % 256 == 0 && progress && !progress(0))
                    return false;
                auto skip = i ? 0u : 4u;
                crc = crc32le(crc, &data[skip], bs - skip);
                if (i * bs < sumbytes)
                    sc = crc32le(sc, &data[skip * 2],
                                 std::min<uint64_t>(bs, sumbytes - i * bs) - skip * 2);
            }
            if (crc != want || sc != summary)
                return false;
            if (flags & 4) {
                const auto bytes = u16(&data[4]);
                if (bytes != 400 || crc32le(seed, &data[4], bytes - 4) != u32(data.data()))
                    return false;
            }
            if (block == last)
                found = true;
            block += n;
            ++checked;
        }
        return true;
    }
};
State deepNilfs(const Reader &d, uint64_t &checked, const Progress &progress) {
    Block a{}, b{}, data{};
    if (!d.read(1024, a, 1024) || !d.read((d.size & ~4095ULL) - 4096, b, 1024))
        return State::Unsupported;
    if (memcmp(&a[20], &b[20], 36) || memcmp(&a[140], &b[140], 28) || u32(&a[12]) != u32(&b[12]))
        return State::Unsafe;
    if (u64(&b[56]) > u64(&a[56]) || (u64(&b[56]) == u64(&a[56]) && u64(&b[104]) > u64(&a[104])))
        a.swap(b);
    if (u16(&a[144]) != 128 || u16(&a[146]) != 32 || u16(&a[148]) != 192 || u16(&a[150]) != 16 ||
        u16(&a[116]) != 1 || u64(&a[32]) != d.size || u64(&a[264]) > 1 || u32(&a[20]) > 2)
        return State::Unsupported;
    const auto bs = 1024U << u32(&a[20]), stride = u32(&a[48]);
    const auto count = u64(&a[24]), last = u64(&a[64]), first = u64(&a[40]), cno = u64(&a[56]);
    Nilfs fs{d, bs, d.size / bs};
    if (stride < 16 || !count || count > fs.limit / stride || first >= stride || !cno ||
        !fs.load(last, data) || u64(&data[56]) != cno || !fs.load(last + u32(&data[40]) - 1, fs.root) ||
        u16(&fs.root[4]) != 400)
        return State::Unsafe;
    auto n = fs.lookup(1, cno / (bs / 192));
    if (!fs.load(n, data))
        return State::Unsafe;
    auto cp = &data[(cno % (bs / 192)) * 192];
    if (u32(cp) & 2 || u64(cp + 24) != cno)
        return State::Unsafe;
    if (!fs.load(fs.lookup(2, 0), data))
        return State::Unsafe;
    auto free = u64(&data[0]), dirty = u64(&data[8]);
    if (free > count || dirty != count - free)
        return State::Unsafe;
    bool found = false;
    uint64_t used = 0, prev = 0;
    for (uint64_t i = 0; i < count; i++) {
        auto page = (i + 2) / (bs / 16);
        if (page != prev) {
            prev = page;
            auto p = fs.lookup(2, page);
            if (!p)
                data.fill(0);
            else if (!fs.load(p, data))
                return State::Unsafe;
        }
        auto entry = &data[(i + 2) % (bs / 16) * 16];
        auto blocks = u32(entry + 8), flags = u32(entry + 12);
        if (flags & ~3u || blocks > stride || (blocks && !(flags & 2)))
            return State::Unsafe;
        if (flags & 2)
            used++;
        if (!blocks)
            continue;
        auto start = i ? i * stride : first;
        if (start + blocks > (i + 1) * stride ||
            !fs.segment(start, start + blocks, u32(&a[12]), last, found, checked, progress))
            return State::Unsafe;
    }
    return found && dirty == used ? State::Clean : State::Unsafe;
}
// UDF random-access volumes, physical type-1 partition. Start with the
// on-disk free bitmap. Claim each reachable extent exactly once, then require
// complete coverage and agreement with the logical volume integrity record.
struct Udf {
    const Reader &d;
    uint32_t bs, base = 0, count = 0;
    std::vector<uint8_t> bitmap{};
    uint64_t claimed = 0;
    bool read(uint32_t block, Block &buf) const {
        return block < count && d.read((uint64_t(base) + block) * bs, buf, bs);
    }
    bool claim(uint32_t block, uint32_t n) {
        if (!n || block >= count || n > count - block)
            return false;
        for (uint32_t j = block; j < block + n; j++) {
            auto &v = bitmap[j / 8];
            auto bit = 1U << (j % 8);
            if (v & bit)
                return false;
            v |= bit;
        }
        claimed += n;
        return true;
    }
    struct Ref {
        uint32_t pos, parent;
        bool directory, system;
    };
    std::vector<Ref> queue{};
    State walk(uint64_t &checked, const Progress &progress) {
        std::set<uint32_t> seen;
        for (size_t i = 0; i < queue.size(); ++i) {
            if (progress && !progress(0))
                return State::Cancelled;
            auto ref = queue[i];
            auto pos = ref.pos;
            if (!seen.insert(pos).second)
                return State::Unsupported;
            Block b{};
            if (!claim(pos, 1) || !read(pos, b) || !descriptor(b, pos, bs))
                return State::Unsafe;
            auto tag = u16(b.data());
            if (tag != 261 && tag != 266)
                return State::Unsupported;
            auto hdr = tag == 261 ? 176U : 216U;
            auto kind = b[27];
            if (ref.directory ? (kind != (ref.system ? 13 : 4)) : (kind != 5 && kind != 12))
                return State::Unsupported;
            auto mode = u16(&b[34]) & 7;
            auto bytes = u64(&b[56]);
            auto extra = u32(&b[hdr - 8]), len = u32(&b[hdr - 4]);
            if (hdr + uint64_t(extra) + len != 16U + u16(&b[10]) || bytes > d.size)
                return State::Unsafe;
            if (tag == 266 && u32(&b[152]))
                return State::Unsupported;
            if (ref.directory && bytes > 16 * 1024 * 1024)
                return State::Unsupported;
            const auto *ad = &b[0] + hdr + extra;
            std::vector<uint8_t> dir;
            std::vector<uint32_t> locations;
            if (mode == 3) {
                if (bytes != len)
                    return State::Unsafe;
                if (ref.directory) {
                    dir.assign(ad, ad + len);
                    locations.push_back(pos);
                }
            } else {
                uint32_t step = mode == 0 ? 8 : 16;
                if (mode > 1 || len % step)
                    return State::Unsupported;
                uint64_t total = 0;
                for (uint32_t j = 0; j < len; j += step) {
                    auto size = u32(ad + j), extent = u32(ad + j + 4);
                    if ((size >> 30) || (mode == 1 && u16(ad + j + 8)))
                        return State::Unsupported;
                    if (!claim(extent, (size + bs - 1) / bs))
                        return State::Unsafe;
                    total += size;
                    if (ref.directory) {
                        if (total > bytes || dir.size() % bs)
                            return State::Unsafe;
                        for (uint32_t k = 0; k < size; k += bs) {
                            Block sector{};
                            if (!read(extent + k / bs, sector))
                                return State::Unsafe;
                            locations.push_back(extent + k / bs);
                            dir.insert(dir.end(), sector.begin(),
                                       sector.begin() + std::min(bs, size - k));
                        }
                    }
                }
                if (total != bytes)
                    return State::Unsafe;
            }
            checked++;
            if (!ref.directory)
                continue;
            bool parent = false;
            for (size_t j = 0; j < dir.size();) {
                const auto *fid = dir.data() + j;
                if (dir.size() - j < 38)
                    return State::Unsafe;
                auto size = (38u + fid[19] + u16(fid + 36) + 3) & ~3u;
                if (size > dir.size() - j || size > 4096 || u16(fid) != 257 ||
                    16u + u16(fid + 10) != size)
                    return State::Unsafe;
                Block rec{};
                memcpy(rec.data(), fid, size);
                if (!descriptor(rec, locations[j / bs], size))
                    return State::Unsafe;
                j += size;
                if (fid[18] & 4)
                    continue;
                auto target = u32(fid + 24);
                if (u16(fid + 28) || u32(fid + 20) != bs || target >= count)
                    return State::Unsafe;
                if (fid[18] & 8) {
                    if (parent || target != ref.parent)
                        return State::Unsafe;
                    parent = true;
                } else {
                    if (!fid[19] || queue.size() >= 1000000)
                        return State::Unsupported;
                    queue.push_back({target, pos, bool(fid[18] & 2), false});
                }
            }
            if (!parent)
                return State::Unsafe;
        }
        return State::Clean;
    }
    State check(uint64_t &checked, const Progress &progress) {
        Block a{}, b{}, v{};
        if (!bs || !d.read(256 * bs, a, bs))
            return State::Unsupported;
        auto start = u32(&a[20]), reserve = u32(&a[28]), len = u32(&a[16]);
        if (len != u32(&a[24]) || uint64_t(start) + len / bs > reserve)
            return State::Unsupported;
        uint32_t fsd = 0, integrity = 0, amount = 0, map = 0, mapLen = 0, number = 0;
        for (uint32_t i = 0; i < len / bs; i++) {
            if (!d.read(uint64_t(start + i) * bs, b, bs) || !d.read(uint64_t(reserve + i) * bs, v, bs))
                return State::Unsafe;
            relocate(v, start + i);
            if (memcmp(v.data(), b.data(), 16 + u16(&b[10])))
                return State::Unsafe;
            auto id = u16(b.data());
            if (id == 8)
                break;
            if (id == 5) {
                if (count || u16(&b[10]) < 180)
                    return State::Unsupported;
                base = u32(&b[188]);
                count = u32(&b[192]);
                mapLen = u32(&b[64]);
                map = u32(&b[68]);
                if (!base || !count || u16(&b[22]) != number || uint64_t(base) + count > reserve ||
                    uint64_t(start) + len / bs > base)
                    return State::Unsupported;
            }
            if (id == 6) {
                if (integrity || u16(&b[10]) < 430 || u32(&b[264]) != 6 || u32(&b[268]) != 1 ||
                    b[440] != 1 || b[441] != 6 || u16(&b[444]) || u16(&b[256]) || u32(&b[248]) != bs)
                    return State::Unsupported;
                fsd = u32(&b[252]);
                integrity = u32(&b[436]);
                amount = u32(&b[432]) / bs;
            }
        }
        if (!count || !mapLen || !amount || uint64_t(integrity) + amount > base || count > 536870912 ||
            mapLen > 67112960 || !read(map, b))
            return State::Unsupported;
        auto mapBytes = (count + 7) / 8;
        if (u16(b.data()) != 264 || !descriptor(b, map, bs) || u16(&b[10]) < 8 ||
            u32(&b[16]) != count || u32(&b[20]) != mapBytes || mapLen < 24 + mapBytes || mapLen % bs ||
            mapLen / bs > count || map > count - mapLen / bs)
            return State::Unsafe;
        bitmap.resize(mapBytes);
        if (pread(d.fd, bitmap.data(), mapBytes, (uint64_t(base) + map) * bs + 24) != ssize_t(mapBytes))
            return State::Unsupported;
        uint32_t free = 0;
        if (count % 8)
            bitmap.back() &= (1u << (count % 8)) - 1;
        for (auto x : bitmap)
            free += std::popcount(x);
        if (!claim(map, mapLen / bs) || !claim(fsd, 1) || !read(fsd, b) || u16(b.data()) != 256 ||
            !descriptor(b, fsd, bs) || u16(&b[10]) < 464 || u32(&b[400]) != bs || u16(&b[408]))
            return State::Unsafe;
        auto root = u32(&b[404]);
        queue.push_back({root, root, true, false});
        if (u32(&b[464])) {
            auto stream = u32(&b[468]);
            if (u32(&b[464]) != bs || u16(&b[472]))
                return State::Unsupported;
            queue.push_back({stream, stream, true, true});
        }
        uint32_t available = UINT32_MAX, files = 0, dirs = 0;
        for (uint32_t i = 0; i < amount; i++) {
            if (!d.read(uint64_t(integrity + i) * bs, b, bs))
                return State::Unsafe;
            if (u16(b.data()) != 9)
                break;
            if (u32(&b[72]) != 1 || u32(&b[84]) != count || u16(&b[10]) < 112)
                return State::Unsupported;
            available = u32(&b[80]);
            files = u32(&b[120]);
            dirs = u32(&b[124]);
        }
        if (available != free)
            return State::Unsafe;
        auto result = walk(checked, progress);
        if (result != State::Clean)
            return result;
        if (claimed + free != count)
            return State::Unsafe;
        for (auto &entry : queue)
            if (!entry.system) {
                auto &n = entry.directory ? dirs : files;
                if (!n)
                    return State::Unsafe;
                n--;
            }
        return !files && !dirs ? State::Clean : State::Unsafe;
    }
};
State validate(const Reader &disk, bool nilfs, uint64_t &checked, const Progress &progress) {
    auto meta = nilfs ? checkNilfs(disk) : checkUdf(disk);
    if (meta != ValidMetadata)
        return meta == Incomplete ? State::Unsupported : State::Unsafe;
    return nilfs ? deepNilfs(disk, checked, progress)
                 : Udf{disk, sectorSize(disk)}.check(checked, progress);
}
} // namespace

Report inspect(int fd, uint64_t bytes, bool nilfs, const QByteArray &approval, Progress progress) {
    using enum State;
    Report report;
    auto done = [&](State state) {
        report.state = state;
        return report;
    };
    int flags = fcntl(fd, F_GETFL);
    bool write = !approval.isEmpty();
    if (flags < 0 || (flags & O_ACCMODE) != (write ? O_RDWR : O_RDONLY) ||
        flags & (O_APPEND | O_DIRECT) || bytes < 1024 * 1024 || bytes > INT64_MAX)
        return done(Unsupported);
    Reader disk{fd, bytes};
    bool cancelled = false;
    Progress advance = [&](int p) {
        if (!cancelled && progress && !progress(p))
            cancelled = true;
        return !cancelled;
    };
    if (!advance(0))
        return done(Cancelled);
    disk.patch = nilfs ? nilfsCorrection(disk) : udfCorrection(disk);
    auto status = validate(disk, nilfs, report.checked, advance);
    if (cancelled)
        return done(Cancelled);
    // Read every byte, including unused space. Bind any subsequent approval
    // to the actual bytes and the proposed change, not a reusable device path.
    QCryptographicHash original(QCryptographicHash::Sha256), expected(QCryptographicHash::Sha256);
    QByteArray buffer(1024 * 1024, Qt::Uninitialized);
    for (uint64_t off = 0; off < bytes;) {
        auto n = std::min<uint64_t>(buffer.size(), bytes - off);
        if (pread(fd, buffer.data(), n, off) != ssize_t(n))
            return done(Unsupported);
        original.addData(QByteArrayView(buffer.data(), n));
        if (write && disk.patch) {
            auto p = *disk.patch;
            if (p.pos >= off && p.pos - off < n) {
                if (uint8_t(buffer[p.pos - off]) != p.before)
                    return done(Changed);
                buffer[p.pos - off] = char(p.after);
            }
            expected.addData(QByteArrayView(buffer.data(), n));
        }
        off += n;
        if (!advance(int(double(off) / bytes * (write ? 49 : 100))))
            return done(Cancelled);
    }
    if (status != Clean)
        return done(status);
    if (!disk.patch)
        return done(write ? Changed : Clean);
    auto p = *disk.patch;
    report.stamp = original.result() + QByteArray::number(p.pos) + char(p.before) + char(p.after);
    if (!write)
        return done(Repairable);
    uint8_t current = 0;
    if (report.stamp != approval || pread(fd, &current, 1, p.pos) != 1 || current != p.before)
        return done(Changed);
    disk.patch.reset();
    auto confirm = [&](const QByteArray &want) {
        QCryptographicHash test(QCryptographicHash::Sha256);
        for (uint64_t off = 0; off < bytes;) {
            auto n = std::min<uint64_t>(buffer.size(), bytes - off);
            if (pread(fd, buffer.data(), n, off) != ssize_t(n))
                return false;
            test.addData(QByteArrayView(buffer.data(), n));
            off += n;
            if (progress)
                progress(50 + int(double(off) / bytes * 50));
        }
        return test.result() == want;
    };
    if (pwrite(fd, &p.after, 1, p.pos) != 1)
        return done(WriteError);
    report.checked = 0;
    if (fsync(fd) == 0 && validate(disk, nilfs, report.checked, {}) == Clean &&
        confirm(expected.result()))
        return done(Repaired);
    // Restore the original byte on verification failure. A failing device may
    // also reject rollback, in which case explicitly report an uncertain state.
    return done(pwrite(fd, &p.before, 1, p.pos) == 1 && fsync(fd) == 0 && confirm(original.result())
                    ? RolledBack
                    : WriteError);
}

Result verify(int fd, uint64_t bytes, bool nilfs) {
    auto flags = fcntl(fd, F_GETFL);
    if (flags < 0 || (flags & O_ACCMODE) != O_RDONLY || bytes < 1024 * 1024 || bytes > INT64_MAX)
        return Incomplete;
    if ((flags & O_DIRECT) && fcntl(fd, F_SETFL, flags & ~O_DIRECT) < 0)
        return Incomplete;
    return nilfs ? checkNilfs({fd, bytes}) : checkUdf({fd, bytes});
}
} // namespace DK::VolumeCheck
