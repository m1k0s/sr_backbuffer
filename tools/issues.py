#!/usr/bin/env python3
"""The repository's open work, as issues on GitHub, with their status on its Roadmap Project.

  tools/issues.py list [-l LABEL ...] [-x LABEL ...] [-m MILESTONE|none] [-s TEXT] [--closed|--all]
  tools/issues.py search TEXT [-l LABEL ...] [-x LABEL ...] [-m MILESTONE|none]
                                                              list --all -s TEXT: before filing
  tools/issues.py show N
  tools/issues.py new TITLE [-l LABEL ...] [-m MILESTONE]     body from stdin
  tools/issues.py comment N                                   comment from stdin
  tools/issues.py close N [-l LABEL ...]                      comment from stdin
  tools/issues.py label N [-a LABEL ...] [-r LABEL ...] [-m MILESTONE|none]
  tools/issues.py retitle N TITLE
  tools/issues.py edit N [-r OLD NEW ...]                     body from stdin, or OLD to NEW
  tools/issues.py block N [--on M ...] [--off M ...]          N blocked by M, or no longer
  tools/issues.py parent N M|none                             N a sub-issue of M, or of none
  tools/issues.py labels [--rename OLD NEW]                   lists labels, statuses, milestones
  tools/issues.py export DIR                                  writes every issue, label and
                                                              milestone to DIR as JSON

Relationships: block links an issue to one it waits on, and parent makes an issue one part of a
larger one. A mention (#88) in prose is for anything looser: related work, background.

Status: every open issue has one, its Status on the Roadmap Project, which these commands take and
show as a label. Adding one replaces the other.
  status/backlog       not yet ready (a new issue starts here)
  status/ready         can be picked up
  status/in_progress   being worked on
  status/blocked       waiting on something: block --on the issue, or say what in a comment
  closed               done (the Project's Status is then Done)

  tools/issues.py list -l status/ready -m 1.0                 what can be picked up for 1.0
  tools/issues.py list -l status/in_progress                  what is being worked on
  tools/issues.py label 263 -a status/in_progress             starting on it
  tools/issues.py block 263 --on 88                           blocked by #88 (status/blocked)
  tools/issues.py block 263 --off 88                          not blocked by #88
  echo 'Waiting on a board with PSRAM.' | tools/issues.py comment 263
  tools/issues.py label 263 -a status/blocked                 blocked on something not an issue
  tools/issues.py label 263 -a status/ready                   unblocked
  echo 'Done in abc1234.' | tools/issues.py close 263         done
  echo 'Not worth the code.' | tools/issues.py close 263 -l wontdo
  tools/issues.py new 'Arcs: seams at 45 degrees' -l shading -l status/ready <<'EOF'
  What happens, and where.
  EOF

Other examples:
  tools/issues.py list -l esp32 -l optional                   open issues with both labels
  tools/issues.py list -l esp32 -x optional                   with esp32 and without optional
  tools/issues.py search banding                              open and closed, matching text
  tools/issues.py list -m none                                on no milestone
  tools/issues.py show 263
  tools/issues.py label 263 -a optional -r esp32
  tools/issues.py label 263 -m 1.0                            on the 1.0 milestone (none: off)
  tools/issues.py retitle 263 'Arcs: seams at multiples of 45 degrees'
  tools/issues.py parent 263 88                               #263 one part of #88
  tools/issues.py edit 263 -r 'see the shading section' 'see #88'
  tools/issues.py edit 263 <<'EOF'                            the whole body rewritten
  What happens, and where, as it is now.
  EOF
  tools/issues.py labels --rename perf_suite profiler

An issue that rests on a measurement quotes it, or links the issue or commit that has it.

Text from stdin is required and must start arriving within a second. Label names ignore case.
An edit keeps the old body in a comment, which show prints as a line with its link; each OLD
must appear in the body exactly once.
It runs gh, signed in with the repo and project scopes (gh auth refresh -s project).
"""
# Details behind the help above:
# - Stdin must start within a second because an agent's shell gives a pipe that never closes,
#   which would otherwise block forever (stdin_text).
# - The repository is the origin remote's. The Project is the one titled Roadmap linked to it;
#   its single-select field Status has an option for each status (status/in_progress:
#   "In progress"), and Done for closed issues, which a status shown never names.
# - The Project's own workflows add a new issue (with no Status), set Done on a closed one and
#   archive it. new sets the status itself, close sets Done itself (the workflow's comes seconds
#   later), and a status set on an issue off the Project adds it.
# - list goes through GitHub's search, whose index can lag a just-changed issue by seconds;
#   show and the commands that change an issue read it directly.
# - close -l wontdo closes the issue as not planned, any other close as completed.
# - export is the issues' backup in git, which .github/workflows/backup.yml commits to the local
#   Gitea's backup/github_issues. It keeps what someone would read or need to recreate them (no ids
#   or URLs, which would change), sorted, so an unchanged issue writes the same file.
# - Relationships are GitHub's, set through GraphQL by node id. They don't set a status
#   themselves: block --on sets status/blocked, and block --off and close name the issues they
#   leave with nothing open blocking them but still status/blocked (some also wait on something
#   that isn't an issue). A line names an open issue's open blockers.
# - On a terminal, issue numbers, labels, statuses and milestones are OSC 8 links to their pages;
#   a label's lists the issues that have it (link).
import argparse, json, os, re, select, subprocess, sys, urllib.parse

# Each line as it comes, into a pipe or a file too, for whoever follows the output.
sys.stdout.reconfigure(line_buffering=True)

STATUS_PREFIX = 'status/'
CLOSED_STATUS = 'status/done'
ISSUE_FIELDS = ('number title state url id labels(first: 100) { nodes { name } }'
                ' milestone { title } blockedBy(first: 50) { nodes { number state } }'
                ' projectItems(first: 20) { nodes { id project { id }'
                ' fieldValueByName(name: "Status") {'
                ' ... on ProjectV2ItemFieldSingleSelectValue { name } } } }')


def gh(arguments, body=None):
    piped = body is not None
    result = subprocess.run(['gh', 'api', *arguments] + (['--input', '-'] if piped else []),
                            input=json.dumps(body) if piped else None,
                            capture_output=True, text=True)
    # gh fails a GraphQL query that has errors, but still prints what it got: graphql decides.
    if result.returncode != 0 and arguments == ['graphql'] and '"errors"' in result.stdout:
        return json.loads(result.stdout)
    if result.returncode != 0:
        message = (result.stdout.strip() + ' ' + result.stderr.strip()).strip()
        sys.exit(f'issues.py: gh api {" ".join(arguments)}: {message[:300]}')
    return json.loads(result.stdout or 'null')


def call(method, path, body=None):
    return gh(['-X', method, f'repos/{repository}/{path}'], body)


def pages(path):
    page = 1
    while True:
        batch = call('GET', f'{path}&per_page=100&page={page}')
        yield from batch
        if len(batch) < 100:
            return
        page += 1


def graphql(query, missing_ok=False, **variables):
    """The query's data; with missing_ok, an object not found is null rather than an error."""
    result = gh(['graphql'], {'query': query, 'variables': variables})
    errors = [e for e in result.get('errors') or []
              if not (missing_ok and e.get('type') == 'NOT_FOUND')]
    if errors:
        sys.exit(f'issues.py: {"; ".join(e["message"] for e in errors)[:300]}')
    return result['data']


def connection(request, path, **variables):
    """Every node of the connection at path (keys into the data) that request reads, a page at a
    time: request takes $after and asks for pageInfo { hasNextPage endCursor } and nodes."""
    after = None
    while True:
        found = graphql(request, after=after, **variables)
        for key in path:
            found = found[key]
        yield from found['nodes']
        if not found['pageInfo']['hasNextPage']:
            return
        after = found['pageInfo']['endCursor']


def is_status(name):
    return name.lower().startswith(STATUS_PREFIX)


def status_label(option):
    return STATUS_PREFIX + option.lower().replace(' ', '_')


def roadmap():
    """The repository's Project titled Roadmap, with its Status field and a statuses dictionary
    from each status label to its option's id."""
    if not cache.get('roadmap'):
        owner, name = repository.split('/')
        data = graphql('query($owner: String!, $name: String!) { repository(owner: $owner,'
                       ' name: $name) { projectsV2(first: 20) { nodes { id title url'
                       ' field(name: "Status") { ... on ProjectV2SingleSelectField {'
                       ' id options { id name } } } } } } }', owner=owner, name=name)
        found = [p for p in data['repository']['projectsV2']['nodes']
                 if p['title'].lower() == 'roadmap' and p['field']]
        if not found:
            sys.exit(f'issues.py: {repository} has no Project Roadmap with a Status field')
        project = found[0]
        project['statuses'] = {status_label(o['name']): o['id']
                               for o in project['field']['options']}
        cache['roadmap'] = project
    return cache['roadmap']


def known_labels(names):
    """The names as GitHub spells them, status labels included; exits naming any it hasn't."""
    if not names:
        return []
    known = {l['name'].lower(): l['name'] for l in pages('labels?')}
    if any(is_status(n) for n in names):
        known.update({s: s for s in roadmap()['statuses'] if s != CLOSED_STATUS})
    missing = [n for n in names if n.lower() not in known]
    if missing:
        milestones = {m['title'].lower() for m in pages('milestones?state=all')}
        for name in missing:
            if name.lower() in milestones:
                sys.exit(f'issues.py: {name} is a milestone, not a label: -m {name}')
        sys.exit(f'issues.py: no label {", ".join(missing)} (tools/issues.py labels)')
    return [known[n.lower()] for n in names]


def known_milestone(name):
    found = [m for m in pages('milestones?state=all') if m['title'].lower() == name.lower()]
    if not found:
        sys.exit(f'issues.py: no milestone {name} (tools/issues.py labels)')
    return found[0]


def one_status(names):
    if len(names) > 1:
        sys.exit(f'issues.py: an issue has one status, not {", ".join(names)}')
    return names[0] if names else None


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


def label_link(name):
    if is_status(name):
        return link(name, roadmap()['url'])
    return link(name, f'{site}/labels/{urllib.parse.quote(name)}')


def issue_from(node):
    """An issue as GraphQL gives it (ISSUE_FIELDS), with its Roadmap item and status label."""
    project = roadmap()
    items = [i for i in node['projectItems']['nodes'] if i['project']['id'] == project['id']]
    value = items[0]['fieldValueByName'] if items else None
    return {'number': node['number'], 'title': node['title'], 'state': node['state'].lower(),
            'url': node['url'], 'id': node['id'], 'body': node.get('body'),
            'labels': [l['name'] for l in node['labels']['nodes']],
            'milestone': node['milestone']['title'] if node['milestone'] else None,
            'item': items[0]['id'] if items else None,
            'status': status_label(value['name']) if value else None,
            'blocked_by': numbers(node['blockedBy'], 'OPEN'),
            'blocking': [issue_from(n) for n in node.get('blocking', {}).get('nodes', [])],
            'parent': node['parent']['number'] if node.get('parent') else None,
            'sub_issues': numbers(node['subIssues']) if 'subIssues' in node else []}


def numbers(nodes, state=None):
    """The issue numbers in a connection, sorted; with state, only those in that state."""
    return sorted(n['number'] for n in nodes['nodes'] if not state or n['state'] == state)


def issue(number):
    """The issue, with the relationships ISSUE_FIELDS leaves out: what it blocks (issues as
    issue_from gives them), its parent and its sub-issues."""
    owner, name = repository.split('/')
    data = graphql('query($owner: String!, $name: String!, $number: Int!) {'
                   ' repository(owner: $owner, name: $name) {'
                   f' issue(number: $number) {{ {ISSUE_FIELDS} body'
                   f' blocking(first: 50) {{ nodes {{ {ISSUE_FIELDS} }} }} parent {{ number }}'
                   ' subIssues(first: 100) { nodes { number state } } } } }',
                   missing_ok=True, owner=owner, name=name, number=number)
    if not data['repository']['issue']:
        sys.exit(f'issues.py: no issue #{number}')
    return issue_from(data['repository']['issue'])


def unblocked(issues):
    """Names the open issues still status/blocked with nothing open blocking them."""
    for found in issues:
        if (found['state'] == 'open' and found['status'] == 'status/blocked'
                and not found['blocked_by']):
            print(f'#{found["number"]} has nothing open blocking it but is still status/blocked:'
                  f' tools/issues.py label {found["number"]} -a status/ready')


def shown_status(issue):
    return issue['status'] if issue['status'] and issue['status'] != CLOSED_STATUS else None


def line(issue):
    names = sorted(issue['labels'] + ([shown_status(issue)] if shown_status(issue) else []),
                   key=str.lower)
    labels = ', '.join(label_link(n) for n in names)
    closed = ' (closed)' if issue['state'] == 'closed' else ''
    number = link(f'#{issue["number"]}', issue['url'])
    blockers = ', '.join(f'#{n}' for n in issue['blocked_by'])
    blocked = f' (blocked by {blockers})' if blockers and issue['state'] == 'open' else ''
    return f'{number}{closed}{blocked} {issue["title"]}' + (f'  [{labels}]' if labels else '')


def set_status(issue, status):
    """Gives the issue the status, adding it to the Roadmap if it isn't on it."""
    project = roadmap()
    item = issue.get('item') or graphql(
        'mutation($project: ID!, $content: ID!) { addProjectV2ItemById(input: {projectId:'
        ' $project, contentId: $content}) { item { id } } }',
        project=project['id'], content=issue['id'])['addProjectV2ItemById']['item']['id']
    graphql('mutation($project: ID!, $item: ID!, $field: ID!, $option: String!) {'
            ' updateProjectV2ItemFieldValue(input: {projectId: $project, itemId: $item,'
            ' fieldId: $field, value: {singleSelectOptionId: $option}}) { projectV2Item { id } } }',
            project=project['id'], item=item, field=project['field']['id'],
            option=project['statuses'][status])


def clear_status(issue):
    project = roadmap()
    graphql('mutation($project: ID!, $item: ID!, $field: ID!) { clearProjectV2ItemFieldValue('
            'input: {projectId: $project, itemId: $item, fieldId: $field}) {'
            ' projectV2Item { id } } }',
            project=project['id'], item=issue['item'], field=project['field']['id'])


def search_term(qualifier, value):
    return f'{qualifier}:"{value}"'


parser = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
commands = parser.add_subparsers(dest='command', required=True)
listing = commands.add_parser('list')
searching = commands.add_parser('search')
for either in (listing, searching):
    either.add_argument('-l', '--label', action='append', default=[])
    either.add_argument('-x', '--exclude', action='append', default=[])
    either.add_argument('-m', '--milestone')
searching.add_argument('search', metavar='TEXT')
searching.set_defaults(command='list', closed=False, all=True)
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
blocks = commands.add_parser('block')
blocks.add_argument('number', type=int)
blocks.add_argument('--on', type=int, action='append', default=[], metavar='M')
blocks.add_argument('--off', type=int, action='append', default=[], metavar='M')
parenting = commands.add_parser('parent')
parenting.add_argument('number', type=int)
parenting.add_argument('parent', metavar='M|none')
commands.add_parser('labels').add_argument('--rename', nargs=2, metavar=('OLD', 'NEW'))
commands.add_parser('export').add_argument('dir')
args = parser.parse_args()

remote = subprocess.run(['git', 'remote', 'get-url', 'origin'], check=True,
                        capture_output=True, text=True).stdout.strip()
github = re.fullmatch(r'(?:https://github\.com/|git@github\.com:|ssh://git@github\.com/)'
                      r'([^/]+/[^/]+?)(?:\.git)?/?', remote)
if not github:
    sys.exit(f'issues.py: the origin remote is not on GitHub: {remote}')
repository = github.group(1)
site = f'https://github.com/{repository}'
cache = {}

if args.command == 'list':
    labels = known_labels(args.label)
    excluded = known_labels(args.exclude)
    terms = [f'repo:{repository}', 'is:issue', 'sort:created-desc']
    terms += [] if args.all else ['is:closed'] if args.closed else ['is:open']
    terms += [search_term('label', l) for l in labels if not is_status(l)]
    terms += ['-' + search_term('label', l) for l in excluded if not is_status(l)]
    if (args.milestone or '').lower() == 'none':
        terms.append('no:milestone')
    elif args.milestone:
        terms.append(search_term('milestone', known_milestone(args.milestone)['title']))
    if args.search:
        terms.append(args.search)
    wanted = one_status([l for l in labels if is_status(l)])
    unwanted = {l for l in excluded if is_status(l)}
    nodes = connection('query($terms: String!, $after: String) { search(query: $terms,'
                       ' type: ISSUE, first: 100, after: $after) { pageInfo { hasNextPage'
                       f' endCursor }} nodes {{ ... on Issue {{ {ISSUE_FIELDS} }} }} }} }}',
                       ['search'], terms=' '.join(terms))
    for found in map(issue_from, nodes):
        if (not wanted or shown_status(found) == wanted) and shown_status(found) not in unwanted:
            print(line(found))
elif args.command == 'show':
    found = issue(args.number)
    print(line(found))
    print(found['url'])
    if found['milestone']:
        print(f'Milestone: {found["milestone"]}')
    # Closed blockers are left out, as line leaves them out.
    for name, related in (('Blocked by', found['blocked_by']),
                          ('Blocking', [b['number'] for b in found['blocking']]),
                          ('Parent', [found['parent']] if found['parent'] else []),
                          ('Sub-issues', found['sub_issues'])):
        if related:
            print(f'{name}: ' + ', '.join(link(f'#{n}', f'{site}/issues/{n}') for n in related))
    print(f'\n{found["body"]}')
    for comment in pages(f'issues/{args.number}/comments?'):
        # The copies edit keeps of old bodies are a line each: on an issue whose design was
        # revised they outweighed everything else shown. Migrated ones start with their author.
        if re.match(r'(\*[^\n]*\*\n\n)?Before an edit:\n', comment['body']):
            print(f'\n--- {comment["created_at"][:10]} the body before an edit,'
                  f' {comment["body"].count(chr(10)) + 1} lines: {comment["html_url"]}')
        else:
            print(f'\n--- {comment["created_at"][:10]}\n{comment["body"]}')
elif args.command == 'new':
    labels = known_labels(args.label)
    # Every open issue has a status: a new one starts in the backlog unless it is given one.
    status = one_status([l for l in labels if is_status(l)]) or 'status/backlog'
    if status not in roadmap()['statuses']:
        sys.exit(f'issues.py: the Roadmap has no Status for {status}')
    fields = {'title': args.title, 'body': stdin_text(),
              'labels': [l for l in labels if not is_status(l)]}
    if args.milestone:
        fields['milestone'] = known_milestone(args.milestone)['number']
    created = call('POST', 'issues', fields)
    set_status({'id': created['node_id']}, status)
    print(f'#{created["number"]} {created["html_url"]}')
elif args.command == 'comment':
    comment = call('POST', f'issues/{args.number}/comments', {'body': stdin_text()})
    print(comment['html_url'])
elif args.command == 'close':
    labels = known_labels(args.label)
    if any(is_status(l) for l in labels):
        sys.exit('issues.py: a closed issue has no status')
    text = stdin_text()
    issue(args.number)  # Exits before commenting on an issue that isn't there.
    call('POST', f'issues/{args.number}/comments', {'body': text})
    if labels:
        call('POST', f'issues/{args.number}/labels', {'labels': labels})
    reason = 'not_planned' if 'wontdo' in (l.lower() for l in labels) else 'completed'
    call('PATCH', f'issues/{args.number}', {'state': 'closed', 'state_reason': reason})
    found = issue(args.number)
    if found['item'] and found['status'] != CLOSED_STATUS:
        # The Project's workflow sets Done too, but a second or more after the close: without
        # this, the line below (and list, for a while) shows the issue closed and in progress.
        set_status(found, CLOSED_STATUS)
        found['status'] = CLOSED_STATUS
    print(line(found))
    unblocked(found['blocking'])
elif args.command == 'block':
    if not args.on and not args.off:
        sys.exit('issues.py: block takes --on M or --off M')
    if args.number in args.on + args.off:
        sys.exit(f'issues.py: #{args.number} can\'t block itself')
    found = issue(args.number)
    for number, adding in [(n, True) for n in args.on] + [(n, False) for n in args.off]:
        mutation = 'addBlockedBy' if adding else 'removeBlockedBy'
        graphql(f'mutation($issue: ID!, $blocker: ID!) {{ {mutation}(input: {{issueId: $issue,'
                ' blockingIssueId: $blocker}) { issue { id } } }',
                issue=found['id'], blocker=issue(number)['id'])
    if args.on and found['state'] == 'open' and found['status'] != 'status/blocked':
        set_status(found, 'status/blocked')
    found = issue(args.number)
    print(line(found))
    if args.off:
        unblocked([found])
elif args.command == 'parent':
    if args.parent.lower() != 'none' and not args.parent.isdigit():
        sys.exit(f'issues.py: parent takes an issue number or none, not {args.parent}')
    found = issue(args.number)
    if args.parent.lower() == 'none':
        if found['parent']:
            graphql('mutation($parent: ID!, $child: ID!) { removeSubIssue(input: {issueId:'
                    ' $parent, subIssueId: $child}) { issue { id } } }',
                    parent=issue(found['parent'])['id'], child=found['id'])
    elif int(args.parent) == args.number:
        sys.exit(f'issues.py: #{args.number} can\'t be its own parent')
    else:
        # replaceParent moves an issue that has a parent already, as GitHub allows only one.
        graphql('mutation($parent: ID!, $child: ID!) { addSubIssue(input: {issueId: $parent,'
                ' subIssueId: $child, replaceParent: true}) { issue { id } } }',
                parent=issue(int(args.parent))['id'], child=found['id'])
    found = issue(args.number)
    print(line(found) + (f'  (part of #{found["parent"]})' if found['parent'] else ''))
elif args.command == 'label':
    if not args.add and not args.remove and args.milestone is None:
        sys.exit('issues.py: label takes -a LABEL, -r LABEL or -m MILESTONE')
    added, removed = known_labels(args.add), known_labels(args.remove)
    status = one_status([l for l in added if is_status(l)])
    found = issue(args.number)
    if status and found['state'] == 'closed':
        sys.exit(f'issues.py: #{args.number} is closed, and a closed issue has no status')
    if [l for l in added if not is_status(l)]:
        call('POST', f'issues/{args.number}/labels',
             {'labels': [l for l in added if not is_status(l)]})
    # Removing a label the issue doesn't have does nothing, as adding one it has.
    for label in [l for l in removed if not is_status(l)]:
        if label.lower() in (l.lower() for l in found['labels']):
            call('DELETE', f'issues/{args.number}/labels/{urllib.parse.quote(label, safe="")}')
    if status:
        set_status(found, status)
    elif found['status'] in removed:
        clear_status(found)
    if args.milestone is not None:
        milestone = (None if args.milestone.lower() == 'none'
                     else known_milestone(args.milestone)['number'])
        call('PATCH', f'issues/{args.number}', {'milestone': milestone})
    print(line(issue(args.number)))
elif args.command == 'retitle':
    call('PATCH', f'issues/{args.number}', {'title': args.title})
    print(line(issue(args.number)))
elif args.command == 'edit':
    old = issue(args.number)['body']
    body = old if args.replace else stdin_text()
    for text, replacement in args.replace:
        if body.count(text) != 1:
            sys.exit(f'issues.py: #{args.number} has {text!r} {body.count(text)} times, not once')
        body = body.replace(text, replacement)
    if body == old:
        sys.exit(f'issues.py: #{args.number} is unchanged')
    call('POST', f'issues/{args.number}/comments',
         {'body': 'Before an edit:\n\n' + '\n'.join(f'> {l}' if l else '>' for l in old.split('\n'))})
    call('PATCH', f'issues/{args.number}', {'body': body})
    print(line(issue(args.number)))
elif args.command == 'labels' and args.rename:
    old, new = args.rename
    if is_status(old) or is_status(new):
        sys.exit('issues.py: statuses are the Roadmap\'s Status options, renamed in its settings')
    [label] = known_labels([old])
    taken = {l['name'].lower(): l['name'] for l in pages('labels?')}
    if taken.get(new.lower(), label) != label:
        sys.exit(f'issues.py: there is a label {new} already')
    renamed = call('PATCH', f'labels/{urllib.parse.quote(label, safe="")}', {'new_name': new})
    print(label_link(renamed['name']))
elif args.command == 'labels':
    for label in pages('labels?'):
        print(label_link(label['name']))
    for status in roadmap()['statuses']:
        if status != CLOSED_STATUS:
            print(label_link(status))
    for milestone in pages('milestones?state=all'):
        print('milestone: ' + link(milestone['title'], f'{site}/milestone/{milestone["number"]}'))
elif args.command == 'export':
    def write(path, value):
        with open(os.path.join(args.dir, path), 'w', encoding='utf-8', newline='\n') as out:
            json.dump(value, out, indent=1, ensure_ascii=False, sort_keys=True)
            out.write('\n')

    # Every file this writes is written again, so an issue gone from GitHub leaves no file behind.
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
    statuses = {}
    project = roadmap()
    for item in connection('query($project: ID!, $after: String) { node(id: $project) {'
                           ' ... on ProjectV2 { items(first: 100, after: $after) { pageInfo {'
                           ' hasNextPage endCursor } nodes { content { ... on Issue { number'
                           ' repository { nameWithOwner } } } fieldValueByName(name: "Status") {'
                           ' ... on ProjectV2ItemFieldSingleSelectValue { name } } } } } } }',
                           ['node', 'items'], project=project['id']):
        content, value = item['content'] or {}, item['fieldValueByName']
        if content.get('repository', {}).get('nameWithOwner') == repository and value:
            statuses[content['number']] = status_label(value['name'])
    # Sub-issues are kept as each one's parent, and blocking as each issue's blockers.
    owner, name = repository.split('/')
    relations = {node['number']: node for node in connection(
        'query($owner: String!, $name: String!, $after: String) { repository(owner: $owner,'
        ' name: $name) { issues(first: 100, after: $after) { pageInfo { hasNextPage endCursor }'
        ' nodes { number parent { number } blockedBy(first: 50) { nodes { number state } } } } } }',
        ['repository', 'issues'], owner=owner, name=name)}
    issues = [i for i in pages('issues?state=all') if 'pull_request' not in i]
    for found in issues:
        write(f'issues/{found["number"]:04}.json', {
            'number': found['number'], 'title': found['title'], 'state': found['state'],
            'state_reason': found['state_reason'],
            'author': found['user']['login'], 'created': found['created_at'],
            'updated': found['updated_at'], 'closed': found['closed_at'],
            'labels': sorted(l['name'] for l in found['labels']),
            'milestone': found['milestone']['title'] if found['milestone'] else None,
            'status': statuses.get(found['number']), 'body': found['body'],
            'blocked_by': numbers(relations[found['number']]['blockedBy']),
            'parent': (relations[found['number']]['parent'] or {}).get('number'),
            'comments': sorted(comments.get(found['number'], []), key=lambda c: c['created'])})
    write('labels.json', sorted(({'name': l['name'], 'color': l['color'],
                                  'description': l['description']} for l in pages('labels?')),
                                key=lambda l: l['name'].lower()))
    write('milestones.json', sorted(({'title': m['title'], 'description': m['description'],
                                      'state': m['state'], 'due': m['due_on']}
                                     for m in pages('milestones?state=all')),
                                    key=lambda m: m['title']))
    write('statuses.json', list(project['statuses']))
    print(f'{args.dir}: {len(issues)} issues, {sum(map(len, comments.values()))} comments')
