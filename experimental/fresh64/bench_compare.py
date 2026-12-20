#!/usr/bin/env python3
"""Interleave two Michael64 bench_dd_boot builds on one test device."""
import argparse
import json
import math
import os
import re
from pathlib import Path
import statistics
import subprocess

def read_result(log, mode):
    def row(prefix):
        lines = [ln for ln in log.splitlines() if ln.startswith(prefix)]
        if len(lines) != 1:
            raise ValueError("Expected exactly one line for " + prefix)
        return dict(pair.split("=", 1) for pair in lines[0].split() if "=" in pair)

    drivers = re.findall(r"^RDP OpenGL ES [0-9.]+ renderer=(.*?) binding=[^\s]+$", log, re.M)
    driver = "software"
    if mode != "software":
        compute = row("RDP compute batches=")
        if len(drivers) != 1 or compute["active"] != "1" or int(compute["batches"]) < 1:
            raise ValueError("Requested GPU path did not complete a batch")
        driver = drivers[0]
    elif drivers:
        raise ValueError("Unexpected OpenGL renderer in software comparison")
    boot, boot_timing = row("steps="), row("boot_seconds=")
    title = row("title_steps=")
    start = [ln.rsplit(" at +", 1)[1].split()[0] for ln in log.splitlines()
             if ln.startswith("PASS: authentic empty-drive IPL waits for Start,")]
    if boot["ready"] != "1" or len(start) != 1 or int(title["title_frames"]) < 1:
        raise ValueError("Authentic IPL, Start handoff or cartridge replay failed")
    signature = {k: boot[k] for k in ("steps", "frames", "rsp", "image", "audio", "ram", "cpu")}
    signature.update({(k if k.startswith("title_") else "title_" + k): title[k]
                      for k in ("title_steps", "title_frames", "image", "audio", "ram")})
    signature["start_steps"] = start[0]
    probes = {}
    for stage in ("64dd_boot", "first_cartridge_frame", "cartridge_title"):
        values = row("[rsp probe] stage=" + stage + " ")
        probe = {name: int(values[name]) for name in ("samples", "eligible")}
        probe["wall_ms"] = float(values["wall_ms"])
        rsp = float(values["rsp_est_ms"])
        if not math.isfinite(rsp) or not math.isfinite(probe["wall_ms"]) or probe["wall_ms"] <= 0:
            raise ValueError("Invalid timing for " + stage)
        if rsp >= 0:
            probe["rsp_est_ms"] = rsp
        probes[stage] = probe
    nominal = float(boot_timing["nominal_seconds"])
    if not math.isfinite(nominal) or nominal <= 0:
        raise ValueError("Invalid nominal boot time")
    return signature, probes, nominal, driver

def compare(options, run=subprocess.run):
    env = dict(os.environ, MICHAEL64_PROFILE_TITLE="1", MICHAEL64_PROFILE_SPLIT="1",
               MICHAEL64_RENDERER=options.renderer)
    paths = [options.baseline, options.candidate]
    reference, nominal, backend = None, None, None
    observations = [[], []]
    for i in range(options.rounds + 1):
        # Warm both in separate processes; then alternate first-run advantage.
        for variant in ((0, 1) if i % 2 == 0 else (1, 0)):
            result = run([paths[variant], options.ipl, options.rom], env=env,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         check=False, text=True, timeout=options.timeout)
            if result.returncode:
                raise ValueError(f"{('Baseline', 'Candidate')[variant]} exited with {result.returncode}")
            signature, probes, boot_nominal, driver = read_result(result.stdout, options.renderer)
            if backend is not None and driver != backend:
                raise ValueError("Renderer changed between trials")
            backend = driver
            if reference is not None and (signature != reference or boot_nominal != nominal):
                keys = sorted(k for k in reference if reference[k] != signature.get(k))
                raise ValueError("Replay changed: " + (", ".join(keys) or "nominal boot time"))
            reference, nominal = signature, boot_nominal
            if i:
                observations[variant].append(probes)
    phases = {}
    for phase in ("64dd_boot", "first_cartridge_frame", "cartridge_title"):
        expected_ms = {"64dd_boot": nominal * 1000,
                       "first_cartridge_frame": int(reference["start_steps"]) / 93750,
                       "cartridge_title": int(reference["title_steps"]) / 93750}[phase]
        a, b = [[entry[phase]["wall_ms"] for entry in arm] for arm in observations]
        phases[phase] = {
            "baseline_ms": a, "candidate_ms": b,
            "baseline_median_emu_pct": 100 * expected_ms / statistics.median(a),
            "candidate_median_emu_pct": 100 * expected_ms / statistics.median(b),
            "paired_speedup_median_pct": 100 * (statistics.median(x/y for x,y in zip(a,b))-1),
        }
    return {"renderer_requested": options.renderer, "renderer_active": backend, "rounds": options.rounds,
            "matching_frames": {"64dd_boot": int(reference["frames"]),
                                "cartridge_title": int(reference["title_frames"])},
            "phases": phases, "raw_timings": dict(zip(("baseline","candidate"), observations))}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    for key in ("baseline", "candidate", "ipl", "rom"):
        p.add_argument(key, type=lambda path: str(Path(path).resolve(strict=True)))
    p.add_argument("--renderer", choices=("hardware","gles","software"), default="hardware")
    p.add_argument("--rounds", type=int, default=4)
    p.add_argument("--timeout", type=int, default=240, help="Seconds per replay")
    args = p.parse_args()
    if not 2 <= args.rounds <= 12 or args.timeout < 1:
        p.error("Use 2 to 12 measured pairs and a positive timeout")
    try:
        print(json.dumps(compare(args), indent=2, allow_nan=False))
    except (KeyError, ValueError, OSError, subprocess.TimeoutExpired) as e:
        p.exit(1, f"Comparison failed: {e}\n")

if __name__ == "__main__":
    main()
