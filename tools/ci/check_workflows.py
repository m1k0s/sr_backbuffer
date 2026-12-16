#!/usr/bin/env python3
"""Checks the workflows' expressions against what GitHub allows where, which the local Gitea
doesn't enforce: GitHub refuses a whole workflow over one context used where it isn't available
(the runner context in a job's env, say), and runs none of its jobs.

    tools/ci/check_workflows.py [FILE.yml...]     # .github/workflows/*.yml by default

Each ${{ }} (and a bare if:, which is an expression whole) may name only the contexts, and call
only the restricted functions, that GitHub's table gives its key; a key the table doesn't list
takes no expression. Prints each failure, and exits 1 if there was one. Reads the subset of YAML
the workflows use (block mappings and lists, | and > scalars), line by line. Python's standard
library only.
"""

import glob
import os
import re
import sys

# GitHub's "Context availability" table, as it stands at
# https://docs.github.com/en/actions/reference/workflows-and-actions/contexts: the workflow key,
# the contexts it may name and the restricted functions it may call. A key covers everything
# below it. Update it from the page when GitHub changes it.
STEP = 'github needs strategy matrix job runner env vars secrets steps inputs'
TABLE = '''
run-name                                         | github inputs vars |
concurrency                                      | github inputs vars |
env                                              | github secrets inputs vars |
jobs.*.concurrency                               | github needs strategy matrix inputs vars |
jobs.*.container                                 | github needs strategy matrix vars inputs |
jobs.*.container.credentials                     | github needs strategy matrix env vars secrets inputs |
jobs.*.container.env.*                           | github needs strategy matrix job runner env vars secrets inputs |
jobs.*.container.image                           | github needs strategy matrix vars inputs |
jobs.*.continue-on-error                         | github needs strategy vars matrix inputs |
jobs.*.defaults.run                              | github needs strategy matrix env vars inputs |
jobs.*.env                                       | github needs strategy matrix vars secrets inputs |
jobs.*.environment                               | github needs strategy matrix vars inputs |
jobs.*.environment.url                           | github needs strategy matrix job runner env vars steps inputs |
jobs.*.if                                        | github needs vars inputs | always cancelled success failure
jobs.*.name                                      | github needs strategy matrix vars inputs |
jobs.*.outputs.*                                 | STEP |
jobs.*.runs-on                                   | github needs strategy matrix vars inputs |
jobs.*.secrets.*                                 | github needs strategy matrix secrets inputs vars |
jobs.*.services                                  | github needs strategy matrix vars inputs |
jobs.*.services.*.credentials                    | github needs strategy matrix env vars secrets inputs |
jobs.*.services.*.env.*                          | github needs strategy matrix job runner env vars secrets inputs |
jobs.*.steps.continue-on-error                   | STEP | hashFiles
jobs.*.steps.env                                 | STEP | hashFiles
jobs.*.steps.if                                  | github needs strategy matrix job runner env vars steps inputs | always cancelled success failure hashFiles
jobs.*.steps.name                                | STEP | hashFiles
jobs.*.steps.run                                 | STEP | hashFiles
jobs.*.steps.timeout-minutes                     | STEP | hashFiles
jobs.*.steps.with                                | STEP | hashFiles
jobs.*.steps.working-directory                   | STEP | hashFiles
jobs.*.strategy                                  | github needs vars inputs |
jobs.*.timeout-minutes                           | github needs strategy matrix vars inputs |
jobs.*.with.*                                    | github needs strategy matrix inputs vars |
on.workflow_call.inputs.*.default                | github inputs vars |
on.workflow_call.outputs.*.value                 | github jobs vars inputs |
'''
CONTEXTS = set('github env vars job jobs steps runner secrets strategy matrix needs inputs'.split())
RESTRICTED = set('always cancelled success failure hashFiles'.split())
LITERALS = set('true false null'.split())


def parse_table():
    rows = []
    for line in TABLE.strip().splitlines():
        key, contexts, functions = (part.strip() for part in line.split('|'))
        contexts = STEP if contexts == 'STEP' else contexts
        rows.append((key.split('.'), set(contexts.split()), set(functions.split())))
    return rows


ROWS = parse_table()


def row_for(path):
    """The table's row for a key's path (its keys, list items left out): the longest row that
    is a prefix of it, or None."""
    best = None
    for row in ROWS:
        pattern = row[0]
        if len(pattern) <= len(path) and all(p in ('*', k) for p, k in zip(pattern, path)):
            if best is None or len(pattern) > len(best[0]):
                best = row
    return best


def check_text(file, number, path, text, failures):
    """Checks the expressions in one line of a key's value."""
    if path[-1] == 'if' and '${{' not in text:
        expressions = [text]
    else:
        expressions = re.findall(r'\$\{\{(.*?)\}\}', text)
    if not expressions:
        return
    where = '%s:%d: %s' % (file, number, '.'.join(path))
    row = row_for(path)
    if row is None:
        failures.append('%s: GitHub allows no expression here' % where)
        return
    for expression in expressions:
        expression = re.sub(r"'(?:[^']|'')*'", "''", expression)
        for match in re.finditer(r'(?<![\w.\-])([A-Za-z_][\w-]*)\s*(\()?', expression):
            name, call = match.group(1), match.group(2)
            if call:
                if name in RESTRICTED and name not in row[2]:
                    failures.append('%s: GitHub allows no %s() here' % (where, name))
            elif name in LITERALS:
                continue
            elif name not in CONTEXTS:
                failures.append('%s: no context %s' % (where, name))
            elif name not in row[1]:
                failures.append('%s: GitHub allows no %s context here (only %s)'
                                % (where, name, ', '.join(sorted(row[1]))))


def check_file(file, failures):
    stack = []          # (indent, key) of the keys enclosing the line
    block = None        # (indent, path) of the key whose | or > scalar the lines are in
    with open(file, encoding='utf-8') as f:
        lines = f.read().splitlines()
    for number, line in enumerate(lines, 1):
        stripped = line.strip()
        indent = len(line) - len(line.lstrip(' '))
        if block is not None:
            if stripped == '' or indent > block[0]:
                check_text(file, number, block[1], stripped, failures)
                continue
            block = None
        if stripped == '' or stripped.startswith('#'):
            continue
        # A list item: its keys sit past its dash, and it adds nothing to the path.
        while stripped.startswith('- ') or stripped == '-':
            while stack and stack[-1][0] >= indent:
                stack.pop()
            rest = stripped[1:].lstrip(' ')
            indent += len(stripped) - len(rest)
            stripped = rest
        match = re.match(r'''([\w.\-]+|'[^']*'|"[^"]*")\s*:(?:\s+(.*))?$''', stripped)
        if not match:
            while stack and stack[-1][0] >= indent:
                stack.pop()
            if stack:
                check_text(file, number, [k for _, k in stack], stripped, failures)
            continue
        while stack and stack[-1][0] >= indent:
            stack.pop()
        stack.append((indent, match.group(1).strip('\'"')))
        path = [k for _, k in stack]
        value = (match.group(2) or '').strip()
        if re.match(r'[|>][-+0-9]*(\s+#.*)?$', value):
            block = (indent, path)
        elif value:
            check_text(file, number, path, value, failures)


def main():
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    files = sys.argv[1:] or sorted(glob.glob(os.path.join(repo, '.github', 'workflows', '*.yml')))
    failures = []
    for file in files:
        check_file(os.path.relpath(file), failures)
    for failure in failures:
        print(failure)
    print('%d workflow(s), %s' % (len(files), '%d failure(s)' % len(failures) if failures
                                  else 'every expression where GitHub allows it'))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.stdout.reconfigure(line_buffering=True)
    sys.exit(main())
