#!/usr/bin/env python3
"""The repository's open work, as issues on the local Gitea (tools/ci/).

  tools/issues.py list [-l LABEL ...] [-x LABEL ...] [-m MILESTONE|none] [-s TEXT] [--closed|--all]
  tools/issues.py show N
  tools/issues.py new TITLE [-l LABEL ...] [-m MILESTONE]     body from stdin
  tools/issues.py comment N                                   comment from stdin
  tools/issues.py close N [-l LABEL ...]                      comment from stdin
  tools/issues.py label N [-a LABEL ...] [-r LABEL ...] [-m MILESTONE|none]
  tools/issues.py retitle N TITLE
  tools/issues.py edit N [-r OLD NEW ...]                     body from stdin, or OLD to NEW
  tools/issues.py labels [--rename OLD NEW]                   lists labels and milestones
  tools/issues.py sync                                        catches up with changes made in
                                                              Gitea's pages (runs every 10 min)
  tools/issues.py export DIR                                  writes every issue, label,
                                                              milestone and board to DIR as JSON

Status: every open issue has exactly one status/ label. Adding one replaces the other.
  status/backlog       not yet ready (a new issue starts here)
  status/ready         can be picked up
  status/in_progress   being worked on
  status/blocked       waiting on something: say what in a comment
  closed               done (closing drops the status label)

  tools/issues.py list -l status/ready -m 1.0                 what can be picked up for 1.0
  tools/issues.py list -l status/in_progress                  what is being worked on
  tools/issues.py label 263 -a status/in_progress             starting on it
  echo 'Waiting on the banding rework.' | tools/issues.py comment 263
  tools/issues.py label 263 -a status/blocked                 blocked, with the reason above
  tools/issues.py label 263 -a status/ready                   unblocked
  echo 'Done in abc1234.' | tools/issues.py close 263         done
  echo 'Not worth the code.' | tools/issues.py close 263 -l wontdo
  tools/issues.py new 'Arcs: seams at 45 degrees' -l shading -l status/ready <<'EOF'
  What happens, and where.
  EOF

Other examples:
  tools/issues.py list -l esp32 -l optional                   open issues with both labels
  tools/issues.py list -l esp32 -x optional                   with esp32 and without optional
  tools/issues.py list -s banding --all                       open and closed, matching text
  tools/issues.py list -m none                                on no milestone
  tools/issues.py show 263
  tools/issues.py label 263 -a optional -r esp32
  tools/issues.py label 263 -m 1.0                            on the 1.0 milestone (none: off)
  tools/issues.py retitle 263 'Arcs: seams at multiples of 45 degrees'
  tools/issues.py edit 263 -r 'see the shading section' 'see #88'
  tools/issues.py edit 263 <<'EOF'                            the whole body rewritten
  What happens, and where, as it is now.
  EOF
  tools/issues.py labels --rename perf_suite profiler

Text from stdin is required and must start arriving within a second. Label names ignore case.
An edit keeps the old body in a comment; each OLD must appear in the body exactly once.
The token is GITEA_TOKEN or the keychain item gitea-local-issues; CI_URL overrides Gitea's address;
without it, a tunnel on localhost is used when only that reaches debian (tools/debian.py).
"""
# Details behind the help above:
# - Stdin must start within a second because an agent's shell gives a pipe that never closes,
#   which would otherwise block forever (stdin_text).
# - Status labels are exclusive in Gitea (scoped labels), so adding one drops the other.
# - Boards follow the status: adding a status/* label moves the issue's card on each board it is
#   on to the column of the same name (status/in_progress: "In progress"); an issue not on a board
#   stays off it. Closing drops the status label and takes the card off every board.
# - The board named Roadmap holds every open issue on a milestone (its page filters by
#   milestone): new -m and label -m put the card on it, label -m none takes it off.
# - sync does the same for changes made in Gitea's pages: it puts the open issues on a milestone
#   on Roadmap and takes the rest off, drops closed issues' status labels, and where a card's
#   column and its issue's status label differ, the one changed last wins (a dragged card sets
#   the label). .github/workflows/issues.yml runs it on the local Gitea every 10 minutes.
# - export is the issues' backup in git: issues.yml runs it after sync and commits what changed to
#   the branch backup/issues. It keeps what someone would read or need to recreate them (no ids
#   or URLs, which would change), sorted, so an unchanged issue writes the same file. The issues'
#   timelines (label and board moves) aren't kept: the nightly gitea dump has those
#   (tools/ci/debian/gitea_dump.sh).
# - Until the issues move to GitHub, every open issue carries MIGRATION_LABEL, which the
#   migration reads: new adds it and sync gives it to issues opened in Gitea's pages. To keep an
#   issue from moving, take the label off once it is closed; sync puts it back on an open one.
# - The repository is the `local` remote's, or GITHUB_REPOSITORY's in a workflow. CI_URL
#   defaults to http://debian.local:3000, or the tunnel's (debian.py).
# - On a terminal, issue numbers, labels and milestones are OSC 8 links to their pages; a
#   label's lists the issues that have it (link).
import argparse, json, os, re, select, subprocess, sys, urllib.error, urllib.parse, urllib.request
import debian

MIGRATION_LABEL = 'to_github'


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


def known_labels(names, key):
    known = {l['name'].lower(): l[key] for l in pages('labels?')}
    missing = [n for n in names if n.lower() not in known]
    if missing:
        milestones = {m['title'].lower() for m in pages('milestones?state=all')}
        for name in missing:
            if name.lower() in milestones:
                sys.exit(f'issues.py: {name} is a milestone, not a label: -m {name}')
        sys.exit(f'issues.py: no label {", ".join(missing)} (tools/issues.py labels)')
    return [known[n.lower()] for n in names]


def label_ids(names):
    return known_labels(names, 'id')


def known_milestone(name, key):
    found = [m[key] for m in pages('milestones?state=all') if m['title'].lower() == name.lower()]
    if not found:
        sys.exit(f'issues.py: no milestone {name} (tools/issues.py labels)')
    return found[0]


def stdin_text():
    text = ''
    if not sys.stdin.isatty() and select.select([sys.stdin], [], [], 1)[0]:
        text = sys.stdin.read().strip()
    if not text:
        sys.exit('issues.py: the text comes from stdin')
    return text


def link(text, url):
    if not sys.stdout.isatty():
        return text
    return f'\033]8;;{url}\033\\\033[4m{text}\033[24m\033]8;;\033\\'


def label_link(label):
    return link(label['name'], f'{site}/issues?labels={label["id"]}')


def line(issue):
    labels = ', '.join(label_link(l) for l in issue['labels'])
    closed = ' (closed)' if issue['state'] == 'closed' else ''
    number = link(f'#{issue["number"]}', issue['html_url'])
    return f'{number}{closed} {issue["title"]}' + (f'  [{labels}]' if labels else '')


def is_status(name):
    return name.lower().startswith('status/')


def status_column(project, issue):
    """The column of a board that an issue's status puts it in: the one named like its status
    label (status/in_progress: "In progress"), or the board's default for an issue with none."""
    status = [l['name'][7:].lower() for l in issue['labels'] if is_status(l['name'])]
    for column in pages(f'projects/{project["id"]}/columns?'):
        named = column['title'].lower().replace(' ', '_')
        if (named == status[0] if status else column['default']):
            return column
    wanted = f'status/{status[0]}' if status else 'issues with no status'
    print(f'issues.py: board {project["title"]} has no column for {wanted}', file=sys.stderr)
    return None


def put_on(issue, project):
    column = status_column(project, issue)
    if column:
        call('POST', f'projects/{project["id"]}/columns/{column["id"]}/issues/{issue["id"]}')
        print(f'  {link(project["title"], project["html_url"])}: {column["title"]}')


def take_off(issue, project):
    # The API removes a card by its column, so find it.
    for column in pages(f'projects/{project["id"]}/columns?'):
        path = f'projects/{project["id"]}/columns/{column["id"]}/issues'
        if any(card['id'] == issue['id'] for card in pages(path + '?')):
            call('DELETE', f'{path}/{issue["id"]}')
            print(f'  off {link(project["title"], project["html_url"])}')
            return


def roadmap():
    """The open board named Roadmap, which holds every open issue on a milestone, or None."""
    return next((p for p in pages('projects?state=open') if p['title'].lower() == 'roadmap'), None)


parser = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
commands = parser.add_subparsers(dest='command', required=True)
listing = commands.add_parser('list')
listing.add_argument('-l', '--label', action='append', default=[])
listing.add_argument('-x', '--exclude', action='append', default=[])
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
labelling = commands.add_parser('label')
labelling.add_argument('number', type=int)
labelling.add_argument('-a', '--add', action='append', default=[])
labelling.add_argument('-r', '--remove', action='append', default=[])
labelling.add_argument('-m', '--milestone')
retitling = commands.add_parser('retitle')
retitling.add_argument('number', type=int)
retitling.add_argument('title')
editing = commands.add_parser('edit')
editing.add_argument('number', type=int)
editing.add_argument('-r', '--replace', nargs=2, action='append', default=[], metavar=('OLD', 'NEW'))
commands.add_parser('labels').add_argument('--rename', nargs=2, metavar=('OLD', 'NEW'))
commands.add_parser('sync')
commands.add_parser('export').add_argument('dir')
args = parser.parse_args()

repository = os.environ.get('GITHUB_REPOSITORY')
if not repository:
    remote = subprocess.run(['git', 'remote', 'get-url', 'local'], check=True,
                            capture_output=True, text=True).stdout.strip()
    repository = re.sub(r'\.git$', '', re.sub(r'^[a-z]+://[^/]+/', '', remote))
web = debian.reach('issues.py')
api = f'{web}/api/v1/repos/{repository}'
site = f'{web}/{repository}'
secret = token()

if args.command == 'list':
    query = {'type': 'issues', 'state': 'all' if args.all else 'closed' if args.closed else 'open'}
    if args.label:
        query['labels'] = ','.join(known_labels(args.label, 'name'))
    # The API has no filter for issues on no milestone, so -m none filters here.
    unplanned = (args.milestone or '').lower() == 'none'
    if args.milestone and not unplanned:
        query['milestones'] = known_milestone(args.milestone, 'title')
    if args.search:
        query['q'] = args.search
    excluded = set(known_labels(args.exclude, 'name'))
    for issue in pages('issues?' + urllib.parse.urlencode(query)):
        if unplanned and issue['milestone']:
            continue
        if not excluded & {l['name'] for l in issue['labels']}:
            print(line(issue))
elif args.command == 'show':
    issue = call('GET', f'issues/{args.number}')
    print(line(issue))
    print(issue['html_url'])
    if issue.get('milestone'):
        print(f'Milestone: {issue["milestone"]["title"]}')
    print(f'\n{issue["body"]}')
    for comment in pages(f'issues/{args.number}/comments?'):
        print(f'\n--- {comment["created_at"][:10]}\n{comment["body"]}')
elif args.command == 'new':
    # Every open issue has a status: a new one starts in the backlog unless it is given one.
    labels = args.label + ([] if any(is_status(l) for l in args.label) else ['status/backlog'])
    labels += [] if MIGRATION_LABEL in (l.lower() for l in labels) else [MIGRATION_LABEL]
    fields = {'title': args.title, 'body': stdin_text(), 'labels': label_ids(labels)}
    if args.milestone:
        fields['milestone'] = known_milestone(args.milestone, 'id')
    issue = call('POST', 'issues', fields)
    print(f'#{issue["number"]} {issue["html_url"]}')
    board = roadmap() if issue.get('milestone') else None
    if board:
        put_on(issue, board)
elif args.command == 'comment':
    comment = call('POST', f'issues/{args.number}/comments', {'body': stdin_text()})
    print(comment['html_url'])
elif args.command == 'close':
    call('POST', f'issues/{args.number}/comments', {'body': stdin_text()})
    if args.label:
        call('POST', f'issues/{args.number}/labels', {'labels': label_ids(args.label)})
    issue = call('PATCH', f'issues/{args.number}', {'state': 'closed'})
    # Closed means done, so a closed issue has no status.
    for label in [l for l in issue['labels'] if is_status(l['name'])]:
        call('DELETE', f'issues/{args.number}/labels/{label["id"]}')
        issue['labels'].remove(label)
    print(line(issue))
    # A closed issue leaves every board it is on.
    for project in issue.get('projects') or []:
        take_off(issue, project)
elif args.command == 'label':
    if not args.add and not args.remove and args.milestone is None:
        sys.exit('issues.py: label takes -a LABEL, -r LABEL or -m MILESTONE')
    if args.add:
        call('POST', f'issues/{args.number}/labels', {'labels': label_ids(args.add)})
    for label in label_ids(args.remove):
        call('DELETE', f'issues/{args.number}/labels/{label}')
    if args.milestone is not None:
        milestone = 0 if args.milestone.lower() == 'none' else known_milestone(args.milestone, 'id')
        call('PATCH', f'issues/{args.number}', {'milestone': milestone})
    issue = call('GET', f'issues/{args.number}')
    print(line(issue))
    projects = issue.get('projects') or []
    # A new status moves the issue's card on every board it is on.
    if any(is_status(l) for l in args.add):
        for project in projects:
            column = status_column(project, issue)
            if column:
                call('POST', f'projects/{project["id"]}/issues/{issue["id"]}/move',
                     {'column_id': column['id']})
                print(f'  {link(project["title"], project["html_url"])}: {column["title"]}')
    # An open issue is on Roadmap while it is on a milestone.
    board = roadmap() if args.milestone is not None else None
    if board:
        on = board['id'] in {p['id'] for p in projects}
        if issue.get('milestone') and issue['state'] == 'open' and not on:
            put_on(issue, board)
        elif not issue.get('milestone') and on:
            take_off(issue, board)
elif args.command == 'retitle':
    print(line(call('PATCH', f'issues/{args.number}', {'title': args.title})))
elif args.command == 'edit':
    old = call('GET', f'issues/{args.number}')['body']
    body = old if args.replace else stdin_text()
    for text, replacement in args.replace:
        if body.count(text) != 1:
            sys.exit(f'issues.py: #{args.number} has {text!r} {body.count(text)} times, not once')
        body = body.replace(text, replacement)
    if body == old:
        sys.exit(f'issues.py: #{args.number} is unchanged')
    call('POST', f'issues/{args.number}/comments',
         {'body': 'Before an edit:\n\n' + '\n'.join(f'> {l}' if l else '>' for l in old.split('\n'))})
    print(line(call('PATCH', f'issues/{args.number}', {'body': body})))
elif args.command == 'labels' and args.rename:
    old, new = args.rename
    [label] = label_ids([old])
    taken = {l['name'].lower(): l['id'] for l in pages('labels?')}
    if taken.get(new.lower(), label) != label:
        sys.exit(f'issues.py: there is a label {new} already')
    print(label_link(call('PATCH', f'labels/{label}', {'name': new})))
elif args.command == 'labels':
    for label in pages('labels?'):
        print(label_link(label))
    for milestone in pages('milestones?state=all'):
        print('milestone: ' + link(milestone['title'], f'{site}/milestone/{milestone["id"]}'))
elif args.command == 'sync':
    statuses = {l['name'].lower(): l for l in pages('labels?') if is_status(l['name'])}
    # A closed issue has no status.
    for name, label in statuses.items():
        query = urllib.parse.urlencode({'type': 'issues', 'state': 'closed', 'labels': name})
        for issue in pages('issues?' + query):
            call('DELETE', f'issues/{issue["number"]}/labels/{label["id"]}')
            print(f'{line(issue)}: closed, drops {name}')
    [migration] = label_ids([MIGRATION_LABEL])
    for issue in pages('issues?type=issues&state=open'):
        if MIGRATION_LABEL not in (l['name'].lower() for l in issue['labels']):
            call('POST', f'issues/{issue["number"]}/labels', {'labels': [migration]})
            print(f'{line(issue)}: open, takes {MIGRATION_LABEL}')
    project = roadmap()
    if project:
        board = link(project['title'], project['html_url'])
        columns = list(pages(f'projects/{project["id"]}/columns?'))
        cards, carded = {}, {}
        for column in columns:
            for issue in pages(f'projects/{project["id"]}/columns/{column["id"]}/issues?'):
                cards[issue['id']], carded[issue['id']] = column, issue
        wanted = {issue['id']: issue for issue in pages('issues?type=issues&state=open')
                  if issue['milestone']}
        for issue_id, column in list(cards.items()):
            if issue_id not in wanted:
                call('DELETE', f'projects/{project["id"]}/columns/{column["id"]}/issues/{issue_id}')
                print(f'{line(carded[issue_id])}: off {board}, closed or on no milestone')
                del cards[issue_id]
        for issue_id, issue in wanted.items():
            status = [l['name'][7:].lower() for l in issue['labels'] if is_status(l['name'])]
            if issue_id not in cards:
                column = status_column(project, issue)
                if column:
                    path = f'projects/{project["id"]}/columns/{column["id"]}/issues'
                    call('POST', f'{path}/{issue_id}')
                    print(f'{line(issue)}: on {board}, {column["title"]}')
                    cards[issue_id] = column
                    name = 'status/' + column['title'].lower().replace(' ', '_')
                    if not status and name in statuses:
                        call('POST', f'issues/{issue["number"]}/labels',
                             {'labels': [statuses[name]['id']]})
                        print(f'{line(issue)}: takes {name}')
                continue
            column = cards[issue_id]
            column_status = column['title'].lower().replace(' ', '_')
            if status and status[0] == column_status:
                continue
            # They differ: the one changed last wins. Timestamps are to the second, and a tie goes
            # to the card, as this script changes the label first and then moves the card.
            events = list(pages(f'issues/{issue["number"]}/timeline?'))
            labelled = max((e['created_at'] for e in events if e['type'] == 'label'
                            and e.get('label') and is_status(e['label']['name'])), default='')
            moved = max((e['created_at'] for e in events
                         if e['type'] in ('project', 'project_board')), default='')
            if status and labelled > moved:
                target = status_column(project, issue)
                if target:
                    call('POST', f'projects/{project["id"]}/issues/{issue_id}/move',
                         {'column_id': target['id']})
                    print(f'{line(issue)}: card to {target["title"]} on {board}')
            elif f'status/{column_status}' in statuses:
                label = statuses[f'status/{column_status}']
                call('POST', f'issues/{issue["number"]}/labels', {'labels': [label['id']]})
                print(f'{line(issue)}: takes {label["name"]}, from its card on {board}')
            else:
                print(f'issues.py: board {project["title"]} column {column["title"]} is no status',
                      file=sys.stderr)
elif args.command == 'export':
    def write(path, value):
        with open(os.path.join(args.dir, path), 'w', encoding='utf-8', newline='\n') as out:
            json.dump(value, out, indent=1, ensure_ascii=False, sort_keys=True)
            out.write('\n')

    # Every file this writes is written again, so an issue gone from Gitea leaves no file behind.
    os.makedirs(os.path.join(args.dir, 'issues'), exist_ok=True)
    for name in os.listdir(os.path.join(args.dir, 'issues')):
        if re.fullmatch(r'\d+\.json', name):
            os.remove(os.path.join(args.dir, 'issues', name))
    comments = {}
    for comment in pages('issues/comments?'):
        number = int(comment['issue_url'].rsplit('/', 1)[1])
        comments.setdefault(number, []).append({
            'author': comment['user']['login'], 'created': comment['created_at'],
            'updated': comment['updated_at'], 'body': comment['body']})
    issues = list(pages('issues?type=issues&state=all'))
    for issue in issues:
        write(f'issues/{issue["number"]:04}.json', {
            'number': issue['number'], 'title': issue['title'], 'state': issue['state'],
            'author': issue['user']['login'], 'created': issue['created_at'],
            'updated': issue['updated_at'], 'closed': issue['closed_at'],
            'labels': sorted(l['name'] for l in issue['labels']),
            'milestone': issue['milestone']['title'] if issue['milestone'] else None,
            'body': issue['body'],
            'comments': sorted(comments.get(issue['number'], []), key=lambda c: c['created'])})
    write('labels.json', sorted(({'name': l['name'], 'color': l['color'],
                                  'description': l['description'], 'exclusive': l['exclusive']}
                                 for l in pages('labels?')), key=lambda l: l['name'].lower()))
    write('milestones.json', sorted(({'title': m['title'], 'description': m['description'],
                                      'state': m['state'], 'due': m['due_on']}
                                     for m in pages('milestones?state=all')),
                                    key=lambda m: m['title']))
    boards = []
    for project in pages('projects?state=all'):
        columns = [{'title': column['title'], 'default': column['default'],
                    'cards': [card['number'] for card in
                              pages(f'projects/{project["id"]}/columns/{column["id"]}/issues?')]}
                   for column in pages(f'projects/{project["id"]}/columns?')]
        boards.append({'title': project['title'], 'description': project['description'],
                       'state': project['state'], 'columns': columns})
    write('boards.json', sorted(boards, key=lambda b: b['title']))
    print(f'{args.dir}: {len(issues)} issues, {sum(map(len, comments.values()))} comments, '
          f'{len(boards)} boards')
