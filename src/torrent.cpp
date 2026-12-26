#include "torrent_internal.h"
#include "util.h"
#include <winhttp.h>
#include <wincrypt.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <chrono>
#include <thread>

namespace torrent {

double now_sec() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

// ---------------- SHA1 ----------------

struct Sha1Ctx {
    uint32_t h[5];
    uint64_t len;
    unsigned char buf[64];
    size_t buflen;
};

static uint32_t rol(uint32_t v, int b) { return (v << b) | (v >> (32 - b)); }

static void sha1_block(Sha1Ctx& c, const unsigned char* p) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++) w[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) | ((uint32_t)p[i * 4 + 2] << 8) | p[i * 4 + 3];
    for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = c.h[0], b = c.h[1], d = c.h[2], e = c.h[3], f = c.h[4];
    for (int i = 0; i < 80; i++) {
        uint32_t k, t;
        if (i < 20) { t = (b & d) | ((~b) & e); k = 0x5A827999; }
        else if (i < 40) { t = b ^ d ^ e; k = 0x6ED9EBA1; }
        else if (i < 60) { t = (b & d) | (b & e) | (d & e); k = 0x8F1BBCDC; }
        else { t = b ^ d ^ e; k = 0xCA62C1D6; }
        uint32_t tmp = rol(a, 5) + t + f + k + w[i];
        f = e; e = d; d = rol(b, 30); b = a; a = tmp;
    }
    c.h[0] += a; c.h[1] += b; c.h[2] += d; c.h[3] += e; c.h[4] += f;
}

void sha1(const void* data, size_t len, unsigned char out[20]) {
    Sha1Ctx c;
    c.h[0] = 0x67452301; c.h[1] = 0xEFCDAB89; c.h[2] = 0x98BADCFE; c.h[3] = 0x10325476; c.h[4] = 0xC3D2E1F0;
    c.len = 0; c.buflen = 0;
    const unsigned char* p = (const unsigned char*)data;
    size_t i = 0;
    while (i < len) {
        size_t n = std::min((size_t)64, len - i);
        memcpy(c.buf + c.buflen, p + i, n);
        c.buflen += n;
        i += n;
        if (c.buflen == 64) { sha1_block(c, c.buf); c.buflen = 0; }
    }
    uint64_t bits = (uint64_t)len * 8;
    c.buf[c.buflen++] = 0x80;
    if (c.buflen > 56) {
        while (c.buflen < 64) c.buf[c.buflen++] = 0;
        sha1_block(c, c.buf);
        c.buflen = 0;
    }
    while (c.buflen < 56) c.buf[c.buflen++] = 0;
    for (int j = 7; j >= 0; j--) c.buf[c.buflen++] = (unsigned char)(bits >> (j * 8));
    sha1_block(c, c.buf);
    for (int j = 0; j < 5; j++) {
        out[j * 4] = (unsigned char)(c.h[j] >> 24);
        out[j * 4 + 1] = (unsigned char)(c.h[j] >> 16);
        out[j * 4 + 2] = (unsigned char)(c.h[j] >> 8);
        out[j * 4 + 3] = (unsigned char)(c.h[j]);
    }
}

std::string sha1_hex(const std::string& data) {
    unsigned char h[20];
    sha1(data.data(), data.size(), h);
    return hex_encode(h, 20);
}

std::string hex_encode(const unsigned char* p, size_t n) {
    static const char* d = "0123456789abcdef";
    std::string out;
    out.reserve(n * 2);
    for (size_t i = 0; i < n; i++) { out.push_back(d[p[i] >> 4]); out.push_back(d[p[i] & 15]); }
    return out;
}
std::string hex_encode(const std::string& s) { return hex_encode((const unsigned char*)s.data(), s.size()); }

bool hex_decode(const std::string& s, std::string& out) {
    if (s.size() % 2) return false;
    out.clear();
    auto val = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < s.size(); i += 2) {
        int a = val(s[i]), b = val(s[i + 1]);
        if (a < 0 || b < 0) return false;
        out.push_back((char)((a << 4) | b));
    }
    return true;
}

std::string base32_decode(const std::string& s) {
    static const char* alpha = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    std::string out;
    int buffer = 0, bits = 0;
    for (char c : s) {
        if (c == '=') break;
        char u = (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
        const char* p = strchr(alpha, u);
        if (!p) continue;
        buffer = (buffer << 5) | (int)(p - alpha);
        bits += 5;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((char)((buffer >> bits) & 0xFF));
        }
    }
    return out;
}

std::string random_bytes(size_t n) {
    std::string out(n, '\0');
    HCRYPTPROV prov = 0;
    if (CryptAcquireContextA(&prov, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
        CryptGenRandom(prov, (DWORD)n, (BYTE*)&out[0]);
        CryptReleaseContext(prov, 0);
    } else {
        for (size_t i = 0; i < n; i++) out[i] = (char)(rand() & 0xFF);
    }
    return out;
}

std::string peer_id_new() {
    static const char* chars = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    std::string r = random_bytes(12);
    std::string out = "-ID1000-";
    for (int i = 0; i < 12; i++) out.push_back(chars[(unsigned char)r[i] % 62]);
    return out;
}

std::string url_encode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') out.push_back((char)c);
        else { out.push_back('%'); out.push_back(hex[c >> 4]); out.push_back(hex[c & 15]); }
    }
    return out;
}

std::string url_decode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size()) {
            auto val = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            int a = val(s[i + 1]), b = val(s[i + 2]);
            if (a >= 0 && b >= 0) { out.push_back((char)((a << 4) | b)); i += 2; continue; }
        }
        if (s[i] == '+') out.push_back(' ');
        else out.push_back(s[i]);
    }
    return out;
}

uint16_t read_u16(const unsigned char* p) { return (uint16_t)((p[0] << 8) | p[1]); }
uint32_t read_u32(const unsigned char* p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
uint64_t read_u64(const unsigned char* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v = (v << 8) | p[i];
    return v;
}
void write_u16(std::string& s, uint16_t v) { s.push_back((char)(v >> 8)); s.push_back((char)(v & 0xFF)); }
void write_u32(std::string& s, uint32_t v) { s.push_back((char)(v >> 24)); s.push_back((char)(v >> 16)); s.push_back((char)(v >> 8)); s.push_back((char)v); }
void write_u64(std::string& s, uint64_t v) { for (int i = 7; i >= 0; i--) s.push_back((char)(v >> (i * 8))); }

// ---------------- bencode ----------------

bool bdecode(const std::string& data, size_t& pos, BVal& out, int depth) {
    if (depth > 64 || pos >= data.size()) return false;
    char c = data[pos];
    if (c == 'i') {
        size_t end = data.find('e', pos + 1);
        if (end == std::string::npos) return false;
        std::string num = data.substr(pos + 1, end - pos - 1);
        if (num.empty()) return false;
        out.type = BVal::Int;
        out.i = strtoll(num.c_str(), nullptr, 10);
        pos = end + 1;
        return true;
    }
    if (c == 'l') {
        out.type = BVal::List;
        pos++;
        while (pos < data.size() && data[pos] != 'e') {
            BVal v;
            if (!bdecode(data, pos, v, depth + 1)) return false;
            out.list.push_back(std::move(v));
        }
        if (pos >= data.size()) return false;
        pos++;
        return true;
    }
    if (c == 'd') {
        out.type = BVal::Dict;
        pos++;
        while (pos < data.size() && data[pos] != 'e') {
            BVal k;
            if (!bdecode(data, pos, k, depth + 1) || k.type != BVal::Str) return false;
            BVal v;
            if (!bdecode(data, pos, v, depth + 1)) return false;
            out.dict[k.s] = std::move(v);
        }
        if (pos >= data.size()) return false;
        pos++;
        return true;
    }
    if (c >= '0' && c <= '9') {
        size_t colon = data.find(':', pos);
        if (colon == std::string::npos) return false;
        size_t len = (size_t)strtoull(data.substr(pos, colon - pos).c_str(), nullptr, 10);
        if (colon + 1 + len > data.size()) return false;
        out.type = BVal::Str;
        out.s = data.substr(colon + 1, len);
        pos = colon + 1 + len;
        return true;
    }
    return false;
}

static void bencode_into(const BVal& v, std::string& out) {
    switch (v.type) {
        case BVal::Int: out += "i" + std::to_string(v.i) + "e"; break;
        case BVal::Str: out += std::to_string(v.s.size()) + ":" + v.s; break;
        case BVal::Raw: out += v.s; break;
        case BVal::List:
            out += "l";
            for (auto& x : v.list) bencode_into(x, out);
            out += "e";
            break;
        case BVal::Dict:
            out += "d";
            for (auto& kv : v.dict) {
                out += std::to_string(kv.first.size()) + ":" + kv.first;
                bencode_into(kv.second, out);
            }
            out += "e";
            break;
    }
}

std::string bencode(const BVal& v) {
    std::string out;
    bencode_into(v, out);
    return out;
}

// ---------------- metadata ----------------

static std::string join_path_list(const BVal* list) {
    std::string out;
    if (!list || list->type != BVal::List) return out;
    for (auto& p : list->list) {
        if (p.type != BVal::Str) continue;
        if (!out.empty()) out += "/";
        out += p.s;
    }
    return out;
}

bool parse_info_dict(const std::string& info_bytes, const std::string& info_hash, TorrentMeta& out, std::string& err) {
    size_t pos = 0;
    BVal info;
    if (!bdecode(info_bytes, pos, info) || info.type != BVal::Dict) { err = "Invalid info dictionary"; return false; }
    out.info_bytes = info_bytes;
    out.info_hash = info_hash;
    out.info_hash_hex = hex_encode(info_hash);
    const BVal* name = info.get("name");
    if (!name) name = info.get("name.utf-8");
    out.name = name && name->type == BVal::Str ? name->s : out.info_hash_hex;
    const BVal* pl = info.get("piece length");
    if (!pl || pl->type != BVal::Int || pl->i <= 0) { err = "Invalid piece length"; return false; }
    out.piece_length = (uint32_t)pl->i;
    const BVal* pieces = info.get("pieces");
    if (!pieces || pieces->type != BVal::Str || pieces->s.size() % 20 != 0) { err = "Invalid pieces"; return false; }
    out.piece_hashes.clear();
    for (size_t i = 0; i + 20 <= pieces->s.size(); i += 20) out.piece_hashes.push_back(pieces->s.substr(i, 20));
    out.files.clear();
    out.total_size = 0;
    const BVal* length = info.get("length");
    if (length && length->type == BVal::Int) {
        out.single_file = true;
        TorrentFileInfo f;
        f.path = out.name;
        f.size = (uint64_t)length->i;
        f.offset = 0;
        out.files.push_back(f);
        out.total_size = f.size;
    } else {
        out.single_file = false;
        const BVal* files = info.get("files");
        if (!files || files->type != BVal::List) { err = "Torrent has no files"; return false; }
        uint64_t offset = 0;
        for (auto& fv : files->list) {
            if (fv.type != BVal::Dict) continue;
            const BVal* len = fv.get("length");
            if (!len || len->type != BVal::Int) continue;
            TorrentFileInfo f;
            f.path = join_path_list(fv.get("path"));
            if (f.path.empty()) f.path = "file";
            f.size = (uint64_t)len->i;
            f.offset = offset;
            const BVal* attr = fv.get("attr");
            if (attr && attr->type == BVal::Str && attr->s.find('p') != std::string::npos) f.padding = true;
            if (f.path.find(".pad/") == 0 || f.path.find("_____padding_file") != std::string::npos) f.padding = true;
            out.files.push_back(f);
            offset += f.size;
            if (!f.padding) out.total_size += f.size;
        }
    }
    if (out.piece_hashes.empty()) { err = "Torrent has no pieces"; return false; }
    out.valid = true;
    return true;
}

static void add_tracker(std::vector<std::string>& list, const std::string& t) {
    if (t.empty()) return;
    if (std::find(list.begin(), list.end(), t) == list.end()) list.push_back(t);
}

bool parse_torrent(const std::string& data, TorrentMeta& out, std::string& err) {
    out = TorrentMeta();
    if (data.empty() || data.size() > 32 * 1024 * 1024) { err = "Invalid torrent file"; return false; }
    size_t pos = 0;
    BVal root;
    if (!bdecode(data, pos, root) || root.type != BVal::Dict) { err = "Invalid torrent file"; return false; }
    const BVal* info = root.get("info");
    if (!info || info->type != BVal::Dict) { err = "Torrent has no info"; return false; }
    // find raw info span
    size_t ipos = 1;
    std::string info_bytes;
    while (ipos < data.size() && data[ipos] != 'e') {
        BVal k;
        if (!bdecode(data, ipos, k) || k.type != BVal::Str) break;
        size_t vstart = ipos;
        BVal v;
        if (!bdecode(data, ipos, v)) break;
        if (k.s == "info") { info_bytes = data.substr(vstart, ipos - vstart); break; }
    }
    if (info_bytes.empty()) { err = "Torrent info not found"; return false; }
    unsigned char h[20];
    sha1(info_bytes.data(), info_bytes.size(), h);
    std::string ih((const char*)h, 20);
    if (!parse_info_dict(info_bytes, ih, out, err)) return false;
    out.torrent_bytes = data;
    const BVal* ann = root.get("announce");
    if (ann && ann->type == BVal::Str) add_tracker(out.trackers, ann->s);
    const BVal* al = root.get("announce-list");
    if (al && al->type == BVal::List) {
        for (auto& tier : al->list) {
            if (tier.type == BVal::List) {
                for (auto& t : tier.list) if (t.type == BVal::Str) add_tracker(out.trackers, t.s);
            } else if (tier.type == BVal::Str) add_tracker(out.trackers, tier.s);
        }
    }
    const BVal* wl = root.get("url-list");
    if (wl) {
        if (wl->type == BVal::Str) out.web_seeds.push_back(wl->s);
        else if (wl->type == BVal::List) for (auto& w : wl->list) if (w.type == BVal::Str) out.web_seeds.push_back(w.s);
    }
    return true;
}

bool parse_magnet(const std::string& magnet, TorrentMeta& out, std::string& err) {
    out = TorrentMeta();
    std::string m = util::trim(magnet);
    if (m.size() < 8 || util::lower(m.substr(0, 8)) != "magnet:?") { err = "Not a magnet link"; return false; }
    std::string query = m.substr(8);
    std::string hash;
    for (auto& part : util::split(query, '&')) {
        auto eq = part.find('=');
        if (eq == std::string::npos) continue;
        std::string k = util::lower(part.substr(0, eq));
        std::string v = url_decode(part.substr(eq + 1));
        if (k == "xt") {
            std::string lv = util::lower(v);
            if (lv.rfind("urn:btih:", 0) == 0) {
                std::string h = v.substr(9);
                if (h.size() == 40) { if (!hex_decode(h, hash)) hash.clear(); }
                else if (h.size() == 32) hash = base32_decode(h);
            }
        } else if (k == "dn") {
            out.name = v;
        } else if (k == "tr") {
            add_tracker(out.trackers, v);
        } else if (k == "ws") {
            if (std::find(out.web_seeds.begin(), out.web_seeds.end(), v) == out.web_seeds.end()) out.web_seeds.push_back(v);
        } else if (k == "x.pe") {
            out.peers.push_back(v);
        }
    }
    if (hash.size() != 20) { err = "Magnet link has no valid info hash"; return false; }
    out.info_hash = hash;
    out.info_hash_hex = hex_encode(hash);
    if (out.name.empty()) out.name = out.info_hash_hex;
    out.valid = true;
    return true;
}

std::string make_magnet(const TorrentMeta& meta) {
    std::string m = "magnet:?xt=urn:btih:" + meta.info_hash_hex;
    if (!meta.name.empty()) m += "&dn=" + url_encode(meta.name);
    for (auto& t : meta.trackers) m += "&tr=" + url_encode(t);
    for (auto& w : meta.web_seeds) m += "&ws=" + url_encode(w);
    return m;
}

std::string info_hash_hex(const std::string& info_hash) { return hex_encode(info_hash); }

std::string build_torrent_bytes(const std::string& info_bytes, const std::vector<std::string>& trackers, const std::vector<std::string>& web_seeds) {
    std::string out = "d";
    if (!trackers.empty()) {
        out += "8:announce" + std::to_string(trackers[0].size()) + ":" + trackers[0];
        if (trackers.size() > 1) {
            out += "13:announce-listl";
            for (auto& t : trackers) out += "l" + std::to_string(t.size()) + ":" + t + "e";
            out += "e";
        }
    }
    out += "4:info" + info_bytes;
    if (!web_seeds.empty()) {
        out += "8:url-list";
        if (web_seeds.size() == 1) out += std::to_string(web_seeds[0].size()) + ":" + web_seeds[0];
        else {
            out += "l";
            for (auto& w : web_seeds) out += std::to_string(w.size()) + ":" + w;
            out += "e";
        }
    }
    out += "e";
    return out;
}

bool load_torrent_file(const std::string& path, TorrentMeta& out, std::string& err) {
    std::string data = util::read_text_file(path);
    if (data.empty()) { err = "Could not read torrent file"; return false; }
    return parse_torrent(data, out, err);
}

// ---------------- peer address helpers ----------------

std::string compact_peer(const std::string& ip, uint16_t port) {
    std::string out;
    unsigned long addr = inet_addr(ip.c_str());
    if (addr == INADDR_NONE) return out;
    out.append((const char*)&addr, 4);
    out.push_back((char)(port >> 8));
    out.push_back((char)(port & 0xFF));
    return out;
}

bool parse_peer_addr(const std::string& s, std::string& ip, uint16_t& port) {
    auto colon = s.rfind(':');
    if (colon == std::string::npos) return false;
    ip = s.substr(0, colon);
    port = (uint16_t)atoi(s.substr(colon + 1).c_str());
    return !ip.empty() && port > 0;
}

static void parse_compact_peers(const std::string& data, std::vector<std::string>& peers) {
    for (size_t i = 0; i + 6 <= data.size(); i += 6) {
        char ip[32];
        snprintf(ip, sizeof(ip), "%u.%u.%u.%u", (unsigned char)data[i], (unsigned char)data[i + 1], (unsigned char)data[i + 2], (unsigned char)data[i + 3]);
        uint16_t port = (uint16_t)(((unsigned char)data[i + 4] << 8) | (unsigned char)data[i + 5]);
        if (port > 0) peers.push_back(std::string(ip) + ":" + std::to_string(port));
    }
}

static void parse_compact_peers6(const std::string& data, std::vector<std::string>& peers) {
    for (size_t i = 0; i + 18 <= data.size(); i += 18) {
        char ip[64];
        snprintf(ip, sizeof(ip), "%x:%x:%x:%x:%x:%x:%x:%x",
                 (unsigned)((unsigned char)data[i] << 8 | (unsigned char)data[i + 1]),
                 (unsigned)((unsigned char)data[i + 2] << 8 | (unsigned char)data[i + 3]),
                 (unsigned)((unsigned char)data[i + 4] << 8 | (unsigned char)data[i + 5]),
                 (unsigned)((unsigned char)data[i + 6] << 8 | (unsigned char)data[i + 7]),
                 (unsigned)((unsigned char)data[i + 8] << 8 | (unsigned char)data[i + 9]),
                 (unsigned)((unsigned char)data[i + 10] << 8 | (unsigned char)data[i + 11]),
                 (unsigned)((unsigned char)data[i + 12] << 8 | (unsigned char)data[i + 13]),
                 (unsigned)((unsigned char)data[i + 14] << 8 | (unsigned char)data[i + 15]));
        uint16_t port = (uint16_t)(((unsigned char)data[i + 16] << 8) | (unsigned char)data[i + 17]);
        if (port > 0) peers.push_back("[" + std::string(ip) + "]:" + std::to_string(port));
    }
}

// ---------------- HTTP tracker ----------------

static bool winhttp_get(const std::string& url, std::string& body, std::string& err, size_t max_bytes = 4 * 1024 * 1024) {
    std::wstring wurl = util::wide(url);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[512] = {0}, path[8192] = {0}, extra[8192] = {0};
    uc.lpszHostName = host; uc.dwHostNameLength = 511;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 8191;
    uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 8191;
    if (!WinHttpCrackUrl(wurl.c_str(), (DWORD)wurl.size(), 0, &uc)) { err = "Invalid tracker URL"; return false; }
    bool https = uc.nScheme == INTERNET_SCHEME_HTTPS;
    HINTERNET ses = WinHttpOpen(L"InstantDownloadManager/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) { err = "WinHTTP init failed"; return false; }
    WinHttpSetTimeouts(ses, 6000, 6000, 8000, 8000);
    HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0);
    if (!con) { WinHttpCloseHandle(ses); err = "Tracker connect failed"; return false; }
    std::wstring fullpath = std::wstring(path) + extra;
    HINTERNET req = WinHttpOpenRequest(con, L"GET", fullpath.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, https ? WINHTTP_FLAG_SECURE : 0);
    if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); err = "Tracker request failed"; return false; }
    bool ok = false;
    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(req, nullptr)) {
        DWORD status = 0, len = sizeof(status);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &len, WINHTTP_NO_HEADER_INDEX);
        if (status == 200) {
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(req, &avail) && avail > 0) {
                std::string chunk(avail, '\0');
                DWORD read = 0;
                if (!WinHttpReadData(req, &chunk[0], avail, &read) || read == 0) break;
                body.append(chunk.data(), read);
                if (body.size() > max_bytes) break;
            }
            ok = true;
        } else {
            err = "Tracker HTTP " + std::to_string(status);
        }
    } else {
        err = "Tracker request failed";
    }
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return ok;
}

bool http_announce(const std::string& url, const std::string& info_hash, const std::string& peer_id, int port,
                   uint64_t uploaded, uint64_t downloaded, uint64_t left, const std::string& event,
                   std::vector<std::string>& peers, int& interval, std::string& err) {
    if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) { err = "Not an HTTP tracker"; return false; }
    std::string u = url;
    u += (u.find('?') == std::string::npos ? "?" : "&");
    u += "info_hash=" + url_encode(info_hash);
    u += "&peer_id=" + url_encode(peer_id);
    u += "&port=" + std::to_string(port);
    u += "&uploaded=" + std::to_string(uploaded);
    u += "&downloaded=" + std::to_string(downloaded);
    u += "&left=" + std::to_string(left);
    u += "&compact=1&numwant=80";
    if (!event.empty()) u += "&event=" + event;
    std::string body;
    if (!winhttp_get(u, body, err)) return false;
    size_t pos = 0;
    BVal root;
    if (!bdecode(body, pos, root) || root.type != BVal::Dict) { err = "Invalid tracker response"; return false; }
    if (const BVal* fr = root.get("failure reason")) { if (fr->type == BVal::Str) err = fr->s; return false; }
    if (const BVal* iv = root.get("interval")) { if (iv->type == BVal::Int) interval = (int)iv->i; }
    if (const BVal* p = root.get("peers")) {
        if (p->type == BVal::Str) parse_compact_peers(p->s, peers);
        else if (p->type == BVal::List) {
            for (auto& d : p->list) {
                if (d.type != BVal::Dict) continue;
                const BVal* ip = d.get("ip"); const BVal* pt = d.get("port");
                if (ip && ip->type == BVal::Str && pt && pt->type == BVal::Int) peers.push_back(ip->s + ":" + std::to_string(pt->i));
            }
        }
    }
    if (const BVal* p6 = root.get("peers6")) { if (p6->type == BVal::Str) parse_compact_peers6(p6->s, peers); }
    return true;
}

// ---------------- UDP tracker ----------------

static bool udp_tracker_exchange(SOCKET s, const sockaddr_storage& addr, int addrlen, const std::string& req, std::string& resp) {
    if (sendto(s, req.data(), (int)req.size(), 0, (const sockaddr*)&addr, addrlen) < 0) return false;
    resp.resize(4096);
    fd_set rfds; FD_ZERO(&rfds); FD_SET(s, &rfds);
    timeval tv{5, 0};
    int r = select(0, &rfds, nullptr, nullptr, &tv);
    if (r <= 0) return false;
    int n = recvfrom(s, &resp[0], (int)resp.size(), 0, nullptr, nullptr);
    if (n < 8) return false;
    resp.resize(n);
    return true;
}

bool udp_announce(const std::string& url, const std::string& info_hash, const std::string& peer_id, int port,
                  uint64_t uploaded, uint64_t downloaded, uint64_t left, const std::string& event,
                  std::vector<std::string>& peers, int& interval, std::string& err) {
    if (url.rfind("udp://", 0) != 0) { err = "Not a UDP tracker"; return false; }
    std::string rest = url.substr(6);
    auto slash = rest.find('/');
    std::string hostport = slash == std::string::npos ? rest : rest.substr(0, slash);
    std::string host = hostport;
    std::string portstr = "80";
    auto colon = hostport.rfind(':');
    if (colon != std::string::npos) { host = hostport.substr(0, colon); portstr = hostport.substr(colon + 1); }
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), portstr.c_str(), &hints, &res) != 0 || !res) { err = "Tracker resolve failed"; return false; }
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) { freeaddrinfo(res); err = "Socket failed"; return false; }
    sockaddr_storage addr{};
    memcpy(&addr, res->ai_addr, res->ai_addrlen);
    int addrlen = (int)res->ai_addrlen;
    freeaddrinfo(res);
    std::string tx = random_bytes(4);
    std::string req;
    write_u64(req, 0x41727101980ULL);
    write_u32(req, 0);
    req += tx;
    std::string resp;
    if (!udp_tracker_exchange(s, addr, addrlen, req, resp) || resp.size() < 16) { closesocket(s); err = "UDP tracker connect failed"; return false; }
    if (read_u32((const unsigned char*)resp.data()) != 0 || resp.substr(4, 4) != tx) { closesocket(s); err = "UDP tracker bad connect"; return false; }
    uint64_t conn = read_u64((const unsigned char*)resp.data() + 8);
    std::string tx2 = random_bytes(4);
    req.clear();
    write_u64(req, conn);
    write_u32(req, 1);
    req += tx2;
    req += info_hash;
    req += peer_id;
    write_u64(req, downloaded);
    write_u64(req, left);
    write_u64(req, uploaded);
    uint32_t ev = 0;
    if (event == "completed") ev = 1;
    else if (event == "started") ev = 2;
    else if (event == "stopped") ev = 3;
    write_u32(req, ev);
    write_u32(req, 0);
    write_u32(req, (uint32_t)(rand() & 0x7FFFFFFF));
    write_u32(req, (uint32_t)-1);
    write_u16(req, (uint16_t)port);
    if (!udp_tracker_exchange(s, addr, addrlen, req, resp) || resp.size() < 20) { closesocket(s); err = "UDP tracker announce failed"; return false; }
    closesocket(s);
    if (read_u32((const unsigned char*)resp.data()) != 1 || resp.substr(4, 4) != tx2) { err = "UDP tracker bad response"; return false; }
    interval = (int)read_u32((const unsigned char*)resp.data() + 8);
    parse_compact_peers(resp.substr(20), peers);
    return true;
}

void tracker_announce_all(const std::vector<std::string>& trackers, const std::string& info_hash, const std::string& peer_id, int port,
                          uint64_t uploaded, uint64_t downloaded, uint64_t left, const std::string& event,
                          std::vector<std::string>& peers, int& interval) {
    interval = 1800;
    for (auto& t : trackers) {
        std::string err;
        int iv = 0;
        std::vector<std::string> got;
        bool ok = false;
        if (t.rfind("udp://", 0) == 0) ok = udp_announce(t, info_hash, peer_id, port, uploaded, downloaded, left, event, got, iv, err);
        else ok = http_announce(t, info_hash, peer_id, port, uploaded, downloaded, left, event, got, iv, err);
        if (ok) {
            for (auto& p : got) peers.push_back(p);
            if (iv > 0 && iv < interval) interval = iv;
        }
    }
}

// ---------------- DHT ----------------

static std::string dht_query(const std::string& q, const std::string& args_bencoded, const std::string& tx) {
    std::string out = "d1:ad" + args_bencoded + "e1:q" + std::to_string(q.size()) + ":" + q + "1:t" + std::to_string(tx.size()) + ":" + tx + "1:y1:qe";
    return out;
}

static std::string dht_response(const std::string& tx, const std::string& r_bencoded) {
    return "d1:rd" + r_bencoded + "e1:t" + std::to_string(tx.size()) + ":" + tx + "1:y1:re";
}

static std::string dht_args_id(const std::string& id) { return "1:id20:" + id; }

struct DhtNode {
    std::string id;
    std::string ip;
    uint16_t port = 0;
    double last_query = 0;
    std::string token;
    double last_seen = 0;
};

static std::string dht_target(const std::string& info_hash) { return "9:info_hash20:" + info_hash; }

void dht_lookup_thread(const std::string& info_hash, const std::string& peer_id, int port,
                       std::function<void(const std::string&)> add_peer, std::atomic<bool>* stop) {
    (void)peer_id;
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return;
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = INADDR_ANY;
    local.sin_port = 0;
    bind(s, (sockaddr*)&local, sizeof(local));
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
    std::string node_id = random_bytes(20);
    std::vector<DhtNode> nodes;
    std::set<std::string> seen_peers;
    auto send_to = [&](const std::string& ip, uint16_t p, const std::string& data) {
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(p);
        a.sin_addr.s_addr = inet_addr(ip.c_str());
        if (a.sin_addr.s_addr == INADDR_NONE) return;
        sendto(s, data.data(), (int)data.size(), 0, (sockaddr*)&a, sizeof(a));
    };
    auto add_node = [&](const std::string& id, const std::string& ip, uint16_t p) {
        if (id.size() != 20 || p == 0 || ip == "0.0.0.0") return;
        for (auto& n : nodes) if (n.id == id) { n.last_seen = now_sec(); return; }
        if (nodes.size() >= 200) return;
        DhtNode n; n.id = id; n.ip = ip; n.port = p; n.last_seen = now_sec();
        nodes.push_back(n);
    };
    auto parse_nodes = [&](const std::string& compact) {
        for (size_t i = 0; i + 26 <= compact.size(); i += 26) {
            std::string id = compact.substr(i, 20);
            char ip[32];
            snprintf(ip, sizeof(ip), "%u.%u.%u.%u", (unsigned char)compact[i + 20], (unsigned char)compact[i + 21], (unsigned char)compact[i + 22], (unsigned char)compact[i + 23]);
            uint16_t p = (uint16_t)(((unsigned char)compact[i + 24] << 8) | (unsigned char)compact[i + 25]);
            add_node(id, ip, p);
        }
    };
    // bootstrap
    const char* boot_hosts[] = {"router.bittorrent.com", "router.utorrent.com", "dht.transmissionbt.com", "dht.libtorrent.org"};
    const char* boot_ports[] = {"6881", "6881", "6881", "25401"};
    for (int i = 0; i < 4; i++) {
        addrinfo hints{}; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
        addrinfo* res = nullptr;
        if (getaddrinfo(boot_hosts[i], boot_ports[i], &hints, &res) == 0 && res) {
            sockaddr_in a{}; memcpy(&a, res->ai_addr, sizeof(a));
            char ip[32]; inet_ntop(AF_INET, &a.sin_addr, ip, sizeof(ip));
            uint16_t p = ntohs(a.sin_port);
            freeaddrinfo(res);
            std::string tx = random_bytes(2);
            std::string args = dht_args_id(node_id) + "6:target20:" + node_id;
            send_to(ip, p, dht_query("find_node", args, tx));
        }
    }
    double start = now_sec();
    double last_boot = start;
    double last_query = 0;
    double last_announce = 0;
    char buf[4096];
    while (!stop->load()) {
        double now = now_sec();
        if (now - start > 600.0) break;
        // query closest nodes
        if (now - last_query > 2.0 && !nodes.empty()) {
            last_query = now;
            std::vector<DhtNode*> order;
            for (auto& n : nodes) order.push_back(&n);
            std::sort(order.begin(), order.end(), [&](DhtNode* a, DhtNode* b) {
                int c = memcmp(a->id.data(), info_hash.data(), 20);
                int d = memcmp(b->id.data(), info_hash.data(), 20);
                return c < d;
            });
            int sent = 0;
            for (auto* n : order) {
                if (sent >= 8) break;
                if (now - n->last_query < 15.0) continue;
                n->last_query = now;
                std::string tx = random_bytes(2);
                std::string args = dht_args_id(node_id) + dht_target(info_hash);
                send_to(n->ip, n->port, dht_query("get_peers", args, tx));
                sent++;
            }
        }
        if (now - last_boot > 60.0 && nodes.size() < 8) {
            last_boot = now;
            for (int i = 0; i < 4; i++) {
                addrinfo hints{}; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
                addrinfo* res = nullptr;
                if (getaddrinfo(boot_hosts[i], boot_ports[i], &hints, &res) == 0 && res) {
                    sockaddr_in a{}; memcpy(&a, res->ai_addr, sizeof(a));
                    char ip[32]; inet_ntop(AF_INET, &a.sin_addr, ip, sizeof(ip));
                    uint16_t p = ntohs(a.sin_port);
                    freeaddrinfo(res);
                    std::string tx = random_bytes(2);
                    std::string args = dht_args_id(node_id) + "6:target20:" + node_id;
                    send_to(ip, p, dht_query("find_node", args, tx));
                }
            }
        }
        fd_set rfds; FD_ZERO(&rfds); FD_SET(s, &rfds);
        timeval tv{0, 100000};
        int r = select(0, &rfds, nullptr, nullptr, &tv);
        if (r > 0) {
            sockaddr_in from{};
            int flen = sizeof(from);
            int n = recvfrom(s, buf, sizeof(buf), 0, (sockaddr*)&from, &flen);
            if (n > 0) {
                std::string data(buf, n);
                size_t pos = 0;
                BVal msg;
                if (!bdecode(data, pos, msg) || msg.type != BVal::Dict) continue;
                const BVal* y = msg.get("y");
                const BVal* t = msg.get("t");
                if (!y || !t || t->type != BVal::Str) continue;
                char ip[32]; inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip));
                uint16_t fport = ntohs(from.sin_port);
                if (y->type == BVal::Str && y->s == "r") {
                    const BVal* rv = msg.get("r");
                    if (!rv || rv->type != BVal::Dict) continue;
                    if (const BVal* id = rv->get("id")) { if (id->type == BVal::Str) add_node(id->s, ip, fport); }
                    if (const BVal* nodesv = rv->get("nodes")) { if (nodesv->type == BVal::Str) parse_nodes(nodesv->s); }
                    if (const BVal* tok = rv->get("token")) {
                        if (tok->type == BVal::Str) {
                            for (auto& nd : nodes) if (nd.ip == ip && nd.port == fport) nd.token = tok->s;
                            if (now - last_announce > 30.0) {
                                last_announce = now;
                                std::string tx = random_bytes(2);
                                std::string args = dht_args_id(node_id) + dht_target(info_hash) + "4:porti" + std::to_string(port) + "e5:token" + std::to_string(tok->s.size()) + ":" + tok->s;
                                send_to(ip, fport, dht_query("announce_peer", args, tx));
                            }
                        }
                    }
                    if (const BVal* vals = rv->get("values")) {
                        if (vals->type == BVal::List) {
                            for (auto& v : vals->list) {
                                if (v.type != BVal::Str || v.s.size() < 6) continue;
                                char pip[32];
                                snprintf(pip, sizeof(pip), "%u.%u.%u.%u", (unsigned char)v.s[0], (unsigned char)v.s[1], (unsigned char)v.s[2], (unsigned char)v.s[3]);
                                uint16_t pp = (uint16_t)(((unsigned char)v.s[4] << 8) | (unsigned char)v.s[5]);
                                if (pp == 0) continue;
                                std::string addr = std::string(pip) + ":" + std::to_string(pp);
                                if (seen_peers.insert(addr).second) add_peer(addr);
                            }
                        }
                    }
                } else if (y->type == BVal::Str && y->s == "q") {
                    const BVal* q = msg.get("q");
                    const BVal* a = msg.get("a");
                    if (!q || q->type != BVal::Str || !a || a->type != BVal::Dict) continue;
                    std::string resp;
                    if (q->s == "ping") {
                        resp = dht_response(t->s, dht_args_id(node_id));
                    } else if (q->s == "find_node") {
                        std::string compact;
                        for (size_t i = 0; i < nodes.size() && i < 8; i++) {
                            compact += nodes[i].id;
                            unsigned long addr = inet_addr(nodes[i].ip.c_str());
                            compact.append((const char*)&addr, 4);
                            compact.push_back((char)(nodes[i].port >> 8));
                            compact.push_back((char)(nodes[i].port & 0xFF));
                        }
                        resp = dht_response(t->s, dht_args_id(node_id) + "5:nodes" + std::to_string(compact.size()) + ":" + compact);
                    } else if (q->s == "get_peers") {
                        std::string token = random_bytes(4);
                        resp = dht_response(t->s, dht_args_id(node_id) + "5:token" + std::to_string(token.size()) + ":" + token);
                    } else if (q->s == "announce_peer") {
                        resp = dht_response(t->s, dht_args_id(node_id));
                    }
                    if (!resp.empty()) sendto(s, resp.data(), (int)resp.size(), 0, (sockaddr*)&from, flen);
                }
            }
        }
    }
    closesocket(s);
}

// ---------------- LSD ----------------

void lsd_thread(const std::string& info_hash_hex, int port, std::function<void(const std::string&)> add_peer, std::atomic<bool>* stop) {
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return;
    BOOL yes = TRUE;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = INADDR_ANY;
    local.sin_port = htons(6771);
    if (bind(s, (sockaddr*)&local, sizeof(local)) != 0) { closesocket(s); return; }
    ip_mreq mreq{};
    mreq.imr_multiaddr.s_addr = inet_addr("239.192.152.143");
    mreq.imr_interface.s_addr = INADDR_ANY;
    setsockopt(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, (const char*)&mreq, sizeof(mreq));
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_port = htons(6771);
    dest.sin_addr.s_addr = inet_addr("239.192.152.143");
    std::string cookie = hex_encode(random_bytes(4));
    auto announce = [&]() {
        std::string msg = "BT-SEARCH * HTTP/1.1\r\nHost: 239.192.152.143:6771\r\nPort: " + std::to_string(port) + "\r\nInfohash: " + info_hash_hex + "\r\ncookie: " + cookie + "\r\n\r\n";
        sendto(s, msg.data(), (int)msg.size(), 0, (sockaddr*)&dest, sizeof(dest));
    };
    announce();
    double last = now_sec();
    char buf[2048];
    while (!stop->load()) {
        double now = now_sec();
        if (now - last > 60.0) { last = now; announce(); }
        fd_set rfds; FD_ZERO(&rfds); FD_SET(s, &rfds);
        timeval tv{0, 100000};
        if (select(0, &rfds, nullptr, nullptr, &tv) > 0) {
            sockaddr_in from{};
            int flen = sizeof(from);
            int n = recvfrom(s, buf, sizeof(buf), 0, (sockaddr*)&from, &flen);
            if (n > 0) {
                std::string msg(buf, n);
                if (msg.find("BT-SEARCH") == std::string::npos) continue;
                std::string l = util::lower(msg);
                auto hp = l.find("infohash:");
                auto pp = l.find("port:");
                if (hp == std::string::npos || pp == std::string::npos) continue;
                std::string ih = util::trim(msg.substr(hp + 9, msg.find('\r', hp) - hp - 9));
                std::string ps = util::trim(msg.substr(pp + 5, msg.find('\r', pp) - pp - 5));
                if (util::lower(ih) != util::lower(info_hash_hex)) continue;
                int p = atoi(ps.c_str());
                if (p <= 0) continue;
                char ip[32]; inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip));
                add_peer(std::string(ip) + ":" + std::to_string(p));
            }
        }
    }
    closesocket(s);
}

// ---------------- metadata fetch ----------------

bool MetadataFetcher::init(int total_size) {
    std::lock_guard<std::mutex> lk(mu);
    if (total_size <= 0 || total_size > 16 * 1024 * 1024) return false;
    if (metadata_size == total_size) return true;
    metadata_size = total_size;
    int pieces = (total_size + 16383) / 16384;
    have.assign(pieces, 0);
    metadata.assign(total_size, '\0');
    return true;
}

bool MetadataFetcher::add_piece(int piece, const std::string& data, int total_size) {
    std::lock_guard<std::mutex> lk(mu);
    if (done) return true;
    if (metadata_size == 0) {
        if (total_size <= 0 || total_size > 16 * 1024 * 1024) return false;
        metadata_size = total_size;
        int pieces = (total_size + 16383) / 16384;
        have.assign(pieces, 0);
        metadata.assign(total_size, '\0');
    }
    if (piece < 0 || piece >= (int)have.size()) return false;
    size_t off = (size_t)piece * 16384;
    size_t len = std::min((size_t)16384, (size_t)metadata_size - off);
    if (data.size() < len) return false;
    memcpy(&metadata[off], data.data(), len);
    have[piece] = 1;
    for (auto h : have) if (!h) return true;
    unsigned char h[20];
    sha1(metadata.data(), metadata.size(), h);
    if (std::string((const char*)h, 20) != info_hash) {
        failed = true;
        error = "Metadata hash mismatch";
        return false;
    }
    done = true;
    return true;
}

static bool recv_exact(SOCKET s, std::string& buf, size_t need, int timeout_ms, std::atomic<bool>* stop) {
    double until = now_sec() + timeout_ms / 1000.0;
    while (buf.size() < need) {
        if (stop && stop->load()) return false;
        double left = until - now_sec();
        if (left <= 0) return false;
        fd_set rfds; FD_ZERO(&rfds); FD_SET(s, &rfds);
        timeval tv{(long)left, (long)((left - (long)left) * 1000000)};
        int r = select(0, &rfds, nullptr, nullptr, &tv);
        if (r <= 0) continue;
        char tmp[16384];
        int n = recv(s, tmp, sizeof(tmp), 0);
        if (n <= 0) return false;
        buf.append(tmp, n);
    }
    return true;
}

static bool send_all(SOCKET s, const std::string& data) {
    size_t off = 0;
    while (off < data.size()) {
        int n = send(s, data.data() + off, (int)(data.size() - off), 0);
        if (n <= 0) return false;
        off += n;
    }
    return true;
}

static SOCKET connect_timeout(const std::string& ip, uint16_t port, int timeout_ms) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = inet_addr(ip.c_str());
    if (a.sin_addr.s_addr == INADDR_NONE) return INVALID_SOCKET;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return INVALID_SOCKET;
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
    int r = connect(s, (sockaddr*)&a, sizeof(a));
    if (r != 0 && WSAGetLastError() != WSAEWOULDBLOCK) { closesocket(s); return INVALID_SOCKET; }
    fd_set wfds; FD_ZERO(&wfds); FD_SET(s, &wfds);
    timeval tv{timeout_ms / 1000, (timeout_ms % 1000) * 1000};
    if (select(0, nullptr, &wfds, nullptr, &tv) <= 0) { closesocket(s); return INVALID_SOCKET; }
    int err = 0; int elen = sizeof(err);
    getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&err, &elen);
    if (err != 0) { closesocket(s); return INVALID_SOCKET; }
    nb = 0;
    ioctlsocket(s, FIONBIO, &nb);
    DWORD tmo = 8000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&tmo, sizeof(tmo));
    return s;
}

static std::string bt_handshake(const std::string& info_hash, const std::string& peer_id) {
    std::string h;
    h.push_back(19);
    h += "BitTorrent protocol";
    h.append(8, '\0');
    h[25] = 0x10; // extension protocol
    h += info_hash;
    h += peer_id;
    return h;
}

static std::string ext_handshake(const std::string& info_bytes, int listen_port) {
    const char* ver = "InstantDownloadManager 1.0";
    std::string out = "d1:md11:ut_metadatai1ee1:pi" + std::to_string(listen_port) + "e1:v" + std::to_string(strlen(ver)) + ":" + ver;
    if (!info_bytes.empty()) out += "13:metadata_sizei" + std::to_string(info_bytes.size()) + "e";
    out += "e";
    return out;
}

static std::string ext_msg(int ext_id, const std::string& payload) {
    std::string out;
    write_u32(out, (uint32_t)(2 + payload.size()));
    out.push_back(20);
    out.push_back((char)ext_id);
    out += payload;
    return out;
}

static std::string bt_msg(int id, const std::string& payload) {
    std::string out;
    write_u32(out, (uint32_t)(1 + payload.size()));
    out.push_back((char)id);
    out += payload;
    return out;
}

void fetch_metadata_from_peer(const std::string& addr, MetadataFetcher& f, std::atomic<bool>* stop) {
    std::string ip; uint16_t port = 0;
    if (!parse_peer_addr(addr, ip, port)) return;
    SOCKET s = connect_timeout(ip, port, 5000);
    if (s == INVALID_SOCKET) return;
    if (!send_all(s, bt_handshake(f.info_hash, f.peer_id))) { closesocket(s); return; }
    std::string buf;
    if (!recv_exact(s, buf, 68, 6000, stop)) { closesocket(s); return; }
    if (buf[0] != 19 || buf.substr(1, 19) != "BitTorrent protocol" || buf.substr(28, 20) != f.info_hash) { closesocket(s); return; }
    buf.erase(0, 68);
    // send extended handshake
    if (!send_all(s, ext_msg(0, ext_handshake("", 0)))) { closesocket(s); return; }
    int peer_ut_metadata = 0;
    int metadata_size = 0;
    std::vector<uint8_t> requested;
    double last_req = 0;
    double start = now_sec();
    while (!f.done && !f.failed && !(stop && stop->load()) && now_sec() - start < 60.0) {
        // read 4-byte length
        if (!recv_exact(s, buf, 4, 1000, stop)) {
            if (now_sec() - start > 60.0) break;
            continue;
        }
        uint32_t len = read_u32((const unsigned char*)buf.data());
        buf.erase(0, 4);
        if (len == 0) continue;
        if (len > 2 * 1024 * 1024) break;
        if (!recv_exact(s, buf, len, 5000, stop)) break;
        std::string msg = buf.substr(0, len);
        buf.erase(0, len);
        int id = (unsigned char)msg[0];
        if (id == 20 && msg.size() >= 2) {
            int ext = (unsigned char)msg[1];
            std::string payload = msg.substr(2);
            if (ext == 0) {
                size_t pos = 0;
                BVal d;
                if (bdecode(payload, pos, d) && d.type == BVal::Dict) {
                    if (const BVal* m = d.get("m")) {
                        if (const BVal* um = m->get("ut_metadata")) { if (um->type == BVal::Int) peer_ut_metadata = (int)um->i; }
                    }
                    if (const BVal* ms = d.get("metadata_size")) {
                        if (ms->type == BVal::Int) {
                            metadata_size = (int)ms->i;
                            if (peer_ut_metadata > 0 && metadata_size > 0) {
                                f.init(metadata_size);
                                requested.assign((metadata_size + 16383) / 16384, 0);
                            }
                        }
                    }
                }
            } else if (ext == 1) {
                // ut_metadata message from peer (our advertised id is 1)
                size_t pos = 0;
                BVal h;
                if (bdecode(payload, pos, h) && h.type == BVal::Dict) {
                    const BVal* mt = h.get("msg_type");
                    const BVal* pc = h.get("piece");
                    if (mt && mt->type == BVal::Int && pc && pc->type == BVal::Int) {
                        if (mt->i == 1) {
                            std::string data = payload.substr(pos);
                            f.add_piece((int)pc->i, data, metadata_size);
                        } else if (mt->i == 2) {
                            // rejected; retry later
                        }
                    }
                }
            }
        }
        // request missing metadata pieces
        if (peer_ut_metadata > 0 && metadata_size > 0 && !f.done) {
            double now = now_sec();
            if (now - last_req > 1.0) {
                last_req = now;
                std::lock_guard<std::mutex> lk(f.mu);
                for (size_t i = 0; i < f.have.size(); i++) {
                    if (f.have[i]) continue;
                    std::string req = "d8:msg_typei0e5:piecei" + std::to_string(i) + "ee";
                    send_all(s, ext_msg(peer_ut_metadata, req));
                }
            }
        }
    }
    closesocket(s);
}

bool fetch_metadata_impl(const std::string& magnet, const TorrentOptions& opt, TorrentMeta& out, std::string& err, std::atomic<bool>* cancel, std::atomic<int>* progress) {
    TorrentMeta m;
    if (!parse_magnet(magnet, m, err)) return false;
    if (progress) progress->store(0);
    std::mutex pmu;
    std::vector<std::string> peers = m.peers;
    std::set<std::string> seen;
    for (auto& p : peers) seen.insert(p);
    auto add_peer = [&](const std::string& p) {
        std::lock_guard<std::mutex> lk(pmu);
        if (seen.insert(p).second) peers.push_back(p);
    };
    // trackers
    int interval = 1800;
    std::vector<std::string> got;
    tracker_announce_all(m.trackers, m.info_hash, peer_id_new(), 6881, 0, 0, 0, "started", got, interval);
    for (auto& p : got) add_peer(p);
    // DHT + LSD
    auto stop = std::make_shared<std::atomic<bool>>(false);
    std::thread dht_t, lsd_t;
    if (opt.dht) dht_t = std::thread([&, stop]() { dht_lookup_thread(m.info_hash, "", 6881, add_peer, stop.get()); });
    if (opt.lsd) lsd_t = std::thread([&, stop]() { lsd_thread(m.info_hash_hex, 6881, add_peer, stop.get()); });
    auto f = std::make_shared<MetadataFetcher>();
    f->info_hash = m.info_hash;
    f->peer_id = peer_id_new();
    f->cancel = cancel;
    f->progress = progress;
    double start = now_sec();
    std::vector<std::thread> workers;
    std::set<std::string> tried;
    while (!f->done && !f->failed && now_sec() - start < 90.0 && !(cancel && cancel->load())) {
        std::vector<std::string> snapshot;
        {
            std::lock_guard<std::mutex> lk(pmu);
            snapshot = peers;
        }
        for (auto& p : snapshot) {
            if (tried.count(p)) continue;
            if (tried.size() >= 24) break;
            tried.insert(p);
            workers.emplace_back([f, stop, p]() { fetch_metadata_from_peer(p, *f, stop.get()); });
        }
        if (f->done) break;
        if (progress && !tried.empty()) progress->store(1);
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    stop->store(true);
    if (dht_t.joinable()) dht_t.join();
    if (lsd_t.joinable()) lsd_t.join();
    for (auto& w : workers) if (w.joinable()) w.detach();
    if (!f->done) {
        if (err.empty()) err = "Could not get the file list from peers";
        return false;
    }
    if (progress) progress->store(2);
    if (!parse_info_dict(f->metadata, m.info_hash, out, err)) return false;
    out.trackers = m.trackers;
    out.web_seeds = m.web_seeds;
    out.peers = m.peers;
    out.torrent_bytes = build_torrent_bytes(f->metadata, m.trackers, m.web_seeds);
    return true;
}

bool fetch_metadata(const std::string& magnet, const TorrentOptions& opt, TorrentMeta& out, std::string& err, std::atomic<bool>* cancel, std::atomic<int>* progress) {
    torrent::net_init();
    return fetch_metadata_impl(magnet, opt, out, err, cancel, progress);
}

} // namespace torrent
