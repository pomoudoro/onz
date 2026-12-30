#pragma once

#include <windows.h>

#include <nlohmann/json.hpp>

#include <atomic>
#include <functional>
#include <string>
#include <thread>

namespace onz {

// Named pipe do core <-> painel. Default do plano: \\.\pipe\onz-core.
// Protocolo: uma linha JSON por request, uma linha JSON por resposta.
// O core e o servidor/dono do config; o painel e cliente.
inline constexpr const char* kIpcPipeDefault = "\\\\.\\pipe\\onz-core";

// Aceita "onz-core" ou "\\.\pipe\onz-core" e devolve o nome completo.
std::wstring normalize_pipe_name(const std::string& name);

// Cliente sincrono com timeout por request (usado pelo onz-panel).
class IpcClient {
public:
    IpcClient() = default;
    ~IpcClient();
    IpcClient(const IpcClient&) = delete;
    IpcClient& operator=(const IpcClient&) = delete;

    bool connect(const std::wstring& pipe_name, std::string* err = nullptr);
    void disconnect();
    bool connected() const noexcept { return pipe_ != nullptr && pipe_ != INVALID_HANDLE_VALUE; }

    // Envia req e aguarda a resposta em ate timeout_ms. Em falha desconecta.
    bool request(const nlohmann::json& req, nlohmann::json& resp, std::string* err = nullptr,
                 unsigned timeout_ms = 750);

private:
    bool write_all(const std::string& data, unsigned timeout_ms, std::string* err);
    bool read_line(std::string& line, unsigned timeout_ms, std::string* err);

    HANDLE pipe_ = nullptr;
    std::string rx_buf_;
};

// Servidor do named pipe (usado pelo onz-core --run/--dry-run). Roda em
// thread propria; o handler e chamado nessa thread (proteja o estado com
// mutex). Atende um cliente por vez e aceita reconexao.
class CoreIpcServer {
public:
    using Handler = std::function<nlohmann::json(const nlohmann::json&)>;

    CoreIpcServer() = default;
    ~CoreIpcServer();
    CoreIpcServer(const CoreIpcServer&) = delete;
    CoreIpcServer& operator=(const CoreIpcServer&) = delete;

    bool start(const std::wstring& pipe_name, Handler handler, std::string* err = nullptr);
    void stop();
    bool running() const noexcept { return running_.load(); }

private:
    void run();
    void serve_connection(HANDLE pipe, HANDLE ev);

    std::wstring name_;
    Handler handler_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> running_{false};
};

}  // namespace onz
