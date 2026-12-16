# LAND SEA AIR SPACE (LSAS)

Active Mission Control firmware for the Waveshare ESP32-P4-WIFI6-Touch-LCD-7B:
Weather, Maritime, Aircraft/Fleet Watch, Satellites and Ham Radio. All runtime
services run on the panel. No Mac server is required.

Start with the [project continuity record](../../docs/mission-control/README.md)
and [development/update guide](docs/DEVELOPMENT.md). The repository root README
introduces this independent project; the original legacy PlatformIO application
is preserved in the separate MissionControl repository.

## Requirements

- Waveshare ESP32-P4-WIFI6-Touch-LCD-7B with pre-v3 ESP32-P4 silicon (this
  board reports revision v1.3), 32 MB flash, and 32 MB PSRAM
- A data-capable USB cable
- The existing ESP-IDF **6.1** toolchain (see the development guide)

The board includes a 1024 x 600 MIPI-DSI touch display and an ESP32-C6
coprocessor that provides 2.4 GHz Wi-Fi 6 and Bluetooth LE over SDIO.

## Build

Open an ESP-IDF terminal, then run:

```sh
cd firmware/LSAS
# Activate your installed ESP-IDF 6.1 environment first.
./tools/build_firmware.sh
```

The versioned dependency lock and panel configuration preserve the current
baseline. The build helper also explicitly retains the cache-safe display trial
and disables the credential-free POTA probe. Generated `sdkconfig`, `build/` and
downloaded `managed_components/` stay local. Do not run `set-target` on an existing
working checkout: it can reset local configuration.

Offline regression checks:

```sh
python3 tools/check_offline.py
```

## Panel testing

Builds and commits do not authorize flashing. When the owner explicitly requests
a flash, use the verified build and the panel's actual programming port:

```sh
idf.py -p PORT flash
```

This project is configured for the board's detected pre-v3 ESP32-P4 silicon.
Do not flash this binary onto a production revision v3.x ESP32-P4; those chip
families require different low-level build settings.

## SD assets and private data

Source artwork, fonts/licenses, map source geometry and synthetic test fixtures
are versioned. Installed SD map packs, release/flash archives, user histories,
account sessions and private backend files are not Git source. Keep those local
and back them up separately. See [sharp SD maps](docs/SHARP_SD_MAPS.md),
[display repair notes](docs/DISPLAY_CACHE_SAFE.md), and the development
guide for asset and privacy boundaries. Original bring-up/backend documentation
is retained as historical material.
