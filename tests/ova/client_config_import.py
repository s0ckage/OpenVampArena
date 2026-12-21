#!/usr/bin/env python3
"""Actual-client configuration-import regression; uses only synthetic profiles.
Run under xvfb-run for a Linux desktop-less test host. No network joins.
"""
from argparse import ArgumentParser
import hashlib
import json
import os
from pathlib import Path
import subprocess

def run(binary,base,output,timeout=60):
    output.mkdir()
    results=[]
    for case in ("offer","accept","manual","none"):
        home=output/case;cfg=home/"openvamparena";cfg.mkdir(parents=True)
        legacy=home/"legacy"
        origin=legacy/("OpenArena/baseoa/q3config.cfg" if os.name=="nt" else ".openarena/baseoa/q3config.cfg")
        origin.parent.mkdir(parents=True)
        text='seta sensitivity "3.75"\nseta cg_fov "115"\nseta cl_mouseAccel "0.04"\nbind MOUSE3 "weapon 7"\nseta unsupported_example "1"\n'
        if case=="none":text='seta unsupported_example "1"\nbind X "quit; connect invalid"\n'
        origin.write_text(text,encoding="utf8");before=hashlib.sha256(origin.read_bytes()).hexdigest()
        if case=="manual":
            (cfg/"q3config.cfg").write_text('seta cl_ovaImportDecision "skipped"\nseta sensitivity "6.5"\n',
                                           encoding="utf8")
        script="wait 100\n"
        if case=="accept":script+="ova_importConfig accept\nwait 160\n"
        if case in ("manual","none"):script+="ova_importConfig menu\nwait 40\n"
        script+="ui_ova_inspect\nsensitivity\ncg_fov\ncl_mouseAccel\ncl_ovaImportAvailable\ncl_ovaImportDecision\ncl_ovaImportError\ncl_ovaImportResult\nbind MOUSE3\nquit\n"
        (cfg/"probe.cfg").write_text(script,encoding="ascii")
        values={"fs_basepath":str(base),"fs_homepath":str(home),"r_fullscreen":"0","r_mode":"-1","r_customwidth":"640","r_customheight":"480","cl_renderer":"opengl2","com_maxfps":"60","com_hunkMegs":"256","s_initsound":"0","logfile":"2","ova_titleIntroDone":"1","net_enabled":"0"}
        values.update(fs_qlPath=str(home/"ql"), fs_steampath=str(home/"steam"), ova_assetMode="oa",
                      ova_assetSetupDone="1", ova_namePromptDone="1", r_allowSoftwareGL="1")
        if os.name == "nt":
            # An invalid fs_qlPath falls back to Steam discovery. Keep the
            # user's installed libraries out of the synthetic profile test.
            values["fs_qlSteamRoot"] = str(home / "steam-isolated")
        args=[str(binary)]
        for key,value in values.items():args += ["+set",key,value]
        args += ["+exec","probe.cfg"]
        options={}
        if os.name=="nt":
            info=subprocess.STARTUPINFO();info.dwFlags|=subprocess.STARTF_USESHOWWINDOW;info.wShowWindow=subprocess.SW_HIDE;options["startupinfo"]=info
        timed_out=False
        with (home/"process.log").open("wb") as log:
            proc=subprocess.Popen(args,cwd=binary.parent,env={**os.environ,"APPDATA":str(legacy),"HOME":str(legacy),"LOCALAPPDATA":str(home/"local")},stdout=log,stderr=subprocess.STDOUT,**options)
            try:code=proc.wait(timeout=timeout)
            except subprocess.TimeoutExpired:
                timed_out=True
                proc.terminate()
                try:code=proc.wait(timeout=8)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    code=proc.wait()
        console=cfg/"qconsole.log"
        text=console.read_text(encoding="utf8",errors="replace") if console.is_file() else ""
        ok=not timed_out and code==0 and hashlib.sha256(origin.read_bytes()).hexdigest()==before and "ERROR:" not in text
        if case=="accept":ok=ok and 'is:"3.75' in text and 'is:"115' in text and '"MOUSE3" = "weapon 7"' in text and "settings/bindings imported" in text and 'is:"accepted' in text
        elif case=="none":ok=ok and "No compatible local QL or OVA configuration was found." in text and "name=OK" in text
        else:ok=ok and "name=IMPORT" in text and '\"cl_ovaImportAvailable\" is:\"OpenArena' in text and ('is:"6.5' if case=="manual" else 'is:"5') in text
        results.append({"case":case,"pass":bool(ok),"exit":code,"timed_out":timed_out,
                        "source_unchanged":hashlib.sha256(origin.read_bytes()).hexdigest()==before})
    (output/"RESULT.json").write_text(json.dumps(results,indent=2)+"\n",encoding="utf8")
    return all(row["pass"] for row in results)

if __name__=="__main__":
    p=ArgumentParser(description=__doc__)
    for name in ("binary","base","output"):p.add_argument(name,type=lambda x:Path(x).resolve())
    p.add_argument("--timeout",type=int,default=60,help="seconds allowed for each client run")
    a=p.parse_args()
    if a.timeout <= 0:p.error("--timeout must be positive")
    raise SystemExit(0 if run(a.binary,a.base,a.output,a.timeout) else 1)
