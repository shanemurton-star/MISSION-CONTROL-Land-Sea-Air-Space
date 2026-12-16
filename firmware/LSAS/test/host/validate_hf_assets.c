#include "hf_ionosphere.h"
#include "hf_noise_data.h"
#include "hf_variability.h"
#include <stdlib.h>

int main(int argc, char **argv)
{
    if(argc!=2) return 2;
    hf_noise_data_t *noise=calloc(1,sizeof(*noise));
    hf_variability_t *variation=calloc(1,sizeof(*variation));
    if(!noise || !variation) return 2;
    char name[1024]; bool ok=true;
    for(unsigned month=1;month<=12 && ok;month++) {
        int length=snprintf(name,sizeof(name),"%s/ionos%02u.bin",argv[1],month);
        if(length<0 || (size_t)length>=sizeof(name)) { ok=false; break; }
        FILE *file=fopen(name,"rb");
        ok=file && hf_ionosphere_validate(file); if(file) fclose(file);
        length=snprintf(name,sizeof(name),"%s/COEFF%02uW.txt",argv[1],month);
        if(length<0 || (size_t)length>=sizeof(name)) { ok=false; break; }
        file=fopen(name,"rb");
        ok=ok && file && hf_noise_data_load(noise,file,month); if(file) fclose(file);
        if(ok) printf("Month %02u map layout and noise parser passed.\n",month);
    }
    int length=snprintf(name,sizeof(name),"%s/P1239-3 Decile Factors.txt",argv[1]);
    if(length<0 || (size_t)length>=sizeof(name)) ok=false;
    FILE *file=ok?fopen(name,"rb"):NULL;
    ok=ok && file && hf_variability_load(variation,file); if(file) fclose(file);
    free(noise); free(variation);
    puts(ok?"All 25 HF assets accepted by production bounded readers.":"HF asset validation FAILED.");
    return ok?0:1;
}
