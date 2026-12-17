# AI-assisted development disclosure

Status: 2026-12-17. This is an unofficial fork of Tasmota for LILYGO T-Motor
and a planned 20-chamber aquarium fish feeder.

## Tools and work performed

OpenAI ChatGPT and Codex have assisted with reading the project instructions,
reviewing upstream source code and manufacturer documentation, proposing the
architecture, setting up the local Git repository, and writing project
documentation. Repository checks use Git, file hashes, and source comparisons.
No custom motor or feeder implementation has been added at this stage.

Future use may include code generation and test development. This disclosure
must be updated to reflect actual work and verification as it occurs.

## Verification limits

- The Tasmota v16.1.0 tag was resolved against the official Git remote and checked
  against the downloaded commit. This is not a claim of signature verification.
- Original project instructions and editor recommendations were preserved and
  checked with SHA-256 hashes.
- Original Tasmota drivers, libraries, build configuration, license and author
  notices are unchanged by this setup work.
- No firmware compilation, automated functional tests, flashing, or hardware
  tests have been performed for this project.
- Board revision, electrical details, mechanical tolerances, and actual motor
  behavior still require verification. The hardware audit is incomplete.
- AI-produced analysis can contain errors. No completed independent human review
  is claimed.

## Responsibility and upstream attribution

The project maintainer remains responsible for review, testing, hardware safety,
and release decisions. AI assistance does not replace these activities.
This disclosure applies to this fork's custom work and does not make claims about
the origin of upstream Tasmota code. Upstream license, copyright and author
notices remain applicable and unchanged.

Before publishing a release or submitting a pull request, recheck the then-current
upstream contribution rules, license and PR template, and disclose AI assistance
in the contribution description. No PR or release has been created by this setup.
