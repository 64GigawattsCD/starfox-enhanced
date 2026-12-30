"""Structured draft editing for authored encounter and path commands."""
import copy
from project import ProjectError, ident

MAP_OPERANDS = {
    'spawn-pickup': 'x y z delay kind',
    'spawn-native': 'x y z delay shape strategy',
    'spawn-path': 'x y z delay shape path health damage',
    'spawn-path-boss': 'x y z delay shape path health damage',
    'spawn-boss-component': 'x y z delay shape path health damage slot',
    'wait-boss-components': 'left right',
    'wait-distance': 'distance', 'wait-native-boss': 'boss',
    'wait-path-boss': 'boss', 'say': 'dialogue channel',
    'branch-byte': 'field equals then_record',
    'finish-branch': 'field equals then_exit else_exit',
}
TEXT_FIELDS = {'shape','strategy','path','boss','dialogue','field','then_record','target','name','left','right','kind'}

def operations(kind):
    if kind=='programs':
        from program import OPS
        return list(OPS)
    if kind=='map_programs':return list(MAP_OPERANDS)
    raise ProjectError('Select an authored encounter or path')

def operands(kind, operation):
    if operation not in operations(kind):raise ProjectError('Unknown command operation')
    if kind=='programs':
        from program import OPS
        return [name for name,_,_ in OPS[operation][1] if not name.startswith('@')]
    return MAP_OPERANDS[operation].split()

def new_command(kind, operation, command_id, previous=None):
    defaults={'shape':'SHAPE_NAME','strategy':'STRATEGY_NAME','path':'PATH_NAME',
              'boss':'boss','dialogue':'radio','field':'players','then_record':'record-000000',
              'target':'step','name':'relslowelaser','health':1,'distance':1,'ticks':1,
              'channel':1,'then_exit':11,'else_exit':12,'kind':'bomb'}
    defaults.update(left='left-component',right='right-component')
    if operation in ('set-health','if-health-at-most'):defaults['value']=1
    old=previous or {}
    return dict(id=command_id,op=operation,**{key:old.get(key,defaults.get(key,0))
                for key in operands(kind,operation)})

class CommandDraft:
    """Incomplete drafts never mutate the document or its undo history."""
    def __init__(self, document, kind, program_id=None):
        operations(kind)
        self.document,self.kind=document,kind
        self.original=copy.deepcopy(document.project.get(kind,[]))
        self.programs=copy.deepcopy(self.original)
        self.original_encounters=copy.deepcopy(document.project.get('map_programs',[]))
        self.original_pools=copy.deepcopy(document.project.get('enemy_pools',[]))
        self.pools=copy.deepcopy(self.original_pools)
        self.original_supplies=copy.deepcopy(document.project.get('supply_pools',[]))
        self.supplies=copy.deepcopy(self.original_supplies)
        self.original_target=None
        if program_id is None:
            ids={p['id'] for category in ('programs','map_programs') for p in document.project.get(category,[])}
            index=1
            while 'program-'+str(index) in ids:index+=1
            self.program={'format_version':1,'id':'program-'+str(index),'target':'PATH_NAME' if kind=='programs' else 'MAP_NAME',
                          'commands':[{'id':'entry','op':'end'}] if kind=='programs' else [{'id':'entry','op':'wait-distance','distance':1}]}
            if kind=='map_programs':
                mission=next(m for m in document.project['missions'] if m['id']==document.project['entry'])
                records=self.continuations(mission)
                self.program.update(mission=mission['id'],resume_record=records[0] if records else '')
            self.programs.append(self.program)
        else:
            self.program=next(p for p in self.programs if p['id']==program_id)
            self.original_target=self.program['target']

    @staticmethod
    def continuations(mission):
        return [r['id'] for r in mission['records'] if r['id']==f"record-{r['offset']:06x}"]

    def metadata(self, values):
        allowed={'id','target','defeat_signal','boss_meter','boss_component'} if self.kind=='programs' else {'id','target','mission','resume_record'}
        if set(values)-allowed:raise ProjectError('Unsupported program metadata')
        if self.kind=='map_programs' and 'id' in values and values['id']!=self.program['id']:
            for pool in self.pools+self.supplies:
                for target in pool['targets']:
                    if target['encounter']==self.program['id']:target['encounter']=values['id']
        for key,value in values.items():
            if value is None:self.program.pop(key,None)
            else:self.program[key]=value

    @property
    def commands(self):return self.program['commands']

    def fresh_id(self):
        ids={command['id'] for command in self.commands}
        index=1
        while 'step-'+str(index) in ids:index+=1
        return 'step-'+str(index)

    def check_id(self, command, replacing=None):
        ident(command['id'],'step.id')
        if any(c['id']==command['id'] and i!=replacing for i,c in enumerate(self.commands)):
            raise ProjectError('Duplicate step ID: '+command['id'])

    def insert(self, index, command):
        self.check_id(command)
        if not 0<=index<=len(self.commands):raise ProjectError('Invalid insertion position')
        self.commands.insert(index,copy.deepcopy(command))

    def update(self, index, command):
        self.check_id(command,index)
        old=self.commands[index]['id']
        self.commands[index]=copy.deepcopy(command)
        if command['id']!=old:
            if self.kind=='map_programs':
                for pool in self.pools+self.supplies:
                    for target in pool['targets']:
                        if target=={'encounter':self.program['id'],'actor':old}:target['actor']=command['id']
            for step in self.commands:
                for reference in (('target',) if self.kind=='programs' else ('boss','left','right')):
                    if step.get(reference)==old:step[reference]=command['id']

    def remove(self, index):
        # Dangling references remain visible until the author repairs the draft.
        self.commands.pop(index)

    def move(self, index, delta):
        target=index+delta
        if not 0<=target<len(self.commands):return index
        self.commands.insert(target,self.commands.pop(index))
        return target

    def apply(self):
        if self.document.project.get(self.kind,[])!=self.original:
            raise ProjectError('Programs changed while this draft was open. Reopen the step editor.')
        from editor import MISSING
        project=self.document.project
        changes=[]
        pools=copy.deepcopy(self.pools)
        if self.programs!=self.original:
            changes.append((project,self.kind,project.get(self.kind,MISSING),copy.deepcopy(self.programs)))
        if self.kind=='programs' and self.original_target is not None and self.program['target']!=self.original_target:
            if project.get('map_programs',[])!=self.original_encounters:
                raise ProjectError('Encounters changed while this draft was open. Reopen before changing the path slot.')
            if sum(p['target']==self.original_target for p in self.original)!=1:
                raise ProjectError('Cannot retarget an ambiguous path slot')
            encounters=copy.deepcopy(self.original_encounters)
            for program in encounters:
                for command in program['commands']:
                    if command['op'] in ('spawn-path','spawn-path-boss','spawn-boss-component') and command['path']==self.original_target:
                        command['path']=self.program['target']
            if encounters!=self.original_encounters:
                changes.append((project,'map_programs',project['map_programs'],encounters))
            for pool in pools:
                for variant in pool['variants']:
                    if variant.get('path')==self.original_target:variant['path']=self.program['target']
        if pools!=self.original_pools:
            if project.get('enemy_pools',[])!=self.original_pools:
                raise ProjectError('Enemy pools changed while this draft was open. Reopen the step editor.')
            changes.append((project,'enemy_pools',project.get('enemy_pools',MISSING),pools))
        if self.supplies!=self.original_supplies:
            if project.get('supply_pools',[])!=self.original_supplies:
                raise ProjectError('Supply pools changed while this draft was open. Reopen the step editor.')
            changes.append((project,'supply_pools',project.get('supply_pools',MISSING),copy.deepcopy(self.supplies)))
        capability='native-path-program' if self.kind=='programs' else 'native-map-program'
        mechanics=list(project['required_mechanics'])
        if self.programs and capability not in mechanics:mechanics.append(capability)
        if self.kind=='map_programs' and any(c.get('op')=='spawn-pickup' for p in self.programs for c in p['commands']):
            if not any(m in mechanics for m in ('ex-bomb-collector','ex-player-pickups')):mechanics.append('ex-bomb-collector')
        if mechanics!=project['required_mechanics']:
            changes.append((project,'required_mechanics',project['required_mechanics'],mechanics))
        self.document.commit(changes)

class StepEditor:
    def __init__(self, editor, kind, program_id=None):
        from tkinter import ttk
        self.editor=editor;self.tk=editor.tk
        self.draft=CommandDraft(editor.doc,kind,program_id)
        self.window=self.tk.Toplevel(editor.window)
        self.window.title('Edit steps — '+self.draft.program['id'])
        self.window.geometry('920x720')
        self.window.transient(editor.window)
        ttk.Label(self.window,text='Edit a draft, then validate and apply the whole program. Renaming a step updates its local branch or boss references. '
                  'Deleting or moving steps can require repairs before applying. Cancel leaves the project unchanged.',
                  wraplength=880,padding=10).pack(fill='x')
        pane=ttk.Panedwindow(self.window,orient='horizontal');pane.pack(fill='both',expand=True,padx=10)
        left=ttk.Frame(pane);right=ttk.Frame(pane);pane.add(left,weight=1);pane.add(right,weight=2)
        self.steps=ttk.Treeview(left,columns=('op',),show='tree headings',selectmode='browse')
        self.steps.heading('#0',text='Step ID');self.steps.heading('op',text='Operation')
        self.steps.column('#0',width=150);self.steps.column('op',width=160)
        scroll=ttk.Scrollbar(left,orient='vertical',command=self.steps.yview)
        self.steps.configure(yscrollcommand=scroll.set);scroll.pack(side='right',fill='y');self.steps.pack(fill='both',expand=True)
        self.steps.bind('<<TreeviewSelect>>',lambda event:self.select())
        self.step_id=self.tk.StringVar();self.operation=self.tk.StringVar(value=operations(kind)[0])
        ttk.Label(right,text='Step ID').pack(anchor='w');ttk.Entry(right,textvariable=self.step_id).pack(fill='x')
        ttk.Label(right,text='Operation').pack(anchor='w')
        choice=ttk.Combobox(right,textvariable=self.operation,values=operations(kind),state='readonly')
        choice.pack(fill='x');choice.bind('<<ComboboxSelected>>',lambda event:self.fields())
        self.form=ttk.Frame(right,padding=(0,10));self.form.pack(fill='x')
        self.values={}
        bar=ttk.Frame(right);bar.pack(fill='x')
        for title,action in [('New step',self.new),('Store step',self.store),('Revert form',self.revert_form),('Delete',self.delete),
                             ('Move up',lambda:self.move(-1)),('Move down',lambda:self.move(1))]:
            ttk.Button(bar,text=title,command=lambda fn=action:editor.safe(fn)).pack(side='top',fill='x',pady=2)
        self.message=self.tk.StringVar(value='Select a step to edit. New steps are inserted after the selection.')
        ttk.Label(self.window,textvariable=self.message,wraplength=880,padding=10).pack(fill='x')
        bottom=ttk.Frame(self.window,padding=10);bottom.pack(fill='x')
        ttk.Button(bottom,text='Program metadata',command=lambda:editor.safe(self.edit_metadata)).pack(side='left')
        ttk.Button(bottom,text='Validate and apply',command=lambda:editor.safe(self.apply)).pack(side='right')
        ttk.Button(bottom,text='Cancel',command=self.window.destroy).pack(side='right',padx=8)
        self.new_after=None
        self.loaded_index=None;self.form_snapshot=None
        self.refresh(0 if self.draft.commands else None)
        self.window.grab_set()

    def index(self):
        selected=self.steps.selection()
        return int(selected[0]) if selected else None

    def refresh(self, index):
        self.loaded_index=None;self.form_snapshot=None;self.new_after=None
        self.steps.delete(*self.steps.get_children())
        for i,command in enumerate(self.draft.commands):
            self.steps.insert('','end',iid=str(i),text=command['id'],values=(command['op'],))
        if index is not None:self.steps.selection_set(str(index));self.steps.see(str(index))
        self.select()

    def select(self):
        index=self.index()
        if index is None:return
        if index==self.loaded_index:return
        if self.dirty_form():
            if self.loaded_index is not None:self.steps.selection_set(str(self.loaded_index))
            else:self.steps.selection_remove(*self.steps.selection())
            self.message.set('Store this step or Revert form before selecting another step.')
            return
        command=self.draft.commands[index]
        self.new_after=None
        self.step_id.set(command['id']);self.operation.set(command['op']);self.fields(command)
        self.loaded_index=index;self.form_snapshot=self.form_state()

    def form_state(self):
        return (self.step_id.get(),self.operation.get(),{k:v.get() for k,v in self.values.items()})

    def dirty_form(self):
        return self.new_after is not None or (self.form_snapshot is not None and self.form_state()!=self.form_snapshot)

    def revert_form(self):
        index=self.loaded_index
        if index is None and self.draft.commands:
            index=max(0,min((self.new_after or 1)-1,len(self.draft.commands)-1))
        self.refresh(index)
        self.message.set('Form restored from the draft.')

    def fields(self, previous=None):
        from tkinter import ttk
        from editor import Editor
        for child in self.form.winfo_children():child.destroy()
        command=new_command(self.draft.kind,self.operation.get(),self.step_id.get(),previous)
        self.values={}
        for row,key in enumerate(operands(self.draft.kind,command['op'])):
            ttk.Label(self.form,text=key).grid(row=row,column=0,sticky='w')
            variable=self.tk.StringVar(value=str(command[key]));self.values[key]=variable
            choices=None
            if self.draft.kind=='programs':
                if key=='target':choices=[c['id'] for c in self.draft.commands]
                if key=='name':
                    from program import WEAPONS
                    choices=list(WEAPONS)
            else:
                choices,_=Editor.encounter_choices(self.editor.doc.project,self.draft.program,command,key)
            # Draft references may be forward declarations, so suggestions stay editable.
            entry=(ttk.Combobox(self.form,textvariable=variable,values=choices,width=32) if choices is not None
                   else ttk.Entry(self.form,textvariable=variable,width=32))
            entry.grid(row=row,column=1,sticky='ew',padx=8,pady=2)

    def new(self):
        if self.dirty_form():self.store()
        index=self.index()
        self.new_after=len(self.draft.commands) if index is None else index+1
        self.steps.selection_remove(*self.steps.selection())
        self.loaded_index=None;self.form_snapshot=None
        self.step_id.set(self.draft.fresh_id())
        self.fields()
        self.message.set('New step: choose its operation and operands, then Store step.')

    def store(self):
        command={'id':self.step_id.get(),'op':self.operation.get()}
        for key,variable in self.values.items():
            command[key]=variable.get() if key in TEXT_FIELDS else int(variable.get())
        if self.new_after is not None:
            index=self.new_after;self.draft.insert(index,command)
        else:
            index=self.index()
            if index is None:raise ProjectError('Select a step or choose New step')
            self.draft.update(index,command)
        self.new_after=None;self.refresh(index)
        self.message.set('Step stored in draft. Validate and apply to update the project.')

    def delete(self):
        if self.new_after is not None:
            self.revert_form();return
        index=self.index()
        if index is None:return
        self.draft.remove(index);self.refresh(min(index,len(self.draft.commands)-1) if self.draft.commands else None)
        self.message.set('Step removed from draft. Repair any references before applying.')

    def move(self, delta):
        if self.dirty_form():self.store()
        index=self.index()
        if index is not None:self.refresh(self.draft.move(index,delta))

    def apply(self):
        # Unstored form edits must never be silently discarded by Apply.
        index=self.index()
        if self.new_after is not None or index is not None:self.store()
        self.draft.apply();self.editor.populate();self.window.destroy()

    def edit_metadata(self):
        self.metadata_dialog=MetadataEditor(self)
        return self.metadata_dialog

class MetadataEditor:
    """Metadata edits stay in the enclosing command draft until it is applied."""
    def __init__(self, steps):
        from tkinter import ttk
        self.steps=steps;self.values={}
        tk=steps.tk;program=steps.draft.program
        self.window=tk.Toplevel(steps.window);self.window.title('Program metadata')
        self.window.transient(steps.window)
        self.window.protocol('WM_DELETE_WINDOW',self.close)
        form=ttk.Frame(self.window,padding=12);form.pack(fill='both',expand=True)
        keys=['id','target']+(['defeat_signal','boss_meter','boss_component'] if steps.draft.kind=='programs' else ['mission','resume_record'])
        self.widgets={}
        for row,key in enumerate(keys):
            ttk.Label(form,text=key).grid(row=row,column=0,sticky='w',pady=5)
            value=tk.BooleanVar(value=program.get(key,False)) if key=='defeat_signal' else tk.StringVar(value=str(program.get(key,'')))
            self.values[key]=value
            choices=None
            if key=='mission':choices=[m['id'] for m in steps.editor.doc.project['missions']]
            if key=='resume_record':choices=[]
            widget=(ttk.Checkbutton(form,variable=value) if key=='defeat_signal' else
                    ttk.Combobox(form,textvariable=value,values=choices,state='readonly',width=40) if choices is not None else
                    ttk.Entry(form,textvariable=value,width=42))
            self.widgets[key]=widget;widget.grid(row=row,column=1,sticky='ew',padx=10,pady=5)
        if 'mission' in self.values:
            self.widgets['mission'].bind('<<ComboboxSelected>>',lambda event:self.continuations())
            self.continuations()
        help_text=('Target is an exported PATH_ slot. A changed slot retargets authored actor references when the draft is applied. '
                   'Boss meter is optional: leave blank to disable, or use 1–127 with defeat signal and a routed campaign. '
                   'For paired components, set boss_component to slot 0 or 1; leave blank for a single actor.'
                   if steps.draft.kind=='programs' else
                   'Target is the native map prefix to replace. Choose its mission and an imported continuation after the prefix. '
                   'Compilation checks the native bank and available space.')
        ttk.Label(form,text=help_text,wraplength=480).grid(row=len(keys),column=0,columnspan=2,pady=10)
        bar=ttk.Frame(self.window,padding=12);bar.pack(fill='x')
        ttk.Button(bar,text='Store metadata',command=lambda:steps.editor.safe(self.store)).pack(side='right')
        ttk.Button(bar,text='Cancel',command=self.close).pack(side='right',padx=8)
        self.window.grab_set()

    def continuations(self):
        mission=next(m for m in self.steps.editor.doc.project['missions'] if m['id']==self.values['mission'].get())
        choices=CommandDraft.continuations(mission)
        self.widgets['resume_record'].configure(values=choices)
        if self.values['resume_record'].get() not in choices:self.values['resume_record'].set(choices[0] if choices else '')

    def store(self):
        values={key:value.get() for key,value in self.values.items()}
        if 'defeat_signal' in values:
            values['defeat_signal']=True if values['defeat_signal'] else None
            values['boss_meter']=int(values['boss_meter']) if values['boss_meter'] else None
            values['boss_component']=int(values['boss_component']) if values['boss_component'] else None
        self.steps.draft.metadata(values)
        self.steps.window.title('Edit steps — '+self.steps.draft.program['id'])
        self.steps.message.set('Metadata stored in draft. Validate and apply to update the project.')
        self.close()

    def close(self):
        self.window.destroy();self.steps.window.grab_set()
