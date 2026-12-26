#pragma once
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <mutex>
#include <atomic>
#include <cstdint>
#include "model.h"

struct TorrentFileInfo {
    std::string path;
    uint64_t size = 0;
    uint64_t offset = 0;
    bool padding = false;
    bool selected = true;
    int priority = 0; // 0 normal, 1 high, 2 maximum
    uint64_t done = 0;
};

struct TorrentMeta {
    bool valid = false;
    std::string name;
    std::string info_hash;      // 20 bytes
    std::string info_hash_hex;
    uint32_t piece_length = 0;
    std::vector<std::string> piece_hashes;
    std::vector<TorrentFileInfo> files;
    uint64_t total_size = 0;
    std::vector<std::string> trackers;
    std::vector<std::string> web_seeds;
    std::vector<std::string> peers; // "ip:port"
    std::string torrent_bytes;
    std::string info_bytes;
    bool single_file = false;
};

struct TorrentPeerInfo {
    std::string addr;
    std::string client;
    uint64_t down = 0, up = 0;
    bool encrypted = false;
};

struct TorrentStats {
    int phase = 0; // 0 checking, 1 downloading, 2 seeding, 3 finished, 4 error
    uint64_t done = 0, total = 0, uploaded = 0, fetched = 0;
    double down_speed = 0, up_speed = 0;
    int peers_live = 0, peers_seen = 0, seeds = 0;
    std::string error;
    std::string name;
    std::string info_hash_hex;
    std::string save_path;
    uint32_t piece_length = 0;
    std::vector<uint64_t> file_done;
    std::vector<TorrentFileInfo> files;
    std::vector<bool> pieces;
    std::vector<TorrentPeerInfo> peers;
    std::vector<std::string> trackers;
    double ratio = 0;
    bool seeding = false;
    int listen_port = 0;
};

struct TorrentOptions {
    bool listen = true;
    int port = 0;
    bool dht = true;
    bool lsd = true;
    bool seed_after_complete = true;
    double ratio_limit = 1.0; // 0 = unlimited
    int seed_minutes = 0; // 0 = unlimited
    int upload_limit_kbps = 0;
    int max_peers = 50;
    bool in_order = false;
};

namespace torrent {
bool parse_torrent(const std::string& data, TorrentMeta& out, std::string& err);
bool parse_magnet(const std::string& magnet, TorrentMeta& out, std::string& err);
std::string make_magnet(const TorrentMeta& meta);
std::string info_hash_hex(const std::string& info_hash);
std::string sha1_hex(const std::string& data);
bool fetch_metadata(const std::string& magnet, const TorrentOptions& opt, TorrentMeta& out, std::string& err, std::atomic<bool>* cancel = nullptr, std::atomic<int>* progress = nullptr);
bool load_torrent_file(const std::string& path, TorrentMeta& out, std::string& err);
void net_init();
}

class TorrentTask;
class TorrentManager {
public:
    static TorrentManager& instance();
    void start(uint64_t id, const Download& d, const Settings& cfg);
    void stop(uint64_t id);
    void remove(uint64_t id, bool delete_files);
    bool stats(uint64_t id, TorrentStats& out);
    void update_options(uint64_t id, const TorrentOptions& opt);
    bool set_selection(uint64_t id, const std::vector<TorrentFileInfo>& files);
    void shutdown();
    void set_global_limits(int down_kbps, int up_kbps);
    int listen_port();
    void ensure_listener(int port);
    std::shared_ptr<TorrentTask> find_task(const std::string& info_hash);
    static bool lookup_magnet(const std::string& magnet, const Settings& cfg, TorrentMeta& out, std::string& err, std::atomic<bool>* cancel, std::atomic<int>* progress);
    static TorrentOptions options_from_settings(const Settings& s);
private:
    std::mutex mu_;
    std::map<uint64_t, std::shared_ptr<TorrentTask>> tasks_;
    std::atomic<int> listen_port_{0};
    std::atomic<bool> listener_running_{false};
    std::atomic<int> global_down_kbps_{0};
    std::atomic<int> global_up_kbps_{0};
};
