#!/usr/bin/env python3
"""Generate local source cross-check. Not a license grant or a graph."""
import json, sys
from pathlib import Path

def load(path): return json.loads(Path(path).read_text(encoding='utf-8'))
def main():
 if len(sys.argv)!=4: raise SystemExit('usage: correlate_evidence.py records.json observations.json output.json')
 source,observations=load(sys.argv[1]),load(sys.argv[2]); records=source['records']; lines=[]
 for line,text in observations['sequences'].items():
  actual=sorted((r for r in records if r['line_code']==line),key=lambda r:r['order']); expected=text.split('|'); names=[r['name'] for r in actual]
  lines.append({'line_id':line,'evidence_url':'https://www.metro.istanbul/Hatlarimiz/HatDetay?hat='+line,'status':'agent_compared_not_human_verified','expected_count':len(expected),'actual_count':len(names),'exact_display_names_match':names==expected,'source_names_missing_from_snapshot':[x for x in expected if x not in names], 'snapshot_names_not_in_source':[x for x in names if x not in expected], 'warning':'M2 display order is not a route' if line=='M2' else 'display list is not live operating status'})
 # Explicit source-backed M1 shared-operation pairs are review candidates, not merges.
 m1a={r['name']:r for r in records if r['line_code']=='M1A'};m1b={r['name']:r for r in records if r['line_code']=='M1B'}
 shared=observations['sequences']['M1A'].split('|')[:8]
 pairs=[{'source_ids':[m1a[n]['source_id'],m1b[n]['source_id']],'name':n,'status':'agent_reviewed_candidate_human_approval_required','reason':'Metro İstanbul M1B page states shared Yenikapı–Otogar operation; page names match both source records; not a transfer edge','evidence_url':'https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M1B'} for n in shared if n in m1a and n in m1b]
 out={'schema':'rotaist.evidence_correlation.v1','routing_ready':False,'lines':lines,'mapping_candidates':pairs,'source_observations':'official_observations.json','license_status':'source_and_page_reuse_not_independently_verified'}
 p=Path(sys.argv[3]);p.write_text(json.dumps(out,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');print('Karşılaştırılan hat:',len(lines),'kaynak kanıtlı M1 aday:',len(pairs));print([(l['line_id'],l['exact_display_names_match']) for l in lines])
if __name__=='__main__':main()
