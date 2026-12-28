# AI policy

sr_backbuffer welcomes AI tools, and is built with them. It also has rules for using them:

- **Disclose any use of AI.** A commit that an AI tool helped write says so in a trailer, such as
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Claude Code adds one itself; with
  another tool, add your own. A pull request names the tool and says how much of the change it
  wrote: a few lines, a first draft you reworked, or most of the code.
- **The human in the loop understands all of the code.** You can explain, without the tool's
  help, what every line of your change does, why it is there and how it meets the rest of the
  library: banding, the three pixel formats, fixed point, the ESP32. You have read it, run the
  checks in [CONTRIBUTING.md](CONTRIBUTING.md) yourself and looked at what it draws. If you
  can't, don't send it.
- **Issues and reviews have a human in the loop too.** AI may help you research and write them,
  but you read and edit the result before posting it. An AI draft tends to be long and to bury
  the point: cut it down to what you found and checked.
- **No AI-generated media.** Images, fonts, meshes, textures and animations are made by people
  or by code in this repository, such as `tools/fonts/make_fonts.py` and the mesh exporter. Text
  and code are the only AI-generated content allowed, under the rules above. The README's images
  are frames that the library itself draws.

A pull request or issue that breaks these rules is closed. Someone who keeps breaking them can no
longer contribute.

These rules apply to the maintainer as well: the maintainer's own commits carry the trailer, as
`git log` shows.

## Maintained by people

Every issue, pull request and comment is read by a person, and every change is merged by one.
Nothing is merged by a bot, an agent or an AI review alone.

Reviewing a change costs the maintainer time. A change sent without being understood moves the
work of checking it onto them: that is the cost these rules guard against. A change that is small,
tested and explained by its author is quick to review, whatever wrote its first draft.

## Built with AI

This policy isn't against AI. It comes from experience with it.

sr_backbuffer was a pet project for three years, from its first commit in August 2023: a
rasteriser for an ESP32 and its panels, worked on now and then. A couple of months of focused work
with Claude Code took it from there to 1.0.

That only worked because a person stayed in the loop. Every design was agreed before it was
built, every change was read, tested on every platform and timed on the boards, and anything
that didn't hold up was thrown away. [AGENTS.md](AGENTS.md) holds the conventions that made it
work, written for people and coding agents alike. Follow it, and use whatever tools help you.
