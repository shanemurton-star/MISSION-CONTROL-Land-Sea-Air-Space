#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>
#include "hf_pilot_check.h"
typedef enum {
    HF_DATA_IDLE, HF_DATA_CHECKING, HF_DATA_VERIFIED, HF_DATA_MISSING,
    HF_DATA_STORAGE_ERROR, HF_DATA_CORRUPT, HF_DATA_MEMORY_LOW,
    HF_DATA_TIMEOUT, HF_DATA_CANCELLED, HF_DATA_WORKER_ERROR,
    HF_DATA_ANTENNA_CHECKING, HF_DATA_ANTENNA_PASSED, HF_DATA_ANTENNA_FAILED,
    HF_DATA_PILOT_CHECKING, HF_DATA_PILOT_PASSED, HF_DATA_PILOT_FAILED,
    HF_DATA_SNAPSHOT_CHECKING,HF_DATA_SNAPSHOT_PASSED,HF_DATA_SNAPSHOT_FAILED
} hf_data_status_t;
typedef struct {
    hf_data_status_t status;
    unsigned month, percent, files_verified;
    char file[48];
    uint32_t check_id, elapsed_ms;
    time_t completed_at;
    double snapshot_fof2,snapshot_m3000;
    hf_request_t pilot_request; /* LAST CHECK snapshot, never a live forecast. */
    hf_pilot_samples_t pilot_tx,pilot_rx;
} hf_data_result_t;
/* On demand only, checks monthly map/noise plus variability under
 * missioncontrol/hf/coeff-v1. Read-only, no downloads or forecast publishing.
 * Verification is a diagnostic snapshot, NOT a lease for later model reads. */
esp_err_t hf_asset_service_verify(unsigned month);
/* On demand: privately copies/hash-verifies/loads three monthly data files,
 * samples a fixed test coordinate, then releases everything. No forecast. */
esp_err_t hf_asset_service_check_snapshot(unsigned month);
/* Synthetic directional reader test, no SD access/physical preset claims. */
esp_err_t hf_asset_service_test_antenna(void);
/* Exact 20m/10m dipoles only, explicit ground/orientation/loss. Read-only
 * /missioncontrol/hf/antenna-pilot-v1. Private verified bytes; no forecasts. */
esp_err_t hf_asset_service_check_pilot(const hf_request_t *);
void hf_asset_service_cancel(void);
void hf_asset_service_copy(hf_data_result_t *result);
/* Optional development engine shares HF admission; does not change latest
 * diagnostic data. Release only an acquired engine reservation. */
esp_err_t hf_asset_service_claim_diagnostic(void);
void hf_asset_service_release_diagnostic(void);
