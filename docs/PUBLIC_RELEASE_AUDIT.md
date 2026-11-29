# Public Release Audit

Updated 2026-11-28 for the `public-preview` preparation branch.

## Intended repository boundary

The public repository contains the clean-room C++20 client, deterministic tests, synthetic protocol fixtures, build files, and implementation documentation. It does not contain the local Java reference server, a reference client, installed archives, account data, databases, logs, recordings, or reusable authentication/session material.

## Privacy and secret review

- No configured Git remote exists, so this repository has not been published from this checkout.
- Current tracked and untracked source was scanned for private-key headers, API/token patterns, personal Windows paths, account credentials, database URLs, and live addresses.
- The disposable account name was removed from audit documentation. Synthetic tests now use an explicit example passphrase rather than the commonly used local test password.
- Protocol fixtures are synthetic and contain no credentials, PICs, account identifiers, machine identifiers, client keys, or reusable session state.
- Loopback addresses and the default port are public configuration examples, not private network information.

## Files excluded from publication and releases

- `assets/` and all `*.wz` archives
- reference clients and servers
- `savegame.db`, SQLite sidecars, and other local databases
- `.env` files, local configuration overrides, certificates, and private keys
- build trees, executables, debug symbols, logs, crash dumps, screenshots, videos, and recordings
- installed JDK, analysis-tool, and client distributions

## Items requiring an owner decision before public launch

1. Add a client source license. No license currently grants third parties permission to modify or redistribute the code.
2. Decide whether the 38 tracked character-creation reference PNGs may be published. They total about 4.7 MiB and depict installed-client artwork. Remove them from the public branch if redistribution rights are uncertain; `.gitignore` cannot hide files already committed.
3. Decide whether the generated `docs/UI_SCHEMA.md` archive-node inventory is appropriate for public distribution.
4. If the Java reference server is to be shared, audit and license it as a separate repository. Its current checkout has no license file and contains local logs/configuration outside this client repository.
5. Perform a final history scan before pushing. If a true secret is discovered in history, rotate it first and rewrite the repository history; merely deleting it in a new commit is insufficient.

## Suggested GitHub layout

- Repository: client source only.
- Releases: compiled client plus required redistributable libraries, without runtime archives or populated configuration.
- Optional server: separate licensed repository or documented compatible-server link.
- Runtime content: supplied by each user outside Git.

Before the first push, review `git status`, commit the intended client changes on `public-preview`, create an empty private GitHub repository, add it as `origin`, and push this branch. Make the GitHub repository public only after the licensing and reference-image decisions above are resolved.
