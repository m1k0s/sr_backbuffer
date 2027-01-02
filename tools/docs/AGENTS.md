# tools/docs

`doxygen2md.py` makes the API wiki from the headers' Doxygen (its docstring lists the pages and
options). What a change can break:

- Each Doxygen group is a wiki page named by its title, so titles differ across headers. Every
  public declaration of a header with groups is in one: inside a group's `@{ ... @}`
  (`@defgroup` where it starts, `@addtogroup` where it resumes), or `@ingroup` in its own
  comment. The script fails on a header that mixes grouped and ungrouped declarations. A header
  without groups (`sr_assets.h`, `nuklear_backbuffer.h`, `sr_esp32.h`, `app.h`, `platform.h`) is
  one page. `app.h` and `platform.h` go under Home's "Writing an app" (`APP_HEADERS`).
- A group's introduction is the text after its `@defgroup` line; its first sentence lists it on
  Home and on its header's page.
- A guide is a Markdown file in `docs/`, listed in `GUIDES`: its title names its page, so it differs
  from every group's. Link to repository files relatively (the script makes them source links, and
  an image's a link to the raw file), to a header's page as the header (`../lib/sr_3d/sr_3d.h`) and to
  a group's as its header and the page's name (`../lib/sr_3d/sr_3d.h#Picking`): the header in the
  repository, the page in the wiki. No path to the wiki works on both GitHub and Gitea.
- Doxygen reads one branch of each `#if`: a macro defined in several shows no value.
- Publishing: the wiki is a git repository of its own, `sr_backbuffer.wiki.git`, on Gitea and
  on GitHub, published by hand when the docs have changed enough: `tools/land_wiki.py` on master
  in the main checkout (into `../sr_backbuffer.wiki`, a clone of Gitea's), and GitHub's
  `wiki.yml` workflow, started by hand. Its links name a commit the host must have. Pages are
  never edited in the wiki: a page without the script's name in it is kept.

`perfetto_picture.py` takes `docs/profiling_perfetto.webp` from a trace (its docstring has the
commands). A new picture changes the numbers around it in `docs/profiling.md`, from the same
recording: the frame's time, the table, what is concluded from it and `--trace`'s sample output. The
sample of `-DSR_PROBES=1` is a run of its own, with the page's `log_probes()` and `animate` probe
put into Ruin Dash for it.
