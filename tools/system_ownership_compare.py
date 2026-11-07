"""Compare deterministic MCP boundaries against a retained native executable.

Run from the repository root. Each executable gets its own save directory; no
files in the supplied game data are changed. Full v7 snapshots are compared as
decoded JSON, including inactive battle data, records, RNG and continuations.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess


def run(executable, mod, directory):
    directory.mkdir(parents=True, exist_ok=True)
    process = subprocess.Popen(
        [str(executable.resolve()), "--mod", str(mod.resolve()), "--debug",
         "--save-dir", str(directory.resolve())],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
        text=True, encoding="utf-8")
    transcript = []

    def call(name, **arguments):
        process.stdin.write(json.dumps({"jsonrpc": "2.0", "id": 1,
            "method": "tools/call", "params": {"name": name, "arguments": arguments}}) + "\n")
        process.stdin.flush()
        packet = process.stdout.readline()
        if not packet:
            raise RuntimeError(f"MCP exited during {name}: {process.poll()}")
        response = json.loads(packet)
        if "error" in response:
            raise RuntimeError(response)
        value = json.loads(response["result"]["content"][0]["text"])
        if value.get("execution_failed"):
            raise RuntimeError(value)
        if "persistence" in value:
            assert Path(value["persistence"]).resolve() == directory.resolve()
            value["persistence"] = "<session save directory>"
        transcript.append({"tool": name, "arguments": arguments, "response": value})
        return value

    try:
        call("new_game", seed=42)
        call("choose", text="Test")
        result = call("choose", index=1)
        for _ in range(30):
            if not result["state"]["pending"]:
                break
            result = call("choose", index=0)
        assert not result["state"]["pending"]
        call("checkpoint", action="save", label="opening")
        source = json.loads((directory / "opening.kys-save").read_text(encoding="utf-8"))
        slot = next(v for v in source["state"]["RItemList"] if v["Number"] < 0)
        slot.update(Number=0, Amount=2)
        (directory / "stocked.kys-save").write_text(json.dumps(source), encoding="utf-8")
        call("checkpoint", action="load", label="stocked")
        choices = call("item_choices", item=0)
        recipient = choices["recipients"][0]["member"]["role"]
        call("use_item", item=0)
        call("use_item", item=0, recipient=recipient)
        call("party_action", action="medicine", actor=0, recipient=recipient)
        call("face", direction=0)
        call("checkpoint", action="save", label="items")
        for field in (17, 18, 41, 42, 44):
            call("debug", role=0, field=field, value=999)
        result = call("debug", script=20)
        for _ in range(10):
            if result["state"]["pending"]["kind"] == "battle_turn":
                break
            result = call("choose", index=1)
        assert result["state"]["pending"]["kind"] == "battle_turn"
        inspection = call("inspect_battle")
        actor = inspection["actor"]
        start = result["state"]["battle"]["actors"][actor]["xy"]
        tile = next(v for v in inspection["reachable"] if v[:2] != start)
        call("battle_action", action="move", x=tile[0], y=tile[1])
        call("battle_action", action="cancel")
        call("battle_action", action="rest")
        call("checkpoint", action="save", label="blocked")
        call("checkpoint", action="load", label="items")
        call("checkpoint", action="save", label="restored")
    finally:
        process.stdin.close()
        try:
            process.wait(timeout=15)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
    (directory / "transcript.json").write_text(json.dumps(transcript, ensure_ascii=False, indent=2), encoding="utf-8")
    return transcript


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path, nargs="?")
    parser.add_argument("--mod", type=Path, default=Path("work/kys-dragon"))
    parser.add_argument("--output", type=Path, default=Path("tmp/system-ownership-comparison"))
    args = parser.parse_args()
    # The local native builds link the same vcpkg runtime dependencies.
    dlls = Path("build/windows-msvc/vcpkg_installed/x64-windows/bin").resolve()
    os.environ["PATH"] = str(dlls) + os.pathsep + os.environ["PATH"]
    reference = run(args.baseline, args.mod, args.output / "baseline")
    if args.candidate:
        candidate = run(args.candidate, args.mod, args.output / "candidate")
        assert reference == candidate, "MCP boundary mismatch; inspect transcript.json in the output directories"
        for name in ("opening", "items", "restored"):
            baseline = json.loads((args.output / "baseline" / f"{name}.kys-save").read_text(encoding="utf-8"))
            current = json.loads((args.output / "candidate" / f"{name}.kys-save").read_text(encoding="utf-8"))
            assert baseline == current, f"v7 snapshot mismatch at {name}"
        print(f"PASS: {len(reference)} complete MCP responses and three full v7 snapshots match")
    else:
        print(f"Captured {len(reference)} reference MCP responses and v7 saves")


if __name__ == "__main__":
    main()
