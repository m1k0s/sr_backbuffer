#!/usr/bin/env python3
# Replays TODO.md's history into Gitea issues, in the order the items appeared (run once, on
# 2026-11-28, into m1k0s/sr_backbuffer; TODO.md was then retired for tools/issues.py):
#
#   tools/ci/todo_to_issues.py                      print the timeline, change nothing
#   tools/ci/todo_to_issues.py --apply OWNER/REPO   create the issues in OWNER/REPO, which has none
#
# Walks the commits that changed TODO.md on HEAD's first-parent line, oldest first, and tells its
# items (`- **TAG** text`, one line each) apart by text: an item kept word for word, or the most
# similar one left when the text changed. Each item becomes an issue, opened at the commit that
# added it, labelled by its section (`## ...`) and the 1.0 section's groups, with a comment for
# every later version of its text and closed when it is marked DONE, WONTDO or DEPRECATED or leaves
# the file. A change that reached the first-parent line through a merge cites the commit that made
# it on the merged branch, not the merge (Credit). The design files (TODO_*.md, on any branch)
# become comments carrying their text on the issue of the item that names them, or an issue of
# their own when none does. Gitea's API can't set dates, so every body and comment names its commit
# and date (GitHub's can't either, so this survives a transfer). Writes with a token that can write
# issues and labels: the keychain's item gitea-local-issues, or GITEA_TOKEN. CI_URL is Gitea's web,
# http://debian.local:3000 by default.
import argparse, difflib, json, os, re, subprocess, sys, urllib.error, urllib.request, zlib

web = os.environ.get('CI_URL', 'http://debian.local:3000')
statuses = ('TODO', 'DONE', 'WONTDO', 'DEPRECATED')
item_pattern = re.compile(r'^- \*\*(' + '|'.join(statuses) + r')\*\*(?: \(([0-9a-f, ]+)\))?:? (.*)$')
similar = 0.6       # the least similarity for a changed item to be the same one
related = 0.5       # the least for a removed item to point at one added in the same commit
prefix = 12         # the opening characters that make two items alike


def git(*args):
    return subprocess.run(['git', '-C', repo] + list(args), check=True, capture_output=True,
                          text=True).stdout


class Commit:
    def __init__(self, sha):
        sha_, date, subject = git('log', '-1', '--format=%H%x00%cI%x00%s', sha).strip().split('\0')
        self.sha, self.short, self.date, self.subject = sha_, sha_[:7], date, subject
        self.when = date[:10]

    def cite(self):
        return f'{self.short} ({self.when}, "{self.subject}")'


def parse(text):
    # The items, each with its section and, under a section's plain-text groups ("Legal and
    # history:"), its group.
    items, section, group = [], None, None
    for line in text.splitlines():
        if line.startswith('## '):
            section, group = line[3:].strip(), None
        elif re.match(r'^[A-Z][^-].*:$', line):
            group = line[:-1]
        else:
            match = item_pattern.match(line)
            if match and section:
                refs = [r.strip() for r in (match.group(2) or '').split(',') if r.strip()]
                items.append({'status': match.group(1), 'refs': refs, 'text': match.group(3).strip(),
                              'section': section, 'group': group})
    return items


class Item:
    def __init__(self, number):
        self.number = number        # the order of appearance, the issue's number in an empty repo
        self.versions = []          # (commit, parsed item, commit cited, commit that wrote its line)
        self.removed = None         # (commit, related item numbers, commit cited)

    def latest(self):
        return self.versions[-1][1]


def ratio(a, b):
    matcher = difflib.SequenceMatcher(None, a, b, autojunk=False)
    return matcher.ratio() if matcher.quick_ratio() >= 0.2 else 0.0


def shared_words(a, b):
    # How much of a's wording, its words of four letters or more, is in b.
    words = lambda t: set(re.findall(r'[A-Za-z_][A-Za-z0-9_]{3,}', t.lower()))
    a, b = words(a), words(b)
    return len(a & b) / len(a) if a else 0.0


def likeness(a, b):
    # How alike two items' texts are. An item rewritten when it is done usually keeps its opening
    # words ("Async present: ..."), so a shared opening of a dozen characters counts for most.
    score = ratio(a, b)
    a, b = (re.sub(r'^\(optional\) ', '', t) for t in (a, b))
    if len(os.path.commonprefix([a, b])) >= prefix and score >= 0.2:
        score = max(score, similar + (1 - similar) * score)
    return score


class Credit:
    # Who made a change that the first-parent walk saw at a merge: the commits the merge brought
    # in, asked through git blame (an item's line as it is at the merge) or their diffs (a line
    # they removed). A commit on the first-parent line is credited with its own changes.
    def __init__(self, previous, commit):
        self.commit, self.range = commit, f'{previous}..{commit.sha}'
        merge = len(git('rev-list', '--parents', '-1', commit.sha).split()) > 2
        self.brought = set(git('rev-list', '--no-merges', self.range).split()) if merge and previous else set()
        self.blames = {}

    def blame(self, sha, text):
        # The commit that last wrote the item's line at sha, if the merge brought it in.
        if sha not in self.blames:
            lines, author, self.blames[sha] = git('blame', '--porcelain', sha, '--', 'TODO.md'), None, {}
            for line in lines.splitlines():
                if re.match(r'^[0-9a-f]{40} ', line):
                    author = line.split()[0]
                elif line.startswith('\t'):
                    match = item_pattern.match(line[1:])
                    if match:
                        self.blames[sha].setdefault(match.group(3).strip(), author)
        found = self.blames[sha].get(text)
        return found if found in self.brought else None

    def added(self, text):
        # The commit that added the item, followed back through the versions of its text on the
        # merged branch to the first.
        found = self.blame(self.commit.sha, text)
        while found:
            parent = git('rev-parse', f'{found}^').strip()
            if parent not in self.brought:
                break
            scored = max(((likeness(p['text'], text), p['text'])
                          for p in parse(git('show', f'{parent}:TODO.md'))), default=(0, None))
            earlier = self.blame(parent, scored[1]) if scored[0] >= similar else None
            if not earlier:
                break
            found, text = earlier, scored[1]
        return Commit(found) if found else self.commit

    def changed(self, text):
        found = self.blame(self.commit.sha, text)
        return Commit(found) if found else self.commit

    def removed(self, text):
        # The last commit brought in that removed the item's line.
        for sha in git('rev-list', '--no-merges', self.range, '--', 'TODO.md').split() if self.brought else []:
            for line in git('show', '--format=', sha, '--', 'TODO.md').splitlines():
                match = item_pattern.match(line[1:]) if line.startswith('-') else None
                if match and match.group(3).strip() == text:
                    return Commit(sha)
        return self.commit


def replay():
    # Up to the commit that retired TODO.md for the issues.
    shas = [sha for sha in git('rev-list', '--first-parent', '--reverse', 'HEAD', '--', 'TODO.md').split()
            if subprocess.run(['git', '-C', repo, 'cat-file', '-e', f'{sha}:TODO.md']).returncode == 0]
    items, live = [], []
    for previous, sha in zip([None] + shas, shas):
        commit = Commit(sha)
        credit = Credit(previous, commit)
        new = parse(git('show', f'{sha}:TODO.md'))
        unmatched_old = list(live)
        pairs = []
        rest = []
        for parsed in new:
            same = next((i for i in unmatched_old if i.latest()['text'] == parsed['text']), None)
            if same:
                unmatched_old.remove(same)
                pairs.append((same, parsed))
            else:
                rest.append(parsed)
        # The most similar pairs first, so an item that changed a little isn't taken by one that
        # changed a lot.
        scored = sorted(((likeness(i.latest()['text'], p['text']), n, i, p) for n, p in enumerate(rest)
                         for i in unmatched_old), key=lambda s: (-s[0], s[1]))
        taken_new, taken_old = set(), set()
        for score, n, item, parsed in scored:
            if score < similar:
                break
            if n in taken_new or item.number in taken_old:
                continue
            taken_new.add(n)
            taken_old.add(item.number)
            pairs.append((item, parsed))
        added = []
        for n, parsed in enumerate(rest):
            if n not in taken_new:
                item = Item(len(items) + 1)
                items.append(item)
                added.append(item)
                pairs.append((item, parsed))
        for item, parsed in pairs:
            if not item.versions or item.latest() != parsed:
                written = credit.changed(parsed['text'])
                cited = credit.added(parsed['text']) if not item.versions else written
                item.versions.append((commit, parsed, cited, written))
        live = [item for item, _ in pairs]
        # A removed item usually went on in one this commit added or rewrote (a TODO folded into a
        # DONE, one split in several): point at the most alike.
        changed = [item for item in live if item.versions[-1][0] is commit]
        for item in unmatched_old:
            if item.number not in taken_old:
                scores = sorted(((max(likeness(item.latest()['text'], c.latest()['text']),
                                      shared_words(item.latest()['text'], c.latest()['text'])), c.number)
                                 for c in changed), reverse=True)
                near = sorted(n for score, n in scores[:4] if score >= related)
                item.removed = (commit, near, credit.removed(item.latest()['text']))
    return items


def designs(items):
    # Every version of every TODO_*.md on any branch, oldest first.
    log = git('log', '--all', '--reverse', '--date-order', '--format=commit %H', '--name-status')
    found = {}
    sha = None
    for line in log.splitlines():
        if line.startswith('commit '):
            sha = line.split()[1]
            continue
        parts = line.split('\t')
        if len(parts) >= 2 and re.fullmatch(r'TODO_[A-Za-z0-9_]+\.md', parts[-1]):
            found.setdefault(parts[-1], []).append((Commit(sha), parts[0][0]))
    for name, versions in found.items():
        owner = next((i for i in items for _, v, _, _ in i.versions if name in v['text']), None)
        if not owner:
            # Named only on a branch merged later: the item most like the line that names it.
            for sha in git('log', '--all', '--format=%H', f'-S{name}', '--', 'TODO.md').split():
                for parsed in parse(git('show', f'{sha}:TODO.md')):
                    if name in parsed['text']:
                        score, best = max(((likeness(parsed['text'], i.latest()['text']), i.number)
                                           for i in items), default=(0, None))
                        if score >= similar:
                            owner = items[best - 1]
                if owner:
                    break
        found[name] = (owner, versions)
    return found


def qualifiers(text):
    # "(optional, quality) Land a span's..." -> ['optional', 'quality'], "Land a span's...".
    match = re.match(r'^\(((?:optional|quality)(?:, [a-z]+)*)\) (.*)$', text)
    return (match.group(1).split(', '), match.group(2)) if match else ([], text)


def title(text):
    # The item's first clause, or its opening when that is short ("Async present: ..."), cut at a
    # word near 90 characters.
    text = re.sub(r'\*\*', '', qualifiers(text)[1])
    head = re.split(r'(?<=[a-z0-9`)])(?:: |\. | \()', text, maxsplit=1)[0]
    if len(head) < 30:
        head = text
    if len(head) > 90:
        head = head[:90].rsplit(' ', 1)[0].rstrip(',;:') + '…'
    return head.rstrip('.')


def area_labels(parsed):
    # The section without its aside ("API (changes after 1.0 would break users)"), or under 1.0,
    # which is a milestone, the group.
    short = lambda name: re.sub(r' \(.*\)$', '', name).replace('`', '')
    areas = [parsed['group']] if parsed['section'].startswith('1.0') else [parsed['section']]
    return [short(a) for a in areas if a] + qualifiers(parsed['text'])[0]


def status_labels(parsed):
    return [parsed['status'].lower()] if parsed['status'] in ('WONTDO', 'DEPRECATED') else []


def status_note(parsed, commit):
    refs = ', '.join(parsed['refs'])
    if parsed['status'] == 'DONE':
        return f'Marked **DONE**{" in " + refs if refs else ""}: TODO.md at {commit.cite()}.'
    return f'Marked **{parsed["status"]}**: TODO.md at {commit.cite()}.'


def events(items, design_files):
    # (commit date, phase, order, version, kind, item or design, commit cited, details), sorted
    # into one timeline by the first-parent commit: in a commit, items opened and changed, then
    # removed (pointing at those opened), then designs (on the issues opened).
    timeline = []
    for item in items:
        for n, (commit, parsed, cited, _) in enumerate(item.versions):
            timeline.append((commit.date, 0, item.number, n, 'open' if n == 0 else 'edit', item, cited, parsed))
        if item.removed:
            commit, _, cited = item.removed
            timeline.append((commit.date, 1, item.number, len(item.versions), 'remove', item, cited, None))
    for name, (owner, versions) in sorted(design_files.items()):
        for n, (commit, change) in enumerate(versions):
            # A design on a branch merged later waits for its item's issue.
            date = max(commit.date, owner.versions[0][0].date) if owner else commit.date
            timeline.append((date, 2, 0, n, 'design', (name, owner), commit, change))
    timeline.sort(key=lambda e: e[:4])
    return timeline


def design_body(name, commit, change):
    if change == 'D':
        return f'`{name}` dropped at {commit.cite()}.'
    text = git('show', f'{commit.sha}:{name}')
    verb = 'added' if change == 'A' else 'changed'
    # Gitea links a hash only with a space (or `)`, `]`, punctuation and a space) after it, so not
    # one against </summary>.
    return (f'Design `{name}` {verb} at {commit.cite()}:\n\n<details><summary>{name} at {commit.short}'
            f' </summary>\n\n{text}\n</details>')


class Gitea:
    def __init__(self, path, secret, dry):
        self.api, self.secret, self.dry = f'{web}/api/v1/repos/{path}', secret, dry
        self.labels, self.milestones = {}, {}

    def call(self, method, path, body=None):
        if self.dry:
            return {}
        data = json.dumps(body).encode() if body is not None else None
        request = urllib.request.Request(f'{self.api}/{path}', data=data, method=method, headers={
            'Authorization': f'token {self.secret}', 'Content-Type': 'application/json'})
        try:
            with urllib.request.urlopen(request, timeout=30) as response:
                return json.loads(response.read() or b'{}')
        except urllib.error.HTTPError as error:
            sys.exit(f'todo_to_issues.py: {method} {path}: {error.code} {error.read().decode()[:300]}')

    def label(self, name):
        if name not in self.labels:
            colour = '#' + format(zlib.crc32(name.encode()) & 0xffffff, '06x')
            self.labels[name] = self.call('POST', 'labels', {'name': name, 'color': colour}).get('id')
        return self.labels[name]

    def milestone(self, name):
        if name not in self.milestones:
            self.milestones[name] = self.call('POST', 'milestones', {'title': name}).get('id')
        return self.milestones[name]


def run(timeline, gitea, verbose):
    numbers = {}        # item number, or design name, -> issue number
    next_issue = [1]

    def show(line):
        if verbose:
            print(line)

    def create(heading, body, labels, milestone):
        fields = {'title': heading, 'body': body, 'labels': [gitea.label(l) for l in labels]}
        if milestone:
            fields['milestone'] = gitea.milestone(milestone)
        issue = gitea.call('POST', 'issues', fields).get('number', next_issue[0])
        next_issue[0] = issue + 1
        return issue

    def comment(issue, body):
        gitea.call('POST', f'issues/{issue}/comments', {'body': body})

    def close(issue, labels=()):
        for name in labels:
            gitea.call('POST', f'issues/{issue}/labels', {'labels': [gitea.label(name)]})
        gitea.call('PATCH', f'issues/{issue}', {'state': 'closed'})

    for _, _, _, version, kind, subject, commit, detail in timeline:
        if kind == 'open':
            item, parsed = subject, detail
            final = item.latest()
            body = f'{parsed["text"]}\n\n---\nFrom TODO.md, added at {commit.cite()}.'
            milestone = '1.0' if final['section'].startswith('1.0') else None
            issue = create(title(parsed['text']), body, area_labels(final), milestone)
            numbers[item.number] = issue
            show(f'{commit.when} {commit.short}  open  #{issue} [{parsed["status"]}] {title(parsed["text"])}')
            if parsed['status'] != 'TODO':
                # Added and marked on a merged branch: the mark cites the commit that made it.
                comment(issue, status_note(parsed, item.versions[0][3]))
                close(issue, status_labels(parsed))
                show(f'{commit.when} {commit.short}  close #{issue} {parsed["status"]} {",".join(parsed["refs"])}')
        elif kind == 'edit':
            item, parsed = subject, detail
            issue = numbers[item.number]
            previous = item.versions[version - 1][1]
            if parsed['text'] != previous['text']:
                comment(issue, f'Changed at {commit.cite()}:\n\n> {parsed["text"]}')
                gitea.call('PATCH', f'issues/{issue}', {'body': f'{parsed["text"]}\n\n---\nFrom TODO.md, '
                                                        f'added at {item.versions[0][2].cite()}; this text '
                                                        f'from {commit.short} ({commit.when}). The '
                                                        f'comments have every version.'})
                show(f'{commit.when} {commit.short}  edit  #{issue}')
            if parsed['status'] != previous['status']:
                comment(issue, status_note(parsed, commit))
                if parsed['status'] == 'TODO':
                    gitea.call('PATCH', f'issues/{issue}', {'state': 'open'})
                else:
                    close(issue, status_labels(parsed))
                show(f'{commit.when} {commit.short}  {parsed["status"]:5} #{issue}')
        elif kind == 'remove':
            item = subject
            issue = numbers[item.number]
            near = item.removed[1]
            text = f'Removed from TODO.md at {commit.cite()}.'
            if near:
                text += ' Possibly continued in ' + ', '.join(f'#{numbers[n]}' for n in near) + '.'
            comment(issue, text)
            if item.latest()['status'] == 'TODO':
                close(issue)
            show(f'{commit.when} {commit.short}  gone  #{issue}{" -> " + str([numbers[n] for n in near]) if near else ""}')
        elif kind == 'design':
            (name, owner), change = subject, detail
            if owner:
                issue = numbers[owner.number]
            else:
                issue = numbers.get(name)
                if issue is None:
                    issue = create(f'Design: {name}', f'The design in `{name}`, which no TODO.md item '
                                   f'names.\n\n---\nAdded at {commit.cite()}.', ['Designs'], None)
                    numbers[name] = issue
            comment(issue, design_body(name, commit, change))
            if change == 'D' and not owner:
                close(issue)
            show(f'{commit.when} {commit.short}  design #{issue} {name} {change}')
    return numbers


parser = argparse.ArgumentParser()
parser.add_argument('--apply', metavar='OWNER/REPO', help='create the issues there (it must have none)')
parser.add_argument('--quiet', action='store_true', help="don't print the timeline")
args = parser.parse_args()
repo = subprocess.run(['git', 'rev-parse', '--show-toplevel'], check=True, capture_output=True,
                      text=True).stdout.strip()

items = replay()
design_files = designs(items)
timeline = events(items, design_files)
if not args.apply:
    run(timeline, Gitea('', '', True), True)
    counts = {s: sum(1 for i in items if i.latest()['status'] == s and not i.removed) for s in statuses}
    print('\nlabels:', ', '.join(sorted({l for i in items for l in area_labels(i.latest()) + status_labels(i.latest())})))
    print(f'{len(items)} items, {sum(1 for i in items if i.removed)} removed; still in TODO.md: {counts}; '
          f'designs: {", ".join(design_files)}')
    sys.exit(0)

secret = os.environ.get('GITEA_TOKEN') or subprocess.run(
    ['security', 'find-generic-password', '-s', 'gitea-local-issues', '-w'],
    capture_output=True, text=True).stdout.strip()
if not secret:
    sys.exit('todo_to_issues.py: no token (the keychain item gitea-local-issues, or GITEA_TOKEN)')
gitea = Gitea(args.apply, secret, False)
if gitea.call('GET', 'issues?state=all&type=issues&limit=1'):
    sys.exit(f'todo_to_issues.py: {args.apply} has issues already')
run(timeline, gitea, not args.quiet)
