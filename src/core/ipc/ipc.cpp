#include "core/ipc/ipc.hpp"

#include "core/common.hpp"

#include <algorithm>
#include <chrono>
#include <exception>
#include <vector>

namespace onz {

using nlohmann::json;

namespace {

std::string win_err_text(DWORD e) { return fmt("erro Win32 %lu", static_cast<unsigned long>(e)); }

}  // namespace

std::wstring normalize_pipe_name(const std::string& name) {
    std::string n = trim(name);
    if (n.empty()) n = kIpcPipeDefault;
    if (n.rfind("\\\\.\\pipe\\", 0) != 0) n = "\\\\.\\pipe\\" + n;
    return widen(n);
}

// ------------------------------------------------------------------ client --

IpcClient::~IpcClient() { disconnect(); }

bool IpcClient::connect(const std::wstring& pipe_name, std::string* err) {
    disconnect();
    HANDLE h = CreateFileW(pipe_name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                           FILE_FLAG_OVERLAPPED, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD e = GetLastError();
        if (err) *err = fmt("pipe %s indisponivel (%s)", narrow(pipe_name).c_str(), win_err_text(e).c_str());
        return false;
    }
    pipe_ = h;
    rx_buf_.clear();
    return true;
}

void IpcClient::disconnect() {
    if (pipe_ != nullptr && pipe_ != INVALID_HANDLE_VALUE) {
        CloseHandle(pipe_);
    }
    pipe_ = nullptr;
    rx_buf_.clear();
}

bool IpcClient::write_all(const std::string& data, unsigned timeout_ms, std::string* err) {
    size_t off = 0;
    while (off < data.size()) {
        HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!ev) {
            if (err) *err = "falha ao criar evento de IPC";
            return false;
        }
        OVERLAPPED ov{};
        ov.hEvent = ev;
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(data.size() - off, 65536));
        BOOL ok = WriteFile(pipe_, data.data() + off, chunk, nullptr, &ov);
        DWORD e = ok ? 0 : GetLastError();
        if (!ok && e != ERROR_IO_PENDING) {
            CloseHandle(ev);
            if (err) *err = "WriteFile no pipe falhou: " + win_err_text(e);
            return false;
        }
        if (!ok) {
            const DWORD w = WaitForSingleObject(ev, timeout_ms);
            if (w != WAIT_OBJECT_0) {
                CancelIoEx(pipe_, &ov);
                CloseHandle(ev);
                if (err) *err = "timeout escrevendo no pipe";
                return false;
            }
        }
        DWORD wrote = 0;
        const BOOL gr = GetOverlappedResult(pipe_, &ov, &wrote, FALSE);
        CloseHandle(ev);
        if (!gr || wrote == 0) {
            if (err) *err = "escrita no pipe incompleta";
            return false;
        }
        off += wrote;
    }
    return true;
}

bool IpcClient::read_line(std::string& line, unsigned timeout_ms, std::string* err) {
    const ULONGLONG deadline = GetTickCount64() + timeout_ms;
    for (;;) {
        const size_t pos = rx_buf_.find('\n');
        if (pos != std::string::npos) {
            line = rx_buf_.substr(0, pos);
            rx_buf_.erase(0, pos + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            return true;
        }
        const ULONGLONG now = GetTickCount64();
        if (now >= deadline) {
            if (err) *err = "timeout aguardando resposta do core";
            return false;
        }
        HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!ev) {
            if (err) *err = "falha ao criar evento de IPC";
            return false;
        }
        OVERLAPPED ov{};
        ov.hEvent = ev;
        char buf[8192];
        BOOL ok = ReadFile(pipe_, buf, sizeof(buf), nullptr, &ov);
        DWORD e = ok ? 0 : GetLastError();
        if (!ok && e != ERROR_IO_PENDING) {
            CloseHandle(ev);
            if (err) *err = "ReadFile no pipe falhou: " + win_err_text(e);
            return false;
        }
        if (!ok) {
            const DWORD wait = WaitForSingleObject(ev, static_cast<DWORD>(
                                                           std::min<ULONGLONG>(deadline - now, 1000)));
            if (wait != WAIT_OBJECT_0) {
                CancelIoEx(pipe_, &ov);
                CloseHandle(ev);
                if (err) *err = "timeout lendo do core";
                return false;
            }
        }
        DWORD got = 0;
        const BOOL gr = GetOverlappedResult(pipe_, &ov, &got, FALSE);
        CloseHandle(ev);
        if (!gr) {
            if (err) *err = "pipe desconectado";
            return false;
        }
        if (got == 0) {
            if (err) *err = "pipe fechado pelo core";
            return false;
        }
        rx_buf_.append(buf, got);
    }
}

bool IpcClient::request(const json& req, json& resp, std::string* err, unsigned timeout_ms) {
    if (!connected()) {
        if (err) *err = "pipe desconectado";
        return false;
    }
    std::string line = req.dump(-1, ' ', false, json::error_handler_t::replace);
    line.push_back('\n');
    if (!write_all(line, timeout_ms, err)) {
        disconnect();
        return false;
    }
    std::string reply;
    if (!read_line(reply, timeout_ms, err)) {
        disconnect();
        return false;
    }
    try {
        resp = json::parse(reply);
    } catch (const std::exception& e) {
        if (err) *err = fmt("resposta invalida do core: %s", e.what());
        disconnect();
        return false;
    }
    return true;
}

// ------------------------------------------------------------------ server --

CoreIpcServer::~CoreIpcServer() { stop(); }

bool CoreIpcServer::start(const std::wstring& pipe_name, Handler handler, std::string* err) {
    stop();
    if (!handler) {
        if (err) *err = "handler vazio";
        return false;
    }
    name_ = pipe_name;
    handler_ = std::move(handler);
    stop_.store(false);
    running_.store(true);
    thread_ = std::thread([this] { run(); });
    return true;
}

void CoreIpcServer::stop() {
    stop_.store(true);
    if (thread_.joinable()) thread_.join();
    running_.store(false);
}

void CoreIpcServer::serve_connection(HANDLE pipe, HANDLE ev) {
    std::string buf;
    std::vector<char> tmp(8192);
    while (!stop_.load()) {
        ResetEvent(ev);
        OVERLAPPED ov{};
        ov.hEvent = ev;
        DWORD got = 0;
        BOOL ok = ReadFile(pipe, tmp.data(), static_cast<DWORD>(tmp.size()), nullptr, &ov);
        const DWORD e = ok ? 0 : GetLastError();
        if (ok) {
            if (!GetOverlappedResult(pipe, &ov, &got, FALSE)) break;
        } else if (e == ERROR_IO_PENDING) {
            bool aborted = false;
            for (;;) {
                if (stop_.load()) {
                    CancelIoEx(pipe, &ov);
                    aborted = true;
                    break;
                }
                const DWORD w = WaitForSingleObject(ev, 50);
                if (w == WAIT_OBJECT_0) {
                    if (!GetOverlappedResult(pipe, &ov, &got, FALSE)) aborted = true;
                    break;
                }
            }
            if (aborted) break;
        } else {
            break;  // cliente desconectou / pipe quebrado
        }
        if (got == 0) break;
        buf.append(tmp.data(), got);
        size_t pos = 0;
        while ((pos = buf.find('\n')) != std::string::npos) {
            std::string line = buf.substr(0, pos);
            buf.erase(0, pos + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            json req;
            json resp;
            try {
                req = json::parse(line);
            } catch (const std::exception& ex) {
                resp = {{"ok", false}, {"error", std::string("json invalido: ") + ex.what()}};
            }
            if (resp.is_null()) {
                try {
                    resp = handler_(req);
                } catch (const std::exception& ex) {
                    resp = {{"ok", false}, {"error", std::string("erro interno: ") + ex.what()}};
                } catch (...) {
                    resp = {{"ok", false}, {"error", "erro interno desconhecido"}};
                }
            }
            if (!resp.is_object()) resp = {{"ok", false}, {"error", "resposta invalida do handler"}};
            const std::string out = resp.dump(-1, ' ', false, json::error_handler_t::replace) + "\n";
            size_t off = 0;
            bool write_ok = true;
            while (off < out.size()) {
                ResetEvent(ev);
                OVERLAPPED wov{};
                wov.hEvent = ev;
                const DWORD chunk = static_cast<DWORD>(std::min<size_t>(out.size() - off, 65536));
                BOOL wok = WriteFile(pipe, out.data() + off, chunk, nullptr, &wov);
                const DWORD we = wok ? 0 : GetLastError();
                if (!wok && we != ERROR_IO_PENDING) {
                    write_ok = false;
                    break;
                }
                if (!wok) {
                    const DWORD w = WaitForSingleObject(ev, 500);
                    if (w != WAIT_OBJECT_0) {
                        CancelIoEx(pipe, &wov);
                        write_ok = false;
                        break;
                    }
                }
                DWORD wrote = 0;
                if (!GetOverlappedResult(pipe, &wov, &wrote, FALSE) || wrote == 0) {
                    write_ok = false;
                    break;
                }
                off += wrote;
            }
            if (!write_ok) return;
        }
    }
}

void CoreIpcServer::run() {
    while (!stop_.load()) {
        HANDLE h = CreateNamedPipeW(name_.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
                                    PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT, 1, 64 * 1024, 64 * 1024, 0,
                                    nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            if (!stop_.load()) std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!ev) {
            CloseHandle(h);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        bool connected = false;
        {
            ResetEvent(ev);
            OVERLAPPED ov{};
            ov.hEvent = ev;
            BOOL ok = ConnectNamedPipe(h, &ov);
            const DWORD e = ok ? 0 : GetLastError();
            if (!ok && e == ERROR_PIPE_CONNECTED) ok = TRUE;
            if (!ok && e == ERROR_IO_PENDING) {
                for (;;) {
                    if (stop_.load()) {
                        CancelIoEx(h, &ov);
                        break;
                    }
                    const DWORD w = WaitForSingleObject(ev, 50);
                    if (w == WAIT_OBJECT_0) {
                        DWORD dummy = 0;
                        ok = GetOverlappedResult(h, &ov, &dummy, FALSE);
                        break;
                    }
                }
            }
            connected = ok && !stop_.load();
        }
        if (connected) {
            serve_connection(h, ev);
            DisconnectNamedPipe(h);
        }
        CloseHandle(ev);
        CloseHandle(h);
        if (!stop_.load()) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    running_.store(false);
}

}  // namespace onz
