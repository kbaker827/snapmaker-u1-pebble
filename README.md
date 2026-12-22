# Snapmaker U1 — Pebble Watch App

[![Buy Me a Coffee](https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png)](https://buymeacoffee.com/goofoo)

Monitor and control your **Snapmaker U1** from your wrist.

## Features

| Feature | Details |
|---|---|
| Print status | IDLE / RUNNING / PAUSED / FINISHED |
| Job name | Current filename (truncated to fit) |
| Progress | Visual progress bar + percentage |
| Temperatures | Nozzle and bed — current / target |
| Pause / Resume | One tap from the watch |
| Stop job | Cancel the current print |
| Manual refresh | Pull latest status on demand |
| Auto-poll | Updates every 5 seconds |

## Architecture

```
Pebble Watch (C)          Phone (PebbleKit JS)          Snapmaker U1
┌─────────────┐  BT Msg   ┌──────────────────┐  HTTP    ┌──────────────┐
│  Display    │◄─────────►│  index.js        │◄────────►│  REST API    │
│  Controls   │           │  poll + commands │          │  :80 / :8080 │
└─────────────┘           └──────────────────┘          └──────────────┘
```

The watch has no Wi-Fi, so all network calls go through the PebbleKit JS companion running on your phone. Your phone and Snapmaker U1 must be on the same local network.

## Requirements

- Pebble SDK 4.x (`pebble` CLI) **or** CloudPebble
- Node.js (for SDK toolchain)
- Snapmaker U1 connected to your local Wi-Fi
- Pebble watch (any model — Aplite / Basalt / Chalk / Diorite / Emery)

## Build & Install

### Using the Pebble CLI

```bash
git clone https://github.com/kbaker827/snapmaker-u1-pebble.git
cd snapmaker-u1-pebble
pebble build
pebble install --phone <YOUR_PHONE_IP>
```

### Using CloudPebble

1. Go to [cloudpebble.net](https://cloudpebble.net) and create a new project.
2. Import this repository via **Import → From GitHub**.
3. Build and install via the CloudPebble interface.

## Configuration

1. Open the **Pebble** app on your phone.
2. Find **Snapmaker U1** in your app list and tap the settings gear.
3. Enter your Snapmaker U1's IP address (find it in Luban → Settings, or your router's device list).
4. Leave the token blank on first connect — it's generated automatically.
5. Tap **Save & Connect**.

The config page is hosted at:
`https://kbaker827.github.io/snapmaker-u1-pebble/config/`

Enable GitHub Pages on the `main` branch to activate it (Settings → Pages → Branch: main).

## Watch Controls

| Button | Action |
|---|---|
| **SELECT** (middle) | Open controls menu |
| Controls → Pause/Resume | Pause or resume the current job |
| Controls → Stop Job | Cancel the current print |
| Controls → Refresh | Force an immediate status update |
| **BACK** | Return to previous screen |

## Snapmaker API Compatibility

This app uses the Snapmaker local REST API:

| Endpoint | Purpose |
|---|---|
| `POST /api/v1/connect` | Authenticate and obtain token |
| `GET  /api/v1/status` | Poll machine state and temperatures |
| `POST /api/v1/pause` | Pause the current job |
| `POST /api/v1/resume` | Resume a paused job |
| `POST /api/v1/cancel` | Stop / cancel the current job |

If your firmware exposes these fields under different JSON keys, edit `src/pkjs/index.js` — the `fetchStatus()` function maps several known aliases.

## Project Structure

```
snapmaker-u1-pebble/
├── package.json          # Pebble app manifest
├── src/
│   ├── c/
│   │   └── main.c        # Watch app (C)
│   └── pkjs/
│       └── index.js      # Phone companion (JavaScript)
└── config/
    └── index.html        # Settings page (host on GitHub Pages)
```

## License

MIT
