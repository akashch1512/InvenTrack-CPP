# StoreForge Deployment & Operations Manual

## 1. Native Build Deployment

### 1.1 Host Dependencies (Ubuntu/Debian)
```bash
sudo apt-get update && sudo apt-get install -y \
    build-essential \
    cmake \
    pkg-config \
    libpq-dev \
    libpqxx-dev \
    postgresql-client
```

### 1.2 Compiling from Source
```bash
# Clone repository
git clone https://github.com/akashch1013/InvenTrack-CPP.git
cd InvenTrack-CPP

# Configure CMake with Release optimization
cmake -B build -S . \
    -DCMAKE_BUILD_TYPE=Release \
    -DSTOREFORGE_BUILD_TESTS=ON \
    -DSTOREFORGE_ENABLE_POSTGRES=ON

# Compile targets
cmake --build build --config Release -j$(nproc)

# Run test suite
ctest --test-dir build --output-on-failure
```

---

## 2. PostgreSQL Database Setup

### 2.1 Database Provisioning
```bash
# Login to postgres and create database
psql -U postgres -c "CREATE DATABASE storeforge_db;"

# Apply DDL schema
psql -U postgres -d storeforge_db -f sql/schema.sql

# Seed initial retail catalog
psql -U postgres -d storeforge_db -f sql/seed.sql
```

### 2.2 Environment Configuration
StoreForge supports configuration via environment variables:

| Variable | Default Value | Description |
|:---|:---|:---|
| `STOREFORGE_DB_HOST` | `localhost` | PostgreSQL host |
| `STOREFORGE_DB_PORT` | `5432` | PostgreSQL port |
| `STOREFORGE_DB_NAME` | `storeforge_db` | Database catalog name |
| `STOREFORGE_DB_USER` | `postgres` | Database username |
| `STOREFORGE_DB_PASS` | `postgres` | Database password |
| `STOREFORGE_POOL_MIN` | `2` | Minimum pooled connections |
| `STOREFORGE_POOL_MAX` | `10` | Maximum pooled connections |

---

## 3. Container Deployment (Docker & GitHub Packages)

### 3.1 Pulling from GitHub Container Registry (GHCR)
```bash
docker pull ghcr.io/akashch1013/inventrack-cpp:latest
```

### 3.2 Running the Container
```bash
docker run -it --rm \
    --name storeforge-pos \
    --network host \
    ghcr.io/akashch1013/inventrack-cpp:latest
```

### 3.3 Building the Docker Image Locally
```bash
docker build -t storeforge:local .
docker run -it --rm storeforge:local
```

---

## 4. Systemd Service Configuration

For dedicated POS counter kiosks, configure StoreForge as a managed service:

Create `/etc/systemd/system/storeforge.service`:
```ini
[Unit]
Description=StoreForge Retail Inventory and POS Billing System
After=network.target postgresql.service
Requires=postgresql.service

[Service]
Type=simple
User=storeforge
WorkingDirectory=/opt/storeforge
ExecStart=/opt/storeforge/bin/storeforge_cli
Restart=on-failure
RestartSec=5s

[Install]
WantedBy=multi-user.target
```

Enable and start the service:
```bash
sudo systemctl daemon-reload
sudo systemctl enable storeforge
sudo systemctl start storeforge
```

---

## 5. Live Demo Hosting on Azure App Service

The browser-terminal demo (`demo/Dockerfile`) runs `ttyd` + `storeforge_cli` (SQLite) on port `7681` and is deployed to **Azure App Service for Linux (Custom Container)** on a B1 plan via `.github/workflows/deploy-azure.yml`.

### 5.1 One-Time Azure Setup

```bash
az group create -n rg-inventrack-demo -l centralindia
az acr create -g rg-inventrack-demo -n <acrname> --sku Basic
az appservice plan create -g rg-inventrack-demo -n plan-inventrack --is-linux --sku B1
az webapp create -g rg-inventrack-demo -p plan-inventrack -n <app-name> \
  --deployment-container-image-name <acrname>.azurecr.io/inventrack-demo:latest
az webapp config set -g rg-inventrack-demo -n <app-name> --web-sockets-enabled true --always-on true
az webapp config appsettings set -g rg-inventrack-demo -n <app-name> \
  --settings WEBSITES_PORT=7681
az webapp identity assign -g rg-inventrack-demo -n <app-name>
```

Grant the web app's managed identity `AcrPull` on the ACR:
```bash
PRINCIPAL_ID=$(az webapp identity show -g rg-inventrack-demo -n <app-name> --query principalId -o tsv)
ACR_ID=$(az acr show -g rg-inventrack-demo -n <acrname> --query id -o tsv)
az role assignment create --assignee "$PRINCIPAL_ID" --role AcrPull --scope "$ACR_ID"
```

### 5.2 GitHub Actions OIDC Setup

Create an Entra ID app registration with a federated credential for `repo:<owner>/InvenTrack-CPP:ref:refs/heads/main` (no client secret). Assign:
- `AcrPush` on the Azure Container Registry
- `Website Contributor` on the App Service web app

Configure these GitHub repository **Secrets** and **Variables** (and `production` environment if used):
- **Secrets**: `AZURE_CLIENT_ID`, `AZURE_TENANT_ID`, `AZURE_SUBSCRIPTION_ID`
- **Variables**: `ACR_NAME`, `AZURE_WEBAPP_NAME`, `AZURE_RG`

### 5.3 Portfolio Embed & App Service Notes

Embed the demo in your portfolio with a plain `<iframe>` (no CORS or WebSocket proxy setup is required on the portfolio site because `ttyd -I` serves `demo/web/index.html` and the WebSocket from the same origin):

```html
<iframe src="https://<app-name>.azurewebsites.net/" title="InvenTrack live demo" loading="lazy"></iframe>
```

- **TLS & Port**: App Service terminates TLS and forwards to `WEBSITES_PORT=7681`.
- **Keepalive & Limits**: `ttyd -P 30` sends WebSocket pings every 30s (preventing Azure's ~4-minute idle connection timeout), `-m 20` caps concurrent sessions, and `demo/session.sh` enforces a 10-minute (`timeout 600`) cap per session.
- **Rollback**: `deploy-azure.yml` deploys by `${{ github.sha }}`; to roll back, re-run the workflow on an earlier commit or redeploy a previous SHA tag.
