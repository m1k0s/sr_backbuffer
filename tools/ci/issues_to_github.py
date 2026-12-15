#!/usr/bin/env python3
"""Moves the issues labelled to_github from the local Gitea to GitHub: a one-off import.

  tools/issues.py export EXPORT
  tools/ci/issues_to_github.py EXPORT COMMIT_MAP OUT                  dry run: writes OUT, no network
  tools/ci/issues_to_github.py EXPORT COMMIT_MAP OUT --run OWNER/REPO --project N
                                                                      imports, then writes OUT

EXPORT is tools/issues.py export's folder; COMMIT_MAP is git filter-repo's commit-map, from the
history rewrite. The issues that carry to_github get the numbers 1 and on, in their old order,
on a repository that has no issues or pull requests yet. Each body and comment opens with its
author and date; a closed issue is closed, with its closing date in the body. Labels and
milestones come across, created where missing; to_github and the status/ labels do not. An open
issue goes on the owner's Project number N with its status/ label as the Status field
(status/in_progress: "In progress"), whose options must exist.

Text is rewritten: #N and "issue N" to the new number, or "old issue N" for an issue that stays
behind; a commit hash written before the rewrite to its new hash, at the same length. Hashes in
text written after the rewrite (--rewritten-at, the commit map's time by default) are already
new, or name old commits on purpose, and are left alone.

OUT gets each issue as it will read (NNNN.md, the new number), numbers.json (old to new),
status.json and report.txt: every rewrite that wants a look (all-digit hashes, hashes that
match no commit, ambiguous ones) and the request count. Read it before --run.

--run uses gh (signed in with the repo and project scopes) and refuses a public repository. It
paces the requests that create content (--interval seconds apart; GitHub allows about 500 an
hour) and can be run again after a failure: it reads what each issue on GitHub already has and
adds only what is missing. Nobody may open an issue or a pull request on the repository while
it runs, or the numbers shift: it stops at the first number that is not the expected one.
"""
# Details behind the help above:
# - Comments are compared with GitHub's by count: the import is the only writer, so the first n
#   comments are the first n of the export. A POST that failed after GitHub stored it is caught
#   the same way on the next pass, and nothing is posted twice.
# - Hex tokens of 7 to 40 characters are looked up as prefixes of the old commits. An all-digit
#   token that matches is rewritten too (decimal numbers can look like short hashes) but listed
#   in the report; one that matches several commits, or a dropped commit (mapped to zeros), is
#   left as it is and listed. A hash GitHub doesn't hold renders as plain text.

import argparse
import datetime
import json
import os
import re
import subprocess
import sys
import time

MIGRATION_LABEL = 'to_github'
STATUS_PREFIX = 'status/'
ZERO = '0' * 40

ISSUE_REF = re.compile(r'(?<![\w&/#])#(\d+)\b')
# "issue 12", "Issues 12, 34 and 56", "issues 12 or 34".
PLAIN_REF = re.compile(r'(?<![Oo]ld )\b([Ii]ssues?) '
                       r'(\d+(?:(?:, and |, | and | or )\d+)*)\b(?![.,]\d)')
HEX = re.compile(r'(?<![0-9A-Za-z/._#-])([0-9a-f]{7,40})(?![0-9A-Za-z_-])')


def load_export(folder):
    issues = []
    for name in sorted(os.listdir(os.path.join(folder, 'issues'))):
        with open(os.path.join(folder, 'issues', name), encoding='utf-8') as f:
            issues.append(json.load(f))
    issues.sort(key=lambda i: i['number'])
    with open(os.path.join(folder, 'labels.json'), encoding='utf-8') as f:
        labels = json.load(f)
    with open(os.path.join(folder, 'milestones.json'), encoding='utf-8') as f:
        milestones = json.load(f)
    return issues, labels, milestones


def load_commit_map(path):
    old_to_new = {}
    with open(path, encoding='utf-8') as f:
        for line in f:
            parts = line.split()
            if len(parts) == 2 and parts[0] != 'old':
                old_to_new[parts[0]] = parts[1]
    return old_to_new


def parse_time(text):
    return datetime.datetime.strptime(text, '%Y-%m-%dT%H:%M:%SZ').replace(
        tzinfo=datetime.timezone.utc)


def show_time(text):
    return parse_time(text).strftime('%Y-%m-%d %H:%M UTC')


class Rewriter:
    def __init__(self, new_numbers, old_to_new, rewritten_at):
        self.new_numbers = new_numbers
        self.old_to_new = old_to_new
        self.new_hashes = set(old_to_new.values())
        self.rewritten_at = rewritten_at
        # Short hashes are looked up by their first 7 characters, then by prefix.
        self.by_prefix = {}
        for old in old_to_new:
            self.by_prefix.setdefault(old[:7], []).append(old)
        self.notes = []

    def note(self, where, text):
        self.notes.append(f'{where}: {text}')

    def issue(self, old, where, plain=False):
        if old in self.new_numbers:
            return f'#{self.new_numbers[old]}'
        self.note(where, f'issue {old} stays behind')
        return f'old issue {old}' if not plain else f'old {old}'

    def commit(self, match, where):
        token = match.group(1)
        olds = [o for o in self.by_prefix.get(token[:7], []) if o.startswith(token)]
        if not olds:
            if not token.isdigit() and not any(n.startswith(token) for n in self.new_hashes):
                self.note(where, f'{token} matches no commit (left as it is)')
            return token
        if len(olds) > 1:
            self.note(where, f'{token} matches {len(olds)} commits (left as it is)')
            return token
        new = self.old_to_new[olds[0]]
        if new == ZERO:
            self.note(where, f'{token} is a dropped commit (left as it is)')
            return token
        if token.isdigit():
            self.note(where, f'all-digit {token} taken as a commit: {new[:len(token)]}')
        return new[:max(7, len(token))]

    def text(self, text, written, where):
        def plain(m):
            word, numbers = m.group(1), m.group(2)
            if numbers.isdigit() and int(numbers) not in self.new_numbers:
                self.note(where, f'issue {numbers} stays behind')
                return f'{"Old" if word[0] == "I" else "old"} {word.lower()} {numbers}'
            return word + ' ' + re.sub(
                r'\d+', lambda n: self.issue(int(n.group(0)), where, plain=True), numbers)
        text = ISSUE_REF.sub(lambda m: self.issue(int(m.group(1)), where), text)
        text = PLAIN_REF.sub(plain, text)
        if parse_time(written) < self.rewritten_at:
            text = HEX.sub(lambda m: self.commit(m, where), text)
        return text


def convert(issues, old_to_new, rewritten_at):
    moving = [i for i in issues if MIGRATION_LABEL in i['labels']]
    new_numbers = {i['number']: n for n, i in enumerate(moving, 1)}
    rewriter = Rewriter(new_numbers, old_to_new, rewritten_at)
    converted = []
    for issue in moving:
        new = new_numbers[issue['number']]
        where = f'#{new} (old {issue["number"]})'
        header = f'*Opened by {issue["author"]} on {show_time(issue["created"])} ' \
                 f'(old issue {issue["number"]}).'
        if issue['state'] == 'closed' and issue['closed']:
            header += f' Closed on {show_time(issue["closed"])}.'
        header += '*'
        body = rewriter.text(issue['body'] or '', issue['created'], where).strip()
        comments = []
        for c in issue['comments']:
            text = rewriter.text(c['body'] or '', c['created'], where).strip()
            comments.append(f'*{c["author"]}, {show_time(c["created"])}.*\n\n{text}')
        labels = [l for l in issue['labels']
                  if l != MIGRATION_LABEL and not l.startswith(STATUS_PREFIX)]
        status = next((l[len(STATUS_PREFIX):].replace('_', ' ').capitalize()
                       for l in issue['labels'] if l.startswith(STATUS_PREFIX)), None)
        converted.append({
            'number': new,
            'old': issue['number'],
            'title': rewriter.text(issue['title'], issue['created'], where),
            'body': f'{header}\n\n{body}' if body else header,
            'comments': comments,
            'labels': labels,
            'milestone': issue['milestone'],
            'closed': issue['state'] == 'closed',
            'status': status if issue['state'] == 'open' else None,
        })
    return converted, new_numbers, rewriter.notes


def write_out(out, converted, new_numbers, notes, request_count):
    os.makedirs(out, exist_ok=True)
    for issue in converted:
        with open(os.path.join(out, f'{issue["number"]:04}.md'), 'w', encoding='utf-8') as f:
            f.write(f'# {issue["title"]}\n\n')
            meta = [f'labels: {", ".join(issue["labels"]) or "none"}',
                    f'milestone: {issue["milestone"] or "none"}',
                    'closed' if issue['closed'] else f'open, {issue["status"]}']
            f.write(f'<!-- {"; ".join(meta)} -->\n\n{issue["body"]}\n')
            for c in issue['comments']:
                f.write(f'\n---\n\n{c}\n')
    with open(os.path.join(out, 'numbers.json'), 'w', encoding='utf-8') as f:
        json.dump({str(o): n for o, n in new_numbers.items()}, f, indent=1)
        f.write('\n')
    with open(os.path.join(out, 'status.json'), 'w', encoding='utf-8') as f:
        json.dump({str(i['number']): i['status'] for i in converted if i['status']}, f,
                  indent=1)
        f.write('\n')
    with open(os.path.join(out, 'report.txt'), 'w', encoding='utf-8') as f:
        closed = sum(i['closed'] for i in converted)
        f.write(f'{len(converted)} issues ({len(converted) - closed} open, {closed} closed), '
                f'{sum(len(i["comments"]) for i in converted)} comments: '
                f'{request_count} requests that create content.\n')
        longest = max(len(t) for i in converted for t in [i['body']] + i['comments'])
        f.write(f'Longest body or comment: {longest} characters (GitHub takes 65536).\n\n')
        for line in sorted(set(notes), key=lambda l: (int(l[1:l.index(' ')]), l)):
            f.write(line + '\n')


class Retry(Exception):
    pass


def gh(method, path, payload=None, quiet_404=False):
    command = ['gh', 'api', '-X', method, path, '-H', 'Accept: application/vnd.github+json']
    if payload is not None:
        command += ['--input', '-']
    result = subprocess.run(command, input=json.dumps(payload) if payload is not None else None,
                            capture_output=True, text=True)
    if result.returncode:
        error = result.stderr + result.stdout
        if quiet_404 and 'HTTP 404' in error:
            return None
        if any(s in error for s in ('rate limit', 'HTTP 403', 'HTTP 429', 'HTTP 5', 'timeout')):
            raise Retry(error.strip())
        sys.exit(f'{method} {path} failed: {error.strip()}')
    return json.loads(result.stdout) if result.stdout.strip() else None


def gh_all(path):
    items, page = [], 1
    while True:
        batch = gh('GET', f'{path}{"&" if "?" in path else "?"}per_page=100&page={page}')
        items += batch
        if len(batch) < 100:
            return items
        page += 1


def graphql(query, **variables):
    result = subprocess.run(['gh', 'api', 'graphql', '--input', '-'],
                            input=json.dumps({'query': query, 'variables': variables}),
                            capture_output=True, text=True)
    error = result.stderr + result.stdout
    if result.returncode or '"errors"' in result.stdout:
        if any(s in error for s in ('rate limit', 'HTTP 403', 'HTTP 429', 'HTTP 5', 'timeout')):
            raise Retry(error.strip())
        sys.exit(f'GraphQL failed: {error.strip()}')
    return json.loads(result.stdout)['data']


class Importer:
    def __init__(self, repo, project_number, interval):
        self.repo = repo
        self.project_number = project_number
        self.interval = interval

    def project(self, converted):
        """Finds the Project, its Status field and an option for every status the issues use."""
        data = graphql('query($login: String!, $n: Int!) { user(login: $login) { projectV2(number:'
                       ' $n) { id field(name: "Status") { ... on ProjectV2SingleSelectField {'
                       ' id options { id name } } } } } }',
                       login=self.repo.split('/')[0], n=self.project_number)
        project = data['user']['projectV2']
        if not project or not project['field']:
            sys.exit(f'Project {self.project_number} or its Status field is missing.')
        self.project_id = project['id']
        self.status_field = project['field']['id']
        self.status_options = {o['name']: o['id'] for o in project['field']['options']}
        missing = {i['status'] for i in converted if i['status']} - set(self.status_options)
        if missing:
            sys.exit(f'The Status field has no option {", ".join(sorted(missing))}.')

    def set_status(self, node_id, status):
        # Adding an item that is already on the Project returns it, so a rerun adds nothing.
        item = graphql('mutation($p: ID!, $c: ID!) { addProjectV2ItemById(input: {projectId: $p,'
                       ' contentId: $c}) { item { id } } }',
                       p=self.project_id, c=node_id)['addProjectV2ItemById']['item']['id']
        graphql('mutation($p: ID!, $i: ID!, $f: ID!, $o: String!) {'
                ' updateProjectV2ItemFieldValue(input: {projectId: $p, itemId: $i, fieldId: $f,'
                ' value: {singleSelectOptionId: $o}}) { projectV2Item { id } } }',
                p=self.project_id, i=item, f=self.status_field, o=self.status_options[status])
        time.sleep(self.interval)

    def create(self, method, path, payload):
        result = gh(method, f'repos/{self.repo}/{path}', payload)
        time.sleep(self.interval)
        return result

    def preflight(self, converted):
        info = gh('GET', f'repos/{self.repo}')
        if not info['private']:
            sys.exit(f'{self.repo} is public: the import runs while it is private.')
        existing = gh_all(f'repos/{self.repo}/issues?state=all&direction=asc&sort=created')
        for item in existing:
            n = item['number']
            if 'pull_request' in item or n > len(converted) or \
                    item['title'] != converted[n - 1]['title']:
                sys.exit(f'{self.repo} already has #{n} ("{item["title"]}"), which the import '
                         f'did not make.')

    def labels_and_milestones(self, labels, milestones, converted):
        used = {l for i in converted for l in i['labels']}
        have = {l['name'].lower() for l in gh_all(f'repos/{self.repo}/labels')}
        for label in labels:
            if label['name'] in used and label['name'].lower() not in have:
                self.create('POST', 'labels', {'name': label['name'], 'color': label['color'],
                                               'description': label['description'][:100]})
        used = {i['milestone'] for i in converted if i['milestone']}
        have = {m['title']: m['number']
                for m in gh_all(f'repos/{self.repo}/milestones?state=all')}
        for m in milestones:
            if m['title'] in used and m['title'] not in have:
                payload = {'title': m['title'], 'description': m['description'],
                           'state': m['state']}
                if m['due']:
                    payload['due_on'] = m['due']
                have[m['title']] = self.create('POST', 'milestones', payload)['number']
        return have

    def issue(self, issue, milestone_numbers):
        n = issue['number']
        on_github = gh('GET', f'repos/{self.repo}/issues/{n}', quiet_404=True)
        if on_github is None:
            payload = {'title': issue['title'], 'body': issue['body'], 'labels': issue['labels']}
            if issue['milestone']:
                payload['milestone'] = milestone_numbers[issue['milestone']]
            on_github = self.create('POST', 'issues', payload)
            if on_github['number'] != n:
                sys.exit(f'GitHub made #{on_github["number"]} for what should be #{n}: '
                         f'something else took a number. Stopping.')
        elif on_github['title'] != issue['title'] or 'pull_request' in on_github:
            sys.exit(f'#{n} on GitHub is "{on_github["title"]}", not "{issue["title"]}".')
        for text in issue['comments'][on_github['comments']:]:
            self.create('POST', f'issues/{n}/comments', {'body': text})
        if issue['closed'] and on_github['state'] != 'closed':
            self.create('PATCH', f'issues/{n}', {'state': 'closed', 'state_reason': 'completed'
                                                 if 'wontdo' not in issue['labels']
                                                 else 'not_planned'})
        if issue['status']:
            self.set_status(on_github['node_id'], issue['status'])

    def run(self, converted, labels, milestones):
        self.preflight(converted)
        self.project(converted)
        milestone_numbers = self.labels_and_milestones(labels, milestones, converted)
        for issue in converted:
            while True:
                try:
                    self.issue(issue, milestone_numbers)
                    break
                except Retry as e:
                    print(f'#{issue["number"]}: {e.args[0].splitlines()[0]}; '
                          f'retrying in 2 minutes', file=sys.stderr)
                    time.sleep(120)
            print(f'#{issue["number"]} (old {issue["old"]}) done', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('export')
    parser.add_argument('commit_map')
    parser.add_argument('out')
    parser.add_argument('--run', metavar='OWNER/REPO')
    parser.add_argument('--rewritten-at', metavar='ISO_TIME',
                        help='when the history was rewritten (default: the commit map\'s time)')
    parser.add_argument('--project', type=int, metavar='N',
                        help='the owner\'s Project for the open issues\' status (with --run)')
    parser.add_argument('--interval', type=float, default=8.0,
                        help='seconds between requests that create content (default 8)')
    args = parser.parse_args()
    if args.run and not args.project:
        parser.error('--run needs --project')

    issues, labels, milestones = load_export(args.export)
    old_to_new = load_commit_map(args.commit_map)
    if args.rewritten_at:
        rewritten_at = datetime.datetime.fromisoformat(args.rewritten_at.replace('Z', '+00:00'))
    else:
        rewritten_at = datetime.datetime.fromtimestamp(os.path.getmtime(args.commit_map),
                                                       datetime.timezone.utc)
    converted, new_numbers, notes = convert(issues, old_to_new, rewritten_at)
    request_count = sum(1 + len(i['comments']) + i['closed'] + bool(i['status'])
                        for i in converted)
    write_out(args.out, converted, new_numbers, notes, request_count)
    print(f'{len(converted)} issues, {request_count} requests; rewritten at '
          f'{rewritten_at:%Y-%m-%d %H:%M:%S} UTC; see {os.path.join(args.out, "report.txt")}')
    if args.run:
        Importer(args.run, args.project, args.interval).run(converted, labels, milestones)


if __name__ == '__main__':
    # Each line as it comes, into a pipe or a file too, for whoever follows the output.
    sys.stdout.reconfigure(line_buffering=True)
    main()
