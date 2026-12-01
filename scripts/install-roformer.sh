#!/usr/bin/env bash
# Installs the Mel-Band RoFormer vocals model as a signed model.
#
#   scripts/install-roformer.sh <melband_roformer_vocals.onnx> [store-root] [signing-key]
#
# Source: https://huggingface.co/smank/mel-band-roformer-vocals-onnx (MIT), a
# derivative of KimberleyJensen's vocals checkpoint. 910 MB, so it is downloaded
# rather than shipped.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
. "$root/scripts/lib/find-build.sh"
stemhand_locate_sign "$root" || exit 1
. "$root/scripts/lib/portable.sh"

onnx="${1:?usage: install-roformer.sh <melband_roformer_vocals.onnx> [store-root] [signing-key]}"
if [ "$(uname -s)" = "Darwin" ]; then
    default_store="$HOME/Library/Application Support/stemhand/models"
else
    default_store="${XDG_DATA_HOME:-$HOME/.local/share}/stemhand/models"
fi
store="${2:-$default_store}"
key="${3:-$root/.dev-keys/dev-signing.key}"
sign="$STEMHAND_SIGN_PATH"

[ -f "$onnx" ] || { echo "no such onnx: $onnx" >&2; exit 1; }
[ -f "$key" ] || { echo "no signing key at $key — run scripts/dev-keys.sh" >&2; exit 1; }

dir="$store/vocals/melband-roformer/1.0.0"
mkdir -p "$dir"
cp "$onnx" "$dir/melband_roformer_vocals.onnx"

sha="$(sha256_of "$dir/melband_roformer_vocals.onnx")"
size="$(file_size "$dir/melband_roformer_vocals.onnx")"

python3 - "$dir/manifest.json" "$sha" "$size" <<'PY'
import json, sys

path, sha, size = sys.argv[1:]
manifest = {
    "schema": 1,
    "id": "vocals/melband-roformer",
    "version": "1.0.0",
    "name": "Mel-Band RoFormer (vocals)",
    "kind": "vocals2",
    "driver": "roformer",
    "engine_abi": 1,
    "sample_rate": 44100,
    "channels": 2,
    "stems": ["vocals", "other"],
    "eps": ["cpu", "coreml"],
    "min_engine": "0.2.0",
    "homepage": "https://huggingface.co/smank/mel-band-roformer-vocals-onnx",
    "license": {"code": "MIT", "weights": "MIT", "commercial": True},
    "files": [{"path": "melband_roformer_vocals.onnx", "sha256": sha, "size": int(size)}],
}
open(path, "w").write(json.dumps(manifest, indent=2) + "\n")
PY

"$sign" sign "$dir" "$key" > /dev/null
echo "$dir"
