"""Bounded local watcher: produce an offline report after one NPC capture."""
import argparse
import json
import time
from pathlib import Path
from analyze_npc_transitions import analyze, read_jsonl, write_html


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('recording', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--timeout', type=float, default=1200)
    args = parser.parse_args()
    deadline = time.monotonic() + min(3600, max(1, args.timeout))
    started = None
    while time.monotonic() < deadline:
        if args.recording.exists() and args.recording.stat().st_size:
            if started is None:
                started = time.monotonic()
            if time.monotonic() - started >= 105:
                break
        time.sleep(2)
    if started is None:
        print('No capture appeared before timeout; no animation judgment made.')
        return
    records, malformed = read_jsonl([args.recording])
    report = analyze(records)
    report['skipped']['malformed_json_lines'] = malformed
    report['recording'] = str(args.recording)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.with_suffix('.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    write_html(report, args.output.with_suffix('.html'))
    print(json.dumps({k: report[k] for k in ('status', 'frames', 'actors')}, indent=2))


if __name__ == '__main__':
    main()
