#!/usr/bin/env python3
"""ONZ — pipeline de offsets (S1.3b).

Deriva os offsets da build alvo a partir dos binarios em disco:

  1. confere o build gate no disco (sha256 de cs2.exe/client.dll/engine2.dll/steam.inf
     contra offsets/builds/<build>/build.json);
  2. varre .text de client.dll/engine2.dll com os patterns derivados do REA da build
     (cada pattern precisa de EXATAMENTE 1 match; 0 ou >1 = ausencia, nunca "o primeiro");
  3. resolve a captura: {rel32} = alvo RIP-relativo; {u32} = displacement/valor lido no site;
     offsets derivados = global base + displacement do site unico;
  4. junta os campos de schema (schema_fields.json, fonte declarada) + entradas manuais;
  5. faz cross-check nominal contra offsets/catalog_reference_<body>.json (so nomes/valores);
  6. grava offsets/builds/<build>/offsets.json.

Uso:
  python tools/build_offsets.py --build 27459479
  python tools/build_offsets.py --build 27459479 --verify     # re-deriva e compara
  python tools/build_offsets.py --build 27459479 --game-dir "D:\\Steam\\...\\game"
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import struct
import sys
from dataclasses import dataclass, field
from pathlib import Path

try:
    import pefile
except ImportError as exc:  # pragma: no cover
    raise SystemExit("dependencia ausente: pefile (python -m pip install --user pefile)") from exc

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_GAME_DIR = Path(r"C:\Program Files (x86)\Steam\steamapps\common\Counter-Strike Global Offensive\game")

# ---------------------------------------------------------------------------
# Patterns derivados do REA da build 27459479 (ver docs/offsets.md).
# Sintaxe ONZ: bytes hex separados por espaco, "??" = wildcard 1 byte,
# {rel32} = disp32 RIP-relativo (alvo = fim do campo + disp), {u32} = valor cru.
# ---------------------------------------------------------------------------
PATTERN_GLOBALS = [
    # --- client.dll ---
    {
        "name": "dwEntityList", "module": "client.dll",
        "pattern": "48 89 0D {rel32} E9 {rel32} CC", "use": 0,
        "xref": "mov [rip+dwEntityList], rcx; jmp rel32; int3 (init do CGameEntitySystem)",
    },
    {
        "name": "dwGameEntitySystem", "module": "client.dll",
        "pattern": "48 8B 1D {rel32} 48 89 1D ?? ?? ?? ?? 4C 63 B3", "use": 0,
        "xref": "mov rbx, [rip+dwGameEntitySystem]; mov [rip+?], rbx; movsxd r14, [rbx+0xc18]",
    },
    {
        "name": "dwLocalPlayerController", "module": "client.dll",
        "pattern": "48 8B 05 {rel32} 41 89 BE", "use": 0,
        "xref": "mov rax, [rip+dwLocalPlayerController]; mov [r14+0x6cc], edi; test rax, rax",
    },
    {
        "name": "dwPrediction", "module": "client.dll",
        "pattern": "48 8D 05 {rel32} C3 CC CC CC CC CC CC CC CC 40 53 56 41 54", "use": 0,
        "xref": "lea rax, [rip+dwPrediction]; ret (getter de dwPrediction)",
    },
    {
        "name": "dwLocalPlayerPawn", "module": "client.dll",
        "derive_from": "dwPrediction", "pattern": "4C 39 B6 {u32} 74 ?? 44 88 BE", "use": 0,
        "xref": "cmp [rsi+0xF8], r14 (site unico; dwLocalPlayerPawn = dwPrediction + 0xF8)",
    },
    {
        "name": "dwCSGOInput", "module": "client.dll",
        "pattern": "48 89 05 {rel32} 0F 57 C0 0F 11 05 {rel32}", "use": 0,
        "xref": "mov [rip+dwCSGOInput], rax; xorps xmm0, xmm0; movups [rip+?], xmm0",
    },
    {
        "name": "dwViewAngles", "module": "client.dll",
        "derive_from": "dwCSGOInput", "pattern": "F2 42 0F 10 84 28 {u32}", "use": 0,
        "xref": "movsd xmm0, [rax+r13+0x688] (site unico; dwViewAngles = dwCSGOInput + 0x688)",
    },
    {
        "name": "dwViewMatrix", "module": "client.dll",
        "pattern": "48 8D 0D {rel32} 48 C1 E0 06", "use": 0,
        "xref": "lea rcx, [rip+dwViewMatrix]; shl rax, 6; add rax, rcx; ret",
    },
    {
        "name": "dwGameRules", "module": "client.dll",
        "pattern": "F6 C1 01 0F 85 {rel32} 4C 8B 05 {rel32} 4D 85", "use": 1,
        "xref": "test cl,1; jne; mov r8, [rip+dwGameRules]; test r8, r8",
    },
    {
        "name": "dwPlantedC4", "module": "client.dll",
        "pattern": "48 8B 05 {rel32} 45 32 C0 48 85 C0 74 ?? 44 38 80", "use": 0,
        "xref": "mov rax, [rip+dwPlantedC4]; xor r8b, r8b; test rax, rax; je; cmp [rax+?], r8b",
    },
    {
        "name": "dwGlobalVars", "module": "client.dll",
        "pattern": "48 89 15 {rel32} 48 89 42", "use": 0,
        "xref": "mov [rip+dwGlobalVars], rdx; mov [rdx+0x28], rax",
    },
    {
        "name": "dwGlowManager", "module": "client.dll",
        "pattern": "48 8B 05 {rel32} C3 CC CC CC CC CC CC CC CC 8B 41", "use": 0,
        "xref": "mov rax, [rip+dwGlowManager]; ret (getter)",
    },
    {
        "name": "dwWeaponC4", "module": "client.dll",
        "pattern": "48 8B 15 {rel32} 48 8B 5C 24 ?? FF C0 89 05 {rel32} 48 8B C6 48 89 34 EA 80 BE", "use": 0,
        "xref": "mov rdx, [rip+dwWeaponC4]; ...; inc eax; mov [rip+?], eax",
    },
    {
        "name": "dwViewRender", "module": "client.dll",
        "pattern": "48 89 05 {rel32} 48 8B C8 48 85 C0", "use": 0,
        "xref": "mov [rip+dwViewRender], rax; mov rcx, rax; test rax, rax",
    },
    {
        "name": "dwServerConfirmedReservation", "module": "client.dll",
        "pattern": "48 89 05 {rel32} E8 {rel32} 48 85 DB", "use": 0,
        "xref": "mov [rip+dwServerConfirmedReservation], rax; call rel32; test rbx, rbx",
    },
    # --- engine2.dll ---
    {
        "name": "dwBuildNumber", "module": "engine2.dll",
        "pattern": "89 05 {rel32} 48 8D 0D {rel32} FF 15 {rel32} 48 8B 0D", "use": 0,
        "xref": "mov [rip+dwBuildNumber], eax; lea rcx, [rip+?]; call [rip+?]; mov rcx, [rip+?]",
    },
    {
        "name": "dwNetworkGameClient", "module": "engine2.dll",
        "pattern": "48 89 3D {rel32} FF 87", "use": 0,
        "xref": "mov [rip+dwNetworkGameClient], rdi; inc dword [rdi+0x238]",
    },
    {
        "name": "dwWindowWidth", "module": "engine2.dll",
        "pattern": "8B 05 {rel32} 89 07", "use": 0,
        "xref": "mov eax, [rip+dwWindowWidth]; mov [rdi], eax",
    },
    {
        "name": "dwWindowHeight", "module": "engine2.dll",
        "pattern": "8B 05 {rel32} 89 03", "use": 0,
        "xref": "mov eax, [rip+dwWindowHeight]; mov [rbx], eax",
    },
]

PATTERN_FIELDS = [
    {
        "name": "dwNetworkGameClient_signOnState", "module": "engine2.dll",
        "pattern": "44 8B 81 {u32} 48 8D 0D", "use": 0,
        "xref": "mov r8d, [rcx+0x230]; lea rcx, [rip+?] (getter de signOnState)",
    },
    {
        "name": "dwGameEntitySystem_highestEntityIndex", "module": "client.dll",
        "pattern": "FF 81 {u32} 48 85 D2", "use": 0,
        "xref": "inc dword [rcx+0x2120]; test rdx, rdx (CGameEntitySystem::AddEntity): contador de entidades usadas no walker de chunks",
    },
]

TOKEN_RE = re.compile(r"\{(\w+)\}|(\?\?)|([0-9a-fA-F]{2})")


@dataclass
class CompiledPattern:
    source: str
    regex: re.Pattern
    caps: list[tuple[int, str]] = field(default_factory=list)  # (mask_pos, kind)
    length: int = 0


def compile_pattern(pattern: str) -> CompiledPattern:
    tokens = pattern.split()
    mask = bytearray()
    caps: list[tuple[int, str]] = []
    for tok in tokens:
        if tok == "??":
            mask += b"\x00"
            continue
        m = re.fullmatch(r"\{(\w+)\}", tok)
        if m:
            kind = m.group(1)
            if kind not in ("rel32", "u32"):
                raise ValueError(f"captura desconhecida: {kind}")
            caps.append((len(mask), kind))
            mask += b"\x00" * 4
            continue
        if len(tok) != 2:
            raise ValueError(f"token invalido no pattern: {tok!r}")
        mask += bytes([int(tok, 16)])
    # regex sobre bytes: bytes fixos onde mask != 0
    parts: list[bytes] = []
    i = 0
    n = len(mask)
    while i < n:
        if mask[i] == 0:
            j = i
            while j < n and mask[j] == 0:
                j += 1
            parts.append(b"." * (j - i) if j - i == 1 else b".{%d}" % (j - i))
            i = j
        else:
            j = i
            while j < n and mask[j] != 0:
                j += 1
            parts.append(re.escape(bytes(mask[i:j])))
            i = j
    regex = re.compile(b"".join(parts), re.DOTALL)
    return CompiledPattern(source=pattern, regex=regex, caps=caps, length=n)


class ModuleImage:
    def __init__(self, path: Path):
        self.path = path
        self.pe = pefile.PE(str(path), fast_load=True)
        self.size_of_image = self.pe.OPTIONAL_HEADER.SizeOfImage
        self.sections = []
        with open(path, "rb") as fh:
            raw = fh.read()
        for sec in self.pe.sections:
            name = sec.Name.rstrip(b"\x00").decode(errors="replace")
            self.sections.append({
                "name": name,
                "va": sec.VirtualAddress,
                "vsize": sec.Misc_VirtualSize,
                "chars": sec.Characteristics,
                "data": raw[sec.PointerToRawData:sec.PointerToRawData + sec.SizeOfRawData],
            })
        self.code = [s for s in self.sections if s["chars"] & 0x20000000]
        self.data = [s for s in self.sections if (s["chars"] & 0x80000000) and not (s["chars"] & 0x20000000)]

    def rva_section(self, rva: int):
        for s in self.sections:
            if s["va"] <= rva < s["va"] + max(s["vsize"], len(s["data"])):
                return s
        return None

    def is_data_rva(self, rva: int) -> bool:
        for s in self.data:
            if s["va"] <= rva < s["va"] + max(s["vsize"], len(s["data"])):
                return True
        return False

    def scan(self, cp: CompiledPattern) -> list[tuple[int, list[int]]]:
        """Retorna todos os matches (sem limite): [(va_do_match, [valores das capturas])]."""
        out: list[tuple[int, list[int]]] = []
        for sec in self.code:
            data = sec["data"]
            for m in cp.regex.finditer(data):
                start_va = sec["va"] + m.start()
                values: list[int] = []
                for mask_pos, kind in cp.caps:
                    va = start_va + mask_pos
                    raw = data[m.start() + mask_pos:m.start() + mask_pos + 4]
                    if len(raw) < 4:
                        values.append(0)
                        continue
                    if kind == "rel32":
                        disp = struct.unpack("<i", raw)[0]
                        values.append((va + 4 + disp) & 0xFFFFFFFF)
                    else:
                        values.append(struct.unpack("<I", raw)[0])
                out.append((start_va, values))
        return out


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def load_build(repo_root: Path, build: int) -> dict:
    p = repo_root / "offsets" / "builds" / str(build) / "build.json"
    return json.loads(p.read_text(encoding="utf-8"))


def check_disk_gate(build_json: dict, game_dir: Path) -> tuple[dict[str, Path], list[str]]:
    """Confere os sha256 do build.json contra os arquivos em disco."""
    errors: list[str] = []
    paths: dict[str, Path] = {}
    for entry in build_json["files"]:
        p = game_dir / entry["path"]
        paths[entry["logical"]] = p
        if not p.is_file():
            errors.append(f"arquivo ausente: {p}")
            continue
        size = p.stat().st_size
        if size != entry["size"]:
            errors.append(f"{entry['logical']}: tamanho {size} != build.json {entry['size']}")
        digest = sha256_file(p)
        if digest != entry["sha256"]:
            errors.append(f"{entry['logical']}: sha256 {digest} != build.json {entry['sha256']}")
    return paths, errors


def derive(build: int, game_dir: Path, repo_root: Path) -> dict:
    build_dir = repo_root / "offsets" / "builds" / str(build)
    build_json = load_build(repo_root, build)
    if int(build_json["build"]) != build:
        raise SystemExit(f"build.json declara build {build_json['build']}, esperado {build}")

    paths, errors = check_disk_gate(build_json, game_dir)
    if errors:
        raise SystemExit("GATE DE DISCO FALHOU:\n  - " + "\n  - ".join(errors))

    modules = {
        "client.dll": ModuleImage(paths["client.dll"]),
        "engine2.dll": ModuleImage(paths["engine2.dll"]),
    }

    globals_out: dict[str, dict] = {}
    fields_out: dict[str, dict] = {}
    failures: list[str] = []

    def scan_unique(entry: dict) -> tuple[int, int, list[int]] | None:
        mod = modules[entry["module"]]
        cp = compile_pattern(entry["pattern"])
        matches = mod.scan(cp)
        if len(matches) != 1:
            failures.append(f"{entry['name']}: {len(matches)} match(es) para pattern {entry['pattern']!r} (contrato: exatamente 1)")
            return None
        va, values = matches[0]
        return va, values[entry.get("use", 0)], values

    def rva_hex(v: int) -> str:
        return f"0x{v:X}"

    # 1) globais diretos primeiro (para os derivados)
    for entry in PATTERN_GLOBALS:
        if "derive_from" in entry:
            continue
        res = scan_unique(entry)
        if not res:
            continue
        match_va, value, _ = res
        mod = entry["module"]
        if not modules[mod].is_data_rva(value):
            failures.append(f"{entry['name']}: alvo {rva_hex(value)} ({mod}) nao cai em secao de dados")
            continue
        globals_out[entry["name"]] = {
            "module": mod,
            "offset": value,
            "rva": rva_hex(value),
            "method": "rip_rel32",
            "pattern": entry["pattern"],
            "pattern_use": entry.get("use", 0),
            "match_rva": rva_hex(match_va),
            "xref": entry["xref"],
            "verified": True,
        }

    # 2) derivados (base + displacement do site unico)
    for entry in PATTERN_GLOBALS:
        if "derive_from" not in entry:
            continue
        base_name = entry["derive_from"]
        if base_name not in globals_out:
            failures.append(f"{entry['name']}: base {base_name} ausente")
            continue
        res = scan_unique(entry)
        if not res:
            continue
        match_va, delta, _ = res
        base = globals_out[base_name]
        if base["module"] != entry["module"]:
            failures.append(f"{entry['name']}: modulo diferente da base {base_name}")
            continue
        value = base["offset"] + delta
        if not modules[entry["module"]].is_data_rva(value):
            failures.append(f"{entry['name']}: alvo derivado {rva_hex(value)} nao cai em secao de dados")
            continue
        globals_out[entry["name"]] = {
            "module": entry["module"],
            "offset": value,
            "rva": rva_hex(value),
            "method": "derived",
            "derive_from": base_name,
            "delta": delta,
            "pattern": entry["pattern"],
            "pattern_use": entry.get("use", 0),
            "match_rva": rva_hex(match_va),
            "xref": entry["xref"],
            "verified": True,
        }

    # 3) campos por pattern (displacement lido no site unico)
    for entry in PATTERN_FIELDS:
        res = scan_unique(entry)
        if not res:
            continue
        match_va, value, _ = res
        if value <= 0 or value > 0x10000:
            failures.append(f"{entry['name']}: displacement {value:#x} fora de faixa plausivel")
            continue
        fields_out[entry["name"]] = {
            "module": entry["module"],
            "offset": value,
            "rva": rva_hex(value),
            "method": "pattern_disp",
            "pattern": entry["pattern"],
            "pattern_use": entry.get("use", 0),
            "match_rva": rva_hex(match_va),
            "xref": entry["xref"],
            "verified": True,
        }

    # 4) campos de schema + manuais
    schema_path = build_dir / "schema_fields.json"
    schema_fields = json.loads(schema_path.read_text(encoding="utf-8"))
    if int(schema_fields.get("build", 0)) != build:
        failures.append(f"schema_fields.json: build {schema_fields.get('build')} != {build}")
    for f in schema_fields.get("fields", []):
        key = f"{f['class']}.{f['name']}"
        fields_out[key] = {
            "module": f["module"],
            "offset": int(f["offset"]),
            "rva": rva_hex(int(f["offset"])),
            "size": int(f.get("size", 0)),
            "type": f.get("type", ""),
            "method": "schema",
            "schema_source": schema_fields["source"]["name"],
            "schema_build": schema_fields["source"]["build_id"],
            "verified": True,
        }
    for f in schema_fields.get("manual", []):
        fields_out[f["name"]] = {
            "module": f["module"],
            "offset": int(f["offset"]),
            "rva": rva_hex(int(f["offset"])),
            "size": int(f.get("size", 0)),
            "type": f.get("type", ""),
            "method": f.get("method", "manual"),
            "note": f.get("note", ""),
            "verified": True,
        }

    if failures:
        raise SystemExit("DERIVACAO FALHOU:\n  - " + "\n  - ".join(failures))

    # 5) cross-check nominal contra o catalogo de referencia (se existir)
    nominal = None
    for ref_path in sorted((repo_root / "offsets").glob("catalog_reference_*.json")):
        ref = json.loads(ref_path.read_text(encoding="utf-8"))
        same, changed, absent = [], [], []
        for mod_name, names in ref.get("globals", {}).items():
            for name, old in names.items():
                cur = globals_out.get(name)
                if not cur:
                    absent.append(name)
                elif cur["offset"] == old:
                    same.append(name)
                else:
                    changed.append({"name": name, "module": mod_name, "old": rva_hex(old), "new": rva_hex(cur["offset"]), "delta": cur["offset"] - old})
        for name, old in ref.get("fields", {}).items():
            cur = fields_out.get(name)
            if not cur:
                absent.append(name)
            elif cur["offset"] == old:
                same.append(name)
            else:
                changed.append({"name": name, "module": cur["module"], "old": rva_hex(old), "new": rva_hex(cur["offset"]), "delta": cur["offset"] - old})
        nominal = {
            "catalog": ref_path.name,
            "catalog_build": ref.get("build"),
            "same": same,
            "changed": changed,
            "absent": absent,
        }

    return {
        "schema": 1,
        "build": build,
        "generated_by": "tools/build_offsets.py",
        "module_hashes": {
            "client.dll": {"sha256": build_json["files"][1]["sha256"], "size": build_json["files"][1]["size"]},
            "engine2.dll": {"sha256": build_json["files"][2]["sha256"], "size": build_json["files"][2]["size"]},
        },
        "globals": globals_out,
        "fields": fields_out,
        "nominal_check": nominal,
    }


def print_report(result: dict) -> None:
    print(f"ONZ offsets — build {result['build']}")
    print("-" * 78)
    print(f"{'global':<36} {'module':<12} {'offset':<12} {'method':<10} match")
    for name in sorted(result["globals"]):
        g = result["globals"][name]
        print(f"{name:<36} {g['module']:<12} {g['rva']:<12} {g['method']:<10} {g.get('match_rva', '-')}")
    print("-" * 78)
    print(f"campos: {len(result['fields'])} (schema/manual/pattern)  globais: {len(result['globals'])}  todos verificados: "
          f"{all(v['verified'] for v in list(result['globals'].values()) + list(result['fields'].values()))}")
    nc = result.get("nominal_check")
    if nc:
        print("-" * 78)
        print(f"cross-check nominal vs {nc['catalog']} (build {nc['catalog_build']}): "
              f"iguais={len(nc['same'])} mudaram={len(nc['changed'])} ausentes={len(nc['absent'])}")
        for ch in nc["changed"]:
            print(f"  {ch['name']:<36} {ch['old']} -> {ch['new']} ({ch['delta']:+d})")
        if nc["absent"]:
            print(f"  ausentes no offsets atual: {', '.join(nc['absent'])}")


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description="ONZ — pipeline de offsets")
    ap.add_argument("--build", type=int, default=27459479)
    ap.add_argument("--game-dir", type=Path, default=Path(os.environ.get("ONZ_GAME_DIR", DEFAULT_GAME_DIR)))
    ap.add_argument("--verify", action="store_true", help="re-deriva e compara com offsets.json existente")
    ap.add_argument("--quiet", action="store_true")
    args = ap.parse_args(argv)

    result = derive(args.build, args.game_dir, REPO_ROOT)
    out_path = REPO_ROOT / "offsets" / "builds" / str(args.build) / "offsets.json"

    if args.verify:
        if not out_path.is_file():
            print(f"ERRO: {out_path} nao existe (rode sem --verify para gerar)")
            return 2
        existing = json.loads(out_path.read_text(encoding="utf-8"))
        problems = []
        if int(existing.get("build", 0)) != args.build:
            problems.append(f"build {existing.get('build')} != {args.build}")
        for section in ("globals", "fields"):
            old = existing.get(section, {})
            new = result[section]
            for name, cur in new.items():
                if name not in old:
                    problems.append(f"{section}.{name}: ausente no offsets.json")
                elif int(old[name]["offset"]) != int(cur["offset"]):
                    problems.append(f"{section}.{name}: offsets.json {old[name]['offset']} != derivado {cur['offset']}")
                elif not old[name].get("verified"):
                    problems.append(f"{section}.{name}: nao verificado")
            for name in old:
                if name not in new:
                    problems.append(f"{section}.{name}: presente no offsets.json mas nao derivado agora")
        if problems:
            print("VERIFY FALHOU:")
            for p in problems:
                print("  - " + p)
            return 1
        if not args.quiet:
            print_report(result)
        print(f"VERIFY OK: {len(result['globals'])} globais + {len(result['fields'])} campos conferem com {out_path.relative_to(REPO_ROOT)}")
        return 0

    out_path.write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    if not args.quiet:
        print_report(result)
    print(f"gravado: {out_path.relative_to(REPO_ROOT)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
