# A git revision's files in a folder of their own, to build beside the working tree's: for
# tools/board.py (--rev, --against) and tools/check/codegen.py (--sizes).
import os, shutil, subprocess, sys, tempfile


def checkout(repo, rev, progress):
    # The revision's files in a temporary folder, with this machine's settings, if any (the
    # boards' ports). The caller removes it. progress is called with what to tell the user.
    tool = os.path.basename(sys.argv[0])

    def git(*a):
        return subprocess.run(['git', '-C', repo, *a], capture_output=True, text=True)
    if git('cat-file', '-e', f'{rev}^{{commit}}').returncode != 0:
        progress(f'fetching {rev}')
        if git('fetch', '-q', '--depth=1', 'origin', rev).returncode != 0:
            sys.exit(f'{tool}: no revision {rev}, here or on origin (which can give only a branch, a tag or a '
                     'full SHA)')
        rev = 'FETCH_HEAD'
    folder = tempfile.mkdtemp(prefix='board_rev_')
    archive = subprocess.Popen(['git', '-C', repo, 'archive', rev], stdout=subprocess.PIPE)
    subprocess.run(['tar', '-x', '-C', folder], stdin=archive.stdout, check=True)
    if archive.wait() != 0:
        sys.exit(f'{tool}: git archive {rev} failed')
    local = os.path.join(repo, 'platformio_local.ini')
    if os.path.exists(local):
        shutil.copy(local, folder)
    return folder
