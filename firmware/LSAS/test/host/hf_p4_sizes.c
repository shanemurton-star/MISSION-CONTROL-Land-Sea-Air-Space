/* Compile-only target ABI size probe. Never linked into firmware. */
#include "hf_port.h"
char hf_size_workspace[sizeof(struct hf_port_workspace)];
char hf_size_path[sizeof(struct PathData)];
char hf_size_ionosphere[sizeof(hf_ionosphere_cache_t)];
char hf_size_noise[sizeof(hf_noise_data_t)];
char hf_size_noise_view[sizeof(hf_port_noise_view_t)];
char hf_size_variability[sizeof(hf_variability_t)];
char hf_size_antenna[sizeof(hf_antenna_t)];
