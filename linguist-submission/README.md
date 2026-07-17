# Getting Vex recognized by GitHub Linguist

This folder is everything needed to file a real pull request against
[github-linguist/linguist](https://github.com/github-linguist/linguist) —
the project that decides what "Vex" (and every other language shown in
GitHub's language bar / syntax highlighting) means to GitHub. It is **not**
something you can file today; see "Current status" below.

## Current status: blocked on real-world usage, not on prep work

Per Linguist's own [`CONTRIBUTING.md`](https://github.com/github-linguist/linguist/blob/main/CONTRIBUTING.md),
a new language extension needs, at minimum:

- **At least 2,000 files** using the extension, indexed by GitHub code
  search, added in the last year, excluding forks (this is the bar for an
  extension expected to show up more than once per repo, which `.vex`/`.vh`
  are)
- Those files spread across a **reasonable number of distinct `:user/:repo`
  combinations** - a pile of files in one repo doesn't count
- The PR template requires you to link the actual GitHub code-search results
  demonstrating this

A brand-new language has none of that yet. No amount of polishing this
folder changes that - adoption has to happen first, in public repos, before
a submission is reviewable. This folder exists so that when/if that happens,
filing the PR is a couple of hours of mechanical work instead of a
from-scratch effort.

## Heads up: `.vex` is already a used extension elsewhere

`.vex` is the established file extension for **VEX**, a decades-old file
format used in radio astronomy for VLBI (Very Long Baseline Interferometry)
observation schedules - there are existing public parsers/tools for it (e.g.
`pyvex`). If that community's `.vex` usage gets into Linguist first, or
already has, this submission would need to clear a higher bar: real,
non-trivial samples for *each* language sharing the extension, plus
something in the grammar/heuristics to tell them apart. This doesn't affect
the Vex interpreter, the installer, or the VS Code extension at all - it's
specific to the "get GitHub to recognize it" ambition. Worth knowing before
leaning further into `.vex` as the extension of choice if avoiding that
collision matters to you.

## What's in this folder

- `languages.yml.snippet` - the draft entry for `lib/linguist/languages.yml`,
  with notes on each field.
- `samples/Vex/` - real, working, non-trivial sample programs (a task
  tracker with disk persistence, a word-frequency counter, and a shared
  `.vh` header of string utilities). Linguist explicitly rejects "hello
  world" / tutorial-style samples, so these solve actual small problems
  instead. All three were run through the real interpreter and produce
  correct output - `word_count.vex` on `examples/demo.vex`-style input
  reports 17 words / 12 unique correctly, `task_tracker.vex` round-trips
  through disk correctly, etc. They're offered under the same MIT-compatible
  terms as the rest of this project, which satisfies Linguist's requirement
  that sample code be appropriately licensed.

## Step-by-step, for whenever usage clears the bar

1. **Confirm the bar is actually cleared.** Search
   `https://github.com/search?type=code&q=extension%3Avex` (and the same for
   `.vh`) and check the result count and spread across repos. Screenshot or
   link this in the PR - it's required, not optional.
2. **Publish the grammar in its own public repo.** Linguist doesn't store
   grammars itself - `script/add-grammar` vendors one in from an external
   repo. The `vex-language-support` VS Code extension's
   `syntaxes/vex.tmLanguage.json` (scope `source.vex`) is ready to reuse
   as-is; push that extension's repo (or just the grammar) somewhere public
   under its existing MIT license.
3. **Fork `github-linguist/linguist`**, then from the checkout:
   ```
   script/add-grammar https://github.com/<you>/vex-language-support
   ```
4. **Add the `languages.yml` entry** from `languages.yml.snippet` in this
   folder, in alphabetical order.
5. **Copy `samples/Vex/`** from this folder into linguist's `samples/Vex/`
   directory.
6. **Generate the language ID:**
   ```
   script/update-ids
   ```
7. **Run the test suite** (`bundle exec rake test`) and fix anything it
   flags - it checks sample/grammar/language consistency automatically.
8. **Open the PR** with: the code-search link from step 1, a note on the
   grammar source/license, and a one-line description of Vex. Expect review
   back-and-forth; Linguist's maintainers are deliberately conservative
   about additions, for good reason - the language list is a resource used
   by millions of repos.

## Reality check

None of this is a guarantee of acceptance even once usage exists - it's
just table stakes to be reviewable at all. If the goal is "Vex shows up
with its own color on GitHub," the actual work is getting people to use
`.vex`/`.vh` files in public repos, not anything in this folder.
