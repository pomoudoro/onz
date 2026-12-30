#pragma once

#include <nlohmann/json.hpp>

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace onz::panel {

struct IpcResult {
    uint64_t seq = 0;
    std::string tag;
    bool ok = false;
    std::string error;
    nlohmann::json resp;
};

// Cliente do named pipe do core rodando em thread propria:
//   - reconecta a cada ~1s quando o core esta offline;
//   - faz poll de `status` a cada ~200ms e guarda o ultimo snapshot;
//   - enfileira pedidos da UI (set_config, apply_preset, panic, ...) e
//     devolve os resultados para drenagem no loop do painel.
class PanelIpc {
public:
    PanelIpc() = default;
    ~PanelIpc();
    PanelIpc(const PanelIpc&) = delete;
    PanelIpc& operator=(const PanelIpc&) = delete;

    void start(const std::string& pipe_name);
    void stop();

    uint64_t request(const std::string& tag, nlohmann::json req);
    std::vector<IpcResult> drain_results();

    bool connected() const;
    uint64_t status_seq() const;
    nlohmann::json status_copy() const;
    std::string last_error() const;
    double last_ok_ms() const;
    uint64_t connect_count() const;

private:
    struct Pending {
        uint64_t seq = 0;
        std::string tag;
        nlohmann::json req;
    };

    void run(std::string pipe_name);

    mutable std::mutex mu_;
    std::condition_variable cv_;
    std::deque<Pending> queue_;
    std::deque<IpcResult> results_;
    nlohmann::json status_ = nlohmann::json::object();
    uint64_t status_seq_ = 0;
    std::string last_error_;
    double last_ok_ms_ = 0.0;
    uint64_t connect_count_ = 0;
    uint64_t next_seq_ = 1;
    bool connected_ = false;
    bool stop_ = false;
    std::thread thread_;
};

}  // namespace onz::panel
