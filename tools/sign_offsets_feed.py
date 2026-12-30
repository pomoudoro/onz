#!/usr/bin/env python3
"""Gera o manifesto assinado (Ed25519) do feed de offsets do ONZ Hub.

Layout de saida:
  <out>/offsets-manifest.json          {"payload_b64": "...", "signature": "..."}
  <out>/builds/<build>/build.json      copia do build
  <out>/builds/<build>/offsets.json
  <out>/builds/<build>/schema_fields.json (se existir)

O hub busca o manifesto em `ONZ_OFFSETS_FEED`/campo da UI, confere a assinatura
contra a pubkey embutida (OFFSETS_PUBKEY_HEX) e baixa cada arquivo relativo a
URL do manifesto, validando o sha256 informado no payload.

A chave privada fica FORA do repositorio (default:
%LOCALAPPDATA%\\onz\\keys\\offsets_signing.key). Gere com:
  python -c "from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey; ..."
e cole a pubkey (32 bytes em hex) em hub/src-tauri/src/lib.rs.
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import os
import shutil
import sys
from pathlib import Path

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey


FILES = ("build.json", "offsets.json", "schema_fields.json")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> int:
    repo = Path(__file__).resolve().parent.parent
    default_key = Path(os.environ.get("LOCALAPPDATA", Path.home())) / "onz" / "keys" / "offsets_signing.key"

    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--offsets-dir", default=str(repo / "offsets"))
    ap.add_argument("--build", default="", help="build id (default: unico diretorio em offsets/builds)")
    ap.add_argument("--key", default=str(default_key), help="chave privada Ed25519 raw de 32 bytes")
    ap.add_argument("--out", default=str(repo / "dist" / "offsets-feed"))
    args = ap.parse_args()

    offsets_dir = Path(args.offsets_dir)
    builds_dir = offsets_dir / "builds"
    build = args.build
    if not build:
        dirs = sorted([d.name for d in builds_dir.iterdir() if d.is_dir()])
        if len(dirs) != 1:
            print(f"erro: esperado 1 build em {builds_dir}, encontrado {dirs}", file=sys.stderr)
            return 1
        build = dirs[0]
    build_dir = builds_dir / build
    if not (build_dir / "build.json").is_file() or not (build_dir / "offsets.json").is_file():
        print(f"erro: build.json/offsets.json ausentes em {build_dir}", file=sys.stderr)
        return 1

    key_path = Path(args.key)
    key_bytes = key_path.read_bytes()
    if len(key_bytes) != 32:
        print(f"erro: chave com {len(key_bytes)} bytes (esperado 32 raw)", file=sys.stderr)
        return 1
    key = Ed25519PrivateKey.from_private_bytes(key_bytes)
    pub_hex = key.public_key().public_bytes_raw().hex()

    files = {}
    for name in FILES:
        src = build_dir / name
        if src.is_file():
            files[f"builds/{build}/{name}"] = sha256_file(src)

    payload = {"schema": 1, "build": int(build), "files": files}
    payload_bytes = json.dumps(payload, separators=(",", ":"), sort_keys=True).encode("utf-8")
    signature = key.sign(payload_bytes)
    envelope = {
        "payload_b64": base64.b64encode(payload_bytes).decode("ascii"),
        "signature": base64.b64encode(signature).decode("ascii"),
    }

    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    dest_build = out_dir / "builds" / build
    dest_build.mkdir(parents=True, exist_ok=True)
    for name in FILES:
        src = build_dir / name
        if src.is_file():
            shutil.copy2(src, dest_build / name)
    manifest_path = out_dir / "offsets-manifest.json"
    manifest_path.write_text(json.dumps(envelope, indent=2) + "\n", encoding="utf-8")

    # confere localmente antes de anunciar
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey

    Ed25519PublicKey.from_public_bytes(bytes.fromhex(pub_hex)).verify(
        signature, base64.b64decode(envelope["payload_b64"])
    )
    print(f"pubkey={pub_hex}")
    print(f"build={build}")
    print(f"files={len(files)}")
    print(f"manifest={manifest_path}")
    for rel in files:
        print(f"  {rel}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
