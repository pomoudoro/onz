#include "core/gate/gate.hpp"

#include "core/common.hpp"

#include <bcrypt.h>

#include <fstream>
#include <map>
#include <vector>

namespace onz {

bool sha256_file_hex(const std::filesystem::path& path, std::string& out_hex, std::string& err) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        err = fmt("nao consegui abrir %s", narrow(path.wstring()).c_str());
        return false;
    }

    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::vector<UCHAR> object;
    bool ok = false;

    auto cleanup = [&]() {
        if (hash != nullptr) BCryptDestroyHash(hash);
        if (alg != nullptr) BCryptCloseAlgorithmProvider(alg, 0);
    };

    NTSTATUS st = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
    if (st < 0) {
        err = fmt("BCryptOpenAlgorithmProvider falhou (0x%08lX)", static_cast<unsigned long>(st));
        cleanup();
        return false;
    }

    DWORD object_len = 0;
    DWORD result_len = 0;
    st = BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&object_len), sizeof(object_len),
                           &result_len, 0);
    if (st < 0) {
        err = fmt("BCryptGetProperty(OBJECT_LENGTH) falhou (0x%08lX)", static_cast<unsigned long>(st));
        cleanup();
        return false;
    }
    object.resize(object_len);

    st = BCryptCreateHash(alg, &hash, object.data(), object_len, nullptr, 0, 0);
    if (st < 0) {
        err = fmt("BCryptCreateHash falhou (0x%08lX)", static_cast<unsigned long>(st));
        cleanup();
        return false;
    }

    std::vector<char> buffer(256 * 1024);
    while (in) {
        in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const std::streamsize got = in.gcount();
        if (got > 0) {
            st = BCryptHashData(hash, reinterpret_cast<PUCHAR>(buffer.data()), static_cast<ULONG>(got), 0);
            if (st < 0) {
                err = fmt("BCryptHashData falhou (0x%08lX)", static_cast<unsigned long>(st));
                cleanup();
                return false;
            }
        }
    }
    if (in.bad()) {
        err = fmt("erro de leitura em %s", narrow(path.wstring()).c_str());
        cleanup();
        return false;
    }

    UCHAR digest[32]{};
    st = BCryptFinishHash(hash, digest, sizeof(digest), 0);
    if (st < 0) {
        err = fmt("BCryptFinishHash falhou (0x%08lX)", static_cast<unsigned long>(st));
        cleanup();
        return false;
    }
    cleanup();

    out_hex.clear();
    out_hex.reserve(64);
    for (const UCHAR b : digest) {
        out_hex += fmt("%02x", static_cast<unsigned>(b));
    }
    ok = true;
    return ok;
}

static bool parse_steam_inf(const std::filesystem::path& path, std::map<std::string, std::string>& out,
                            std::string& err) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        err = fmt("nao consegui abrir %s", narrow(path.wstring()).c_str());
        return false;
    }
    std::string line;
    bool first = true;
    while (std::getline(in, line)) {
        if (first) {
            first = false;
            if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF &&
                static_cast<unsigned char>(line[1]) == 0xBB && static_cast<unsigned char>(line[2]) == 0xBF) {
                line.erase(0, 3);
            }
        }
        line = trim(line);
        if (line.empty() || line[0] == '/' || line[0] == '#' || line[0] == '[') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        out[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    return true;
}

DiskGateResult run_disk_gate(const BuildMeta& meta, const std::filesystem::path& game_dir) {
    DiskGateResult res;
    res.game_dir = game_dir;
    bool all_ok = true;

    for (const auto& req : meta.files) {
        GateCheck check;
        check.name = "disk." + req.logical;
        const auto path = game_dir / std::filesystem::path(widen(req.path));
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) {
            check.ok = false;
            check.detail = fmt("arquivo ausente: %s", req.path.c_str());
        } else {
            const uint64_t size = std::filesystem::file_size(path, ec);
            std::string digest;
            std::string hash_err;
            if (ec) {
                check.detail = fmt("stat falhou: %s", req.path.c_str());
            } else if (size != req.size) {
                check.detail = fmt("tamanho %llu != build.json %llu", static_cast<unsigned long long>(size),
                                   static_cast<unsigned long long>(req.size));
            } else if (!sha256_file_hex(path, digest, hash_err)) {
                check.detail = hash_err;
            } else if (digest != req.sha256) {
                check.detail = fmt("sha256 %s != build.json %s", digest.substr(0, 16).c_str(),
                                   req.sha256.substr(0, 16).c_str());
            } else {
                check.ok = true;
                check.detail = fmt("size %llu, sha256 %s...", static_cast<unsigned long long>(size),
                                   digest.substr(0, 16).c_str());
            }
        }
        if (!check.ok) all_ok = false;
        res.checks.push_back(std::move(check));
    }

    // steam.inf: confere os valores declarados no build.json (ClientVersion, PatchVersion, ...).
    const auto steam_inf_path = game_dir / "csgo" / "steam.inf";
    std::map<std::string, std::string> kv;
    std::string steam_err;
    if (!parse_steam_inf(steam_inf_path, kv, steam_err)) {
        res.checks.push_back({"steam_inf", false, steam_err});
        all_ok = false;
    } else {
        for (const auto& [key, expected] : meta.steam_inf) {
            const auto it = kv.find(key);
            const std::string actual = it == kv.end() ? std::string("<ausente>") : it->second;
            GateCheck check;
            check.name = "steam_inf." + key;
            check.ok = actual == expected;
            check.detail = check.ok ? actual : fmt("%s != build.json %s", actual.c_str(), expected.c_str());
            if (!check.ok) all_ok = false;
            res.checks.push_back(std::move(check));
        }
    }
    res.ok = all_ok;
    return res;
}

RuntimeGateResult run_runtime_gate(const IMemoryReader& reader, uintptr_t engine2_base, int expected_steam_build,
                                   int expected_dw_build_number, const Offsets& offsets) {
    RuntimeGateResult res;

    // 1) dwBuildNumber (engine2.dll) — contador interno do engine, nao o buildid do Steam.
    const auto* build_num = offsets.global("dwBuildNumber");
    if (build_num == nullptr) {
        res.checks.push_back({"runtime.dwBuildNumber", false, "offset ausente em offsets.json"});
    } else {
        const auto value = reader.read<uint32_t>(engine2_base + build_num->offset);
        if (!value) {
            res.checks.push_back({"runtime.dwBuildNumber", false,
                                  fmt("leitura falhou em engine2+0x%X", build_num->offset)});
        } else {
            res.build_in_memory = *value;
            res.build_ok = static_cast<int>(*value) == expected_dw_build_number;
            res.checks.push_back({"runtime.dwBuildNumber", res.build_ok,
                                  fmt("memoria=%u esperado=%d (Steam build %d; engine2+0x%X)", *value,
                                      expected_dw_build_number, expected_steam_build, build_num->offset)});
        }
    }

    // 2) dwNetworkGameClient + signOnState
    const auto* net_client = offsets.global("dwNetworkGameClient");
    const uint32_t sign_on_offset = offsets.field_offset("dwNetworkGameClient_signOnState");
    if (net_client == nullptr) {
        res.checks.push_back({"runtime.dwNetworkGameClient", false, "offset ausente em offsets.json"});
    } else if (sign_on_offset == Offsets::kMissing) {
        res.checks.push_back({"runtime.signOnState", false, "campo dwNetworkGameClient_signOnState ausente"});
    } else {
        const auto ptr = reader.read_pointer(engine2_base + net_client->offset);
        if (!ptr) {
            res.checks.push_back({"runtime.dwNetworkGameClient", false,
                                  fmt("leitura falhou em engine2+0x%X", net_client->offset)});
        } else {
            res.network_game_client = *ptr;
            res.net_client_ok = *ptr != 0;
            res.checks.push_back({"runtime.dwNetworkGameClient", res.net_client_ok,
                                  res.net_client_ok ? fmt("ptr=0x%llX", static_cast<unsigned long long>(*ptr))
                                                    : "ponteiro nulo (fora de partida?)"});
            if (res.net_client_ok) {
                const auto state = reader.read<int32_t>(*ptr + sign_on_offset);
                if (!state) {
                    res.checks.push_back({"runtime.signOnState", false,
                                          fmt("leitura falhou em netclient+0x%X", sign_on_offset)});
                } else {
                    res.sign_on_state = *state;
                    res.in_match = *state >= kSignOnStateFull;
                    res.checks.push_back({"runtime.signOnState", true,
                                          fmt("%d%s", *state, res.in_match ? " (FULL/em partida)" : " (fora de partida)")});
                }
            }
        }
    }
    return res;
}

}  // namespace onz
