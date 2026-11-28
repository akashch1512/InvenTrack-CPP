# InvenTrack Live Demo — SQLite + Browser Terminal (plan for Gemini 3.8)

## Context
InvenTrack (code name `StoreForge`, binary `storeforge_cli`) is a C++17 inventory + POS app. Today it runs only with in-memory repos (data lost on exit) or PostgreSQL (too heavy for a public demo). Goal: a visitor on the portfolio site opens one section, gets a **real, isolated terminal running the real binary**, backed by a **throwaway SQLite DB**, with a short guided list of things to try. No fake terminal, no mock data, no marketing fluff.

Architecture (one line): `browser (xterm.js) ⇄ WebSocket ⇄ ttyd ⇄ storeforge_cli --db /tmp/session-XXXX.db` inside one small Docker container.

---

## Part 1 — SQLite backend (C++)

The repository interfaces already isolate storage, so this is additive. Mirror `PostgresRepositories` exactly.

1. **CMake** (`CMakeLists.txt`): add `option(STOREFORGE_ENABLE_SQLITE ... ON)`; `find_package(SQLite3 REQUIRED)` (system `libsqlite3-dev`); link `SQLite::SQLite3`; define `STOREFORGE_HAS_SQLITE=1`. Do not touch the Postgres block.
2. **New files**
   - `include/storeforge/db/SqliteDatabase.hpp` + `src/db/SqliteDatabase.cpp` — RAII wrapper: open (`PRAGMA foreign_keys=ON; PRAGMA journal_mode=WAL`), `exec(sql)`, small prepared-statement helper, `begin()/commit()/rollback()`.
   - `include/storeforge/repo/SqliteRepositories.hpp` + `src/repo/SqliteRepositories.cpp` — `SqliteItemRepository`, `SqliteVendorRepository`, `SqliteReceiptRepository`, `SqliteAuditLogRepository` implementing `IItemRepository`, `IVendorRepository`, `IReceiptRepository`, `IAuditLogRepository` (`include/storeforge/repo/I*.hpp`). Copy row→domain mapping logic from `src/repo/PostgresRepositories.cpp` (`mapRowToItem` switching on `item_type` STANDARD/PERISHABLE/WARRANTY).
   - `sql/sqlite/schema.sql` — port of `sql/schema.sql`: `BIGSERIAL→INTEGER PRIMARY KEY AUTOINCREMENT`, `NUMERIC→REAL`, `TIMESTAMPTZ→TEXT (ISO-8601)`, drop `uuid-ossp`, drop the regex email CHECK, keep the other CHECKs, indexes and the 4 views (rewrite date functions with `date()`/`julianday()`). Replace `updated_at` trigger with SQLite `AFTER UPDATE` triggers.
   - `sql/sqlite/seed.sql` — same 3 vendors + 7 items as `seedInitialDemoData()` in `src/main.cpp`, with expiry dates relative (`date('now','+1 day')`, `+3`, `+14`) so milk is always 50% markdown and bread 25% on every fresh session.
   - Embed both SQL files into the binary (CMake `file(READ)` → generated header), so the binary needs no files at runtime.
3. **Atomic checkout**: `BillingService::checkout` (`src/service/BillingService.cpp:91`) does manual compensation. Keep it, but the SQLite receipt repo's `save()` must write receipt + line items in one `BEGIN/COMMIT`. No service changes needed.
4. **`src/main.cpp`** — flags:
   - `--db <path>`: use SQLite; if file is new, run embedded schema + seed.
   - `--reset`: delete & re-seed the DB.
   - no flag: current in-memory behaviour (keeps existing tests/CI green).
   - `--test-run` stays.
5. **Tests**: `tests/SqliteRepoTests.cpp` using `:memory:` — save/find each entity, polymorphic item round-trip, checkout persists receipt + decrements stock + writes SALE audit rows, failed checkout leaves stock unchanged. Add to `tests/CMakeLists.txt`.

## Part 2 — CLI fixes so strangers can't break it

Visitors will type garbage. Fix in `src/cli/CliApp.cpp`:
1. **Input robustness**: `run()` uses `in >> choice` (line ~408); a letter ends the program. Replace all `in >> x` reads (lines 145–248) with one helper `readLine()` + `parseInt()` that reprompts on bad input; EOF exits cleanly.
2. **Add two missing actions** (today you can't create anything): `Add item` (prompts type → common fields → type-specific fields; uses `InventoryService::registerItem`) and `Add vendor`. Renumber menu; `0` = exit.
3. **Small polish**: banner shows `InvenTrack · SQLite session · data resets when you close the tab`; `h` reprints menu; clear success/error lines (reuse `TablePrinter::green/red`). Keep the existing table output — it's already good.

Final menu:
```
1 Inventory   2 New sale (POS)   3 Restock   4 Write-off
5 Add item    6 Vendors          7 Add vendor 8 Analytics
9 Audit log   h Help             0 Exit
```

## Part 3 — Demo server (Docker)

`demo/Dockerfile` (multi-stage, Ubuntu 22.04 like the root `Dockerfile`, built with `-DSTOREFORGE_ENABLE_POSTGRES=OFF`):
- runtime: `ttyd` + `libsqlite3-0` + `storeforge_cli`, non-root user.
- `demo/session.sh`: `db=$(mktemp /tmp/it-XXXX.db); trap 'rm -f $db*' EXIT; timeout 600 storeforge_cli --db "$db"` — every WebSocket connection = fresh process + fresh DB, deleted on disconnect, 10-min cap.
- `ttyd -W -p 7681 -m 20 -P 30 -O -I /app/web/index.html session.sh` (`-m` max clients, `-P` ping, `-O` same-origin only, `-I` serves our custom page from Part 4 instead of ttyd's default UI).
- `docker run --read-only --tmpfs /tmp --memory 256m --cpus 0.5 --pids-limit 64`. Host on Fly.io/Render/any VPS behind HTTPS (`wss://`).

## Part 4 — The website section (the part that must not look like AI slop)

One section on the existing portfolio page (embedded via iframe, Part 5), not a separate landing page. A single self-contained `demo/web/index.html` (CSS and JS inline, because `ttyd -I` serves one file), xterm.js + `xterm-addon-fit` from a pinned CDN version. Transparent page background so it blends into the portfolio. WebSocket URL is relative: `new URL('ws', location.href)` with `wss:` when the page is https.

**Layout (desktop ≥1024px)**
```
InvenTrack — live demo
A C++17 inventory and point-of-sale system. This is the real binary on a
private SQLite database. Nothing you do affects anyone else.

┌───────────────────────────────────────────┐  Try this
│ ● ● ●   inventrack — session 4f2a   Reset │  1  See the stock
│                                           │     Press 1. Bread is below its
│  (xterm.js, 100 cols × 30 rows)           │     reorder point (red).
│                                           │  2  Sell milk at a markdown
│                                           │     2 → PERI-MLK-01 → 2 → done.
│                                           │     Expires tomorrow: 50% off.
│                                           │  3  Restock the bread
│                                           │  4  Check the audit trail
│                                           │  5  Try to oversell → rollback
└───────────────────────────────────────────┘  6  Read today's revenue
 Sandboxed · SQLite · resets on close · 10 min   C++17 · SQLite · GitHub ↗
```
- Terminal ~65% width, scenario list ~35%. Below 1024px: stack, scenarios collapse into a horizontal scroll of numbered chips under the terminal. On phones show a note: "Best on a keyboard" but still work.

**Scenario list behaviour**
- Each item: number, a plain verb title, one line of exact keys (`<kbd>` styled), one line of *what to notice* (the domain rule: markdown, low-stock alert, warranty fee, rollback). That last line is what sells the engineering.
- A small **Run** button per item types the keys into the session (send through the socket with ~40 ms delay per keystroke so the visitor watches it happen). Then the scenario gets a quiet check mark.
- Scenario 5 (oversell 999 laptops) is deliberate: shows the `InsufficientStockException` and unchanged stock.

**Visual rules**
- Colours: page uses the site's existing background. Terminal `#0d1117` bg, `#e6edf3` fg, one accent (amber `#f0b429`) only for focus ring, active scenario number and the Run button. No gradients, no glows, no glassmorphism, no emoji, no stock icons.
- Type: terminal `JetBrains Mono` 14px/1.35; page text = the site's body font. Headings sentence case, no "Revolutionize/Seamless/Powerful".
- Terminal chrome: thin 1px `#30363d` border, 8px radius, title bar with three muted dots, session id, `Reset` text button (closes socket, reconnects = fresh DB).
- Copy is factual and short. Exactly the intro sentence above plus the footer line.

**States (all must be designed, not left default)**
- *Idle (before click)*: terminal shows a static, dimmed screenshot-like frame of the menu with a centered "Start session" button — avoids spinning up a process for every page view (connect only on click / when visitor presses a key).
- *Connecting*: "Starting a private session…" line inside the terminal.
- *Disconnected / timeout*: "Session ended. Your data was deleted." + Restart button.
- *Server full* (ttyd `-m` reached) or unreachable: "Demo is busy right now — try again in a minute, or run it locally:" + one-line `docker run` command with copy button.

**JS (inline `<script>`, ~100 lines, no framework)**: create xterm, fit addon, connect to the relative `/ws` using ttyd's `tty` subprotocol (send `{"AuthToken":"","columns":c,"rows":r}` first; input frames prefixed `'0'`, resize `'1'+JSON`; output frames prefixed `'0'`). `runScenario(keys)` queues keystrokes. Handle `close` → disconnected state. Keyboard: terminal gets focus on click; `Esc` leaves terminal focus for accessibility.

## Part 5 — Host on Azure App Service (GitHub Actions)

Target: **Azure App Service for Linux, custom container**, one B1 plan. The container from Part 3 runs as-is; the website section connects to `wss://<app-name>.azurewebsites.net/ws`.

**One-time Azure setup (document as commands in `docs/DEPLOYMENT.md`)**
```
az group create -n rg-inventrack-demo -l centralindia
az acr create -g rg-inventrack-demo -n <acrname> --sku Basic
az appservice plan create -g rg-inventrack-demo -n plan-inventrack --is-linux --sku B1
az webapp create -g rg-inventrack-demo -p plan-inventrack -n <app-name> \
  --deployment-container-image-name <acrname>.azurecr.io/inventrack-demo:latest
az webapp config set -g rg-inventrack-demo -n <app-name> --web-sockets-enabled true --always-on true
az webapp config appsettings set -g rg-inventrack-demo -n <app-name> \
  --settings WEBSITES_PORT=7681 DEMO_ALLOWED_ORIGIN=https://<portfolio-domain>
az webapp identity assign -g rg-inventrack-demo -n <app-name>   # then grant AcrPull on the ACR
```
- Auth for CI: create an Entra app registration with a **federated credential** for `repo:<owner>/InvenTrack-CPP:ref:refs/heads/main` (OIDC, no client secret). Give it `AcrPush` on the ACR and `Website Contributor` on the web app.
- GitHub repo secrets/vars: `AZURE_CLIENT_ID`, `AZURE_TENANT_ID`, `AZURE_SUBSCRIPTION_ID`; vars `ACR_NAME`, `AZURE_WEBAPP_NAME`, `AZURE_RG`.

**Workflow `.github/workflows/deploy-azure.yml`**
- Trigger: `push` to `main` touching `src/**`, `include/**`, `sql/**`, `demo/**`, `CMakeLists.txt`; plus `workflow_dispatch`.
- `permissions: id-token: write, contents: read`.
- Job `test`: reuse the build+ctest steps from `.github/workflows/ci.yml` with `-DSTOREFORGE_ENABLE_POSTGRES=OFF` (deploy never ships a red build).
- Job `deploy` (`needs: test`, `environment: production`):
  1. `actions/checkout@v4`
  2. `azure/login@v2` with the three OIDC ids
  3. `az acr login -n $ACR_NAME`
  4. `docker build -f demo/Dockerfile -t $ACR_NAME.azurecr.io/inventrack-demo:${{ github.sha }} -t ...:latest .` and push both tags
  5. `azure/webapps-deploy@v3` with `app-name: $AZURE_WEBAPP_NAME`, `images: $ACR_NAME.azurecr.io/inventrack-demo:${{ github.sha }}` (deploy by SHA, so rollback = redeploy old SHA)
  6. Smoke check: `curl -fsS https://$AZURE_WEBAPP_NAME.azurewebsites.net/ --retry 10 --retry-delay 6` returns 200.
- Keep the existing `publish-package.yml` (GHCR) untouched.

**App Service specifics the container must respect**
- Listen on `0.0.0.0:7681` (matches `WEBSITES_PORT`). App Service terminates TLS, so ttyd runs plain HTTP/WS inside.
- `docker run` flags (`--read-only`, `--memory`, `--pids-limit`) don't exist on App Service: limits come from the B1 plan + `ttyd -m 20` + `timeout 600` in `session.sh`. `/tmp` is writable inside the container, which is all SQLite needs.
- Azure's load balancer drops idle connections after ~4 min: ttyd's ping (`-P 30`) keeps open sessions alive.
- Origin: the demo page is served by the same container (`ttyd -I`, see Part 3), so the WebSocket is same-origin and `ttyd -O` works with no CORS. The portfolio embeds it as `<iframe src="https://<app-name>.azurewebsites.net/" title="InvenTrack live demo" loading="lazy">`. Drop `DEMO_ALLOWED_ORIGIN`; instead send `Content-Security-Policy: frame-ancestors https://<portfolio-domain>` — ttyd can't set headers, so skip it unless a reverse proxy is added later (acceptable for a demo).
- Health: App Service pings `/`; ttyd serves the page there, so no extra endpoint.

## Part 6 — Run locally (README section, 3 commands)
```
cmake -B build -DSTOREFORGE_ENABLE_POSTGRES=OFF && cmake --build build -j
./build/storeforge_cli --db demo.db
docker build -f demo/Dockerfile -t inventrack-demo . && docker run -p 7681:7681 inventrack-demo
```

## Files touched
- Modify: `CMakeLists.txt`, `src/main.cpp`, `src/cli/CliApp.cpp`, `include/storeforge/cli/CliApp.hpp`, `tests/CMakeLists.txt`, `README.md`, `docs/DEPLOYMENT.md`
- Add: `include/storeforge/db/SqliteDatabase.hpp`, `src/db/SqliteDatabase.cpp`, `include/storeforge/repo/SqliteRepositories.hpp`, `src/repo/SqliteRepositories.cpp`, `sql/sqlite/schema.sql`, `sql/sqlite/seed.sql`, `tests/SqliteRepoTests.cpp`, `demo/Dockerfile`, `demo/session.sh`, `demo/web/index.html`, `.github/workflows/deploy-azure.yml`

## Verification
1. `cmake --build build && ctest --test-dir build` — all existing + new SQLite tests pass; CI (`.github/workflows/ci.yml`) still green.
2. `./build/storeforge_cli --db /tmp/t.db`: sell 2 milk → quit → reopen same DB → stock is 16 and receipt/audit rows persist. `--reset` restores 18.
3. Type `abc`, empty lines, `-5`, Ctrl-D at every prompt → never crashes, never exits unless `0`/EOF.
4. `docker run` demo, open `demo/web/index.html` pointed at `ws://localhost:7681/ws`: two browser tabs get different session ids and independent stock; closing a tab removes its `/tmp/it-*.db`; 21st connection shows the "busy" state; idle 10 min → "Session ended".
5. Run all 6 scenarios via Run buttons; each produces the outcome its "what to notice" line claims.
6. Check at 375px, 768px, 1280px widths; Lighthouse accessibility ≥ 95; no console errors.
7. Azure: push to `main` → `deploy-azure.yml` runs test → build → push to ACR → deploy; the smoke check passes; `https://<app-name>.azurewebsites.net/` opens a working session over `wss://`; the iframe on the portfolio works; a session idle for 5 min is still connected (ping works); redeploying an older SHA through `workflow_dispatch` rolls back.
