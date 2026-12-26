#pragma once
#include "torrent.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <functional>
#include <set>
#include <deque>
#include <map>
#include <mutex>
#include <atomic>

namespace torrent {

struct BVal {
    enum Type { Int, Str, List, Dict, Raw } type = Int;
    long long i = 0;
    std::string s;
    std::vector<BVal> list;
    std::map<std::string, BVal> dict;
    const BVal* get(const std::string& k) const {
        auto it = dict.find(k);
        return it == dict.end() ? nullptr : &it->second;
    }
};

bool bdecode(const std::string& data, size_t& pos, BVal& out, int depth = 0);
std::string bencode(const BVal& v);
bool parse_info_dict(const std::string& info_bytes, const std::string& info_hash, TorrentMeta& out, std::string& err);
std::string build_torrent_bytes(const std::string& info_bytes, const std::vector<std::string>& trackers, const std::vector<std::string>& web_seeds);

void sha1(const void* data, size_t len, unsigned char out[20]);
std::string random_bytes(size_t n);
std::string url_encode(const std::string& s);
std::string url_decode(const std::string& s);
std::string base32_decode(const std::string& s);
std::string hex_encode(const std::string& s);
std::string hex_encode(const unsigned char* p, size_t n);
bool hex_decode(const std::string& s, std::string& out);
std::string peer_id_new();
double now_sec();
uint16_t read_u16(const unsigned char* p);
uint32_t read_u32(const unsigned char* p);
uint64_t read_u64(const unsigned char* p);
void write_u16(std::string& s, uint16_t v);
void write_u32(std::string& s, uint32_t v);
void write_u64(std::string& s, uint64_t v);
std::string compact_peer(const std::string& ip, uint16_t port);
bool parse_peer_addr(const std::string& s, std::string& ip, uint16_t& port);

bool http_announce(const std::string& url, const std::string& info_hash, const std::string& peer_id, int port,
                   uint64_t uploaded, uint64_t downloaded, uint64_t left, const std::string& event,
                   std::vector<std::string>& peers, int& interval, std::string& err);
bool udp_announce(const std::string& url, const std::string& info_hash, const std::string& peer_id, int port,
                  uint64_t uploaded, uint64_t downloaded, uint64_t left, const std::string& event,
                  std::vector<std::string>& peers, int& interval, std::string& err);
void tracker_announce_all(const std::vector<std::string>& trackers, const std::string& info_hash, const std::string& peer_id, int port,
                          uint64_t uploaded, uint64_t downloaded, uint64_t left, const std::string& event,
                          std::vector<std::string>& peers, int& interval);

void dht_lookup_thread(const std::string& info_hash, const std::string& peer_id, int port,
                       std::function<void(const std::string&)> add_peer, std::atomic<bool>* stop);
void lsd_thread(const std::string& info_hash_hex, int port, std::function<void(const std::string&)> add_peer, std::atomic<bool>* stop);

struct MetadataFetcher {
    std::string info_hash;
    std::string peer_id;
    std::atomic<bool>* cancel = nullptr;
    std::atomic<int>* progress = nullptr;
    std::mutex mu;
    std::string metadata;
    int metadata_size = 0;
    std::vector<uint8_t> have;
    bool done = false;
    bool failed = false;
    std::string error;
    bool add_piece(int piece, const std::string& data, int total_size);
    bool init(int total_size);
    bool complete() const { return done; }
};

void fetch_metadata_from_peer(const std::string& addr, MetadataFetcher& f, std::atomic<bool>* stop);
bool fetch_metadata_impl(const std::string& magnet, const TorrentOptions& opt, TorrentMeta& out, std::string& err, std::atomic<bool>* cancel, std::atomic<int>* progress);

} // namespace torrent
