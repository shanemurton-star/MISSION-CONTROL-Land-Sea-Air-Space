#include "hf_port.h"
#include <math.h>

#define HF_EXPORT __attribute__((visibility("default")))

HF_EXPORT bool hf_port_bind_noise(struct NoiseParams *noise, hf_noise_data_t *data, hf_port_noise_view_t *view)
{
    if (!noise) return false;
    noise->fakp = NULL; noise->fakabp = NULL; noise->dud = NULL; noise->fam = NULL;
    if (!data || !data->valid || !view) return false;
    for (unsigned i = 0; i < 6; ++i) {
        view->fakp_planes[i] = view->fakp_rows[i];
        for (unsigned j = 0; j < 16; ++j) view->fakp_rows[i][j] = data->fakp + (i * 16 + j) * 29;
        view->fakabp_rows[i] = data->fakabp + i * 2;
    }
    for (unsigned i = 0; i < 5; ++i) {
        view->dud_planes[i] = view->dud_rows[i];
        for (unsigned j = 0; j < 12; ++j) view->dud_rows[i][j] = data->dud + (i * 12 + j) * 5;
    }
    for (unsigned i = 0; i < 12; ++i) view->fam_rows[i] = data->fam + i * 14;
    noise->fakp = view->fakp_planes; noise->fakabp = view->fakabp_rows;
    noise->dud = view->dud_planes; noise->fam = view->fam_rows;
    return true;
}

double hf_port_variability(struct PathData *path, unsigned hour, unsigned latitude, unsigned ssn, unsigned decile)
{
    double value;
    if (!hf_variability_value(path->hf_variability, path->season, hour, latitude, ssn, decile, &value))
        longjmp(*path->hf_abort, 1);
    return value;
}

HF_EXPORT int hf_port_calculate(struct PathData *path)
{
    if (!path) return HF_PORT_INPUT_ERROR;
    path->hf_abort = NULL;
    if (!path->hf_workspace) return HF_PORT_INPUT_ERROR;
    path->hf_workspace->magnetic_count = 0;
    path->hf_workspace->magnetic_next = 0;
    path->hf_workspace->magnetic_hits = 0;
    path->hf_workspace->magnetic_misses = 0;
    const double inputs[] = {path->frequency, path->BW, path->txpower, path->SNRr, path->SIRr,
        path->F0, path->T0, path->A, path->TW, path->FW, path->L_tx.lat, path->L_tx.lng,
        path->L_rx.lat, path->L_rx.lng, path->noiseP.ManMadeNoise, path->hf_iso_tx, path->hf_iso_rx};
    for (unsigned i = 0; i < sizeof(inputs) / sizeof(inputs[0]); ++i)
        if (!isfinite(inputs[i])) return HF_PORT_INPUT_ERROR;
    if (path->SorL < 0 || path->SorL > 1 || path->hf_isotropic < 0 || path->hf_isotropic > 1 ||
        (path->hf_gain && path->hf_isotropic) ||
        path->frequency < 1.6 || !path->noiseP.fakp || !path->noiseP.fakabp) return HF_PORT_INPUT_ERROR;
    double environment = path->noiseP.ManMadeNoise;
    if (environment >= 0 && !(environment <= 5 && floor(environment) == environment) &&
        !(environment >= 100 && environment <= 200)) return HF_PORT_INPUT_ERROR;
    if (path->L_tx.lat == path->L_rx.lat && path->L_tx.lng == path->L_rx.lng) return HF_PORT_INPUT_ERROR;
    int status = ValidatePath(path);
    if (status != RTN_VALIDDATAOK) return status;
    jmp_buf abort;
    /* Long-path matrix temporarily iterates path->hour. A checkpoint abort
     * can bypass its normal restore; retry must retain the immutable input. */
    const int requested_hour=path->hour;
    path->hf_abort = &abort;
    if (setjmp(abort)) {
        path->hour=requested_hour;
        path->hf_abort = NULL;
        return HF_PORT_DATA_ERROR;
    }
    path->P372ver = P372Version(); path->P372compt = P372CompileTime();
    InitializePath(path);
    MUFBasic(path);
    MUFVariability(path);
    MUFOperational(path);
    ELayerScreeningFrequency(path);
    MedianSkywaveFieldStrengthShort(path);
    MedianSkywaveFieldStrengthLong(path);
    Between7000kmand9000km(path);
    MedianAvailableReceiverPower(path);
    status = Noise(&path->noiseP, path->hour, path->L_rx.lng, path->L_rx.lat, path->frequency);
    if (status == RTN_NOISEOK) { CircuitReliability(path); status = RTN_P533OK; }
    path->hf_abort = NULL;
    path->hour=requested_hour;
    if (status == RTN_P533OK && (!isfinite(path->BMUF) || !isfinite(path->SNR) ||
        !isfinite(path->Pr) || !isfinite(path->BCR) || !isfinite(path->OCR) ||
        !isfinite(path->OCRs))) return HF_PORT_DATA_ERROR;
    return status;
}
