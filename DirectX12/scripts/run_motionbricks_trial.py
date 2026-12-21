"""Run the optional Senzan Debug MotionBricks trial (Windows x64)."""
import argparse
import csv
import ctypes
import json
import math
import mmap
import os
from pathlib import Path
import struct
import subprocess
import sys
import time

import numpy as np

POSE = struct.Struct("<IffI")
COMMAND = struct.Struct("<ffffI")
HZ = 60.0


class DirectedTrial:
    def __init__(self, model, combat_clip, mapper):
        self.model = model
        self.model.clips["combat"] = combat_clip
        self.mapper = mapper
        self.phase = 0.0
        self.elapsed = 1.0
        self.previous = None
        self.previous_root = None

    def step(self, command, dt):
        forward, right, speed, _game_facing, style = command
        model = self.model
        wp = model.wp
        self.phase += dt
        self.elapsed += dt
        gait = "idle" if speed < 0.01 else ("combat" if style else ("walk" if speed < 1.35 else "jog"))
        target = (round(forward, 2), round(right, 2), speed, gait)
        self.inference_ms = 0.0
        with wp.ScopedStream(model.stream):
            if self.previous is None or model.player.time_to_transition <= dt or (
                target != self.previous and self.elapsed >= 0.10
            ):
                started = time.perf_counter()
                model.canonical(gait, 3.66 if gait == "combat" else 0.35 + self.phase)
                model.adjust(model.tmp, speed, stream=model.stream)
                model.engine.synchronize()
                root = model.current.numpy()[0, :3]
                # SOMA trial heading is +X. The game rotates the retargeted pose with its camera.
                goal = wp.vec3(float(root[0] + forward * speed * 0.65),
                               float(root[1] - right * speed * 0.65), 0.0)
                model.place(goal, model.front, model.tmp, model.placed, stream=model.stream)
                model.player.generate(model.placed, model.settings)
                model.engine.synchronize()
                self.inference_ms = (time.perf_counter() - started) * 1000.0
                self.previous = target
                self.elapsed = 0.0
            model.player.sample(dt, model.current, model.contacts)
            model.player.record_pose(dt, model.current)
            model.world_fn(model.current, model.skel.parent_indices, model.world, stream=model.stream)
            model.engine.synchronize()
        world = model.world.numpy()
        root = world[0, :2].copy()
        actual = float(np.linalg.norm(root - self.previous_root) / dt) if self.previous_root is not None else 0.0
        self.previous_root = root

        # Keep local vertical motion, but remove horizontal root movement on both axes.
        self.mapper.origin[:2] = world[self.mapper.hips, :2]
        bones = self.mapper.map(world[:, :3], world[:, 3:])
        if bones.shape != (91, 7) or not np.isfinite(bones).all() or not math.isfinite(actual):
            raise ValueError("Invalid Player pose")
        contacts = model.contacts.numpy()
        # Toe displacement is measured only while that toe's contact signal remains active.
        mask = int(contacts[1] > 0.5) | (int(contacts[3] > 0.5) << 1)
        return actual, self.inference_ms, mask, bones.tobytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--trial", type=Path, required=True, help="MotionBricks installation with source and inputs")
    parser.add_argument("--prototype", type=Path, required=True, help="Existing Senzan retarget prototype folder")
    parser.add_argument("--exe", type=Path, required=True, help="Senzan Debug executable")
    parser.add_argument("--cwd", type=Path, help="Directory containing the game's Data folder")
    parser.add_argument("--output", type=Path, help="Game CSV output, outside the repository if desired")
    parser.add_argument("--capture", type=Path, help="Save one PNG per six steps in a fixed run")
    parser.add_argument("--fixed", action="store_true", help="Run a fixed input sequence without activating the window")
    parser.add_argument("--reenter", action="store_true", help="Reload the scene once during a fixed run")
    parser.add_argument("--baseline", action="store_true", help="Start with existing animation clips")
    parser.add_argument("--drop-at", type=float, help="Stop publishing poses after this many active seconds")
    args = parser.parse_args()

    if os.environ.get("PROCESSOR_ARCHITECTURE", "").lower() != "amd64":
        raise RuntimeError("The pose protocol requires Windows x64")
    executable = args.exe.resolve(strict=True)
    cwd = (args.cwd or executable.parent).resolve(strict=True)
    source = args.trial.resolve(strict=True) / "source"
    prototype = args.prototype.resolve(strict=True)
    cache = source.parent
    os.environ.setdefault("CUDA_CACHE_PATH", str(cache / "cuda-cache"))
    os.environ.setdefault("WARP_CACHE_PATH", str(cache / "warp-cache"))
    sys.dont_write_bytecode = True
    sys.path[:0] = [str(prototype), str(prototype / "player")]

    map_name = rf"Local\SenzanMotionBricks_{os.getpid()}"
    env = os.environ.copy()
    env["SENZAN_MB_MAP"] = map_name
    if args.fixed:
        env["SENZAN_MB_FIXED"] = "1"
    if args.reenter:
        if not args.fixed:
            parser.error("--reenter requires --fixed")
        env["SENZAN_MB_REENTER"] = "1"
    if args.baseline:
        env["SENZAN_MB_BASELINE"] = "1"
    if args.output:
        output = args.output.resolve()
        output.parent.mkdir(parents=True, exist_ok=True)
        env["SENZAN_MB_LOG"] = str(output)

    if args.capture:
        if not args.fixed:
            parser.error("--capture requires --fixed")
        capture = args.capture.resolve()
        capture.mkdir(parents=True, exist_ok=False)
        env["SENZAN_MB_CAPTURE"] = str(capture)

    startup = subprocess.STARTUPINFO()
    if args.fixed:
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = subprocess.SW_HIDE

    with mmap.mmap(-1, 8192, tagname=map_name, access=mmap.ACCESS_WRITE) as shared:
        shared[:] = bytes(8192)
        shared[:4] = b"SMB2"
        sequence = ctypes.c_int32.from_buffer(shared, 4)
        game = None
        model = None
        worker_log = None
        try:
            if not args.fixed or args.baseline:
                game = subprocess.Popen([str(executable)], cwd=cwd, env=env, startupinfo=startup)
            if not args.baseline:
                from generate_acceleration import AccelerationGenerator
                from generate_gait_variety import STYLES
                # Use the packaged Player mapping even if an old QA checkout exists.
                sys.path.insert(0, str(Path(__file__).resolve().with_name("motionbricks_compat")))
                import inspect_inputs, map_skeletons, convert_kimodo  # noqa: F401
                from live_retarget import PlayerPoseMapper
                import verify_player

                verify_player.MODEL = cwd / "Data/Model/mmdl/mskin/player.mskn"
                model = AccelerationGenerator(source, "burst")
                from motionbricks.io.bvh import load_bvh

                clip_path = cache / "inputs/assets/motions/soma" / STYLES["combat"][0]
                combat_clip = load_bvh(str(clip_path), model.skel)
                initial = model.step(False, 1.0 / HZ)
                mapper = PlayerPoseMapper(model.names, model.parents, model.rest_positions, model.rest_rotations,
                                          initial["positions"][0])
                worker = DirectedTrial(model, combat_clip, mapper)
                worker.step((0.0, 0.0, 0.0, 0.0, 0), 1.0 / HZ)
            if game is None:
                game = subprocess.Popen([str(executable)], cwd=cwd, env=env, startupinfo=startup)

            game_started = time.perf_counter()
            active_started = None
            seq = 0
            if args.output and model is not None:
                worker_log = output.with_suffix(".worker.csv").open("w", newline="", encoding="ascii")
                log = csv.writer(worker_log)
                log.writerow(("pose_sequence", "request_sequence", "wall_s", "requested_m_s",
                              "model_m_s", "inference_ms", "style", "facing_rad"))
            while game.poll() is None:
                now = time.perf_counter()
                if args.fixed and now - game_started > 100:
                    raise TimeoutError("Fixed input run did not exit")
                request, active = struct.unpack_from("<ii", shared, 8)
                if not active:
                    active_started = None
                elif not request & 1 and model is not None:
                    if active_started is None:
                        active_started = now
                    command = COMMAND.unpack_from(shared, 16)
                    if struct.unpack_from("<i", shared, 8)[0] == request and (
                        args.drop_at is None or now - active_started < args.drop_at
                    ):
                        actual, cost, contacts, bones = worker.step(command, 1.0 / HZ)
                        sequence.value = seq + 1
                        POSE.pack_into(shared, 36, request, actual, cost, contacts)
                        shared[52:52 + len(bones)] = bones
                        seq += 2
                        sequence.value = seq
                        if worker_log is not None:
                            log.writerow((seq, request, now - game_started, command[2], actual, cost,
                                          command[4], command[3]))
                time.sleep(max(0.0, 1.0 / HZ - (time.perf_counter() - now)))
            if game.returncode != 0:
                raise RuntimeError(f"Game exited with {game.returncode}")
            print(json.dumps({"poses_published": seq // 2, "exit_code": game.returncode}))
        finally:
            # Keep the running game available as the clip baseline if inference fails.
            del sequence
            if worker_log is not None:
                worker_log.close()
            if model is not None:
                model.close()
            if args.fixed and game is not None and game.poll() is None:
                game.terminate()
                game.wait(timeout=10)


if __name__ == "__main__":
    main()