from pathlib import Path
import sys,os,json,itertools,concurrent.futures,time
root=Path(__file__).resolve().parents[1];sys.path.insert(0,str(root/'src'))
import main,race
from race_audit import audit
profile=json.loads((root/'config/race_entities.json').read_text())
cases=list(itertools.product([8192,16384,24576],['easy','flow','sport'],['mixed','weapons','pads']))
def verify(i,case):
    L,d,mode=case
    p=dict(main.RACE_DEFAULTS,length=L,difficulty=d,devices=mode,seed=[648462812,932180159,16471,37,2147483646][i%5],start_pad=['auto','on','off'][i%3],variation=[0,50,100,75][i%4],open_percent=[0,20,35][(i//3)%3])
    try:
        sc=race.generate(p,'qa','qa',profile)
        from race_scenery import add_scenery
        from race_signage import add_turn_guides
        from map_atmosphere import mark_radar,race_audio,room_lighting
        add_scenery(sc);from race_architecture import close_unframed_sky_windows;close_unframed_sky_windows(sc);add_turn_guides(sc);mark_radar(sc);race_audio(sc,p['race_audio']!='off');room_lighting(sc)
        a=audit(sc);m=sc.metadata
        assert len(m['radar'])==2
        assert m['plan_length']==L and m['start']['s']<m['finish']['s'];assert m['timing']['checkpoint_count']==0
        assert (m['start_pad_enabled'] if p['start_pad']=='on' else not m['start_pad_enabled'] if p['start_pad']=='off' else True)
        assert (any(j['kind']=='hyper' for j in m['devices']) == (mode!='weapons'))
        assert a['witnesses']['impact']>0 and len(m['reboost_chain']['transitions'])>=4
        assert m['actual_open_length_percent']<=p['open_percent']+.02
        return dict(parameters=p,passed=True,world_brushes=len(sc.brushes),source_foot_probes=len(sc.probe_points),turns_signed=len(m['turn_guides']),radars=len(m['radar']),scenery_bays=len(m['scenery_bays']),source_witnesses=a['witnesses'],flight_legs=len(m['weapon_lines']),chapters=[j['kind'] for j in m['chapters']],island_family=next(j['island_family'] for j in m['chapters'] if j['kind']=='platform_field'),device_types=[j['kind'] for j in m['race_devices']])
    except Exception as err:
        import traceback
        return dict(parameters=p,passed=False,error=str(err),traceback=traceback.format_exc())
if __name__=='__main__':
    cases+=[(8193,'sport','mixed'),(13501,'easy','pads'),(14001,'flow','mixed'),(16385,'sport','weapons'),(20001,'sport','pads'),(24572,'flow','mixed')]
    start=time.time()
    with concurrent.futures.ProcessPoolExecutor(max_workers=4) as pool:res=list(pool.map(verify,range(len(cases)),cases))
    for r in res:
        if not r['passed']:print(r)
    print(len(res),'cases;',sum(r['passed'] for r in res),'PASS;',round(time.time()-start,1),'seconds')
    (root/'output').mkdir(exist_ok=True);(root/'output/RACE_SWEEP.json').write_text(json.dumps(res,indent=2));sys.exit(not all(r['passed'] for r in res))
