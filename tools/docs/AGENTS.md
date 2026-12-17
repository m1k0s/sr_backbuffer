# tools/docs

`doxygen2md.py` makes the API wiki from the headers' Doxygen (its docstring lists the pages and
options). What a change can break:

- Each Doxygen group is a wiki page named by its title, so titles differ across headers. Every
  public declaration of a header with groups is in one: inside a group's `@{ ... @}`
  (`@defgroup` where it starts, `@addtogroup` where it resumes), or `@ingroup` in its own
  comment. The script fails on a header that mixes grouped and ungrouped declarations. A header
  without groups (`sr_assets.h`, `nuklear_backbuffer.h`, `app.h`, `platform.h`) is one
  page. `app.h` and `platform.h` go under Home's "Writing an app" (`APP_HEADERS`).
- A group's introduction is the text after its `@defgroup` line; its first sentence lists it on
  Home and on its header's page.
- Doxygen reads one branch of each `#if`: a macro defined in several shows no value.
- Publishing: the wiki is a git repository of its own, `sr_backbuffer.wiki.git`, on Gitea and
  on GitHub. Run the script on master into a clone of it, with that host's `--source-link`
  (Gitea's: `http://debian.local:3000/m1k0s/sr_backbuffer/src/commit/{commit}/{path}#L{line}`),
  so that its links name a commit the host has, then commit and push (the user pushes to
  GitHub). Pages are never edited in the wiki: a page without the script's name in it is kept.
