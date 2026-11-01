"""Align directional loops to the forward clip's left/right contact phases."""
import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_mixamo
import make_player_run_hybrid
import retarget_dual_sword_arms


def map_phase(phase, reference_left, reference_right, source_left, source_right):
    relative = (phase - reference_left) % 1.0
    reference_span = (reference_right - reference_left) % 1.0
    source_span = (source_right - source_left) % 1.0
    if not 0.05 < reference_span < 0.95 or not 0.05 < source_span < 0.95:
        raise ValueError("Contacts do not describe alternating feet")
    if relative < reference_span:
        return (source_left + relative / reference_span * source_span) % 1.0
    return (source_right + (relative - reference_span) / (1.0 - reference_span) * (1.0 - source_span)) % 1.0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", type=Path, required=True)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--cycle-report", type=Path, required=True)
    parser.add_argument("--skeleton", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--name", required=True)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    cycles = json.loads(args.cycle_report.read_text(encoding="utf-8"))
    def markers(path):
        row = next(row for row in cycles if Path(row["clip"]).resolve() == path.resolve())
        contacts = [row["feet"][side]["contact_entries"] for side in ("L", "R")]
        if any(len(entries) != 1 for entries in contacts):
            raise ValueError("Exactly one contact per foot and cycle is required")
        return contacts[0][0], contacts[1][0]
    mapping = (*markers(args.reference), *markers(args.source))
    for phase, expected in ((mapping[0], mapping[2]), (mapping[1], mapping[3])):
        if abs(map_phase(phase, *mapping) - expected) > 1e-6:
            raise ValueError("Contact alignment failed")
    reference, duration = make_player_run_hybrid.read_clip(args.reference)
    source, source_duration = make_player_run_hybrid.read_clip(args.source)
    if reference.keys() != source.keys():
        raise ValueError("Directional tracks differ")
    times = [key[0] for key in next(iter(reference.values())) if key[0] < duration]
    tracks = {}
    for index, keys in source.items():
        output = [(time, *make_player_run_hybrid.sample(keys, map_phase(time / duration, *mapping) * source_duration))
                  for time in times]
        output.append((duration, *output[0][1:]))
        tracks[index] = output
    bones = import_mixamo.read_skeleton(args.skeleton)
    payload = retarget_dual_sword_arms.encode(tracks, duration, args.name, len(bones))
    import_mixamo.validate_clip(payload, args.name, len(bones))
    with args.output.open("xb") as file:
        file.write(payload)
    print("ALIGNED_LOOP", args.output, "duration", duration, "contacts", mapping)


if __name__ == "__main__":
    main()
