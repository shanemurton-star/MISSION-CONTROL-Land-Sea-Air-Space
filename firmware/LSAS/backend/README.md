# Local mock feed

Run the development server on a Mac connected to the same Wi-Fi network as the panel:

```bash
python3 backend/mock_server.py
```

Find the Mac's LAN address with `ipconfig getifaddr en0`, then set **SportsTracker >
SportsTracker feed URL** in ESP-IDF menuconfig to:

```text
http://MAC_LAN_ADDRESS:8088/v1/feed
```

HTTP is accepted only while the development option is enabled. Production builds must
disable `SPORTS_FEED_ALLOW_HTTP` and use a trusted HTTPS endpoint.

## Providers

The gateway defaults to the deterministic mock provider. To use real free-tier schedule
and result data, select TheSportsDB when starting it:

```bash
SPORTSTRACKER_PROVIDER=thesportsdb python3 backend/mock_server.py
```

The free key `123` is the default. A different key can be supplied only to the backend:

```bash
THESPORTSDB_API_KEY=your_key SPORTSTRACKER_PROVIDER=thesportsdb python3 backend/mock_server.py
```

The provider mapping contains every NFL and NHL team. Additional SportsTracker-to-provider
IDs belong in `providers/thesportsdb.py`; neither firmware nor saved favorites change when
mappings or providers change.

To stay within the development API allowance, one refresh checks at most eight selected
teams. This matches the firmware's eight-game feed limit. A future paid provider can use
batch league or live-score endpoints without changing the panel API.

Real-provider responses are cached separately for each favorites selection. The defaults
keep a response fresh for 15 minutes and allow it to be used for up to 24 hours if the
upstream service temporarily fails. This protects the free request allowance while the
panel continues polling normally. Override the durations when starting the gateway:

```bash
SPORTSTRACKER_PROVIDER=thesportsdb SPORTSTRACKER_CACHE_TTL=900 SPORTSTRACKER_CACHE_STALE=86400 python3 backend/mock_server.py
```

Inspect the active provider and cache counters at `http://127.0.0.1:8088/health`.

Change game states without restarting the server:

```bash
curl http://127.0.0.1:8088/scenario/upcoming
curl http://127.0.0.1:8088/scenario/live
curl http://127.0.0.1:8088/scenario/multi
curl http://127.0.0.1:8088/scenario/final
```

Scenario controls are supported only by the mock provider.
