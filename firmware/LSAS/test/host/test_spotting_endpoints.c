#include "spotting_parser.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int64_t receipt;
static unsigned records;
static sp_report_t report;
static void line(void *ctx,const char *text){(void)ctx;if(!strncmp(text,"DX de ",6)){assert(sp_parse_dx(text,receipt,1000,1,records+1,&report));records++;}}
static void replay(const char *path,const char *utc){FILE *f=fopen(path,"rb");assert(f);unsigned char input[16384];size_t n=fread(input,1,sizeof(input),f);fclose(f);sp_stream_t stream={0};records=0;receipt=sp_iso_utc(utc);for(size_t i=0;i<n;i++)sp_stream_feed(&stream,input+i,1,line,NULL,NULL);assert(records&&(report.flags&SP_EVENT)&&(report.flags&SP_MINUTE));}
int main(int argc,char **argv){assert(argc==3);replay(argv[1],"2026-11-14T01:30:00Z");assert(report.mode==SP_RTTY&&report.hz==7063400);replay(argv[2],"2026-11-15T23:05:00Z");assert(report.mode==SP_UNKNOWN&&report.hz==7068400&&!strcmp(report.call,"W4BBT"));puts("Recorded endpoint streams PASS: HamServe and EA7JXH byte-split banners + real DX lines, BEL/CRLF stripping, original minute UTC, decimal Hz, explicit RTTY and unknown mode without frequency inference.");}
