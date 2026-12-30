#!/usr/bin/env python3
"""ONZ S2.4 - auditoria de hardening estilo-VAC (somente leitura).

Abre cs2.exe com PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION (0x1010),
nunca escreve nem injeta, e verifica:

  1. modulos carregados (nenhum modulo nosso / raiz desconhecida);
  2. paginas executaveis (RX/RWX, privadas e mapeadas fora de modulos);
  3. integridade das secoes executaveis contra o disco (relocacoes aplicadas);
  4. IAT resolvida (todo ponteiro cai em export de modulo carregado);
  5. handles abertos para cs2.exe (direitos de escrita/controle por processo);
  6. superficie estatica dos binarios onz-* (imports proibidos, rede, URLs,
     strings/termos banidos, nomes) e varredura da fonte;
  7. telemetria: processos onz-* ativos sem conexoes de rede (opcional).

Uso:
  python tools/hardening_audit.py --pid auto
  python tools/hardening_audit.py --pid 17320 --json out.json
  python tools/hardening_audit.py --static-only

Saida: resumo legivel + JSON opcional; exit 0 = sem achados, 1 = achados.
"""
from __future__ import annotations

import argparse
import bisect
import ctypes
import hashlib
import json
import os
import re
import struct
import subprocess
import sys
import time
from ctypes import wintypes
from pathlib import Path

try:
    import pefile
except ImportError:  # pragma: no cover
    print("ERRO: pefile ausente (python -m pip install pefile)", file=sys.stderr)
    sys.exit(2)

REPO_ROOT = Path(__file__).resolve().parent.parent

k32 = ctypes.WinDLL("kernel32", use_last_error=True)
psapi = ctypes.WinDLL("psapi", use_last_error=True)
ntdll = ctypes.WinDLL("ntdll")

PROCESS_VM_READ = 0x0010
PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
PROCESS_QUERY_INFORMATION = 0x0400
PROCESS_DUP_HANDLE = 0x0040
K_PROCESS_ACCESS = PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION  # 0x1010

P_TERMINATE = 0x0001
P_CREATE_THREAD = 0x0002
P_SET_SESSIONID = 0x0004
P_VM_OPERATION = 0x0008
P_VM_READ = 0x0010
P_VM_WRITE = 0x0020
P_DUP_HANDLE = 0x0040
P_CREATE_PROCESS = 0x0080
P_SET_QUOTA = 0x0100
P_SET_INFORMATION = 0x0200
P_QUERY_INFORMATION = 0x0400
P_SUSPEND_RESUME = 0x0800
P_QUERY_LIMITED_INFORMATION = 0x1000
P_SET_LIMITED_INFORMATION = 0x2000
SYNCHRONIZE = 0x00100000
READ_CONTROL = 0x00020000
DELETE = 0x00010000
WRITE_DAC = 0x00040000
WRITE_OWNER = 0x00080000

# Direitos que permitem alterar memoria/codigo/configuracao do alvo ou acessar
# outros handles dele. SET_INFORMATION/SET_LIMITED_INFORMATION ficam de fora
# (prioridade/afinidade/limites - nao escrevem no processo).
DANGEROUS_BITS = (
    P_TERMINATE | P_CREATE_THREAD | P_VM_OPERATION | P_VM_WRITE | P_DUP_HANDLE
    | P_CREATE_PROCESS | P_SET_QUOTA | P_SUSPEND_RESUME
    | DELETE | WRITE_DAC | WRITE_OWNER
)
SAFE_READ_BITS = P_VM_READ | P_QUERY_INFORMATION | P_QUERY_LIMITED_INFORMATION | SYNCHRONIZE | READ_CONTROL

ACCESS_FLAGS = [
    ("TERMINATE", P_TERMINATE), ("CREATE_THREAD", P_CREATE_THREAD),
    ("SET_SESSIONID", P_SET_SESSIONID), ("VM_OPERATION", P_VM_OPERATION),
    ("VM_READ", P_VM_READ), ("VM_WRITE", P_VM_WRITE), ("DUP_HANDLE", P_DUP_HANDLE),
    ("CREATE_PROCESS", P_CREATE_PROCESS), ("SET_QUOTA", P_SET_QUOTA),
    ("SET_INFORMATION", P_SET_INFORMATION), ("QUERY_INFORMATION", P_QUERY_INFORMATION),
    ("SUSPEND_RESUME", P_SUSPEND_RESUME),
    ("QUERY_LIMITED_INFORMATION", P_QUERY_LIMITED_INFORMATION),
    ("SET_LIMITED_INFORMATION", P_SET_LIMITED_INFORMATION),
    ("SYNCHRONIZE", SYNCHRONIZE), ("READ_CONTROL", READ_CONTROL), ("DELETE", DELETE),
    ("WRITE_DAC", WRITE_DAC), ("WRITE_OWNER", WRITE_OWNER),
]

# Donos legitimos de handles de controle/escrita para cs2.exe.
ALLOW_DANGEROUS_OWNERS = {
    "cs2.exe", "steam.exe", "steamservice.exe", "steamwebhelper.exe",
    "msmpeng.exe", "mpdefenderservice.exe", "securityhealthservice.exe",
    "system", "system idle process", "registry", "memcompression", "csrss.exe",
    "wininit.exe", "services.exe", "lsass.exe", "svchost.exe",
}

FORBIDDEN_APIS = {
    "writeprocessmemory", "virtualallocex", "virtualfreeex", "createremotethread",
    "createremotethreadex", "ntwritevirtualmemory", "ntcreatethreadex",
    "rtlcreateuserthread", "setwindowshookexa", "setwindowshookexw",
    "setwineventhook", "queueuserapc", "setthreadcontext", "wow64setthreadcontext",
    "suspendthread", "resumethread", "openthread", "debugactiveprocess",
    "debugactiveprocessstop", "minidumpwritedump", "ntmapviewofsection",
    "ntunmapviewofsection", "zwunmapviewofsection", "ntsuspendprocess",
    "ntresumeprocess", "ntsetinformationprocess", "ntsetcontextthread",
    "ntgetcontextthread",
}

NETWORK_DLLS = {
    "winhttp.dll", "wininet.dll", "ws2_32.dll", "wsock32.dll", "urlmon.dll",
    "netapi32.dll", "iphlpapi.dll", "dnsapi.dll", "httpapi.dll", "winhnp.dll",
}
NETWORK_APIS = {
    "wsastartup", "connect", "send", "recv", "sendto", "recvfrom", "getaddrinfo",
    "gethostbyname", "internetopenw", "internetopenurlw", "httpopenrequestw",
    "httpsendrequestw", "winhttpopen", "winhttpconnect", "winhttpsendrequest",
    "urldownloadtofilew", "urldownloadtofilea", "urldownloadtofiletostream",
}

BANNED_TERMS = [
    r"aimbot", r"aim\s+assist", r"anti[- ]?aim", r"wallhack", r"cheat",
    r"cheatengine", r"game\s*hack", r"hacker", r"undetected", r"vac\s*bypass",
    r"\bbypass\b", r"\binject(?:or|ion)?\b", r"keylogger", r"malware",
    r"trojan", r"backdoor", r"silent\s*aim", r"resolver\s*hack",
]
LEGACY_NAMES = [r"tomateucs2", r"tomate-core", r"tomate-panel", r"tomate-hub"]
TELEMETRY_PATTERNS = [
    r"google-analytics\.com", r"googletagmanager\.com", r"sentry\.io",
    r"posthog\.com", r"mixpanel\.com", r"amplitude\.com", r"segment\.(?:io|com)",
    r"datadoghq\.com", r"bugsnag\.com", r"appcenter\.ms", r"opentelemetry",
    r"newrelic\.com", r"telemetry\.", r"metrics\.", r"analytics\.",
]
ALLOWED_HUB_URL_PREFIXES = (
    "https://github.com/pomoudoro/onz/releases/latest/download/latest.json",
    "https://github.com/tauri-apps/", "https://github.com/whatwg/",
    "https://developer.microsoft.com/en-us/microsoft-edge/webview2",
    "https://www.w3.org/", "https://docs.rs/",
)
URL_RE = re.compile(rb"https?://[A-Za-z0-9._~:/?#\[\]@!$&'()*+,;=%-]{4,160}")

PAGE_NAMES = {
    0x01: "NOACCESS", 0x02: "R", 0x04: "RW", 0x08: "WC",
    0x10: "X", 0x20: "XR", 0x40: "XRW", 0x80: "XWC",
}
MEM_COMMIT = 0x1000
MEM_IMAGE = 0x1000000
MEM_MAPPED = 0x40000
MEM_PRIVATE = 0x20000


def win_err() -> int:
    return ctypes.get_last_error()


def err_text(err: int | None = None) -> str:
    e = win_err() if err is None else err
    return f"erro {e}: {ctypes.FormatError(e)}"


def prot_name(p: int) -> str:
    base = p & 0xFF
    name = PAGE_NAMES.get(base, hex(base))
    suffix = ""
    if p & 0x100:
        suffix += "+GUARD"
    if p & 0x200:
        suffix += "+NC"
    if p & 0x400:
        suffix += "+WC"
    return name + suffix


def is_exec_protect(p: int) -> bool:
    base = p & 0xFF
    return base in (0x10, 0x20, 0x40, 0x80)


def access_text(mask: int) -> str:
    parts = [name for name, bit in ACCESS_FLAGS if mask & bit]
    known = 0
    for _, bit in ACCESS_FLAGS:
        known |= bit
    rest = mask & ~known & 0xFFFFFFFF
    if rest:
        parts.append(f"0x{rest:X}")
    return "|".join(parts) if parts else "0"


# --------------------------------------------------------------------------
# Win32 bindings
# --------------------------------------------------------------------------

class MEMORY_BASIC_INFORMATION(ctypes.Structure):
    _fields_ = [
        ("BaseAddress", ctypes.c_void_p),
        ("AllocationBase", ctypes.c_void_p),
        ("AllocationProtect", wintypes.DWORD),
        ("PartitionId", wintypes.WORD),
        ("RegionSize", ctypes.c_size_t),
        ("State", wintypes.DWORD),
        ("Protect", wintypes.DWORD),
        ("Type", wintypes.DWORD),
    ]


class MODULEINFO(ctypes.Structure):
    _fields_ = [
        ("lpBaseOfDll", ctypes.c_void_p),
        ("SizeOfImage", wintypes.DWORD),
        ("EntryPoint", ctypes.c_void_p),
    ]


class PROCESSENTRY32W(ctypes.Structure):
    _fields_ = [
        ("dwSize", wintypes.DWORD),
        ("cntUsage", wintypes.DWORD),
        ("th32ProcessID", wintypes.DWORD),
        ("th32DefaultHeapID", ctypes.c_size_t),
        ("th32ModuleID", wintypes.DWORD),
        ("cntThreads", wintypes.DWORD),
        ("th32ParentProcessID", wintypes.DWORD),
        ("pcPriClassBase", wintypes.LONG),
        ("dwFlags", wintypes.DWORD),
        ("szExeFile", wintypes.WCHAR * 260),
    ]


k32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
k32.OpenProcess.restype = ctypes.c_void_p
k32.CloseHandle.argtypes = [ctypes.c_void_p]
k32.CloseHandle.restype = wintypes.BOOL
k32.ReadProcessMemory.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p,
                                  ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
k32.ReadProcessMemory.restype = wintypes.BOOL
k32.VirtualQueryEx.argtypes = [ctypes.c_void_p, ctypes.c_void_p,
                               ctypes.POINTER(MEMORY_BASIC_INFORMATION), ctypes.c_size_t]
k32.VirtualQueryEx.restype = ctypes.c_size_t
k32.GetProcessId.argtypes = [ctypes.c_void_p]
k32.GetProcessId.restype = wintypes.DWORD
k32.DuplicateHandle.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p,
                                ctypes.POINTER(ctypes.c_void_p), wintypes.DWORD,
                                wintypes.BOOL, wintypes.DWORD]
k32.DuplicateHandle.restype = wintypes.BOOL
k32.GetCurrentProcess.restype = ctypes.c_void_p
k32.QueryFullProcessImageNameW.argtypes = [ctypes.c_void_p, wintypes.DWORD,
                                           wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]
k32.QueryFullProcessImageNameW.restype = wintypes.BOOL
k32.CreateToolhelp32Snapshot.argtypes = [wintypes.DWORD, wintypes.DWORD]
k32.CreateToolhelp32Snapshot.restype = ctypes.c_void_p
k32.Process32FirstW.argtypes = [ctypes.c_void_p, ctypes.POINTER(PROCESSENTRY32W)]
k32.Process32FirstW.restype = wintypes.BOOL
k32.Process32NextW.argtypes = [ctypes.c_void_p, ctypes.POINTER(PROCESSENTRY32W)]
k32.Process32NextW.restype = wintypes.BOOL

psapi.EnumProcessModulesEx.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_void_p),
                                       wintypes.DWORD, ctypes.POINTER(wintypes.DWORD),
                                       wintypes.DWORD]
psapi.EnumProcessModulesEx.restype = wintypes.BOOL
psapi.GetModuleInformation.argtypes = [ctypes.c_void_p, ctypes.c_void_p,
                                       ctypes.POINTER(MODULEINFO), wintypes.DWORD]
psapi.GetModuleInformation.restype = wintypes.BOOL
psapi.GetModuleBaseNameW.argtypes = [ctypes.c_void_p, ctypes.c_void_p,
                                     wintypes.LPWSTR, wintypes.DWORD]
psapi.GetModuleBaseNameW.restype = wintypes.DWORD
psapi.GetModuleFileNameExW.argtypes = [ctypes.c_void_p, ctypes.c_void_p,
                                       wintypes.LPWSTR, wintypes.DWORD]
psapi.GetModuleFileNameExW.restype = wintypes.DWORD

ntdll.NtQuerySystemInformation.argtypes = [wintypes.ULONG, ctypes.c_void_p,
                                           wintypes.ULONG, ctypes.POINTER(wintypes.ULONG)]
ntdll.NtQuerySystemInformation.restype = ctypes.c_long


def list_processes() -> dict[int, str]:
    out: dict[int, str] = {}
    snap = k32.CreateToolhelp32Snapshot(0x00000002, 0)
    if snap in (None, 0, ctypes.c_void_p(-1).value):
        return out
    try:
        entry = PROCESSENTRY32W()
        entry.dwSize = ctypes.sizeof(entry)
        if k32.Process32FirstW(snap, ctypes.byref(entry)):
            while True:
                out[int(entry.th32ProcessID)] = entry.szExeFile
                if not k32.Process32NextW(snap, ctypes.byref(entry)):
                    break
    finally:
        k32.CloseHandle(snap)
    return out


class RemoteProcess:
    """Wrapper read-only (0x1010) com cache de paginas para leituras pequenas."""

    def __init__(self, pid: int):
        self.pid = pid
        self.handle = k32.OpenProcess(K_PROCESS_ACCESS, False, pid)
        if not self.handle:
            raise OSError(f"OpenProcess(pid={pid}, 0x1010) falhou: {err_text()}")
        self._pages: dict[int, bytes] = {}
        self.path = self._query_path()

    def _query_path(self) -> str:
        buf = ctypes.create_unicode_buffer(32768)
        size = wintypes.DWORD(len(buf))
        if k32.QueryFullProcessImageNameW(self.handle, 0, buf, ctypes.byref(size)):
            return buf.value
        return ""

    def close(self) -> None:
        if self.handle:
            k32.CloseHandle(self.handle)
            self.handle = None

    def read_small(self, addr: int, size: int) -> bytes | None:
        """Leitura com cache de paginas de 64 KiB (para IAT)."""
        out = bytearray()
        pos = addr
        remaining = size
        while remaining > 0:
            page_base = pos & ~0xFFF
            page_off = pos - page_base
            if page_base not in self._pages:
                chunk = self.read_raw(page_base, 0x1000)
                if chunk is None:
                    return None
                self._pages[page_base] = chunk
            page = self._pages[page_base]
            n = min(remaining, len(page) - page_off)
            if n <= 0:
                return None
            out += page[page_off:page_off + n]
            pos += n
            remaining -= n
        return bytes(out)

    def read_raw(self, addr: int, size: int) -> bytes | None:
        if size <= 0:
            return b""
        buf = ctypes.create_string_buffer(size)
        done = ctypes.c_size_t(0)
        ok = k32.ReadProcessMemory(self.handle, ctypes.c_void_p(addr), buf, size,
                                   ctypes.byref(done))
        if not ok or done.value != size:
            return None
        return buf.raw


# --------------------------------------------------------------------------
# 1. Modulos
# --------------------------------------------------------------------------

def enum_modules(proc: RemoteProcess) -> tuple[list[dict], str | None]:
    arr = (ctypes.c_void_p * 4096)()
    needed = wintypes.DWORD(0)
    ok = psapi.EnumProcessModulesEx(proc.handle, arr, ctypes.sizeof(arr),
                                    ctypes.byref(needed), 0x03)
    if not ok:
        return [], f"EnumProcessModulesEx falhou: {err_text()}"
    count = min(4096, needed.value // ctypes.sizeof(ctypes.c_void_p))
    mods: list[dict] = []
    for i in range(count):
        hmod = arr[i]
        if not hmod:
            continue
        info = MODULEINFO()
        if not psapi.GetModuleInformation(proc.handle, hmod, ctypes.byref(info),
                                          ctypes.sizeof(info)):
            continue
        name_buf = ctypes.create_unicode_buffer(512)
        path_buf = ctypes.create_unicode_buffer(32768)
        nlen = psapi.GetModuleBaseNameW(proc.handle, hmod, name_buf, 512)
        plen = psapi.GetModuleFileNameExW(proc.handle, hmod, path_buf, 32768)
        mods.append({
            "name": name_buf.value if nlen else "?",
            "path": path_buf.value if plen else "",
            "base": int(info.lpBaseOfDll or 0),
            "size": int(info.SizeOfImage),
        })
    mods.sort(key=lambda m: m["base"])
    return mods, None


def classify_module_root(path: str, game_root: str) -> str:
    norm = os.path.normcase(os.path.abspath(path)) if path else ""
    low = norm.lower()
    if not path:
        return "sem-caminho"
    if game_root and low.startswith(os.path.normcase(game_root).lower()):
        return "jogo"
    if "\\windows\\system32\\" in low or "\\windows\\syswow64\\" in low or "\\windows\\winsxs\\" in low:
        return "windows"
    if "\\steam" in low:
        return "steam"
    if "\\programdata\\microsoft\\windows defender\\" in low:
        return "defender"
    if "\\program files\\" in low or "\\program files (x86)\\" in low:
        return "program-files"
    if "\\appdata\\local\\microsoft\\windowsapps\\" in low or "\\windowsapps\\" in low:
        return "windows-apps"
    return "desconhecida"


# --------------------------------------------------------------------------
# 2. Paginas executaveis
# --------------------------------------------------------------------------

def attribute_code_region(proc: RemoteProcess, base: int, size: int,
                          modules: list[dict]) -> dict | None:
    """Atribui uma regiao privada executavel pelos saltos E9 que ela faz a modulos."""
    data = proc.read_raw(base, min(size, 1 << 20))
    if not data:
        return None
    bases = [m["base"] for m in modules]
    counts: dict[str, int] = {}
    for off in range(0, len(data) - 5):
        if data[off] != 0xE9:
            continue
        rel = struct.unpack_from("<i", data, off + 1)[0]
        tgt = base + off + 5 + rel
        idx = bisect.bisect_right(bases, tgt) - 1
        if idx >= 0 and tgt < modules[idx]["base"] + modules[idx]["size"]:
            name = modules[idx]["name"]
            counts[name] = counts.get(name, 0) + 1
    if not counts:
        return None
    ranked = sorted(counts.items(), key=lambda kv: -kv[1])
    top, n = ranked[0]
    if n < 3:
        return None
    return {"module": top, "count": n, "jumps": dict(ranked[:6])}


def scan_pages(proc: RemoteProcess, modules: list[dict]) -> dict:
    bases = [m["base"] for m in modules]
    exec_regions = []
    counts = {"committed_regions": 0, "exec_regions": 0, "exec_pages": 0}
    by_prot: dict[str, int] = {}
    by_type: dict[str, int] = {}
    anomalies = []
    address = 0
    limit = 0x800000000000
    mbi = MEMORY_BASIC_INFORMATION()
    size_mbi = ctypes.sizeof(mbi)
    while address < limit:
        got = k32.VirtualQueryEx(proc.handle, ctypes.c_void_p(address), ctypes.byref(mbi), size_mbi)
        if not got:
            break
        base = int(mbi.BaseAddress or 0)
        size = int(mbi.RegionSize)
        if size <= 0:
            break
        if mbi.State == MEM_COMMIT:
            counts["committed_regions"] += 1
            if is_exec_protect(mbi.Protect):
                kind = "IMAGE" if mbi.Type == MEM_IMAGE else ("MAPPED" if mbi.Type == MEM_MAPPED else "PRIVATE")
                pname = prot_name(mbi.Protect)
                pages = (size + 0xFFF) // 0x1000
                counts["exec_regions"] += 1
                counts["exec_pages"] += pages
                by_prot[pname] = by_prot.get(pname, 0) + pages
                by_type[kind] = by_type.get(kind, 0) + pages
                entry = {
                    "base": hex(base), "size": size, "protect": pname,
                    "type": kind, "pages": pages,
                }
                if kind == "IMAGE":
                    idx = bisect.bisect_right(bases, base) - 1
                    if idx >= 0 and base < modules[idx]["base"] + modules[idx]["size"]:
                        entry["module"] = modules[idx]["name"]
                    else:
                        anomalies.append({"kind": "image-exec-fora-de-modulo", **entry})
                else:
                    attr = attribute_code_region(proc, base, size, modules)
                    entry["atribuicao"] = attr
                    anomalies.append({"kind": f"exec-{kind.lower()}-fora-de-modulo", **entry})
                if (mbi.Protect & 0xFF) in (0x40, 0x80):
                    anomalies.append({"kind": "rwx", **entry})
                exec_regions.append(entry)
        address = base + size
    return {
        "counts": counts,
        "by_protect": by_prot,
        "by_type": by_type,
        "anomalies": anomalies,
        "exec_regions": exec_regions,
    }


# --------------------------------------------------------------------------
# 3. Integridade RX x disco (relocados) e 4. IAT
# --------------------------------------------------------------------------

def parse_pe(path: str):
    pe = pefile.PE(path, fast_load=True)
    pe.parse_data_directories(directories=[
        pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"],
        pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_EXPORT"],
        pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_BASERELOC"],
    ])
    return pe


def build_relocated_image(pe, raw: bytes, loaded_base: int) -> bytearray:
    opt = pe.OPTIONAL_HEADER
    size = int(opt.SizeOfImage)
    img = bytearray(size)
    hdr = min(int(opt.SizeOfHeaders), len(raw), size)
    img[:hdr] = raw[:hdr]
    for sec in pe.sections:
        va = int(sec.VirtualAddress)
        if va >= size:
            continue
        data = sec.get_data()
        n = min(len(data), size - va)
        if n:
            img[va:va + n] = data[:n]
    delta = (loaded_base - int(opt.ImageBase)) & 0xFFFFFFFFFFFFFFFF
    if delta:
        for block in getattr(pe, "DIRECTORY_ENTRY_BASERELOC", []):
            for ent in block.entries:
                t, rva = ent.type, ent.rva
                if t == 10 and rva + 8 <= size:
                    v = struct.unpack_from("<Q", img, rva)[0]
                    struct.pack_into("<Q", img, rva, (v + delta) & 0xFFFFFFFFFFFFFFFF)
                elif t == 3 and rva + 4 <= size:
                    v = struct.unpack_from("<I", img, rva)[0]
                    struct.pack_into("<I", img, rva, (v + (delta & 0xFFFFFFFF)) & 0xFFFFFFFF)
                elif t == 1 and rva + 2 <= size:
                    v = struct.unpack_from("<H", img, rva)[0]
                    struct.pack_into("<H", img, rva, (v + ((delta >> 16) & 0xFFFF)) & 0xFFFF)
                elif t == 2 and rva + 2 <= size:
                    v = struct.unpack_from("<H", img, rva)[0]
                    struct.pack_into("<H", img, rva, (v + (delta & 0xFFFF)) & 0xFFFF)
    return img


def check_integrity(proc: RemoteProcess, mod: dict, pe_cache: dict) -> dict:
    path = mod["path"]
    disk = pe_cache.get(path)
    if disk is None:
        if not path or not os.path.isfile(path):
            return {"module": mod["name"], "status": "sem-arquivo"}
        try:
            raw = Path(path).read_bytes()
            pe = parse_pe(path)
        except Exception as exc:  # noqa: BLE001
            return {"module": mod["name"], "status": f"erro-pe: {exc}"}
        disk = {"pe": pe, "raw": raw}
        pe_cache[path] = disk
    pe, raw = disk["pe"], disk["raw"]
    img = build_relocated_image(pe, raw, mod["base"])
    diff_total = 0
    first_diffs: list[dict] = []
    diff_offsets: list[int] = []
    sections_checked = 0
    read_errors = 0
    base = mod["base"]
    for sec in pe.sections:
        if not (int(sec.Characteristics) & 0x20000000):  # IMAGE_SCN_MEM_EXECUTE
            continue
        va = int(sec.VirtualAddress)
        vsize = int(sec.Misc_VirtualSize) or int(sec.SizeOfRawData)
        n = min(vsize, len(img) - va)
        if n <= 0:
            continue
        sections_checked += 1
        expected = bytes(img[va:va + n])
        for off in range(0, n, 1 << 20):
            chunk = min(1 << 20, n - off)
            mem = proc.read_raw(base + va + off, chunk)
            if mem is None:
                read_errors += 1
                continue
            exp = expected[off:off + chunk]
            if mem != exp:
                for i in range(chunk):
                    if mem[i] != exp[i]:
                        diff_total += 1
                        rva = va + off + i
                        if len(diff_offsets) < 4096:
                            diff_offsets.append(rva)
                        if len(first_diffs) < 12:
                            first_diffs.append({
                                "rva": hex(rva),
                                "mem": f"0x{mem[i]:02x}",
                                "disco": f"0x{exp[i]:02x}",
                            })
    status = "ok" if diff_total == 0 and read_errors == 0 else (
        "erro-leitura" if read_errors and diff_total == 0 else "divergente"
    )
    return {
        "module": mod["name"], "base": hex(base), "status": status,
        "sections": sections_checked, "diff_bytes": diff_total,
        "read_errors": read_errors, "first_diffs": first_diffs,
        "diff_offsets": diff_offsets,
    }


def _module_containing(addr: int | None, modules: list[dict]) -> dict | None:
    if not addr:
        return None
    bases = [m["base"] for m in modules]
    idx = bisect.bisect_right(bases, addr) - 1
    if idx >= 0 and addr < modules[idx]["base"] + modules[idx]["size"]:
        return modules[idx]
    return None


def _region_containing(addr: int | None, regions: list[dict]) -> dict | None:
    if not addr:
        return None
    for r in regions:
        if r["type"] == "IMAGE":
            continue
        base = int(r["base"], 16)
        if base <= addr < base + r["size"]:
            return r
    return None


def classify_integrity_diffs(proc: RemoteProcess, mod: dict, rec: dict,
                             modules: list[dict], exec_regions: list[dict]) -> dict:
    """Decodifica cada grupo de bytes divergentes como hook inline (E9/FF25)."""
    diffs = sorted(set(rec.get("diff_offsets", [])))
    groups: list[list[int]] = []
    for off in diffs:
        if not groups or off - groups[-1][-1] > 8:
            groups.append([off])
        else:
            groups[-1].append(off)
    hooks = []
    unknown = []
    for g in groups:
        rva = g[0]
        addr = mod["base"] + rva
        b = proc.read_raw(addr, 16) or b""
        target = None
        kind = "desconhecido"
        if len(b) >= 5 and b[0] == 0xE9:
            rel = struct.unpack_from("<i", b, 1)[0]
            target = addr + 5 + rel
            kind = "jmp-rel32"
        elif len(b) >= 6 and b[0] == 0xFF and b[1] == 0x25:
            disp = struct.unpack_from("<i", b, 2)[0]
            raw = proc.read_raw(addr + 6 + disp, 8)
            if raw:
                target = struct.unpack("<Q", raw)[0]
            kind = "jmp-rip-indireto"
        elif len(b) >= 7 and b[0] == 0x48 and b[1] == 0xFF and b[2] == 0x25:
            disp = struct.unpack_from("<i", b, 3)[0]
            raw = proc.read_raw(addr + 7 + disp, 8)
            if raw:
                target = struct.unpack("<Q", raw)[0]
            kind = "jmp-rip-indireto"
        tm = _module_containing(target, modules)
        if tm:
            hooks.append({"rva": hex(rva), "tipo": kind, "alvo": hex(target or 0),
                          "alvo_modulo": tm["name"]})
            continue
        reg = _region_containing(target, exec_regions)
        if reg is not None:
            attr = reg.get("atribuicao")
            hooks.append({
                "rva": hex(rva), "tipo": kind, "alvo": hex(target or 0),
                "alvo_regiao": reg["base"],
                "atribuicao": attr["module"] if attr else None,
            })
            continue
        unknown.append({
            "rva": hex(rva), "tipo": kind,
            "alvo": hex(target) if target else None,
            "bytes": b[:8].hex(),
        })
    return {"hooks": hooks, "unknown": unknown, "groups": len(groups)}


def build_exports(pe) -> set[int] | None:
    """RVAs de todas as funcoes exportadas, lendo a EAT direto (sem o limite do pefile)."""
    exp = getattr(pe, "DIRECTORY_ENTRY_EXPORT", None)
    if exp is None:
        return set()
    st = exp.struct
    n = int(st.NumberOfFunctions)
    if n <= 0 or int(st.AddressOfFunctions) == 0:
        return set()
    try:
        raw = pe.get_data(int(st.AddressOfFunctions), n * 4)
    except Exception:  # noqa: BLE001
        return None
    if len(raw) < n * 4:
        n = len(raw) // 4
    out: set[int] = set()
    dd = pe.OPTIONAL_HEADER.DATA_DIRECTORY[
        pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_EXPORT"]]
    dir_lo, dir_hi = int(dd.VirtualAddress), int(dd.VirtualAddress) + int(dd.Size)
    for i in range(n):
        rva = struct.unpack_from("<I", raw, i * 4)[0]
        if rva == 0:
            continue
        if dir_lo <= rva < dir_hi:
            continue  # forwarder: aponta para string, nao codigo deste modulo
        out.add(rva)
    return out


def check_iat(proc: RemoteProcess, modules: list[dict], pe_cache: dict) -> dict:
    bases = [m["base"] for m in modules]
    export_sets: dict[int, set[int] | None] = {}
    for m in modules:
        path = m["path"]
        data = pe_cache.get(path)
        if data and data.get("exports") is not None:
            export_sets[m["base"]] = data["exports"]
            continue
        if path and os.path.isfile(path):
            try:
                if data is None:
                    pe_cache[path] = {"pe": parse_pe(path), "raw": Path(path).read_bytes()}
                pe = pe_cache[path]["pe"]
                export_sets[m["base"]] = build_exports(pe)
                pe_cache[path]["exports"] = export_sets[m["base"]]
            except Exception:  # noqa: BLE001
                export_sets[m["base"]] = None
        else:
            export_sets[m["base"]] = None
    total = resolved = unbound = outside = not_export = read_err = 0
    modules_checked = 0
    anomalies: list[dict] = []
    for m in modules:
        path = m["path"]
        if not path or not os.path.isfile(path):
            continue
        try:
            if path not in pe_cache:
                pe_cache[path] = {"pe": parse_pe(path), "raw": Path(path).read_bytes()}
            pe = pe_cache[path]["pe"]
        except Exception:  # noqa: BLE001
            continue
        imports = getattr(pe, "DIRECTORY_ENTRY_IMPORT", None)
        if not imports:
            continue
        modules_checked += 1
        is_32 = (pe.FILE_HEADER.Machine == 0x14C)
        slotsize = 4 if is_32 else 8
        for desc in imports:
            dll = desc.dll.decode("latin1", "replace")
            pref_base = int(pe.OPTIONAL_HEADER.ImageBase)
            for imp in desc.imports:
                # pefile expoe imp.address como VA na base preferida do PE.
                slot_rva = int(imp.address) - pref_base
                raw_ptr = proc.read_small(m["base"] + slot_rva, slotsize)
                if raw_ptr is None:
                    read_err += 1
                    continue
                ptr = int.from_bytes(raw_ptr, "little")
                total += 1
                if ptr == 0:
                    unbound += 1
                    if len(anomalies) < 40:
                        anomalies.append({
                            "kind": "iat-zero", "module": m["name"],
                            "slot": hex(slot_rva),
                            "import": f"{dll}!{imp.name.decode('latin1','replace') if imp.name else imp.ordinal}",
                        })
                    continue
                idx = bisect.bisect_right(bases, ptr) - 1
                if idx < 0 or ptr >= modules[idx]["base"] + modules[idx]["size"]:
                    outside += 1
                    if len(anomalies) < 40:
                        anomalies.append({
                            "kind": "iat-fora-de-modulo", "module": m["name"],
                            "slot": hex(slot_rva),
                            "import": f"{dll}!{imp.name.decode('latin1','replace') if imp.name else imp.ordinal}",
                            "ptr": hex(ptr),
                        })
                    continue
                target = modules[idx]
                exps = export_sets.get(target["base"])
                rva = ptr - target["base"]
                if exps is None or rva not in exps:
                    not_export += 1
                    if len(anomalies) < 40:
                        anomalies.append({
                            "kind": "iat-sem-export", "module": m["name"],
                            "slot": hex(slot_rva),
                            "import": f"{dll}!{imp.name.decode('latin1','replace') if imp.name else imp.ordinal}",
                            "ptr": hex(ptr), "alvo": target["name"],
                            "alvo_rva": hex(rva),
                        })
                else:
                    resolved += 1
    return {
        "modules_checked": modules_checked, "total_slots": total,
        "resolved": resolved, "unbound": unbound, "outside_module": outside,
        "not_export": not_export, "read_errors": read_err,
        "anomalies": anomalies,
        "status": "ok" if (outside == 0 and not_export == 0 and unbound == 0 and read_err == 0) else "revisar",
    }


# --------------------------------------------------------------------------
# 5. Handles para cs2.exe
# --------------------------------------------------------------------------

def query_handles() -> list[tuple]:
    """Retorna lista (owner_pid, handle_value, granted_access, type_index, obj)."""
    size = 1 << 22
    for _ in range(8):
        buf = ctypes.create_string_buffer(size)
        ret_len = wintypes.ULONG(0)
        st = ntdll.NtQuerySystemInformation(64, buf, size, ctypes.byref(ret_len))
        st32 = st & 0xFFFFFFFF
        if st32 == 0:
            num, _reserved = struct.unpack_from("<QQ", buf, 0)
            out = []
            off = 16
            for _i in range(num):
                obj, pid, hval, acc, _bti, tidx, _attr, _res = struct.unpack_from(
                    "<QQQIHHII", buf, off)
                out.append((pid, hval, acc, tidx, obj))
                off += 40
            return out
        if st32 == 0xC0000004:  # STATUS_INFO_LENGTH_MISMATCH
            size = max(size * 2, int(ret_len.value) + 0x10000)
            continue
        raise OSError(f"NtQuerySystemInformation(64) falhou: NTSTATUS 0x{st32:08X}")
    raise OSError("NtQuerySystemInformation(64): buffer insuficiente")


def process_type_index(handles: list[tuple]) -> int | None:
    own_pid = os.getpid()
    h = k32.OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, False, own_pid)
    if not h:
        return None
    try:
        target = int(h)
        for pid, hval, _acc, tidx, _obj in handles:
            if pid == own_pid and hval == target:
                return tidx
        return None
    finally:
        k32.CloseHandle(h)


def scan_handles(proc: RemoteProcess, proc_name_map: dict[int, str]) -> dict:
    """Identifica handles para cs2.exe pelo ponteiro do objeto Process.

    O proprio handle read-only da auditoria (0x1010) aparece na tabela do
    sistema; o objeto Process apontado por ele e o alvo. Todos os handles do
    sistema com o mesmo Object sao handles para cs2.exe - sem duplicar handles
    de outros processos.
    """
    handles = query_handles()
    own_pid = os.getpid()
    self_hval = int(proc.handle) if proc.handle else 0
    cs2_obj = None
    ptype = None
    for pid, hval, _acc, tidx, obj in handles:
        if int(pid) == own_pid and int(hval) == self_hval:
            cs2_obj = int(obj)
            ptype = int(tidx)
            break
    result = {
        "cs2_pid": proc.pid,
        "total_system_handles": len(handles),
        "process_type_index": ptype,
        "object": hex(cs2_obj) if cs2_obj else None,
        "handles_to_cs2": [],
        "unresolved_process_handles": 0,
        "inaccessible_owners": [],
        "findings": [],
    }
    if cs2_obj is None:
        result["error"] = "handle read-only da auditoria nao encontrado na tabela do sistema"
        result["findings"].append({"kind": "handle-auditoria-nao-encontrado"})
        return result
    for pid, hval, acc, tidx, obj in handles:
        if int(obj) != cs2_obj:
            continue
        owner = proc_name_map.get(int(pid), f"pid-{int(pid)}")
        rec = {
            "owner_pid": int(pid), "owner": owner, "handle": f"0x{int(hval):X}",
            "access": f"0x{int(acc):X}", "access_text": access_text(int(acc)),
            "dangerous": bool(int(acc) & DANGEROUS_BITS),
            "safe_read_only": (int(acc) & ~SAFE_READ_BITS) == 0,
            "audit_self": int(pid) == own_pid,
        }
        result["handles_to_cs2"].append(rec)
        owner_low = owner.lower()
        is_product = owner_low.startswith("onz-")
        if rec["dangerous"]:
            if is_product or int(pid) == own_pid:
                result["findings"].append({"kind": "handle-perigoso-nosso", **rec})
            elif owner_low not in ALLOW_DANGEROUS_OWNERS:
                result["findings"].append({"kind": "handle-perigoso-terceiro", **rec})
        if owner_low == "onz-core.exe" and int(acc) != K_PROCESS_ACCESS:
            result["findings"].append({"kind": "core-acesso-diferente-de-0x1010", **rec})
        if int(pid) == own_pid and int(acc) != K_PROCESS_ACCESS:
            result["findings"].append({"kind": "auditoria-acesso-diferente-de-0x1010", **rec})
    result["handles_to_cs2"].sort(key=lambda h: (not h["audit_self"], h["owner"].lower()))
    return result


# --------------------------------------------------------------------------
# 6. Superficie estatica dos binarios + fonte
# --------------------------------------------------------------------------

def default_binaries() -> list[tuple[str, str]]:
    cand = []
    core = REPO_ROOT / "build" / "x64-release" / "bin" / "onz-core.exe"
    panel = REPO_ROOT / "build" / "x64-release" / "bin" / "onz-panel.exe"
    hub_candidates = [
        REPO_ROOT / "dist" / "stage" / "onz-hub.exe",
        REPO_ROOT / "hub" / "src-tauri" / "target" / "release" / "onz-hub.exe",
    ]
    for label, p in (("core", core), ("panel", panel)):
        if p.is_file():
            cand.append((label, str(p)))
    for p in hub_candidates:
        if p.is_file():
            cand.append(("hub", str(p)))
            break
    return cand


def extract_strings(data: bytes, min_len: int = 5) -> list[bytes]:
    return re.findall(rb"[\x20-\x7e]{%d,}" % min_len, data)


def static_audit_binary(label: str, path: Path, proc_names: set[str]) -> dict:
    data = path.read_bytes()
    pe = pefile.PE(data=data, fast_load=True)
    pe.parse_data_directories(directories=[
        pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"],
        pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT"],
    ])
    dlls: set[str] = set()
    funcs: set[str] = set()
    for desc in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []):
        dlls.add(desc.dll.decode("latin1", "replace").lower())
        for imp in desc.imports:
            if imp.name:
                funcs.add(imp.name.decode("latin1", "replace").lower())
    for desc in getattr(pe, "DIRECTORY_ENTRY_DELAY_IMPORT", []):
        dlls.add("delay:" + desc.dll.decode("latin1", "replace").lower())
        for imp in desc.imports:
            if imp.name:
                funcs.add(imp.name.decode("latin1", "replace").lower())
    forbidden = sorted(funcs & FORBIDDEN_APIS)
    net_dlls = sorted(d for d in dlls if d in NETWORK_DLLS)
    net_apis = sorted(funcs & NETWORK_APIS)

    strings = extract_strings(data)
    lowered = [s.lower() for s in strings]
    banned_hits = []
    for pat in BANNED_TERMS:
        rx = re.compile(pat.encode())
        for i, s in enumerate(lowered):
            if rx.search(s):
                ctx = regex_context(data, rx)
                banned_hits.append({"pattern": pat, "context": ctx[:120]})
                break
    legacy_hits = []
    for pat in LEGACY_NAMES:
        rx = re.compile(pat.encode())
        for s in lowered:
            if rx.search(s):
                legacy_hits.append({"pattern": pat, "context": regex_context(data, rx)[:120]})
                break
    telemetry_hits = []
    for pat in TELEMETRY_PATTERNS:
        rx = re.compile(pat.encode())
        if rx.search(data.lower()):
            telemetry_hits.append({"pattern": pat, "context": regex_context(data, rx)[:120]})

    urls = sorted({m.group(0).decode("latin1", "replace") for m in URL_RE.finditer(data)})
    real_urls = []
    other_urls = []
    for u in urls:
        if any(u.startswith(p) for p in ALLOWED_HUB_URL_PREFIXES):
            real_urls.append(u)
        elif label in ("core", "panel"):
            other_urls.append(u)
        else:
            # ruido de recursos embutidos (WebView/Tauri) ou URLs quebradas
            other_urls.append(u)
    allowed_url_only = []
    unknown_urls = []
    for u in other_urls:
        if label == "hub" and (
            u.startswith("https://www.") or u.startswith("http://www.") or
            u.startswith("http://.") or u.startswith("http://") or u.startswith("https://www.")
        ):
            allowed_url_only.append(u)
        else:
            unknown_urls.append(u)

    return {
        "label": label, "path": str(path), "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "imports_dlls": sorted(dlls),
        "imports_count": len(funcs),
        "forbidden_imports": forbidden,
        "network_dlls": net_dlls,
        "network_apis": net_apis,
        "urls": {
            "total": len(urls),
            "endpoints_conhecidas": sorted(set(real_urls)),
            "ruido_recursos": len(allowed_url_only),
            "desconhecidas": sorted(unknown_urls)[:10],
        },
        "banned_string_hits": banned_hits,
        "legacy_name_hits": legacy_hits,
        "telemetry_domain_hits": telemetry_hits,
    }


def regex_context(data: bytes, rx: re.Pattern) -> str:
    m = rx.search(data.lower())
    if not m:
        return ""
    s = max(0, m.start() - 32)
    e = min(len(data), m.end() + 32)
    raw = data[s:e]
    return re.sub(rb"[^\x20-\x7e]", b".", raw).decode("latin1")


def source_audit() -> dict:
    patterns = {
        "apis_proibidas": re.compile(
            r"\b(WriteProcessMemory|VirtualAllocEx|VirtualFreeEx|CreateRemoteThread(?:Ex)?|"
            r"SetWindowsHookEx[AW]?|SetWinEventHook|QueueUserAPC|SetThreadContext|"
            r"SuspendThread|ResumeThread|OpenThread|NtWriteVirtualMemory|NtCreateThreadEx|"
            r"PROCESS_VM_WRITE|PROCESS_VM_OPERATION)\b"),
        "telemetria": re.compile(
            r"(google-analytics|googletagmanager|sentry\.io|posthog|mixpanel|amplitude|"
            r"segment\.(?:io|com)|datadoghq|bugsnag|appcenter\.ms|opentelemetry|newrelic)",
            re.IGNORECASE),
        "nomes_legados": re.compile(r"(tomateucs2|tomate-core|tomate-panel|tomate-hub)", re.IGNORECASE),
    }
    roots = [REPO_ROOT / "src", REPO_ROOT / "hub" / "src-tauri" / "src", REPO_ROOT / "hub" / "ui"]
    hits: dict[str, list[dict]] = {k: [] for k in patterns}
    files = 0
    for root in roots:
        if not root.exists():
            continue
        for p in root.rglob("*"):
            if not p.is_file() or p.suffix.lower() not in {
                ".cpp", ".hpp", ".h", ".c", ".rs", ".js", ".html", ".css", ".json", ".toml"
            }:
                continue
            files += 1
            try:
                text = p.read_text(encoding="utf-8", errors="replace")
            except OSError:
                continue
            for name, rx in patterns.items():
                for i, line in enumerate(text.splitlines(), 1):
                    if rx.search(line):
                        hits[name].append({
                            "file": str(p.relative_to(REPO_ROOT)).replace("\\", "/"),
                            "line": i, "text": line.strip()[:160],
                        })
    api_hits = hits["apis_proibidas"]
    # PROCESS_VM_READ / QUERY_LIMITED sao o contrato permitido; nada proibido deve sobrar
    return {
        "files_scanned": files,
        "forbidden_api_hits": api_hits,
        "telemetry_hits": hits["telemetria"],
        "legacy_name_hits": hits["nomes_legados"],
        "status": "ok" if not (api_hits or hits["telemetria"] or hits["nomes_legados"]) else "revisar",
    }


# --------------------------------------------------------------------------
# 7. Telemetria em runtime (processos onz-* e conexoes)
# --------------------------------------------------------------------------

def runtime_net_check() -> dict:
    procs = list_processes()
    onz = {pid: name for pid, name in procs.items() if name.lower().startswith("onz-")}
    result = {"processos_onz": [{"pid": p, "name": n} for p, n in sorted(onz.items())],
              "conexoes": [], "status": "ok"}
    if not onz:
        result["nota"] = "nenhum processo onz-* em execucao"
        return result
    try:
        out = subprocess.run(["netstat", "-ano"], capture_output=True, text=True, timeout=15,
                             errors="replace").stdout
    except Exception as exc:  # noqa: BLE001
        result["nota"] = f"netstat indisponivel: {exc}"
        return result
    for line in out.splitlines():
        parts = line.split()
        if len(parts) < 4:
            continue
        try:
            pid = int(parts[-1])
        except ValueError:
            continue
        if pid not in onz:
            continue
        proto, local, remote = parts[0], parts[1], parts[2]
        result["conexoes"].append({
            "pid": pid, "name": onz[pid], "proto": proto, "local": local, "remote": remote,
        })
    # Qualquer conexao de escuta/estabelecida de onz-core/panel e suspeita; hub so deveria
    # conectar quando o usuario manda checar update/feed.
    core_like = [c for c in result["conexoes"]
                 if c["name"].lower() in ("onz-core.exe", "onz-panel.exe")]
    if core_like:
        result["status"] = "revisar"
        result["core_conexoes"] = core_like
    return result


# --------------------------------------------------------------------------
# Relatorio
# --------------------------------------------------------------------------

def main() -> int:
    ap = argparse.ArgumentParser(description="ONZ S2.4 hardening audit (read-only)")
    ap.add_argument("--pid", default="auto", help="pid do cs2.exe ou 'auto'")
    ap.add_argument("--json", default="", help="grava relatorio JSON")
    ap.add_argument("--static-only", action="store_true", help="nao abre cs2.exe")
    ap.add_argument("--skip-integrity", action="store_true", help="pula integridade RX")
    ap.add_argument("--skip-iat", action="store_true", help="pula IAT")
    ap.add_argument("--skip-handles", action="store_true", help="pula handles")
    ap.add_argument("--no-net", action="store_true", help="pula telemetria runtime")
    ap.add_argument("--compare", default="", help="JSON de baseline para comparar snapshots")
    args = ap.parse_args()

    report: dict = {
        "tool": "tools/hardening_audit.py",
        "timestamp": time.strftime("%Y-%m-%dT%H:%M:%S"),
        "contract": {"open_process_access": "0x1010 (PROCESS_VM_READ|PROCESS_QUERY_LIMITED_INFORMATION)"},
        "verdict": "clean",
        "findings": [],
    }
    t0 = time.time()

    # 1) estatico
    print("== 1. superficie estatica ==")
    bin_report = []
    for label, bpath in default_binaries():
        p = Path(bpath)
        r = static_audit_binary(label, p, set())
        bin_report.append(r)
        print(f"  {label:5} {p.name:14} {r['size']:>9} B  sha256 {r['sha256'][:16]}...")
        print(f"        imports proibidos: {r['forbidden_imports'] or 'nenhum'}")
        print(f"        rede: dlls={r['network_dlls'] or 'nenhuma'} apis={r['network_apis'] or 'nenhuma'}")
        print(f"        urls: total={r['urls']['total']} conhecidas={len(r['urls']['endpoints_conhecidas'])} "
              f"ruido={r['urls']['ruido_recursos']} desconhecidas={len(r['urls']['desconhecidas'])}")
        if r["forbidden_imports"]:
            report["findings"].append({"kind": "import-proibido", "bin": label, "itens": r["forbidden_imports"]})
        if label in ("core", "panel") and (r["network_dlls"] or r["network_apis"]):
            report["findings"].append({"kind": "rede-core-panel", "bin": label})
        if r["banned_string_hits"]:
            report["findings"].append({"kind": "string-banida", "bin": label, "itens": r["banned_string_hits"]})
        if r["telemetry_domain_hits"]:
            report["findings"].append({"kind": "dominio-telemetria", "bin": label, "itens": r["telemetry_domain_hits"]})
        if label in ("core", "panel") and r["urls"]["total"]:
            report["findings"].append({"kind": "url-em-core-panel", "bin": label, "itens": r["urls"]})
        if r["legacy_name_hits"]:
            report["findings"].append({"kind": "nome-legado", "bin": label, "itens": r["legacy_name_hits"]})
    report["binaries"] = bin_report

    src = source_audit()
    report["source_audit"] = src
    print(f"  fonte: {src['files_scanned']} arquivos; APIs proibidas={len(src['forbidden_api_hits'])} "
          f"telemetria={len(src['telemetry_hits'])} nomes legados={len(src['legacy_name_hits'])}")
    if src["status"] != "ok":
        report["findings"].append({"kind": "fonte-revisar", **src})

    # 2) runtime
    proc_info = None
    if not args.static_only:
        procs = list_processes()
        if args.pid == "auto":
            pids = [pid for pid, name in procs.items() if name.lower() == "cs2.exe"]
            if not pids:
                print("ERRO: cs2.exe nao encontrado; use --static-only ou --pid <pid>", file=sys.stderr)
                report["findings"].append({"kind": "cs2-ausente"})
                _finish(report, args, t0)
                return 1
            pid = pids[0]
        else:
            pid = int(args.pid)
        try:
            proc = RemoteProcess(pid)
        except OSError as exc:
            print(f"ERRO: {exc}", file=sys.stderr)
            report["findings"].append({"kind": "open-process-falhou", "detail": str(exc)})
            _finish(report, args, t0)
            return 1
        try:
            proc_info = {"pid": pid, "path": proc.path}
            report["process"] = proc_info
            print(f"== 2. cs2.exe pid={pid} ({proc.path}) ==")

            modules, mod_err = enum_modules(proc)
            game_root = ""
            if proc.path:
                exe = Path(proc.path)
                if len(exe.parents) >= 3:
                    game_root = str(exe.parents[2])
            roots: dict[str, int] = {}
            suspicious_mods = []
            our_mods = []
            for m in modules:
                root = classify_module_root(m["path"], game_root)
                roots[root] = roots.get(root, 0) + 1
                low = (m["name"] + "|" + m["path"]).lower()
                if "onz-" in m["name"].lower() or "\\cs2\\build" in low or "\\downloads\\cs2\\" in low:
                    our_mods.append(m)
                if root == "desconhecida":
                    suspicious_mods.append(m)
            report["modules"] = {
                "count": len(modules), "error": mod_err, "by_root": roots,
                "our_modules": our_mods, "unknown_root": suspicious_mods,
                "list": [{"name": m["name"], "base": hex(m["base"]), "size": m["size"],
                          "root": classify_module_root(m["path"], game_root)}
                         for m in modules],
            }
            print(f"  modulos: {len(modules)} ({roots})")
            print(f"  modulos onz-*: {len(our_mods)}; raiz desconhecida: {len(suspicious_mods)}")
            if our_mods:
                report["findings"].append({"kind": "modulo-nosso-carregado", "modulos": our_mods})
            if suspicious_mods:
                report["findings"].append({"kind": "modulo-raiz-desconhecida", "modulos": suspicious_mods})

            pages = scan_pages(proc, modules)
            report["pages"] = pages
            print(f"== 3. paginas executaveis ==")
            print(f"  regioes={pages['counts']['exec_regions']} paginas={pages['counts']['exec_pages']} "
                  f"por tipo={pages['by_type']} prot={pages['by_protect']}")
            print(f"  anomalias: {len(pages['anomalies'])}")
            unexplained_regions = []
            for a in pages["anomalies"]:
                attr = a.get("atribuicao")
                attr_txt = ""
                if attr:
                    attr_txt = f" [atribuida: {attr['module']} x{attr['count']}]"
                print(f"    - {a['kind']}: {a['base']} {a['size']} {a['protect']} "
                      f"{a.get('module','')}{attr_txt}")
                if a["kind"] == "exec-private-fora-de-modulo" and not attr:
                    unexplained_regions.append(a)
            # Regioes privadas executaveis existentes no cs2 sem atribuicao a modulo
            # (trampolins/guards de terceiros) ficam registradas para comparacao de
            # baseline; nao sao artefato nosso (ONZ nao aloca memoria no alvo).
            if unexplained_regions:
                report["unattributed_exec_regions"] = unexplained_regions[:50]
            # RWX de terceiros (ex.: overlay Steam/Defender) e atribuido quando possivel;
            # RWX sem atribuicao e achado.
            rwx_unexplained = []
            for a in pages["anomalies"]:
                if a["kind"] != "rwx":
                    continue
                attr = a.get("atribuicao")
                if not attr:
                    rwx_unexplained.append({"kind": "rwx", **a})
            if rwx_unexplained:
                report["findings"].append({"kind": "pagina-rwx", "itens": rwx_unexplained[:20]})

            pe_cache: dict = {}
            if not args.skip_integrity:
                print("== 4. integridade RX x disco ==")
                integ = []
                known_hooks: list[dict] = []
                unknown_hooks: list[dict] = []
                for m in modules:
                    if not m["path"]:
                        continue
                    r = check_integrity(proc, m, pe_cache)
                    if r["status"] != "ok":
                        cls = classify_integrity_diffs(proc, m, r, modules, pages["exec_regions"])
                        r.pop("diff_offsets", None)
                        r["classificacao"] = cls
                        integ.append(r)
                        for hk in cls["hooks"]:
                            known_hooks.append({"module": m["name"], **hk})
                        for uk in cls["unknown"]:
                            unknown_hooks.append({"module": m["name"], **uk})
                report["integrity"] = {
                    "modules_checked": len([m for m in modules if m["path"]]),
                    "divergences": integ,
                    "known_hooks": known_hooks,
                    "unknown_hooks": unknown_hooks,
                }
                print(f"  modulos verificados: {report['integrity']['modules_checked']}; "
                      f"divergentes: {len(integ)}; hooks inline conhecidos: {len(known_hooks)}; "
                      f"desconhecidos: {len(unknown_hooks)}")
                targets: dict[str, int] = {}
                for hk in known_hooks:
                    tgt = hk.get("alvo_modulo") or ("regiao:" + str(hk.get("atribuicao")))
                    targets[tgt] = targets.get(tgt, 0) + 1
                print(f"  destinos dos hooks inline: {targets}")
                for r in integ[:20]:
                    cls = r.get("classificacao", {})
                    print(f"    - {r['module']}: {r['status']} diffs={r.get('diff_bytes')} "
                          f"grupos={cls.get('groups')} hooks={len(cls.get('hooks', []))} "
                          f"desconhecidos={len(cls.get('unknown', []))}")
                if unknown_hooks:
                    report["findings"].append({
                        "kind": "rx-divergente-nao-classificado",
                        "modulos": sorted({u["module"] for u in unknown_hooks}),
                        "detalhe": unknown_hooks[:30],
                    })

            if not args.skip_iat:
                print("== 5. IAT ==")
                iat = check_iat(proc, modules, pe_cache)
                report["iat"] = iat
                print(f"  modulos={iat['modules_checked']} slots={iat['total_slots']} "
                      f"resolvidos={iat['resolved']} zero={iat['unbound']} fora_modulo={iat['outside_module']} "
                      f"sem_export={iat['not_export']} erro_leitura={iat['read_errors']}")
                for a in iat["anomalies"][:8]:
                    print(f"    - {a}")
                if iat["status"] != "ok":
                    report["findings"].append({"kind": "iat-revisar", **{k: iat[k] for k in
                                              ("total_slots", "unbound", "outside_module", "not_export",
                                               "read_errors")}, "amostra": iat["anomalies"][:20]})

            if not args.skip_handles:
                print("== 6. handles para cs2.exe ==")
                hs = scan_handles(proc, procs)
                report["handles"] = hs
                print(f"  handles encontrados: {len(hs['handles_to_cs2'])}; "
                      f"nao resolvidos: {hs['unresolved_process_handles']} "
                      f"({len(hs['inaccessible_owners'])} donos inacessiveis)")
                for h in hs["handles_to_cs2"]:
                    print(f"    {h['owner']:15} pid={h['owner_pid']:5} {h['access']} "
                          f"[{h['access_text']}] {'PERIGO' if h['dangerous'] else 'ok'}"
                          f"{' (auditoria)' if h['audit_self'] else ''}")
                for f in hs["findings"]:
                    print(f"    ! {f['kind']}: {f.get('owner')} {f.get('access')}")
                if hs["findings"]:
                    report["findings"].append({"kind": "handles-revisar", "itens": hs["findings"]})
        finally:
            proc.close()

    if not args.no_net:
        print("== 7. telemetria runtime ==")
        net = runtime_net_check()
        report["runtime_net"] = net
        print(f"  processos onz-*: {len(net['processos_onz'])}; conexoes: {len(net['conexoes'])}")
        for c in net["conexoes"][:10]:
            print(f"    {c['name']} pid={c['pid']} {c['proto']} {c['local']} -> {c['remote']}")
        if net["status"] != "ok":
            report["findings"].append({"kind": "telemetria-runtime", "itens": net.get("core_conexoes", [])})

    report["snapshot"] = build_snapshot(report)
    if args.compare:
        try:
            base_report = json.loads(Path(args.compare).read_text(encoding="utf-8"))
            base_snap = base_report.get("snapshot")
            if not base_snap:
                raise ValueError("baseline sem snapshot")
            comp = compare_snapshots(base_snap, report["snapshot"])
            report["comparison"] = comp
            print("== 8. comparacao com baseline ==")
            print(f"  baseline: {args.compare}")
            print(f"  modulos +{len(comp['modules_added'])} -{len(comp['modules_removed'])}; "
                  f"regioes exec +{len(comp['exec_regions_added'])} -{len(comp['exec_regions_removed'])}")
            print(f"  integridade: {'igual' if comp['integrity_same'] else 'MUDOU'}; "
                  f"IAT: {'igual' if comp['iat_same'] else 'MUDOU'}")
            print(f"  handles novos: {len(comp['handles_added'])}; removidos: {len(comp['handles_removed'])}")
            for h in comp["handles_added"]:
                print(f"    + {h['owner']} pid={h['owner_pid']} {h['access']} [{h['access_text']}]")
            if comp["findings"]:
                report["findings"].append({"kind": "comparacao-baseline", "itens": comp["findings"]})
        except Exception as exc:  # noqa: BLE001
            report["findings"].append({"kind": "compare-falhou", "detail": str(exc)})

    report["verdict"] = "clean" if not report["findings"] else "findings"
    _finish(report, args, t0)
    return 0 if report["verdict"] == "clean" else 1


def build_snapshot(report: dict) -> dict:
    snap: dict = {}
    mods = report.get("modules", {})
    snap["modules"] = sorted(
        f"{m['name'].lower()}|{m['base']}|{m['size']}" for m in mods.get("list", [])
    )
    pages = report.get("pages", {})
    snap["exec_regions"] = sorted(
        f"{r['base']}|{r['size']}|{r['protect']}|{r['type']}"
        for r in pages.get("exec_regions", [])
    )
    integ = report.get("integrity", {})
    snap["integrity"] = {
        "modules_checked": integ.get("modules_checked"),
        "divergent": sorted(
            f"{d['module']}|{d['status']}|{d.get('diff_bytes')}"
            for d in integ.get("divergences", [])
        ),
        "unknown_hooks": len(integ.get("unknown_hooks", [])),
    }
    iat = report.get("iat", {})
    snap["iat"] = {k: iat.get(k) for k in (
        "modules_checked", "total_slots", "resolved", "unbound",
        "outside_module", "not_export", "read_errors",
    )} if iat else {}
    hs = report.get("handles", {}).get("handles_to_cs2", [])
    snap["handles"] = sorted(
        ({"owner": h["owner"], "owner_pid": h["owner_pid"], "access": h["access"],
          "access_text": h["access_text"], "dangerous": h["dangerous"]}
         for h in hs if not h.get("audit_self")),
        key=lambda h: (h["owner"].lower(), h["access"]),
    )
    return snap


def compare_snapshots(base: dict, cur: dict) -> dict:
    out: dict = {
        "modules_added": sorted(set(cur.get("modules", [])) - set(base.get("modules", []))),
        "modules_removed": sorted(set(base.get("modules", [])) - set(cur.get("modules", []))),
        "exec_regions_added": sorted(set(cur.get("exec_regions", [])) - set(base.get("exec_regions", []))),
        "exec_regions_removed": sorted(set(base.get("exec_regions", [])) - set(cur.get("exec_regions", []))),
        "integrity_same": base.get("integrity") == cur.get("integrity"),
        "iat_same": base.get("iat") == cur.get("iat"),
        "findings": [],
    }
    def hkey(h):
        return (h["owner"].lower(), h["owner_pid"], h["access"])
    base_h = {hkey(h): h for h in base.get("handles", [])}
    cur_h = {hkey(h): h for h in cur.get("handles", [])}
    added = [cur_h[k] for k in cur_h if k not in base_h]
    removed = [base_h[k] for k in base_h if k not in cur_h]
    out["handles_added"] = sorted(added, key=lambda h: (h["owner"].lower(), h["access"]))
    out["handles_removed"] = sorted(removed, key=lambda h: (h["owner"].lower(), h["access"]))
    if out["modules_added"] or out["modules_removed"]:
        out["findings"].append({"kind": "modulos-mudaram",
                                "added": out["modules_added"], "removed": out["modules_removed"]})
    if out["exec_regions_added"] or out["exec_regions_removed"]:
        out["findings"].append({"kind": "regioes-exec-mudaram",
                                "added": out["exec_regions_added"][:20],
                                "removed": out["exec_regions_removed"][:20]})
    if not out["integrity_same"]:
        out["findings"].append({"kind": "integridade-mudou",
                                "base": base.get("integrity"), "atual": cur.get("integrity")})
    if not out["iat_same"]:
        out["findings"].append({"kind": "iat-mudou",
                                "base": base.get("iat"), "atual": cur.get("iat")})
    for h in added:
        owner = h["owner"].lower()
        is_product = owner.startswith("onz-")
        if not is_product:
            out["findings"].append({"kind": "handle-novo-de-terceiro", **h})
        elif h.get("dangerous"):
            out["findings"].append({"kind": "handle-novo-perigoso", **h})
    return out


def _finish(report: dict, args, t0: float) -> None:
    report["elapsed_s"] = round(time.time() - t0, 2)
    print(f"\n== VEREDITO: {report['verdict']} em {report['elapsed_s']}s ==")
    for f in report["findings"]:
        print(f"  ! {f.get('kind')} {json.dumps({k: v for k, v in f.items() if k != 'kind'}, ensure_ascii=False, default=str)[:300]}")
    if args.json:
        outp = Path(args.json)
        outp.parent.mkdir(parents=True, exist_ok=True)
        outp.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
        print(f"  relatorio JSON: {outp}")


if __name__ == "__main__":
    sys.exit(main())
