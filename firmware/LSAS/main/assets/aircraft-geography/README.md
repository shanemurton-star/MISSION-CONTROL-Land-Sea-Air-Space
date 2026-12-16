# Offline Fleet Watch region labels

Natural Earth country polygons (1:110m) and US/Canada state/province polygons (1:50m), public domain. Source links, source hashes, download date and quantization are in provenance.json. Terms: https://www.naturalearthdata.com/about/terms-of-use/.

Rebuild with `python3 test/host/prepare_aircraft_geography.py`. This selects 64 US/Canadian subdivisions and 177 global country features, preserves every retained ring/hole and rounds coordinates to 0.01 degrees. Repeated quantized points and degenerate rings are removed. Generated data is read-only flash data, without heap allocation, network access or extra SD files at runtime.

These are approximate visual labels. Natural Earth is generalized cartography, not a street/address or authoritative jurisdiction service. Small islands, border/coastal points and offshore positions may be unmapped or imprecisely classified; the UI preserves exact received coordinates and labels the location column approximate. No nearest-land guess is substituted for an unmapped coordinate. Long names use an existing subdivision abbreviation where needed, then LVGL ellipsis in the fixed column. No historical observation is rewritten.
