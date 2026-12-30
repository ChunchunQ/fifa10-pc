// [fifa10boot] FIFA 10: the first-start screens from the player's own title screen picture (NEW_PORT.md section 5).
// - Host::bootScreen: the screen ReGPU shows while it searches / compiles the game's shaders and builds the seed's
//   pipelines on the first start. 1280x720 RGBA8 drawn with GDI.
// - mk9_regpu_boot_art: the same picture for the pre-game window (the settings' DrawBootArt), 1920x1080.
// The picture: data1.big, data/ui/game/screens/bootflow/03_pressstart.big. FIFA 10 builds its title screen from 50 small textures (RefPack,
// XPR2, DXT5, tiled): the night stadium, the floodlights, the red ring, the player, the logos. kPieces says where each one goes on the
// game's 1280x720 screen (measured against the title screen, 24 Dec 2026). Read once on a thread of its own, from the game folder or in
// place from a disc image. Nothing of the game is shipped or saved. Unreadable: a plain dark screen (no error shown).
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "mk9_iso.h"

std::wstring FifaGameFolder(); // fifa10_iso.cpp
std::wstring Mk9GameImage();  // fifa10_iso.cpp

namespace
{
constexpr int kW = 1280, kH = 720;

constexpr int kArtW = 1920, kArtH = 1080;

// ---------------------------------------------------------------- the title picture (put together once)
struct Frames
{
    std::mutex mutex;
    std::vector<uint8_t> beam, logo; // top-down BGRA: kW x kH for the first-start screen, kArtW x kArtH for the pre-game window
    int w = 0, h = 0;
    std::atomic<bool> started{ false }, done{ false };
} g_frames;

// Part of the archive (its name is its number), place and scale on the 1280x720 title screen; back to front.
struct Piece { int part; float x, y, scale; };
constexpr float kPs = 1.05f, kPx = 511.0f, kPy = 106.2f; // the player: one 64-pixel grid, drawn a little larger
constexpr Piece P(int part, int x, int y) { return { part, kPx + x * kPs, kPy + y * kPs, kPs }; }
constexpr Piece kPieces[] = {
    { 20, 0, 0, 1 }, { 19, 256, 0, 1 }, { 18, 512, 0, 1 }, { 17, 768, 0, 1 }, { 16, 1024, 0, 1 },               // the stadium
    { 15, 0, 256, 1 }, { 14, 256, 256, 1 }, { 13, 512, 256, 1 }, { 12, 768, 256, 1 }, { 11, 1024, 256, 1 },
    { 10, 0, 512, 1 }, { 9, 256, 512, 1 }, { 8, 512, 512, 1 }, { 7, 768, 512, 1 }, { 6, 1024, 512, 1 },
    { 28, 0, 0, 1 }, { 27, 256, 0, 1 }, { 26, 512, 0, 1 }, { 25, 768, 0, 1 }, { 24, 0, 256, 1 }, { 23, 256, 256, 1 }, // the floodlights
    { 46, 92.6f, -83.4f, 1.37f }, { 47, 96.7f, 431.0f, 3.944f },                                                // the ring
    P(66, 0, 0), P(67, 128, -64), P(69, 256, -128), P(65, 256, 0), P(62, 128, 64), P(60, 0, 128), P(58, 0, 192), P(53, 64, 384),
    P(52, 64, 448), P(50, 0, 512), P(51, -128, 512), P(55, -192, 256), P(63, -192, 64), P(68, -128, -64), P(64, -256, 64),
    P(61, -320, 128), P(57, -384, 256), P(56, -256, 256), P(54, -384, 384),
    { 88, 704.4f, 155.4f, 0.733f }, { 85, 719.4f, 197.0f, 0.733f }, { 77, 632, 361, 1 },                         // the logos
};

uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

// RefPack (EA's LZ77, 10 FB), bounds-checked.
bool RefPack(const std::vector<uint8_t>& src, std::vector<uint8_t>& out)
{
    const size_t n = src.size();
    if (n < 5 || src[1] != 0xFB)
        return false;
    const unsigned hdr = unsigned(src[0]) << 8 | src[1];
    const size_t w = (hdr & 0x8000) ? 4 : 3;
    size_t p = 2 + ((hdr & 0x0100) ? w : 0), size = 0;
    if (p + w > n)
        return false;
    for (size_t k = 0; k < w; k++)
        size = size << 8 | src[p + k];
    p += w;
    if (!size || size > 0x4000000)
        return false;
    out.clear();
    out.reserve(size);
    auto lit = [&](size_t c) {
        if (p + c > n || out.size() + c > size)
            return false;
        out.insert(out.end(), src.begin() + p, src.begin() + p + c);
        p += c;
        return true;
    };
    while (p < n)
    {
        const uint8_t b0 = src[p];
        size_t l, len, off;
        if (b0 < 0x80)
        {
            if (p + 2 > n) return false;
            const uint8_t b1 = src[p + 1];
            p += 2; l = b0 & 3; len = ((b0 & 0x1C) >> 2) + 3; off = (size_t(b0 & 0x60) << 3) + b1 + 1;
        }
        else if (b0 < 0xC0)
        {
            if (p + 3 > n) return false;
            const uint8_t b1 = src[p + 1], b2 = src[p + 2];
            p += 3; l = (b1 >> 6) & 3; len = (b0 & 0x3F) + 4; off = (size_t(b1 & 0x3F) << 8) + b2 + 1;
        }
        else if (b0 < 0xE0)
        {
            if (p + 4 > n) return false;
            const uint8_t b1 = src[p + 1], b2 = src[p + 2], b3 = src[p + 3];
            p += 4; l = b0 & 3; len = (size_t(b0 & 0x0C) << 6) + b3 + 5; off = (size_t(b0 & 0x10) << 12) + (size_t(b1) << 8) + b2 + 1;
        }
        else if (b0 < 0xFC)
        {
            p += 1;
            if (!lit(((b0 & 0x1F) << 2) + 4)) return false;
            continue;
        }
        else
        {
            p += 1;
            if (!lit(b0 & 3)) return false;
            break;
        }
        if (!lit(l) || off > out.size() || out.size() + len > size)
            return false;
        for (size_t k = 0; k < len; k++)
            out.push_back(out[out.size() - off]);
    }
    return out.size() == size;
}

// A named file of a BIG4 / BIGF directory at the start of `t`: offset and size in the archive.
bool BigEntry(const std::vector<uint8_t>& t, const char* want, uint32_t& off, uint32_t& size)
{
    if (t.size() < 16 || std::memcmp(t.data(), "BIG", 3) != 0)
        return false;
    const uint32_t count = Be32(&t[8]);
    size_t o = 16;
    for (uint32_t i = 0; i < count && o + 9 <= t.size(); i++)
    {
        const char* name = reinterpret_cast<const char*>(&t[o + 8]);
        const size_t len = strnlen(name, t.size() - o - 8);
        if (len == std::strlen(want) && std::memcmp(name, want, len) == 0)
        {
            off = Be32(&t[o]);
            size = Be32(&t[o + 4]);
            return true;
        }
        o += 8 + len + 1;
    }
    return false;
}

bool ReadTitleArchive(std::vector<uint8_t>& plain)
{
    FILE* f = nullptr;
    uint64_t base = 0;
    if (const std::wstring folder = FifaGameFolder(); !folder.empty())
        f = _wfopen((std::filesystem::path(folder) / "data1.big").c_str(), L"rb");
    else if (const std::wstring image = Mk9GameImage(); !image.empty())
    {
        std::vector<Mk9IsoFile> files;
        if (!Mk9IsoFiles(image, files))
            return false;
        const auto it = std::find_if(files.begin(), files.end(), [](const Mk9IsoFile& x) { return x.name == "data1.big"; });
        if (it == files.end())
            return false;
        base = it->offset;
        f = _wfopen(image.c_str(), L"rb");
    }
    if (!f)
        return false;
    auto read = [&](uint64_t at, size_t n, std::vector<uint8_t>& d) {
        d.resize(n);
        for (int tries = 0; tries < 3; tries++) // reads through a share can come back short now and then
            if (_fseeki64(f, int64_t(base + at), SEEK_SET) == 0 && fread(d.data(), 1, n, f) == n)
                return true;
        return false;
    };
    std::vector<uint8_t> head;
    uint32_t off = 0, size = 0;
    bool ok = read(0, 16, head) && std::memcmp(head.data(), "BIG4", 4) == 0;
    const uint32_t header = ok ? Be32(&head[12]) : 0;
    ok = ok && header >= 16 && header < 0x1000000 && read(0, header, head) &&
         BigEntry(head, "data/ui/game/screens/bootflow/03_pressstart.big", off, size) && size < (16u << 20) && read(off, size, plain);
    fclose(f);
    if (ok && plain.size() > 2 && plain[1] == 0xFB) // the archive itself may be packed too
    {
        std::vector<uint8_t> packed = std::move(plain);
        ok = RefPack(packed, plain);
    }
    return ok;
}

struct Tex { int w = 0, h = 0; std::vector<float> px; }; // B G R A, colour times alpha, 0..1

// One texture of the archive: RefPack, XPR2 (header size, data size, the header with the fetch constant, the data), DXT5, tiled.
bool DecodePart(const std::vector<uint8_t>& big, int part, Tex& out)
{
    uint32_t off = 0, size = 0;
    if (!BigEntry(big, std::to_string(part).c_str(), off, size) || uint64_t(off) + size > big.size())
        return false;
    std::vector<uint8_t> d(big.begin() + off, big.begin() + off + size), x;
    if (!RefPack(d, x))
        x = std::move(d);
    if (x.size() < 64 || std::memcmp(x.data(), "XPR2", 4) != 0)
        return false;
    const size_t head = Be32(&x[4]), data = Be32(&x[8]);
    if (head > x.size() || data > x.size() || 12 + head + data > x.size())
        return false;
    int pitch = 0;
    for (size_t o = 12; o + 24 <= 12 + head && !pitch; o += 4)
    {
        const uint32_t w0 = Be32(&x[o]), w1 = Be32(&x[o + 4]), w2 = Be32(&x[o + 8]);
        const int w = int(w2 & 0x1FFF) + 1, h = int(w2 >> 13 & 0x1FFF) + 1;
        if ((w0 & 3) == 2 && (w1 & 63) == 20 && (w0 >> 22 & 511) && w >= 8 && w <= 1024 && h >= 8 && h <= 1024)
            pitch = int(w0 >> 22 & 511) * 8, out.w = w, out.h = h; // pitch in blocks
    }
    if (!pitch)
        return false;
    out.px.assign(size_t(out.w) * out.h * 4, 0.f);
    const uint8_t* src = x.data() + 12 + head;
    const uint32_t aligned = uint32_t(pitch + 31) & ~31u;
    for (uint32_t by = 0; by < uint32_t(out.h) / 4; by++)
        for (uint32_t bx = 0; bx < uint32_t(out.w) / 4; bx++)
        {
            // the Xenos' 2D tiling, 16 bytes a block; the 16-bit words are big-endian
            const uint32_t macro = ((bx >> 5) + (by >> 5) * (aligned >> 5)) << 11, micro = ((bx & 7) + ((by & 6) << 2)) << 4;
            const uint32_t o = macro + ((micro & ~15u) << 1) + (micro & 15) + ((by & 8) << 7) + ((by & 1) << 4);
            const uint32_t at = ((o & ~511u) << 3) + ((o & 448) << 2) + (o & 63) + ((by & 16) << 7) + (((((by & 8) >> 2) + (bx >> 3)) & 3) << 6);
            if (at + 16 > data)
                continue;
            uint8_t q[16];
            for (int k = 0; k < 16; k++)
                q[k] = src[at + (k ^ 1)];
            float a[8] = { float(q[0]), float(q[1]) };
            for (int k = 2; k < 8; k++)
                a[k] = q[0] > q[1] ? ((8 - k) * a[0] + (k - 1) * a[1]) / 7 : k < 6 ? ((6 - k) * a[0] + (k - 1) * a[1]) / 5 : k == 6 ? 0.f : 255.f;
            uint64_t bits = 0;
            for (int k = 0; k < 6; k++)
                bits |= uint64_t(q[2 + k]) << (8 * k);
            float c[4][3];
            for (int k = 0; k < 2; k++)
            {
                const uint32_t v = q[8 + 2 * k] | q[9 + 2 * k] << 8;
                c[k][0] = (v & 31) / 31.f, c[k][1] = (v >> 5 & 63) / 63.f, c[k][2] = (v >> 11) / 31.f;
            }
            for (int i = 0; i < 3; i++)
                c[2][i] = (2 * c[0][i] + c[1][i]) / 3, c[3][i] = (c[0][i] + 2 * c[1][i]) / 3;
            const uint32_t ci = q[12] | q[13] << 8 | q[14] << 16 | uint32_t(q[15]) << 24;
            for (uint32_t i = 0; i < 16; i++)
            {
                float* p = &out.px[(size_t(by * 4 + i / 4) * out.w + bx * 4 + i % 4) * 4];
                const float al = a[bits >> (3 * i) & 7] / 255.f;
                for (int k = 0; k < 3; k++)
                    p[k] = c[ci >> (2 * i) & 3][k] * al;
                p[3] = al;
            }
        }
    return true;
}

// `t` over the picture at (x, y), scaled, linear; the edges fade over half a texel.
void Compose(std::vector<float>& art, const Tex& t, float x, float y, float scale)
{
    const int x0 = std::max(0, int(std::floor(x))), y0 = std::max(0, int(std::floor(y)));
    const int x1 = std::min(kArtW, int(std::ceil(x + t.w * scale))), y1 = std::min(kArtH, int(std::ceil(y + t.h * scale)));
    for (int py = y0; py < y1; py++)
        for (int px = x0; px < x1; px++)
        {
            const float u = std::clamp((px + 0.5f - x) / scale - 0.5f, 0.f, t.w - 1.001f), v = std::clamp((py + 0.5f - y) / scale - 0.5f, 0.f, t.h - 1.001f);
            const int iu = int(u), iv = int(v);
            const float fu = u - iu, fv = v - iv;
            const float* p = &t.px[(size_t(iv) * t.w + iu) * 4];
            const float* q = p + size_t(t.w) * 4;
            float s[4];
            for (int k = 0; k < 4; k++)
                s[k] = (p[k] * (1 - fu) + p[k + 4] * fu) * (1 - fv) + (q[k] * (1 - fu) + q[k + 4] * fu) * fv;
            float* d = &art[(size_t(py) * kArtW + px) * 3];
            for (int k = 0; k < 3; k++)
                d[k] = d[k] * (1 - s[3]) + s[k];
        }
}

void DecodeThread()
{
    std::vector<uint8_t> big;
    if (ReadTitleArchive(big))
    {
        std::vector<float> art(size_t(kArtW) * kArtH * 3, 0.f);
        // the player's pieces first on a sheet of their own (they touch each other: no seams when scaled together)
        Tex player{ 832, 768, std::vector<float>(size_t(832) * 768 * 4, 0.f) }, t;
        int seen = 0;
        bool player_done = false;
        constexpr float k = float(kArtW) / kW;
        auto put_player = [&] {
            if (!player_done)
                Compose(art, player, (kPx - 384 * kPs) * k, (kPy - 128 * kPs) * k, kPs * k);
            player_done = true;
        };
        for (const Piece& p : kPieces)
            if (p.scale == kPs && DecodePart(big, p.part, t))
            {
                const int ox = int(std::lround((p.x - kPx) / kPs)) + 384, oy = int(std::lround((p.y - kPy) / kPs)) + 128;
                for (int y = 0; y < t.h && y + oy < player.h; y++)
                    for (int x = 0; x < t.w && x + ox < player.w; x++)
                        if (const float* s = &t.px[(size_t(y) * t.w + x) * 4]; s[3] > player.px[(size_t(y + oy) * player.w + x + ox) * 4 + 3])
                            std::memcpy(&player.px[(size_t(y + oy) * player.w + x + ox) * 4], s, 16);
                seen++;
            }
        for (const Piece& p : kPieces)
            if (p.scale == kPs)
                put_player();
            else if (DecodePart(big, p.part, t))
                Compose(art, t, p.x * k, p.y * k, p.scale * k), seen++;
        if (seen >= int(std::size(kPieces)) - 4)
        {
            std::vector<uint8_t> full(size_t(kArtW) * kArtH * 4), small(size_t(kW) * kH * 4);
            for (size_t i = 0; i < size_t(kArtW) * kArtH; i++)
            {
                for (int c = 0; c < 3; c++)
                    full[i * 4 + c] = uint8_t(std::clamp(art[i * 3 + c], 0.f, 1.f) * 255.f + 0.5f);
                full[i * 4 + 3] = 255;
            }
            for (int y = 0; y < kH; y++)
                for (int x = 0; x < kW; x++)
                {
                    const float u = (x + 0.5f) * k - 0.5f, v = (y + 0.5f) * k - 0.5f;
                    const int iu = int(u), iv = int(v), ju = std::min(iu + 1, kArtW - 1), jv = std::min(iv + 1, kArtH - 1);
                    const float fu = u - iu, fv = v - iv;
                    for (int c = 0; c < 4; c++)
                        small[(size_t(y) * kW + x) * 4 + c] = uint8_t((full[(size_t(iv) * kArtW + iu) * 4 + c] * (1 - fu) + full[(size_t(iv) * kArtW + ju) * 4 + c] * fu) * (1 - fv) +
                                                                      (full[(size_t(jv) * kArtW + iu) * 4 + c] * (1 - fu) + full[(size_t(jv) * kArtW + ju) * 4 + c] * fu) * fv + 0.5f);
                }
            std::lock_guard lock(g_frames.mutex);
            g_frames.beam = std::move(small);
            g_frames.logo = std::move(full);
            g_frames.w = kArtW;
            g_frames.h = kArtH;
        }
    }
    g_frames.done = true;
}

void StartDecode()
{
    // [fifa10pick] No game yet (a new player is still picking it): not started, so the picture comes in this same run once it is picked.
    if (g_frames.started || (FifaGameFolder().empty() && Mk9GameImage().empty()))
        return;
    if (!g_frames.started.exchange(true))
        std::thread(DecodeThread).detach();
}

// ---------------------------------------------------------------- drawing
void LoadFonts()
{
    static std::once_flag once;
    std::call_once(once, [] {
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        const std::filesystem::path root = std::filesystem::path(exe).parent_path();
        std::error_code ec;
        const std::filesystem::path dir =
            std::filesystem::is_directory(root / "resources" / "fonts", ec) ? root / "resources" / "fonts" : root / "fonts";
        for (const wchar_t* f : { L"SairaCondensed-Bold.ttf", L"SairaCondensed-Medium.ttf" })
            AddFontResourceExW((dir / f).c_str(), FR_PRIVATE, nullptr);
    });
}

HFONT Font(int px, int weight)
{
    // GDI's family names of the two files (name ID 1); Saira's capitals are small, so sizes are scaled up a fifth.
    const bool bold = weight >= FW_BOLD;
    return CreateFontW(-(px * 6 / 5), 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH,
                       bold ? L"Saira Condensed Condensed" : L"Saira Condensed Medium");
}

void Text(HDC dc, const std::wstring& s, RECT r, int px, int weight, COLORREF c, UINT align)
{
    HFONT f = Font(px, weight);
    HGDIOBJ old = SelectObject(dc, f);
    SetTextColor(dc, c);
    DrawTextW(dc, s.c_str(), int(s.size()), &r, align | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(f);
}

// Darkens rows of the picture towards black (8, 8, 6): `top` .. `bottom`, strength a0 at top to a1 at bottom.
void Veil(uint8_t* px, int y0, int y1, float a0, float a1)
{
    for (int y = std::max(0, y0); y < std::min(kH, y1); y++)
    {
        const float t = y1 > y0 ? float(y - y0) / float(y1 - y0) : 0.f;
        const float a = a0 + (a1 - a0) * t;
        uint8_t* row = px + size_t(y) * kW * 4;
        for (int x = 0; x < kW; x++)
        {
            uint8_t* p = row + x * 4;
            p[0] = uint8_t(p[0] * (1 - a) + 6 * a);
            p[1] = uint8_t(p[1] * (1 - a) + 8 * a);
            p[2] = uint8_t(p[2] * (1 - a) + 8 * a);
        }
    }
}

std::wstring Thousands(uint32_t v)
{
    std::wstring s = std::to_wstring(v), out;
    for (size_t i = 0; i < s.size(); i++)
    {
        if (i && (s.size() - i) % 3 == 0)
            out += L',';
        out += s[i];
    }
    return out;
}

bool Draw(const wchar_t* title, uint32_t done, uint32_t total, std::vector<uint8_t>& rgba)
{
    LoadFonts();
    StartDecode();
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = kW;
    bi.bmiHeader.biHeight = -kH; // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dc || !bmp || !bits)
    {
        if (bmp)
            DeleteObject(bmp);
        if (dc)
            DeleteDC(dc);
        return false;
    }
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    uint8_t* px = static_cast<uint8_t*>(bits);
    bool art = false;
    {
        std::lock_guard lock(g_frames.mutex);
        if (g_frames.beam.size() == size_t(kW) * kH * 4)
        {
            std::memcpy(px, g_frames.beam.data(), g_frames.beam.size());
            art = true;
        }
    }
    if (art)
    {
        Veil(px, 430, kH, 0.0f, 0.88f);  // the texts and the bar at the bottom stay readable
    }
    else // the plain screen: near black, a red light at the bottom
        for (int y = 0; y < kH; y++)
            for (int x = 0; x < kW; x++)
            {
                const float dx = (x - kW * 0.5f) / (kW * 0.6f), dy = (y - kH * 1.0f) / (kH * 0.7f);
                const float g = std::clamp(1.0f - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
                uint8_t* p = px + (size_t(y) * kW + x) * 4;
                p[0] = uint8_t(10 + 14 * g);
                p[1] = uint8_t(8 + 8 * g);
                p[2] = uint8_t(7 + 70 * g);
            }
    SetBkMode(dc, TRANSPARENT);
    wchar_t lang[8] = {};
    const bool tr = GetEnvironmentVariableW(L"PORT_UI_LANG", lang, 8) == 2 && lang[0] == L't';
    Text(dc, L"FIFA 10 PC", RECT{ 36, 24, 600, 56 }, 22, FW_BOLD, RGB(255, 255, 255), DT_LEFT | DT_VCENTER);
    Text(dc, tr ? L"OYUN HAZIRLANIYOR" : L"PREPARING THE GAME", RECT{ 0, 494, kW, 542 }, 40, FW_BOLD, RGB(255, 255, 255), DT_CENTER | DT_VCENTER);
    Text(dc, tr ? L"Yaln\x0131zca ilk a\x00E7\x0131l\x0131\x015Fta: g\x00F6lgelendiriciler ekran kart\x0131na g\x00F6re bir kez haz\x0131rlan\x0131yor." : L"First start only: the game's shaders are built once for your graphics card.", RECT{ 0, 544, kW, 572 }, 19,
         FW_MEDIUM, RGB(214, 220, 214), DT_CENTER | DT_VCENTER);

    // The work and its count, the bar (slanted ends like the game's menu bars), the note.
    std::wstring work = title ? title : L"";
    if (tr) // ReGPU's own words
        for (auto& w : { std::pair<const wchar_t*, const wchar_t*>{ L"COMPILING SHADERS", L"G\x00D6LGELEND\x0130R\x0130" L"C\x0130LER DERLEN\x0130YOR" },
                         { L"BUILDING PIPELINES", L"\x00C7\x0130Z\x0130M HATLARI KURULUYOR" }, { L"PREPARING SHADERS", L"G\x00D6LGELEND\x0130R\x0130" L"C\x0130LER HAZIRLANIYOR" } })
            if (work == w.first) { work = w.second; break; }
    std::wstring count;
    float frac = 0.f;
    if (total)
    {
        frac = std::clamp(float(done) / float(total), 0.f, 1.f);
        count = Thousands(done) + L" / " + Thousands(total) + L"  \x00B7  " + std::to_wstring(int(frac * 100.f + 0.5f)) + L"%";
    }
    const int bx0 = 240, bx1 = kW - 240, by = kH - 96, bh = 10;
    Text(dc, work, RECT{ bx0, by - 40, bx1, by - 8 }, 22, FW_BOLD, RGB(255, 255, 255), DT_LEFT | DT_VCENTER);
    Text(dc, count, RECT{ bx0, by - 40, bx1, by - 8 }, 22, FW_BOLD, RGB(255, 255, 255), DT_RIGHT | DT_VCENTER);
    auto Bar = [&](int x0, int x1, COLORREF c) {
        if (x1 <= x0)
            return;
        POINT pts[4] = { { x0 + 6, by }, { x1, by }, { x1 - 6, by + bh }, { x0, by + bh } };
        HBRUSH b = CreateSolidBrush(c);
        HPEN pen = CreatePen(PS_SOLID, 1, c);
        HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, pen);
        Polygon(dc, pts, 4);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(b);
        DeleteObject(pen);
    };
    Bar(bx0, bx1, RGB(58, 61, 68));
    if (total)
        Bar(bx0, bx0 + int((bx1 - bx0) * frac), RGB(228, 24, 43));
    else // searching: a short piece moving along
    {
        const int span = (bx1 - bx0) / 5;
        const int at = int((GetTickCount64() / 6) % uint64_t(bx1 - bx0 - span));
        Bar(bx0 + at, bx0 + at + span, RGB(228, 24, 43));
    }
    Text(dc, tr ? L"Sonraki a\x00E7\x0131l\x0131\x015Flar bir saniyeden k\x0131sa s\x00FCrer." : L"Next starts take under a second.", RECT{ 0, by + 22, kW, by + 48 }, 17, FW_MEDIUM, RGB(160, 170, 162),
         DT_CENTER | DT_VCENTER);
    GdiFlush();

    rgba.resize(size_t(kW) * kH * 4);
    for (size_t i = 0; i < size_t(kW) * kH; i++)
    {
        rgba[i * 4 + 0] = px[i * 4 + 2];
        rgba[i * 4 + 1] = px[i * 4 + 1];
        rgba[i * 4 + 2] = px[i * 4 + 0];
        rgba[i * 4 + 3] = 255;
    }
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    return true;
}
} // namespace

// Called when the renderer is set up, so the picture is ready by the time the first-start screen shows (decoding to
// the logo shot takes ~4 s on one core; with the shader compiles running beside it a low-priority thread was too late).
void FifaBootArtStart() { StartDecode(); }

// Host::bootScreen (regpu_graphics_system.cpp).
bool FifaBootScreen(const wchar_t* title, uint32_t done, uint32_t total, std::vector<uint8_t>& rgba)
{
    return Draw(title, done, total, rgba);
}

// The pre-game window's art (the settings' DrawBootArt): the movie's logo shot, top-down BGRA. False until decoded.
extern "C" __declspec(dllexport) bool mk9_regpu_boot_art(const uint8_t** px, int* w, int* h)
{
    StartDecode();
    std::lock_guard lock(g_frames.mutex);
    if (g_frames.logo.empty())
        return false;
    *px = g_frames.logo.data();
    *w = g_frames.w;
    *h = g_frames.h;
    return true;
}

// No music in FIFA 10's screens.
extern "C" __declspec(dllexport) int mk9_regpu_boot_music(int) { return 0; }
