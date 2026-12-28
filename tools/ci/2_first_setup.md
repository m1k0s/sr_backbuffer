# 2. Gitea's first setup

After [Docker and Gitea](1_server.md), in a browser and on the Mac. Next:
[the Linux runner](3_linux_runner.md).

Everything here is yours: the accounts, keys and tokens. A session never creates them or
handles their values.

## 1. The install page

Open http://debian.local:3000. The first visit shows Gitea's install page, filled in from
`compose.yaml`.

- Leave the settings as they are: SQLite, `debian.local`, SSH port 2222, base URL
  `http://debian.local:3000/`.
- Open **Administrator Account Settings** at the bottom and make the admin account: your
  username, email and a password of your choosing.
- **Install Gitea.** The install page is gone after this, and with registration off nobody else
  can make an account.

## 2. The Mac's SSH key

Git on the Mac pushes over SSH, so no password or token is involved. Gitea accepts ed25519 and
RSA (3072 bits or more) keys; the Mac's is `~/.ssh/id_rsa`, the one it already uses for debian.

```bash
pbcopy < ~/.ssh/id_rsa.pub
```

Avatar → **Settings → SSH / GPG Keys → Add Key**, paste, **Add Key**. Check from the Mac:

```bash
ssh -p 2222 git@debian.local
```

It answers `Hi there, <user>! You've successfully authenticated...` and closes (Gitea gives no
shell).

Then verify the key, which proves you hold its private half: pushing works without it, but
Gitea only shows commits signed with an unverified key as unverified. **Verify** beside the key
shows a token; sign it on the Mac, putting the token in place of `<token>`:

```bash
echo -n '<token>' | ssh-keygen -Y sign -n gitea -f ~/.ssh/id_rsa
```

Paste everything it prints, from `-----BEGIN SSH SIGNATURE-----` to
`-----END SSH SIGNATURE-----`, into the box and **Verify**. The key now shows **Verified Key**.

## 3. The repository

**+ → New Repository**:

| Field | Value |
|---|---|
| Name | `sr_backbuffer` |
| Visibility | private |
| Initialize Repository | **off**, so that it starts empty and the first push isn't refused (.gitignore, License and README only apply when it's on) |
| Default Branch | `master` (Gitea suggests `main`) |
| Object Format | `sha1`, the existing history's; it can't be changed later |
| Template | off |

## 4. The `local` remote

In the main checkout on the Mac (worktrees share its remotes):

```bash
git remote add local ssh://git@debian.local:2222/<user>/sr_backbuffer.git
```

```bash
git push local master
```

`origin` stays GitHub. Sessions push to `local` only: `wip/<checkout>` branches through
`tools/ci.py`, and `master` when you say so. You push `master` to GitHub when you choose.

What GitHub's `master` gains by itself, from pull requests merged there, comes in every hour: the
workflow `follow_github.yml` fast-forwards Gitea's `master` to it, and `tools/land.py` the main
checkout's to Gitea's. For it at once: **Actions → follow_github → Run workflow**.

The workflow fails when both have moved: something landed here that you hadn't pushed to GitHub
when a pull request was merged there. Merge the two in the main checkout, on `master` (the merge is
signed), and push the result to both:

```bash
git fetch origin && git merge origin/master
```

```bash
git push local master && git push origin master
```

## 5. The API token for `tools/ci.py`

`tools/ci.py` reads runs, jobs, runners and logs through Gitea's API, which a private repository
only answers with a token, and reruns a job that failed as the CI's, which takes write access.

Avatar → **Settings → Applications → Generate New Token**:

- Name: `ci.py`.
- Repository and Organization Access: **All**.
- Permissions: **repository: Read and Write**, everything else **No Access**. Actions' routes
  come under repository; there is no separate permission for them. Read alone works, but then
  `ci.py` can't rerun a job.

Copy the token and put it in the Mac's keychain. `security` prompts for it without showing it,
and it doesn't go into your shell's history:

```bash
security add-generic-password -a "$USER" -s gitea-local -w
```

Check (prints whether the item exists, not the token):

```bash
security find-generic-password -s gitea-local >/dev/null && echo found
```

Elsewhere than a Mac, `tools/ci.py` takes the token from `GITEA_TOKEN` instead. To replace it,
delete the old one in Gitea's **Applications** page, generate another, and run
`security add-generic-password` again with `-U` to update the item.
