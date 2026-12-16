#include "maritime_direct_model.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static maritime_snapshot_t snapshot;
static char storage[MARITIME_AIS_FRAME_LIMIT+1];
int main(void)
{
 const int64_t now=1793966400;
 const char *position="{\"MetaData\":{\"MMSI\":100000001,\"ShipName\":\"TEST CONTACT\",\"Latitude\":47.5,\"Longitude\":-88.3},\"MessageType\":\"PositionReport\",\"Message\":{\"PositionReport\":{\"Valid\":true,\"Sog\":12.4,\"Cog\":45,\"TrueHeading\":45}}}";
 assert(maritime_direct_ingest(&snapshot,position,strlen(position),now));
 assert(snapshot.vessel_count==1&&snapshot.vessels[0].position_received_at_utc==now);
 const char *details="{\"MetaData\":{\"MMSI\":100000001,\"Latitude\":47.5,\"Longitude\":-88.3},\"MessageType\":\"ShipStaticData\",\"Message\":{\"ShipStaticData\":{\"Destination\":\"TEST PORT\",\"Type\":70}}}";
 assert(!maritime_direct_ingest(&snapshot,details,strlen(details),now+100));
 assert(snapshot.vessels[0].position_received_at_utc==now);
 assert(!strcmp(snapshot.vessels[0].destination,"TEST PORT"));
 const char *classb="{\"MetaData\":{\"MMSI\":100000001,\"Latitude\":47.5,\"Longitude\":-88.3},\"MessageType\":\"StaticDataReport\",\"Message\":{\"StaticDataReport\":{\"ReportA\":{\"Valid\":true,\"Name\":\"CLASS B TEST\"},\"ReportB\":{\"Valid\":true,\"CallSign\":\"TESTCALL\",\"ShipType\":36,\"Dimension\":{\"A\":8,\"B\":4,\"C\":2,\"D\":2}}}}}";
 assert(!maritime_direct_ingest(&snapshot,classb,strlen(classb),now+101));assert(!strcmp(snapshot.vessels[0].name,"CLASS B TEST")&&!strcmp(snapshot.vessels[0].call_sign,"TESTCALL")&&snapshot.vessels[0].ship_type==36&&snapshot.vessels[0].length_m==12&&snapshot.vessels[0].beam_m==4&&snapshot.vessels[0].position_received_at_utc==now);
 assert(!maritime_direct_ingest(&snapshot,"{}",2,now));
 assert(!maritime_direct_ingest(&snapshot,position,strlen(position),0));
 const char *invalid="{\"MetaData\":{\"MMSI\":100000001,\"Latitude\":47.5,\"Longitude\":-88.3},\"MessageType\":\"PositionReport\",\"Message\":{\"PositionReport\":{\"Valid\":false}}}";
 assert(!maritime_direct_ingest(&snapshot,invalid,strlen(invalid),now+200));assert(snapshot.vessels[0].position_received_at_utc==now);
 for(unsigned i=0;i<200;i++){
  char item[500];snprintf(item,sizeof(item),"{\"MetaData\":{\"MMSI\":%u,\"Latitude\":47.5,\"Longitude\":-88.3},\"MessageType\":\"PositionReport\",\"Message\":{\"PositionReport\":{}}}",100000100+i);
  assert(maritime_direct_ingest(&snapshot,item,strlen(item),now+i));assert(snapshot.vessel_count<=MARITIME_MAX_VESSELS);
 }
 snapshot.vessel_count=39;snapshot.vessels[39]=snapshot.vessels[38];
 const char *refill="{\"MetaData\":{\"MMSI\":999888777,\"Latitude\":47.5,\"Longitude\":-88.3},\"MessageType\":\"PositionReport\",\"Message\":{\"PositionReport\":{}}}";
 assert(maritime_direct_ingest(&snapshot,refill,strlen(refill),now+500));
 for(size_t i=0;i<snapshot.vessel_count;i++)for(size_t j=i+1;j<snapshot.vessel_count;j++)assert(snapshot.vessels[i].mmsi!=snapshot.vessels[j].mmsi);
 maritime_waterway_t water;
 const char *noaa="{\"metadata\":{\"name\":\"TEST STATION\"},\"data\":[{\"t\":\"2026-11-06 12:00\",\"v\":\"183.123\"}]}";
 setenv("TZ","America/Detroit",1);tzset();
 assert(maritime_noaa_parse(noaa,strlen(noaa),now+60,&water));assert(water.level_observed_at_utc==now);assert(water.valid);
 assert(!maritime_noaa_parse(noaa,strlen(noaa),now+1300,&water));assert(!water.valid);
 assert(!maritime_noaa_parse(noaa,strlen(noaa),now-60,&water));
 assert(!maritime_noaa_parse("{\"error\":{}}",12,now,&water));
 maritime_ais_frames_t f={.bytes=storage};
 assert(maritime_ais_frames_append(&f,2,0,6,"ab",2,true)==0);
 assert(maritime_ais_frames_append(&f,2,2,6,"cdef",4,true)==1);assert(!strcmp(storage,"abcdef"));
 assert(maritime_ais_frames_append(&f,2,0,2,"ab",2,false)==0);
 assert(maritime_ais_frames_append(&f,9,0,1,"p",1,true)==0); // ping between fragments
 assert(maritime_ais_frames_append(&f,0,0,2,"cd",2,true)==1);assert(!strcmp(storage,"abcd"));
 assert(maritime_ais_frames_append(&f,0,0,2,"xx",2,true)==-1);
 assert(maritime_ais_frames_append(&f,2,0,4,"ab",2,true)==0);
 assert(maritime_ais_frames_append(&f,2,3,4,"c",1,true)==-1); // gap rejected
 assert(maritime_ais_frames_append(&f,2,0,MARITIME_AIS_FRAME_LIMIT+1,"a",1,true)==-1);
 static maritime_snapshot_t old,newer;old.schema_version=1;old.vessel_count=1;old.vessels[0].mmsi=316123456;old.waterways[0].valid=true;old.passages[0].mmsi=316123456;old.passage_count=1;old.fleet_count=1;old.fleet[0].mmsi=999888777;old.gateway.messages=12345;
 size_t old_size=sizeof(old)-2*sizeof(maritime_waterway_t);size_t old_tail=offsetof(maritime_snapshot_t,waterways)+3*sizeof(maritime_waterway_t);memcpy(&newer,&old,old_tail);memcpy((char*)&newer+old_tail,(char*)&old+offsetof(maritime_snapshot_t,passages),sizeof(old)-offsetof(maritime_snapshot_t,passages));
 assert(maritime_snapshot_upgrade(&newer,old_size));assert(newer.schema_version==2&&newer.vessels[0].mmsi==316123456&&newer.waterways[0].valid&&!newer.waterways[3].valid&&!newer.waterways[4].valid&&newer.passage_count==1&&newer.passages[0].mmsi==316123456&&newer.fleet_count==1&&newer.fleet[0].mmsi==999888777&&newer.gateway.messages==12345);assert(maritime_snapshot_upgrade(&newer,sizeof(newer)));assert(!maritime_snapshot_upgrade(&newer,old_size-1));
 puts("Standalone Maritime PASS: bounded AIS model, position freshness, NOAA UTC/expiry and chunked/fragmented WebSocket assembly.");
 return 0;
}
