#include "logbook_storage.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static char root[]="/tmp/mc-contact-store-XXXXXX";
static bool held;
esp_err_t sd_storage_acquire(uint32_t ms,const char **out){(void)ms;assert(!held);held=true;*out=root;return ESP_OK;}
void sd_storage_release(void){assert(held);held=false;}
int main(void)
{
    assert(mkdtemp(root));char dir[160],path[180];snprintf(dir,sizeof(dir),"%s/logbook",root);assert(!mkdir(dir,0700));
    snprintf(path,sizeof(path),"%s/qsos.bin",dir);assert(logbook_storage_init()==ESP_OK);
    logbook_qso_t *expected=calloc(200,sizeof(*expected));assert(expected);
    logbook_write_session_t session;assert(logbook_storage_begin_write(&session)==ESP_OK);
    for(unsigned i=0;i<200;i++) {logbook_qso_t q={.qso_date=20261107,.time_on=i};snprintf(q.call,sizeof(q.call),"K%uTEST",i);strcpy(q.band,"20m");strcpy(q.mode,"FT8");bool duplicate=true;assert(logbook_storage_append(&session,&q,&duplicate)==ESP_OK&&!duplicate);expected[i]=q;}
    assert(logbook_storage_finish_write(&session)==ESP_OK);
    FILE *f=fopen(path,"rb");assert(f);fseek(f,0,SEEK_END);long length=ftell(f);rewind(f);uint8_t *before=malloc((size_t)length),*after=malloc((size_t)length);assert(before&&after);assert(fread(before,1,(size_t)length,f)==(size_t)length);fclose(f);
    logbook_iterator_t it;assert(logbook_storage_begin_read_timed(&it,250)==ESP_OK&&it.record_count==200);
    unsigned order[]={199,0,73,199,1,100};logbook_qso_t q;
    for(unsigned i=0;i<6;i++){assert(logbook_storage_read_record(&it,order[i],&q));assert(!memcmp(&q,&expected[order[i]],sizeof(q)));}
    assert(!logbook_storage_read_record(&it,200,&q));assert(!it.failed);logbook_storage_end_read(&it);assert(!held);
    f=fopen(path,"rb");assert(f);assert(fread(after,1,(size_t)length,f)==(size_t)length);fclose(f);assert(!memcmp(before,after,(size_t)length));
    f=fopen(path,"r+b");assert(f);assert(!fseek(f,length-8,SEEK_SET));int byte=fgetc(f);assert(byte!=EOF);assert(!fseek(f,-1,SEEK_CUR));fputc(byte^1,f);fclose(f);
    assert(logbook_storage_begin_read(&it)==ESP_OK);assert(!logbook_storage_read_record(&it,199,&q)&&it.failed);logbook_storage_end_read(&it);
    assert(!unlink(path));assert(!rmdir(dir));assert(!rmdir(root));free(before);free(after);free(expected);
    puts("Contact storage PASS: actual binary writer/reader, nonsequential indexed ordinals, unchanged file bytes, bounds and checksum rejection");
}
