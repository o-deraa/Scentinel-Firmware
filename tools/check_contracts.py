"""P0/P1 verification: shared-contract consistency, JSON Schema validation,
generated-header drift.

Run:  python tools/check_contracts.py [--other <path to Scentinel-Dashboard>]
Deps: jsonschema (pip install jsonschema)

Exit code 0 = all checks passed, 1 = at least one failure.
"""
import json
import subprocess
import sys
from pathlib import Path

from jsonschema import Draft202012Validator

ROOT = Path(__file__).resolve().parent.parent
OTHER = ROOT.parent / "Scentinel-Dashboard"

# Files that must be byte-identical in both repositories (shared contract).
SHARED = [
    "PROJECT.md",
    "docs/ROADMAP.md",
    "docs/DEVICE_PROTOCOL.md",
    "contracts/telemetry.schema.json",
    "contracts/telemetry.synthetic.example.json",
    "contracts/hardware.profile.schema.json",
    "hardware.profile.example.json",
]

failures = []


def check(msg, ok, detail=""):
    print(("PASS  " if ok else "FAIL  ") + msg + (f"  [{detail}]" if detail and not ok else ""))
    if not ok:
        failures.append(msg)


def load(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def main():
    global OTHER
    if "--other" in sys.argv:
        OTHER = Path(sys.argv[sys.argv.index("--other") + 1])

    check(f"other repo exists: {OTHER.name}", OTHER.is_dir())
    if not OTHER.is_dir():
        return 1

    for rel in SHARED:
        a, b = ROOT / rel, OTHER / rel
        if not (a.is_file() and b.is_file()):
            check(f"shared file present: {rel}", False, "missing in one repo")
            continue
        check(f"shared file identical: {rel}", a.read_bytes() == b.read_bytes())

    for rel in ("docs/HARDWARE_MAPPING.md", "docs/HARDWARE_VERIFICATION.md"):
        check(f"hardware doc is firmware-only: {rel}", (ROOT / rel).is_file())

    # AGENTS.md intentionally differs in the first heading line only.
    fa, fb = ROOT / "AGENTS.md", OTHER / "AGENTS.md"
    if fa.is_file() and fb.is_file():
        body = lambda p: p.read_text(encoding="utf-8").split("\n", 1)[-1]
        check("AGENTS.md body identical (heading may differ)", body(fa) == body(fb))

    # Telemetry example must validate against the shared schema.
    schema = load(ROOT / "contracts/telemetry.schema.json")
    example = load(ROOT / "contracts/telemetry.synthetic.example.json")
    errs = list(Draft202012Validator(schema).iter_errors(example))
    check("telemetry example validates against schema", not errs,
          "; ".join(e.message for e in errs[:3]))

    # Hardware profile must validate against the profile schema.
    pschema = load(ROOT / "contracts/hardware.profile.schema.json")
    profile = load(ROOT / "hardware.profile.example.json")
    perrs = list(Draft202012Validator(pschema).iter_errors(profile))
    check("hardware profile example validates against schema", not perrs,
          "; ".join(e.message for e in perrs[:3]))

    # Evidence levels must be explicit everywhere, no silent "unknown" block.
    srcs = {profile[b].get("source") for b in ("board", "power", "i2c", "adc")}
    srcs |= {s.get("source") for s in profile["sensors"].values()}
    srcs |= {a.get("source") for a in profile["actuators"].values()}
    srcs |= {d.get("source") for d in profile["adc"]["devices"]}
    allowed = {"physically_verified", "reference_derived", "proposed", "unconfigured"}
    check("every profile block declares a valid source", srcs <= allowed, str(sorted(srcs - allowed)))

    # An output may exist in the profile while its purpose is unverified (the
    # firmware keeps it inert). What must never happen is a purpose marked
    # verified on the strength of a sibling project: only a measurement on this
    # unit can verify what an output drives.
    for name, act in profile["actuators"].items():
        check(f"actuator {name} declares a purpose", bool(act.get("purpose")))
        if act.get("purpose_verified"):
            check(f"actuator {name} purpose is physically verified",
                  act.get("source") == "physically_verified",
                  act.get("source"))
    check("actuation authorization flag is off in generated header",
          "#define SCENTINEL_ACTUATION_AUTHORIZED 0" in
          (ROOT / "include/scentinel_profile.h").read_text(encoding="utf-8"))

    # Generated header must match the profile file.
    gen = ROOT / "tools" / "gen_profile.py"
    before = (ROOT / "include/scentinel_profile.h").read_text(encoding="utf-8")
    subprocess.run([sys.executable, str(gen)], check=True, capture_output=True)
    after = (ROOT / "include/scentinel_profile.h").read_text(encoding="utf-8")
    check("include/scentinel_profile.h is in sync with the profile", before == after,
          "regenerate with tools/gen_profile.py")

    # No real secrets file committed.
    check("no .env committed", not (ROOT / ".env").exists())

    print()
    if failures:
        print(f"{len(failures)} check(s) failed")
        return 1
    print("all checks passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
