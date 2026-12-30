// FIFA 10: every shader in the player's game files, for ReGPU to compile on the first start (Host::staticShaders). From UCL 06-07 /
// Euro 2008's finder; new here is where the effects are: data0.big holds data/fifarna/shader.big (88 .fxo) and shaderboot.big (15), each one a
// BIG4 archive packed as "chunkzip": u32 full size, u32 chunk size, then per chunk u32 packed size + zlib data. Together 354 shader containers
// (0x102A1100 pixel, 0x102A1101 vertex). The list is saved in <cache>\\regpu_d3d12\\fifa10_static_shaders.bin (the player's own game data, on the
// player's PC), so only the first start searches. A disc image (.iso) is read in place (fifa10_iso.cpp).
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "regpu/regpu.h"
#include "gpu/ucode.h"
#include "mk9_iso.h"

std::wstring Mk9GameImage(); // fifa10_iso.cpp: the game's disc image (.iso), or empty

namespace fs = std::filesystem;


namespace
{
// ---------------------------------------------------------------- RefPack (EA's LZ77, "QFS"), bounds-checked
bool RefPack(const uint8_t* src, size_t n, std::vector<uint8_t>& out)
{
    if (n < 5)
        return false;
    const unsigned hdr = unsigned(src[0]) << 8 | src[1];
    if ((hdr & 0x1FFF) != 0x10FB && (hdr & 0x1FFF) != 0x11FB)
        return false;
    size_t p = 2;
    const bool big = (hdr & 0x8000) != 0;
    const size_t w = big ? 4 : 3;
    if (hdr & 0x0100)
        p += w; // compressed size
    if (p + w > n)
        return false;
    size_t size = 0;
    for (size_t k = 0; k < w; k++)
        size = size << 8 | src[p + k];
    p += w;
    if (size == 0 || size > 0x4000000)
        return false;
    out.clear();
    out.reserve(size);
    auto copyLit = [&](size_t lit) {
        if (p + lit > n || out.size() + lit > size)
            return false;
        out.insert(out.end(), src + p, src + p + lit);
        p += lit;
        return true;
    };
    while (p < n)
    {
        const uint8_t b0 = src[p];
        size_t lit, len, off;
        if (b0 < 0x80)
        {
            if (p + 2 > n) return false;
            const uint8_t b1 = src[p + 1];
            p += 2;
            lit = b0 & 3; len = ((b0 & 0x1C) >> 2) + 3; off = ((b0 & 0x60) << 3) + b1 + 1;
        }
        else if (b0 < 0xC0)
        {
            if (p + 3 > n) return false;
            const uint8_t b1 = src[p + 1], b2 = src[p + 2];
            p += 3;
            lit = (b1 >> 6) & 3; len = (b0 & 0x3F) + 4; off = ((b1 & 0x3F) << 8) + b2 + 1;
        }
        else if (b0 < 0xE0)
        {
            if (p + 4 > n) return false;
            const uint8_t b1 = src[p + 1], b2 = src[p + 2], b3 = src[p + 3];
            p += 4;
            lit = b0 & 3; len = ((b0 & 0x0C) << 6) + b3 + 5; off = ((b0 & 0x10) << 12) + (b1 << 8) + b2 + 1;
        }
        else if (b0 < 0xFC)
        {
            p += 1;
            if (!copyLit(((b0 & 0x1F) << 2) + 4)) return false;
            continue;
        }
        else
        {
            p += 1;
            if (!copyLit(b0 & 3)) return false;
            break;
        }
        if (!copyLit(lit) || off > out.size() || out.size() + len > size)
            return false;
        for (size_t k = 0; k < len; k++)
            out.push_back(out[out.size() - off]);
    }
    return out.size() == size;
}

// ---------------------------------------------------------------- zlib / deflate (RFC 1950, 1951), bounds-checked
struct Bits
{
    const uint8_t* p; const uint8_t* end; uint32_t hold = 0; int have = 0; bool bad = false;
    uint32_t get(int n)
    {
        while (have < n)
        {
            if (p >= end) { bad = true; return 0; }
            hold |= uint32_t(*p++) << have; have += 8;
        }
        const uint32_t v = hold & ((1u << n) - 1); hold >>= n; have -= n;
        return v;
    }
};
struct Huffman
{
    uint16_t count[16] = {}, symbol[288] = {};
    void build(const uint8_t* len, int n)
    {
        std::memset(count, 0, sizeof(count));
        for (int i = 0; i < n; i++) count[len[i]]++;
        uint16_t offs[16] = {};
        for (int i = 1; i < 15; i++) offs[i + 1] = uint16_t(offs[i] + count[i]);
        for (int i = 0; i < n; i++) if (len[i]) symbol[offs[len[i]]++] = uint16_t(i);
        count[0] = 0;
    }
    int decode(Bits& b) const
    {
        int code = 0, first = 0, index = 0;
        for (int l = 1; l <= 15; l++)
        {
            code |= int(b.get(1)); if (b.bad) return -1;
            const int c = count[l];
            if (code - c < first) return symbol[index + (code - first)];
            index += c; first = (first + c) << 1; code <<= 1;
        }
        return -1;
    }
};
bool Inflate(const uint8_t* src, size_t n, size_t limit, std::vector<uint8_t>& out)
{
    static const uint16_t lb[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
    static const uint8_t le[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
    static const uint16_t db[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
    static const uint8_t de[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
    static const uint8_t order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
    if (n < 6 || (src[0] & 15) != 8 || (unsigned(src[0]) << 8 | src[1]) % 31 != 0 || (src[1] & 0x20))
        return false;
    Bits b{ src + 2, src + n };
    const size_t start = out.size();
    for (bool last = false; !last;)
    {
        last = b.get(1) != 0;
        const uint32_t type = b.get(2);
        if (b.bad || type == 3) return false;
        if (type == 0)
        {
            b.hold = 0; b.have = 0;
            if (b.end - b.p < 4) return false;
            const size_t len = b.p[0] | size_t(b.p[1]) << 8;
            b.p += 4;
            if (size_t(b.end - b.p) < len || out.size() - start + len > limit) return false;
            out.insert(out.end(), b.p, b.p + len); b.p += len;
            continue;
        }
        uint8_t len[320] = {}; int nl = 288, nd = 30;
        if (type == 1)
        {
            for (int i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            for (int i = 0; i < 30; i++) len[288 + i] = 5;
        }
        else
        {
            nl = int(b.get(5)) + 257; nd = int(b.get(5)) + 1; const int nc = int(b.get(4)) + 4;
            if (b.bad || nl > 286 || nd > 30) return false;
            uint8_t cl[19] = {};
            for (int i = 0; i < nc; i++) cl[order[i]] = uint8_t(b.get(3));
            Huffman h; h.build(cl, 19);
            for (int i = 0; i < nl + nd;)
            {
                const int sym = h.decode(b);
                if (sym < 0) return false;
                if (sym < 16) { len[i++] = uint8_t(sym); continue; }
                uint8_t v = 0; int rep;
                if (sym == 16) { if (!i) return false; v = len[i - 1]; rep = 3 + int(b.get(2)); }
                else rep = sym == 17 ? 3 + int(b.get(3)) : 11 + int(b.get(7));
                if (b.bad || i + rep > nl + nd) return false;
                while (rep--) len[i++] = v;
            }
        }
        Huffman hl, hd; hl.build(len, nl); hd.build(len + nl, nd);
        for (;;)
        {
            int sym = hl.decode(b);
            if (sym < 0) return false;
            if (sym < 256) { if (out.size() - start >= limit) return false; out.push_back(uint8_t(sym)); continue; }
            if (sym == 256) break;
            sym -= 257;
            if (sym >= 29) return false;
            const size_t l = lb[sym] + b.get(le[sym]);
            const int ds = hd.decode(b);
            if (ds < 0 || ds >= 30) return false;
            const size_t dist = db[ds] + b.get(de[ds]);
            if (b.bad || dist > out.size() - start || out.size() - start + l > limit) return false;
            for (size_t k = 0; k < l; k++) out.push_back(out[out.size() - dist]);
        }
    }
    return true;
}

uint32_t BE(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

uint64_t Fnv(const void* data, size_t bytes)
{
    const uint8_t* p = static_cast<const uint8_t*>(data);
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < bytes; i++)
        h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

struct Found
{
    std::mutex mutex;
    std::unordered_set<uint64_t> seen;
    std::vector<regpu::ScannedShader> shaders;
};

// The containers in one buffer (a package's decompressed data).
void ScanContainers(const std::vector<uint8_t>& b, Found& found)
{
    const size_t n = b.size();
    for (size_t i = 0; i + 28 <= n; ++i)
    {
        if (b[i] != 0x10 || b[i + 1] != 0x2A || b[i + 2] != 0x11)
            continue;
        const uint32_t sig = BE(&b[i]), vs = BE(&b[i + 4]), ps = BE(&b[i + 8]);
        if (vs < 24 || vs > 0x40000 || ps == 0 || ps > 0x40000 || i + vs + ps > n)
            continue;
        const uint32_t header = BE(&b[i + 24]);
        if (size_t(header) + 8 > vs)
            continue;
        const size_t start = i + vs + BE(&b[i + header]);
        const uint32_t size = BE(&b[i + header + 4]);
        if (!size || (size & 3) || size > 0x20000 || start + size > i + vs + ps)
            continue;
        const bool pixel = !(sig & 1);
        // The microcode as the game puts it in memory: the bytes as they are (big-endian words).
        std::vector<uint32_t> code(size / 4);
        std::memcpy(code.data(), &b[start], size);
        code.resize(ucode::UsedDwords(code.data(), uint32_t(code.size())));
        if (code.empty())
            continue;
        const uint64_t hash = Fnv(code.data(), code.size() * 4) ^ (pixel ? 1 : 0);
        std::lock_guard lock(found.mutex);
        if (found.seen.insert(hash).second)
            found.shaders.push_back({ pixel, std::move(code) });
    }
}

// "chunkzip": the whole file unpacked.
bool ChunkZip(const std::vector<uint8_t>& d, std::vector<uint8_t>& out)
{
    if (d.size() < 24 || std::memcmp(d.data(), "chunkzip", 8) != 0)
        return false;
    const uint32_t full = BE(&d[8]), chunk = BE(&d[12]);
    if (!full || full > 0x4000000 || !chunk || chunk > 0x1000000)
        return false;
    out.clear();
    out.reserve(full);
    for (size_t p = 16; out.size() < full;)
    {
        if (p + 4 > d.size()) return false;
        const uint32_t packed = BE(&d[p]);
        if (packed > d.size() - p - 4 || !Inflate(&d[p + 4], packed, chunk, out)) return false;
        p += 4 + packed;
    }
    return out.size() == full;
}

// One .fxo: RefPack-decompressed when it is, then its containers.
void ScanFile(const std::vector<uint8_t>& d, Found& found)
{
    std::vector<uint8_t> plain;
    if (ChunkZip(d, plain))
        ScanContainers(plain, found); // an archive of .fxo files: the containers are found wherever they lie
    else if (d.size() > 2 && d[1] == 0xFB && RefPack(d.data(), d.size(), plain))
        ScanContainers(plain, found);
    else
        ScanContainers(d, found);
}

struct BigEntry
{
    uint64_t offset; // in the file read (archive or disc image)
    uint32_t size;
};

// A BIG4 archive's .fxo entries: "BIG4", size (LE), count (BE), header length (BE), then per file offset (BE),
// size (BE) and a 0-terminated name. Read from `f` at `base` (0 for a file, the archive's place in a disc image).
bool BigFxo(FILE* f, uint64_t base, uint64_t limit, std::vector<BigEntry>& out)
{
    uint8_t h[16];
    if (_fseeki64(f, int64_t(base), SEEK_SET) != 0 || fread(h, 1, 16, f) != 16 || std::memcmp(h, "BIG4", 4) != 0)
        return false;
    const uint32_t count = BE(h + 8), headerLen = BE(h + 12);
    if (headerLen < 16 || headerLen > 0x1000000 || count > 0x100000)
        return false;
    std::vector<uint8_t> t(headerLen);
    std::memcpy(t.data(), h, 16);
    if (fread(t.data() + 16, 1, headerLen - 16, f) != headerLen - 16)
        return false;
    size_t o = 16;
    for (uint32_t i = 0; i < count && o + 9 <= t.size(); i++)
    {
        const uint32_t off = BE(&t[o]), size = BE(&t[o + 4]);
        size_t e = o + 8;
        while (e < t.size() && t[e])
            e++;
        if (e >= t.size())
            break;
        if (e - (o + 8) > 4 && size > 0 && size < 0x1000000 && uint64_t(off) + size <= limit &&
            (_strnicmp(reinterpret_cast<const char*>(&t[e - 4]), ".fxo", 4) == 0 ||
             _strnicmp(reinterpret_cast<const char*>(&t[o + 8]), "data/fifarna/shader", 19) == 0))
            out.push_back({ base + off, size });
        o = e + 1;
    }
    return true;
}

// Every .fxo of one archive (a file in the game folder, or one inside the disc image at `base`).
void ScanBig(const std::wstring& path, uint64_t base, uint64_t size, Found& found)
{
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f)
        return;
    std::vector<BigEntry> entries;
    if (BigFxo(f, base, size, entries))
        for (const BigEntry& e : entries)
        {
            std::vector<uint8_t> d(e.size);
            bool ok = false;
            for (int tries = 0; tries < 3 && !ok; tries++) // reads through a share can come back short now and then
                ok = _fseeki64(f, int64_t(e.offset), SEEK_SET) == 0 && fread(d.data(), 1, d.size(), f) == d.size();
            if (ok)
                ScanFile(d, found);
        }
    fclose(f);
}

// ---------------------------------------------------------------- the saved list
constexpr uint32_t kSavedMagic = 0x46463130; // "FF10"
constexpr uint32_t kSavedVersion = 1;

fs::path SavedPath()
{
    return regpu::GetConfig().userDir / "fifa10_static_shaders.bin";
}

bool Load(std::vector<regpu::ScannedShader>& out)
{
    std::ifstream f(SavedPath(), std::ios::binary);
    uint32_t head[3] = {};
    if (!f.read(reinterpret_cast<char*>(head), sizeof(head)) || head[0] != kSavedMagic || head[1] != kSavedVersion)
        return false;
    out.reserve(head[2]);
    for (uint32_t i = 0; i < head[2]; i++)
    {
        uint32_t meta[2] = {};
        if (!f.read(reinterpret_cast<char*>(meta), sizeof(meta)) || meta[1] == 0 || meta[1] > 0x8000)
            return false;
        regpu::ScannedShader s{ meta[0] != 0, std::vector<uint32_t>(meta[1]) };
        if (!f.read(reinterpret_cast<char*>(s.code.data()), std::streamsize(meta[1] * 4)))
            return false;
        out.push_back(std::move(s));
    }
    return true;
}

void Save(const std::vector<regpu::ScannedShader>& shaders)
{
    std::error_code ec;
    fs::create_directories(SavedPath().parent_path(), ec);
    const fs::path tmp = SavedPath().wstring() + L".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        const uint32_t head[3] = { kSavedMagic, kSavedVersion, uint32_t(shaders.size()) };
        f.write(reinterpret_cast<const char*>(head), sizeof(head));
        for (const auto& s : shaders)
        {
            const uint32_t meta[2] = { s.pixel ? 1u : 0u, uint32_t(s.code.size()) };
            f.write(reinterpret_cast<const char*>(meta), sizeof(meta));
            f.write(reinterpret_cast<const char*>(s.code.data()), std::streamsize(s.code.size() * 4));
        }
        if (!f)
            return;
    }
    fs::rename(tmp, SavedPath(), ec);
}

// The game's folder (fifa10.exe sets FIFA10_GAME_DIR to its game_data_root); empty for a disc image.
fs::path GameDir()
{
    wchar_t buf[4096] = {};
    const DWORD n = GetEnvironmentVariableW(L"FIFA10_GAME_DIR", buf, DWORD(std::size(buf)));
    if (!n || n >= std::size(buf))
        return {};
    std::error_code ec;
    const fs::path dir = buf;
    return fs::is_regular_file(dir / "default.xex", ec) ? dir : fs::path{};
}

// What the first start compiles: all of them (UCL: about 300 pixel and 300 vertex shaders), then the seed's pipelines.
std::vector<regpu::ScannedShader> ForFirstStart(std::vector<regpu::ScannedShader> all)
{
    return all;
}
} // namespace

bool FifaStaticShadersSaved()
{
    std::error_code ec;
    return fs::exists(SavedPath(), ec);
}

std::vector<regpu::ScannedShader> FifaStaticShaders()
{
    std::vector<regpu::ScannedShader> out;
    if (Load(out))
        return ForFirstStart(std::move(out));
    out.clear();
    // The archives: data*.big and data\*.big in the game folder, or the same inside the disc image.
    struct Archive
    {
        std::wstring path;
        uint64_t base, size;
    };
    std::vector<Archive> archives;
    std::error_code ec;
    if (const fs::path game = GameDir(); !game.empty())
    {
        for (const fs::path& dir : { game, game / "data" })
            for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
                if (it->is_regular_file(ec) && _wcsicmp(it->path().extension().c_str(), L".big") == 0)
                    archives.push_back({ it->path().wstring(), 0, uint64_t(fs::file_size(it->path(), ec)) });
    }
    else if (const std::wstring image = Mk9GameImage(); !image.empty())
    {
        std::vector<Mk9IsoFile> files;
        Mk9IsoFiles(image, files);
        for (auto& file : files)
        {
            const bool inData = file.name.rfind("data/", 0) == 0;
            if (file.name.size() > 4 && file.name.compare(file.name.size() - 4, 4, ".big") == 0 &&
                file.name.find('/', inData ? 5 : 0) == std::string::npos)
                archives.push_back({ image, file.offset, file.size });
        }
    }
    if (archives.empty())
        return out;
    Found found;
    std::atomic<size_t> next{ 0 };
    const unsigned threads = std::clamp(std::thread::hardware_concurrency() / 2, 2u, 4u);
    std::vector<std::thread> workers;
    for (unsigned t = 0; t < threads; t++)
        workers.emplace_back([&] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            for (size_t i; (i = next++) < archives.size();)
                ScanBig(archives[i].path, archives[i].base, archives[i].size, found);
        });
    for (auto& w : workers)
        w.join();
    out = std::move(found.shaders);
    if (!out.empty())
        Save(out); // all of them: a newer seed picks from the same list
    return ForFirstStart(std::move(out));
}
