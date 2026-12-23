#!/usr/bin/env python3
"""Publishes the API wiki: regenerates it from master into a clone of the wiki, commits and pushes.

Usage: tools/land_wiki.py [--wiki DIR] [--no-push] [--force]

Run it in the main checkout on master, by hand when the headers' docs have changed enough to be
worth it; GitHub's wiki is updated by .github/workflows/wiki.yml, started by hand.

  --wiki DIR   A clone of the wiki (default ../sr_backbuffer.wiki, beside the checkout). Its
               origin says which host it is: the pages link to that host's copy of the source.
  --no-push    Commit, but leave the push to you (git -C DIR show, then git -C DIR push).
  --force      Commit even when only the commit the pages name has changed.

It refuses a wiki clone with uncommitted changes, uncommitted changes to the headers, the guides
or the docs tool, and a HEAD that isn't the host's master: the pages link to lines at HEAD, which the host
must have.
"""
import argparse
import collections
import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOXYGEN2MD = os.path.join("tools", "docs", "doxygen2md.py")
# The folders whose changes alter the pages: doxygen2md.py's HEADER_FOLDERS and GUIDES', the tool
# and its config.
SOURCES = ["lib", "platforms/common", "docs", "tools/docs"]
# The source link for a host other than GitHub, whose link is doxygen2md.py's default.
GITEA_SOURCE_LINK = "{host}/src/commit/{{commit}}/{{path}}#L{{line}}"
# A commit as the pages name it: in full in links, its first 8 digits in text.
COMMIT = re.compile(r"\b[0-9a-f]{8}(?:[0-9a-f]{32})?\b")


def git(*args, cwd=REPO, check=True):
    result = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True)
    if check and result.returncode != 0:
        sys.exit(f"git {' '.join(args)}: {result.stderr.strip()}")
    return result.stdout.strip()


def repo_url(wiki_url):
    """The repository's URL from its wiki's: name.wiki.git is name.git's wiki."""
    if not re.search(r"\.wiki(\.git)?$", wiki_url):
        sys.exit(f"{wiki_url}: not a wiki's URL (name.wiki.git)")
    return re.sub(r"\.wiki(\.git)?$", ".git", wiki_url)


def source_link(url):
    """doxygen2md.py's --source-link for the host url is on, or None for its default (GitHub)."""
    if "github.com" in url:
        return None
    # ssh://git@host:2222/owner/name.git or git@host:owner/name.git: the local Gitea's web UI is
    # on port 3000 (tools/ci). An https:// URL is the web UI's own.
    m = re.match(r"(?:[a-z]+://)?(?:[^@/]+@)?([^:/]+)(?::\d+)?[:/](.+?)(?:\.git)?$", url)
    if not m:
        sys.exit(f"{url}: can't tell the host's web address")
    host = f"https://{m.group(1)}" if url.startswith("https://") else f"http://{m.group(1)}:3000"
    return GITEA_SOURCE_LINK.format(host=f"{host}/{m.group(2)}")


def shown(url):
    """url without the credentials it may carry, such as CI's token."""
    return re.sub(r"//[^@/]+@", "//", url)


def only_commits_changed(wiki):
    """Whether the staged changes do no more than name another commit."""
    if git("diff", "--cached", "--name-only", "--diff-filter=ADR", cwd=wiki):
        return False    # a page was added, removed or renamed
    lines = collections.Counter()
    for line in git("diff", "--cached", "-U0", cwd=wiki).splitlines():
        if line.startswith(("---", "+++")) or not line.startswith(("-", "+")):
            continue
        lines[COMMIT.sub("C", line[1:])] += 1 if line[0] == "+" else -1
    return not any(lines.values())


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--wiki", default=os.path.join(os.path.dirname(REPO), "sr_backbuffer.wiki"))
    parser.add_argument("--no-push", action="store_true")
    parser.add_argument("--force", action="store_true")
    args = parser.parse_args()
    wiki = os.path.abspath(args.wiki)

    if not os.path.isdir(os.path.join(wiki, ".git")):
        sys.exit(f"{wiki}: not a clone of the wiki (git clone <the repository's URL as name.wiki.git> {wiki})")
    if git("status", "--porcelain", cwd=wiki):
        sys.exit(f"{wiki} has uncommitted changes")
    if git("status", "--porcelain", "--", *SOURCES):
        sys.exit(f"uncommitted changes in {', '.join(SOURCES)}: the pages would describe what isn't committed")

    wiki_url = git("remote", "get-url", "origin", cwd=wiki)
    url = repo_url(wiki_url)
    head = git("rev-parse", "HEAD")
    master = git("ls-remote", url, "refs/heads/master").split("\t")[0]
    if head != master:
        sys.exit(f"HEAD {head[:8]} isn't the host's master ({master[:8] or 'none'}): check out master "
                 "and bring it up to date, or push it")

    print(f"pulling {wiki}")
    git("pull", "--ff-only", "--quiet", cwd=wiki)
    command = [sys.executable, "-I", os.path.join(REPO, DOXYGEN2MD), wiki]
    link = source_link(url)
    if link:
        command += ["--source-link", link]
    if subprocess.run(command, cwd=REPO).returncode != 0:
        sys.exit("doxygen2md.py failed: the wiki is left as it made it (git -C WIKI checkout . to undo)")

    git("add", "-A", cwd=wiki)
    if not git("diff", "--cached", "--name-only", cwd=wiki):
        print("the wiki is up to date")
        return
    if only_commits_changed(wiki) and not args.force:
        git("reset", "--quiet", "--hard", cwd=wiki)
        print("only the commit the pages name would change: nothing committed (--force to commit anyway)")
        return
    print(git("diff", "--cached", "--stat", cwd=wiki).splitlines()[-1].strip())
    git("commit", "--quiet", "-m", f"Generated from sr_backbuffer {head[:8]} by {DOXYGEN2MD}", cwd=wiki)
    if args.no_push:
        print(f"committed, not pushed: git -C {wiki} show --stat, then git -C {wiki} push")
        return
    print(f"pushing to {shown(wiki_url)}")
    git("push", "--quiet", "origin", "HEAD", cwd=wiki)
    print(f"pushed {git('rev-parse', '--short', 'HEAD', cwd=wiki)}")


if __name__ == "__main__":
    sys.stdout.reconfigure(line_buffering=True)
    main()
