# Prepared map views. Regional AIS selection bounds remain independently defined.
MAPS=[
 dict(key='soo',title='SOO LOCKS',subtitle='ST. MARYS RIVER',map_title='LOCK APPROACHES',bounds=[-84.405,46.481,-84.300,46.526],labels=[
 ['SAULT STE. MARIE / CANADA',46.519,-84.341,-88,0,230,1,0],['SAULT STE. MARIE / U.S.',46.488,-84.372,-35,0,210,1,0],['ST. MARYS RIVER',46.505,-84.316,-80,0,150,1,0],['POE LOCK',46.5029555,-84.35210155,-96,-32,112,1,1],['MACARTHUR',46.5023073846,-84.3504651,30,20,112,1,1]]),
 dict(key='welland',title='WELLAND CANAL',subtitle='LAKE ONTARIO TO LAKE ERIE',map_title='CANAL CORRIDOR',bounds=[-79.78,42.83,-78.60,43.36],labels=[
 ['LAKE ONTARIO',43.30,-79.10,-30,0,150,1,0],['ST. CATHARINES',43.16,-79.25,-130,-16,145,1,0],['THOROLD',43.12,-79.23,18,0,105,1,0],['WELLAND',43.0,-79.24,18,0,100,1,0],['PORT COLBORNE',42.89,-79.25,-140,-16,145,1,0]]),
 dict(key='detroit',title='DETROIT RIVER',subtitle='LAKE ST. CLAIR TO LAKE ERIE',map_title='RIVER APPROACHES',bounds=[-83.52,42.02,-82.62,42.43],labels=[
 ['DETROIT',42.3314,-83.0458,-98,-12,110,1,0],['WINDSOR',42.3167,-83.0333,18,14,115,1,0],['BELLE ISLE',42.34,-82.98,14,-10,110,2,0],['DETROIT RIVER',42.22,-83.125,-50,0,140,1,0],['GROSSE ILE',42.13,-83.15,18,-10,115,1,0],['AMHERSTBURG',42.1,-83.1,22,6,150,1,0],['AMBASSADOR BRIDGE',42.311,-83.075,-155,-14,160,2,0]]),
 dict(key='stclair',title='ST. CLAIR RIVER',subtitle='LAKE HURON TO LAKE ST. CLAIR',map_title='RIVER & DELTA',bounds=[-83.15,42.52,-81.97,43.06],labels=[
 ['PORT HURON',42.98,-82.44,-132,-12,135,1,0],['SARNIA',42.97,-82.4,18,4,100,1,0],['MARINE CITY',42.72,-82.49,-134,-12,135,1,0],['ALGONAC',42.615,-82.53,-106,-14,100,1,0],['WALPOLE ISLAND',42.585,-82.46,22,-22,150,1,0],['LAKE HURON',43.03,-82.45,-55,0,130,2,0]]),
 dict(key='seaway',title='ST. LAWRENCE',subtitle='GREAT LAKES / SEAWAY CORRIDOR',map_title='RIVER & ISLANDS',bounds=[-76.5,44.0,-73.5,45.3],labels=[
 ['THOUSAND ISLANDS',44.35,-76.0,20,0,170,1,0],['BROCKVILLE',44.59,-75.68,18,8,120,1,0],['OGDENSBURG',44.7,-75.49,18,8,130,1,0],['CORNWALL',45.018,-74.73,-65,-14,120,1,0],['LAKE ST. FRANCIS',45.16,-74.35,-70,6,160,1,0],['PRESCOTT',44.71,-75.52,-130,-20,120,2,0]])]

# Detailed entry views; minus returns to the complete prepared regional extent.
for spec,view in zip(MAPS,[(1,46.503,-84.352),(2,43.15,-79.20),(4,42.32,-83.055),(1,42.79,-82.56),(2,44.70,-75.49)]):
 spec['initial_zoom'],spec['focus_lat'],spec['focus_lon']=view
