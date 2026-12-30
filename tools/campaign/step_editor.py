"""Structured draft editing for authored encounter and path commands."""
import copy
from project import ProjectError, ident

MAP_OPERANDS = {
    'spawn-native': 'x y z delay shape strategy',
    'spawn-path': 'x y z delay shape path health damage',
    'spawn-path-boss': 'x y z delay shape path health damage',
    'wait-distance': 'distance', 'wait-native-boss': 'boss',
    'wait-path-boss': 'boss', 'say': 'dialogue channel',
    'branch-byte': 'field equals then_record',
    'finish-branch': 'field equals then_exit else_exit',
}
TEXT_FIELDS = {'shape','strategy','path','boss','dialogue','field','then_record','target','name'}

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
              'channel':1,'then_exit':11,'else_exit':12}
    if operation in ('set-health','if-health-at-most'):defaults['value']=1
    old=previous or {}
    return dict(id=command_id,op=operation,**{key:old.get(key,defaults.get(key,0))
                for key in operands(kind,operation)})

class CommandDraft:
    """Incomplete drafts never mutate the document or its undo history."""
    def __init__(self, document, kind, program_id):
        operations(kind)
        self.document,self.kind=document,kind
        self.original=copy.deepcopy(document.project.get(kind,[]))
        self.programs=copy.deepcopy(self.original)
        self.program=next(p for p in self.programs if p['id']==program_id)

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
            reference='target' if self.kind=='programs' else 'boss'
            for step in self.commands:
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
        self.document.replace_programs(self.programs,self.kind)

class StepEditor:
    def __init__(self, editor, kind, program_id):
        from tkinter import ttk
        self.editor=editor;self.tk=editor.tk
        self.draft=CommandDraft(editor.doc,kind,program_id)
        self.window=self.tk.Toplevel(editor.window)
        self.window.title('Edit steps — '+program_id)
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
        for title,action in [('New step',self.new),('Store step',self.store),('Delete',self.delete),
                             ('Move up',lambda:self.move(-1)),('Move down',lambda:self.move(1))]:
            ttk.Button(bar,text=title,command=lambda fn=action:editor.safe(fn)).pack(side='top',fill='x',pady=2)
        self.message=self.tk.StringVar(value='Select a step to edit. New steps are inserted after the selection.')
        ttk.Label(self.window,textvariable=self.message,wraplength=880,padding=10).pack(fill='x')
        bottom=ttk.Frame(self.window,padding=10);bottom.pack(fill='x')
        ttk.Button(bottom,text='Validate and apply',command=lambda:editor.safe(self.apply)).pack(side='right')
        ttk.Button(bottom,text='Cancel',command=self.window.destroy).pack(side='right',padx=8)
        self.new_after=None
        self.refresh(0 if self.draft.commands else None)
        self.window.grab_set()

    def index(self):
        selected=self.steps.selection()
        return int(selected[0]) if selected else None

    def refresh(self, index):
        self.steps.delete(*self.steps.get_children())
        for i,command in enumerate(self.draft.commands):
            self.steps.insert('','end',iid=str(i),text=command['id'],values=(command['op'],))
        if index is not None:self.steps.selection_set(str(index));self.steps.see(str(index))
        self.select()

    def select(self):
        index=self.index()
        if index is None:return
        command=self.draft.commands[index]
        self.new_after=None
        self.step_id.set(command['id']);self.operation.set(command['op']);self.fields(command)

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
        index=self.index()
        self.new_after=len(self.draft.commands) if index is None else index+1
        self.steps.selection_remove(*self.steps.selection())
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
        index=self.index()
        if index is None:return
        self.draft.remove(index);self.refresh(min(index,len(self.draft.commands)-1) if self.draft.commands else None)
        self.message.set('Step removed from draft. Repair any references before applying.')

    def move(self, delta):
        index=self.index()
        if index is not None:self.refresh(self.draft.move(index,delta))

    def apply(self):
        # Unstored form edits must never be silently discarded by Apply.
        index=self.index()
        if self.new_after is not None or index is not None:self.store()
        self.draft.apply();self.editor.populate();self.window.destroy()
