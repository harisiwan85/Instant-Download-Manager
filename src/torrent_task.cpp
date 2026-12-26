#include "torrent_internal.h"
#include "store.h"
#include "util.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <thread>
#include <mutex>

using namespace torrent;

void torrent::net_init() {
    static std::once_flag once;
    std::call_once(once, []() {
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
    });
}

static std::string sanitize_rel_path(const std::string& p) {
    std::string out;
    for (auto& part : util::split(p, '/')) {
        std::string c = part;
        if (c.empty() || c == "." || c == "..") continue;
        for (auto& ch : c) if (ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|' || (unsigned char)ch < 32) ch = '_';
        if (!out.empty()) out += "/";
        out += c;
    }
    return out;
}

static std::string sanitize_name(const std::string& n) {
    std::string out;
    for (char ch : n) {
        if (ch == '<' || ch == '>' || ch == ':' || ch == '"' || ch == '/' || ch == '\\' || ch == '|' || ch == '?' || ch == '*' || (unsigned char)ch < 32) out.push_back('_');
        else out.push_back(ch);
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    if (out.empty()) out = "torrent";
    return out;
}

struct Peer {
    SOCKET sock = INVALID_SOCKET;
    std::string addr;
    int state = 0; // 0 connecting, 1 handshake, 2 connected
    std::string inbuf, outbuf;
    bool am_choking = true, am_interested = false;
    bool peer_choking = true, peer_interested = false;
    std::vector<uint8_t> bitfield;
    bool has_bitfield = false;
    bool supports_ext = false;
    int ut_metadata_id = 0;
    int metadata_size = 0;
    std::string client;
    uint64_t down = 0, up = 0;
    double last_recv = 0;
    double last_request = 0;
    double last_meta_req = 0;
    double connected_at = 0;
    int strikes = 0;
    bool incoming = false;
    bool sent_bitfield = false;
    double last_send = 0;
    std::string dead_reason;
    struct Req { int piece; int begin; int len; };
    std::vector<Req> outstanding;
};

struct PieceState {
    bool have = false;
    bool needed = false;
    bool in_progress = false;
    int blocks_total = 0;
    int blocks_have = 0;
    int blocks_requested = 0;
    int priority = 0;
};

class TorrentTask {
public:
    uint64_t id = 0;
    TorrentMeta meta;
    std::string save_dir;
    std::string base_dir;
    std::string state_dir;
    TorrentOptions opt;
    std::string peer_id;
    bool subfolder = true;
    std::atomic<bool> stop_flag{false};
    std::atomic<bool> finished{false};
    std::atomic<bool> removed{false};
    std::atomic<bool> delete_files{false};
    std::atomic<int> global_down_kbps{0};
    std::atomic<int> global_up_kbps{0};
    std::atomic<uint64_t> uploaded{0};
    std::atomic<uint64_t> fetched{0};
    std::atomic<uint64_t> done_bytes{0};
    std::atomic<uint64_t> total_bytes{0};
    std::atomic<int> phase{0};
    std::atomic<int> listen_port{0};
    std::atomic<bool> selection_dirty{false};
    std::mutex stat_mu;
    TorrentStats stats;
    std::mutex peers_mu;
    std::vector<std::string> known_peers;
    std::set<std::string> seen_peers;
    struct IncomingConn { SOCKET sock; std::string addr; std::string handshake; };
    std::deque<IncomingConn> incoming;
    std::mutex sel_mu;
    std::vector<TorrentFileInfo> sel_files;
    std::thread thread;

    // task-thread state
    std::vector<PieceState> pieces;
    std::map<int, std::string> piece_buf;
    std::map<int, std::vector<uint8_t>> piece_have_blocks;
    std::map<int, std::vector<double>> block_req;
    std::vector<uint64_t> file_done;
    std::vector<uint8_t> have_bits;
    std::string error_msg;
    int meta_size = 0;
    std::vector<uint8_t> meta_have;
    std::string meta_buf;
    double seeding_start = 0;
    bool completed_sent = false;
    double last_save = 0;
    double last_stats = 0;
    uint64_t last_fetched = 0, last_uploaded = 0;
    double down_speed = 0, up_speed = 0;
    double started_at = 0;
    int tracker_interval = 1800;
    std::mutex tracker_mu;
    std::vector<std::string> tracker_peers;

    ~TorrentTask() {
        if (thread.joinable()) thread.join();
    }

    bool have_metadata() const { return !meta.info_bytes.empty() && !meta.piece_hashes.empty(); }
    int piece_len(int idx) const {
        uint64_t start = (uint64_t)idx * meta.piece_length;
        if (start >= meta.total_size) return 0;
        uint64_t rem = meta.total_size - start;
        return (int)std::min<uint64_t>(meta.piece_length, rem);
    }
    int blocks_for(int idx) const { int l = piece_len(idx); return (l + 16383) / 16384; }
    std::string file_path(int i) const {
        const auto& f = meta.files[i];
        std::string rel = sanitize_rel_path(f.path);
        if (meta.single_file) return util::path_join(base_dir, rel);
        return util::path_join(base_dir, rel);
    }
    std::string torrent_file_path() const { return util::path_join(state_dir, std::to_string(id) + ".torrent"); }
    std::string tmap_path() const { return util::path_join(state_dir, std::to_string(id) + ".tmap"); }
    std::string tsel_path() const { return util::path_join(state_dir, std::to_string(id) + ".tsel"); }

    void add_peer(const std::string& addr) {
        std::lock_guard<std::mutex> lk(peers_mu);
        if (seen_peers.insert(addr).second) known_peers.push_back(addr);
    }
    void add_incoming(SOCKET s, const std::string& addr, const std::string& hs) {
        std::lock_guard<std::mutex> lk(peers_mu);
        incoming.push_back({s, addr, hs});
    }
    void request_stop() { stop_flag = true; }

    void set_selection(const std::vector<TorrentFileInfo>& files) {
        std::lock_guard<std::mutex> lk(sel_mu);
        sel_files = files;
        selection_dirty = true;
    }

    void load_selection() {
        std::lock_guard<std::mutex> lk(sel_mu);
        if (!sel_files.empty()) {
            for (size_t i = 0; i < meta.files.size() && i < sel_files.size(); i++) {
                meta.files[i].selected = sel_files[i].selected;
                meta.files[i].priority = sel_files[i].priority;
            }
            return;
        }
        std::string data = util::read_text_file(tsel_path());
        if (!data.empty()) {
            for (auto& line : util::split(data, '\n')) {
                auto p = util::split(util::trim(line), '\t');
                if (p.size() < 3) continue;
                int idx = atoi(p[0].c_str());
                if (idx >= 0 && idx < (int)meta.files.size()) {
                    meta.files[idx].selected = p[1] == "1";
                    meta.files[idx].priority = atoi(p[2].c_str());
                }
            }
        }
    }

    void save_selection() {
        std::string out;
        for (size_t i = 0; i < meta.files.size(); i++) {
            out += std::to_string(i) + "\t" + (meta.files[i].selected ? "1" : "0") + "\t" + std::to_string(meta.files[i].priority) + "\n";
        }
        util::write_text_file(tsel_path(), out);
    }

    void init_pieces() {
        size_t n = meta.piece_hashes.size();
        pieces.assign(n, PieceState());
        file_done.assign(meta.files.size(), 0);
        have_bits.assign((n + 7) / 8, 0);
        total_bytes = 0;
        for (auto& f : meta.files) {
            if (f.padding) f.selected = false;
            if (f.selected) total_bytes += f.size;
        }
        for (size_t i = 0; i < meta.files.size(); i++) {
            auto& f = meta.files[i];
            if (!f.selected || f.size == 0) continue;
            uint64_t first = f.offset / meta.piece_length;
            uint64_t last = (f.offset + f.size - 1) / meta.piece_length;
            for (uint64_t p = first; p <= last && p < n; p++) {
                pieces[p].needed = true;
                pieces[p].priority = std::max(pieces[p].priority, f.priority);
            }
        }
    }

    void recompute_needed() {
        for (auto& p : pieces) { p.needed = false; p.priority = 0; }
        total_bytes = 0;
        for (auto& f : meta.files) {
            if (f.padding) f.selected = false;
            if (f.selected) total_bytes += f.size;
        }
        for (size_t i = 0; i < meta.files.size(); i++) {
            auto& f = meta.files[i];
            if (!f.selected || f.size == 0) continue;
            uint64_t first = f.offset / meta.piece_length;
            uint64_t last = (f.offset + f.size - 1) / meta.piece_length;
            for (uint64_t p = first; p <= last && p < pieces.size(); p++) {
                pieces[p].needed = true;
                pieces[p].priority = std::max(pieces[p].priority, f.priority);
            }
        }
        recompute_done();
    }

    void recompute_done() {
        uint64_t total_done = 0;
        for (size_t i = 0; i < meta.files.size(); i++) {
            auto& f = meta.files[i];
            uint64_t d = 0;
            if (f.selected && f.size > 0) {
                uint64_t first = f.offset / meta.piece_length;
                uint64_t last = (f.offset + f.size - 1) / meta.piece_length;
                for (uint64_t p = first; p <= last && p < pieces.size(); p++) {
                    if (!pieces[p].have) continue;
                    uint64_t ps = p * meta.piece_length;
                    uint64_t pe = ps + piece_len((int)p);
                    uint64_t a = std::max(ps, f.offset);
                    uint64_t b = std::min(pe, f.offset + f.size);
                    if (b > a) d += b - a;
                }
            }
            file_done[i] = d;
            total_done += d;
        }
        done_bytes = total_done;
    }

    bool read_range(uint64_t offset, uint32_t len, std::string& out) {
        out.assign(len, '\0');
        uint32_t done = 0;
        for (size_t i = 0; i < meta.files.size() && done < len; i++) {
            auto& f = meta.files[i];
            uint64_t fstart = f.offset, fend = f.offset + f.size;
            uint64_t gstart = offset + done, gend = offset + len;
            if (fend <= gstart || fstart >= gend) continue;
            uint64_t a = std::max(fstart, gstart), b = std::min(fend, gend);
            uint32_t n = (uint32_t)(b - a);
            std::string path = file_path((int)i);
            HANDLE h = CreateFileW(util::wide(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h == INVALID_HANDLE_VALUE) return false;
            LARGE_INTEGER pos; pos.QuadPart = (LONGLONG)(a - fstart);
            SetFilePointerEx(h, pos, nullptr, FILE_BEGIN);
            DWORD rd = 0;
            BOOL ok = ReadFile(h, &out[a - offset], n, &rd, nullptr);
            CloseHandle(h);
            if (!ok || rd != n) return false;
            done += n;
        }
        return done == len;
    }

    bool write_range(uint64_t offset, const std::string& data) {
        uint32_t len = (uint32_t)data.size();
        uint32_t done = 0;
        for (size_t i = 0; i < meta.files.size() && done < len; i++) {
            auto& f = meta.files[i];
            uint64_t fstart = f.offset, fend = f.offset + f.size;
            uint64_t gstart = offset + done, gend = offset + len;
            if (fend <= gstart || fstart >= gend) continue;
            uint64_t a = std::max(fstart, gstart), b = std::min(fend, gend);
            uint32_t n = (uint32_t)(b - a);
            std::string path = file_path((int)i);
            util::ensure_dir(util::path_dirname(path));
            HANDLE h = CreateFileW(util::wide(path).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h == INVALID_HANDLE_VALUE) return false;
            LARGE_INTEGER pos; pos.QuadPart = (LONGLONG)(a - fstart);
            SetFilePointerEx(h, pos, nullptr, FILE_BEGIN);
            DWORD wr = 0;
            BOOL ok = WriteFile(h, data.data() + (a - offset), n, &wr, nullptr);
            CloseHandle(h);
            if (!ok || wr != n) return false;
            done += n;
        }
        return done == len;
    }

    void save_tmap() {
        if (pieces.empty()) return;
        std::string out;
        out.reserve(pieces.size());
        for (auto& p : pieces) out.push_back(p.have ? '1' : '0');
        util::write_text_file(tmap_path(), out);
    }

    void load_tmap(std::vector<uint8_t>& map) {
        map.clear();
        std::string data = util::read_text_file(tmap_path());
        if (data.size() != pieces.size()) return;
        map.assign(pieces.size(), 0);
        for (size_t i = 0; i < pieces.size(); i++) map[i] = data[i] == '1' ? 1 : 0;
    }

    void verify_existing() {
        phase = 0;
        std::vector<uint8_t> map;
        load_tmap(map);
        bool any_file = false;
        for (auto& f : meta.files) if (util::file_exists(file_path((int)(&f - meta.files.data())))) { any_file = true; break; }
        if (map.empty() && !any_file) { recompute_done(); return; }
        for (size_t i = 0; i < pieces.size(); i++) {
            if (stop_flag.load()) break;
            if (!pieces[i].needed) continue;
            if (!map.empty() && !map[i]) continue;
            int len = piece_len((int)i);
            std::string data;
            if (!read_range((uint64_t)i * meta.piece_length, len, data)) continue;
            unsigned char h[20];
            sha1(data.data(), data.size(), h);
            if (std::string((const char*)h, 20) == meta.piece_hashes[i]) {
                pieces[i].have = true;
                have_bits[i / 8] |= (uint8_t)(0x80 >> (i % 8));
            }
        }
        recompute_done();
    }

    void queue_send(Peer& p, const std::string& data) {
        if (p.sock == INVALID_SOCKET) return;
        p.outbuf += data;
        flush_send(p);
    }

    void flush_send(Peer& p) {
        while (!p.outbuf.empty() && p.sock != INVALID_SOCKET) {
            int n = send(p.sock, p.outbuf.data(), (int)p.outbuf.size(), 0);
            if (n > 0) {
                p.outbuf.erase(0, n);
            } else {
                int e = WSAGetLastError();
                if (e == WSAEWOULDBLOCK) break;
                p.sock = INVALID_SOCKET;
                break;
            }
        }
    }

    void send_handshake(Peer& p) {
        std::string h;
        h.push_back(19);
        h += "BitTorrent protocol";
        h.append(8, '\0');
        h[25] = 0x10;
        h += meta.info_hash;
        h += peer_id;
        queue_send(p, h);
    }

    void send_ext_handshake(Peer& p) {
        const char* ver = "InstantDownloadManager 1.0";
        std::string out = "d1:md11:ut_metadatai1ee1:pi" + std::to_string(listen_port.load()) + "e1:v" + std::to_string(strlen(ver)) + ":" + ver;
        if (have_metadata()) out += "13:metadata_sizei" + std::to_string(meta.info_bytes.size()) + "e";
        out += "e";
        std::string msg;
        write_u32(msg, (uint32_t)(2 + out.size()));
        msg.push_back(20);
        msg.push_back(0);
        msg += out;
        queue_send(p, msg);
    }

    void send_bitfield(Peer& p) {
        if (!have_metadata()) return;
        std::string msg;
        write_u32(msg, (uint32_t)(1 + have_bits.size()));
        msg.push_back(5);
        msg.append((const char*)have_bits.data(), have_bits.size());
        queue_send(p, msg);
    }

    void send_simple(Peer& p, int id) {
        std::string msg;
        write_u32(msg, 1);
        msg.push_back((char)id);
        queue_send(p, msg);
    }

    void send_have(Peer& p, int idx) {
        std::string msg;
        write_u32(msg, 5);
        msg.push_back(4);
        write_u32(msg, (uint32_t)idx);
        queue_send(p, msg);
    }

    void send_interested(Peer& p) {
        if (!p.am_interested) { p.am_interested = true; send_simple(p, 2); }
    }

    bool peer_has(Peer& p, int idx) {
        return idx / 8 < (int)p.bitfield.size() && (p.bitfield[idx / 8] & (0x80 >> (idx % 8)));
    }
    void set_peer_has(Peer& p, int idx) {
        if (idx / 8 >= (int)p.bitfield.size()) p.bitfield.resize(idx / 8 + 1, 0);
        p.bitfield[idx / 8] |= (uint8_t)(0x80 >> (idx % 8));
    }

    void start_piece(int idx) {
        if (pieces[idx].in_progress) return;
        pieces[idx].in_progress = true;
        pieces[idx].blocks_total = blocks_for(idx);
        pieces[idx].blocks_have = 0;
        pieces[idx].blocks_requested = 0;
        piece_buf[idx].assign(piece_len(idx), '\0');
        piece_have_blocks[idx].assign(pieces[idx].blocks_total, 0);
        block_req[idx].assign(pieces[idx].blocks_total, 0.0);
    }

    void reset_piece(int idx) {
        pieces[idx].in_progress = false;
        pieces[idx].blocks_total = 0;
        pieces[idx].blocks_have = 0;
        pieces[idx].blocks_requested = 0;
        piece_buf.erase(idx);
        piece_have_blocks.erase(idx);
        block_req.erase(idx);
    }

    void release_outstanding(Peer& p) {
        for (auto& r : p.outstanding) {
            auto it = block_req.find(r.piece);
            if (it != block_req.end()) {
                int b = r.begin / 16384;
                if (b >= 0 && b < (int)it->second.size()) it->second[b] = 0;
            }
            if (r.piece >= 0 && r.piece < (int)pieces.size() && pieces[r.piece].blocks_requested > 0) pieces[r.piece].blocks_requested--;
        }
        p.outstanding.clear();
    }

    void finish_piece(int idx, Peer* from) {
        int len = piece_len(idx);
        std::string data = piece_buf[idx];
        data.resize(len);
        unsigned char h[20];
        sha1(data.data(), data.size(), h);
        if (std::string((const char*)h, 20) != meta.piece_hashes[idx]) {
            reset_piece(idx);
            if (from) { from->strikes++; }
            return;
        }
        if (!write_range((uint64_t)idx * meta.piece_length, data)) {
            reset_piece(idx);
            error_msg = "Disk write failed";
            return;
        }
        pieces[idx].have = true;
        pieces[idx].in_progress = false;
        piece_buf.erase(idx);
        piece_have_blocks.erase(idx);
        block_req.erase(idx);
        have_bits[idx / 8] |= (uint8_t)(0x80 >> (idx % 8));
        recompute_done();
        for (auto& kv : piece_buf) {}
        // send have to all peers
        // (peers list is passed via member? handled in caller loop by broadcasting)
        pending_haves.push_back(idx);
    }

    std::vector<int> pending_haves;

    void on_piece(Peer& p, int idx, int begin, const std::string& block) {
        bool matched = false;
        for (auto it = p.outstanding.begin(); it != p.outstanding.end(); ++it) {
            if (it->piece == idx && it->begin == begin) { p.outstanding.erase(it); matched = true; break; }
        }
        if (matched && idx >= 0 && idx < (int)pieces.size() && pieces[idx].blocks_requested > 0) pieces[idx].blocks_requested--;
        if (idx < 0 || idx >= (int)pieces.size()) return;
        if (pieces[idx].have) return;
        if (!pieces[idx].in_progress) start_piece(idx);
        int b = begin / 16384;
        auto& hb = piece_have_blocks[idx];
        if (b < 0 || b >= (int)hb.size()) return;
        if (hb[b]) return;
        int len = piece_len(idx);
        if (begin + (int)block.size() > len) return;
        if (begin + (int)block.size() > (int)piece_buf[idx].size()) return;
        memcpy(&piece_buf[idx][begin], block.data(), block.size());
        hb[b] = 1;
        pieces[idx].blocks_have++;
        if (b < (int)block_req[idx].size()) block_req[idx][b] = 0;
        if (pieces[idx].blocks_have >= pieces[idx].blocks_total) finish_piece(idx, &p);
    }

    void serve_request(Peer& p, int idx, int begin, int len) {
        if (!have_metadata() || idx < 0 || idx >= (int)pieces.size() || !pieces[idx].have) return;
        if (len <= 0 || len > 16384) return;
        int ulim = global_up_kbps.load();
        if (ulim > 0 && up_speed > (double)ulim * 1024.0) return;
        int plen = piece_len(idx);
        if (begin < 0 || begin + len > plen) return;
        std::string data;
        if (!read_range((uint64_t)idx * meta.piece_length + begin, len, data)) return;
        std::string msg;
        write_u32(msg, (uint32_t)(9 + len));
        msg.push_back(7);
        write_u32(msg, (uint32_t)idx);
        write_u32(msg, (uint32_t)begin);
        msg += data;
        queue_send(p, msg);
        p.up += len;
        uploaded += len;
    }

    void request_metadata(Peer& p, double now) {
        if (have_metadata() || p.ut_metadata_id <= 0 || p.metadata_size <= 0) return;
        if (meta_size != p.metadata_size) {
            meta_size = p.metadata_size;
            if (meta_size <= 0 || meta_size > 16 * 1024 * 1024) return;
            meta_have.assign((meta_size + 16383) / 16384, 0);
            meta_buf.assign(meta_size, '\0');
        }
        if (now - p.last_meta_req < 1.0) return;
        p.last_meta_req = now;
        for (int i = 0; i < (int)meta_have.size(); i++) {
            if (meta_have[i]) continue;
            std::string req = "d8:msg_typei0e5:piecei" + std::to_string(i) + "ee";
            std::string msg;
            write_u32(msg, (uint32_t)(2 + req.size()));
            msg.push_back(20);
            msg.push_back((char)p.ut_metadata_id);
            msg += req;
            queue_send(p, msg);
        }
    }

    void on_metadata_piece(int piece, const std::string& data, int total_size) {
        if (have_metadata()) return;
        if (meta_size == 0) {
            if (total_size <= 0 || total_size > 16 * 1024 * 1024) return;
            meta_size = total_size;
            meta_have.assign((meta_size + 16383) / 16384, 0);
            meta_buf.assign(meta_size, '\0');
        }
        if (piece < 0 || piece >= (int)meta_have.size()) return;
        size_t off = (size_t)piece * 16384;
        size_t len = std::min((size_t)16384, (size_t)meta_size - off);
        if (data.size() < len) return;
        memcpy(&meta_buf[off], data.data(), len);
        meta_have[piece] = 1;
        for (auto h : meta_have) if (!h) return;
        unsigned char h[20];
        sha1(meta_buf.data(), meta_buf.size(), h);
        if (std::string((const char*)h, 20) != meta.info_hash) {
            meta_size = 0;
            meta_have.clear();
            meta_buf.clear();
            return;
        }
        TorrentMeta nm;
        std::string err;
        if (!parse_info_dict(meta_buf, meta.info_hash, nm, err)) return;
        nm.trackers = meta.trackers;
        nm.web_seeds = meta.web_seeds;
        nm.peers = meta.peers;
        nm.torrent_bytes = build_torrent_bytes(meta_buf, meta.trackers, meta.web_seeds);
        meta = nm;
        if (meta.single_file || !subfolder) base_dir = save_dir;
        else base_dir = util::path_join(save_dir, sanitize_name(meta.name));
        util::write_text_file(torrent_file_path(), meta.torrent_bytes);
        init_pieces();
        load_selection();
        verify_existing();
        save_selection();
        // tell peers we have pieces (none yet) and become interested
        phase = 1;
    }

    void handle_ext(Peer& p, int ext, const std::string& payload, double now) {
        if (ext == 0) {
            size_t pos = 0;
            BVal d;
            if (!bdecode(payload, pos, d) || d.type != BVal::Dict) return;
            if (const BVal* m = d.get("m")) {
                if (const BVal* um = m->get("ut_metadata")) { if (um->type == BVal::Int) p.ut_metadata_id = (int)um->i; }
            }
            if (const BVal* ms = d.get("metadata_size")) { if (ms->type == BVal::Int) p.metadata_size = (int)ms->i; }
            if (const BVal* v = d.get("v")) { if (v->type == BVal::Str) p.client = v->s; }
            if (!have_metadata() && p.ut_metadata_id > 0 && p.metadata_size > 0) request_metadata(p, now);
        } else if (ext == 1) {
            size_t pos = 0;
            BVal h;
            if (!bdecode(payload, pos, h) || h.type != BVal::Dict) return;
            const BVal* mt = h.get("msg_type");
            const BVal* pc = h.get("piece");
            if (!mt || mt->type != BVal::Int || !pc || pc->type != BVal::Int) return;
            if (mt->i == 0) {
                // peer requests metadata from us
                if (!have_metadata()) return;
                int idx = (int)pc->i;
                size_t off = (size_t)idx * 16384;
                if (off >= meta.info_bytes.size()) return;
                size_t len = std::min((size_t)16384, meta.info_bytes.size() - off);
                std::string header = "d8:msg_typei1e5:piecei" + std::to_string(idx) + "e10:total_sizei" + std::to_string(meta.info_bytes.size()) + "ee";
                std::string body = header + meta.info_bytes.substr(off, len);
                std::string msg;
                write_u32(msg, (uint32_t)(2 + body.size()));
                msg.push_back(20);
                msg.push_back((char)(p.ut_metadata_id > 0 ? p.ut_metadata_id : 1));
                msg += body;
                queue_send(p, msg);
            } else if (mt->i == 1) {
                const BVal* ts = h.get("total_size");
                int total = ts && ts->type == BVal::Int ? (int)ts->i : meta_size;
                on_metadata_piece((int)pc->i, payload.substr(pos), total);
            }
        }
    }

    void handle_message(Peer& p, const std::string& msg, double now) {
        if (msg.empty()) return;
        int id = (unsigned char)msg[0];
        std::string payload = msg.substr(1);
        switch (id) {
            case 0:
                p.peer_choking = true;
                release_outstanding(p);
                break;
            case 1:
                p.peer_choking = false;
                p.last_request = 0;
                break;
            case 2:
                p.peer_interested = true;
                if (p.am_choking) { p.am_choking = false; send_simple(p, 1); }
                break;
            case 3:
                p.peer_interested = false;
                break;
            case 4:
                if (payload.size() >= 4) set_peer_has(p, (int)read_u32((const unsigned char*)payload.data()));
                break;
            case 5:
                p.bitfield.assign(payload.begin(), payload.end());
                p.has_bitfield = true;
                break;
            case 6:
                if (payload.size() >= 12) {
                    int idx = (int)read_u32((const unsigned char*)payload.data());
                    int begin = (int)read_u32((const unsigned char*)payload.data() + 4);
                    int len = (int)read_u32((const unsigned char*)payload.data() + 8);
                    serve_request(p, idx, begin, len);
                }
                break;
            case 7:
                if (payload.size() >= 8) {
                    int idx = (int)read_u32((const unsigned char*)payload.data());
                    int begin = (int)read_u32((const unsigned char*)payload.data() + 4);
                    on_piece(p, idx, begin, payload.substr(8));
                }
                break;
            case 8:
                break;
            case 20:
                if (payload.size() >= 1) handle_ext(p, (unsigned char)payload[0], payload.substr(1), now);
                break;
            default:
                break;
        }
    }

    void process_buffer(Peer& p, bool& dead, double now) {
        if (p.state == 1) {
            if (p.inbuf.size() < 68) return;
            std::string hs = p.inbuf.substr(0, 68);
            p.inbuf.erase(0, 68);
            if ((unsigned char)hs[0] != 19 || hs.substr(1, 19) != "BitTorrent protocol" || hs.substr(28, 20) != meta.info_hash) { dead = true; return; }
            p.supports_ext = ((unsigned char)hs[25] & 0x10) != 0;
            p.state = 2;
            p.connected_at = now;
            if (p.supports_ext) send_ext_handshake(p);
            if (have_metadata()) {
                send_bitfield(p);
                send_interested(p);
            }
        }
        while (p.state == 2 && p.inbuf.size() >= 4) {
            uint32_t len = read_u32((const unsigned char*)p.inbuf.data());
            if (len == 0) { p.inbuf.erase(0, 4); continue; }
            if (len > 2 * 1024 * 1024) { dead = true; return; }
            if (p.inbuf.size() < 4 + len) break;
            std::string msg = p.inbuf.substr(4, len);
            p.inbuf.erase(0, 4 + len);
            handle_message(p, msg, now);
            if (dead) return;
        }
    }

    void read_peer(Peer& p, bool& dead, double now) {
        char buf[65536];
        int n = recv(p.sock, buf, sizeof(buf), 0);
        if (n <= 0) {
            int e = WSAGetLastError();
            if (n == 0 || (e != WSAEWOULDBLOCK && e != WSAEINTR)) dead = true;
            return;
        }
        p.inbuf.append(buf, n);
        p.last_recv = now;
        p.down += n;
        fetched += n;
        process_buffer(p, dead, now);
    }

    void request_pieces(Peer& p, double now) {
        if (!have_metadata() || p.state != 2 || p.peer_choking || !p.am_interested) return;
        if (p.outstanding.size() >= 16) return;
        if (now - p.last_request < 0.01) return;
        int dlim = global_down_kbps.load();
        if (dlim > 0 && down_speed > (double)dlim * 1024.0) return;
        for (auto& kv : block_req) {
            int idx = kv.first;
            if (idx < 0 || idx >= (int)pieces.size() || pieces[idx].have) continue;
            for (size_t b = 0; b < kv.second.size(); b++) {
                if (kv.second[b] > 0 && now - kv.second[b] > 15.0) {
                    kv.second[b] = 0;
                    if (pieces[idx].blocks_requested > 0) pieces[idx].blocks_requested--;
                }
            }
        }
        bool any_needed = false;
        for (auto& pc : pieces) if (pc.needed && !pc.have) { any_needed = true; break; }
        if (!any_needed) return;
        int sent = 0;
        for (int prio = 2; prio >= 0 && p.outstanding.size() < 16 && sent < 8; prio--) {
            for (int i = 0; i < (int)pieces.size() && p.outstanding.size() < 16 && sent < 8; i++) {
                auto& pc = pieces[i];
                if (!pc.needed || pc.have || pc.priority != prio) continue;
                if (!peer_has(p, i)) continue;
                if (!pc.in_progress) start_piece(i);
                if (pc.blocks_requested >= pc.blocks_total) continue;
                auto& hb = piece_have_blocks[i];
                auto& br = block_req[i];
                int chosen = -1;
                for (int b = 0; b < (int)hb.size(); b++) {
                    if (hb[b]) continue;
                    if (br[b] == 0) { chosen = b; break; }
                }
                if (chosen < 0) continue;
                int plen = piece_len(i);
                int begin = chosen * 16384;
                int len = std::min(16384, plen - begin);
                std::string req;
                write_u32(req, 13);
                req.push_back(6);
                write_u32(req, (uint32_t)i);
                write_u32(req, (uint32_t)begin);
                write_u32(req, (uint32_t)len);
                queue_send(p, req);
                p.outstanding.push_back({i, begin, len});
                pc.blocks_requested++;
                br[chosen] = now;
                sent++;
            }
        }
        if (sent > 0) p.last_request = now;
    }

    void tracker_loop() {
        std::string event = "started";
        double last = 0;
        while (!stop_flag.load()) {
            double now = now_sec();
            if (last == 0 || now - last >= tracker_interval) {
                last = now;
                uint64_t up = uploaded.load();
                uint64_t down = fetched.load();
                uint64_t total = total_bytes.load();
                uint64_t done = done_bytes.load();
                uint64_t left = total > done ? total - done : 0;
                std::vector<std::string> peers;
                int iv = 1800;
                tracker_announce_all(meta.trackers, meta.info_hash, peer_id, listen_port.load(), up, down, left, event, peers, iv);
                event.clear();
                if (iv < 60) iv = 60;
                tracker_interval = iv;
                for (auto& p : peers) add_peer(p);
            }
            for (int i = 0; i < 20 && !stop_flag.load(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        uint64_t up = uploaded.load();
        uint64_t down = fetched.load();
        uint64_t total = total_bytes.load();
        uint64_t done = done_bytes.load();
        uint64_t left = total > done ? total - done : 0;
        std::vector<std::string> peers;
        int iv = 1800;
        tracker_announce_all(meta.trackers, meta.info_hash, peer_id, listen_port.load(), up, down, left, "stopped", peers, iv);
    }

    void update_stats() {
        std::lock_guard<std::mutex> lk(stat_mu);
        stats.phase = phase.load();
        stats.done = done_bytes.load();
        stats.total = total_bytes.load();
        stats.uploaded = uploaded.load();
        stats.fetched = fetched.load();
        stats.down_speed = down_speed;
        stats.up_speed = up_speed;
        stats.error = error_msg;
        stats.name = meta.name;
        stats.info_hash_hex = meta.info_hash_hex;
        stats.save_path = base_dir;
        stats.piece_length = meta.piece_length;
        stats.ratio = stats.done > 0 ? (double)stats.uploaded / (double)stats.done : 0;
        stats.seeding = phase.load() == 2;
        stats.listen_port = listen_port.load();
        stats.trackers = meta.trackers;
        stats.pieces.clear();
        for (auto& p : pieces) stats.pieces.push_back(p.have);
        stats.file_done = file_done;
        stats.files = meta.files;
        for (size_t i = 0; i < stats.files.size() && i < stats.file_done.size(); i++) stats.files[i].done = stats.file_done[i];
        stats.peers.clear();
    }

    void run() {
        started_at = now_sec();
        if (meta.info_bytes.empty()) {
            // magnet: metadata will be fetched from peers
            phase = 0;
        } else {
            load_selection();
            init_pieces();
            save_selection();
            verify_existing();
            phase = 1;
        }
        update_stats();
        if (stop_flag.load()) { finished = true; return; }
        std::thread tracker_t([this]() { tracker_loop(); });
        std::thread dht_t, lsd_t;
        if (opt.dht) dht_t = std::thread([this]() { dht_lookup_thread(meta.info_hash, peer_id, listen_port.load(), [this](const std::string& p) { add_peer(p); }, &stop_flag); });
        if (opt.lsd) lsd_t = std::thread([this]() { lsd_thread(meta.info_hash_hex, listen_port.load(), [this](const std::string& p) { add_peer(p); }, &stop_flag); });
        for (auto& p : meta.peers) add_peer(p);

        std::vector<std::unique_ptr<Peer>> peers;
        double last_connect = 0;
        double last_save_t = now_sec();
        double last_stats_t = 0;
        double last_sel_check = 0;
        bool seeding = false;
        bool finished_download = false;

        while (!stop_flag.load()) {
            double now = now_sec();
            // incoming
            {
                std::lock_guard<std::mutex> lk(peers_mu);
                while (!incoming.empty()) {
                    auto in = incoming.front(); incoming.pop_front();
                    auto p = std::make_unique<Peer>();
                    p->sock = in.sock;
                    p->addr = in.addr;
                    p->state = 1;
                    p->incoming = true;
                    p->last_recv = now;
                    p->inbuf = in.handshake;
                    send_handshake(*p);
                    bool dead = false;
                    process_buffer(*p, dead, now);
                    if (dead) { closesocket(p->sock); continue; }
                    peers.push_back(std::move(p));
                }
            }
            // selection changes
            if (selection_dirty.exchange(false) && have_metadata()) {
                std::lock_guard<std::mutex> lk(sel_mu);
                for (size_t i = 0; i < meta.files.size() && i < sel_files.size(); i++) {
                    meta.files[i].selected = sel_files[i].selected;
                    meta.files[i].priority = sel_files[i].priority;
                }
                recompute_needed();
                save_selection();
                finished_download = false;
                if (phase.load() == 2 || phase.load() == 3) phase = 1;
            }
            // connect to peers
            if (now - last_connect > 1.0 && (int)peers.size() < opt.max_peers) {
                last_connect = now;
                std::vector<std::string> cand;
                {
                    std::lock_guard<std::mutex> lk(peers_mu);
                    for (auto& a : known_peers) {
                        if ((int)(peers.size() + cand.size()) >= opt.max_peers) break;
                        bool exists = false;
                        for (auto& p : peers) if (p->addr == a) { exists = true; break; }
                        if (!exists) cand.push_back(a);
                    }
                }
                for (auto& a : cand) {
                    if ((int)peers.size() >= opt.max_peers) break;
                    std::string ip; uint16_t port = 0;
                    if (!parse_peer_addr(a, ip, port)) continue;
                    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
                    if (s == INVALID_SOCKET) continue;
                    u_long nb = 1;
                    ioctlsocket(s, FIONBIO, &nb);
                    sockaddr_in sa{};
                    sa.sin_family = AF_INET;
                    sa.sin_port = htons(port);
                    sa.sin_addr.s_addr = inet_addr(ip.c_str());
                    if (sa.sin_addr.s_addr == INADDR_NONE) { closesocket(s); continue; }
                    connect(s, (sockaddr*)&sa, sizeof(sa));
                    auto p = std::make_unique<Peer>();
                    p->sock = s;
                    p->addr = a;
                    p->state = 0;
                    p->last_recv = now;
                    peers.push_back(std::move(p));
                }
            }
            // select
            fd_set rfds, wfds;
            FD_ZERO(&rfds);
            FD_ZERO(&wfds);
            SOCKET maxfd = 0;
            for (auto& p : peers) {
                if (p->sock == INVALID_SOCKET) continue;
                FD_SET(p->sock, &rfds);
                if (p->state == 0 || !p->outbuf.empty()) FD_SET(p->sock, &wfds);
                if (p->sock > maxfd) maxfd = p->sock;
            }
            timeval tv{0, 50000};
            if (maxfd > 0) select(0, &rfds, &wfds, nullptr, &tv);
            else std::this_thread::sleep_for(std::chrono::milliseconds(50));
            now = now_sec();
            // process peers
            for (size_t i = 0; i < peers.size();) {
                Peer& p = *peers[i];
                bool dead = false;
                if (p.state == 0) {
                    if (p.sock != INVALID_SOCKET && FD_ISSET(p.sock, &wfds)) {
                        int err = 0, elen = sizeof(err);
                        getsockopt(p.sock, SOL_SOCKET, SO_ERROR, (char*)&err, &elen);
                        if (err != 0) { dead = true; p.dead_reason = "connect err " + std::to_string(err); }
                        else {
                            send_handshake(p);
                            p.state = 1;
                            p.last_recv = now;
                        }
                    } else if (now - p.last_recv > 10.0) { dead = true; p.dead_reason = "connect timeout"; }
                } else {
                    if (p.sock != INVALID_SOCKET && FD_ISSET(p.sock, &wfds) && !p.outbuf.empty()) flush_send(p);
                    if (p.sock != INVALID_SOCKET && FD_ISSET(p.sock, &rfds)) read_peer(p, dead, now);
                }
                if (p.sock == INVALID_SOCKET) { dead = true; if (p.dead_reason.empty()) p.dead_reason = "socket closed"; }
                if (!dead && p.state == 2) {
                    if (now - p.last_recv > 180.0) { dead = true; p.dead_reason = "recv timeout"; }
                    if (p.strikes >= 3) { dead = true; p.dead_reason = "strikes"; }
                    if (have_metadata() && !p.sent_bitfield) { send_bitfield(p); p.sent_bitfield = true; }
                    if (have_metadata() && !p.am_interested) send_interested(p);
                    if (!have_metadata()) request_metadata(p, now);
                    else request_pieces(p, now);
                    if (now - p.last_send > 60.0) {
                        std::string ka(4, '\0');
                        queue_send(p, ka);
                        p.last_send = now;
                    }
                }
                if (dead) {
                    if (p.sock != INVALID_SOCKET) closesocket(p.sock);
                    release_outstanding(p);
                    peers.erase(peers.begin() + i);
                } else i++;
            }
            // broadcast new haves
            if (!pending_haves.empty()) {
                for (int idx : pending_haves) {
                    for (auto& p : peers) if (p->state == 2) send_have(*p, idx);
                }
                pending_haves.clear();
            }
            // check completion
            if (have_metadata() && !finished_download) {
                bool all = true;
                for (auto& pc : pieces) if (pc.needed && !pc.have) { all = false; break; }
                if (all) {
                    finished_download = true;
                    recompute_done();
                    save_tmap();
                    if (!completed_sent) { completed_sent = true; }
                    if (opt.seed_after_complete) {
                        phase = 2;
                        seeding = true;
                        seeding_start = now;
                    } else {
                        phase = 3;
                        break;
                    }
                }
            }
            if (seeding) {
                double ratio = done_bytes.load() > 0 ? (double)uploaded.load() / (double)done_bytes.load() : 0;
                if (opt.ratio_limit > 0 && ratio >= opt.ratio_limit) { phase = 3; break; }
                if (opt.seed_minutes > 0 && now - seeding_start > opt.seed_minutes * 60.0) { phase = 3; break; }
            }
            // stats
            if (now - last_stats_t > 0.5) {
                double dt = now - last_stats_t;
                if (last_stats_t > 0 && dt > 0) {
                    uint64_t f = fetched.load(), u = uploaded.load();
                    double ds = (double)(f - last_fetched) / dt;
                    double us = (double)(u - last_uploaded) / dt;
                    down_speed = down_speed <= 0 ? ds : down_speed * 0.5 + ds * 0.5;
                    up_speed = up_speed <= 0 ? us : up_speed * 0.5 + us * 0.5;
                    last_fetched = f;
                    last_uploaded = u;
                }
                last_stats_t = now;
                {
                    std::lock_guard<std::mutex> lk(stat_mu);
                    stats.phase = phase.load();
                    stats.done = done_bytes.load();
                    stats.total = total_bytes.load();
                    stats.uploaded = uploaded.load();
                    stats.fetched = fetched.load();
                    stats.down_speed = down_speed;
                    stats.up_speed = up_speed;
                    stats.error = error_msg;
                    stats.name = meta.name;
                    stats.info_hash_hex = meta.info_hash_hex;
                    stats.save_path = base_dir;
                    stats.piece_length = meta.piece_length;
                    stats.ratio = stats.done > 0 ? (double)stats.uploaded / (double)stats.done : 0;
                    stats.seeding = phase.load() == 2;
                    stats.listen_port = listen_port.load();
                    stats.trackers = meta.trackers;
                    stats.pieces.clear();
                    for (auto& pc : pieces) stats.pieces.push_back(pc.have);
                    stats.file_done = file_done;
                    stats.files = meta.files;
                    for (size_t i = 0; i < stats.files.size() && i < stats.file_done.size(); i++) stats.files[i].done = stats.file_done[i];
                    stats.peers.clear();
                    int live = 0, seeds = 0;
                    for (auto& p : peers) {
                        if (p->state != 2) continue;
                        live++;
                        bool seed = p->has_bitfield;
                        if (seed) {
                            for (size_t k = 0; k < pieces.size(); k++) if (pieces[k].needed && !peer_has(*p, (int)k)) { seed = false; break; }
                        }
                        if (seed) seeds++;
                        TorrentPeerInfo pi;
                        pi.addr = p->addr;
                        pi.client = p->client;
                        pi.down = p->down;
                        pi.up = p->up;
                        stats.peers.push_back(pi);
                    }
                    stats.peers_live = live;
                    stats.peers_seen = (int)seen_peers.size();
                    stats.seeds = seeds;
                }
            }
            if (now - last_save_t > 5.0) {
                last_save_t = now;
                save_tmap();
            }
        }
        stop_flag = true;
        for (auto& p : peers) if (p->sock != INVALID_SOCKET) closesocket(p->sock);
        peers.clear();
        save_tmap();
        if (tracker_t.joinable()) tracker_t.join();
        if (dht_t.joinable()) dht_t.join();
        if (lsd_t.joinable()) lsd_t.join();
        if (delete_files.load()) {
            for (size_t i = 0; i < meta.files.size(); i++) util::delete_file(file_path((int)i));
            util::delete_file(tmap_path());
            util::delete_file(tsel_path());
            util::delete_file(torrent_file_path());
        }
        {
            std::lock_guard<std::mutex> lk(stat_mu);
            stats.phase = phase.load();
            stats.done = done_bytes.load();
            stats.total = total_bytes.load();
            stats.uploaded = uploaded.load();
            stats.fetched = fetched.load();
            stats.down_speed = 0;
            stats.up_speed = 0;
            stats.peers_live = 0;
            stats.ratio = stats.done > 0 ? (double)stats.uploaded / (double)stats.done : 0;
            stats.seeding = false;
            stats.error = error_msg;
        }
        finished = true;
    }
};

// ---------------- TorrentManager ----------------

static std::string g_session_peer_id;

TorrentManager& TorrentManager::instance() {
    static TorrentManager mgr;
    return mgr;
}

TorrentOptions TorrentManager::options_from_settings(const Settings& s) {
    TorrentOptions o;
    o.listen = s.torrent_listen;
    o.port = s.torrent_port;
    o.dht = s.torrent_dht;
    o.lsd = s.torrent_lsd;
    o.seed_after_complete = s.torrent_seed;
    o.ratio_limit = s.torrent_ratio;
    o.seed_minutes = s.torrent_seed_minutes;
    o.upload_limit_kbps = s.torrent_upload_kbps;
    o.max_peers = s.torrent_max_peers > 0 ? s.torrent_max_peers : 50;
    o.in_order = s.torrent_in_order;
    return o;
}

int TorrentManager::listen_port() { return listen_port_.load(); }

void TorrentManager::set_global_limits(int down_kbps, int up_kbps) {
    global_down_kbps_ = down_kbps;
    global_up_kbps_ = up_kbps;
}

static std::atomic<bool> g_listener_stop{false};
static SOCKET g_listen_sock = INVALID_SOCKET;

void TorrentManager::ensure_listener(int port) {
    torrent::net_init();
    if (listener_running_.load()) return;
    bool expected = false;
    if (!listener_running_.compare_exchange_strong(expected, true)) return;
    SOCKET s = INVALID_SOCKET;
    int chosen = 0;
    auto try_bind = [&](int p) -> SOCKET {
        SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (sock == INVALID_SOCKET) return INVALID_SOCKET;
        BOOL yes = TRUE;
        setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = INADDR_ANY;
        a.sin_port = htons((u_short)p);
        if (bind(sock, (sockaddr*)&a, sizeof(a)) != 0) { closesocket(sock); return INVALID_SOCKET; }
        if (listen(sock, 32) != 0) { closesocket(sock); return INVALID_SOCKET; }
        return sock;
    };
    if (port > 0) {
        s = try_bind(port);
        if (s != INVALID_SOCKET) chosen = port;
    } else {
        for (int p = 6881; p <= 6889 && s == INVALID_SOCKET; p++) {
            s = try_bind(p);
            if (s != INVALID_SOCKET) chosen = p;
        }
        if (s == INVALID_SOCKET) {
            s = try_bind(0);
            if (s != INVALID_SOCKET) {
                sockaddr_in a{};
                int alen = sizeof(a);
                getsockname(s, (sockaddr*)&a, &alen);
                chosen = ntohs(a.sin_port);
            }
        }
    }
    if (s == INVALID_SOCKET) { listener_running_ = false; return; }
    listen_port_ = chosen;
    g_listen_sock = s;
    g_listener_stop = false;
    std::thread([this, s]() {
        while (!g_listener_stop.load()) {
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(s, &rfds);
            timeval tv{0, 200000};
            int r = select(0, &rfds, nullptr, nullptr, &tv);
            if (r <= 0) continue;
            sockaddr_in from{};
            int flen = sizeof(from);
            SOCKET c = accept(s, (sockaddr*)&from, &flen);
            if (c == INVALID_SOCKET) continue;
            std::thread([this, c, from]() {
                DWORD tmo = 4000;
                setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));
                setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, (const char*)&tmo, sizeof(tmo));
                std::string hs(68, '\0');
                int got = 0;
                while (got < 68) {
                    int n = recv(c, &hs[got], 68 - got, 0);
                    if (n <= 0) { closesocket(c); return; }
                    got += n;
                }
                if ((unsigned char)hs[0] != 19 || hs.substr(1, 19) != "BitTorrent protocol") { closesocket(c); return; }
                std::string ih = hs.substr(28, 20);
                auto task = find_task(ih);
                if (!task) { closesocket(c); return; }
                char ip[32];
                inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip));
                std::string addr = std::string(ip) + ":" + std::to_string(ntohs(from.sin_port));
                u_long nb = 1;
                ioctlsocket(c, FIONBIO, &nb);
                task->add_incoming(c, addr, hs);
            }).detach();
        }
        closesocket(s);
    }).detach();
}

std::shared_ptr<TorrentTask> TorrentManager::find_task(const std::string& info_hash) {
    std::lock_guard<std::mutex> lk(mu_);
    for (auto& kv : tasks_) {
        if (kv.second && !kv.second->finished.load() && kv.second->meta.info_hash == info_hash) return kv.second;
    }
    return nullptr;
}

void TorrentManager::start(uint64_t id, const Download& d, const Settings& cfg) {
    torrent::net_init();
    if (g_session_peer_id.empty()) g_session_peer_id = peer_id_new();
    std::shared_ptr<TorrentTask> old;
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = tasks_.find(id);
        if (it != tasks_.end()) {
            if (it->second && !it->second->finished.load()) return;
            old = it->second;
            tasks_.erase(it);
        }
    }
    if (old && old->thread.joinable()) old->thread.join();
    auto task = std::make_shared<TorrentTask>();
    task->id = id;
    task->save_dir = d.save_dir;
    task->state_dir = Store::state_dir();
    task->opt = options_from_settings(cfg);
    task->opt.in_order = d.torrent_in_order || cfg.torrent_in_order;
    task->subfolder = d.torrent_subfolder;
    task->peer_id = g_session_peer_id;
    task->global_down_kbps = cfg.speed_limit_on ? cfg.speed_limit_kbps : 0;
    task->global_up_kbps = cfg.torrent_upload_kbps;
    std::string err;
    bool ok = false;
    if (!d.torrent_file.empty() && util::file_exists(d.torrent_file)) {
        ok = load_torrent_file(d.torrent_file, task->meta, err);
    }
    if (!ok && util::starts_with(util::lower(d.url), "magnet:")) {
        ok = parse_magnet(d.url, task->meta, err);
    }
    if (!ok) {
        task->error_msg = err.empty() ? "Invalid torrent" : err;
        task->phase = 4;
        task->finished = true;
        std::lock_guard<std::mutex> lk(mu_);
        tasks_[id] = task;
        return;
    }
    if (task->meta.single_file || !task->subfolder) task->base_dir = task->save_dir;
    else task->base_dir = util::path_join(task->save_dir, sanitize_name(task->meta.name));
    if (task->opt.listen) ensure_listener(task->opt.port);
    task->listen_port = listen_port_.load() > 0 ? listen_port_.load() : 6881;
    task->phase = 0;
    {
        std::lock_guard<std::mutex> lk(mu_);
        tasks_[id] = task;
    }
    task->thread = std::thread([task]() { task->run(); });
}

void TorrentManager::stop(uint64_t id) {
    std::shared_ptr<TorrentTask> task;
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = tasks_.find(id);
        if (it == tasks_.end()) return;
        task = it->second;
    }
    if (task) task->request_stop();
}

void TorrentManager::remove(uint64_t id, bool delete_files) {
    std::shared_ptr<TorrentTask> task;
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = tasks_.find(id);
        if (it == tasks_.end()) return;
        task = it->second;
        task->removed = true;
        task->delete_files = delete_files;
        task->request_stop();
        if (task->finished.load()) {
            tasks_.erase(it);
        }
    }
    if (task && task->finished.load() && task->thread.joinable()) task->thread.join();
}

bool TorrentManager::stats(uint64_t id, TorrentStats& out) {
    std::shared_ptr<TorrentTask> task;
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = tasks_.find(id);
        if (it == tasks_.end()) return false;
        task = it->second;
    }
    if (!task) return false;
    {
        std::lock_guard<std::mutex> lk(task->stat_mu);
        out = task->stats;
    }
    return true;
}

bool TorrentManager::set_selection(uint64_t id, const std::vector<TorrentFileInfo>& files) {
    std::shared_ptr<TorrentTask> task;
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = tasks_.find(id);
        if (it == tasks_.end()) return false;
        task = it->second;
    }
    if (!task) return false;
    task->set_selection(files);
    return true;
}

void TorrentManager::update_options(uint64_t id, const TorrentOptions& opt) {
    std::shared_ptr<TorrentTask> task;
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = tasks_.find(id);
        if (it == tasks_.end()) return;
        task = it->second;
    }
    if (task) task->opt = opt;
}

void TorrentManager::shutdown() {
    g_listener_stop = true;
    if (g_listen_sock != INVALID_SOCKET) { closesocket(g_listen_sock); g_listen_sock = INVALID_SOCKET; }
    std::vector<std::shared_ptr<TorrentTask>> tasks;
    {
        std::lock_guard<std::mutex> lk(mu_);
        for (auto& kv : tasks_) tasks.push_back(kv.second);
    }
    for (auto& t : tasks) if (t) t->request_stop();
    double until = now_sec() + 5.0;
    for (auto& t : tasks) {
        if (!t) continue;
        while (!t->finished.load() && now_sec() < until) std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
    for (auto& t : tasks) if (t && t->thread.joinable()) t->thread.join();
    std::lock_guard<std::mutex> lk(mu_);
    tasks_.clear();
    listener_running_ = false;
}

bool TorrentManager::lookup_magnet(const std::string& magnet, const Settings& cfg, TorrentMeta& out, std::string& err, std::atomic<bool>* cancel, std::atomic<int>* progress) {
    TorrentOptions o = options_from_settings(cfg);
    return torrent::fetch_metadata(magnet, o, out, err, cancel, progress);
}
