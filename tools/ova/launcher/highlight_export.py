# SPDX-License-Identifier: GPL-2.0-or-later
"""Render validated local highlights one at a time, independent of the live client."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time

PROFILES = ('current', 'competitive', 'balanced', 'visibility', 'normal', 'cinema')


def status(path, value):
    tmp = path.with_suffix('.pending')
    tmp.write_text(str(value), encoding='ascii')
    for attempt in range(12):
        try:
            tmp.replace(path)
            return
        except PermissionError:
            time.sleep(.025)
    raise OSError('Cannot publish export progress')


def render(root, work, profile, config, update):
    import msvcrt
    home = work/'openvamparena'
    mode = config.pop('ova_assetMode', 'oa')
    settings = dict(fs_basepath=root, fs_homepath=work, fs_homeconfigpath=work,
                    fs_homedatapath=work, fs_homestatepath=work, fs_game='openvamparena',
                    ova_assetSetupDone=1, ova_assetMode=mode, ova_launcherProvider=mode,
                    ova_namePromptDone=1, cl_ovaFirstRunWindow=0, in_mouse=0,
                    cl_renderer=config.pop('cl_renderer','vulkan'), net_enabled=0,
                    s_useOpenAL=0, s_initsound=1, r_fullscreen=0, r_mode=-1,
                    r_customwidth=config.pop('width','1280'),r_customheight=config.pop('height','720'),
                    com_maxfpsUnfocused=85,com_maxfpsMinimized=85,cl_aviFrameRate=60,
                    cl_ovaReplayCaptureHUD=1,cl_ovaFilmStyle=config.pop('style','1'), cl_autoRecordDemo=0, logfile=2)
    if mode=='ql':
        settings.update(fs_qlPath=config.pop('fs_qlPath'), ova_qlAppearanceInitialized=1,
                        ova_launcherQLReady=config.pop('ova_launcherQLReady','full') or 'full')
    if profile!='current':
        settings['ova_launcherQuality']='!'+profile
        # Never leak live graphics overrides or muted game volume into a preset.
        config={k:v for k,v in config.items() if not k.startswith(('r_', 's_'))}
        settings.update(s_volume='.8',s_musicvolume='0')
    else:
        # Use the current live values and skip first-run profile migration.
        config.update(ova_graphicsPreset='0',ova_graphicsSchema='3',
                      ova_lastBackend={'vulkan':'1','opengl2':'2','opengl1':'4'}.get(settings['cl_renderer'],'4'))
    with (home/'ova-profile.cfg').open('w',encoding='ascii') as out:
        for k,v in config.items():
            if (re.fullmatch(r'(?:r_|cg_|s_|ova_)[a-zA-Z0-9_]+', k)
                    and k not in settings and re.fullmatch(r'[a-zA-Z0-9. /_+-]{1,255}',v)):
                out.write(f'seta {k} "{v}"\n')
    exe = root/'bin/openvamparena.x64.exe'
    args = [exe]
    for key,value in settings.items():
        if '"' in str(value) or '\n' in str(value):
            raise ValueError('Invalid launch setting')
        args.extend(('+set',key,str(value)))
    args.extend(('+replay','clip'))
    si=subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow=subprocess.SW_HIDE
    reader,writer=os.pipe()
    try:
        handle=msvcrt.get_osfhandle(writer)
        os.set_handle_inheritable(handle,True)
        si.lpAttributeList={'handle_list':[handle]}
        env=dict(os.environ,OVA_LAUNCHER_PREVIEW='1',OVA_LAUNCHER_READY_HANDLE=str(handle),
                 OVA_EXPORT_CLIP='1',SDL_AUDIODRIVER='dummy')
        with subprocess.Popen(args,cwd=exe.parent,env=env,stdin=subprocess.DEVNULL,
                              stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,
                              startupinfo=si,creationflags=subprocess.CREATE_NO_WINDOW |
                              subprocess.BELOW_NORMAL_PRIORITY_CLASS) as child:
            try:
                deadline=time.monotonic()+180
                while child.poll() is None:
                    if time.monotonic()>deadline:
                        raise TimeoutError('Replay export timed out')
                    try:
                        update(min(98,int((home/'export-progress.txt').read_text('ascii'))))
                    except (OSError,ValueError):
                        pass
                    time.sleep(.25)
            finally:
                if child.poll() is None:
                    child.kill()
    finally:
        os.close(writer)
        os.close(reader)
    movie=home/'videos/highlight.mp4'
    if child.returncode or not movie.is_file() or movie.stat().st_size<512:
        log=home/'qconsole.log'
        if log.exists() and os.getenv('OVA_EXPORT_TEST_LOG'):
            shutil.copyfile(log,os.environ['OVA_EXPORT_TEST_LOG'])
        raise RuntimeError('Recording failed. Check FFmpeg and map availability.')
    return movie


def publish_movie(movie, final):
    """Stage on the destination volume and never replace a completed export."""
    if final.exists():
        raise FileExistsError(final.name)
    out = tempfile.NamedTemporaryFile(dir=final.parent, suffix='.partial', delete=False)
    partial = Path(out.name)
    try:
        with out, movie.open('rb') as src:
            shutil.copyfileobj(src, out, 1024 * 1024)
        if os.name == 'nt':
            partial.rename(final)
        else:
            os.link(partial, final)
    finally:
        partial.unlink(missing_ok=True)


def export(root, job):
    if not re.fullmatch(r'capture-[0-9]+-[0-9]+\.txt',job.name):
        raise ValueError('Unexpected capture descriptor')
    progress=job.with_suffix('.status')
    game=job.parent.parent
    if any(p.is_junction() or p.is_symlink() for p in job.parents):
        raise ValueError("An isolated local export directory is required")
    status(progress,0)
    lines=job.read_text(encoding='mbcs').splitlines()
    profile=lines.pop(0).lower()
    if profile not in PROFILES:
        raise ValueError('Unknown graphics profile')
    config=dict(row.split('=',1) for row in lines if '=' in row)
    clips=[(n,config.pop(str(n))) for n in (1,2,3) if str(n) in config]
    if not clips:
        raise ValueError('Empty selection')
    target=game/'videos/Highlights'
    target.mkdir(exist_ok=True,parents=True)
    previous=-1
    # Use only a private scratch tree outside the installation and profile.
    for index,(rank,path) in enumerate(clips):
        if not re.fullmatch(r'replays/(?:highlight|arena)-[0-9]+-[a-fA-F0-9]{12}\.ovareplay',path):
            raise ValueError('Invalid replay')
        source=game/path
        if source.is_symlink() or not 0<source.stat().st_size<=8388608:
            raise ValueError('Missing clip')
        def update(percent):
            nonlocal previous
            now=(index*100+percent)//len(clips)
            if now>previous:
                status(progress,now)
                previous=now
        with tempfile.TemporaryDirectory(prefix='ova-film-') as directory:
            work=Path(directory)
            replay=work/'openvamparena/replays/clip.ovareplay'
            replay.parent.mkdir(parents=True)
            shutil.copyfile(source,replay)
            # The installed game provides the built-in arenas. A downloaded
            # map lives exclusively in the player's profile. Stage only the
            # local map package matching the replay, never scripts or VMs.
            with replay.open('rb') as stream:
                header=stream.read(92)
            name=header[28:92].split(b'\0')[0].decode('ascii')
            if not re.fullmatch(r'[a-zA-Z0-9_-]{1,63}',name):
                raise ValueError('Invalid replay arena')
            package=game/('map_'+name+'.pk3')
            if package.is_file() and not package.is_symlink():
                import zipfile
                with zipfile.ZipFile(package) as archive:
                    members={m.lower() for m in archive.namelist()}
                if 'maps/'+name.lower()+'.bsp' in members and not any(
                        m.endswith(('.qvm','.dll','.cfg','.exe')) for m in members):
                    shutil.copyfile(package,replay.parent.parent/package.name)
            movie=render(root,work,profile,dict(config),update)
            # Do not overwrite a previous job even on another volume.
            final=target/f'{job.stem}-Highlight-{rank}.mp4'
            publish_movie(movie, final)
            update(100)


if __name__=='__main__':
    descriptor=Path(sys.argv[1])
    try:
        export(Path(__file__).resolve().parents[1],descriptor)
    except Exception as exc:
        status(descriptor.with_suffix('.status'),-1)
        raise SystemExit(str(exc)) from None
