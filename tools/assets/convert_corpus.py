#!/usr/bin/env python3
"""Converts a corpus of M3G files with the working tree's m3g_to_header.py and with a baseline's, in
parallel, and says what changed.

    tools/assets/convert_corpus.py [--base REV] [--all] [--diff] [-j N] [FILTER...] [-- CONVERTER OPTIONS]
    tools/assets/convert_corpus.py                      against where the branch left master
    tools/assets/convert_corpus.py --diff bones/ eel    the files whose paths hold either, with diffs
    tools/assets/convert_corpus.py -- --flatten         both sides with --flatten
    tools/assets/convert_corpus.py --all                the slow files too

The corpus is every .m3g under the folder that SR_M3G_CORPUS names, or else git's setting, which
every worktree shares; files with the same contents count once:

    git config sr.m3gCorpus ~/path/to/content

A few files take most of the time, one of them 10 minutes: those known to take over SLOW_SECONDS
are left out, and named, unless --all or a FILTER asks for them or both sides are in the cache. The
first run of all, on a new machine, finds out which they are.

A line for each file whose header, messages or success differ, with what the converter printed for
it before (-) and after (+), then the totals, the files that don't convert, the slowest, and where
the headers are, gzipped (gunzip -c). It exits 1 if a file that the baseline converts no longer does.

Each result is kept in ~/.cache/sr_backbuffer/m3g_corpus (SR_M3G_CACHE), by the converter's source,
its options, Python's version and the corpus's files (names, sizes and times): the baseline
is converted once for every worktree, and a stopped run goes on where it was. The KEPT_SETS used
last are kept. It assumes that the converter imports the standard library alone.
"""

import argparse
import collections
import concurrent.futures
import difflib
import gzip
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CONVERTER = "tools/assets/m3g_to_header.py"
CACHE = os.path.expanduser(os.environ.get("SR_M3G_CACHE", "~/.cache/sr_backbuffer/m3g_corpus"))
TIMES = os.path.join(CACHE, "seconds.json")     # Each file's shortest conversion, by its path.
KEPT_SETS = 5       # Up to 500 MB each.
SLOW_SECONDS = 60
DIFF_LINES = 40     # Of each file's diff, with --diff.


def git(*args):
    result = subprocess.run(["git", *args], cwd=ROOT, capture_output=True)
    return result.stdout if result.returncode == 0 else None


def find_corpus():
    """The corpus's folder, its M3G files, largest first, and a digest of all it holds, as M3G files refer to others."""
    folder = os.environ.get("SR_M3G_CORPUS") or (git("config", "sr.m3gCorpus") or b"").decode().strip()
    folder = os.path.abspath(os.path.expanduser(folder)) if folder else ""
    if not os.path.isdir(folder):
        sys.exit(f"convert_corpus.py: no corpus{f' at {folder}' if folder else ''}: set SR_M3G_CORPUS, or git config sr.m3gCorpus FOLDER")
    digest = hashlib.sha256()
    files, seen = [], set()
    for parent, folders, names in os.walk(folder):
        folders.sort()
        for name in sorted(names):
            path = os.path.join(parent, name)
            if not name.lower().endswith((".m3g", ".png")) or not os.path.isfile(path):
                continue
            status = os.stat(path)
            relative = os.path.relpath(path, folder)
            digest.update(f"{relative}\0{status.st_size}\0{status.st_mtime_ns}\n".encode("utf-8", "surrogateescape"))
            if name.lower().endswith(".m3g"):
                with open(path, "rb") as f:
                    contents = hashlib.sha256(f.read()).digest()
                if contents not in seen:
                    seen.add(contents)
                    files.append((status.st_size, relative))
    return folder, [relative for _, relative in sorted(files, reverse=True)], digest.hexdigest()


def read_times():
    try:
        with open(TIMES) as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def write_times(results):
    times = read_times()
    for r in results:
        times[r["file"]] = min(r["seconds"], times.get(r["file"], r["seconds"]))
    with open(f"{TIMES}.{os.getpid()}", "w") as f:
        json.dump(times, f)
    os.replace(f.name, TIMES)


def make_set(source, options, corpus_digest):
    """The cache's folder for a converter's results, holding the converter."""
    key = hashlib.sha256(b"\0".join([source, repr(options).encode(), sys.version.encode(), corpus_digest.encode()])).hexdigest()[:16]
    folder = os.path.join(CACHE, key)
    os.makedirs(folder, exist_ok=True)
    script = os.path.join(folder, "m3g_to_header.py")
    if not os.path.exists(script):
        with open(f"{script}.{os.getpid()}", "wb") as f:
            f.write(source)
        os.replace(f.name, script)
    os.utime(folder)
    return folder


def result_folder(folder, relative):
    return os.path.join(folder, hashlib.sha256(relative.encode("utf-8", "surrogateescape")).hexdigest()[:16])


def convert(folder, corpus, relative, options):
    """A file's result, from the cache or converted: its log, seconds, whether it converted, and its header's path."""
    target = result_folder(folder, relative)
    if not os.path.exists(target):
        # Whole or not there, for a run that is stopped and for two at once.
        partial = tempfile.mkdtemp(prefix="partial_", dir=folder)
        try:
            start = time.monotonic()
            run = subprocess.run([sys.executable, os.path.join(folder, "m3g_to_header.py"), *options, "--out", ".", os.path.join(corpus, relative)],
                                 cwd=partial, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding="utf-8", errors="replace")
            if run.returncode < 0:
                raise RuntimeError(f"{relative}: the converter was killed by signal {-run.returncode}")
            log = run.stdout.replace(corpus + os.sep, "").splitlines()
            if any(line.startswith("Traceback ") for line in log):
                log = [f"crashed: {log[-1]}"]     # Without the line numbers, which any edit moves.
            result = {"file": relative, "log": log, "seconds": time.monotonic() - start, "ok": run.returncode == 0,
                      "header": None, "digest": None}
            for name in [name for name in os.listdir(partial) if name.endswith(".h")]:
                with open(os.path.join(partial, name), "rb") as f:
                    text = f.read()
                os.remove(f.name)
                if result["ok"]:
                    result["header"], result["digest"] = name + ".gz", hashlib.sha256(text).hexdigest()
                    with gzip.open(f"{f.name}.gz", "wb", compresslevel=1) as z:
                        z.write(text)
            with open(os.path.join(partial, "result.json"), "w") as f:
                json.dump(result, f)
            try:
                os.rename(partial, target)
            except OSError:
                if not os.path.exists(target):
                    raise
        finally:
            shutil.rmtree(partial, ignore_errors=True)
    with open(os.path.join(target, "result.json")) as f:
        result = json.load(f)
    if result["header"]:
        result["header"] = os.path.join(target, result["header"])
    return result


def read(path):
    if path is None:
        return []
    with gzip.open(path, "rt", encoding="utf-8", errors="replace") as f:
        return f.read().splitlines()


def compare(old, new, show_diff):
    """Prints how a file's results differ; returns what changed, or None."""
    if old["ok"] != new["ok"]:
        what = "converts now" if new["ok"] else "NO LONGER CONVERTS"
    elif old["digest"] != new["digest"]:
        what = "header"
    elif old["log"] != new["log"]:
        what = "messages alone"
    else:
        return None
    old_text, new_text = (read(old["header"]), read(new["header"])) if what == "header" else ([], [])
    print(f"{new['file']}: {what}" + (f" ({len(old_text)} lines, now {len(new_text)})" if what == "header" else ""))
    for sign, lines, others in (("-", old["log"], new["log"]), ("+", new["log"], old["log"])):
        for line in lines:
            if line not in others:
                print(f"    {sign} {line.strip()}")
    if show_diff and what == "header":
        diff = list(difflib.unified_diff(old_text, new_text, old["header"], new["header"], n=1, lineterm=""))
        for line in diff[:DIFF_LINES]:
            print(f"    {line[:200]}")
        if len(diff) > DIFF_LINES:
            print(f"    ... {len(diff) - DIFF_LINES} more lines")
    return what


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--base", metavar="REV", help="the baseline's revision (default: where HEAD left master)")
    parser.add_argument("--all", action="store_true", help=f"the files that take over {SLOW_SECONDS} s too")
    parser.add_argument("--diff", action="store_true", help=f"the first {DIFF_LINES} lines of each header's diff")
    parser.add_argument("-j", type=int, default=os.cpu_count() or 4, metavar="N", help="conversions at once (default: the cores)")
    parser.add_argument("filters", nargs="*", metavar="FILTER", help="converts the files whose paths hold any of these")
    args, options = sys.argv[1:], []
    if "--" in args:
        args, options = args[:args.index("--")], args[args.index("--") + 1:]
    args = parser.parse_args(args)

    base = args.base or (git("merge-base", "master", "HEAD") or b"").decode().strip()
    old_source = git("show", f"{base}:{CONVERTER}") if base else None
    if old_source is None:
        sys.exit(f"convert_corpus.py: no {CONVERTER} at {base or 'the merge base with master'}")
    with open(os.path.join(ROOT, CONVERTER), "rb") as f:
        new_source = f.read()
    corpus, files, digest = find_corpus()
    files = [f for f in files if not args.filters or any(text in f for text in args.filters)]
    if not files:
        sys.exit(f"convert_corpus.py: no M3G file in {corpus} matches")
    old_set, new_set = make_set(old_source, options, digest), make_set(new_source, options, digest)
    times = read_times()
    slow = [f for f in files if times.get(f, 0) > SLOW_SECONDS and not all(os.path.exists(result_folder(s, f)) for s in (old_set, new_set))]
    if slow and not args.all and not args.filters:
        print(f"left out, as they take over {SLOW_SECONDS} s (--all converts them): " + ", ".join(slow))
        files = [f for f in files if f not in slow]
    files.sort(key=lambda f: -times.get(f, SLOW_SECONDS))    # The longest first, and those not timed yet, by size.
    print(f"{len(files)} files, {base[:12]} against the working tree"
          + (", whose converters are the same" if old_set == new_set else ""))

    start = time.monotonic()
    changed, results = {}, []
    with concurrent.futures.ThreadPoolExecutor(args.j) as pool:
        pairs, waiting = {}, {}
        for relative in files:
            new = pool.submit(convert, new_set, corpus, relative, options)
            pairs[relative] = (new, new if old_set == new_set else pool.submit(convert, old_set, corpus, relative, options))
            for future in set(pairs[relative]):
                waiting[future] = relative
        try:
            for future in concurrent.futures.as_completed(waiting):
                new, old = pairs[waiting[future]]
                if not (new.done() and old.done()) or waiting[future] in changed:
                    continue
                results.append(new.result())
                changed[waiting[future]] = compare(old.result(), new.result(), args.diff)
                if len(results) % 50 == 0:
                    print(f"  {len(results)} of {len(files)} compared, {time.monotonic() - start:.0f} s")
        except BaseException:
            for future in waiting:
                future.cancel()
            raise
        finally:
            write_times(results)

    changes = collections.Counter(changed.values())
    unchanged = changes.pop(None, 0)
    print(f"{unchanged} unchanged" + "".join(f", {count} {what}" for what, count in sorted(changes.items()))
          + f", in {time.monotonic() - start:.0f} s")
    failed = [r for r in results if not r["ok"]]
    if failed:
        print(f"{len(failed)} not converted by the working tree:")
        for r in failed:
            print(f"    {r['file']}: {r['log'][-1].split(': ', 1)[-1] if r['log'] else 'no message'}")
    print("slowest: " + ", ".join(f"{r['file']} {r['seconds']:.0f} s" for r in sorted(results, key=lambda r: -r["seconds"])[:3]))
    print(f"baseline's headers: {old_set}\nworking tree's:     {new_set}")

    sets = sorted((entry for entry in os.scandir(CACHE) if entry.is_dir()), key=lambda entry: -entry.stat().st_mtime)
    for entry in sets[KEPT_SETS:]:
        shutil.rmtree(entry.path, ignore_errors=True)
    sys.exit(1 if changes["NO LONGER CONVERTS"] else 0)


if __name__ == "__main__":
    # Each line as it comes, into a pipe or a file too, for whoever follows the output.
    sys.stdout.reconfigure(line_buffering=True)
    main()
