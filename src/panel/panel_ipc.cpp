#include "panel/panel_ipc.hpp"

#include "core/common.hpp"
#include "core/ipc/ipc.hpp"

#include <chrono>
#include <utility>

namespace onz::panel {

PanelIpc::~PanelIpc() { stop(); }

void PanelIpc::start(const std::string& pipe_name) {
    if (thread_.joinable()) return;
    {
        std::lock_guard<std::mutex> lk(mu_);
        stop_ = false;
    }
    thread_ = std::thread(&PanelIpc::run, this, pipe_name);
}

void PanelIpc::stop() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        stop_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

uint64_t PanelIpc::request(const std::string& tag, nlohmann::json req) {
    std::lock_guard<std::mutex> lk(mu_);
    const uint64_t seq = next_seq_++;
    queue_.push_back(Pending{seq, tag, std::move(req)});
    cv_.notify_all();
    return seq;
}

std::vector<IpcResult> PanelIpc::drain_results() {
    std::lock_guard<std::mutex> lk(mu_);
    std::vector<IpcResult> out;
    out.reserve(results_.size());
    while (!results_.empty()) {
        out.push_back(std::move(results_.front()));
        results_.pop_front();
    }
    return out;
}

bool PanelIpc::connected() const {
    std::lock_guard<std::mutex> lk(mu_);
    return connected_;
}

uint64_t PanelIpc::status_seq() const {
    std::lock_guard<std::mutex> lk(mu_);
    return status_seq_;
}

nlohmann::json PanelIpc::status_copy() const {
    std::lock_guard<std::mutex> lk(mu_);
    return status_;
}

std::string PanelIpc::last_error() const {
    std::lock_guard<std::mutex> lk(mu_);
    return last_error_;
}

double PanelIpc::last_ok_ms() const {
    std::lock_guard<std::mutex> lk(mu_);
    return last_ok_ms_;
}

uint64_t PanelIpc::connect_count() const {
    std::lock_guard<std::mutex> lk(mu_);
    return connect_count_;
}

void PanelIpc::run(std::string pipe_name) {
    using namespace std::chrono_literals;
    const std::wstring pipe_w = normalize_pipe_name(pipe_name);
    IpcClient client;

    auto set_connected = [&](bool on) {
        std::lock_guard<std::mutex> lk(mu_);
        if (on && !connected_) ++connect_count_;
        connected_ = on;
    };
    auto set_error = [&](const std::string& msg) {
        std::lock_guard<std::mutex> lk(mu_);
        last_error_ = msg;
    };
    auto push_result = [&](IpcResult r) {
        std::lock_guard<std::mutex> lk(mu_);
        results_.push_back(std::move(r));
    };

    double last_poll = 0.0;
    double last_connect_try = -1.0e9;
    bool want_status = true;

    for (;;) {
        Pending job;
        bool have_job = false;
        bool stopping = false;
        {
            std::lock_guard<std::mutex> lk(mu_);
            stopping = stop_;
            if (!stopping && !queue_.empty()) {
                job = std::move(queue_.front());
                queue_.pop_front();
                have_job = true;
            }
        }
        if (stopping) break;

        if (have_job) {
            if (!client.connected()) {
                std::string err;
                if (!client.connect(pipe_w, &err)) {
                    set_connected(false);
                    set_error(err.empty() ? "core offline" : err);
                    IpcResult r;
                    r.seq = job.seq;
                    r.tag = job.tag;
                    r.ok = false;
                    r.error = "core offline: " + (err.empty() ? std::string("sem conexao") : err);
                    push_result(std::move(r));
                    last_connect_try = monotonic_ms();
                    last_poll = 0.0;
                    std::this_thread::sleep_for(120ms);
                    continue;
                }
                want_status = true;
            }
            nlohmann::json resp;
            std::string err;
            if (client.request(job.req, resp, &err, 2000)) {
                IpcResult r;
                r.seq = job.seq;
                r.tag = job.tag;
                r.ok = resp.is_object() && resp.value("ok", false);
                if (!r.ok) {
                    r.error = resp.is_object() ? resp.value("error", std::string("pedido recusado"))
                                               : std::string("resposta invalida do core");
                }
                r.resp = resp;
                const bool ok = r.ok;
                const bool has_config = ok && resp.contains("config") && resp["config"].is_object();
                nlohmann::json applied = has_config ? resp["config"] : nlohmann::json();
                {
                    std::lock_guard<std::mutex> lk(mu_);
                    results_.push_back(std::move(r));
                    last_ok_ms_ = monotonic_ms();
                    last_error_.clear();
                    if (has_config && status_.is_object()) {
                        status_["config"] = std::move(applied);
                        ++status_seq_;
                    }
                }
                want_status = true;
            } else {
                client.disconnect();
                set_connected(false);
                set_error(err.empty() ? "falha no pipe" : err);
                IpcResult r;
                r.seq = job.seq;
                r.tag = job.tag;
                r.ok = false;
                r.error = err.empty() ? std::string("falha no pipe") : err;
                push_result(std::move(r));
                last_connect_try = monotonic_ms();
                last_poll = 0.0;
                continue;
            }
        } else if (client.connected()) {
            const double now = monotonic_ms();
            if (want_status || now - last_poll >= 200.0) {
                last_poll = now;
                want_status = false;
                nlohmann::json resp;
                std::string err;
                if (client.request(nlohmann::json{{"cmd", "status"}}, resp, &err, 750) && resp.is_object()) {
                    std::lock_guard<std::mutex> lk(mu_);
                    status_ = std::move(resp);
                    ++status_seq_;
                    last_ok_ms_ = monotonic_ms();
                    last_error_.clear();
                    connected_ = true;
                } else {
                    client.disconnect();
                    std::lock_guard<std::mutex> lk(mu_);
                    connected_ = false;
                    last_error_ = err.empty() ? std::string("status falhou") : err;
                }
            }
        } else {
            const double now = monotonic_ms();
            if (now - last_connect_try >= 1000.0) {
                last_connect_try = now;
                std::string err;
                if (client.connect(pipe_w, &err)) {
                    set_connected(true);
                    last_poll = 0.0;
                    want_status = true;
                    std::lock_guard<std::mutex> lk(mu_);
                    last_error_.clear();
                } else {
                    set_connected(false);
                    set_error(err.empty() ? "core offline" : err);
                }
            }
        }

        std::unique_lock<std::mutex> lk(mu_);
        if (stop_ || !queue_.empty()) continue;
        const auto wait = have_job ? 1ms : 10ms;
        cv_.wait_for(lk, wait, [&] { return stop_ || !queue_.empty(); });
    }
    client.disconnect();
    set_connected(false);
}

}  // namespace onz::panel
