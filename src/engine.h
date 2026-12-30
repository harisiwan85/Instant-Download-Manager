#pragma once
#include "model.h"
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <map>
#include <deque>

struct Task {
    std::atomic<bool> cancel{false};
    std::atomic<bool> restart{false};
    std::atomic<bool> finished{false};
    std::atomic<bool> delete_files_on_exit{false};
    std::atomic<bool> permanent_delete{false};
    std::atomic<int> resplit{0};
};

struct ProbeResult {
    bool ok = false;
    std::string error;
    std::string final_url;
    std::string file_name;
    uint64_t size = 0;
    bool resumable = false;
    std::string content_type;
};

struct EngineEvent {
    int type = 0; // 0 complete, 1 error
    uint64_t id = 0;
    std::string text;
};

class RateLimiter {
public:
    void set_limit(double bytes_per_sec);
    void acquire(size_t bytes, const std::atomic<bool>& cancel);
private:
    std::mutex m_;
    double limit_ = 0;
    double next_ = 0;
};

class Engine {
public:
    Engine();
    ~Engine();

    void apply_settings(const Settings& s);
    Settings settings_copy();

    void load_items(std::vector<Download> items);
    std::vector<Download> snapshot();
    bool get(uint64_t id, Download& out);
    uint64_t add(Download d);
    void update(uint64_t id, const std::function<void(Download&)>& fn);
    void remove(uint64_t id, bool delete_files, bool permanent);
    void start(uint64_t id);
    void stop(uint64_t id);
    void stop_all();
    void set_item_limit(uint64_t id, int kbps);
    void set_connections(uint64_t id, int n);
    void redownload(uint64_t id);
    void set_queue_running(const std::string& q, bool run);
    bool queue_running(const std::string& q);
    void add_queue(const std::string& name);
    void remove_queue(const std::string& name);
    void move_to_queue(const std::vector<uint64_t>& ids, const std::string& q);
    std::vector<std::string> queues();
    void tick();
    void shutdown();
    void save_now();
    std::vector<EngineEvent> drain_events();
    void resolve_duplicate(uint64_t id, int choice);
    double total_speed();
    int active_count();
    bool busy();
    uint64_t next_id();
    bool take_limit_hit();

    static ProbeResult probe_url(const std::string& url, const std::string& login, const std::string& password, const Settings& cfg);
    static bool http_get(const std::string& url, const Settings& cfg, size_t max_bytes, std::string& out, std::string& err);

private:
    friend struct EngineWorker;
    std::mutex mu_;
    std::mutex save_mu_;
    std::vector<std::shared_ptr<Download>> items_;
    Settings cfg_;
    std::map<std::string, bool> queue_running_;
    std::vector<std::string> queue_order_;
    std::vector<EngineEvent> events_;
    std::vector<std::shared_ptr<Task>> tasks_;
    RateLimiter limiter_;
    std::map<uint64_t, std::shared_ptr<RateLimiter>> item_limiters_;
    uint64_t next_id_ = 1;
    double last_tick_ = 0;
    double last_save_ = 0;
    double last_missing_check_ = 0;
    bool dirty_ = false;
    std::atomic<double> total_speed_{0};
    std::atomic<int> active_count_{0};
    std::atomic<bool> limit_hit_{false};
    double limit_window_start_ = 0;
    uint64_t limit_bytes_ = 0;
    uint64_t last_total_bytes_ = 0;

    std::shared_ptr<Download> find_locked(uint64_t id);
    void run_controller(std::shared_ptr<Download> d, std::shared_ptr<Task> task);
    void run_worker(std::shared_ptr<Download> d, std::shared_ptr<Task> task, int seg_index, Settings cfg);
    void set_segment(uint64_t id, int idx, uint64_t pos, int state, const std::string& info);
    void push_event(int type, uint64_t id, const std::string& text);
    void save_locked_snapshot();
    int ask_duplicate(uint64_t id, const std::string& name, const std::shared_ptr<Task>& task);
    std::mutex dup_mu_;
    std::condition_variable dup_cv_;
    std::map<uint64_t, int> dup_answers_;
};
