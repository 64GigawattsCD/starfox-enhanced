"""Offline shared-fleet scenario editor. No assets are needed until compilation."""
import argparse
import copy
import json
import os
import subprocess
from pathlib import Path
from interception_project import example,validate,encode,pressure_report,SHIP_CLASSES
from project import require
from arena_boss import pulse_sentry,patrol_sentry,shield_sentry

PRESETS={'Default':None,'Pulse':pulse_sentry,'Patrol':patrol_sentry,'Shield':shield_sentry}

def launch_preview(executable,bundle,pack,hidden=True,gpu=False):
    executable,bundle,pack=(Path(p).resolve() for p in (executable,bundle,pack))
    for path in (executable,bundle,pack):require(path.is_file(),'preview','missing input: '+str(path))
    outputs={key:pack.with_suffix(suffix) for key,suffix in
             [('log','.preview.log'),('capture','.preview.bmp'),('save','.preview.sfe')]}
    for path in outputs.values():require(not path.exists(),'preview','choose a fresh pack path; output exists: '+str(path))
    env=os.environ.copy()
    for key in list(env):
        if key.startswith(('STARFOX_TEST_','STARFOX_CAPTURE_')):del env[key]
    env.update(SDL_AUDIO_DRIVER='dummy',SDL_AUDIODRIVER='dummy')
    command=[str(executable),'--interception',str(bundle),'--scenario',str(pack),
             '--save',str(outputs['save']),'--capture',str(outputs['capture'])]
    if gpu:command.append('--auto-gpu')
    if hidden:
        command.extend(['--hidden','--ticks','200'])
        for driver in ('HIDAPI','XINPUT','RAWINPUT','WGI','DINPUT','GAMEINPUT'):env['SDL_JOYSTICK_'+driver]='0'
    with outputs['log'].open('x',encoding='utf-8') as log:
        process=subprocess.Popen(command,cwd=executable.parent,env=env,stdout=log,stderr=subprocess.STDOUT,
                                 creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
    return process,outputs

class Document:
    def __init__(self,source):
        self.source=copy.deepcopy(validate(source));self.saved=copy.deepcopy(self.source)
        self.undo_stack=[];self.redo_stack=[]
    @property
    def dirty(self):return self.source!=self.saved
    def edit(self,action):
        candidate=copy.deepcopy(self.source);action(candidate);validate(candidate)
        if candidate==self.source:return
        self.undo_stack.append(self.source);self.undo_stack=self.undo_stack[-64:]
        self.source=candidate;self.redo_stack.clear()
    def undo(self):
        if self.undo_stack:self.redo_stack.append(self.source);self.source=self.undo_stack.pop()
    def redo(self):
        if self.redo_stack:self.undo_stack.append(self.source);self.source=self.redo_stack.pop()
    def threat(self,old_id,value):
        def action(source):
            index=next(i for i,t in enumerate(source['threats']) if t['id']==old_id)
            source['threats'][index]=copy.deepcopy(value)
        self.edit(action)
    def encounter(self,old_id,new_id,preset):
        require(preset in PRESETS or preset=='Custom','preset','unknown encounter preset')
        def action(source):
            mission=next(m for m in source['missions'] if m['id']==old_id);mission['id']=new_id
            if preset!='Custom':
                factory=PRESETS[preset]
                if factory:mission['boss_program']=factory()
                else:mission.pop('boss_program',None)
            for threat in source['threats']:
                if threat['mission']==old_id:threat['mission']=new_id
        self.edit(action)
    def save(self,path):
        path=Path(path);encoded=json.dumps(self.source,indent=2,ensure_ascii=False)+'\n'
        # Stage in the same directory so a failed write never truncates the project.
        staged=path.with_name(path.name+'.saving')
        require(not staged.exists(),'save','an unfinished .saving file exists; choose another path')
        with staged.open('x',encoding='utf-8') as stream:stream.write(encoded)
        staged.replace(path);self.saved=copy.deepcopy(self.source)


def preset_name(mission):
    program=mission.get('boss_program')
    for name,factory in PRESETS.items():
        if program==(factory() if factory else None):return name
    return 'Custom'


class EncounterDialogHost:
    """Adapt shared typed arena forms to atomic scenario document edits."""
    encounter_commit_hint='Store commits this encounter change with Undo support.'
    encounter_stored_message='Encounter updated. Undo restores the previous definition.'
    def __init__(self,editor,identity):
        import tkinter as tk
        self.tk=tk;self.editor=editor;self.window=editor.window;self.loaded=identity
        self.message=editor.status;self.draft=self
    def dirty(self):return False
    def restore_grab(self):pass
    def mission(self,identity):
        mission=next(m for m in self.editor.doc.source['missions'] if m['id']==identity)
        return dict(copy.deepcopy(mission),kind='arena-sentry')
    def change(self,identity,key,value):
        def action(source):
            mission=next(m for m in source['missions'] if m['id']==identity)
            if value is None:mission.pop(key,None)
            else:mission[key]=copy.deepcopy(value)
        self.editor.doc.edit(action);self.editor.refresh()
    def set_terrain(self,identity,heights):self.change(identity,'terrain',heights)
    def set_interior(self,identity,solids):self.change(identity,'interior',solids)
    def set_boss_program(self,identity,program):self.change(identity,'boss_program',program)


class Editor:
    def __init__(self,window,path=None):
        import tkinter as tk
        from tkinter import ttk
        self.window=window;self.path=None;self.doc=Document(example());self.baselines={};self.loaded_ids={}
        self.window.title('Interception scenario editor');self.window.geometry('1000x740')
        self.window.protocol('WM_DELETE_WINDOW',self.close)
        bar=ttk.Frame(window,padding=6);bar.pack(fill='x')
        self.preview_process=None
        for label,action in [('New',self.new),('Open',self.open),('Save',self.save),('Save as',lambda:self.save(True)),('Compile',self.compile),('Preview',self.preview),('Undo',self.undo),('Redo',self.redo),('Reset forms',self.reset_forms)]:
            ttk.Button(bar,text=label,command=lambda f=action:self.safe(f)).pack(side='left',padx=2)
        self.preview_hidden=tk.BooleanVar(value=True)
        ttk.Checkbutton(bar,text='Hidden preview',variable=self.preview_hidden).pack(side='left')
        self.preview_gpu=tk.BooleanVar(value=False)
        self.status=tk.StringVar();ttk.Label(window,textvariable=self.status,padding=6).pack(side='bottom',fill='x')
        notebook=ttk.Notebook(window);notebook.pack(fill='both',expand=True,padx=8,pady=8)
        settings=ttk.Frame(notebook,padding=10);threats=ttk.Frame(notebook,padding=10);missions=ttk.Frame(notebook,padding=10);crew=ttk.Frame(notebook,padding=10)
        for frame,label in [(settings,'Scenario'),(threats,'Threat schedule'),(missions,'Encounters'),(crew,'Crew')]:notebook.add(frame,text=label)
        self.crew_fields=self.form(crew,['enabled','p1_name','p2_name','p1_reserve','p2_reserve','p1_reserve_ship','p2_reserve_ship'],{'enabled':('disabled','enabled'),'p1_reserve_ship':SHIP_CLASSES,'p2_reserve_ship':SHIP_CLASSES})
        ttk.Label(crew,text='Each player owns an active pilot and one reserve. V/F or transform swaps them on the map.\nInitial classes come from Scenario; encounter health and life rules still apply.\nNames must be unique, uppercase, and at most 12 characters.').pack(anchor='w',pady=8)
        ttk.Button(crew,text='Apply all form edits',command=lambda:self.safe(self.apply_all)).pack(anchor='w')
        self.settings=self.form(settings,['id','title','revision','home_x','home_y','fleet_x','fleet_y','home_health','fleet_speed','contact_radius','p1_ship','p2_ship','lock_on'],{'p1_ship':SHIP_CLASSES,'p2_ship':SHIP_CLASSES,'lock_on':('disabled','enabled')})
        ttk.Button(settings,text='Apply all form edits',command=lambda:self.safe(self.apply_settings)).pack(anchor='w',pady=8)
        ttk.Button(settings,text='Pressure and boss estimates',command=lambda:self.safe(self.report)).pack(anchor='w')
        ttk.Button(settings,text='Generate boss variant',command=lambda:self.safe(self.generate_variant)).pack(anchor='w')
        ttk.Checkbutton(settings,text='Use GPU for previews when available',variable=self.preview_gpu).pack(anchor='w',pady=4)
        ttk.Label(settings,text='Two players share one fleet. Launch times are fixed ticks (20 per second).\nOther threats keep moving during a boss fight. Home health reaching zero ends the scenario.').pack(anchor='w')
        self.map=tk.Canvas(settings,width=380,height=220,background='#101a27',highlightthickness=0);self.map.pack(side='right',fill='both',expand=True)
        self.threat_list=ttk.Treeview(threats,columns=('mission','launch','speed','damage'),height=9,selectmode='browse')
        self.threat_list.heading('#0',text='Threat');self.threat_list.column('#0',width=100)
        for key in ('mission','launch','speed','damage'):self.threat_list.heading(key,text=key.title());self.threat_list.column(key,width=130)
        self.threat_list.pack(fill='x');self.threat_list.bind('<<TreeviewSelect>>',self.choose_threat)
        self.threat_fields=self.form(threats,['id','mission','x','y','launch_tick','speed','damage'],{'mission':[]})
        self.buttons(threats,[('Apply all form edits',self.apply_threat),('Add threat',self.add_threat),('Remove threat',self.remove_threat)])
        self.mission_list=ttk.Treeview(missions,columns=('preset','terrain','interior'),height=9,selectmode='browse')
        self.mission_list.heading('#0',text='Encounter');self.mission_list.column('#0',width=180)
        for key in ('preset','terrain','interior'):self.mission_list.heading(key,text=key.title());self.mission_list.column(key,width=140)
        self.mission_list.pack(fill='x');self.mission_list.bind('<<TreeviewSelect>>',self.choose_mission)
        self.mission_fields=self.form(missions,['id','preset'],{'preset':list(PRESETS)+['Custom']})
        self.buttons(missions,[('Apply all form edits',self.apply_mission),('Add encounter',self.add_mission),('Remove encounter',self.remove_mission)])
        self.buttons(missions,[('Terrain',lambda:self.edit_encounter('terrain')),('Interior',lambda:self.edit_encounter('interior')),('Boss phases and weak points',lambda:self.edit_encounter('boss'))])
        ttk.Label(missions,text='Renaming updates every threat reference. Preset changes preserve terrain and interiors.\nCustom preserves the current authored boss program. Typed forms edit terrain, interior solids, phases, patrol and weak points.').pack(anchor='w',pady=10)
        self.window.bind('<Control-s>',lambda e:self.safe(self.save))
        if path:self.open_path(path)
        else:self.refresh()
    def form(self,parent,names,choices=None):
        import tkinter as tk
        from tkinter import ttk
        panel=ttk.Frame(parent);panel.pack(anchor='w',fill='x',pady=6);result={}
        for i,name in enumerate(names):
            row,col=divmod(i,2);ttk.Label(panel,text=name.replace('_',' ').title()).grid(row=row,column=col*2,sticky='w',padx=4,pady=3)
            variable=tk.StringVar()
            widget=ttk.Combobox(panel,textvariable=variable,values=choices[name],state='readonly') if choices and name in choices else ttk.Entry(panel,textvariable=variable,width=30)
            widget.grid(row=row,column=col*2+1,sticky='ew',padx=4);result[name]=(variable,widget)
        return result
    @property
    def pending(self):
        return any(self.values(getattr(self,key))!=value for key,value in self.baselines.items())
    def allow_selection(self,key,identity):
        from tkinter import messagebox
        if self.loaded_ids.get(key)==identity:return False
        fields=getattr(self,key)
        if key in self.baselines and self.values(fields)!=self.baselines[key]:
            if not messagebox.askokcancel('Unapplied form','Discard the unapplied edits in this form?',parent=self.window):
                tree=self.threat_list if key=='threat_fields' else self.mission_list
                tree.selection_set(self.loaded_ids[key]);return False
        self.loaded_ids[key]=identity;return True
    def buttons(self,parent,items):
        from tkinter import ttk
        bar=ttk.Frame(parent);bar.pack(fill='x',pady=8)
        for label,action in items:ttk.Button(bar,text=label,command=lambda f=action:self.safe(f)).pack(side='left',padx=3)
    @staticmethod
    def values(fields):return {name:pair[0].get() for name,pair in fields.items()}
    @staticmethod
    def fill(fields,values):
        for name,value in values.items():fields[name][0].set(str(value))
    def safe(self,action):
        from tkinter import messagebox
        try:action()
        except (OSError,ValueError,StopIteration) as error:messagebox.showerror('Interception editor',str(error),parent=self.window)
    def discard_ok(self):
        from tkinter import messagebox
        return (not self.doc.dirty and not self.pending and self.path is not None) or messagebox.askokcancel('Unsaved changes','Discard unsaved or unapplied scenario edits?',parent=self.window)
    def close(self):
        if self.discard_ok():self.window.destroy()
    def new(self):
        if self.discard_ok():self.doc=Document(example());self.path=None;self.refresh()
    def open(self):
        from tkinter import filedialog
        if not self.discard_ok():return
        path=filedialog.askopenfilename(parent=self.window,filetypes=[('Scenario JSON','*.json')])
        if path:self.open_path(path)
    def open_path(self,path):
        path=Path(path);require(path.stat().st_size<=1024*1024,'source','exceeds 1 MiB')
        document=Document(json.loads(path.read_text(encoding='utf-8')))
        self.doc=document;self.path=path;self.refresh()
    def save(self,save_as=False):
        from tkinter import filedialog
        require(not self.pending,'save','apply the edited form before saving')
        path=self.path if not save_as else None
        if path is None:
            chosen=filedialog.asksaveasfilename(parent=self.window,defaultextension='.json',filetypes=[('Scenario JSON','*.json')])
            if not chosen:return
            path=Path(chosen)
        self.doc.save(path);self.path=path;self.refresh()
    def compile(self):
        from tkinter import filedialog
        from native import read_bundle
        require(not self.pending,'compile','apply the edited form before compiling')
        bundle=filedialog.askopenfilename(parent=self.window,title='Your existing asset companion',filetypes=[('Asset companion','*.BIN')])
        if not bundle:return
        output=filedialog.asksaveasfilename(parent=self.window,title='New interception pack',defaultextension='.sfei',filetypes=[('Interception pack','*.sfei')])
        if not output:return
        require(not Path(output).exists(),'output','choose a fresh pack path')
        image,symbols,manifest=read_bundle(Path(bundle),'ex');packed=encode(self.doc.source,image,manifest,symbols)
        with Path(output).open('xb') as stream:stream.write(packed)
        self.status.set('Compiled '+str(len(packed))+' bytes to '+output)
        return Path(output),Path(bundle)
    def preview(self):
        from tkinter import filedialog
        require(not self.pending,'preview','apply the edited form before previewing')
        require(self.preview_process is None or self.preview_process.poll() is not None,'preview','a preview is already running')
        executable=filedialog.askopenfilename(parent=self.window,title='Select source-built starfox_pc executable')
        if not executable:return
        require(Path(executable).is_file(),'preview','executable does not exist')
        compiled=self.compile()
        if not compiled:return
        pack,bundle=compiled
        self.preview_process,outputs=launch_preview(executable,bundle,pack,self.preview_hidden.get(),self.preview_gpu.get())
        process=self.preview_process
        self.status.set('Silent preview running. '+('Hidden: 10 seconds of simulation, no pilot input. ' if self.preview_hidden.get() else 'Use game controls; Escape exits. ')+'Log: '+str(outputs['log']))
        def finished():
            if self.preview_process is not process:return
            code=process.poll()
            if code is None:self.window.after(200,finished);return
            self.status.set(('Preview finished. ' if code==0 else 'Preview failed (exit '+str(code)+'). ')+'Log: '+str(outputs['log']))
        self.window.after(200,finished)
    def reset_forms(self):
        from tkinter import messagebox
        if not self.pending or messagebox.askokcancel('Unapplied forms','Discard unapplied form edits?',parent=self.window):self.refresh()
    def report(self):
        import tkinter as tk
        from tkinter.scrolledtext import ScrolledText
        require(not self.pending,'report','apply or reset forms first')
        result=pressure_report(self.doc.source)
        dialog=tk.Toplevel(self.window);dialog.title('Scenario pressure and boss estimates');dialog.geometry('760x560')
        text=ScrolledText(dialog,wrap='word');text.pack(fill='both',expand=True)
        text.insert('1.0',json.dumps(result,indent=2));text.configure(state='disabled')
        return dialog,result
    def generate_variant(self):
        import tkinter as tk
        from tkinter import ttk,filedialog
        from interception_variation import generate,save_variant
        require(not self.pending,'generate','apply or reset forms first')
        source=copy.deepcopy(self.doc.source)
        dialog=tk.Toplevel(self.window);dialog.title('Generate scenario boss variant')
        fields=self.form(dialog,['id','seed','max_cost'])
        self.fill(fields,dict(id=source['id'][:48]+'-variant',seed=0,max_cost=len(source['threats'])*3))
        patrol=tk.BooleanVar(value=False);shields=tk.BooleanVar(value=False)
        ttk.Checkbutton(dialog,text='Include patrol sentry (cost 5)',variable=patrol).pack(anchor='w')
        ttk.Checkbutton(dialog,text='Include shield sentry (cost 6)',variable=shields).pack(anchor='w')
        ttk.Label(dialog,text='Default (1) and Pulse (3) are always available. Every scheduled threat counts.\nReplaces bosses on referenced encounters; preserves schedule, geometry and fleet.\nWrites a new scenario and generation report. The source stays open and unchanged.').pack(padx=10,pady=10)
        def create():
            values=self.values(fields)
            result,report=generate(source,values['id'],int(values['seed']),int(values['max_cost']),patrol.get(),shields.get())
            output=filedialog.asksaveasfilename(parent=dialog,title='New generated scenario',defaultextension='.json',filetypes=[('Scenario JSON','*.json')])
            if not output:return
            receipt=save_variant(Path(output),result,report)
            self.status.set(f'Generated boss budget {report["budget"]["used"]}/{report["budget"]["maximum"]}. Report: {receipt}')
            dialog.destroy()
            return result,report
        ttk.Button(dialog,text='Generate and save',command=lambda:self.safe(create)).pack(pady=6)
        return dialog,fields,patrol,shields,create
    def undo(self):
        require(not self.pending,'undo','apply or reset forms first');self.doc.undo();self.refresh()
    def redo(self):
        require(not self.pending,'redo','apply or reset forms first');self.doc.redo();self.refresh()
    def refresh(self):
        source=self.doc.source;self.baselines={};self.loaded_ids={}
        values={key:source[key] for key in ('id','title','revision','home_health','fleet_speed','contact_radius')}
        classes=source.get('ship_classes',['balanced','balanced']);values.update(p1_ship=classes[0],p2_ship=classes[1])
        values['lock_on']='enabled' if source.get('lock_on',False) else 'disabled'
        crew=source.get('crew',dict(pilots=['FOX','FALCO'],reserves=[dict(name='PEPPY',ship='sentinel'),dict(name='SLIPPY',ship='balanced')]))
        self.fill(self.crew_fields,dict(enabled='enabled' if 'crew' in source else 'disabled',p1_name=crew['pilots'][0],p2_name=crew['pilots'][1],p1_reserve=crew['reserves'][0]['name'],p2_reserve=crew['reserves'][1]['name'],p1_reserve_ship=crew['reserves'][0]['ship'],p2_reserve_ship=crew['reserves'][1]['ship']))
        self.baselines['crew_fields']=self.values(self.crew_fields)
        values.update(home_x=source['home'][0],home_y=source['home'][1],fleet_x=source['fleet_start'][0],fleet_y=source['fleet_start'][1]);self.fill(self.settings,values);self.baselines['settings']=self.values(self.settings)
        old=self.threat_list.selection();self.threat_list.delete(*self.threat_list.get_children())
        for t in source['threats']:self.threat_list.insert('', 'end',iid=str(t['id']),text=t['id'],values=(t['mission'],t['launch_tick'],t['speed'],t['damage']))
        self.threat_fields['mission'][1]['values']=[m['id'] for m in source['missions']]
        self.threat_list.selection_set(old[0] if old and self.threat_list.exists(old[0]) else self.threat_list.get_children()[0]);self.choose_threat()
        old=self.mission_list.selection();self.mission_list.delete(*self.mission_list.get_children())
        for m in source['missions']:self.mission_list.insert('','end',iid=m['id'],text=m['id'],values=(preset_name(m),'Authored' if any(m.get('terrain',[])) else 'Flat',len(m.get('interior',[]))))
        self.mission_list.selection_set(old[0] if old and self.mission_list.exists(old[0]) else self.mission_list.get_children()[0]);self.choose_mission()
        self.draw_map();self.status.set(('Modified - ' if self.doc.dirty else '')+str(self.path or 'New unsaved scenario'))
    def choose_threat(self,event=None):
        selected=self.threat_list.selection()
        if not selected or not self.allow_selection('threat_fields',selected[0]):return
        t=next(t for t in self.doc.source['threats'] if str(t['id'])==selected[0]);self.fill(self.threat_fields,dict(id=t['id'],mission=t['mission'],x=t['start'][0],y=t['start'][1],launch_tick=t['launch_tick'],speed=t['speed'],damage=t['damage']))
        self.baselines['threat_fields']=self.values(self.threat_fields)
    def choose_mission(self,event=None):
        selected=self.mission_list.selection()
        if not selected or not self.allow_selection('mission_fields',selected[0]):return
        m=next(m for m in self.doc.source['missions'] if m['id']==selected[0]);self.fill(self.mission_fields,dict(id=m['id'],preset=preset_name(m)));self.baselines['mission_fields']=self.values(self.mission_fields)
    def apply_settings(self):self.apply_all()
    def apply_threat(self):self.apply_all()
    def apply_mission(self):self.apply_all()
    def apply_all(self):
        v=self.values(self.settings);updated={key:v[key] for key in ('id','title')}
        updated.update({key:int(v[key]) for key in ('revision','home_health','fleet_speed','contact_radius')})
        updated.update(home=[int(v['home_x']),int(v['home_y'])],fleet_start=[int(v['fleet_x']),int(v['fleet_y'])])
        classes=[v['p1_ship'],v['p2_ship']]
        require(v['lock_on'] in ('disabled','enabled'),'lock_on','select disabled or enabled')
        crew=self.values(self.crew_fields);require(crew['enabled'] in ('disabled','enabled'),'crew','select disabled or enabled')
        t=self.values(self.threat_fields);threat={k:int(t[k]) for k in ('id','launch_tick','speed','damage')}
        threat.update(mission=t['mission'],start=[int(t['x']),int(t['y'])])
        m=self.values(self.mission_fields);old_threat=int(self.threat_list.selection()[0]);old_mission=self.mission_list.selection()[0]
        def action(source):
            source.update(updated)
            if v['lock_on']=='enabled':source['lock_on']=True
            else:source.pop('lock_on',None)
            if crew['enabled']=='enabled':source['crew']=dict(pilots=[crew['p1_name'],crew['p2_name']],reserves=[dict(name=crew['p1_reserve'],ship=crew['p1_reserve_ship']),dict(name=crew['p2_reserve'],ship=crew['p2_reserve_ship'])])
            else:source.pop('crew',None)
            if classes==['balanced','balanced']:source.pop('ship_classes',None)
            else:source['ship_classes']=classes
            source['threats'][next(i for i,t in enumerate(source['threats']) if t['id']==old_threat)]=threat
            mission=next(m for m in source['missions'] if m['id']==old_mission);mission['id']=m['id']
            if m['preset']!='Custom':
                factory=PRESETS[m['preset']]
                if factory:mission['boss_program']=factory()
                else:mission.pop('boss_program',None)
            for entry in source['threats']:
                if entry['mission']==old_mission:entry['mission']=m['id']
        self.doc.edit(action);self.refresh()
    def add_threat(self):
        require(not self.pending,'edit','apply or reset forms first')
        used={t['id'] for t in self.doc.source['threats']};identity=next(i for i in range(1,65536) if i not in used)
        home=self.doc.source['home'];start=[home[0]+1 if home[0]<4096 else home[0]-1,home[1]]
        self.doc.edit(lambda s:s['threats'].append(dict(id=identity,mission=s['missions'][0]['id'],start=start,launch_tick=0,speed=1,damage=10)));self.refresh();self.threat_list.selection_set(str(identity));self.choose_threat()
    def remove_threat(self):
        require(not self.pending,'edit','apply or reset forms first')
        selected=self.threat_list.selection()
        if selected:self.doc.edit(lambda s:s.update(threats=[t for t in s['threats'] if str(t['id'])!=selected[0]]));self.refresh()
    def add_mission(self):
        require(not self.pending,'edit','apply or reset forms first')
        used={m['id'] for m in self.doc.source['missions']};identity=next('encounter-'+str(i) for i in range(1,66) if 'encounter-'+str(i) not in used)
        self.doc.edit(lambda s:s['missions'].append(dict(id=identity)));self.refresh();self.mission_list.selection_set(identity);self.choose_mission()
    def remove_mission(self):
        require(not self.pending,'edit','apply or reset forms first')
        selected=self.mission_list.selection()
        if selected:self.doc.edit(lambda s:s.update(missions=[m for m in s['missions'] if m['id']!=selected[0]]));self.refresh()
    def edit_encounter(self,kind):
        from route_editor import RouteEditor
        require(not self.pending,'encounter','apply or reset forms first')
        selected=self.mission_list.selection()
        if not selected:return
        host=EncounterDialogHost(self,selected[0])
        return {'terrain':RouteEditor.edit_terrain,'interior':RouteEditor.edit_interior,'boss':RouteEditor.edit_boss}[kind](host)
    def draw_map(self):
        self.map.delete('all');source=self.doc.source;points=[source['home'],source['fleet_start']]+[t['start'] for t in source['threats']]
        low=[min(p[a] for p in points) for a in (0,1)];high=[max(p[a] for p in points) for a in (0,1)]
        def xy(p):return [20+(p[0]-low[0])*330/max(1,high[0]-low[0]),20+(p[1]-low[1])*170/max(1,high[1]-low[1])]
        home=xy(source['home'])
        for t in source['threats']:
            x,y=xy(t['start']);self.map.create_line(x,y,*home,fill='#35506d');self.map.create_oval(x-3,y-3,x+3,y+3,fill='#ffb658',outline='')
            if len(source['threats'])<=12:self.map.create_text(x,y-10,text=str(t['id']),fill='white')
        for point,label,color in [(source['home'],'HOME','#79dcff'),(source['fleet_start'],'FLEET','#9bffa6')]:
            x,y=xy(point);self.map.create_rectangle(x-4,y-4,x+4,y+4,fill=color,outline='');self.map.create_text(x,y+12,text=label,fill=color)


def main():
    import tkinter as tk
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('project',nargs='?',type=Path);args=parser.parse_args()
    root=tk.Tk();Editor(root,args.project);root.mainloop()

if __name__=='__main__':main()
