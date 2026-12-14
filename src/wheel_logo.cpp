// Logos for the wheel stations: see wheel_logo.hpp. Ported from ViceRadio's logo.rs
// (https://github.com/Ember-ReD/ViceRadio, AGPL-3.0-only, by Ember-ReD).
#include "wheel_logo.hpp"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <vector>

namespace fm {
namespace {

using Microsoft::WRL::ComPtr;

constexpr int kSize = 256;
constexpr int kBlocks = kSize / 4;            // 64 x 64 blocks
constexpr size_t kBlockBytes = 16;
constexpr size_t kPage = 0x1000;
constexpr size_t kPixels = size_t(kBlocks) * kBlocks * kBlockBytes;   // 65536
constexpr int kTileBlocks = 16;
constexpr int kTileBitsX[4] = {6, 7, 9, 11};
constexpr int kTileBitsY[4] = {4, 5, 8, 10};
constexpr uint32_t kBc3 = 77;
constexpr uint32_t kListingVersion = 634;
constexpr size_t kChunkAlign = 256;
constexpr uint64_t kCompressed = 8;

// The picture (any format Windows decodes) as 256x256 RGBA.
bool load_rgba(const std::wstring& path, std::vector<uint8_t>& rgba, std::string& error)
{
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool ok = false;
    {
        ComPtr<IWICImagingFactory> f;
        ComPtr<IWICBitmapDecoder> dec;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> conv;
        ComPtr<IWICBitmapScaler> scaler;
        UINT w = 0, h = 0;
        HRESULT hr = S_OK;
        char code[32];
        if (FAILED(hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)))) {
            std::snprintf(code, sizeof(code), " (%08lX)", (unsigned long)hr);
            error = std::string("Windows' image decoder is not available") + code;
        } else if (FAILED(hr = f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))) {
            std::snprintf(code, sizeof(code), " (%08lX)", (unsigned long)hr);
            error = std::string("cannot open the picture (missing, or not a format Windows can read)") + code;
        }
        else if (FAILED(dec->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) || !w || !h)
            error = "cannot read the picture";
        else if (FAILED(f->CreateFormatConverter(&conv)) ||
                 FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                         WICBitmapPaletteTypeCustom)))
            error = "cannot convert the picture to RGBA";
        else {
            IWICBitmapSource* src = conv.Get();
            if (w != kSize || h != kSize) {
                if (FAILED(f->CreateBitmapScaler(&scaler)) ||
                    FAILED(scaler->Initialize(conv.Get(), kSize, kSize, WICBitmapInterpolationModeHighQualityCubic))) {
                    error = "cannot resize the picture";
                    src = nullptr;
                } else {
                    src = scaler.Get();
                }
            }
            rgba.assign(size_t(kSize) * kSize * 4, 0);
            if (src && SUCCEEDED(src->CopyPixels(nullptr, kSize * 4, (UINT)rgba.size(), rgba.data())))
                ok = true;
            else if (src)
                error = "cannot read the picture's pixels";
        }
    }
    if (SUCCEEDED(co)) CoUninitialize();
    return ok;
}


uint64_t rotl(uint64_t v, int n) { return (v << n) | (v >> (64 - n)); }

uint64_t le_word(const uint8_t* p, size_t n)
{
    uint64_t w = 0;
    for (size_t i = n; i-- > 0;) w = (w << 8) | p[i];
    return w;
}

uint64_t finish(uint64_t v)
{
    v = (v ^ (v >> 33)) * 0xFF51AFD7ED558CCDull;
    v = (v ^ (v >> 33)) * 0xC4CEB9FE1A85EC53ull;
    return v ^ (v >> 33);
}

using Color = std::array<int, 3>;

int distance(const Color& a, const Color& b)
{
    int d = 0;
    for (int i = 0; i < 3; ++i) d += (a[i] - b[i]) * (a[i] - b[i]);
    return d;
}

Color mix(const Color& a, const Color& b)
{
    Color c;
    for (int i = 0; i < 3; ++i) c[i] = (2 * a[i] + b[i]) / 3;
    return c;
}

uint16_t to_565(const Color& c)
{
    auto scale = [](int v, int to) { return (uint16_t)((uint32_t(v) * to + 127) / 255); };
    return uint16_t(scale(c[0], 31) << 11 | scale(c[1], 63) << 5 | scale(c[2], 31));
}

Color from_565(uint16_t v)
{
    return {int((v >> 11) * 8 + (v >> 13)), int(((v >> 5) & 63) * 4 + ((v >> 9) & 3)), int((v & 31) * 8 + ((v >> 2) & 7))};
}

void alpha_block(const uint8_t alphas[16], uint8_t out[8])
{
    const uint8_t high = *std::max_element(alphas, alphas + 16), low = *std::min_element(alphas, alphas + 16);
    uint8_t pal[8];
    for (int at = 0; at < 8; ++at)
        pal[at] = at == 0 ? high : at == 1 ? low : uint8_t(((8 - at) * high + (at - 1) * low + 6) / 7);
    uint64_t indices = 0;
    for (int i = 0; i < 16; ++i) {
        int best = 0;
        for (int at = 1; at < 8; ++at)
            if (std::abs(pal[at] - alphas[i]) < std::abs(pal[best] - alphas[i])) best = at;
        indices |= uint64_t(best) << (3 * i);
    }
    out[0] = high;
    out[1] = low;
    for (int i = 0; i < 6; ++i) out[2 + i] = uint8_t(indices >> (8 * i));
}

void bc3(const uint8_t px[16][4], uint8_t out[16])
{
    Color colors[16];
    uint8_t alphas[16];
    for (int i = 0; i < 16; ++i) {
        colors[i] = {px[i][0], px[i][1], px[i][2]};
        alphas[i] = px[i][3];
    }
    Color e0 = colors[0], e1 = colors[0];
    for (int i = 0; i < 16; ++i)
        for (int j = i + 1; j < 16; ++j)
            if (distance(colors[i], colors[j]) > distance(e0, e1)) { e0 = colors[i]; e1 = colors[j]; }
    const uint16_t low = std::min(to_565(e0), to_565(e1)), high = std::max(to_565(e0), to_565(e1));
    const Color a = from_565(high), b = from_565(low);
    const Color pal[4] = {a, b, mix(a, b), mix(b, a)};
    uint32_t indices = 0;
    for (int i = 0; i < 16; ++i) {
        int best = 0;
        for (int at = 1; at < 4; ++at)
            if (distance(colors[i], pal[at]) < distance(colors[i], pal[best])) best = at;
        indices |= uint32_t(best) << (2 * i);
    }
    alpha_block(alphas, out);
    std::memcpy(out + 8, &high, 2);
    std::memcpy(out + 10, &low, 2);
    std::memcpy(out + 12, &indices, 4);
}

size_t spread(int v, const int bits[4])
{
    size_t s = 0;
    for (int bit = 0; bit < 4; ++bit) s |= size_t((v >> bit) & 1) << bits[bit];
    return s;
}

std::vector<uint8_t> pixels(const std::vector<uint8_t>& rgba)
{
    std::vector<uint8_t> out(kPixels);
    uint8_t px[16][4];
    for (int y = 0; y < kBlocks; ++y)
        for (int x = 0; x < kBlocks; ++x) {
            const size_t tile = size_t(y / kTileBlocks) * (kBlocks / kTileBlocks) + x / kTileBlocks;
            const size_t at = tile * kPage + spread(x, kTileBitsX) + spread(y, kTileBitsY);
            for (int i = 0; i < 16; ++i)
                std::memcpy(px[i], &rgba[(size_t(y * 4 + i / 4) * kSize + x * 4 + i % 4) * 4], 4);
            bc3(px, &out[at]);
        }
    return out;
}

// zlib with stored (uncompressed) deflate blocks: any inflater reads it.
std::vector<uint8_t> zlib_stored(const std::vector<uint8_t>& data)
{
    std::vector<uint8_t> z = {0x78, 0x01};
    size_t at = 0;
    do {
        const size_t n = std::min<size_t>(data.size() - at, 65535);
        const bool last = at + n == data.size();
        z.push_back(last ? 1 : 0);
        z.push_back(uint8_t(n));
        z.push_back(uint8_t(n >> 8));
        z.push_back(uint8_t(~n));
        z.push_back(uint8_t(~n >> 8));
        z.insert(z.end(), data.begin() + at, data.begin() + at + n);
        at += n;
    } while (at < data.size());
    uint32_t s1 = 1, s2 = 0;
    for (uint8_t c : data) { s1 = (s1 + c) % 65521; s2 = (s2 + s1) % 65521; }
    const uint32_t adler = s2 << 16 | s1;
    for (int i = 3; i >= 0; --i) z.push_back(uint8_t(adler >> (8 * i)));
    return z;
}

uint64_t chunk(size_t offset, uint64_t codec, size_t address, size_t pad)
{
    return uint64_t(offset / kChunkAlign) | codec << 26 | uint64_t(address / kPage) << 30 | uint64_t(pad) << 52;
}

template <class T> void put(std::vector<uint8_t>& f, T v)
{
    const auto* p = reinterpret_cast<const uint8_t*>(&v);
    f.insert(f.end(), p, p + sizeof v);
}

std::vector<uint8_t> pool(uint64_t texture, const std::vector<uint8_t>& px)
{
    const std::vector<uint8_t> packed = zlib_stored(px);
    const size_t pad = (kChunkAlign - packed.size() % kChunkAlign) % kChunkAlign;
    const size_t start = kChunkAlign + kPage;
    const size_t end = start + packed.size() + pad;
    const size_t top = kPage + px.size();
    std::vector<uint8_t> f;
    f.insert(f.end(), {'R', 'D', 'S', '5'});
    put<uint32_t>(f, 3);
    for (uint64_t part : {uint64_t(22) << 56 | top, chunk(kChunkAlign, 0, 0, 0), chunk(start, kCompressed, kPage, pad),
                          chunk(end, kCompressed, top, pad)})
        put(f, part);
    f.resize(kChunkAlign, 0);
    f.insert(f.end(), {'E', 'T', 'P', 'F'});
    for (uint32_t part : {kListingVersion, 1u, 16u, uint32_t(kSize - 1) | uint32_t(kSize - 1) << 14 | 1u << 28,
                          kBc3 << 3 | 1u << 21 | 2u << 23, 1u, 0u})
        put(f, part);
    put(f, texture);
    f.resize(start, 0);
    f.insert(f.end(), packed.begin(), packed.end());
    f.resize(end, 0);
    return f;
}

bool read_file(const std::wstring& path, std::vector<uint8_t>& out)
{
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    out.clear();
    uint8_t buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.insert(out.end(), buf, buf + n);
    fclose(f);
    return true;
}

} // namespace

uint64_t texture_hash(const void* data, size_t size)
{
    constexpr uint64_t kFirst = 0x87C37B91114253D5ull, kSecond = 0x4CF5AD432745937Full;
    auto first = [](uint64_t w) { return rotl(w * kFirst, 31) * kSecond; };
    auto second = [](uint64_t w) { return rotl(w * kSecond, 33) * kFirst; };
    const auto* p = static_cast<const uint8_t*>(data);
    uint64_t a = 0, b = 0;
    size_t at = 0;
    for (; at + 16 <= size; at += 16) {
        a = (rotl(a ^ first(le_word(p + at, 8)), 27) + b) * 5 + 0x52DCE729;
        b = (rotl(b ^ second(le_word(p + at + 8, 8)), 31) + a) * 5 + 0x38495AB5;
    }
    const size_t rest = size - at, low = std::min<size_t>(rest, 8);
    a ^= first(le_word(p + at, low)) ^ uint64_t(size);
    b ^= second(le_word(p + at + low, rest - low)) ^ uint64_t(size);
    a += b;
    b += a;
    return finish(a) + finish(b);
}

uint64_t wheel_logo_prepare(const std::wstring& picture, const std::wstring& folder, std::wstring& pool_path,
                            std::string& error)
{
    std::vector<uint8_t> bytes;
    if (!read_file(picture, bytes) || bytes.empty()) {
        error = "cannot read the picture";
        return 0;
    }
    char hex[17];
    std::snprintf(hex, sizeof hex, "%016llx", (unsigned long long)texture_hash(bytes.data(), bytes.size()));
    const uint64_t texture = texture_hash(std::string("customradio_") + hex);
    CreateDirectoryW(folder.c_str(), nullptr);
    pool_path = folder + L"\\" + std::wstring(hex, hex + 16) + L".ttpf";
    if (GetFileAttributesW(pool_path.c_str()) != INVALID_FILE_ATTRIBUTES) return texture;
    std::vector<uint8_t> rgba;
    if (!load_rgba(picture, rgba, error)) return 0;
    for (size_t i = 0; i < rgba.size(); i += 4)   // premultiplied alpha, as the game's logos
        for (int c = 0; c < 3; ++c) rgba[i + c] = uint8_t(rgba[i + c] * rgba[i + 3] / 255);
    const std::vector<uint8_t> file = pool(texture, pixels(rgba));
    const std::wstring part = pool_path + L".part";
    FILE* f = _wfopen(part.c_str(), L"wb");
    if (!f) {
        error = "cannot write the logo file";
        return 0;
    }
    const bool written = fwrite(file.data(), 1, file.size(), f) == file.size();
    fclose(f);
    if (!written || !MoveFileExW(part.c_str(), pool_path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(part.c_str());
        error = "cannot write the logo file";
        return 0;
    }
    return texture;
}

} // namespace fm
