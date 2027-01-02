"""Offline native-map placement editor. Run with Python (Tkinter required for UI)."""
import argparse
import copy
import json
from pathlib import Path
from project import load, validate, compile_patches, ProjectError

MISSING = object()
ENCOUNTER_FIELDS = ('x','y','z','delay','shape','strategy','path','health','damage',
                    'distance','boss','dialogue','channel','field','equals',
                    'then_record','then_exit','else_exit','slot','left','right','kind')
ENCOUNTER_TEXT = {'shape','strategy','path','boss','dialogue','field','then_record','left','right','kind'}

class Document:
    def __init__(self, project):
        self.project = copy.deepcopy(validate(project))
        self.saved_project = copy.deepcopy(self.project)
        self.undo_stack = []
        self.redo_stack = []

    @property
    def dirty(self):
        return self.project != self.saved_project

    @staticmethod
    def assign(container, key, value):
        if value is MISSING:
            container.pop(key, None)
        else:
            container[key] = value

    def commit(self, changes):
        if not changes:
            return
        for container, key, old, new in changes:
            self.assign(container, key, new)
        try:
            validate(self.project)
        except Exception:
            for container, key, old, new in reversed(changes):
                self.assign(container, key, old)
            raise
        self.undo_stack.append(changes)
        self.redo_stack.clear()

    def change(self, mission_id, record_id, field_id, value):
        self.change_many(mission_id, record_id, {field_id:value})

    def change_many(self, mission_id, record_id, values):
        mission = next(m for m in self.project['missions'] if m['id'] == mission_id)
        record = next(r for r in mission['records'] if r['id'] == record_id)
        changes = []
        for name, value in values.items():
            field = next(f for f in record['fields'] if f['id'] == name)
            if field['value'] != value:
                changes.append((field, 'value', field['value'], value))
        self.commit(changes)

    def change_encounter(self, program_id, command_id, values):
        program=next(p for p in self.project.get('map_programs',[]) if p['id']==program_id)
        command=next(c for c in program['commands'] if c['id']==command_id)
        changes=[]
        for key,value in values.items():
            if key not in ENCOUNTER_FIELDS or key not in command:
                raise ProjectError('Unsupported encounter field: '+key)
            if command[key]!=value:
                changes.append((command,key,command[key],value))
        if command['op']=='spawn-pickup' and 'kind' in values:
            from supplies import dependencies
            mechanics=self.project['required_mechanics']
            updated=dependencies(mechanics,[{'commands':[dict(command,**values)]}],self.project.get('supply_pools',[]))
            if updated!=mechanics:changes.append((self.project,'required_mechanics',mechanics,updated))
        self.commit(changes)

    def replace_routes(self, entry, missions):
        from project import obj,array,ident
        from route_editor import route_settings
        array(missions,'routes',256)
        previous={m['id']:m for m in self.project['missions']}
        updated=[]
        for mission in missions:
            obj(mission,'id start_symbol exits'+''.join(' '+key for key in ('kind','terrain','interior','boss_program','lock_on','brief','briefing','flight_gates','mechs','ground_entry') if isinstance(mission,dict) and key in mission),'route mission')
            item=copy.deepcopy(mission)
            ident(item['id'],'route mission.id')
            item['records']=previous.get(item['id'],{}).get('records',[])
            if 'kind' not in item and 'kind' in previous.get(item['id'],{}):
                item['kind']=previous[item['id']]['kind']
            if 'terrain' not in item and 'terrain' in previous.get(item['id'],{}):
                item['terrain']=copy.deepcopy(previous[item['id']]['terrain'])
            if 'interior' not in item and 'interior' in previous.get(item['id'],{}):
                item['interior']=copy.deepcopy(previous[item['id']]['interior'])
            if 'boss_program' not in item and 'boss_program' in previous.get(item['id'],{}):
                item['boss_program']=copy.deepcopy(previous[item['id']]['boss_program'])
            if 'lock_on' not in item and 'lock_on' in previous.get(item['id'],{}):
                item['lock_on']=previous[item['id']]['lock_on']
            if 'brief' not in item and 'brief' in previous.get(item['id'],{}):
                item['brief']=previous[item['id']]['brief']
            if 'briefing' not in item and 'briefing' in previous.get(item['id'],{}):
                item['briefing']=previous[item['id']]['briefing']
            if 'flight_gates' not in item and 'flight_gates' in previous.get(item['id'],{}):
                item['flight_gates']=copy.deepcopy(previous[item['id']]['flight_gates'])
            if 'mechs' not in item and 'mechs' in previous.get(item['id'],{}):
                item['mechs']=copy.deepcopy(previous[item['id']]['mechs'])
            if 'ground_entry' not in item and 'ground_entry' in previous.get(item['id'],{}):
                item['ground_entry']=copy.deepcopy(previous[item['id']]['ground_entry'])
            updated.append(item)
        settings=route_settings(self.project,updated)
        self.commit([(self.project,'entry',self.project['entry'],entry),
                     (self.project,'missions',self.project['missions'],updated),
                     *[(self.project,key,self.project[key],value) for key,value in settings.items()]])

    def change_dialogue(self, line_id, text):
        line=next(line for line in self.project.get('dialogue',[]) if line['id']==line_id)
        if line['text']!=text:
            self.commit([(line,'text',line['text'],text)])

    def change_path(self, program_id, command_id, values):
        from program import OPS
        program=next(p for p in self.project.get('programs',[]) if p['id']==program_id)
        command=next(c for c in program['commands'] if c['id']==command_id)
        allowed={name for name,_,_ in OPS[command['op']][1] if not name.startswith('@')}
        changes=[]
        for key,value in values.items():
            if key not in allowed:
                raise ProjectError('Unsupported authored path field: '+key)
            if command[key]!=value:
                changes.append((command,key,command[key],value))
        self.commit(changes)

    def change_boss_meter(self, program_id, maximum):
        program=next(p for p in self.project.get('programs',[]) if p['id']==program_id)
        if 'boss_meter' not in program:raise ProjectError('Program has no boss meter')
        if program['boss_meter']!=maximum:
            self.commit([(program,'boss_meter',program['boss_meter'],maximum)])

    def replace_programs(self, programs, kind='programs'):
        if kind not in ('programs', 'map_programs', 'dialogue', 'enemy_pools', 'supply_pools', 'boss_pools'):
            raise ProjectError('Unknown authored program category')
        capability={'programs':'native-path-program','map_programs':'native-map-program','dialogue':'native-dialogue','enemy_pools':None,'supply_pools':None,'boss_pools':'arena-boss-program'}[kind]
        old = self.project.get(kind, MISSING)
        if old == programs:
            return
        mechanics = self.project['required_mechanics']
        updated = list(mechanics)
        if programs and capability is not None and capability not in updated:
            updated.append(capability)
        if kind=='map_programs':
            from project import array
            from mission import validate as validate_encounter
            array(programs,kind,128)
            for program in programs:validate_encounter(program)
        if kind in ('map_programs','supply_pools'):
            from supplies import dependencies
            updated=dependencies(updated,programs if kind=='map_programs' else self.project.get('map_programs',[]),
                                 programs if kind=='supply_pools' else self.project.get('supply_pools',[]))
        self.commit([(self.project, 'required_mechanics', mechanics, updated),
                     (self.project, kind, old, copy.deepcopy(programs))])

    def undo(self):
        if self.undo_stack:
            changes = self.undo_stack.pop()
            for container, key, old, new in reversed(changes):
                self.assign(container, key, old)
            self.redo_stack.append(changes)

    def redo(self):
        if self.redo_stack:
            changes = self.redo_stack.pop()
            for container, key, old, new in changes:
                self.assign(container, key, new)
            self.undo_stack.append(changes)

    def save(self, path):
        validate(self.project)
        path = Path(path)
        temporary = path.with_name(path.name + '.tmp')
        # Exclusive creation avoids overwriting an unrelated recovery file.
        with temporary.open('x', encoding='utf-8') as stream:
            json.dump(self.project, stream, indent=2)
            stream.write('\n')
        temporary.replace(path)
        self.saved_project = copy.deepcopy(self.project)

class Editor:
    def __init__(self, window, path=None):
        import tkinter as tk
        from tkinter import ttk
        self.tk = tk
        self.window = window
        self.doc = None
        self.path = None
        self.selected = None
        self.window.title('Star Fox campaign tools — native placement')
        self.window.geometry('1060x700')
        self.window.protocol('WM_DELETE_WINDOW', self.close)
        bar = ttk.Frame(window, padding=8)
        bar.pack(fill='x')
        main_menu=tk.Menu(window)
        recipes=tk.Menu(main_menu,tearoff=False)
        recipes.add_command(label='Sentry Relay (2 players)',command=lambda:self.safe(self.create_relay))
        recipes.add_command(label='Interception scenario (2 players)',command=lambda:self.safe(self.open_interception))
        main_menu.add_cascade(label='New campaign',menu=recipes)
        window.configure(menu=main_menu)
        for title, action in [('Open project', self.open), ('Import EX map', self.import_map),
                              ('Save', self.save), ('Save as', lambda:self.save(True)),
                              ('Undo', self.undo), ('Redo', self.redo), ('Validate', self.check),
                              ('Compile pack', self.compile), ('Preview', self.preview)]:
            ttk.Button(bar, text=title, command=lambda fn=action:self.safe(fn)).pack(side='left', padx=2)
        options = ttk.Frame(window, padding=(8, 0))
        options.pack(fill='x')
        ttk.Button(options,text='Seeded variation',command=lambda:self.safe(self.edit_variation)).pack(side='right',padx=6)
        ttk.Button(options,text='Enemy pools',command=lambda:self.safe(lambda:self.edit_programs('enemy_pools'))).pack(side='right',padx=6)
        ttk.Button(options,text='Supply pools',command=lambda:self.safe(lambda:self.edit_programs('supply_pools'))).pack(side='right',padx=6)
        ttk.Button(options,text='Boss pools',command=lambda:self.safe(lambda:self.edit_programs('boss_pools'))).pack(side='right',padx=6)
        new_program=ttk.Menubutton(options,text='New program')
        menu=tk.Menu(new_program,tearoff=False)
        menu.add_command(label='Authored path',command=lambda:self.safe(lambda:self.new_program('programs')))
        menu.add_command(label='Encounter',command=lambda:self.safe(lambda:self.new_program('map_programs')))
        new_program.configure(menu=menu);new_program.pack(side='right')
        ttk.Label(options, text='Players').pack(side='left')
        self.player_count = tk.StringVar(value='1')
        self.player_choice = ttk.Combobox(options, state='readonly', width=3,
                                          textvariable=self.player_count, values=('1','2'))
        self.player_choice.pack(side='left', padx=(4,12))
        self.resume = tk.BooleanVar(value=False)
        ttk.Checkbutton(options, text='Resume checkpoint (saved players)', variable=self.resume,
                        command=lambda:self.player_choice.configure(state='disabled' if self.resume.get() else 'readonly')).pack(side='left')
        self.silent = tk.BooleanVar(value=True)
        self.hidden = tk.BooleanVar(value=False)
        ttk.Checkbutton(options, text='Silent', variable=self.silent).pack(side='left')
        ttk.Checkbutton(options, text='Hidden test', variable=self.hidden).pack(side='left')
        filters = ttk.Frame(window, padding=(8, 0))
        filters.pack(fill='x')
        ttk.Button(filters, text='Edit steps', command=lambda:self.safe(self.edit_steps)).pack(side='right', padx=4)
        route_menu=ttk.Menubutton(filters,text='Routes')
        route_actions=tk.Menu(route_menu,tearoff=False)
        route_actions.add_command(label='Mission editor',command=lambda:self.safe(self.edit_routes))
        route_actions.add_command(label='JSON editor',command=lambda:self.safe(self.edit_routes_json))
        route_menu.configure(menu=route_actions);route_menu.pack(side='right',padx=8)
        ttk.Button(filters, text='Dialogue', command=lambda:self.safe(lambda:self.edit_programs('dialogue'))).pack(side='right', padx=8)
        ttk.Button(filters, text='Encounters', command=lambda:self.safe(lambda:self.edit_programs('map_programs'))).pack(side='right', padx=8)
        ttk.Button(filters, text='Authored paths', command=lambda:self.safe(self.edit_programs)).pack(side='right')
        self.filter_kind = tk.StringVar(value='All')
        self.filter_text = tk.StringVar(value='')
        ttk.Label(filters, text='Show').pack(side='left')
        kinds = ttk.Combobox(filters, state='readonly', width=12, textvariable=self.filter_kind,
                             values=('All', 'Actors', 'Paths', 'Controls', 'Dialogue'))
        kinds.pack(side='left', padx=8)
        ttk.Label(filters, text='Find record / field').pack(side='left')
        ttk.Entry(filters, textvariable=self.filter_text, width=32).pack(side='left', padx=8)
        self.filter_kind.trace_add('write', lambda *args:self.populate() if self.doc else None)
        self.filter_text.trace_add('write', lambda *args:self.populate() if self.doc else None)
        self.status = tk.StringVar(value='Open a project or import an existing local asset companion.')
        ttk.Label(window, textvariable=self.status, wraplength=1020, padding=8).pack(fill='x')
        split = ttk.Panedwindow(window, orient='horizontal')
        split.pack(fill='both', expand=True, padx=8, pady=8)
        left = ttk.Frame(split)
        right = ttk.Frame(split)
        split.add(left, weight=1)
        split.add(right, weight=3)
        self.records = ttk.Treeview(left, columns=('kind',), show='tree headings', selectmode='browse')
        self.records.heading('#0', text='Mission / record')
        self.records.heading('kind', text='Editable fields')
        self.records.column('#0', width=190)
        self.records.column('kind', width=100)
        scroll = ttk.Scrollbar(left, orient='vertical', command=self.records.yview)
        self.records.configure(yscrollcommand=scroll.set)
        scroll.pack(side='right', fill='y')
        self.records.pack(fill='both', expand=True)
        self.records.bind('<<TreeviewSelect>>', self.select)
        self.canvas = tk.Canvas(right, background='#111c2b', highlightthickness=0)
        self.canvas.pack(fill='both', expand=True)
        self.canvas.bind('<Configure>', lambda event:self.draw())
        self.canvas.bind('<Button-1>', self.place)
        self.fields = ttk.Frame(right, padding=8)
        self.fields.pack(fill='x')
        ttk.Label(right, text='Placement plane: X / Y. Click to place the selected actor; values snap to native precision.\n'
                  'Delay is native travel distance, not seconds. Shape, strategy and native path names are checked against your assets when compiling.\n'
                  'Opaque records are preserved and cannot be edited.',
                  wraplength=650, padding=8).pack(fill='x')
        self.window.bind('<Control-z>', lambda e:self.undo())
        self.window.bind('<Control-y>', lambda e:self.redo())
        self.window.bind('<Control-s>', lambda e:self.safe(self.save))
        if path:
            self.open_path(path)

    def safe(self, action):
        from tkinter import messagebox
        try:
            action()
        except (OSError, ValueError, StopIteration) as error:
            messagebox.showerror('Campaign tools', str(error), parent=self.window)

    def edit_variation(self):
        if not self.doc:return
        from variation_editor import VariationEditor
        return VariationEditor(self)

    def discard_ok(self):
        from tkinter import messagebox
        return not self.doc or (not self.doc.dirty and self.path is not None) or messagebox.askokcancel(
            'Unsaved changes', 'Discard unsaved campaign edits?', parent=self.window)

    def close(self):
        if self.discard_ok():
            self.window.destroy()

    def open(self):
        if not self.discard_ok():
            return
        from tkinter import filedialog
        path = filedialog.askopenfilename(filetypes=[('Campaign projects', '*.json')])
        if path:
            self.open_path(path)

    def open_path(self, path):
        self.doc = Document(load(path))
        self.path = Path(path)
        self.populate()

    def import_map(self):
        if not self.discard_ok():
            return
        from tkinter import filedialog, simpledialog
        from native import import_project
        path = filedialog.askopenfilename(title='Select your existing asset companion', filetypes=[('Asset companion', '*.BIN')])
        if not path:
            return
        campaign_id = simpledialog.askstring('Campaign ID', 'Stable lowercase campaign ID:', initialvalue='ex-edit', parent=self.window)
        if not campaign_id:
            return
        project, warnings = import_project(path, 'ex', campaign_id, 'LEVEL1_1', ['MAP1_1B'])
        self.doc = Document(project)
        self.path = None
        self.populate()
        self.status.set(f'Imported {len(project["missions"][0]["records"])} records. '
                        f'{len(warnings)} opaque boundaries; native CPU branch discovery is partial. Save locally before compiling.')

    def open_interception(self):
        import tkinter as tk
        from interception_editor import Editor as InterceptionEditor
        return InterceptionEditor(tk.Toplevel(self.window))

    def create_relay(self):
        if not self.discard_ok():return
        from tkinter import filedialog,simpledialog,messagebox
        from relay_example import build,write_output
        from project import ident,require
        bundle=filedialog.askopenfilename(title='Select your existing asset companion',
                    filetypes=[('Asset companion','*.BIN')],parent=self.window)
        if not bundle:return
        campaign_id=simpledialog.askstring('Sentry Relay','Stable campaign ID (also the new folder name):',
                    initialvalue='ex-sentry-relay',parent=self.window)
        if campaign_id is None:return
        ident(campaign_id,'id')
        seed=simpledialog.askinteger('Sentry Relay','Generation seed:',initialvalue=0,
                    minvalue=0,maxvalue=4294967295,parent=self.window)
        if seed is None:return
        route_budget=simpledialog.askinteger('Sentry Relay',
                    'Boss cost cap per route: 9-14, or 0 for no additional cap.\nAuthor estimates, not measured difficulty.',
                    initialvalue=0,minvalue=0,maxvalue=14,parent=self.window)
        if route_budget is None:return
        require(route_budget==0 or 9<=route_budget<=14,'relay route budget','choose 9-14, or 0 to disable')
        briefings=messagebox.askyesnocancel('Sentry Relay',
                    'Include player mission briefings in the campaign library?\nThey remain editable in Routes.',
                    default='no',parent=self.window)
        if briefings is None:return
        parent=filedialog.askdirectory(title='Choose a parent folder for the new campaign',parent=self.window)
        if not parent:return
        output=Path(parent)/campaign_id
        require(not output.exists(),'output','campaign folder already exists; choose a new ID or parent folder')
        budget_options={} if route_budget==0 else dict(route_budget=route_budget)
        if briefings:budget_options['briefings']=True
        source,project,packed,report=build(Path(bundle),campaign_id,seed,**budget_options)
        path=write_output(output,source,project,packed,report)
        self.open_path(path)
        self.resume.set(False);self.player_choice.configure(state='readonly')
        self.status.set(f'Created Sentry Relay, seed {seed}: five visits with two players. '
                        'Source, project, pack and review report saved together. Use Routes to edit or Preview to play.')
        return path

    @staticmethod
    def encounter_fields(command):
        return [{'id':key,'offset':0,'width':1 if key in ('health','damage') else 2,
                 'signed':key in ('x','y','z'),'scale':1,'value':command[key],
                 'text':key in ENCOUNTER_TEXT}
                for key in ENCOUNTER_FIELDS if key in command]

    @staticmethod
    def encounter_choices(project, program, command, field):
        """Return suggestions and whether a field is a closed project reference.

        Native symbols remain editable: only compilation with the user's bundle
        can check their table membership. Project IDs can be selected directly.
        """
        if field=='field':
            from mission import BRANCH_FIELDS
            return list(BRANCH_FIELDS), True
        if field=='kind':
            from supplies import KINDS
            return list(KINDS),True
        if field=='dialogue':
            return [line['id'] for line in project.get('dialogue',[])], True
        if field=='channel':
            return [1,2], True
        if field=='slot':return [0,1], True
        if field in ('left','right'):
            candidates=[];consumed=set();slot=0 if field=='left' else 1
            for step in program['commands']:
                if step['id']==command['id']:break
                if step['op']=='wait-boss-components':consumed.update((step['left'],step['right']))
                if step['op']=='spawn-boss-component' and step['slot']==slot:candidates.append(step['id'])
            return [actor for actor in candidates if actor not in consumed],True
        if field=='boss':
            spawn='spawn-path-boss' if command['op']=='wait-path-boss' else 'spawn-native'
            candidates=[];consumed=set()
            for step in program['commands']:
                if step['id']==command['id']:break
                if step['op'] in ('wait-native-boss','wait-path-boss'):consumed.add(step['boss'])
                if step['op']==spawn and (spawn=='spawn-path-boss' or step['strategy']=='BOSS7_ISTRAT'):
                    candidates.append(step['id'])
            return [actor for actor in candidates if actor not in consumed], True
        if field=='path':
            boss=command['op'] in ('spawn-path-boss','spawn-boss-component')
            values={p['target'] for p in project.get('programs',[]) if bool(p.get('defeat_signal'))==boss
                    and (p.get('boss_component')==command.get('slot'))}
            if not boss:
                values.update(c['path'] for p in project.get('map_programs',[]) for c in p['commands'] if c['op']=='spawn-path')
            return sorted(values), boss
        if field in ('shape','strategy'):
            return sorted({c[field] for p in project.get('map_programs',[]) for c in p['commands'] if field in c}), False
        if field in ('then_exit','else_exit'):
            mission=next(m for m in project['missions'] if m['id']==program['mission'])
            other=command['else_exit' if field=='then_exit' else 'then_exit']
            return [n for n in range(11,17) if 'native-'+str(n) in mission['exits'] and n!=other], True
        if field=='then_record':
            records=[r for m in project['missions'] for r in m['records']]
            mission=next(m for m in project['missions'] if m['id']==program['mission'])
            resume=next(r for r in mission['records'] if r['id']==program['resume_record'])
            counts={r['id']:0 for r in records}
            for record in records:counts[record['id']]+=1
            return [r['id'] for r in records if counts[r['id']]==1 and r['id']==f"record-{r['offset']:06x}"
                    and resume['offset']<=r['offset'] and resume['offset']//0x8000==r['offset']//0x8000], True
        return None, False

    @staticmethod
    def path_fields(command):
        from program import OPS
        return [{'id':name,'offset':0,'width':width,'signed':signed,'scale':1,
                 'value':command[name],'text':name in ('target','name')}
                for name,width,signed in OPS[command['op']][1] if not name.startswith('@')]

    def populate(self):
        counts=tuple(str(count) for count in sorted(self.doc.project['players']))
        self.player_choice.configure(values=counts)
        if self.player_count.get() not in counts:self.player_count.set(counts[0])
        previous=self.records.selection()
        self.records.delete(*self.records.get_children())
        self.lookup = {}
        self.selected = None
        for mission in self.doc.project['missions']:
            self.records.insert('', 'end', iid=mission['id'], text=mission['id'], open=True)
            for record in mission['records']:
                kind = 'Paths' if record['id'].startswith('path-') else 'Actors' if any(
                    f['id']=='x' for f in record['fields']) else 'Controls'
                if self.filter_kind.get() not in ('All', kind):
                    continue
                searchable = record['id'] + ' ' + ' '.join(f['id'] for f in record['fields'])
                if self.filter_text.get().lower() not in searchable.lower():
                    continue
                key = mission['id'] + '/' + record['id']
                self.lookup[key] = (mission, record)
                self.records.insert(mission['id'], 'end', iid=key, text=record['id'],
                                    values=(', '.join(f['id'] for f in record['fields']) or 'opaque',))
            for program in self.doc.project.get('map_programs',[]):
                if program['mission']!=mission['id']:
                    continue
                group=mission['id']+'/encounter/'+program['id']
                for command in program['commands']:
                    fields=self.encounter_fields(command)
                    kind='Actors' if 'x' in command else 'Controls'
                    searchable=program['id']+' '+command['id']+' '+command['op']+' '+' '.join(f['id'] for f in fields)
                    if self.filter_kind.get() not in ('All',kind) or self.filter_text.get().lower() not in searchable.lower():
                        continue
                    if not self.records.exists(group):
                        self.records.insert(mission['id'],'end',iid=group,text=program['id']+' (authored)',open=True)
                    key=group+'/'+command['id']
                    record={'id':command['id'],'fields':fields,'_program':program,'_command':command}
                    self.lookup[key]=(mission,record)
                    self.records.insert(group,'end',iid=key,text=command['id'],values=(command['op'],))
        for program in self.doc.project.get('programs',[]):
            group='@paths/'+program['id']
            if ('boss_meter' in program and self.filter_kind.get() in ('All','Paths')
                and self.filter_text.get().lower() in (program['id']+' boss meter')):
                self.records.insert('','end',iid=group,text=program['id']+' ('+program['target']+')',open=True)
                key=group+'/@meter'
                self.lookup[key]=(None,{'id':'boss-meter','fields':[],'_meter':program})
                self.records.insert(group,'end',iid=key,text='Boss meter',values=('maximum health',))
            for command in program['commands']:
                fields=self.path_fields(command)
                searchable=program['id']+' '+program['target']+' '+command['id']+' '+command['op']
                if self.filter_kind.get() not in ('All','Paths') or self.filter_text.get().lower() not in searchable.lower():
                    continue
                if not self.records.exists(group):
                    self.records.insert('','end',iid=group,text=program['id']+' ('+program['target']+')',open=True)
                key=group+'/'+command['id']
                record={'id':command['id'],'fields':fields,'_program':program,'_command':command,'_path':True}
                self.lookup[key]=(None,record)
                self.records.insert(group,'end',iid=key,text=command['id'],values=(command['op'],))
        for line in self.doc.project.get('dialogue',[]):
            if self.filter_kind.get() not in ('All','Dialogue') or self.filter_text.get().lower() not in (line['id']+' '+line['text']).lower():
                continue
            if not self.records.exists('@dialogue'):
                self.records.insert('','end',iid='@dialogue',text='Radio dialogue',open=True)
            key='@dialogue/'+line['id']
            record={'id':line['id'],'_dialogue':line,'fields':[]}
            self.lookup[key]=(None,record)
            self.records.insert('@dialogue','end',iid=key,text=line['id'],values=(line['table']+' #'+str(line['index']),))
        if previous and previous[0] in self.lookup:
            self.records.selection_set(previous[0])
        self.check()
        self.select()

    def select(self, event=None):
        from tkinter import ttk
        selection = self.records.selection()
        self.selected = self.lookup.get(selection[0]) if selection else None
        for child in self.fields.winfo_children():
            child.destroy()
        if self.selected:
            mission, record = self.selected
            if '_dialogue' in record:
                record['fields']=[{'id':'text','value':record['_dialogue']['text'],'text':True}]
            if '_meter' in record:
                record['fields']=[{'id':'maximum','value':record['_meter']['boss_meter']}]
            if '_command' in record:
                record['fields']=(self.path_fields if record.get('_path') else self.encounter_fields)(record['_command'])
            for row, field in enumerate(record['fields']):
                ttk.Label(self.fields, text=field['id']).grid(row=row, column=0, sticky='w')
                value = self.tk.StringVar(value=str(field['value']))
                choices=([c['id'] for c in record['_program']['commands']]
                         if field.get('text') and record.get('_path') else None)
                strict=True
                if record.get('_command',{}).get('op')=='weapon' and field['id']=='name':
                    from program import WEAPONS
                    choices=list(WEAPONS)
                if '_command' in record and not record.get('_path'):
                    choices,strict=self.encounter_choices(self.doc.project,record['_program'],record['_command'],field['id'])
                entry = (ttk.Combobox(self.fields, textvariable=value, width=24, state='readonly' if strict else 'normal',values=choices)
                         if choices is not None else ttk.Entry(self.fields, textvariable=value, width=48 if field.get('text') else 16))
                entry.grid(row=row, column=1, padx=8)
                action = lambda f=field,v=value:self.safe(lambda:self.edit(f['id'], v.get() if f.get('text') else int(v.get())))
                ttk.Button(self.fields, text='Apply', command=action).grid(row=row, column=2)
                entry.bind('<Return>', lambda e,fn=action:fn())
        self.draw()

    def edit(self, field, value):
        if self.selected:
            mission, record = self.selected
            if '_dialogue' in record:
                self.doc.change_dialogue(record['id'],value)
            elif '_meter' in record:
                self.doc.change_boss_meter(record['_meter']['id'],value)
            elif record.get('_path'):
                self.doc.change_path(record['_program']['id'],record['_command']['id'],{field:value})
            elif '_command' in record:
                self.doc.change_encounter(record['_program']['id'],record['_command']['id'],{field:value})
            else:
                self.doc.change(mission['id'], record['id'], field, value)
            self.select()
            self.check()

    def draw(self):
        self.canvas.delete('all')
        w, h = self.canvas.winfo_width(), self.canvas.winfo_height()
        self.canvas.create_line(w/2, 0, w/2, h, fill='#536479')
        self.canvas.create_line(0, h/2, w, h/2, fill='#536479')
        if not self.selected:
            return
        _, record = self.selected
        if '_dialogue' in record:
            self.canvas.create_text(w/2,h/2,text=record['_dialogue']['text'],width=max(100,w-40),fill='white')
            return
        values = {f['id']:f['value'] for f in record['fields']}
        if 'x' not in values or 'y' not in values:
            self.canvas.create_text(w/2, h/2+24, text='No actor placement — available native fields are below', fill='white')
            return
        x, y = w/2 + values['x']/8, h/2 + values['y']/8
        self.canvas.create_oval(x-7, y-7, x+7, y+7, fill='#62d6c5', outline='white')
        self.canvas.create_text(w/2, 20, text=f'{record["id"]}   X {values["x"]}   Y {values["y"]}', fill='white')

    def place(self, event):
        if not self.selected:
            return
        mission, record = self.selected
        fields = {f['id']:f for f in record['fields']}
        if 'x' not in fields or 'y' not in fields:
            return
        def action():
            # A placement gesture is one atomic undo operation.
            changes = {'x':(event.x-self.canvas.winfo_width()/2)*8,
                       'y':(event.y-self.canvas.winfo_height()/2)*8}
            values={name:round(value/fields[name]['scale'])*fields[name]['scale'] for name,value in changes.items()}
            if '_command' in record:
                self.doc.change_encounter(record['_program']['id'],record['_command']['id'],values)
            else:
                self.doc.change_many(mission['id'],record['id'],values)
            self.select()
            self.check()
        self.safe(action)

    def undo(self):
        if self.doc:
            self.doc.undo(); self.populate()

    def redo(self):
        if self.doc:
            self.doc.redo(); self.populate()

    def check(self):
        if self.doc:
            patches = compile_patches(self.doc.project, allow_programs=True)
            self.status.set(f'{self.doc.project["title"]} — valid project; {len(patches)} field edits; {len(self.doc.project.get("programs", []))+len(self.doc.project.get("map_programs", []))} authored programs; {len(self.doc.project.get("dialogue", []))} radio lines. '
                            'Native placement, paths, dialogue and route preview; complete encounter coverage is still in development.')

    def save(self, save_as=False):
        from tkinter import filedialog
        if not self.doc:
            return
        path = self.path
        if save_as or path is None:
            selected = filedialog.asksaveasfilename(defaultextension='.json', filetypes=[('Campaign project', '*.json')])
            if not selected:
                return
            path = Path(selected)
        self.doc.save(path)
        self.path = path
        self.status.set(f'Saved {path}')

    def compile(self):
        from tkinter import filedialog
        from native import read_bundle
        from compile import encode
        if not self.doc:
            return
        bundle = filedialog.askopenfilename(title='Select existing asset companion', filetypes=[('Asset companion', '*.BIN')])
        if not bundle:
            return
        output = filedialog.asksaveasfilename(defaultextension='.sfcp', filetypes=[('Campaign pack', '*.sfcp')])
        if not output:
            return
        image, symbols, manifest = read_bundle(bundle, self.doc.project['base']['experience'])
        encoded = encode(self.doc.project, image, manifest, symbols)
        Path(output).write_bytes(encoded)
        self.status.set(f'Compiled {len(encoded)} bytes. Launch: starfox_pc --campaign "{output}"')
        return Path(output).resolve(), Path(bundle).resolve()

    def edit_routes(self):
        if not self.doc:return
        from route_editor import RouteEditor
        return RouteEditor(self)

    def edit_routes_json(self):
        if not self.doc:return
        from tkinter import ttk
        dialog=self.tk.Toplevel(self.window);dialog.title('Campaign routes');dialog.geometry('760x620')
        ttk.Label(dialog,text='Edit entry and mission links. clear is the default exit; native-N selects a native completion signal. null ends the campaign. Existing source records stay attached to their mission IDs. Sentry arenas use kind arena-sentry, an empty start symbol and only clear; applying them makes the campaign two-player only.',wraplength=720,padding=10).pack(fill='x')
        text=self.tk.Text(dialog,wrap='none',undo=True);text.pack(fill='both',expand=True,padx=10)
        value={'entry':self.doc.project['entry'],'missions':[
            {k:m[k] for k in ('id','start_symbol','exits','kind','terrain','interior','boss_program','lock_on','brief','briefing','flight_gates','mechs','ground_entry') if k in m} for m in self.doc.project['missions']]}
        text.insert('1.0',json.dumps(value,indent=2))
        def apply():
            from project import obj
            data=json.loads(text.get('1.0','end'));obj(data,'entry missions','routes')
            self.doc.replace_routes(data['entry'],data['missions']);self.populate();dialog.destroy()
        bar=ttk.Frame(dialog,padding=10);bar.pack(fill='x')
        ttk.Button(bar,text='Validate and apply',command=lambda:self.safe(apply)).pack(side='right')
        ttk.Button(bar,text='Cancel',command=dialog.destroy).pack(side='right',padx=8)

    def edit_steps(self):
        if not self.doc:return
        record=self.selected[1] if self.selected else {}
        if '_command' not in record:
            raise ProjectError('Select an authored encounter or path step, then choose Edit steps.')
        from step_editor import StepEditor
        steps=StepEditor(self,'programs' if record.get('_path') else 'map_programs',record['_program']['id'])
        index=next(i for i,c in enumerate(steps.draft.commands) if c['id']==record['_command']['id'])
        steps.refresh(index)
        return steps

    def new_program(self, kind):
        if not self.doc:return
        from step_editor import StepEditor
        steps=StepEditor(self,kind)
        steps.edit_metadata()
        return steps

    def edit_programs(self, kind='programs'):
        if not self.doc:
            return
        from tkinter import ttk, filedialog
        dialog = self.tk.Toplevel(self.window)
        dialog.title({'programs':'Authored native paths','map_programs':'Authored encounters','dialogue':'Authored radio dialogue','enemy_pools':'Enemy choice pools','supply_pools':'Supply opportunity pools','boss_pools':'Arena boss choice pools'}[kind])
        if self.window.state()=='withdrawn':dialog.withdraw()
        dialog.geometry('760x620')
        help_text=('Edit the program array. Steps have stable IDs and typed operations. PATH_ slots bound authored paths; '
                   'branches target step IDs and every loop needs a positive wait.' if kind=='programs' else
                   'Author waves with spawn-native, spawn-path and wait-distance; wait-native-boss gates supported boss completion. Give every actor a stable ID. '
                   'The target map prefix continues at an imported resume_record; compilation checks symbols and available space.')
        if kind=='dialogue':
            help_text='Edit dialogue IDs, MESSAGES/MESSAGES2 table, index and text. Printable ASCII must fit the original slot; compilation checks capacity. Say commands trigger IDs on channel 1 or 2. Existing portraits and sounds stay attached to their native slots.'
        if kind=='enemy_pools':
            help_text='Define complete model/behavior variants and explicit encounter/actor targets. Only ordinary spawns are eligible; bosses stay separate. Load enemy-pools.json for the example stage, then use Seeded variation to select enemies. Compile and playtest every variant.'
        if kind=='supply_pools':
            help_text='Bind typed supply slots by encounter/actor ID. min_count and max_count bound how many supplies the seed places across those slots. Optional kinds selects bomb, laser and/or wireframe; omit it for legacy bomb-only choices. Disabled slots keep their IDs and travel delays. Counts describe opportunities, not guaranteed inventory gains. Use Seeded variation to choose supplies.'
        if kind=='boss_pools':
            help_text='Define id, arena mission targets, max_cost and variants. Each variant has id, cost and program: null uses the default sentry; otherwise provide 1–8 phase records. Every target receives a boss within the total cost limit. Costs are author estimates, not measured difficulty. Review all alternatives, then use Seeded variation to choose bosses.'
        original=copy.deepcopy(self.doc.project.get(kind,[]))
        ttk.Label(dialog,text=help_text,wraplength=720,padding=10).pack(fill='x')
        text = self.tk.Text(dialog, wrap='none', undo=True)
        text.pack(fill='both', expand=True, padx=10)
        text.insert('1.0', json.dumps(self.doc.project.get(kind, []), indent=2))
        bar = ttk.Frame(dialog, padding=10)
        bar.pack(fill='x')
        def load_program():
            path = filedialog.askopenfilename(title='Load authored program',
                    initialdir=Path(__file__).resolve().parents[2] / 'examples' / 'campaign',
                    filetypes=[('Authored program', '*.json')], parent=dialog)
            if path:
                program = json.loads(Path(path).read_text(encoding='utf-8'))
                text.delete('1.0', 'end')
                text.insert('1.0', json.dumps(program if isinstance(program,list) else [program], indent=2))
        def apply():
            if kind in ('enemy_pools','supply_pools','boss_pools') and self.doc.project.get(kind,[])!=original:
                raise ProjectError('Pools changed while this draft was open. Reopen the pool editor.')
            self.doc.replace_programs(json.loads(text.get('1.0', 'end')), kind)
            self.populate()
            dialog.destroy()
        ttk.Button(bar, text='Load program file', command=lambda:self.safe(load_program)).pack(side='left')
        ttk.Button(bar, text='Validate and apply', command=lambda:self.safe(apply)).pack(side='right')
        ttk.Button(bar, text='Cancel', command=dialog.destroy).pack(side='right', padx=8)

    def preview(self):
        from tkinter import filedialog
        import os
        import subprocess
        if self.resume.get() and (not self.doc or 'native-route' not in self.doc.project['required_mechanics']):
            raise ValueError('Checkpoint resume requires a native-route campaign.')
        compiled = self.compile()
        if not compiled:
            return
        executable = filedialog.askopenfilename(title='Select source-built starfox_pc executable')
        if not executable:
            return
        pack, bundle = compiled
        env = os.environ.copy()
        for key in list(env):
            if key.startswith(('STARFOX_TEST_', 'STARFOX_CAPTURE_')):
                del env[key]
        env['STARFOX_ASSET_BUNDLE'] = str(bundle)
        if self.silent.get():
            env['SDL_AUDIO_DRIVER'] = 'dummy'
            env['SDL_AUDIODRIVER'] = 'dummy'
        if self.hidden.get():
            env.update(STARFOX_TEST_HIDDEN='1', STARFOX_TEST_FRAMES='1800',
                       STARFOX_TEST_UNPACED='1', STARFOX_TEST_DATA_DIRECTORY=str(pack.parent),
                       STARFOX_CAPTURE_PATH=str(pack.with_suffix('.preview.bmp')))
        command = [executable, '--campaign', str(pack)]
        if self.resume.get():
            command.append('--resume')
        else:
            command.extend(['--players',self.player_count.get()])
        subprocess.Popen(command, cwd=Path(executable).parent, env=env,
                         creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
        self.status.set('Preview launched with separate campaign settings.' )

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('project', nargs='?', type=Path)
    args = parser.parse_args()
    import tkinter as tk
    window = tk.Tk()
    Editor(window, args.project)
    window.mainloop()

if __name__ == '__main__':
    main()
