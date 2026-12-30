"""Harness EXTERNO de validacao offline do onz-core (fora do produto).

O que faz:
- roda `onz-core --run --duration N` com o config resolvido normal;
- modo `single` (default): no primeiro `travado` de cada engajamento dispara
  1 clique do harness (mira/espingarda sem automacao de tiro);
- modo `burst`: no primeiro `travado` segura o botao esquerdo por --burst-ms
  (rajada para exercitar RCS/recuo) e mede cada queda de HP do bot;
- modo `trigger`: o harness NAO clica; o triggerbot do core dispara e cada
  linha `trigger ...... disparo` e resolvida em hit/miss lendo HP/lifeState;
- mede dano/kill lendo HP/lifeState do bot via ReadProcessMemory (read-only);
- quando nao ha engajamento, gira o mouse em passos pequenos ate o core achar
  o proximo inimigo (simula o jogador procurando alvo);
- respawn guard de 6s por indice no cs2_aim (bot recem-respawnado fica
  invulneravel por alguns segundos).

Uso:
  python tools/validate_offline.py 30 [--config caminho.json] [--out saida.json]
                                      [--exe caminho.exe] [--no-scan]
                                      [--mode single|burst|trigger]
                                      [--burst-ms 900] [--fire-delay-ms N]

O JSON de saida tem `mode`, `shots` (evidencia de hit/dano/kill) e as ultimas
linhas do log do core; os stats oficiais da sessao ficam em
stats/last-session.json.
"""
import ctypes
import json
import queue
import re
import subprocess
import sys
import tempfile
import threading
import time
from ctypes import wintypes
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXE = ROOT / "build" / "x64-release" / "bin" / "onz-core.exe"


def _latest_offsets():
    builds = ROOT / "offsets" / "builds"
    candidates = []
    for p in builds.glob("*/offsets.json"):
        try:
            candidates.append((int(p.parent.name), p))
        except ValueError:
            continue
    if not candidates:
        raise SystemExit("offsets.json nao encontrado em offsets/builds/*/")
    return max(candidates, key=lambda x: x[0])[1]


OFFSETS = json.loads(_latest_offsets().read_text(encoding="utf-8"))
FIELDS = OFFSETS["fields"]
GLOBALS = OFFSETS["globals"]


def foff(name):
    if name not in FIELDS and name == "C_BaseEntity.m_iTeamNum":
        name = "C_BaseEntity.m_teamNum"
    return int(FIELDS[name]["offset"])


def goff(name):
    return int(GLOBALS[name]["offset"])


# Layout confirmado na 27459479 (entities.cpp).
CHUNK_ARRAY_OFF = 0x10
IDENTITY_STRIDE = 0x70

k32 = ctypes.WinDLL("kernel32", use_last_error=True)
k32.OpenProcess.restype = wintypes.HANDLE
k32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
k32.ReadProcessMemory.restype = wintypes.BOOL
k32.ReadProcessMemory.argtypes = [
    wintypes.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)
]
u32 = ctypes.WinDLL("user32", use_last_error=True)
u32.SendInput.restype = wintypes.UINT
u32.SendInput.argtypes = [wintypes.UINT, ctypes.c_void_p, ctypes.c_int]
u32.GetForegroundWindow.restype = wintypes.HWND
u32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]


class MOUSEINPUT(ctypes.Structure):
    _fields_ = [
        ("dx", wintypes.LONG), ("dy", wintypes.LONG), ("mouseData", wintypes.DWORD),
        ("dwFlags", wintypes.DWORD), ("time", wintypes.DWORD), ("dwExtraInfo", ctypes.c_void_p),
    ]


class INPUT_UNION(ctypes.Union):
    _fields_ = [("mi", MOUSEINPUT)]


class INPUT(ctypes.Structure):
    _fields_ = [("type", wintypes.DWORD), ("u", INPUT_UNION)]


def send_mouse(flags, dx=0, dy=0):
    inp = INPUT()
    inp.type = 0
    inp.u.mi.dx = dx
    inp.u.mi.dy = dy
    inp.u.mi.dwFlags = flags
    return u32.SendInput(1, ctypes.byref(inp), ctypes.sizeof(INPUT)) == 1


def foreground_pid():
    h = u32.GetForegroundWindow()
    pid = wintypes.DWORD(0)
    u32.GetWindowThreadProcessId(h, ctypes.byref(pid))
    return pid.value


def focus_pid(target):
    wins = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def cb(hwnd, _lp):
        p = wintypes.DWORD(0)
        u32.GetWindowThreadProcessId(hwnd, ctypes.byref(p))
        if p.value == target and u32.IsWindowVisible(hwnd):
            wins.append(hwnd)
        return True

    u32.EnumWindows(cb, 0)
    if wins:
        u32.ShowWindow(wins[0], 9)
        u32.SetForegroundWindow(wins[0])
        time.sleep(0.3)
    return foreground_pid() == target


class Mem:
    def __init__(self, pid):
        self.h = k32.OpenProcess(0x1010, False, pid)  # read-only
        if not self.h:
            raise RuntimeError("OpenProcess falhou: %d" % ctypes.get_last_error())

    def read(self, addr, n):
        if not addr:
            return None
        buf = ctypes.create_string_buffer(n)
        got = ctypes.c_size_t()
        ok = k32.ReadProcessMemory(self.h, ctypes.c_void_p(addr), buf, n, ctypes.byref(got))
        if not ok or got.value != n:
            return None
        return buf.raw

    def ptr(self, addr):
        b = self.read(addr, 8)
        return int.from_bytes(b, "little") if b else None

    def i32(self, addr):
        b = self.read(addr, 4)
        return int.from_bytes(b, "little", signed=True) if b else None

    def u8(self, addr):
        b = self.read(addr, 1)
        return b[0] if b else None


def plausible(p):
    return p is not None and 0x100000000 <= p <= 0x7FF000000000


def resolve_entity(mem, client, idx):
    sysp = mem.ptr(client + goff("dwEntityList"))
    if not plausible(sysp):
        return None
    chunk = mem.ptr(sysp + CHUNK_ARRAY_OFF + (idx >> 9) * 8)
    if not plausible(chunk):
        return None
    ent = mem.ptr(chunk + (idx & 511) * IDENTITY_STRIDE)
    return ent if plausible(ent) else None


def read_bot(mem, client, idx):
    """(pawn, hp, life_state, team)"""
    pawn = resolve_entity(mem, client, idx)
    if not pawn:
        return None, 0, 0, 0
    hp = mem.i32(pawn + foff("C_BaseEntity.m_iHealth"))
    life = mem.u8(pawn + foff("C_BaseEntity.m_lifeState"))
    team = mem.u8(pawn + foff("C_BaseEntity.m_iTeamNum"))
    return pawn, (hp if hp is not None else 0), (life if life is not None else 0), (team or 0)


RE_ATTACH = re.compile(r"attach \.+ ok\s+pid (\d+)")
RE_MODULES = re.compile(r"modules \.+ client\.dll base (0x[0-9A-Fa-f]+)")
RE_ENGAJA = re.compile(
    r"engaja \.+ alvo idx=(\d+) (.+?)(?:\[[A-Za-z?]+\])? hp=(\d+) fov=([\d.]+)deg dist=([\d.]+)m "
    r"arma=(\w+) reacao=([\d.]+)ms miss=(\S+)"
)
RE_TRAVADO = re.compile(
    r"travado \.+ alvo idx=(\d+) reacao=([\d.]+)ms aquisicao=([\d.]+)ms erro_final=([\d.]+)deg "
    r"passos=([\d.]+)deg miss=(\S+)"
)
RE_FIM = re.compile(r"^fim \.+")
RE_TRIGGER = re.compile(
    r"trigger \.+ disparo alvo idx=(\d+) dist=([\d.]+)m hitchance=([\d.]+) arma=(\w+)"
)


def main():
    argv = sys.argv[1:]
    duration = "20"
    if argv and not argv[0].startswith("--"):
        duration = argv.pop(0)
    exe = EXE
    out_path = Path(tempfile.gettempdir()) / "onz-bench-last.json"
    delay_ms = 0.0
    scan_enabled = True
    mode = "single"
    burst_ms = 900.0
    focus_target = None
    passthrough = []
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--exe" and i + 1 < len(argv):
            exe = Path(argv[i + 1])
            i += 2
        elif a == "--out" and i + 1 < len(argv):
            out_path = Path(argv[i + 1])
            i += 2
        elif a == "--focus-pid" and i + 1 < len(argv):
            focus_target = int(argv[i + 1])
            i += 2
        elif a == "--fire-delay-ms" and i + 1 < len(argv):
            delay_ms = float(argv[i + 1])
            i += 2
        elif a == "--mode" and i + 1 < len(argv):
            mode = argv[i + 1].strip().lower()
            i += 2
        elif a == "--burst-ms" and i + 1 < len(argv):
            burst_ms = float(argv[i + 1])
            i += 2
        elif a == "--no-scan":
            scan_enabled = False
            i += 1
        else:
            passthrough.append(a)
            i += 1
    if mode not in ("single", "burst", "trigger"):
        raise SystemExit("modo invalido: %s (use single|burst|trigger)" % mode)
    if not exe.exists():
        raise SystemExit("onz-core nao encontrado: %s (rode o build antes)" % exe)

    scan_step = 35           # counts (~0.96 deg)
    scan_interval = 0.025    # s
    scan_pause_after_end = 0.35  # s

    cmd = [str(exe), "--run", "--duration", str(duration)] + passthrough
    print("BENCH cmd:", " ".join(cmd), flush=True)
    if focus_target:
        print("BENCH focus:", focus_target, "ok" if focus_pid(focus_target) else "falhou", flush=True)
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                            encoding="utf-8", errors="replace", bufsize=1)
    q = queue.Queue()

    def reader():
        for raw in proc.stdout:
            q.put(raw.rstrip("\r\n"))
        q.put(None)

    th = threading.Thread(target=reader, daemon=True)
    th.start()

    pid = None
    client = None
    mem = None
    eng_active = False
    eng_seq = 0
    cur = None
    shots = []
    lines = []
    pending_triggers = []
    t0 = time.monotonic()
    last_event = t0
    last_end = t0 - 10.0
    scan_sends = 0
    scan_fg_fail = 0
    killed_at = {}       # entity -> monotonic time of last kill
    # cs2_aim respawna bots e da invulnerabilidade de spawn por alguns segundos;
    # 9 s cobre respawn + protecao (um tiro aos 7.25 s pos-kill deu hp 100->100).
    respawn_guard = 9.0

    def wait_respawn_guard(idx):
        if idx in killed_at:
            wait_s = killed_at[idx] + respawn_guard - time.monotonic()
            if wait_s > 0:
                print("  (guard respawn idx=%d: aguardando %.2fs)" % (idx, wait_s), flush=True)
                time.sleep(wait_s)

    def fire_single():
        nonlocal last_event
        idx = cur["entity"]
        team_b = cur.get("team", 0)
        acquire_ms = cur["acquire_ms"]
        final_error = cur["final_error_deg"]
        wait_respawn_guard(idx)
        if mem is None or (pid is not None and foreground_pid() != pid):
            return
        pawn_b, hp_b, life_b, team_now = read_bot(mem, client, idx)
        if team_now:
            team_b = team_now
        if pawn_b is None or life_b != 0 or hp_b <= 0:
            return
        t_click = time.monotonic() - t0
        send_mouse(0x0002)  # LEFTDOWN
        time.sleep(0.015)
        send_mouse(0x0004)  # LEFTUP
        time.sleep(0.16)
        pawn_a, hp_a, life_a, _ = read_bot(mem, client, idx)
        same = (pawn_b == pawn_a) and pawn_a is not None
        dead = (not same) or life_a != 0 or hp_a <= 0
        hp_a_eff = 0 if dead else hp_a
        hit = dead or (same and hp_a < hp_b)
        dmg = (hp_b - hp_a_eff) if hit else 0
        shot = {
            "entity": idx, "name": cur["name"], "team": team_b, "weapon": cur["weapon"],
            "miss_pred": cur["miss_pred"], "source": "harness",
            "shot_in_engagement": 1, "hp_before": hp_b, "hp_after": hp_a_eff, "life_after": life_a,
            "dead": dead, "hit": hit, "dmg": dmg, "headshot_kill": dead and dmg >= 70,
            "t": round(t_click, 3),
            "acquire_ms": acquire_ms, "final_error_deg": final_error,
            "miss_core": cur["miss_pred"],
        }
        shots.append(shot)
        print("SHOT #%d [%6.2fs] eng=%d/1 idx=%d %s arma=%s miss_pred=%s hp %d->%d dead=%s hit=%s dmg=%d headkill=%s (acquire=%.0fms err=%.2f)" % (
            len(shots), t_click, eng_seq, idx, cur["name"], cur["weapon"], cur["miss_pred"],
            hp_b, hp_a_eff, dead, hit, dmg, shot["headshot_kill"], acquire_ms, final_error), flush=True)
        last_event = time.monotonic()
        if dead:
            killed_at[idx] = time.monotonic()
        else:
            time.sleep(0.20)
            send_mouse(0x0001, 1800, 0)
            time.sleep(0.05)

    def fire_burst_hold():
        nonlocal last_event
        idx = cur["entity"]
        team_b = cur.get("team", 0)
        acquire_ms = cur["acquire_ms"]
        final_error = cur["final_error_deg"]
        wait_respawn_guard(idx)
        if mem is None or (pid is not None and foreground_pid() != pid):
            return
        pawn_b, hp_b, life_b, team_now = read_bot(mem, client, idx)
        if team_now:
            team_b = team_now
        if pawn_b is None or life_b != 0 or hp_b <= 0:
            return
        t_down = time.monotonic()
        t_click = t_down - t0
        send_mouse(0x0002)  # LEFTDOWN
        hp_prev = hp_b
        hit_count = 0
        dead_final = False
        life_final = life_b
        try:
            while True:
                now_m = time.monotonic()
                if (now_m - t_down) * 1000.0 >= burst_ms:
                    break
                if pid is not None and foreground_pid() != pid:
                    break
                pawn_a, hp_a, life_a, _ = read_bot(mem, client, idx)
                same = (pawn_a == pawn_b) and pawn_a is not None
                dead = (not same) or life_a != 0 or hp_a <= 0
                if dead or (same and hp_a < hp_prev):
                    hp_a_eff = 0 if dead else hp_a
                    dmg = hp_prev - hp_a_eff
                    hit_count += 1
                    shot = {
                        "entity": idx, "name": cur["name"], "team": team_b, "weapon": cur["weapon"],
                        "miss_pred": cur["miss_pred"], "source": "harness",
                        "shot_in_engagement": hit_count, "hp_before": hp_prev, "hp_after": hp_a_eff,
                        "life_after": life_a, "dead": dead, "hit": True, "dmg": dmg,
                        "headshot_kill": dead and dmg >= 70,
                        "t": round(time.monotonic() - t0, 3),
                        "acquire_ms": acquire_ms if hit_count == 1 else None,
                        "final_error_deg": final_error if hit_count == 1 else None,
                        "miss_core": "nao",
                    }
                    shots.append(shot)
                    print("SHOT #%d [%6.2fs] eng=%d/%d idx=%d %s arma=%s hp %d->%d dead=%s hit=True dmg=%d headkill=%s" % (
                        len(shots), shot["t"], eng_seq, hit_count, idx, cur["name"], cur["weapon"],
                        hp_prev, hp_a_eff, dead, dmg, shot["headshot_kill"]), flush=True)
                    hp_prev = hp_a_eff
                    life_final = life_a
                    if dead:
                        dead_final = True
                        killed_at[idx] = time.monotonic()
                        break
                time.sleep(0.008)
        finally:
            send_mouse(0x0004)  # LEFTUP
        if hit_count == 0 and not dead_final:
            shot = {
                "entity": idx, "name": cur["name"], "team": team_b, "weapon": cur["weapon"],
                "miss_pred": cur["miss_pred"], "source": "harness",
                "shot_in_engagement": 1, "hp_before": hp_b, "hp_after": hp_prev,
                "life_after": life_final, "dead": False, "hit": False, "dmg": 0,
                "headshot_kill": False, "t": round(t_click, 3),
                "acquire_ms": acquire_ms, "final_error_deg": final_error, "miss_core": "nao",
            }
            shots.append(shot)
            print("SHOT #%d [%6.2fs] eng=%d/1 idx=%d %s arma=%s miss (rajada %.0fms) hp %d" % (
                len(shots), t_click, eng_seq, idx, cur["name"], cur["weapon"], burst_ms, hp_b),
                flush=True)
        last_event = time.monotonic()
        if not dead_final:
            time.sleep(0.15)
            send_mouse(0x0001, 1800, 0)
            time.sleep(0.05)

    def fire_burst():
        if mode == "burst":
            fire_burst_hold()
        else:
            fire_single()

    def resolve_pending_triggers(now):
        nonlocal last_event
        for rec in pending_triggers:
            if rec["resolved"]:
                continue
            if mem is None or client is None:
                rec["resolved"] = True
                continue
            pawn_a, hp_a, life_a, _ = read_bot(mem, client, rec["entity"])
            hp_b = rec["hp_before"]
            same = (pawn_a is not None) and (pawn_a == rec.get("pawn_before"))
            dead = (not same) or life_a != 0 or hp_a <= 0
            hit = dead or (same and hp_b is not None and hp_a < hp_b)
            if hit:
                hp_eff = 0 if dead else hp_a
                dmg = (hp_b - hp_eff) if hp_b is not None else 0
                rec.update(hp_after=hp_eff, life_after=life_a, dead=dead, hit=True, dmg=dmg,
                           headshot_kill=dead and dmg >= 70, resolved=True)
                if dead:
                    killed_at[rec["entity"]] = now
                last_event = now
                print("SHOT #%d [%6.2fs] eng=%d/%d idx=%d %s arma=%s triggerbot hp %s->%d dead=%s hit=True dmg=%d headkill=%s hitchance=%.2f" % (
                    shots.index(rec) + 1, rec["t"], eng_seq, rec.get("shot_in_engagement", 1), rec["entity"],
                    rec["name"], rec["weapon"], hp_b, hp_eff, dead, dmg, rec["headshot_kill"],
                    rec.get("hitchance", 0.0)), flush=True)
            elif now - rec["t_mono"] >= 0.14:
                rec["resolved"] = True
                last_event = now
                print("SHOT #%d [%6.2fs] eng=%d/%d idx=%d %s arma=%s triggerbot miss hp=%s hitchance=%.2f" % (
                    shots.index(rec) + 1, rec["t"], eng_seq, rec.get("shot_in_engagement", 1), rec["entity"],
                    rec["name"], rec["weapon"], hp_b, rec.get("hitchance", 0.0)), flush=True)

    def handle_line(line, now):
        nonlocal pid, client, mem, eng_active, eng_seq, cur, last_event
        lines.append(line)
        if not line:
            return
        m = RE_ATTACH.search(line)
        if m:
            pid = int(m.group(1))
            print("[%6.2fs] %s" % (now - t0, line), flush=True)
            return
        m = RE_MODULES.search(line)
        if m:
            client = int(m.group(1), 16)
            try:
                mem = Mem(pid) if pid else None
            except Exception as e:
                print("BENCH aviso: memoria:", e, flush=True)
                mem = None
            print("[%6.2fs] %s" % (now - t0, line), flush=True)
            return
        if not (line.startswith("engaja") or line.startswith("move") or line.startswith("travado")
                or line.startswith("trigger")):
            print(line, flush=True)
        if line.startswith("trigger"):
            m = RE_TRIGGER.search(line)
            if m:
                idx = int(m.group(1))
                shot_i = 1
                if cur is not None and cur["entity"] == idx:
                    cur["trigger_shots"] = cur.get("trigger_shots", 0) + 1
                    shot_i = cur["trigger_shots"]
                pawn_b, hp_b, life_b, team_b = (None, None, 0, 0)
                if mem is not None and client is not None:
                    pawn_b, hp_b, life_b, team_b = read_bot(mem, client, idx)
                rec = {
                    "entity": idx, "name": cur["name"] if (cur and cur["entity"] == idx) else "?",
                    "team": team_b or (cur.get("team", 0) if cur else 0),
                    "weapon": m.group(4), "miss_pred": "nao", "source": "triggerbot",
                    "shot_in_engagement": shot_i, "hp_before": hp_b, "hp_after": hp_b,
                    "life_after": life_b, "dead": False, "hit": False, "dmg": 0,
                    "headshot_kill": False, "t": round(now - t0, 3), "t_mono": time.monotonic(),
                    "dist_m": float(m.group(2)), "hitchance": float(m.group(3)),
                    "pawn_before": pawn_b, "resolved": False,
                }
                shots.append(rec)
                pending_triggers.append(rec)
                if pawn_b is None or life_b != 0 or (hp_b is not None and hp_b <= 0):
                    rec["resolved"] = True
                last_event = now
                print("[%6.2fs] trigger fire eng=%d idx=%d %s arma=%s dist=%sm hitchance=%s" % (
                    now - t0, eng_seq, idx, rec["name"], rec["weapon"], m.group(2), m.group(3)), flush=True)
            return
        if line.startswith("engaja"):
            eng_seq += 1
            m = RE_ENGAJA.search(line)
            if m:
                cur = {
                    "seq": eng_seq, "entity": int(m.group(1)), "name": m.group(2).strip(), "hp": int(m.group(3)),
                    "weapon": m.group(6), "miss_pred": m.group(8), "fired": False,
                    "acquire_ms": None, "final_error_deg": None, "team": 0, "trigger_shots": 0,
                }
                eng_active = True
                last_event = now
                print("[%6.2fs] engaja seq=%d idx=%d %s hp=%d fov=%s arma=%s reacao=%sms miss=%s" % (
                    now - t0, eng_seq, cur["entity"], cur["name"], cur["hp"], m.group(4), cur["weapon"],
                    m.group(7), cur["miss_pred"]), flush=True)
            return
        if RE_FIM.match(line):
            eng_active = False
            last_event = now
            return
        if line.startswith("resumo:") or line.startswith("sessao fim"):
            return
        if line.startswith("travado"):
            m = RE_TRAVADO.search(line)
            if m:
                idx = int(m.group(1))
                if cur is not None and idx == cur["entity"] and not cur["fired"] and mem is not None:
                    cur["acquire_ms"] = float(m.group(3))
                    cur["final_error_deg"] = float(m.group(4))
                    if mode == "trigger":
                        return
                    cur["fired"] = True
                    if delay_ms > 0:
                        time.sleep(delay_ms / 1000.0)
                    fire_burst()
                    last_event = time.monotonic()
            return

    try:
        last_scan = 0.0
        direction = 1  # +1 = direita (dx>0, yaw diminui)
        while True:
            try:
                line = q.get(timeout=0.02)
                if line is None:
                    break
                handle_line(line, time.monotonic())
            except queue.Empty:
                pass
            now = time.monotonic()
            resolve_pending_triggers(now)
            if mode == "trigger" and eng_active and (now - last_event) > 1.2:
                # Triggerbot sem disparo (ex.: aliado na frente do alvo ou
                # alvo sem ident): pan curto tira o alvo do FOV e libera o core.
                if pid is not None and foreground_pid() == pid:
                    send_mouse(0x0001, 1800, 0)
                eng_active = False
                last_end = now
            # Engajamento travado sem eventos ha muito tempo: solta o estado.
            elif eng_active and not (cur and not cur["fired"]) and (now - last_event) > 0.8:
                # tiro unico ja saiu e o bot continua vivo: solta o alvo e
                # volta a varrer (o pan tira o alvo do FOV e fecha o engajamento).
                eng_active = False
                last_end = now
            # Scanner: sem engajamento, gira em passos pequenos ate o core achar alvo.
            if scan_enabled and not eng_active and (now - last_end) >= scan_pause_after_end:
                if now - last_scan >= scan_interval:
                    last_scan = now
                    if pid is None or foreground_pid() == pid:
                        if send_mouse(0x0001, direction * scan_step, 0):  # MOUSEEVENTF_MOVE
                            scan_sends += 1
                    else:
                        scan_fg_fail += 1
    finally:
        try:
            proc.wait(timeout=12)
        except Exception:
            proc.kill()

    first = [s for s in shots if s.get("shot_in_engagement") == 1]
    print("\n==== BENCH RESUMO ====")
    print("modo=%s engajamentos=%d tiros=%d hits=%d misses=%d kills=%d headshot_kills=%d body_hits=%d" % (
        mode,
        len(set(s["entity"] for s in first)),
        len(shots),
        sum(1 for s in shots if s["hit"]),
        sum(1 for s in shots if not s["hit"]),
        sum(1 for s in shots if s["dead"]),
        sum(1 for s in shots if s["headshot_kill"]),
        sum(1 for s in shots if s["hit"] and not s["dead"]),
    ))
    first_err = [s["final_error_deg"] for s in first if s.get("final_error_deg") is not None]
    first_acq = [s["acquire_ms"] for s in first if s.get("acquire_ms") is not None]
    print("primeiro_tiro: n=%d hits=%d headkills=%d err_medio=%.3fdeg acquire_medio=%.0fms" % (
        len(first),
        sum(1 for s in first if s["hit"]),
        sum(1 for s in first if s["headshot_kill"]),
        (sum(first_err) / len(first_err)) if first_err else 0.0,
        (sum(first_acq) / len(first_acq)) if first_acq else 0.0,
    ))
    trig = [s for s in shots if s.get("source") == "triggerbot"]
    if trig:
        print("triggerbot: tiros=%d hits=%d kills=%d dist_media=%.1fm hitchance_medio=%.2f" % (
            len(trig), sum(1 for s in trig if s["hit"]), sum(1 for s in trig if s["dead"]),
            sum(float(s.get("dist_m", 0.0)) for s in trig) / len(trig),
            sum(float(s.get("hitchance", 0.0)) for s in trig) / len(trig),
        ))
    print("scanner: sends=%d fg_fail=%d" % (scan_sends, scan_fg_fail))
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "w", encoding="utf-8") as f:
        json.dump({"cmd": cmd, "mode": mode, "burst_ms": burst_ms if mode == "burst" else None,
                   "shots": shots, "lines": lines[-80:]}, f, indent=2, ensure_ascii=False)
    print("json:", out_path)


if __name__ == "__main__":
    main()
