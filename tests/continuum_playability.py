#!/usr/bin/env python3
"""Native old-save witness and exact-candidate Linux playability transaction.

Only disposable runner profiles are touched. The old executable and all
candidate game code are unmodified. Capture copies a transient save written
by the historical game's own --play-test, which otherwise deletes its fixture.
"""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import zipfile

REPO=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(REPO))
from updater import scale_update as updater
from release_gate import inspect

def digest(path):
    h=hashlib.sha256()
    with open(path,'rb') as source:
        for b in iter(lambda:source.read(1024*1024),b''):
            h.update(b)
    return h.hexdigest()

def check(ok, message):
    if not ok:
        raise RuntimeError(message)

def unpack(zip_path, root, tag):
    inspect(zip_path,tag,'linux',verify_linux_binary=False,verify_crc=False)
    root.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(zip_path) as z:
        z.extractall(root)
    (root/'scale-frontier').chmod(0o755)

def profile(base):
    env=os.environ.copy()
    for key in ('SteamAppId','SteamGameId','SCALE_UPDATER_LAUNCHER','LD_PRELOAD'):
        env.pop(key,None)
    for name in ('data','config','state','cache','temp','home'):
        (base/name).mkdir(parents=True,exist_ok=True)
    env.update(XDG_DATA_HOME=str(base/'data'),XDG_CONFIG_HOME=str(base/'config'),
               XDG_STATE_HOME=str(base/'state'),XDG_CACHE_HOME=str(base/'cache'),
               TMPDIR=str(base/'temp'),HOME=str(base/'home'),
               SCALE_DISABLE_UPDATE_CHECKS='1',LIBGL_ALWAYS_SOFTWARE='1')
    return env

def native(exe,args,env,log,timeout=240):
    with log.open('w') as out:
        p=subprocess.run([str(exe),*args],cwd=exe.parent,env=env,stdout=out,
                         stderr=subprocess.STDOUT,timeout=timeout)
    check(p.returncode==0,f'Native game failed {args}: {p.returncode}; {log}')
    return log.read_text(errors='replace')

def native_state(path):
    lines=path.read_text().splitlines()
    check(lines[0]=='FRONTIER 7' and lines[-1]=='end','Not a complete native save')
    bag={}
    edits=[]
    tile=None
    seeds=[]
    for line in lines:
        key,*rest=line.split()
        if key=='bag':
            bag[int(rest[0])]=int(rest[1])
        elif key=='chunk':
            tile=tuple(rest)
        elif key=='edit':
            check(tile is not None,'Edit has no chunk')
            edits.append((tile,tuple(rest)))
        elif key=='seed':
            seeds.append(tuple(rest))
    check(bag and edits,'Native fixture must have inventory and edited terrain')
    return bag,Counter(edits),seeds

def capture(args):
    out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
    old=args.old.resolve();meta=json.loads(args.old_metadata.read_text())
    asset=next(x for x in meta['assets'] if x['name']=='Scale-v0.8.23-Linux-x64.zip')
    check(meta['tag_name']=='v0.8.23' and meta['prerelease'] and not meta['draft'],'Incorrect historical release')
    check(old.stat().st_size==asset['size'] and 'sha256:'+digest(old)==asset['digest'],'Historical archive digest mismatch')
    with tempfile.TemporaryDirectory(prefix='continuum-old-') as td:
        base=Path(td);root=base/'game';unpack(old,root,'v0.8.23')
        env=profile(base/'profile')
        exe=root/'scale-frontier'
        check(native(exe,['--version'],env,out/'historical-version.txt').strip()=='!Scale 0.8.23','Wrong historical native identity')
        so=base/'capture.so'
        subprocess.run(['cc','-Wall','-Wextra','-Werror','-shared','-fPIC',str(REPO/'tests/continuum_capture_native_save.c'),'-ldl','-o',str(so)],check=True)
        fixture=out/'world.save'
        env.update(LD_PRELOAD=str(so),CONTINUUM_CAPTURE_SCOPE=env['TMPDIR'],CONTINUUM_CAPTURE_FILE=str(fixture))
        # Preserve failure evidence separately: later unrelated play-test
        # assertions do not invalidate already generated, independently loaded
        # fixture bytes. Never claim the full old gameplay suite passed if not.
        with (out/'historical-play-test.log').open('w') as log:
            try:
                result=subprocess.run([str(exe),'--software','--play-test'],cwd=root,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=480)
                exit_code=result.returncode
            except subprocess.TimeoutExpired:
                exit_code='timeout'
        print('Historical play-test diagnostic tail:',(out/'historical-play-test.log').read_text(errors='replace')[-2500:],flush=True)
        check(fixture.is_file(),'Historical game never produced the required mined save')
        bag,edits,seeds=native_state(fixture)
        env.pop('LD_PRELOAD',None)
        before=digest(fixture)
        native(exe,['--software','--startup-test','--save',str(fixture),'--smoke',str(out/'historical-loaded.ppm')],env,out/'historical-load.log')
        check(digest(fixture)==before,'Read-only historical load changed source fixture')
        record={'tag':'v0.8.23','archive_sha256':digest(old),'executable_sha256':digest(exe),
                'fixture_sha256':before,'inventory_entries':len(bag),'edit_records':sum(edits.values()),
                'seeds':seeds,'historical_play_test_exit':exit_code}
        (out/'provenance.json').write_text(json.dumps(record,indent=2))
        print('Native old save witness:',json.dumps(record),flush=True)

def wait_for(predicate,seconds,process,message):
    deadline=time.monotonic()+seconds
    while time.monotonic()<deadline:
        check(process.poll() is None,f'Game exited early: {process.returncode} ({message})')
        value=predicate()
        if value:
            return value
        time.sleep(.25)
    raise RuntimeError(message)

def window_for(p):
    def find():
        result=subprocess.run(['xdotool','search','--onlyvisible','--pid',str(p.pid)],
                              capture_output=True,text=True)
        return result.stdout.split()[0] if result.returncode==0 and result.stdout.split() else None
    return wait_for(find,90,p,'No visible game window')

def screenshot(window,path):
    # SDL maps the window before the scene has finished building its first
    # mesh. Wait for a genuinely rendered, nonblank image rather than treating
    # the initial window's black framebuffer as a failed game.
    deadline=time.monotonic()+90
    while time.monotonic()<deadline:
        result=subprocess.run(['import','-window',window,str(path)],capture_output=True,timeout=15)
        if result.returncode==0 and path.is_file() and path.stat().st_size>1000:
            colors=subprocess.run(['identify','-format','%k',str(path)],capture_output=True,text=True,timeout=15)
            if colors.returncode==0 and colors.stdout.isdigit() and int(colors.stdout)>64:
                return
        time.sleep(.5)
    raise RuntimeError('No nonblank rendered frame before screenshot deadline')

def close_game(p,window):
    subprocess.run(['wmctrl','-ic',hex(int(window))],check=True,timeout=15)
    check(p.wait(timeout=90)==0,'Game did not close normally')

def visible_game(exe,args,env,log,action):
    with log.open('w') as out:
        p=subprocess.Popen([str(exe),'--windowed','--software',*args],
                           cwd=exe.parent,env=env,stdout=out,stderr=subprocess.STDOUT)
        try:
            window=window_for(p)
            subprocess.run(['xdotool','windowactivate','--sync',window],check=True,timeout=30)
            action(p,window)
            close_game(p,window)
        finally:
            if p.poll() is None:
                p.terminate()
                try:p.wait(timeout=10)
                except subprocess.TimeoutExpired:p.kill();p.wait()

def assert_state(original,loaded):
    old_bag,old_edits,old_seeds=native_state(original)
    new_bag,new_edits,new_seeds=native_state(loaded)
    check(all(new_bag.get(k)==v for k,v in old_bag.items()),'Historical inventory changed after actual native load/save')
    check(not (old_edits-new_edits),'Historical terrain edits missing after native load/save')
    check(old_seeds==new_seeds,'Historical seed changed')

def candidate(args):
    out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
    old=args.old.resolve();new=args.new.resolve()
    fixture=args.fixture.resolve();provenance=json.loads((fixture.parent/'provenance.json').read_text())
    check(digest(fixture)==provenance['fixture_sha256'],'Captured old save provenance changed')
    check(digest(old)==provenance['archive_sha256'],'Wrong old package for native fixture')
    inspect(new,'v0.8.24','linux',verify_linux_binary=False,verify_crc=True)
    with tempfile.TemporaryDirectory(prefix='continuum-migration-') as td:
        base=Path(td);root=base/'game';unpack(old,root,'v0.8.23')
        env=profile(base/'profile')
        os.environ.update({k:v for k,v in env.items() if k.startswith('XDG_') or k in ('HOME','SCALE_DISABLE_UPDATE_CHECKS')})
        save=Path(env['XDG_DATA_HOME'])/'scale-frontier/campaigns/0.6.0/worlds/1/world.save'
        save.parent.mkdir(parents=True)
        shutil.copy2(fixture,save)
        (save.parent/'name.txt').write_text('Historical native witness\n')
        initial=digest(save)
        settings=Path(env['XDG_DATA_HOME'])/'scale-frontier/graphics.txt'
        settings.write_text('SCALE_GRAPHICS 1\n100 0 0 2 2 2 2 2 1 3 0 2\n')
        settings_hash=digest(settings)
        asset={'name':'Scale-v0.8.24-Linux-x64.zip','size':new.stat().st_size,
               'state':'uploaded','digest':'sha256:'+digest(new),
               'browser_download_url':'https://github.com/Reblebro/-Scale/releases/download/v0.8.24/Scale-v0.8.24-Linux-x64.zip'}
        metadata={'tag_name':'v0.8.24','draft':False,'prerelease':True,'assets':[asset]}
        manifest=root/'scale-update.json';info=json.loads(manifest.read_text())
        info['channel']='stable';manifest.write_text(json.dumps(info))
        def fetch(wanted,dest):
            check(wanted==asset,'Wrong candidate asset selected')
            shutil.copyfile(new,dest)
            check(digest(dest)==asset['digest'][7:],'Downloaded candidate hash mismatch')
        check(updater.update(root,'linux',get=lambda:metadata,fetch=fetch,force=True)=='no-compatible-asset','Stable consumed preview')
        info['channel']='preview';manifest.write_text(json.dumps(info))
        check(updater.update(root,'linux',get=lambda:[metadata],fetch=fetch,force=True)=='staged v0.8.24','Candidate failed staging')
        check(digest(save)==initial and digest(settings)==settings_hash,'Staging modified real save or graphics')
        check(updater.activate_pending(root,'linux')=='activated v0.8.24','Candidate activation failed')
        active,version=updater.installed(root,'linux')
        check(version==(0,8,24),'Wrong activated executable')
        exe=active/'scale-frontier'
        check(native(exe,['--version'],env,out/'candidate-version.txt').strip()=='!Scale 0.8.24','Wrong actual native candidate')
        backup=Path(env['XDG_DATA_HOME'])/'scale-frontier-update-backups/v0.8.24/campaigns/0.6.0/worlds/1/world.save'
        check(digest(backup)==initial,'Backup differs from real native save')
        native(exe,['--software','--startup-test','--save',str(save),'--smoke',str(out/'candidate-loaded.ppm')],env,out/'candidate-load.log')
        check(digest(save)==initial,'Read-only candidate startup changed save')
        check(updater.rollback_failed_launch(root,'linux','v0.8.24')=='rolled-back v0.8.24','Rollback failed')
        check(digest(save)==initial and digest(settings)==settings_hash,'Rollback modified player data')
        native(root/'scale-frontier',['--software','--startup-test','--save',str(save),'--smoke',str(out/'rollback-loaded.ppm')],env,out/'rollback-load.log')
        check(updater.update(root,'linux',get=lambda:[metadata],fetch=fetch,force=True)=='blocked-release','Quarantine failed')
        # Clear isolated test quarantine only, then retry the same verified asset.
        (root/'.scale-updates/blocked.txt').unlink()
        check(updater.update(root,'linux',get=lambda:[metadata],fetch=fetch,force=True)=='staged v0.8.24','Retry staging failed')
        check(updater.activate_pending(root,'linux')=='activated v0.8.24','Retry activation failed')
        # Real window: let the actual candidate read and write the historical
        # world. Compare native decoded records after the game's own save.
        stamp=save.stat().st_mtime_ns
        def loaded(p,window):
            wait_for(lambda:save.stat().st_mtime_ns>stamp,180,p,'No actual game autosave')
            screenshot(window,out/'candidate-visible-world.png')
        visible_game(exe,['--save',str(save)],env,out/'candidate-visible.log',loaded)
        assert_state(fixture,save)
        print('PASS: actual candidate load and autosave preserve historical inventory, edited terrain and seed',flush=True)
        check(updater.confirm_healthy_launch(root,'linux','v0.8.24')=='confirmed v0.8.24','Healthy confirmation failed')
        # Separate truly clean player profile. Drive real picker input and
        # require native metadata + save, not merely a mock UI screenshot.
        clean=profile(base/'fresh')
        def create(p,window):
            profile_dir=Path(clean['XDG_DATA_HOME'])/'scale-frontier'
            check(not list(profile_dir.rglob('world.save')),'Fresh profile started with a player world')
            screenshot(window,out/'fresh-picker.png')
            check(not list(profile_dir.rglob('world.save')),'Rendered fresh picker unexpectedly contains a saved world')
            subprocess.run(['xdotool','key','n'],check=True)
            time.sleep(.5)
            subprocess.run(['xdotool','type','Continuum QA'],check=True)
            subprocess.run(['xdotool','key','Tab'],check=True)
            subprocess.run(['xdotool','type','62108432'],check=True)
            subprocess.run(['xdotool','key','Return'],check=True)
            def created():
                files=list(profile_dir.rglob('world.save'))
                return files[0] if len(files)==1 else None
            created_save=wait_for(created,180,p,'Picker did not create a real game save')
            check((created_save.parent/'name.txt').read_text().strip()=='Continuum QA','World name not saved')
            check((created_save.parent/'seed.txt').read_text().strip()=='62108432','World seed not saved')
            screenshot(window,out/'fresh-created-world.png')
        visible_game(exe,[],clean,out/'fresh-picker.log',create)
        record={'source_commit':args.source,'candidate_archive_sha256':digest(new),'candidate_executable_sha256':digest(exe),
                'old_fixture_sha256':initial,'migrated_save_sha256':digest(save),'old_inventory_entries':provenance['inventory_entries'],
                'old_edit_records':provenance['edit_records'],'actual_candidate_load_save':True,'rollback_load':True,
                'fresh_picker_created_world':True,'renderer':'Mesa software OpenGL; automated X11 input'}
        (out/'migration-result.json').write_text(json.dumps(record,indent=2))
        print('PASS:',json.dumps(record),flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('mode',choices=['capture','candidate'])
    p.add_argument('--old',type=Path,required=True)
    p.add_argument('--old-metadata',type=Path)
    p.add_argument('--new',type=Path)
    p.add_argument('--fixture',type=Path)
    p.add_argument('--source')
    p.add_argument('--output',type=Path,required=True)
    a=p.parse_args()
    (capture if a.mode=='capture' else candidate)(a)
