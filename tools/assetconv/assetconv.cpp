// assetconv - converts the original game assets into the PSP data folder.
//
// usage: assetconv [input_dir] [output_dir]        (defaults: data_orig data)
//
//   *.gfx          LGX images -> Lanczos downscale to 9/16, 8-bit indexed P8I v2
//   *.zik, *.mp3   re-encoded with ffmpeg to 44.1 kHz / 128 kb/s MP3, same file name
//   everything else (.lft fonts, .sfx banks, levels, ...) is copied unchanged
//
// The input is never modified. The output folder is deleted and rebuilt.
// ffmpeg is taken from PATH when it has libmp3lame; otherwise a static build is
// downloaded once into bin/ffmpeg-static next to this program.
// Build: g++ -O2 -std=c++17 -pthread -o bin/assetconv assetconv.cpp
// (tools/convert_assets.sh does that for you.)

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace fs = std::filesystem;
typedef std::vector<uint8_t> Bytes;

static const char* kAudioRate = "44100";
static const char* kAudioBitrate = "128k";

#if defined(__aarch64__)
#define FFMPEG_URL "https://johnvansickle.com/ffmpeg/releases/ffmpeg-release-arm64-static.tar.xz"
#else
#define FFMPEG_URL "https://johnvansickle.com/ffmpeg/releases/ffmpeg-release-amd64-static.tar.xz"
#endif

// ---------------------------------------------------------------- bytes / files

static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static int32_t rd32(const uint8_t* p) {
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

static void wr16(Bytes& b, unsigned v) {
    b.push_back((uint8_t)(v & 255));
    b.push_back((uint8_t)((v >> 8) & 255));
}

static void wr32(Bytes& b, int32_t v) {
    uint32_t u = (uint32_t)v;
    for (int i = 0; i < 4; i++) b.push_back((uint8_t)((u >> (8 * i)) & 255));
}

static Bytes read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw std::runtime_error("cannot read " + p.string());
    f.seekg(0, std::ios::end);
    std::streamoff n = f.tellg();
    f.seekg(0);
    Bytes b((size_t)n);
    if (n > 0) f.read((char*)b.data(), n);
    if (!f) throw std::runtime_error("read failed: " + p.string());
    return b;
}

static void write_file(const fs::path& p, const Bytes& b) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) throw std::runtime_error("cannot write " + p.string());
    if (!b.empty()) f.write((const char*)b.data(), (std::streamsize)b.size());
    f.close();
    if (!f) throw std::runtime_error("write failed: " + p.string());
}

// ---------------------------------------------------------------- LGX decoding

static uint32_t pack_rgb(unsigned r, unsigned g, unsigned b) { return (r << 16) | (g << 8) | b; }
static int chan(uint32_t rgb, int c) { return (int)((rgb >> (16 - 8 * c)) & 255); }

struct Image {
    int w = 0, h = 0, version = 0;
    std::vector<uint32_t> px;  // 0x00RRGGBB
    uint32_t key = 0;          // transparent colour
};

// LGX: "LGX", version (0 = RGB565 raw, 1 = RGB555 RLE), u16 w, u16 h, u16 depth (16).
static Image decode_lgx(const uint8_t* blob, size_t size) {
    if (size < 10) throw std::runtime_error("LGX header is truncated");
    int version = blob[3];
    int w = rd16(blob + 4), h = rd16(blob + 6), depth = rd16(blob + 8);
    if (memcmp(blob, "LGX", 3) != 0 || version > 1 || depth != 16 || !w || !h)
        throw std::runtime_error("unsupported LGX header");
    size_t pixels = (size_t)w * (size_t)h;
    const uint8_t* payload = blob + 10;
    size_t psize = size - 10;

    std::vector<uint16_t> v;
    v.reserve(pixels);
    if (version == 0) {
        if (psize < pixels * 2) throw std::runtime_error("LGX v0 pixel data is truncated");
        for (size_t i = 0; i < pixels; i++) v.push_back(rd16(payload + 2 * i));
    } else {
        if (psize & 1) throw std::runtime_error("LGX v1 payload has an odd byte count");
        size_t words = psize / 2, i = 0;
        while (v.size() < pixels) {
            if (i >= words) throw std::runtime_error("LGX v1 RLE stream ended early");
            unsigned token = rd16(payload + 2 * i++);
            if (token & 0x8000) {
                size_t run = token & 0x7FFF;
                if (run == 0 || i >= words) throw std::runtime_error("invalid LGX v1 run");
                unsigned colour = rd16(payload + 2 * i++);
                if (colour >= 0x8000 || run > pixels - v.size())
                    throw std::runtime_error("LGX v1 run exceeds image bounds");
                v.insert(v.end(), run, (uint16_t)colour);
            } else {
                v.push_back((uint16_t)token);
            }
        }
        // Like the game's decoder: stop at w*h pixels, ignore trailing padding.
    }

    Image img;
    img.w = w; img.h = h; img.version = version;
    img.px.resize(pixels);
    if (version == 0) {
        for (size_t i = 0; i < pixels; i++) {
            unsigned c = v[i];
            img.px[i] = pack_rgb(((c >> 11) & 31) * 255 / 31, ((c >> 5) & 63) * 255 / 63, (c & 31) * 255 / 31);
        }
        img.key = pack_rgb(30 * 255 / 31, 52 * 255 / 63, 18 * 255 / 31);  // RGB(246,210,148)
    } else {
        for (size_t i = 0; i < pixels; i++) {
            unsigned c = v[i];
            img.px[i] = pack_rgb(((c >> 10) & 31) * 255 / 31, ((c >> 5) & 31) * 255 / 31, (c & 31) * 255 / 31);
        }
        img.key = pack_rgb(30 * 255 / 31, 25 * 255 / 31, 18 * 255 / 31);  // RGB(246,205,148)
    }
    return img;
}

// ---------------------------------------------------------------- Lanczos resize

struct Taps {
    int ksize = 0;
    std::vector<int> first, count;
    std::vector<float> w;  // out * ksize
};

static double lanczos3(double x) {
    if (x <= -3.0 || x >= 3.0) return 0.0;
    if (x == 0.0) return 1.0;
    const double px = 3.14159265358979323846 * x;
    return 3.0 * std::sin(px) * std::sin(px / 3.0) / (px * px);
}

// Same window and normalisation as a standard separable Lanczos-3 downscale.
static Taps make_taps(int in, int out) {
    Taps t;
    const double scale = (double)in / (double)out;
    const double fs = scale > 1.0 ? scale : 1.0;
    const double support = 3.0 * fs;
    t.ksize = (int)std::ceil(support) * 2 + 1;
    t.first.resize(out);
    t.count.resize(out);
    t.w.assign((size_t)out * (size_t)t.ksize, 0.0f);
    for (int x = 0; x < out; x++) {
        const double center = (x + 0.5) * scale;
        int lo = (int)(center - support + 0.5);
        int hi = (int)(center + support + 0.5);
        if (lo < 0) lo = 0;
        if (hi > in) hi = in;
        if (lo > in - 1) lo = in - 1;
        int n = hi - lo;
        if (n < 1) n = 1;
        if (n > t.ksize) n = t.ksize;
        float* wp = &t.w[(size_t)x * (size_t)t.ksize];
        double sum = 0.0;
        for (int i = 0; i < n; i++) {
            const double v = lanczos3((lo + i - center + 0.5) / fs);
            wp[i] = (float)v;
            sum += v;
        }
        if (sum != 0.0)
            for (int i = 0; i < n; i++) wp[i] = (float)(wp[i] / sum);
        t.first[x] = lo;
        t.count[x] = n;
    }
    return t;
}

struct P4 { float c[4]; };  // premultiplied r, g, b, alpha (0..255)

static uint32_t clamp8(float v) {
    long r = std::lround(v);
    return (uint32_t)(r < 0 ? 0 : (r > 255 ? 255 : r));
}

// Premultiplied-alpha filtering avoids key-colour fringes; transparency is binary
// again afterwards (alpha < 128 -> key colour).
static std::vector<uint32_t> resize_keyed(const Image& img, int tw, int th) {
    const int w = img.w, h = img.h;
    std::vector<P4> a((size_t)w * h);
    for (size_t i = 0; i < a.size(); i++) {
        const uint32_t v = img.px[i];
        P4& p = a[i];
        if (v == img.key) {
            p.c[0] = p.c[1] = p.c[2] = p.c[3] = 0.0f;
        } else {
            p.c[0] = (float)((v >> 16) & 255);
            p.c[1] = (float)((v >> 8) & 255);
            p.c[2] = (float)(v & 255);
            p.c[3] = 255.0f;
        }
    }

    const Taps tx = make_taps(w, tw), ty = make_taps(h, th);

    std::vector<P4> tmp((size_t)tw * h);  // horizontal pass
    for (int y = 0; y < h; y++) {
        const P4* row = &a[(size_t)y * w];
        for (int x = 0; x < tw; x++) {
            const float* wt = &tx.w[(size_t)x * tx.ksize];
            const int lo = tx.first[x], n = tx.count[x];
            float acc[4] = {0, 0, 0, 0};
            for (int i = 0; i < n; i++)
                for (int c = 0; c < 4; c++) acc[c] += wt[i] * row[lo + i].c[c];
            for (int c = 0; c < 4; c++) tmp[(size_t)y * tw + x].c[c] = acc[c];
        }
    }

    std::vector<uint32_t> out((size_t)tw * th);  // vertical pass
    std::vector<P4> row(tw);
    for (int y = 0; y < th; y++) {
        const float* wt = &ty.w[(size_t)y * ty.ksize];
        const int lo = ty.first[y], n = ty.count[y];
        for (int x = 0; x < tw; x++) for (int c = 0; c < 4; c++) row[x].c[c] = 0.0f;
        for (int i = 0; i < n; i++) {
            const P4* src = &tmp[(size_t)(lo + i) * tw];
            for (int x = 0; x < tw; x++)
                for (int c = 0; c < 4; c++) row[x].c[c] += wt[i] * src[x].c[c];
        }
        for (int x = 0; x < tw; x++) {
            const float A = row[x].c[3];
            if (clamp8(A) < 128) {
                out[(size_t)y * tw + x] = img.key;
            } else {
                const float k = 255.0f / A;
                out[(size_t)y * tw + x] =
                    pack_rgb(clamp8(row[x].c[0] * k), clamp8(row[x].c[1] * k), clamp8(row[x].c[2] * k));
            }
        }
    }
    return out;
}

// ---------------------------------------------------------------- palette (median cut)

struct Entry { uint32_t rgb, n; };
struct Bucket { int lo, hi, ch; uint64_t score; };

static void rate_bucket(const std::vector<Entry>& e, Bucket& b) {
    b.ch = 0;
    b.score = 0;
    if (b.hi - b.lo < 2) return;
    int mn[3] = {255, 255, 255}, mx[3] = {0, 0, 0};
    uint64_t total = 0;
    for (int i = b.lo; i < b.hi; i++) {
        for (int c = 0; c < 3; c++) {
            const int v = chan(e[i].rgb, c);
            mn[c] = std::min(mn[c], v);
            mx[c] = std::max(mx[c], v);
        }
        total += e[i].n;
    }
    int best = 0;
    for (int c = 1; c < 3; c++)
        if (mx[c] - mn[c] > mx[best] - mn[best]) best = c;
    b.ch = best;
    b.score = (uint64_t)(mx[best] - mn[best]) * total;
}

// Palette index 0 is the transparency key; up to 255 colours follow.
// Every distinct colour maps to its bucket exactly, so there is no nearest search.
static void quantize(const std::vector<uint32_t>& px, uint32_t key, uint8_t pal[768], std::vector<uint8_t>& idx) {
    std::unordered_map<uint32_t, uint32_t> counts;
    for (uint32_t v : px)
        if (v != key) counts[v]++;
    std::vector<Entry> e;
    e.reserve(counts.size());
    for (const auto& kv : counts) e.push_back({kv.first, kv.second});
    std::sort(e.begin(), e.end(), [](const Entry& x, const Entry& y) { return x.rgb < y.rgb; });

    std::vector<uint32_t> palette(1, key);
    std::unordered_map<uint32_t, uint8_t> map;
    map[key] = 0;

    if (!e.empty()) {
        std::vector<Bucket> bk(1);
        bk[0].lo = 0; bk[0].hi = (int)e.size();
        rate_bucket(e, bk[0]);
        while (bk.size() < 255) {
            int bi = -1;
            uint64_t best = 0;
            for (size_t i = 0; i < bk.size(); i++)
                if (bk[i].score > 0 && bk[i].score >= best) { best = bk[i].score; bi = (int)i; }
            if (bi < 0) break;
            const Bucket b = bk[bi];
            const int ch = b.ch;
            std::stable_sort(e.begin() + b.lo, e.begin() + b.hi,
                             [ch](const Entry& x, const Entry& y) { return chan(x.rgb, ch) < chan(y.rgb, ch); });
            uint64_t total = 0;
            for (int i = b.lo; i < b.hi; i++) total += e[i].n;
            uint64_t running = 0;
            int split = 1;  // split at the weighted median
            for (int j = 1; j < b.hi - b.lo; j++) {
                running += e[b.lo + j - 1].n;
                split = j;
                if (running * 2 >= total) break;
            }
            Bucket lower = {b.lo, b.lo + split, 0, 0}, upper = {b.lo + split, b.hi, 0, 0};
            rate_bucket(e, lower);
            rate_bucket(e, upper);
            bk[bi] = lower;
            bk.insert(bk.begin() + bi + 1, upper);
        }
        for (size_t i = 0; i < bk.size(); i++) {
            uint64_t total = 0, sum[3] = {0, 0, 0};
            for (int j = bk[i].lo; j < bk[i].hi; j++) {
                total += e[j].n;
                for (int c = 0; c < 3; c++) sum[c] += (uint64_t)chan(e[j].rgb, c) * e[j].n;
            }
            unsigned col[3];
            for (int c = 0; c < 3; c++) col[c] = (unsigned)(sum[c] / total);
            // A real colour must never equal the key, or the colour-key blit hides it.
            if (pack_rgb(col[0], col[1], col[2]) == key) {
                if (col[0] < 255) col[0]++; else col[0]--;
            }
            palette.push_back(pack_rgb(col[0], col[1], col[2]));
            for (int j = bk[i].lo; j < bk[i].hi; j++) map[e[j].rgb] = (uint8_t)(i + 1);
        }
    }

    memset(pal, 0, 768);
    for (size_t i = 0; i < palette.size() && i < 256; i++) {
        pal[i * 3 + 0] = (uint8_t)chan(palette[i], 0);
        pal[i * 3 + 1] = (uint8_t)chan(palette[i], 1);
        pal[i * 3 + 2] = (uint8_t)chan(palette[i], 2);
    }
    idx.resize(px.size());
    for (size_t i = 0; i < px.size(); i++) idx[i] = map[px[i]];
}

// ---------------------------------------------------------------- P8I encoding

// PackBits variant read by the game: 0..127 = literal run of n+1, 0x80|n = n+1 repeats.
static Bytes packbits(const std::vector<uint8_t>& d) {
    Bytes out;
    const size_t n = d.size();
    size_t i = 0;
    while (i < n) {
        size_t run = 1;
        while (i + run < n && run < 128 && d[i + run] == d[i]) run++;
        if (run >= 3) {
            out.push_back((uint8_t)(0x80 | (run - 1)));
            out.push_back(d[i]);
            i += run;
            continue;
        }
        const size_t start = i;
        i += run;
        while (i < n && i - start < 128) {
            run = 1;
            while (i + run < n && run < 128 && d[i + run] == d[i]) run++;
            if (run >= 3) break;
            const size_t take = std::min(run, 128 - (i - start));
            i += take;
            if (take < run) break;
        }
        out.push_back((uint8_t)(i - start - 1));
        out.insert(out.end(), d.begin() + start, d.begin() + i);
    }
    return out;
}

// P8I v2: "P8I", 2, u16 w, u16 h (physical), u16 depth 8, then u16 logical w,
// u16 logical h, u8 source LGX version, 768-byte palette, PackBits indices.
static Bytes convert_image(const uint8_t* blob, size_t size) {
    const Image img = decode_lgx(blob, size);
    const int tw = std::max(1, (img.w * 9 + 8) / 16);
    const int th = std::max(1, (img.h * 9 + 8) / 16);
    const std::vector<uint32_t> scaled = resize_keyed(img, tw, th);

    uint8_t pal[768];
    std::vector<uint8_t> idx;
    quantize(scaled, img.key, pal, idx);

    Bytes out;
    out.push_back('P'); out.push_back('8'); out.push_back('I');
    out.push_back(2);
    wr16(out, (unsigned)tw);
    wr16(out, (unsigned)th);
    wr16(out, 8);
    wr16(out, (unsigned)img.w);
    wr16(out, (unsigned)img.h);
    out.push_back((uint8_t)img.version);
    out.insert(out.end(), pal, pal + 768);
    const Bytes packed = packbits(idx);
    out.insert(out.end(), packed.begin(), packed.end());
    return out;
}

// .gfx bank: i32 count, then per image: i32 xspot, i32 yspot, i32 size, blob.
static std::string convert_gfx(const fs::path& in, const fs::path& out) {
    const Bytes raw = read_file(in);
    if (raw.size() < 4) throw std::runtime_error("shorter than its image count");
    const int32_t count = rd32(raw.data());
    if (count < 0 || count > 4096) throw std::runtime_error("invalid image count " + std::to_string(count));

    Bytes res;
    wr32(res, count);
    size_t pos = 4;
    int converted = 0;
    for (int32_t i = 0; i < count; i++) {
        if (pos + 12 > raw.size()) throw std::runtime_error("image " + std::to_string(i) + ": truncated header");
        const int32_t xs = rd32(&raw[pos]), ys = rd32(&raw[pos + 4]), size = rd32(&raw[pos + 8]);
        pos += 12;
        if (size < 10 || (size_t)size > raw.size() - pos)
            throw std::runtime_error("image " + std::to_string(i) + ": invalid payload size");
        const uint8_t* blob = &raw[pos];
        pos += (size_t)size;
        Bytes nb;
        if (memcmp(blob, "LGX", 3) == 0) {
            nb = convert_image(blob, (size_t)size);
            converted++;
        } else if (memcmp(blob, "P8I", 3) == 0) {
            nb.assign(blob, blob + size);  // already converted
        } else {
            throw std::runtime_error("image " + std::to_string(i) + ": unknown image format");
        }
        wr32(res, xs);
        wr32(res, ys);
        wr32(res, (int32_t)nb.size());
        res.insert(res.end(), nb.begin(), nb.end());
    }
    if (pos != raw.size()) throw std::runtime_error("unexpected trailing bytes");
    write_file(out, res);
    return std::to_string(converted) + " images, " + std::to_string(raw.size()) + " -> " +
           std::to_string(res.size()) + " bytes";
}

// ---------------------------------------------------------------- audio / ffmpeg

static bool ffmpeg_usable(const std::string& ff) {
    const std::string cmd = "'" + ff + "' -hide_banner -encoders 2>/dev/null | grep -q libmp3lame";
    return std::system(cmd.c_str()) == 0;
}

static std::string find_ffmpeg(const fs::path& exe_dir) {
    if (const char* path = std::getenv("PATH")) {
        const std::string p = path;
        size_t start = 0;
        while (start <= p.size()) {
            size_t end = p.find(':', start);
            if (end == std::string::npos) end = p.size();
            if (end > start) {
                const std::string cand = p.substr(start, end - start) + "/ffmpeg";
                if (access(cand.c_str(), X_OK) == 0 && fs::is_regular_file(cand) && ffmpeg_usable(cand)) return cand;
            }
            start = end + 1;
        }
    }
    const fs::path dir = exe_dir / "ffmpeg-static";
    const std::string local = (dir / "ffmpeg").string();
    if (fs::exists(local) && ffmpeg_usable(local)) return local;

    std::fprintf(stderr, "ffmpeg with libmp3lame not found, downloading a static build...\n");
    const std::string cmd = "mkdir -p '" + dir.string() + "' && curl -fsSL " FFMPEG_URL " | tar -xJ -C '" +
                            dir.string() + "' --strip-components=1 --wildcards '*/ffmpeg'";
    if (std::system(cmd.c_str()) != 0)
        throw std::runtime_error("ffmpeg download failed (needs curl and xz-utils), or install ffmpeg yourself");
    if (!ffmpeg_usable(local)) throw std::runtime_error("downloaded ffmpeg does not run or lacks libmp3lame");
    return local;
}

static void convert_audio(const std::string& ffmpeg, const fs::path& in, const fs::path& out) {
    fs::path tmp = out;
    tmp += ".tmp";
    // -f mp3 is needed because the output keeps its .zik name.
    std::vector<std::string> args = {ffmpeg, "-nostdin", "-hide_banner", "-loglevel", "error", "-y",
                                     "-i", in.string(), "-vn", "-ar", kAudioRate,
                                     "-codec:a", "libmp3lame", "-b:a", kAudioBitrate,
                                     "-f", "mp3", tmp.string()};
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);

    int fd[2];
    if (pipe2(fd, O_CLOEXEC) != 0) throw std::runtime_error("pipe failed");
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_adddup2(&fa, fd[1], 2);  // capture stderr
    pid_t pid = 0;
    const int rc = posix_spawnp(&pid, ffmpeg.c_str(), &fa, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&fa);
    close(fd[1]);
    if (rc != 0) {
        close(fd[0]);
        throw std::runtime_error("cannot start ffmpeg");
    }
    std::string err;
    char buf[512];
    for (;;) {
        const ssize_t n = read(fd[0], buf, sizeof buf);
        if (n > 0) err.append(buf, (size_t)n);
        else if (n == 0) break;
        else if (errno != EINTR) break;
    }
    close(fd[0]);
    int status = 0;
    waitpid(pid, &status, 0);

    std::error_code ec;
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || !fs::exists(tmp, ec) || fs::file_size(tmp, ec) == 0) {
        fs::remove(tmp, ec);
        throw std::runtime_error(err.empty() ? "ffmpeg failed" : err);
    }
    fs::rename(tmp, out);
}

// ---------------------------------------------------------------- driver

enum Kind { K_COPY, K_GFX, K_AUDIO };

struct Item {
    fs::path rel;
    uintmax_t size;
    Kind kind;
};

static std::string lower_ext(const fs::path& p) {
    std::string e = p.extension().string();
    for (char& c : e) c = (char)std::tolower((unsigned char)c);
    return e;
}

// true if a is b or lies inside b
static bool inside(fs::path a, const fs::path& b) {
    for (;;) {
        if (a == b) return true;
        if (!a.has_parent_path() || a == a.parent_path()) return false;
        a = a.parent_path();
    }
}

static int run(const fs::path& in_arg, const fs::path& out_arg) {
    const auto t0 = std::chrono::steady_clock::now();
    const fs::path in = fs::weakly_canonical(fs::absolute(in_arg));
    const fs::path out = fs::weakly_canonical(fs::absolute(out_arg));
    if (!fs::is_directory(in)) throw std::runtime_error("input folder not found: " + in.string());
    if (inside(in, out) || inside(out, in))
        throw std::runtime_error("input and output folders must be separate (output is deleted first)");

    std::vector<Item> items;
    bool need_ffmpeg = false;
    for (const auto& e : fs::recursive_directory_iterator(in)) {
        if (!e.is_regular_file()) continue;
        Item it;
        it.rel = fs::relative(e.path(), in);
        it.size = e.file_size();
        const std::string ext = lower_ext(it.rel);
        it.kind = ext == ".gfx" ? K_GFX : (ext == ".zik" || ext == ".mp3") ? K_AUDIO : K_COPY;
        if (it.kind == K_AUDIO) need_ffmpeg = true;
        items.push_back(it);
    }
    if (items.empty()) throw std::runtime_error("no files in " + in.string());
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.size > b.size; });  // big jobs first

    std::string ffmpeg;
    if (need_ffmpeg) {
        std::error_code ec;
        ffmpeg = find_ffmpeg(fs::read_symlink("/proc/self/exe", ec).parent_path());
    }

    fs::remove_all(out);
    fs::create_directories(out);
    for (const Item& it : items) fs::create_directories((out / it.rel).parent_path());

    std::mutex mu;
    std::atomic<size_t> next(0);
    std::vector<std::string> failures;
    int n_gfx = 0, n_audio = 0, n_copy = 0;

    auto worker = [&]() {
        for (;;) {
            const size_t i = next.fetch_add(1);
            if (i >= items.size()) return;
            const Item& it = items[i];
            const fs::path src = in / it.rel, dst = out / it.rel;
            try {
                if (it.kind == K_GFX) {
                    const std::string info = convert_gfx(src, dst);
                    std::lock_guard<std::mutex> lock(mu);
                    n_gfx++;
                    std::printf("gfx    %s: %s\n", it.rel.c_str(), info.c_str());
                } else if (it.kind == K_AUDIO) {
                    convert_audio(ffmpeg, src, dst);
                    std::lock_guard<std::mutex> lock(mu);
                    n_audio++;
                    std::printf("audio  %s\n", it.rel.c_str());
                } else {
                    fs::copy_file(src, dst, fs::copy_options::overwrite_existing);
                    std::lock_guard<std::mutex> lock(mu);
                    n_copy++;
                }
            } catch (const std::exception& ex) {
                std::lock_guard<std::mutex> lock(mu);
                failures.push_back(it.rel.string() + ": " + ex.what());
            }
        }
    };

    size_t nthreads = std::thread::hardware_concurrency();
    if (nthreads < 1) nthreads = 1;
    if (nthreads > items.size()) nthreads = items.size();
    std::vector<std::thread> pool;
    for (size_t i = 0; i < nthreads; i++) pool.emplace_back(worker);
    for (std::thread& t : pool) t.join();

    for (const std::string& f : failures) std::fprintf(stderr, "ERROR %s\n", f.c_str());
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("%d gfx banks, %d audio files, %d files copied unchanged, %zu errors, %.1f s\n",
                n_gfx, n_audio, n_copy, failures.size(), secs);
    std::printf("output: %s\n", out.c_str());
    return failures.empty() ? 0 : 1;
}

int main(int argc, char** argv) {
    try {
        return run(argc > 1 ? argv[1] : "data_orig", argc > 2 ? argv[2] : "data");
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "error: %s\n", ex.what());
        return 1;
    }
}
