# Minimal `install.sh` container tests

Install scenarios live under **`../scenarios/install/`** and run via the **install system-test suite** (not the hermetic Fedora runner).

| Scenario | Image | Expectation |
| --- | --- | --- |
| `debian-bootstrap` | `debian:bookworm-slim` | `install.sh` bootstraps tools with `apt`, installs from offline `file://` release fixture |
| `debian-tools-only` | `debian-bookworm-tools` image | Only `curl`/`tar`/`python3`/`git` (+ ca-certificates); offline install |
| `alpine-no-tools` | `alpine:3.20` | Fails with `Missing curl/tar/python3/git` |

## Run

```bash
bash .github/scripts/build-linux-release-bundle.sh "$PWD" /tmp/rqp-test.tar.gz
bash scripts/run-install-system-tests.sh --bundle /tmp/rqp-test.tar.gz --repo-root "$PWD"
# or
make system-tests-install BUNDLE=/tmp/rqp-test.tar.gz
```

Single scenario:

```bash
bash scripts/run-install-system-tests.sh --bundle /tmp/rqp-test.tar.gz --scenario debian-bootstrap --repo-root "$PWD"
```

## Layout

- `../install/lib/fixture.sh` — offline release API fixture
- `../install/run-install-scenario.sh` — one scenario, clean container
- `../install/images/debian-bookworm-tools/` — tools-only runtime image
- `prepare_release_fixture.sh` — thin wrapper around `fixture.sh` (back-compat)

CI: job `minimal-install-tests` in `.github/workflows/tests.yml` calls `.github/scripts/run-minimal-install-tests.sh`, which execs `run-install-system-tests.sh`.

## Documented Linux requirements

See scenario table above plus runtime **glibc** match for the release bundle (Bookworm-built artifacts on `debian:bookworm-slim`).
