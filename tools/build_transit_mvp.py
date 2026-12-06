#!/usr/bin/env python3
"""Build reproducible, OSM-derived narrow MVP; source relation snapshots required.
Track paths are shortest paths within each directional OSM route relation, between
member stop_position nodes. They are not an operator-certified track survey.
"""
import json, math, heapq, pathlib, collections
R=pathlib.Path(__file__).resolve().parents[1]; raw=R/'data/raw/osm'; out=R/'data/transit';out.mkdir(parents=True,exist_ok=True)
URLS={'M1B':'https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M1B','B1':'https://www.tcddtasimacilik.gov.tr/marmaray/tr/neredennereye','M4':'https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M4'}
# Ordered source relation nodes; list checked against operator pages, not heuristically inferred.
SPECS=[('M1B',4289712,[910860019,544467167,248643172,248664921,248664903,1423440707,7722103253,248666702,4961775414]),('B1',9987139,[7716752864,7716752866,6395965590,6395965589]),('M4',2396287,[7704840920,7706814000,7706814024,7706814160])]
NAMES={910860019:'Esenler',544467167:'Otogar',248643172:'Kocatepe',248664921:'Sağmalcılar',248664903:'Bayrampaşa-Maltepe',1423440707:'Topkapı-Ulubatlı',7722103253:'Emniyet-Fatih',248666702:'Aksaray',4961775414:'Yenikapı',7716752864:'Yenikapı',7716752866:'Sirkeci',6395965590:'Üsküdar',6395965589:'Ayrılık Çeşmesi',7704840920:'Ayrılık Çeşmesi',7706814000:'Acıbadem',7706814024:'Ünalan',7706814160:'Göztepe'}
def dist(a,b):
 lat=(a['lat']+b['lat'])*math.pi/360;return math.hypot((a['lat']-b['lat'])*111195,(a['lon']-b['lon'])*111195*math.cos(lat))
def main():
 stations=[];edges=[];features=[]
 for line,relid,ids in SPECS:
  j=json.loads((raw/f'relation-{relid}.json').read_text());items=j['elements'];rel=next(e for e in items if e['type']=='relation' and e['id']==relid);nodes={e['id']:e for e in items if e['type']=='node'};ways={e['id']:e for e in items if e['type']=='way'}
  assert rel['tags']['ref']==line and all(i in nodes and any(m['type']=='node' and m['ref']==i and m['role'].startswith('stop') for m in rel['members']) for i in ids)
  adj=collections.defaultdict(list)
  for m in rel['members']:
   if m['type']!='way':continue
   w=ways[m['ref']]
   for a,b in zip(w['nodes'],w['nodes'][1:]):
    if a not in nodes or b not in nodes:raise ValueError('missing way node')
    d=dist(nodes[a],nodes[b]);adj[a].append((b,d));adj[b].append((a,d))
  def path(a,b):
   q=[(0,a)];best={a:0};prev={}
   while q:
    cost,u=heapq.heappop(q)
    if cost!=best[u]:continue
    if u==b:break
    for v,w in adj[u]:
     if cost+w<best.get(v,float('inf')):best[v]=cost+w;prev[v]=u;heapq.heappush(q,(cost+w,v))
   if b not in best:raise ValueError(f'OSM relation {relid}: no connected path {a}->{b}')
   p=[b]
   while p[-1]!=a:p.append(prev[p[-1]])
   p.reverse(); return p,best[b]
  for i in ids:
   n=nodes[i];stations.append({'id':f'{line}:{i}','name':NAMES[i],'line':line,'lat':n['lat'],'lon':n['lon'],'osm_type':'node','osm_id':i,'coordinate_role':'OSM stop_position on directional track, proxy for station','source_url':f'https://www.openstreetmap.org/node/{i}','operator_source':URLS[line]})
  for a,b in zip(ids,ids[1:]):
   p,d=path(a,b)
   # A wildly circuitous shortest path suggests a disconnected/mismatched route.
   if d>max(12000,dist(nodes[a],nodes[b])*4):raise ValueError(f'path suspicious {line}: {a} {b} {d}')
   eid=f'{line}:{a}:{b}';geom=[[nodes[x]['lon'],nodes[x]['lat']] for x in p]
   edges.append({'id':eid,'from':f'{line}:{a}','to':f'{line}:{b}','line':line,'kind':'ride','bidirectional':True,'schedule':None,'minutes':None,'geometry_id':eid,'evidence_url':URLS[line]})
   features.append({'type':'Feature','properties':{'id':eid,'line':line,'osm_relation':relid,'note':'OSM directional route track; reverse direction uses this geometry schematically; not operator survey'},'geometry':{'type':'LineString','coordinates':geom}})
 # OSM 7726686093 is separate M7 location, useful search disambiguation; no service edges.
 e=json.loads((raw/'node-7726686093.json').read_text())['elements'][0]
 stations.append({'id':'M7:7726686093','name':'Göztepe Mahallesi','line':'M7','lat':e['lat'],'lon':e['lon'],'osm_type':'node','osm_id':e['id'],'coordinate_role':'OSM station','source_url':'https://www.openstreetmap.org/node/7726686093','operator_source':'https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M7'})
 for a,b,url in [(f'M1B:4961775414',f'B1:7716752864',URLS['M1B']),(f'B1:6395965589',f'M4:7704840920',URLS['M4'])]:
  edges.append({'id':'transfer:'+a+':'+b,'from':a,'to':b,'line':None,'kind':'transfer','bidirectional':True,'minutes':None,'schedule':None,'geometry_id':None,'evidence_url':url,'note':'Official interchange; exact walkway, fare and accessibility unspecified.'})
 data={'schema':'rotaist.transit.mvp.v1','notice':'Narrow partial network; offline OSM snapshot, not live; no travel time or timetable; OSM coordinates are mapped stop positions.','attribution':'© OpenStreetMap contributors, ODbL 1.0; https://www.openstreetmap.org/copyright','shared_services':[{'id':'M1:shared','lines':['M1A','M1B'],'from':'Yenikapı','to':'Otogar','evidence_url':URLS['M1B'],'note':'Shared track/service corridor, not per-station transfers; only M1B service is routable in this MVP.'}],'stations':stations,'edges':edges}
 (out/'mvp.json').write_text(json.dumps(data,ensure_ascii=False,indent=2)+'\n');(out/'route_shapes.geojson').write_text(json.dumps({'type':'FeatureCollection','features':features,'attribution':data['attribution']},ensure_ascii=False,indent=2)+'\n')
 print('Stations',len(stations),'ride+transfer',len(edges),'route features',len(features),'points',sum(len(x['geometry']['coordinates']) for x in features))
if __name__=='__main__':main()
