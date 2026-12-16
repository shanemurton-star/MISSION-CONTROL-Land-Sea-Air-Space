EDITORIAL FAMILY ARTWORK — December 8, 2026

The panel uses art/editorial-v2/*.mca on its SD card. Masters in this directory
are preparation inputs, not extra permanently decoded runtime images.

aircraft-hd/: 27 recovered original high-resolution illustrations from the
MissionControl artwork generated August 23, 2026, plus three newly generated
generic family illustrations: conventional-tail Bonanza, twin-engine Baron
and Super Cub. The original approved primary airliner is retained separately
by prepare_recovery_art.py. Family indices and classification are unchanged.

vessels-hd/: newly generated generic tanker, tug, passenger/ferry, sail and
unspecified motor-vessel illustrations. Existing approved cargo and user-owned
laker master remain in use. These are illustrative families, not identification
photographs, and imply no equipment, operator, destination or live ship status.

family-master-manifest.json records project paths, original paths/hashes and
generation prompts for the selected new images. Rejected variants are not used.
No runtime dependence on the Mac's generated_images directory exists.

To rebuild the bounded SD assets from the project root:
  python test/host/prepare_recovery_art.py
Use the same Pillow-capable Python/runtime used for the native UI tools.
The existing approved visual reference folder is also required for its small
decorative extractions. This is an offline asset build, not a panel service.

The pack contains 44 files plus its manifest. Artwork is cropped to its alpha
bounds and downsampled while preserving aspect and transparency. No source is
upscaled. Runtime limits remain 640x320 pixels, five active clients, CRC32 per
binary and SHA256 per manifest entry. Native loader and provider code did not
need changes for these replacements.

World/region geographic assets are prepared and verified separately; reference
mockup maps or decorative map points are never used as geographic source data.
