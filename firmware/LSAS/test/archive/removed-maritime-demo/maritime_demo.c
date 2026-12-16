#include "maritime_demo.h"
/* Fictional vessels and operational values, deliberately independent of AIS.
 * Geography is real; no fixture has a real MMSI or observation timestamp. */
const maritime_demo_lake_t maritime_demo_lakes[5] = {
 {"SUPERIOR", "NW 14 kn  /  waves 1.2 m", "Duluth  1 alongside\nThunder Bay  1 inbound"},
 {"MICHIGAN", "W 10 kn  /  waves 0.6 m", "Chicago  1 inbound\nMilwaukee  1 waiting"},
 {"HURON", "NW 12 kn  /  waves 0.9 m", "Alpena  1 inbound\nGoderich  1 inbound"},
 {"ERIE", "SW 8 kn  /  waves 0.4 m", "Cleveland  1 alongside\nToledo  1 inbound"},
 {"ONTARIO", "W 11 kn  /  waves 0.7 m", "Hamilton  1 waiting\nOswego  1 inbound"}
};
const maritime_demo_vessel_t maritime_demo_vessels[10] = {
 {"NORTHSTAR / DEMO", "LAKE FREIGHTER", "Thunder Bay",47.5,-88.3,12.4,45,0,DEMO_UNDERWAY},
 {"HARBOR LIGHT / DEMO", "BULK CARRIER", "Duluth",46.79,-92.08,0,0,0,DEMO_BERTH},
 {"BLUE HORIZON / DEMO", "LAKE FREIGHTER", "Chicago",44.2,-86.8,10.8,185,1,DEMO_UNDERWAY},
 {"WESTWIND / DEMO", "TANKER", "Milwaukee",43.1,-87.75,0.2,270,1,DEMO_WAITING},
 {"LAKE TRADER / DEMO", "BULK CARRIER", "Alpena",44.5,-82.6,11.2,315,2,DEMO_UNDERWAY},
 {"CEDAR POINT / DEMO", "LAKE FREIGHTER", "Goderich",45.5,-82.4,9.8,175,2,DEMO_UNDERWAY},
 {"IRON COAST / DEMO", "BULK CARRIER", "Cleveland",41.51,-81.71,0,0,3,DEMO_BERTH},
 {"EASTERN SKY / DEMO", "TANKER", "Toledo",42.3,-80.5,10.1,250,3,DEMO_UNDERWAY},
 {"MAPLE STAR / DEMO", "BULK CARRIER", "Hamilton",43.3,-79.6,0.1,240,4,DEMO_WAITING},
 {"SEAWAY SPIRIT / DEMO", "LAKE FREIGHTER", "Oswego",43.7,-77.8,12.0,100,4,DEMO_UNDERWAY}
};
const maritime_demo_waterway_t maritime_demo_waterways[5] = {
 {"SOO LOCKS", "2 UP / 1 DOWN", "SIMULATED QUEUE\n2 upbound / 1 downbound\n1 vessel in chamber\nIllustrative wait: 35 min\n\nLake Superior <> St. Marys River\nNo verified lock or operating status."},
 {"WELLAND CANAL", "1 UP / 2 DOWN", "SIMULATED QUEUE\n1 upbound / 2 downbound\n2 vessels in transit\nIllustrative wait: 50 min\n\nLake Erie <> Lake Ontario\nNo verified lock or operating status."},
 {"DETROIT RIVER", "3 UP / 2 DOWN", "SIMULATED TRAFFIC\n3 upbound / 2 downbound\nIllustrative flow: steady\n\nLake St. Clair <> Lake Erie\nNo verified traffic restrictions."},
 {"ST. CLAIR RIVER", "2 UP / 2 DOWN", "SIMULATED TRAFFIC\n2 upbound / 2 downbound\nIllustrative flow: steady\n\nLake Huron <> Lake St. Clair\nNo verified traffic restrictions."},
 {"ST. LAWRENCE SEAWAY", "1 UP / 1 DOWN", "SIMULATED SEAWAY TRAFFIC\n1 upbound / 1 downbound\nIllustrative wait: 20 min\n\nLake Ontario <> Atlantic gateway\nNo verified lock or operating status."}
};
unsigned maritime_demo_count(unsigned lake, unsigned status)
{
 unsigned n=0;
 for(size_t i=0;i<10;i++)
  if((lake>=5 || maritime_demo_vessels[i].lake==lake) &&
     (status>=3 || maritime_demo_vessels[i].status==status)) n++;
 return n;
}
