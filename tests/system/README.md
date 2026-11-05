# System tests

Three suites share container helpers under `lib/container_runtime.sh` but use different runners.

| Suite | Runner | Scenarios | Needs release bundle |
| --- | --- | --- | --- |
| **hermetic** | `scripts/run-local-system-tests.sh` | `tests/system/scenarios/*/*` except `install/` | Built into Fedora runtime image from local `build/rqp` |
| **install** | `scripts/run-install-system-tests.sh` | `tests/system/scenarios/install/*/scenario.sh` (`scenario_mode=install_host`) | Bookworm release tarball (`build-linux-release-bundle.sh`) |
| **live** | `scripts/run-live-system-tests.sh` | `tests/system/live/matrix.tsv` | Yes + `reqpack-plugins` |

Orchestrator:

```bash
bash scripts/run-system-test-suites.sh --suite hermetic
RELEASE_BUNDLE=/tmp/rqp.tar.gz bash scripts/run-system-test-suites.sh --suite install
bash scripts/run-system-test-suites.sh --suite all --bundle /tmp/rqp.tar.gz
```

Make targets: `make system-tests`, `make system-tests-install`, `make system-tests-all`, `make system-tests-live`.

Install suite details: [`install-minimal/README.md`](install-minimal/README.md) (historical path) and [`install/run-install-scenario.sh`](install/run-install-scenario.sh).
