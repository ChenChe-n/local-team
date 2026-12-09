# Public discovery server

The Node.js service exposes HTTPS on port 443 and keeps account records in memory. It requires a TLS certificate and private key at `certs/fullchain.pem` and `certs/privkey.pem` by default. The container copies those files to temporary storage, then runs Node as an unprivileged user.

```powershell
cd D:\local-team\server
docker compose up --build -d
```

Set `TLS_DIR` to another host directory containing those files. Configure the application with the server base URL, such as `https://local-team.net`.

`POST /api/set/{accountId}` updates the friend ID list and/or local IP list. `POST /api/pulse` renews the 20-second lease and returns active related accounts with all known IPs. The server returns a peer when either account lists the other. Clients poll every five seconds, so newly discovered IPs reach peers on their next heartbeat.

Each request carries the account RSA-4096 public key and an RSA-PSS/SHA-256 signature. The server checks the public key fingerprint against the account ID. Account, friend, IP, and liveness data are memory-only and are removed when the client misses heartbeats for 20 seconds. The service exchanges addresses only; it does not relay application traffic.
