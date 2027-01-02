"""Mission and exit drafts with source-preserving reference updates."""
import copy
from project import ProjectError, ident, integer, require

EXITS=['clear']+[f'native-{n}' for n in range(1,17) if n not in (8,9,10)]
ENDING='(Campaign end)'

def route_settings(project, missions):
    """Dependencies and player modes committed atomically with the route."""
    mechanics=list(project['required_mechanics'])
    if 'native-route' not in mechanics:mechanics.append('native-route')
    players=list(project['players'])
    if any(m.get('kind')=='arena-sentry' for m in missions):
        if project['base']['experience']!='ex':
            raise ProjectError('Sentry arenas require an EX project.')
        for capability in ('ex-two-player','arena-sentry'):
            if capability not in mechanics:mechanics.append(capability)
        players=[2]
    if any('terrain' in m for m in missions) and 'arena-terrain' not in mechanics:mechanics.append('arena-terrain')
    if any('interior' in m for m in missions) and 'arena-interior' not in mechanics:mechanics.append('arena-interior')
    if any('boss_program' in m for m in missions) and 'arena-boss-program' not in mechanics:mechanics.append('arena-boss-program')
    if any(m.get('lock_on',False) for m in missions) and 'arena-lock-on' not in mechanics:mechanics.append('arena-lock-on')
    if any('flight_gates' in m for m in missions) and 'native-flight-gates' not in mechanics:mechanics.append('native-flight-gates')
    if any('ground_entry' in m or (isinstance(m.get('mechs'),list) and any(isinstance(site,dict) and 'kind' in site for site in m['mechs'])) for m in missions) and 'dockable-ground' not in mechanics:mechanics.append('dockable-ground')
    if any('mechs' in m for m in missions) and 'dockable-mechs' not in mechanics:mechanics.append('dockable-mechs')
    return {'required_mechanics':mechanics,'players':players}

class RouteDraft:
    def __init__(self, document):
        self.document=document
        self.original=copy.deepcopy(document.project['missions'])
        self.original_entry=document.project['entry']
        self.original_encounters=copy.deepcopy(document.project.get('map_programs',[]))
        self.original_boss_pools=copy.deepcopy(document.project.get('boss_pools',[]))
        self.boss_pools=copy.deepcopy(self.original_boss_pools)
        self.missions=copy.deepcopy(self.original)
        self.encounters=copy.deepcopy(self.original_encounters)
        self.entry=self.original_entry

    def mission(self, mid):return next(m for m in self.missions if m['id']==mid)

    def add(self, kind='native'):
        if kind not in ('native','arena-sentry'):raise ProjectError('Unsupported mission kind')
        if kind=='arena-sentry' and self.document.project['base']['experience']!='ex':
            raise ProjectError('Sentry arenas require an EX project.')
        ids={m['id'] for m in self.missions};index=1
        while 'mission-'+str(index) in ids:index+=1
        mid='mission-'+str(index)
        mission={'id':mid,'start_symbol':'LEVEL1_1','exits':{'clear':None},'records':[]}
        if kind=='arena-sentry':mission.update(kind=kind,start_symbol='')
        self.missions.append(mission)
        return mid

    def update(self, old_id, new_id, start_symbol, exits):
        ident(new_id,'mission.id')
        if new_id!=old_id and any(m['id']==new_id for m in self.missions):
            raise ProjectError('Duplicate mission ID: '+new_id)
        mission=self.mission(old_id)
        mission.update(id=new_id,start_symbol=start_symbol,exits=copy.deepcopy(exits))
        if new_id!=old_id:
            for item in self.missions:
                item['exits']={name:new_id if target==old_id else target for name,target in item['exits'].items()}
            for program in self.encounters:
                if program['mission']==old_id:program['mission']=new_id
            for pool in self.boss_pools:
                pool['targets']=[new_id if mid==old_id else mid for mid in pool['targets']]
            if self.entry==old_id:self.entry=new_id

    def set_mechs(self, mid, sites):
        mission=self.mission(mid)
        if sites is None:mission.pop('mechs',None);mission.pop('ground_entry',None);return
        from mechs import validate
        validate(sites,mission,mid+'.mechs');mission['mechs']=copy.deepcopy(sites)

    def set_ground(self,mid,sites,entry):
        from mechs import validate
        candidate=copy.deepcopy(self.mission(mid));candidate['ground_entry']=copy.deepcopy(entry)
        validate(sites,candidate,mid+'.mechs')
        self.mission(mid).update(mechs=copy.deepcopy(sites),ground_entry=copy.deepcopy(entry))

    def set_lock_on(self, mid, enabled):
        mission=self.mission(mid)
        require(mission.get('kind')=='arena-sentry' and type(enabled) is bool,mid,'lock-on requires an arena and boolean')
        if enabled:mission['lock_on']=True
        else:mission.pop('lock_on',None)

    def set_brief(self, mid, text):
        from mission_briefs import validate_brief
        if text:validate_brief(text)
        mission=self.mission(mid)
        if text:mission['brief']=text
        else:mission.pop('brief',None)

    def set_briefing(self, mid, text):
        from mission_briefs import validate_player_briefing
        if text:validate_player_briefing(text)
        mission=self.mission(mid)
        if text:mission['briefing']=text
        else:mission.pop('briefing',None)

    def set_flight_gates(self, mid, plan):
        mission=self.mission(mid)
        require(self.document.project['base']['experience']=='ex' and mission.get('kind','native')=='native',mid,'flight gates require an EX native mission')
        if plan is None:mission.pop('flight_gates',None);return
        from flight_gates import validate_reference
        validate_reference(plan,mission,self.encounters)
        mission['flight_gates']=copy.deepcopy(plan)

    def set_terrain(self, mid, heights):
        mission=self.mission(mid)
        require(mission.get('kind')=='arena-sentry',mid,'terrain requires a sentry arena')
        from interior import validate_layout
        if heights is None:
            validate_layout(mission.get('interior',[]),[0]*81,mid+'.interior')
            mission.pop('terrain',None)
            return
        require(type(heights) is list and len(heights)==81,mid,'expected 81 terrain heights')
        checked=[integer(h,0,512,f'{mid}.terrain[{i}]') for i,h in enumerate(heights)]
        validate_layout(mission.get('interior',[]),checked,mid+'.interior')
        mission['terrain']=checked

    def set_interior(self, mid, solids):
        mission=self.mission(mid)
        require(mission.get('kind')=='arena-sentry',mid,'interior requires a sentry arena')
        from interior import validate_layout
        checked=[] if solids is None else copy.deepcopy(solids)
        validate_layout(checked,mission.get('terrain',[0]*81),mid+'.interior')
        if solids is None:mission.pop('interior',None)
        else:mission['interior']=checked

    def remove(self, mid):
        if any(mid in pool['targets'] for pool in self.boss_pools):
            raise ProjectError('Remove this mission from boss pools before deleting it.')
        if any(p['mission']==mid for p in self.encounters):
            raise ProjectError('Move or remove this mission\'s encounter programs before deleting it.')
        self.missions.remove(self.mission(mid))

    def set_boss_program(self, mid, phases):
        mission=self.mission(mid)
        require(mission.get('kind')=='arena-sentry',mid,'boss program requires a sentry arena')
        if phases is None:
            mission.pop('boss_program',None)
            return
        from arena_boss import validate_program_layout
        checked=copy.deepcopy(phases)
        validate_program_layout(checked,mission,mid+'.boss_program')
        mission['boss_program']=checked

    def apply(self):
        project=self.document.project
        if (project['missions']!=self.original or project['entry']!=self.original_entry
            or project.get('map_programs',[])!=self.original_encounters
            or project.get('boss_pools',[])!=self.original_boss_pools):
            raise ProjectError('Missions, encounters or boss pools changed while this draft was open. Reopen Routes.')
        values={'missions':self.missions,'entry':self.entry}
        if self.encounters!=self.original_encounters:values['map_programs']=self.encounters
        if self.boss_pools!=self.original_boss_pools:values['boss_pools']=self.boss_pools
        values.update(route_settings(project,self.missions))
        changes=[(project,key,project[key],copy.deepcopy(value)) for key,value in values.items() if project[key]!=value]
        self.document.commit(changes)

class RouteEditor:
    def __init__(self, editor):
        from tkinter import ttk
        self.editor=editor;self.tk=editor.tk;self.draft=RouteDraft(editor.doc)
        self.window=self.tk.Toplevel(editor.window);self.window.title('Campaign routes');self.window.geometry('900x720')
        self.window.transient(editor.window)
        ttk.Label(self.window,text='Build the mission graph, then validate and apply it as one change. '
                  'Mission renames preserve imported records and update links and encounter bindings. '
                  'Every mission must be reachable and have a route to an ending. '
                  'Sentry arenas make the campaign two-player only when applied.',wraplength=860,padding=10).pack(fill='x')
        top=ttk.Frame(self.window,padding=(10,0));top.pack(fill='x')
        ttk.Label(top,text='Entry mission').pack(side='left')
        self.entry=self.tk.StringVar(value=self.draft.entry)
        self.entry_choice=ttk.Combobox(top,textvariable=self.entry,state='readonly',width=32)
        self.entry_choice.pack(side='left',padx=8)
        ttk.Button(top,text='Add mission',command=lambda:editor.safe(self.add)).pack(side='right')
        if editor.doc.project['base']['experience']=='ex':
            ttk.Button(top,text='Add sentry arena',command=lambda:editor.safe(lambda:self.add('arena-sentry'))).pack(side='right')
        pane=ttk.Panedwindow(self.window,orient='horizontal');pane.pack(fill='both',expand=True,padx=10,pady=10)
        left=ttk.Frame(pane);right_view=ttk.Frame(pane);pane.add(left,weight=1);pane.add(right_view,weight=2)
        canvas=self.tk.Canvas(right_view,highlightthickness=0)
        form_scroll=ttk.Scrollbar(right_view,orient='vertical',command=canvas.yview)
        canvas.configure(yscrollcommand=form_scroll.set);form_scroll.pack(side='right',fill='y');canvas.pack(fill='both',expand=True)
        right=ttk.Frame(canvas);item=canvas.create_window(0,0,window=right,anchor='nw')
        right.bind('<Configure>',lambda event:canvas.configure(scrollregion=canvas.bbox('all')))
        canvas.bind('<Configure>',lambda event:canvas.itemconfigure(item,width=event.width))
        self.missions=ttk.Treeview(left,columns=('start',),show='tree headings',selectmode='browse')
        self.missions.heading('#0',text='Mission ID');self.missions.heading('start',text='Start / arena')
        self.missions.column('#0',width=140);self.missions.column('start',width=140)
        scroll=ttk.Scrollbar(left,orient='vertical',command=self.missions.yview)
        self.missions.configure(yscrollcommand=scroll.set);scroll.pack(side='right',fill='y');self.missions.pack(fill='both',expand=True)
        self.missions.bind('<<TreeviewSelect>>',lambda event:self.select())
        self.mid=self.tk.StringVar();self.start=self.tk.StringVar()
        self.kind=self.tk.StringVar()
        ttk.Label(right,textvariable=self.kind).pack(anchor='w',pady=(0,8))
        ttk.Label(right,text='Mission ID').pack(anchor='w');ttk.Entry(right,textvariable=self.mid).pack(fill='x')
        ttk.Label(right,text='Native start symbol').pack(anchor='w')
        self.start_entry=ttk.Entry(right,textvariable=self.start);self.start_entry.pack(fill='x')
        ttk.Label(right,text='Mission brief (author notes; not in-game dialogue)').pack(anchor='w',pady=(8,0))
        self.brief=self.tk.Text(right,height=5,wrap='word',undo=True);self.brief.pack(fill='x')
        ttk.Label(right,text='Player briefing (library viewer; 320 ASCII characters, blank removes)').pack(anchor='w',pady=(8,0))
        self.briefing=self.tk.Text(right,height=4,wrap='word',undo=True);self.briefing.pack(fill='x')
        self.gates_button=ttk.Button(right,text='Edit flight gates',command=lambda:editor.safe(self.edit_flight_gates))
        self.gates_button.pack(fill='x',pady=6)
        self.terrain_button=ttk.Button(right,text='Edit terrain heights',command=lambda:editor.safe(self.edit_terrain))
        self.terrain_button.pack(fill='x',pady=6)
        self.interior_button=ttk.Button(right,text='Edit interior solids',command=lambda:editor.safe(self.edit_interior))
        self.interior_button.pack(fill='x',pady=6)
        self.mech_button=ttk.Button(right,text='Edit dockable ground bodies',command=lambda:editor.safe(self.edit_mechs))
        self.mech_button.pack(fill='x',pady=6)
        self.boss_button=ttk.Button(right,text='Edit boss phases',command=lambda:editor.safe(self.edit_boss))
        self.boss_button.pack(fill='x',pady=6)
        self.lock_on=self.tk.BooleanVar()
        self.lock_button=ttk.Checkbutton(right,text='Enable independent lock-on',variable=self.lock_on)
        self.lock_button.pack(anchor='w',pady=4)
        ttk.Label(right,text='Exit → destination').pack(anchor='w',pady=(10,0))
        self.exit_form=ttk.Frame(right);self.exit_form.pack(fill='x')
        self.exit_values={};self.loaded=None;self.snapshot=None
        add=ttk.Frame(right);add.pack(fill='x',pady=8)
        self.exit_name=self.tk.StringVar(value='native-11')
        self.exit_choice=ttk.Combobox(add,textvariable=self.exit_name,values=EXITS,state='readonly',width=16)
        self.exit_choice.pack(side='left')
        self.exit_button=ttk.Button(add,text='Add exit',command=lambda:editor.safe(self.add_exit))
        self.exit_button.pack(side='left',padx=8)
        for title,action in [('Store mission',self.store),('Revert form',self.revert),('Delete mission',self.delete)]:
            ttk.Button(right,text=title,command=lambda fn=action:editor.safe(fn)).pack(fill='x',pady=3)
        self.message=self.tk.StringVar(value='Native start symbols are checked against your asset companion when compiling.')
        ttk.Label(self.window,textvariable=self.message,wraplength=860,padding=10).pack(fill='x')
        bottom=ttk.Frame(self.window,padding=10);bottom.pack(fill='x')
        ttk.Button(bottom,text='Validate and apply',command=lambda:editor.safe(self.apply)).pack(side='right')
        ttk.Button(bottom,text='Cancel',command=self.window.destroy).pack(side='right',padx=8)
        self.refresh(self.draft.entry);self.window.grab_set()

    def selected(self):
        selected=self.missions.selection()
        return selected[0] if selected else None

    def state(self):return (self.mid.get(),self.start.get(),{k:v.get() for k,v in self.exit_values.items()},self.lock_on.get(),self.brief.get('1.0','end-1c'),self.briefing.get('1.0','end-1c'))

    def dirty(self):return self.snapshot is not None and self.state()!=self.snapshot

    def refresh(self, mid):
        self.loaded=None;self.snapshot=None
        self.missions.delete(*self.missions.get_children())
        for mission in self.draft.missions:
            self.missions.insert('','end',iid=mission['id'],text=mission['id'],values=(mission['start_symbol'] or 'Sentry arena',))
        self.entry_choice.configure(values=[m['id'] for m in self.draft.missions])
        self.entry.set(self.draft.entry)
        if mid is not None:self.missions.selection_set(mid);self.missions.see(mid)
        else:
            self.mid.set('');self.start.set('');self.exit_values={};self.render_exits()
        self.select()

    def select(self):
        mid=self.selected()
        if mid is None or mid==self.loaded:return
        if self.dirty():
            self.missions.selection_set(self.loaded)
            self.message.set('Store this mission or Revert form before selecting another mission.')
            return
        mission=self.draft.mission(mid);self.loaded=mid
        arena=mission.get('kind')=='arena-sentry'
        self.kind.set('Sentry arena · two players · clear exit only' if arena else 'Native mission')
        self.start_entry.configure(state='disabled' if arena else 'normal')
        self.gates_button.configure(state='normal' if not arena and self.editor.doc.project['base']['experience']=='ex' else 'disabled')
        self.terrain_button.configure(state='normal' if arena else 'disabled')
        self.interior_button.configure(state='normal' if arena else 'disabled')
        self.mech_button.configure(state='normal' if arena else 'disabled')
        self.boss_button.configure(state='normal' if arena else 'disabled')
        self.lock_button.configure(state='normal' if arena else 'disabled');self.lock_on.set(mission.get('lock_on',False))
        self.exit_choice.configure(state='disabled' if arena else 'readonly')
        self.exit_button.configure(state='disabled' if arena else 'normal')
        self.mid.set(mid);self.start.set(mission['start_symbol'])
        self.brief.delete('1.0','end');self.brief.insert('1.0',mission.get('brief',''))
        self.briefing.delete('1.0','end');self.briefing.insert('1.0',mission.get('briefing',''))
        self.exit_values={name:self.tk.StringVar(value=ENDING if target is None else target) for name,target in mission['exits'].items()}
        self.render_exits();self.snapshot=self.state()

    def restore_grab(self):self.window.grab_set()

    def edit_mechs(self):
        if self.loaded is None:return
        if self.dirty():self.store()
        from mech_editor import MechEditor
        return MechEditor(self)

    def edit_flight_gates(self):
        if self.loaded is None:return
        if self.dirty():self.store()
        from gate_editor import GateEditor
        return GateEditor(self)

    def edit_terrain(self):
        if self.loaded is None:return
        if self.dirty():self.store()
        from tkinter import ttk
        mission=self.draft.mission(self.loaded)
        if mission.get('kind')!='arena-sentry':raise ProjectError('Terrain requires a sentry arena.')
        dialog=self.tk.Toplevel(self.window);dialog.title('Arena terrain heights');dialog.geometry('780x500')
        dialog.transient(self.window)
        ttk.Label(dialog,text='World-unit elevations: 0–512. Columns are X; rows are Z, from -4096 to +4096. '
                  'Spacing is 1024 units. Heights are validated before storing. '
                  'These heights affect movement, shots, the sentry and respawns.',wraplength=750,padding=10).pack(fill='x')
        grid=ttk.Frame(dialog,padding=10);grid.pack(fill='both',expand=True)
        values=[self.tk.StringVar(value=str(h)) for h in mission.get('terrain',[0]*81)]
        for i in range(9):
            ttk.Label(grid,text=str(-4096+i*1024)).grid(row=0,column=i+1)
            ttk.Label(grid,text=str(-4096+i*1024)).grid(row=i+1,column=0)
        for z in range(9):
            for x in range(9):ttk.Spinbox(grid,from_=0,to=512,increment=16,textvariable=values[z*9+x],width=5).grid(row=z+1,column=x+1,padx=2,pady=2)
        def fill(hills):
            for z in range(9):
                for x in range(9):values[z*9+x].set(str((4-abs(x-4))*48+(4-abs(z-4))*64 if hills else 0))
        def store(flat=False):
            try:heights=None if flat else [int(v.get()) for v in values]
            except ValueError:raise ProjectError('Every terrain height must be a whole number.')
            self.draft.set_terrain(self.loaded,heights)
            dialog.destroy();self.restore_grab()
            self.message.set(getattr(self,'encounter_stored_message','Terrain stored in route draft. Validate and apply to commit with undo.'))
        bar=ttk.Frame(dialog,padding=10);bar.pack(fill='x')
        ttk.Button(bar,text='Hills preset',command=lambda:fill(True)).pack(side='left')
        ttk.Button(bar,text='Zero heights',command=lambda:fill(False)).pack(side='left')
        ttk.Button(bar,text='Use flat arena',command=lambda:self.editor.safe(lambda:store(True))).pack(side='left')
        ttk.Button(bar,text='Store heights',command=lambda:self.editor.safe(store)).pack(side='right')
        def cancel():dialog.destroy();self.restore_grab()
        ttk.Button(bar,text='Cancel',command=cancel).pack(side='right')
        dialog.protocol('WM_DELETE_WINDOW',cancel);dialog.grab_set()
        return dialog,values,store

    def edit_interior(self):
        if self.loaded is None:return
        if self.dirty():self.store()
        from tkinter import ttk
        from interior import validate_layout,training_room
        mission=self.draft.mission(self.loaded)
        if mission.get('kind')!='arena-sentry':raise ProjectError('Interior requires a sentry arena.')
        solids=copy.deepcopy(mission.get('interior',[]))
        dialog=self.tk.Toplevel(self.window);dialog.title('Arena interior solids');dialog.geometry('800x560')
        dialog.transient(self.window)
        ttk.Label(dialog,text='Up to 32 solid boxes, with unique IDs from 1 to 65535. Bounds are world units '
                  'from -8192 to 8192; negative Y is upward. Boxes block pilots, shots and cameras. '
                  'Keep both entry lanes, respawns and the sentry clear. '+getattr(self,'encounter_commit_hint','Store this layout, then apply the route.'),
                  wraplength=760,padding=10).pack(fill='x')
        columns=('id','minX','minY','minZ','maxX','maxY','maxZ')
        table=ttk.Treeview(dialog,columns=columns,show='headings',selectmode='browse',height=13)
        for col in columns:table.heading(col,text=col);table.column(col,width=95,anchor='e')
        table.pack(fill='both',expand=True,padx=10)
        fields=ttk.Frame(dialog,padding=10);fields.pack(fill='x')
        values=[self.tk.StringVar(value=str(v)) for v in (1,-100,-200,-600,100,-100,-500)]
        for i,(name,value) in enumerate(zip(columns,values)):
            ttk.Label(fields,text=name).grid(row=0,column=i)
            ttk.Entry(fields,textvariable=value,width=11).grid(row=1,column=i,padx=2)
        def refresh(select=None):
            table.delete(*table.get_children())
            for solid in sorted(solids,key=lambda item:item['id']):
                table.insert('','end',iid=str(solid['id']),values=[solid['id']]+solid['minimum']+solid['maximum'])
            if select is not None:table.selection_set(str(select));table.see(str(select))
        def select(event=None):
            selected=table.selection()
            if selected:
                solid=next(item for item in solids if item['id']==int(selected[0]))
                for value,item in zip(values,[solid['id']]+solid['minimum']+solid['maximum']):value.set(str(item))
        table.bind('<<TreeviewSelect>>',select)
        def replace(candidate,selection=None):
            validate_layout(candidate,mission.get('terrain',[0]*81),self.loaded+'.interior')
            solids[:]=copy.deepcopy(candidate);refresh(selection)
        def upsert(update=False):
            try:parsed=[int(value.get()) for value in values]
            except ValueError:raise ProjectError('Solid IDs and bounds must be whole numbers.')
            selected=table.selection()
            if update and not selected:raise ProjectError('Select a solid to update.')
            old=int(selected[0]) if update else None
            candidate=[copy.deepcopy(item) for item in solids if item['id']!=old]
            candidate.append(dict(id=parsed[0],minimum=parsed[1:4],maximum=parsed[4:7]))
            replace(candidate,parsed[0])
        def remove():
            selected=table.selection()
            if selected:replace([item for item in solids if item['id']!=int(selected[0])])
        def store():
            self.draft.set_interior(self.loaded,solids or None)
            dialog.destroy();self.restore_grab()
            self.message.set(getattr(self,'encounter_stored_message','Interior stored in route draft. Validate and apply to commit it with undo.'))
        bar=ttk.Frame(dialog,padding=10);bar.pack(fill='x')
        for title,action in [('Add',upsert),('Update selected',lambda:upsert(True)),('Delete selected',remove),
                             ('Training room',lambda:replace(training_room())),('Clear',lambda:replace([]))]:
            ttk.Button(bar,text=title,command=lambda fn=action:self.editor.safe(fn)).pack(side='left',padx=2)
        bottom=ttk.Frame(dialog,padding=10);bottom.pack(fill='x')
        ttk.Button(bottom,text='Store layout',command=lambda:self.editor.safe(store)).pack(side='right')
        def cancel():dialog.destroy();self.restore_grab()
        ttk.Button(bottom,text='Cancel',command=cancel).pack(side='right')
        dialog.protocol('WM_DELETE_WINDOW',cancel);refresh();dialog.grab_set()
        return dialog,values,table,upsert,remove,replace,store

    def edit_boss(self):
        if self.loaded is None:return
        if self.dirty():self.store()
        from tkinter import ttk
        from arena_boss import validate_program,pulse_sentry,shield_sentry,program_phases
        mission=self.draft.mission(self.loaded)
        if mission.get('kind')!='arena-sentry':raise ProjectError('Boss phases require a sentry arena.')
        program=copy.deepcopy(mission.get('boss_program',[]))
        phases=program_phases(program)
        patrol=program.get('patrol',{}) if isinstance(program,dict) else {}
        weak_points=copy.deepcopy(program.get('weak_points',[])) if isinstance(program,dict) else []
        dialog=self.tk.Toplevel(self.window);dialog.title('Arena boss phases');dialog.geometry('900x620')
        dialog.transient(self.window)
        ttk.Label(dialog,text='Up to 8 phases, ordered by decreasing health threshold (1–4096). '
                  'IDs must be unique (1–65535). Windup/recovery: 1–120 simulation ticks; speed: 1–128 world units/tick. '
                  'Shots: 1, 3 or 5; horizontal target spacing: 0 for one shot, 1–512 world units for fans. '
                  'Recovery only shields the core during windup. Empty uses the default sentry. '
                  ''+getattr(self,'encounter_commit_hint','Store phases, then apply the route to commit with undo.'),wraplength=860,padding=10).pack(fill='x')
        motion=ttk.Frame(dialog,padding=10);motion.pack(fill='x')
        moving=self.tk.BooleanVar(value=bool(patrol))
        extent=self.tk.StringVar(value=str(patrol.get('extent',96)))
        period=self.tk.StringVar(value=str(patrol.get('period',120)))
        ttk.Checkbutton(motion,text='Patrol horizontally',variable=moving).pack(side='left')
        for label,value in [('Extent (1-512)',extent),('Cycle ticks (32-1024, multiple of 4)',period)]:
            ttk.Label(motion,text=label).pack(side='left',padx=6)
            ttk.Entry(motion,textvariable=value,width=7).pack(side='left')
        dialog.patrol_controls=(moving,extent,period)
        columns=('id','health','windup','recovery','speed','spread','shots','recovery_only')
        table=ttk.Treeview(dialog,columns=columns,show='headings',selectmode='browse',height=12)
        for col in columns:table.heading(col,text=col);table.column(col,width=100,anchor='e')
        table.pack(fill='both',expand=True,padx=10)
        fields=ttk.Frame(dialog,padding=10);fields.pack(fill='x')
        values=[self.tk.StringVar(value=str(pulse_sentry()[0][key])) for key in columns[:-1]]
        shield=self.tk.BooleanVar(value=True)
        for i,(name,value) in enumerate(zip(columns,values)):
            ttk.Label(fields,text=name).grid(row=0,column=i)
            ttk.Entry(fields,textvariable=value,width=10).grid(row=1,column=i,padx=2)
        ttk.Checkbutton(fields,text='Recovery only',variable=shield).grid(row=1,column=7)
        def refresh(selection=None):
            table.delete(*table.get_children())
            for phase in phases:table.insert('','end',iid=str(phase['id']),values=[phase[key] for key in columns])
            if selection is not None:table.selection_set(str(selection));table.see(str(selection))
        def select(event=None):
            selected=table.selection()
            if selected:
                phase=next(item for item in phases if item['id']==int(selected[0]))
                for key,value in zip(columns,values):value.set(str(phase[key]))
                shield.set(phase['recovery_only'])
        table.bind('<<TreeviewSelect>>',select)
        def replace(candidate,selection=None):
            ordered=sorted(copy.deepcopy(candidate),key=lambda item:-item['health'])
            if ordered:validate_program(ordered,self.loaded+'.boss_program')
            phases[:]=ordered;refresh(selection)
        def upsert(update=False):
            try:phase=dict(zip(columns,(int(value.get()) for value in values)))
            except ValueError:raise ProjectError('Phase IDs, thresholds and attack values must be whole numbers.')
            phase['recovery_only']=shield.get()
            selected=table.selection()
            if update and not selected:raise ProjectError('Select a phase to update.')
            old=int(selected[0]) if update else None
            replace([item for item in phases if item['id']!=old]+[phase],phase['id'])
        def remove():
            selected=table.selection()
            if selected:replace([item for item in phases if item['id']!=int(selected[0])])
        def store():
            program=phases or None
            if phases and moving.get():
                try:program=dict(phases=phases,patrol=dict(extent=int(extent.get()),period=int(period.get())))
                except ValueError:raise ProjectError('Patrol extent and cycle must be whole numbers.')
            if phases and weak_points:
                if not isinstance(program,dict):program=dict(phases=phases)
                program['weak_points']=copy.deepcopy(weak_points)
            self.draft.set_boss_program(self.loaded,program)
            dialog.destroy();self.restore_grab()
            self.message.set(getattr(self,'encounter_stored_message','Boss phases stored in route draft. Validate and apply to commit with undo.'))
        def edit_parts():
            if not phases:raise ProjectError('Add boss phases before editing weak points.')
            from boss_editor import edit_weak_points
            return edit_weak_points(self,dialog,weak_points,phases,lambda candidate:weak_points.__setitem__(slice(None),candidate))
        def pulse_preset():
            replace(pulse_sentry());weak_points.clear();moving.set(False)
        def default_preset():
            replace([]);weak_points.clear();moving.set(False)
        def shield_preset():
            replace(pulse_sentry());weak_points[:]=shield_sentry()['weak_points'];moving.set(False)
        dialog.edit_weak_points=edit_parts
        bar=ttk.Frame(dialog,padding=10);bar.pack(fill='x')
        for title,action in [('Add',upsert),('Update selected',lambda:upsert(True)),('Delete selected',remove),
                             ('Pulse sentry',pulse_preset),('Shield sentry',shield_preset),('Weak points',edit_parts),('Default sentry',default_preset)]:
            ttk.Button(bar,text=title,command=lambda fn=action:self.editor.safe(fn)).pack(side='left',padx=2)
        bottom=ttk.Frame(dialog,padding=10);bottom.pack(fill='x')
        ttk.Button(bottom,text='Store phases',command=lambda:self.editor.safe(store)).pack(side='right')
        def cancel():dialog.destroy();self.restore_grab()
        ttk.Button(bottom,text='Cancel',command=cancel).pack(side='right')
        dialog.protocol('WM_DELETE_WINDOW',cancel);refresh();dialog.grab_set()
        return dialog,values,shield,table,upsert,remove,replace,store

    def render_exits(self):
        from tkinter import ttk
        for child in self.exit_form.winfo_children():child.destroy()
        choices=[ENDING]+[m['id'] for m in self.draft.missions]
        for row,(name,value) in enumerate(self.exit_values.items()):
            ttk.Label(self.exit_form,text=name).grid(row=row,column=0,sticky='w')
            ttk.Combobox(self.exit_form,textvariable=value,values=choices,state='readonly',width=26).grid(row=row,column=1,padx=8,pady=2)
            if name!='clear':ttk.Button(self.exit_form,text='Remove',command=lambda n=name:self.remove_exit(n)).grid(row=row,column=2)

    def add_exit(self):
        if self.loaded is None:return
        if self.draft.mission(self.loaded).get('kind')=='arena-sentry':
            raise ProjectError('Sentry arenas support only the clear exit.')
        name=self.exit_name.get()
        if name not in self.exit_values:self.exit_values[name]=self.tk.StringVar(value=ENDING);self.render_exits()

    def remove_exit(self, name):
        self.exit_values.pop(name);self.render_exits()

    def store(self):
        if self.loaded is None:return
        from mission_briefs import validate_brief
        brief=self.brief.get('1.0','end-1c')
        if brief:validate_brief(brief)
        from mission_briefs import validate_player_briefing
        briefing=self.briefing.get('1.0','end-1c')
        if briefing:validate_player_briefing(briefing)
        self.draft.entry=self.entry.get()
        self.draft.update(self.loaded,self.mid.get(),self.start.get(),
                          {name:None if value.get()==ENDING else value.get() for name,value in self.exit_values.items()})
        if self.draft.mission(self.mid.get()).get('kind')=='arena-sentry':self.draft.set_lock_on(self.mid.get(),self.lock_on.get())
        self.draft.set_brief(self.mid.get(),brief)
        self.draft.set_briefing(self.mid.get(),briefing)
        self.refresh(self.mid.get());self.message.set('Mission stored in draft. Validate and apply to update the project.')

    def revert(self):
        self.draft.entry=self.entry.get()
        self.refresh(self.loaded)

    def add(self, kind='native'):
        if self.dirty():self.store()
        self.draft.entry=self.entry.get();self.refresh(self.draft.add(kind))
        self.message.set('Connect an existing exit to this mission before applying. '+
                         ('Sentry arenas include the two-pilot boss encounter and make the campaign two-player only.'
                          if kind=='arena-sentry' else 'This native mission has no imported records yet.'))

    def delete(self):
        if self.loaded is None:return
        self.draft.entry=self.entry.get();self.draft.remove(self.loaded)
        self.refresh(self.draft.missions[0]['id'] if self.draft.missions else None)
        self.message.set('Mission removed from draft. Repair incoming links and the entry before applying.')

    def apply(self):
        self.store();self.draft.entry=self.entry.get()
        self.draft.apply();self.editor.populate();self.window.destroy()
