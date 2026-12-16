# Current native validation

Run `python3 test/host/run_next_polish_ui.py` after building `test/host/ham_ui`.
`run_borderless_ui.py` forwards to that current suite. Run `run_next_polish_models.py` for retained source models.

HF Forecast is removed from production. Older `hf_*`, `test_hf_*`, `voacap_*`, `antenna_decks` and ITU tools/fixtures in this directory are **historical research artifacts**, excluded from the current suite and firmware. Their old source paths/launch instructions are unsupported; do not use them to build or flash the product. Removed production sources live in `test/archive/removed-hf`. This archive does not touch user SD or NVS data.
