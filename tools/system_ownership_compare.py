"""Check seeded MCP behavior and complete packed-slot persistence.

Both executables must implement the current numeric checkpoint API. Only the
explicitly seeded transcript before the first load is deterministic. After a
load this checks packed bytes, idle boundaries and fresh runtime RNG instead of
promising continuation or random-stream replay. Game data is never modified.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import struct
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

    def files(slot):
        return [(directory / f"{prefix}{slot}.grp").read_bytes() for prefix in "rsd"]

    try:
        call("new_game", seed=42)
        call("choose", text="Test")
        result = call("choose", index=1)
        for _ in range(30):
            if not result["state"]["pending"]:
                break
            result = call("choose", index=0)
        assert not result["state"]["pending"]
        call("search", kind="role", id=0)
        call("search", kind="item", id=0)
        opening = call("checkpoint", action="save", slot=1)
        assert opening["outcome"]["accepted"]
        original = files(1)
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
        blocked = call("checkpoint", action="save", slot=1)
        assert not blocked["outcome"]["accepted"] and files(1) == original
        seeded = list(transcript)
        # Patch one actual packed inventory record, leaving all other bytes alone.
        stocked = bytearray(original[0])
        inventory_end = struct.unpack("<6i", (mod / "save/ranger.idx").read_bytes())[0]
        offset = next(i for i in range(36, inventory_end, 4) if struct.unpack_from("<h", stocked, i)[0] < 0)
        struct.pack_into("<hh", stocked, offset, 0, 2)
        for prefix in "rsd":
            shutil.copyfile(directory / f"{prefix}1.grp", directory / f"{prefix}2.grp")
        (directory / "r2.grp").write_bytes(stocked)
        loaded = call("checkpoint", action="load", slot=2)
        assert loaded["outcome"]["accepted"] and loaded["state"]["rng_state"] != opening["state"]["rng_state"]
        choices = call("item_choices", item=0)
        assert choices["recipients"]
        call("use_item", item=0)  # Incomplete command refuses without consuming.
        saved = call("checkpoint", action="save", slot=3)
        assert saved["outcome"]["accepted"] and files(3) == files(2)
        loaded_again = call("checkpoint", action="load", slot=3)
        assert loaded_again["outcome"]["accepted"] and loaded_again["state"]["save_availability"]["accepted"]
        assert loaded_again["state"]["rng_state"] != loaded["state"]["rng_state"]
        assert call("checkpoint", action="save", slot=4)["outcome"]["accepted"]
        assert files(4) == files(3)
        # Each missing/truncated member rejects and preserves the active game.
        for prefix in "rsd":
            path = directory / f"{prefix}4.grp"
            data = path.read_bytes()
            path.write_bytes(data[:-1])
            refused = call("checkpoint", action="load", slot=4)
            assert not refused["outcome"]["accepted"]
            assert refused["state"]["rng_state"] == loaded_again["state"]["rng_state"]
            path.write_bytes(data)
    finally:
        process.stdin.close()
        try:
            process.wait(timeout=15)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
    # Loading is a valid first command in a fresh process.
    first_command = {"jsonrpc": "2.0", "id": 1, "method": "tools/call",
                     "params": {"name": "checkpoint", "arguments": {"action": "load", "slot": 1}}}
    fresh = subprocess.run([str(executable.resolve()), "--mod", str(mod.resolve()),
        "--save-dir", str(directory.resolve())], input=json.dumps(first_command) + "\n",
        capture_output=True, text=True, encoding="utf-8", timeout=30, check=True)
    first_load = json.loads(json.loads(fresh.stdout.splitlines()[0])["result"]["content"][0]["text"])
    assert first_load["outcome"]["accepted"] and first_load["state"]["loaded"]
    assert first_load["state"]["rng_state"] != opening["state"]["rng_state"]
    (directory / "transcript.json").write_text(json.dumps(transcript, ensure_ascii=False, indent=2), encoding="utf-8")
    return seeded


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path, nargs="?")
    parser.add_argument("--mod", type=Path, default=Path("work/kys-dragon"))
    parser.add_argument("--output", type=Path, default=Path("tmp/packed-save-comparison"))
    args = parser.parse_args()
    for suffix in ("bin", "debug/bin"):
        dlls = Path("build/windows-msvc/vcpkg_installed/x64-windows", suffix).resolve()
        os.environ["PATH"] = str(dlls) + os.pathsep + os.environ["PATH"]
    reference = run(args.baseline, args.mod, args.output / "baseline")
    if args.candidate:
        candidate = run(args.candidate, args.mod, args.output / "candidate")
        assert reference == candidate, "Seeded MCP boundary mismatch; inspect transcript.json"
        for slot in (1, 3, 4):
            for prefix in "rsd":
                name = f"{prefix}{slot}.grp"
                assert (args.output / "baseline" / name).read_bytes() == (args.output / "candidate" / name).read_bytes(), name
        print(f"PASS {len(reference)} seeded responses and three complete packed slots match; both post-load contracts pass")
    else:
        print(f"PASS {len(reference)} seeded responses captured; packed-slot and fresh RNG contracts pass")


if __name__ == "__main__":
    main()
