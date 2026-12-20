# Documentation

This site is built with [MkDocs](https://www.mkdocs.org/) and the [Material](https://squidfunk.github.io/mkdocs-material/) theme, from `mkdocs.yml` at the repository root and the pages in `docs/`. The README only holds the overview and a quick start; everything else is here.

## Build the site locally

From the repository root:

```shell
python3 -m venv .venv
. .venv/bin/activate
pip install -r docs/requirements.txt
mkdocs serve            # preview at http://127.0.0.1:8000, reloads on every change
mkdocs build --strict   # the check CI runs: any warning fails the build
```

The output goes to `site/`, which is not committed (`.gitignore`).

## What is where

- **Pages:** `docs/<section>/<page>.md`; the navigation is the `nav` list in `mkdocs.yml`. A new page must be added there.
- **Home Assistant files:** the pages show `docs/haconfig/*.yaml` straight from the files (`--8<-- "docs/haconfig/mqtt.yaml"`, snippets extension). Edit the yaml file, never a copy on a page. CI checks that these files parse.
- **Release notes:** `release-notes.md` includes `CHANGELOG.md`.
- **Screenshots:** `docs/images/`, also used by the README.
- **Not published** (`exclude_docs` in `mkdocs.yml`): `docs/3d models/`, the `.drawio` diagram sources, the `.pdf` service manual, `UserStories.md`, `claude.md`, `LILYGO-T5-CLIENT-PLAN.md`, `build.sh` and `requirements.txt`.

## CI

The `docs` job of [`.github/workflows/ci.yml`](https://github.com/vincentmakes/ComfoSense-Touch/blob/main/.github/workflows/ci.yml) runs `mkdocs build --strict` on every pull request and push to `main`. A broken link, a missing image, a missing snippet file or a page missing from the navigation fails it.

## Deployment (Cloudflare Pages)

Cloudflare Pages builds and publishes the site; there is no deploy workflow on GitHub.

| Setting | Value |
| --- | --- |
| Repository | `vincentmakes/ComfoSense-Touch` |
| Production branch | `main` |
| Build command | `bash docs/build.sh` |
| Build output directory | `site` |
| Custom domain | `docs-comfosense.verdet.me` |
