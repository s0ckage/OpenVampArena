"""Source-space checks and human-readable course sheet; the separate BSP gate runs after compile."""
import math
from collections import Counter
from geometry import Spatial
from race import RaceSourceProbeError

def hit(sp,a,b):
    v=tuple(y-x for x,y in zip(a,b));bounds=(tuple(min(x,y) for x,y in zip(a,b)),tuple(max(x,y) for x,y in zip(a,b)));nearest=None
    for brush in sp.near(bounds):
        lo,hi=0.,1.;side=None
        for f in brush.faces:
            dot=lambda p,q:sum(x*y for x,y in zip(p,q))
            d=dot(f.normal,a)-f.distance;den=dot(f.normal,v)
            if abs(den)<1e-9:
                if d>.002:lo,hi=2,1;break
            elif den<0:
                if -d/den>lo:lo=-d/den;side=f
            else:hi=min(hi,-d/den)
            if lo>hi:break
        if lo<=hi and (nearest is None or lo<nearest[0]):nearest=(lo,side)
    if nearest is None:return None
    return tuple(x+nearest[0]*d for x,d in zip(a,v)),nearest[1]

def audit(scene):
    md=scene.metadata;sp=Spatial(scene.brushes);counts=Counter()
    for x,y,z in scene.probe_points:
        if not any(abs(h-z)<=18.02 for h in sp.raw_floors(x,y)):
            raise RaceSourceProbeError('Ground probe over unsupported air '+str((x,y,z)))
    for c in md['challenge_checks']:
        typ=c['kind'];p=c['point'];x,y,z=p;ok=False
        if typ=='void':ok=hit(sp,(x,y,z+1),(x,y,z-c['depth'])) is None
        elif typ=='floor':ok=any(abs(h-z)<.55 for h in sp.raw_floors(x,y)) and sp.can_stand(x,y,z)
        elif typ=='hull':ok=sp.can_stand(x,y,z)
        elif typ in ('impact','shot'):
            h=hit(sp,c['origin'],c['end']);ok=bool(h and h[1] and h[1].material==c['material'] and math.dist(p,h[0])<1)
        if not ok:raise ValueError('Failed source challenge witness: '+str(c))
        counts[typ]+=1
    if not all(counts[k] for k in ('void','floor','hull','impact')):raise ValueError('Missing race challenge witness')
    # Measure the width and overhead at the throat between the actual wall/roof faces.
    throat=next(m for m in md['chapters'] if m['kind']=='precision_tunnel')
    ns=md['centerline'];n=ns[throat['first']];l=throat['length'];a=math.radians(n['heading'])
    x=n['x']+math.sin(a)*l*.5;y=n['y']+math.cos(a)*l*.5;z=n['z']
    sides=[hit(sp,(x,y,z+64),(x+t*math.cos(a)*600,y-t*math.sin(a)*600,z+64)) for t in (-1,1)]
    roof=hit(sp,(x,y,z+60),(x,y,z+1000))
    if not roof or not all(sides):raise ValueError('Incomplete throat enclosure')
    width=math.dist(sides[0][0],sides[1][0]);height=roof[0][2]-z
    if abs(width-throat['min_width'])>1 or height<352-.1:raise ValueError('Throat dimensions do not match world brushes')
    throat['measured_throat_width_u']=round(width,2);throat['measured_throat_height_u']=round(height,2)
    md['source_challenge_audit']={'witnesses':dict(counts),'supported_ground_points':len(scene.probe_points),
        'throat_width_u':round(width,2),'throat_height_u':round(height,2),'type':'source convex-brush intersection, not game engine'}
    return md['source_challenge_audit']

def course_sheet(scene,path):
    md=scene.metadata
    title={'precision_tunnel':'Präzisionstunnel','speed_gap':'Anlauf und Speed-Gap','platform_field':'Inselfeld','island_canyon':'Canyon-Inselkette','mega_void':'Mega-Abgrund','lift_deck':'Ebenenwechsel','portal_transfer':'Transferportal','tactical_bypass':'Wahlpad / freie Linie','ground_run':'Oberer Steg und Tiefbahn','turn45':'45°-Kurve','turn90':'90°-Kurve','hairpin180':'180°-Rückführung','s_bend':'S-Kurve','climb':'Anstieg','descent':'Gefälle'}
    out=['OVA RACE | '+scene.name,'Abschnitte in Laufrichtung, Stationen ab Anfang des gebauten Kurses.','', 'STRECKENBUCH']
    for m in md['chapters']:
        out.append('%5d–%5d u  %s'%(round(m['start_s']),round(m['end_s']),title.get(m['kind'],m['kind'])))
        if m['kind']=='platform_field':
            r=m['reference_geometry'];out.append('             %s; freie Abstände %s u; Inseltiefen %s u.'%(m['island_family'],', '.join(str(round(x,1)) for x in r['realized_gap_u']),', '.join(str(round(x,1)) for x in r['realized_island_depth_u'])))
        if m['kind']=='speed_gap':out.append('             %.0f u Anlauf, %.0f u frei, %.0f u Ausfahrt.'%(m['runup'],m['gap_width'],m['landing_runout']))
        if m['kind']=='precision_tunnel' and 'measured_throat_width_u' in m:out.append('             Lichter Querschnitt aus Brushmessung: %.0f × %.0f u.'%(m['measured_throat_width_u'],m['measured_throat_height_u']))
    out+=['','UMGEBUNG & NEBENWEGE']
    out.append('  Level-Typ: %s. %s'% (md.get('course_style','arena'),
        'Keine festen Aussenleitplanken an offenen Segmenten; Fall-Reset aktiv.' if md.get('open_drop_reset') else 'Massive Innenwand ohne versteckte 24-u-Absatzprofile.'))
    for r in md.get('side_routes',[]):
        out.append('  Seitenlinie Kapitel %d: %s, %+d u Hoehenlage, %.0f u breit; zweiter Weg verbindet dieselbe Strecke.'%
                   (r['chapter'],r['side'],r['elevation_u'],r['width_u']))
    for r in md.get('corner_shortcuts',[]):
        out.append('  Wirkliche Kurvenabkuerzung Kapitel %d: %.0f u Bruecke statt %.0f u Bogen, erspart %.0f u.'%
                   (r['chapter'],r['chord_u'],r['bypassed_original_u'],r['saved_u']))
    for r in md.get('open_transition_frames',[]):
        out.append('  Arena-Portal %s an Kapitel %d (%s) mit Profil %s.'%
                   (r['end'],r['chapter'],r['kind'],r['variant']))
    if md.get('postportal_active'):
        r=md['postportal_active'];out+=['','POST-TELEPORTER: Variante %02d/20: %s (%s).'%(r['index']+1,r['recipe'],r['core'])]
    out+=['','EINRICHTUNGEN','Schwarz/Gelb: Ringe = Lift; gerichtete Pfeile = Vorwärtsschub. Hyper = drei Pfeile mit zusätzlichem Lauflicht. Türkiser Leuchtrahmen = Transferportal.']
    for d in md['race_devices']:
        if d['kind']=='teleport':out.append('Transfer: getrennter Empfang mit freiem, getragenem Auslauf.');continue
        v=d['velocity'];out.append('%-8s %-18s  %4.0f u/s vorwärts, %3.0f u/s aufwärts, %.2f s bis zum nominellen Boden.'%(d['kind'],d['id'],math.hypot(*v[:2]),v[2],d['flight_seconds']))
    turns=md.get('turn_guides',[])
    out+=['','KURVENSIGNALE | Station in Laufrichtung']
    for turn in turns:
        side='rechts' if turn['direction']=='right' else 'links'
        out.append('  %.0f–%.0f u: %.0f° %s, weisse Pfeile direkt im schwarzen Aussenwandband bei %s u.'%(turn['turn_start_u'],turn['turn_end_u'],abs(turn['signed_angle_deg']),side,', '.join('%.0f'%p['station_u'] for p in turn['boards'])))
    bays=md.get('scenery_bays',[])
    if bays:out.append('  %d Außenfenster mit gebauter Kulisse und Spielerbegrenzung; die Sichtöffnung ist kein Streckenausgang.'%len(bays))
    out+=['','RADAR | Messlinie → Tafel']
    for d in md.get('radar',[]):
        out.append('  %s: %.0f → %.0f u, %.0f u Messbreite.'%(d['id'],d['gate_station'],d['board_station'],2*d['halfwidth']))
    if md.get('radar'):out.append('  Beim Vorwärtsdurchgang: persönliche horizontale Geschwindigkeit (UPS), nur mit eingebautem Radar-CGame. Sonst bleibt das Zahlenfeld leer.')
    else:out.append('  Keine Radartafel auf dieser Strecke.')
    counts=Counter(c['cue'] for c in md.get('audio_cues',[]));labels={'start':'Start','radar':'Radar-Klick','lift':'Lift','hyper':'Hyperpad','vent':'Lüftung'}
    out+=['','TON UND LICHT']
    out.append('  Eigene räumliche Audioquellen: '+(', '.join('%s × %d'%(labels.get(k,k),v) for k,v in sorted(counts.items())) if counts else 'aus')+'.')
    if counts:out.append('  Der Radar-Klick bestätigt den Sensor; die Zahl misst das lokale CGame separat. Keine zusätzliche Ziel- oder Rekordfanfare.')
    if md.get('light_rhythm'):
        v=md['light_rhythm'];out.append('  %d Leuchtenstationen, Tunnelraster %d u; %d gerichtete BSP-Lichtquellen. Keine globale Helligkeitsanimation.'%(len(v['fixtures']),v['tunnel_pitch_u'],len(md.get('spotlights',[]))))
    out+=['','WAFFENLINIEN: Modell ohne Luftsteuerung nach dem Abstoß, Referenzgravitation 800 u/s².',
          'Die Vz-Werte werden vorausgesetzt. Sie sind keine neuen OVA-Physikwerte.','Linie | Kantenabstand | angenommene Vz | Fenster vorwärts für diese Landefläche']
    for d in md['weapon_lines']:
        out.append('%s: %.0f u | %.0f u/s vertikal | %.0f–%.0f u/s vorwärts'%(d['id'],d['gap_edge_to_edge_u'],d['assumed_post_impulse_vz_u_s'],*d['speed_window_u_s']))
    out+=['','FOLGESPRÜNGE: geprüfter Bodenweg auf der Insel; Zeit ist eine Modellschätzung.']
    for e in md['reboost_chain']['transitions']:
        out.append('%s → %s: %.0f u Bodenweg, ca. %.0f ms Schussabstand, erforderliche Änderung vorwärts %+0.f / seitlich %+0.f u/s.'%(e['from_leg'],e['to_leg'],e['ground_length_u'],e['estimated_shot_interval_ms'],e['required_delta_forward_u_s'],e['required_delta_side_u_s']))
    out+=['','Die schnelle Wandlinie kann über wall_exit_line direkt zum Auslauf weitergehen.',
          'Abstände sind freie Kantenmaße. Für einen Rocket- oder Plasmaweg entscheiden auch Timing, Winkel, Luftsteuerung und Waffenregeln im tatsächlichen Spiel.']
    path.write_text('\n'.join(out)+'\n',encoding='utf-8-sig')
