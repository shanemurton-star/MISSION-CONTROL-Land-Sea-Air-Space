/* Host diagnostic-worker tests only; production embeds through ESP-IDF. */
.section __TEXT,__const
.p2align 3
.globl _binary_hf_directional_october_bin_start
.globl _binary_hf_directional_october_bin_end
_binary_hf_directional_october_bin_start:
.incbin "test/fixtures/hf_directional_october.bin"
_binary_hf_directional_october_bin_end:
