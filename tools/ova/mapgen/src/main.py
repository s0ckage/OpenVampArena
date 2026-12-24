#!/usr/bin/env python3
"""OVA combined one-click map generator. Standard library only, Python >= 3.11."""
from __future__ import annotations
import sys
from pathlib import Path
# Embedded Windows Python uses isolated search paths. Add only this trusted local source folder.
sys.path.insert(0,str(Path(__file__).resolve().parent))
import argparse,hashlib,json,os,re,secrets,shutil,struct,subprocess,time,zipfile,traceback
from map_id import (
                    RACE_CENTERLINE_RECIPES, RACE_CURVE_RECIPES, RACE_RECIPES, RACE_SPATIAL_RECIPES, RACE_COMPACT_REVISION,
                    RACE_VARIATION_REVISION)
from datetime import datetime,timezone
import race
from materials import write_assets,PALETTES
from preview import write_preview
from randomness import RNG
from bspcheck import Bsp

ROOT=Path(__file__).resolve().parent.parent
VERSION='1.8.0'
GEOMETRY_REVISION='race-visible-solid-hull-1.7-landmarks'
RACE_DEFAULTS=dict(layout_revision=17,length=16384,variation=50,difficulty='flow',open_percent=20,seed=0,theme='auto',devices='mixed',start_pad='auto',race_audio='subtle',course_style='arena',side_routes='auto')


def dump(path,data):
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_text(json.dumps(data,indent=2,ensure_ascii=False,sort_keys=True)+'\n',encoding='utf-8',newline='\n')

def sha(path):
    h=hashlib.sha256()
    with path.open('rb') as f:
        for chunk in iter(lambda:f.read(1048576),b''):h.update(chunk)
    return h.hexdigest()

def source_hash():
    h=hashlib.sha256()
    for f in sorted((ROOT/'src').glob('*.py')):
        h.update(f.name.encode());h.update(f.read_bytes().replace(b'\r\n',b'\n'))
    return h.hexdigest()

def prompt_int(text,default,lo,hi):
    while True:
        textvalue=input('%s [%s]: '%(text,default)).strip()
        if not textvalue:return default
        try:v=int(textvalue)
        except ValueError:print('Bitte eine ganze Zahl eingeben.');continue
        if lo<=v<=hi:return v
        print('Zulaessig: %s bis %s.'%(lo,hi))

def prompt_choice(text,default,choices):
    while True:
        val=input('%s [%s]: '%(text,default)).strip().lower() or default
        if val in choices:return val
        print('Zulaessig: '+', '.join(choices))

def normalize(mode,provided):
    from race_architecture import THEMES
    if mode != 'race': raise ValueError('Only Race supports map generation')
    defaults=RACE_DEFAULTS
    unknown=set(provided)-set(defaults)
    if unknown:raise ValueError('Unbekannte Einstellungen: '+', '.join(sorted(unknown)))
    out={**defaults,**provided}
    ranges={'layout_revision':(17,RACE_COMPACT_REVISION),'seed':(0,2147483646),'variation':(0,100),'length':(8192,24576),'open_percent':(0,35),
      }
    for key,(lo,hi) in ranges.items():
        if key in out:
            if isinstance(out[key],bool) or not isinstance(out[key],int) or not lo<=out[key]<=hi:raise ValueError('%s muss ganzzahlig zwischen %s und %s liegen.'%(key,lo,hi))
    if mode == 'race' and out['layout_revision'] not in RACE_RECIPES:
        raise ValueError('Ungueltiges Race-Rezept.')
    for key,valid in {'theme':['auto',*PALETTES,*(THEMES)],'difficulty':['easy','flow','sport'],'devices':['mixed','weapons','pads'],'race_audio':['subtle','off'],'start_pad':['auto','on','off'],'course_style':['arena','open','hybrid','auto'],'side_routes':['auto','on','off']}.items():
        if key in out and out[key] not in valid:raise ValueError('Ungueltige Auswahl '+key)
    return out

def interactive(mode):
    print(f'OVA MAP GENERATOR V{VERSION} | RACE')
    print('Enter uebernimmt den Standardwert. Alle Masse in Quake-Units.')
    print('Seed 0 = neue Strecke/Map. Fester Seed + gleiche Einstellungen + gleiche Version = gleiches Layout.')
    if mode=='race':
        p=dict(length=prompt_int('Streckenlaenge (8192..24576)',16384,8192,24576),
          variation=prompt_int('Varianz (0..100; Kurven bleiben auch bei 0 erhalten)',50,0,100),
          difficulty=prompt_choice('Profil (easy / flow / sport)', 'flow',['easy','flow','sport']),
          open_percent=prompt_int('Sky-Oeffnungen: maximaler Streckenanteil (0..35)',20,0,35),
          devices=prompt_choice('Manoever (mixed = gemischt / weapons = Waffen / pads = Pad-Fokus)','mixed',['mixed','weapons','pads']),
          start_pad=prompt_choice('Startpad (auto / on / off)','auto',['auto','on','off']),
          race_audio=prompt_choice('Streckensounds (subtle / off)','subtle',['subtle','off']),
          course_style=prompt_choice('Level-Typ (auto / arena = Leitplanken / open = Skybox / hybrid = gemischt)','auto',['auto','arena','open','hybrid']),
          side_routes=prompt_choice('Optionale Seitenwege / Hoehenlinien (auto / on / off)','auto',['auto','on','off']))
    p['seed']=prompt_int('Seed (0 = neuer Zufall)',0,0,2147483646)
    from race_architecture import THEMES
    p['theme']=prompt_choice('Optik','auto',['auto',*PALETTES,*(THEMES)])
    return p

def safe_extract(archive,destination):
    destination=destination.resolve()
    with zipfile.ZipFile(archive) as z:
        for info in z.infolist():
            n=info.filename.replace('\\','/')
            p=(destination/n).resolve()
            if n.startswith('/') or ':' in n or destination not in p.parents and p!=destination:raise ValueError('Unsicherer ZIP-Pfad')
            if (info.external_attr>>16)&0o170000==0o120000:raise ValueError('ZIP-Symlinks sind nicht erlaubt')
        z.extractall(destination)

class CompilerUnavailable(RuntimeError):
    """No local compiler is installed. Corrupt or invalid inputs fail separately."""


def find_compiler(explicit=None,no_download=False,tools_dir=None):
    manifest=json.loads((ROOT/'config/q3map2.json').read_text(encoding='utf-8-sig'))
    if explicit:
        p=Path(explicit).expanduser().resolve()
        if not p.is_file():raise ValueError('q3map2 nicht gefunden: '+str(p))
        digest=sha(p)
        return p,{'source':'explicit_user_path','sha256':digest,'matches_pinned_binary':digest==manifest['executable_sha256']}
    # First search this folder and adjacent old installations. Do not trust a random PATH binary.
    tools = tools_dir or ROOT/'tools'
    candidates = list(tools.rglob(manifest['executable']))
    bundled = ROOT / "tools"
    if tools != bundled:
        candidates.extend(bundled.rglob(manifest['executable']))
    try:
        for directory in sorted(ROOT.parent.iterdir()):
            if directory.is_dir() and directory.name.startswith(('OVA_MapGenerator','OVA_RaceGenerator','OVA_Race_Builder')):
                bases=[directory/'tools',*(d/'tools' for d in directory.iterdir() if d.is_dir() and d.name.startswith('OVA_'))]
                for base in bases:
                    if base.is_dir():candidates.extend(base.rglob(manifest['executable']))
    except OSError:pass
    for candidate in candidates:
        try:
            if sha(candidate)==manifest['executable_sha256']:
                print('q3map2: vorhandenen geprueften Compiler verwenden.')
                return candidate.resolve(),{'source':'verified_existing','sha256':manifest['executable_sha256'],'release':manifest['release']}
        except OSError:pass
    if os.name!='nt':
        installed=Path('/usr/bin/q3map2')
        if installed.is_file():
            return installed,{'source':'system_q3map2','sha256':sha(installed)}
        raise CompilerUnavailable('Unter Linux den vorhandenen q3map2 mit --compiler-path angeben.')
    tools.mkdir(parents=True,exist_ok=True)
    archive=tools/('netradiant-'+manifest['release']+'.zip')
    # Accept only the locally supplied, pinned archive.
    official_name=Path(manifest['download_url']).name
    manual=[archive,tools/official_name,bundled/official_name,ROOT/official_name]
    selected=None
    for candidate in manual:
        if not candidate.is_file():continue
        if candidate.stat().st_size==manifest['archive_size_bytes'] and sha(candidate)==manifest['archive_sha256']:
            selected=candidate
            print('q3map2: bereits vorhandenes Original-ZIP mit SHA256 PASS: '+str(candidate))
            break
        if candidate==archive:
            raise RuntimeError('Compiler-ZIP im Cache hat eine falsche Groesse/Pruefsumme: '+str(candidate)+
              '\nDatei entfernen und RETTEN_BUILD.bat erneut starten. Keine unbekannten Archive werden entpackt.')
        print('WARNUNG: Ungeprueftes manuelles ZIP ignoriert: '+str(candidate))
    if selected is None:
        raise CompilerUnavailable('Kein gepruefter q3map2 vorhanden, Downloads sind deaktiviert.\n'+
         'Original-ZIP von '+manifest['release_url']+' in tools/ ablegen.')
    lock=tools/'compiler-install.lock'
    try:fd=os.open(lock,os.O_CREAT|os.O_EXCL|os.O_WRONLY)
    except FileExistsError:raise RuntimeError('Compiler-Einrichtung gesperrt. tools/compiler-install.lock nur nach Abbruch und bei beendetem Setup entfernen.')
    os.close(fd)
    try:
        folder=tools/('netradiant-'+manifest['release']);folder.mkdir(exist_ok=True)
        safe_extract(selected,folder)
        for item in folder.rglob(manifest['executable']):
            if sha(item)==manifest['executable_sha256']:
                return item.resolve(),{'source':'verified_archive','release':manifest['release'],'archive_sha256':manifest['archive_sha256'],'sha256':sha(item)}
        raise RuntimeError('q3map2.exe fehlt oder hat eine abweichende SHA256. Archiv wurde nicht ausgefuehrt.')
    finally:lock.unlink(missing_ok=True)

def compile_step(compiler,args,name,folder,timeout=1800,background=False):
    log=folder/'logs'/(name+'.log');log.parent.mkdir(exist_ok=True)
    command=[str(compiler),*map(str,args)]
    creationflags=0
    if background:
        if os.name=='nt':
            creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS
        elif sys.platform.startswith('linux'):
            priority=os.getpriority(os.PRIO_PROCESS,0)
            nice=shutil.which('nice')
            if nice and priority<10:
                command=[nice,'-n',str(10-priority),*command]
    print('  '+name+' ...',flush=True);start=time.monotonic()
    with log.open('wb') as out:
        out.write(('COMMAND: '+subprocess.list2cmdline(command)+'\n').encode('utf-8'));out.flush()
        try:process=subprocess.run(command,stdout=out,stderr=subprocess.STDOUT,timeout=timeout,cwd=str(folder),creationflags=creationflags)
        except subprocess.TimeoutExpired:raise RuntimeError(name+': Zeitlimit erreicht. Log: '+str(log))
    text=log.read_bytes().decode('utf-8','replace')
    patterns=[r'\*{3,}\s*ERROR',r'^\s*ERROR:',r'\*{3,}\s*LEAKED',r'LEAK\s+DETECTED',r'Entity\s+\d+.*leaked',r'could not (?:find|load|open).*(?:shader|image|texture)']
    errors=[line.strip() for line in text.splitlines() if any(re.search(p,line,re.I) for p in patterns)]
    warnings=[line.strip() for line in text.splitlines() if re.search(r'WARNING|could not|not found',line,re.I)]
    if process.returncode!=0 or errors:raise RuntimeError(name+' fehlgeschlagen (Exit '+str(process.returncode)+').\n'+'\n'.join(errors[:12])+'\nLog: '+str(log))
    return {'stage':name,'returncode':process.returncode,'seconds':round(time.monotonic()-start,2),'warnings':warnings,'log':str(log.relative_to(folder))}

def package_assets(baseq3,name,dest,scene=None):
    items=[]
    for path in sorted(baseq3.rglob('*')):
        if path.is_file() and (path.suffix.lower() in ('.bsp','.tga','.shader','.arena','.radar','.racekey','.wav') or path.name.endswith('.aas')):items.append(path)
    if not any(p.suffix=='.bsp' for p in items):raise RuntimeError('PK3 wird ohne BSP nicht erstellt.')
    temp=dest.with_suffix('.pk3.tmp')
    with zipfile.ZipFile(temp,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as z:
        for path in items:
            info=zipfile.ZipInfo(path.relative_to(baseq3).as_posix(),(2020,1,1,0,0,0));info.compress_type=zipfile.ZIP_DEFLATED;info.external_attr=0o100644<<16
            z.writestr(info,path.read_bytes())
    with zipfile.ZipFile(temp) as z:
        bad=z.testzip()
        if bad:raise RuntimeError('PK3 CRC-Fehler: '+bad)
        if 'maps/'+name+'.bsp' not in z.namelist():raise RuntimeError('BSP-Pfad im PK3 fehlt')
        if scene:
            from levelshot import validate_levelshot
            validate_levelshot(z,name)
            script='scripts/'+scene.prefix+'.shader';shader=z.read(script).decode('ascii')
            defined=set(re.findall(r'(?m)^textures/[a-zA-Z0-9_]+/([a-zA-Z0-9_]+)\s*\n\{',shader))
            used={face.material for brush in scene.brushes for face in brush.faces}
            used.update(face.material for _,bb in scene.entities for brush in bb for face in brush.faces)
            missing=used-defined
            if missing:raise RuntimeError('PK3: fehlende Materialdefinitionen: '+', '.join(sorted(missing)))
            names=set(z.namelist())
            images=set(re.findall(r'(textures/[A-Za-z0-9_./-]+\.tga)',shader))
            if images-names:raise RuntimeError('PK3: fehlende Materialbilder: '+', '.join(sorted(images-names)))
            if any(d.get('kind')=='hyper' for d in scene.metadata.get('race_devices',[])) and 'animMap ' not in shader:
                raise RuntimeError('PK3: Lauflicht fuer Hyperpad fehlt')
            if scene.mode=='race':
                needs={'maps/'+name+'.radar','scripts/ova_radar.shader'}|{e['noise'] for e,_ in scene.entities if e.get('classname')=='target_speaker'}
                if needs-names:raise RuntimeError('PK3: Radar- oder Audiodatei fehlt')
    temp.replace(dest)


def gameplay_checksum(bsp):
    """Hash brush collision and entities, independent of the render/light atlas."""
    return gameplay_bytes_checksum(bsp.read_bytes())


def gameplay_bytes_checksum(data):
    if len(data)<144 or data[:8]!=b'IBSP\x2e\x00\x00\x00':
        raise ValueError('Generated map must use BSP46')
    lumps=[struct.unpack_from('<II',data,8+i*8) for i in range(17)]
    surface,length=lumps[13]
    if surface+length>len(data) or length%104 or any(struct.unpack_from('<i',data,i+8)[0]==2
                         for i in range(surface,surface+length,104)):
        raise ValueError('Generated map must contain only brush collision')
    hash=hashlib.sha256(b'OVA generated race collision v1\0')
    for index in (0,1,2,3,4,6,7,8,9):
        offset,length=lumps[index]
        chunk=data[offset:offset+length]
        if len(chunk)!=length:
            raise ValueError('Truncated generated BSP')
        hash.update(struct.pack('<II',index,length))
        hash.update(chunk)
    return hash.hexdigest()


def finish_race_scene(scene, parameters):
    """Single deterministic V1.7 finish path for builds AND failed-map recovery."""
    from race_scenery import add_scenery
    if scene.metadata.get('course_style')=='arena':add_scenery(scene)
    else:scene.metadata['scenery_bays']=[]
    from race_architecture import close_unframed_sky_windows,add_course_crowns,dress_start
    close_unframed_sky_windows(scene)
    from race import Node
    from race_open import verify_glide_walls
    nodes=[Node(**n) for n in scene.metadata['centerline']]
    chapters=scene.metadata['chapters'];skipped=set(scene.metadata['discontinuity_after'])
    add_course_crowns(scene,nodes,chapters,skipped)
    dress_start(scene,parameters,nodes)
    verify_glide_walls(scene,nodes,chapters,skipped)
    from race_signage import add_turn_guides
    from map_atmosphere import mark_radar,race_audio
    add_turn_guides(scene)
    mark_radar(scene)
    race_audio(scene,parameters['race_audio']!='off')
    from race_exterior import finish_world_solids,verify_closed_world
    finish_world_solids(scene)
    scene.metadata['complete_brush_audit']=verify_closed_world(
        scene,require_visible=scene.metadata.get('course_style')!='arena')
    from race_audit import audit
    audit(scene)


def compiler_args(base, threads, toolinfo):
    # The Quake 3 game already selects baseq3. Older NetRadiant versions
    # misread -fs_basegame as a stage and then try to parse a BSP as text.
    # Preserve the original arguments for the pinned custom compiler.
    args = ['-game', 'quake3', '-fs_basepath', str(base.parent)]
    if toolinfo.get('matches_pinned_binary') or toolinfo['source'] in ('verified_archive', 'verified_existing'):
        args.extend(('-fs_basegame', 'baseq3'))
    return [*args, '-fs_homepath', str(base.parent), '-threads', str(threads)]


def light_compile_args(quality):
    if quality == 'normal':
        # Supersample baked shadow edges without changing lightmap dimensions.
        return ['-light', '-fast', '-samples', '4', '-filter']
    return ['-light', '-fast']


def build(mode,parameters,output_root=None,source_only=False,compiler_path=None,no_download=False,entity_profile=None,quality='normal',*, server_map=None, progress=None, source_check=None):
    defaults={'layout_revision':19}
    if mode=='race' and 'layout_revision' not in parameters:
        defaults.update(layout_revision=RACE_VARIATION_REVISION,course_style='auto')
    p=normalize(mode,{**defaults, **parameters})
    if p['seed']==0:p['seed']=secrets.randbelow(2147483646)+1
    source_digest=source_hash()
    profile_path=Path(entity_profile) if entity_profile else ROOT/'config/race_entities.json'
    profile=json.loads(profile_path.read_text(encoding='utf-8-sig')) if mode=='race' else {}
    identity={'version':VERSION,'geometry_revision':GEOMETRY_REVISION,'source_sha256':source_digest,'mode':mode,'parameters':p,'entity_profile':profile}
    shader_identity={'server_map':server_map} if server_map else identity
    fingerprint=hashlib.sha256(json.dumps(shader_identity,sort_keys=True,separators=(',',':')).encode()).hexdigest()[:8]
    # The publication name is independent of the deterministic layout seed.
    stamp=datetime.now().astimezone(); head=('OVA_R')+'-'+stamp.strftime('%Y-%m-%d_%H-%M-%S')+'-'
    prefix='ova_'+('r')+'_'+str(p['seed'])+'_'+fingerprint
    outroot=(Path(output_root) if output_root else ROOT/'output').resolve();outroot.mkdir(parents=True,exist_ok=True)
    # 25 random bits per machine and build; atomically retry any local collision.
    alphabet='23456789ABCDEFGHJKLMNPQRSTUVWXYZ'
    if server_map:
        from map_id import parse
        revision, map_mode, slot, seed = parse(server_map.removeprefix('ova_gen_'))
        if (not server_map.startswith('ova_gen_') or revision != p['layout_revision']
                or map_mode != mode or seed != p['seed']
                ):
            raise ValueError('Generated map ID does not match the recipe')
    for attempt in range(1 if server_map else 128):
        name=server_map or head+''.join(secrets.choice(alphabet) for _ in range(5))
        folder=outroot/name
        try:folder.mkdir();break
        except FileExistsError:continue
    else:raise RuntimeError('Kein freier Ausgabename gefunden.')
    report={**identity,'map_name':name,'parameter_fingerprint':fingerprint,'seed':p['seed'],'status':'STARTED','started_utc':datetime.now(timezone.utc).isoformat(),
       'q3map2_executed':False,'ova_gameplay_verified':False,'windows_launcher_tested_here':False,'validation_player_hull':[30,30,56],
       'validation_note':'Static upright source/BSP samples using original Q3-size hull, not current OVA Pmove or rocket physics.'}
    dump(folder/'rebuild.json',{'mode':mode,'parameters':p,'expected_source_sha256':source_digest,'entity_profile':profile if mode=='race' else None})
    dump(folder/'build.json',report)
    print('\nMap: '+name);print('Seed: '+str(p['seed'])+' | Konfigurationscode: '+fingerprint)
    print('Layout wird erzeugt und an der Quellgeometrie geprueft ...',flush=True)
    try:
        geometry_options = p
        scene=race.generate(p,name,prefix,profile,finish=finish_race_scene)

        from map_atmosphere import room_lighting,mark_radar,race_audio,write_environment
        if scene.metadata.get('style') not in ('duel', 'team_courts'):
            room_lighting(scene)
        if mode=='race':
            from race_exterior import finish_world_solids
            finish_world_solids(scene)
            from race_exterior import verify_closed_world
            scene.metadata['complete_brush_audit']=verify_closed_world(scene,require_visible=scene.metadata.get('course_style')!='arena')
        if source_check:
            source_check(scene)
        if mode=='race':
            from race_audit import course_sheet
            course_sheet(scene,folder/'STRECKENBUCH.txt')
        base=folder/'work'/'baseq3';(base/'maps').mkdir(parents=True)
        architecture=scene.metadata.get('architecture_theme')
        from race_architecture import THEMES
        theme=THEMES[architecture][0] if architecture else RNG(p['seed'],'appearance').choose(list(PALETTES)) if p['theme']=='auto' else p['theme']
        write_assets(base,prefix,theme,race_mode=mode=='race',architecture=architecture)
        if mode=='race' or scene.metadata.get('race_devices'):
            from race_graphics import write_graphics
            write_graphics(scene,base)
        write_environment(scene,base,ROOT,folder)
        from levelshot import write_levelshot
        write_levelshot(scene,base,folder)
        mappath=base/'maps'/(name+'.map');mappath.write_text(scene.text(),encoding='ascii',newline='\n')
        shutil.copy2(mappath,folder/mappath.name)
        longname=scene.metadata.get('architecture_name',name)
        arenatext='{\nmap "'+name+'"\nlongname "'+longname+'"\ntype "'+('race')+'"\n}\n'
        (base/'scripts'/(name+'.arena')).write_text(arenatext,encoding='ascii')
        if not server_map:
            if mode=='race':
                write_preview(scene,folder)
                from race_view import write_course_reader
                write_course_reader(scene,folder,theme)
        if mode=='race':
            dump(folder/'MANOEVER.json',{k:scene.metadata[k] for k in ('chapters','postportal_active','postportal_catalogue_size','postportal_3d_structures','course_style','side_routes','glide_wall_audit','corner_shortcuts','open_drop_reset','open_transition_frames','closed_upper_wall_spans','start_pad_policy','race_devices','weapon_lines','reboost_chain','challenge_checks','turn_guides','radar','light_rhythm','audio_cues','scenery_bays','timing') if k in scene.metadata})
        # Source probes are stored separately to make the compiled test reproducible/auditable.
        dump(folder/'collision_probes.json',{'upright_hull':[30,30,56],'route_foot_positions':scene.probe_points,'spawn_origins':scene.spawns})
        report.update({'geometry':scene.metadata,'brush_count':len(scene.brushes),'entity_count':len(scene.entities),
          'source_map_sha256':sha(mappath),'appearance':architecture or theme,'source_geometry_test':'PASS','status':'SOURCE_VALIDATED'})
        dump(folder/'build.json',report)
        print('Quellgeometrie: PASS | '+str(len(scene.brushes))+' Brushes | '+str(len(scene.probe_points))+' Kollisionsproben')
        if source_only:
            print('QUELLTEXT-MODUS: .map, Materialien und Vorschau erstellt. KEINE BSP/PK3 kompiliert.')
            print('Ausgabe: '+str(folder));return folder,report
        compiler,toolinfo=find_compiler(compiler_path,no_download);report['compiler']=toolinfo
        threads=1 if server_map else max(1,min(8,os.cpu_count() or 2))
        common=compiler_args(base, threads, toolinfo)
        stages=[]
        if progress is not None: progress("COMPILE")
        stages.append(compile_step(compiler,[*common,'-bsp','-meta','-leaktest',mappath],'01-BSP',folder))
        bsp=mappath.with_suffix('.bsp')
        if not bsp.exists() or not mappath.with_suffix('.prt').exists() or mappath.with_suffix('.lin').exists():raise RuntimeError('BSP/Portaldatei fehlt oder Leak-Datei gefunden. VIS wird nicht gestartet.')
        open_sky=scene.metadata.get('course_style') in ('open','hybrid')
        spatial_sky=p['layout_revision'] in RACE_SPATIAL_RECIPES and open_sky
        vis=['-vis','-fast'] if server_map and mode=='race' and (p['length']>8192 or spatial_sky) else ['-vis']
        # Preserve full VIS and its Race key for short open centreline courses.
        # Portal flow needs more time on small hosts and can parallelize on larger ones.
        centreline_vis=bool(server_map and mode=='race' and p['layout_revision'] in RACE_CENTERLINE_RECIPES
                            and open_sky and vis==['-vis'])
        vis_common=common
        vis_timeout=180 if server_map else 1800
        if centreline_vis:
            cpus=len(os.sched_getaffinity(0)) if hasattr(os,'sched_getaffinity') else os.cpu_count() or 1
            vis_common=[*common[:-2],'-threads',str(max(1,min(4,cpus//2)))]
            vis_timeout=360
        stages.append(compile_step(compiler,[*vis_common,*vis,bsp],'02-VIS',folder,
                                   timeout=vis_timeout,background=centreline_vis))
        light=light_compile_args(quality)
        stages.append(compile_step(compiler,[*common,*light,bsp],'03-LIGHT',folder))
        report['q3map2_executed']=True;report['compile_stages']=stages
        if progress is not None: progress("VALIDATE")
        compiled=Bsp(bsp).verify(scene);dump(folder/'BSP_CHECK.json',compiled)
        if not compiled['compiled_collision_samples_pass']:raise RuntimeError('Kompilierte BSP besteht Kollisionsproben nicht. Siehe BSP_CHECK.json. Kein PK3 freigegeben.')
        report['compiled_bsp']=compiled
        if server_map:
            report['gameplay_sha256']=gameplay_checksum(bsp)
            if mode=='race':
                report['course_sha256']=report['gameplay_sha256']
                bsp.with_suffix('.racekey').write_text(report['course_sha256'],encoding='ascii')
        if progress is not None: progress("PREPARE")
        shutil.copy2(bsp,folder/bsp.name)
        pk3=folder/(name+'.pk3');package_assets(base,name,pk3,scene)
        report.update({'status':'BSP_VALIDATED_NOT_OVA_PLAYTESTED','bsp_sha256':sha(bsp),'pk3_sha256':sha(pk3),'finished_utc':datetime.now(timezone.utc).isoformat()})
        dump(folder/'build.json',report)
        loadcommand=('set g_gameplayProfile RACE; set g_gametype 2; map ')+name
        notes='PK3 in den aktiven OVA-Mod-Ordner kopieren. In der geoeffneten OVA-Konsole eingeben:\n\n/'+loadcommand+'\n\n'
        notes+='BSP/VIS/LIGHT und statische Kollisionsproben bestanden. Kein automatischer OVA-Fahr-/Kampftest.\n'
        notes+='Race: World-UPS-Anzeige benoetigt eine aktuell gepatchte OVA-cgame. Dieser Builder installiert KEINEN Clientzusatz und behauptet keinen Live-Test.\n'
        (folder/'SPIELEN.txt').write_text(notes,encoding='utf-8')
        print('\nBSP / VIS / LIGHT / KOLLISIONSPROBEN: PASS')
        print('BSP: '+str(folder/bsp.name));print('PK3: '+str(pk3));print('Laden: /'+loadcommand)
        print('OVA-Spieltest, Timer und Teamverteilung sind dadurch NICHT bestaetigt.')
        return folder,report
    except Exception as exc:
        report['status']='FAILED';report['error']=str(exc);dump(folder/'build.json',report)
        (folder/'BUILD_FAILED.txt').write_text(traceback.format_exc(),encoding='utf-8')
        print('Fehlerdetails: '+str(folder/'BUILD_FAILED.txt'),file=sys.stderr)
        raise



def _load_recovery_folder(path):
    """Use the original failed output folder; never change an existing map name."""
    if str(path).lower()=='latest':
        candidates=sorted((ROOT/'output').glob('OVA_*/BUILD_FAILED.txt'),key=lambda q:q.stat().st_mtime,reverse=True) if (ROOT/'output').is_dir() else []
        if not candidates:
            raise RuntimeError('Keine fehlgeschlagene Map in output/ gefunden. Ziehe stattdessen die gesicherte Ausgabe-ZIP auf RETTEN_BUILD.bat.')
        return candidates[0].parent
    source=Path(path).expanduser().resolve()
    if source.is_dir():return source
    if not source.is_file() or source.suffix.lower()!='.zip':
        raise ValueError('Recovery erwartet eine vorhandene Map-Ausgabe-ZIP oder den fehlgeschlagenen output/Map-Ordner.')
    with zipfile.ZipFile(source) as z:
        if len(z.infolist())>1500 or sum(x.file_size for x in z.infolist())>400*1024*1024:
            raise ValueError('Recovery-ZIP ueberschreitet das Sicherheitslimit.')
        roots={n.split('/')[0] for n in z.namelist() if n}
        if len(roots)!=1:raise ValueError('Recovery-ZIP: mehr als ein Kartenordner.')
        name=next(iter(roots))
        if not re.fullmatch(r'OVA_[RE]-[A-Za-z0-9_.-]{1,110}',name):raise ValueError('Recovery-ZIP hat keinen gueltigen OVA-Kartennamen.')
    output=ROOT/'output';output.mkdir(exist_ok=True)
    folder=output/name
    if folder.is_dir():
        # Never overwrite someone else's map files from an imported ZIP.
        local=folder/(name+'.map')
        with zipfile.ZipFile(source) as z:
            expected=hashlib.sha256(z.read(name+'/'+name+'.map')).hexdigest()
        if local.is_file() and sha(local)==expected:
            print('Recovery: identischer Ausgabeordner gefunden; wird weiterverwendet.')
            return folder
        raise RuntimeError('Ausgabeordner existiert bereits, ist aber nicht identisch: '+str(folder))
    safe_extract(source,output)
    if not folder.is_dir():raise ValueError('Recovery-ZIP: Kartenordner fehlt nach Entpacken.')
    return folder


def recover_failed_map(path,compiler_path=None,no_download=False,quality='normal'):
    folder=_load_recovery_folder(path)
    name=folder.name
    if not re.fullmatch(r'OVA_[RE]-[A-Za-z0-9_.-]{1,110}',name):raise ValueError('Ungueltiger Name des Map-Ausgabeordners.')
    buildfile=folder/'build.json';rebuildfile=folder/'rebuild.json'
    if not buildfile.is_file() or not rebuildfile.is_file():raise RuntimeError('build.json / rebuild.json fehlen. Keine sichere Wiederaufnahme moeglich.')
    report=json.loads(buildfile.read_text(encoding='utf-8-sig'))
    rebuild=json.loads(rebuildfile.read_text(encoding='utf-8-sig'))
    mode=rebuild['mode'];p=normalize(mode,rebuild['parameters'])
    if mode!='race' or p['seed']==0:raise ValueError('Recovery: ungueltiger Modus oder Seed.')
    if report.get('map_name')!=name or report.get('source_geometry_test')!='PASS':
        raise RuntimeError('Recovery: Name/Status stimmen nicht mit der erzeugten Quellmap ueberein.')
    base=folder/'work'/'baseq3';mappath=base/'maps'/(name+'.map')
    if not mappath.is_file() or not (folder/(name+'.map')).is_file():raise RuntimeError('Recovery: die originale .map fehlt.')
    if sha(mappath)!=report['source_map_sha256'] or sha(folder/(name+'.map'))!=report['source_map_sha256']:
        raise RuntimeError('Recovery: Originalmap wurde veraendert. Keine erneute Kompilierung ohne neue Quellpruefung.')
    dirs=[d for d in (base/'textures').iterdir() if d.is_dir() and d.name.startswith('ova_')]
    if len(dirs)!=1:raise RuntimeError('Recovery: Material-Praefix nicht eindeutig.')
    prefix=dirs[0].name
    profile=rebuild.get('entity_profile') or {}
    # Rebuild only the in-memory scene to enable all compiled-BSP audits.
    # NEVER replace the original .map, textures or checksum.
    scene=race.generate(p,name,prefix,profile,finish=finish_race_scene)
    from map_atmosphere import room_lighting,mark_radar,race_audio
    room_lighting(scene)
    if mode=='race':
        from race_exterior import finish_world_solids
        finish_world_solids(scene)
        from race_exterior import verify_closed_world
        scene.metadata['complete_brush_audit']=verify_closed_world(scene,require_visible=scene.metadata.get('course_style')!='arena')
    rebuilt=hashlib.sha256(scene.text().encode('ascii')).hexdigest()
    if rebuilt!=report['source_map_sha256']:
        raise RuntimeError('Recovery: Geometrie entspricht nicht dem Ursprungs-Builder. Originalversion verwenden, keine ungepruefte Kompilierung.')
    print('\nWIEDERAUFNAHME: '+name)
    print('Original-Map SHA256 PASS; Seed %s; %d Brushes; %d Kollisionsproben.'%(p['seed'],len(scene.brushes),len(scene.probe_points)))
    # Compiler setup occurs only after all input/source comparisons passed.
    compiler,toolinfo=find_compiler(compiler_path,no_download)
    common=compiler_args(base, max(1,min(8,os.cpu_count() or 2)), toolinfo)
    stages=[]
    try:
        stages.append(compile_step(compiler,[*common,'-bsp','-meta','-leaktest',mappath],'01-BSP',folder))
        bsp=mappath.with_suffix('.bsp')
        if not bsp.is_file() or not mappath.with_suffix('.prt').is_file() or mappath.with_suffix('.lin').exists():
            raise RuntimeError('BSP/Portaldatei fehlt oder Leak gefunden; VIS abgebrochen.')
        stages.append(compile_step(compiler,[*common,'-vis',bsp],'02-VIS',folder))
        light=light_compile_args(quality)
        stages.append(compile_step(compiler,[*common,*light,bsp],'03-LIGHT',folder))
        checked=Bsp(bsp).verify(scene);dump(folder/'BSP_CHECK.json',checked)
        if not checked['compiled_collision_samples_pass']:
            raise RuntimeError('Kompilierte Karte besteht Kollisionsproben nicht. Siehe BSP_CHECK.json.')
        shutil.copy2(bsp,folder/bsp.name)
        pk3=folder/(name+'.pk3');package_assets(base,name,pk3,scene)
        report.update({'status':'BSP_VALIDATED_NOT_OVA_PLAYTESTED','q3map2_executed':True,
           'compiler':toolinfo,'compile_stages':stages,'compiled_bsp':checked,'source_rebuilt_exactly':True,
           'recovery_tool_version':VERSION,'bsp_sha256':sha(bsp),'pk3_sha256':sha(pk3),
           'finished_utc':datetime.now(timezone.utc).isoformat()})
        report.pop('error',None)
        dump(buildfile,report)
        (folder/'BUILD_FAILED.txt').unlink(missing_ok=True)
        loadcommand=('set g_gameplayProfile RACE; set g_gametype 2; map ')+name
        (folder/'SPIELEN.txt').write_text('Karte erfolgreich wiederaufgenommen.\nPK3 in den OVA-Modordner kopieren.\n\n/'+loadcommand+'\n\nBSP/VIS/LIGHT/Kollisionsproben PASS; kein OVA-Spieltest.\n',encoding='utf-8')
        print('\nBSP / VIS / LIGHT / KOLLISIONSPROBEN: PASS')
        print('BSP: '+str(folder/bsp.name))
        print('PK3: '+str(pk3))
        print('Laden: /'+loadcommand)
        return folder,report
    except Exception as exc:
        report.update({'status':'FAILED','error':str(exc),'recovery_tool_version':VERSION})
        dump(buildfile,report)
        (folder/'BUILD_FAILED.txt').write_text(traceback.format_exc(),encoding='utf-8')
        raise


def cli(argv=None):
    parser=argparse.ArgumentParser(description=f'OVA Race / Elimination Generator V{VERSION}')
    parser.add_argument('--mode',choices=['1','race'])
    parser.add_argument('--config',type=Path);parser.add_argument('--source-only',action='store_true');parser.add_argument('--no-download',action='store_true')
    parser.add_argument('--compiler-path');parser.add_argument('--output',type=Path);parser.add_argument('--entities',type=Path)
    parser.add_argument('--quality',choices=['normal','draft'],default='normal');parser.add_argument('--self-test',action='store_true')
    parser.add_argument('--recover',metavar='MAP_FOLDER_OR_ZIP',help='Wiederaufnahme einer vorhandenen fehlgeschlagenen Map; latest = letzte fehlgeschlagene Ausgabe')
    a=parser.parse_args(argv)
    if a.self_test:
        sys.path.insert(0,str(ROOT/'tests'));from selftest import run
        return 0 if run() else 1
    if a.recover:
        recover_failed_map(a.recover,a.compiler_path,a.no_download,a.quality)
        return 0
    data=json.loads(a.config.read_text(encoding='utf-8-sig')) if a.config else None
    mode=a.mode or (data.get('mode') if data else None)
    if mode is None: mode = 'race'
    if mode == '1': mode = 'race'
    if mode!='race':raise ValueError('Ungueltiger Modus')
    if data and data.get('expected_source_sha256') and data['expected_source_sha256']!=source_hash():raise ValueError('Rebuild gehoert zu einem anderen Quellcodestand. Originalversion verwenden; keine falsche Reproduzierbarkeit behaupten.')
    if data and data.get('entity_profile') is not None and mode=='race' and not a.entities:
        default_profile=json.loads((ROOT/'config/race_entities.json').read_text(encoding='utf-8'))
        if data['entity_profile']!=default_profile:raise ValueError('Abweichendes Entityprofil: Originalprofil mit --entities angeben.')
    build(mode,data['parameters'] if data else interactive(mode),a.output,a.source_only,a.compiler_path,a.no_download,a.entities,a.quality)
    return 0

if __name__=='__main__':
    try:sys.exit(cli())
    except KeyboardInterrupt:print('\nAbgebrochen. Vorhandene Ausgaben bleiben erhalten.',file=sys.stderr);sys.exit(130)
    except (ValueError,RuntimeError,OSError,KeyError) as e:print('\nFEHLER: '+str(e),file=sys.stderr);sys.exit(1)
