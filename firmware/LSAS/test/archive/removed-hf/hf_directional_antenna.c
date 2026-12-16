#include "hf_directional_antenna.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>

static bool line_numbers(FILE *file,double *values,unsigned count,bool comment)
{
    char line[256];
    if(!fgets(line,sizeof(line),file) || ferror(file) ||
        (!strchr(line,'\n') && !feof(file))) return false;
    char *cursor=line;
    for(unsigned i=0;i<count;i++) {
        char *end; errno=0;
        values[i]=strtod(cursor,&end);
        if(end==cursor || errno==ERANGE || !isfinite(values[i])) return false;
        cursor=end;
    }
    while(isspace((unsigned char)*cursor)) cursor++;
    return comment || !*cursor;
}
static bool row(FILE *file,unsigned azimuth,double values[91])
{
    double first[11];
    if(!line_numbers(file,first,11,false) || first[0]!=azimuth) return false;
    memcpy(values,first+1,10*sizeof(double));
    for(unsigned i=10;i<90;i+=10)
        if(!line_numbers(file,values+i,10,false)) return false;
    return line_numbers(file,values+90,1,false);
}
static bool trailing_space(FILE *file)
{
    for(unsigned i=0;i<=256;i++) {
        int c=fgetc(file);
        if(c==EOF) return !ferror(file);
        if(!isspace((unsigned char)c)) return false;
    }
    return false;
}
bool hf_directional_antenna_begin(hf_directional_antenna_t *antenna,FILE *file,double orientation)
{
    if(!antenna) return false;
    memset(antenna,0,sizeof(*antenna));
    if(!file || !isfinite(orientation) || orientation<0 || orientation>360 ||
        fseek(file,0,SEEK_SET)) return false;
    char name[256]; double parameter;
    if(!fgets(name,sizeof(name),file) || !strchr(name,'\n') || ferror(file) ||
        !line_numbers(file,&parameter,1,true) || parameter!=4 ||
        !line_numbers(file,&parameter,1,true) || /* MaxG ignored by pinned Type 13 */
        !line_numbers(file,&parameter,1,true) || parameter!=13 ||
        !line_numbers(file,&parameter,1,true) || /* Efficiency not used by P533 */
        !line_numbers(file,&parameter,1,true) || parameter<1.6 || parameter>30) return false;
    antenna->frequency_mhz=parameter;
    antenna->rotation_degrees=(unsigned)orientation%360;
    antenna->indexing=true;
    return true;
}
bool hf_directional_antenna_step(hf_directional_antenna_t *antenna,FILE *file)
{
    if(!antenna || !antenna->indexing) return false;
    double values[91]; long offset=file ? ftell(file) : -1;
    if(offset<0 || antenna->next_azimuth>=360 ||
        !row(file,antenna->next_azimuth,values)) {
        antenna->indexing=antenna->valid=false; return false;
    }
    antenna->offset[antenna->next_azimuth++]=offset;
    if(antenna->next_azimuth==360) {
        antenna->indexing=false;
        antenna->valid=trailing_space(file);
        return antenna->valid;
    }
    return true;
}
bool hf_directional_antenna_gain(const hf_directional_antenna_t *antenna,FILE *file,
    double frequency,double bearing,double elevation,double *gain)
{
    if(!antenna || !antenna->valid || !file || !gain || !isfinite(frequency) ||
        frequency!=antenna->frequency_mhz || !isfinite(bearing) || bearing<0 || bearing>360 ||
        !isfinite(elevation) || elevation<0 || elevation>90) return false;
    unsigned left=(unsigned)floor(bearing)%360, right=(unsigned)ceil(bearing)%360;
    left=(left+360-antenna->rotation_degrees)%360;
    right=(right+360-antenna->rotation_degrees)%360;
    double lower[91],upper[91];
    if(fseek(file,antenna->offset[left],SEEK_SET) || !row(file,left,lower)) return false;
    if(left==right) memcpy(upper,lower,sizeof(upper));
    else if(fseek(file,antenna->offset[right],SEEK_SET) || !row(file,right,upper)) return false;
    unsigned e0=(unsigned)floor(elevation),e1=(unsigned)ceil(elevation);
    double r=elevation-(int)elevation,c=bearing-(int)bearing;
    double result=lower[e0]*((1.0-r)*(1.0-c)) + lower[e1]*(r*(1.0-c)) +
        upper[e0]*((1.0-r)*c) + upper[e1]*(r*c);
    if(!isfinite(result)) return false;
    *gain=result; return true;
}
