#!/usr/bin/env python3
# The repository's open work, as issues on the local Gitea (tools/ci/):
#
#   tools/issues.py list [-l LABEL] [-m MILESTONE] [-s TEXT] [--closed | --all]
#   tools/issues.py show N
#   tools/issues.py new TITLE [-l LABEL ...] [-m MILESTONE]     the body from stdin
#   tools/issues.py comment N                                   the comment from stdin
#   tools/issues.py close N [-l LABEL ...]                      the comment from stdin
#   tools/issues.py labels
#
# The text from stdin is required, and must start arriving within a second: an agent's shell
# gives a pipe that never closes, which would otherwise block forever.
#
# The repository is the `local` remote's. Writes with the token in the macOS keychain's item
# gitea-local-issues, or GITEA_TOKEN. CI_URL is Gitea's web, http://debian.local:3000 by default.
import argparse, json, os, re, select, subprocess, sys, urllib.error, urllib.parse, urllib.request

web = os.environ.get('CI_URL', 'http://debian.local:3000')


def token():
    if os.environ.get('GITEA_TOKEN'):
        return os.environ['GITEA_TOKEN']
    found = subprocess.run(['security', 'find-generic-password', '-s', 'gitea-local-issues', '-w'],
                           capture_output=True, text=True)
    if found.returncode != 0 or not found.stdout.strip():
        sys.exit('issues.py: no Gitea token (the keychain item gitea-local-issues, or GITEA_TOKEN)')
    return found.stdout.strip()


def call(method, path, body=None):
    request = urllib.request.Request(f'{api}/{path}', method=method,
                                     data=json.dumps(body).encode() if body is not None else None,
                                     headers={'Authorization': f'token {secret}',
                                              'Content-Type': 'application/json'})
    try:
        with urllib.request.urlopen(request, timeout=30) as response:
            return json.loads(response.read() or b'null')
    except urllib.error.HTTPError as error:
        sys.exit(f'issues.py: {method} {path}: {error.code} {error.read().decode()[:300]}')


def pages(path):
    page = 1
    while True:
        batch = call('GET', f'{path}&limit=50&page={page}')
        yield from batch
        if len(batch) < 50:
            return
        page += 1


def label_ids(names):
    known = {l['name'].lower(): l['id'] for l in pages('labels?')}
    missing = [n for n in names if n.lower() not in known]
    if missing:
        sys.exit(f'issues.py: no label {", ".join(missing)} (tools/issues.py labels)')
    return [known[n.lower()] for n in names]


def milestone_id(name):
    found = [m['id'] for m in pages('milestones?state=all') if m['title'] == name]
    if not found:
        sys.exit(f'issues.py: no milestone {name}')
    return found[0]


def stdin_text():
    text = ''
    if not sys.stdin.isatty() and select.select([sys.stdin], [], [], 1)[0]:
        text = sys.stdin.read().strip()
    if not text:
        sys.exit('issues.py: the text comes from stdin')
    return text


def line(issue):
    labels = ', '.join(l['name'] for l in issue['labels'])
    closed = ' (closed)' if issue['state'] == 'closed' else ''
    return f'#{issue["number"]}{closed} {issue["title"]}' + (f'  [{labels}]' if labels else '')


parser = argparse.ArgumentParser()
commands = parser.add_subparsers(dest='command', required=True)
listing = commands.add_parser('list')
listing.add_argument('-l', '--label', action='append', default=[])
listing.add_argument('-m', '--milestone')
listing.add_argument('-s', '--search')
listing.add_argument('--closed', action='store_true')
listing.add_argument('--all', action='store_true')
commands.add_parser('show').add_argument('number', type=int)
new = commands.add_parser('new')
new.add_argument('title')
new.add_argument('-l', '--label', action='append', default=[])
new.add_argument('-m', '--milestone')
commands.add_parser('comment').add_argument('number', type=int)
closing = commands.add_parser('close')
closing.add_argument('number', type=int)
closing.add_argument('-l', '--label', action='append', default=[])
commands.add_parser('labels')
args = parser.parse_args()

remote = subprocess.run(['git', 'remote', 'get-url', 'local'], check=True, capture_output=True,
                        text=True).stdout.strip()
api = f'{web}/api/v1/repos/' + re.sub(r'\.git$', '', re.sub(r'^[a-z]+://[^/]+/', '', remote))
secret = token()

if args.command == 'list':
    query = {'type': 'issues', 'state': 'all' if args.all else 'closed' if args.closed else 'open'}
    if args.label:
        query['labels'] = ','.join(args.label)
    if args.milestone:
        query['milestones'] = args.milestone
    if args.search:
        query['q'] = args.search
    for issue in pages('issues?' + urllib.parse.urlencode(query)):
        print(line(issue))
elif args.command == 'show':
    issue = call('GET', f'issues/{args.number}')
    print(line(issue))
    if issue.get('milestone'):
        print(f'Milestone: {issue["milestone"]["title"]}')
    print(f'\n{issue["body"]}')
    for comment in pages(f'issues/{args.number}/comments?'):
        print(f'\n--- {comment["created_at"][:10]}\n{comment["body"]}')
elif args.command == 'new':
    fields = {'title': args.title, 'body': stdin_text(), 'labels': label_ids(args.label)}
    if args.milestone:
        fields['milestone'] = milestone_id(args.milestone)
    issue = call('POST', 'issues', fields)
    print(f'#{issue["number"]} {issue["html_url"]}')
elif args.command == 'comment':
    call('POST', f'issues/{args.number}/comments', {'body': stdin_text()})
elif args.command == 'close':
    call('POST', f'issues/{args.number}/comments', {'body': stdin_text()})
    if args.label:
        call('POST', f'issues/{args.number}/labels', {'labels': label_ids(args.label)})
    call('PATCH', f'issues/{args.number}', {'state': 'closed'})
elif args.command == 'labels':
    for label in pages('labels?'):
        print(label['name'])
    for milestone in pages('milestones?state=all'):
        print(f'milestone: {milestone["title"]}')
