"""Typed flight-gate dialog; changes stay in the enclosing route draft."""
import copy
from project import ProjectError
from flight_gates import validate

FIELDS=('distance','x','y','half_width','half_height')

class GateEditor:
    def __init__(self, owner):
        from tkinter import ttk
        self.owner=owner;self.tk=owner.tk;self.mid=owner.loaded
        self.mission=owner.draft.mission(self.mid)
        self.window=self.tk.Toplevel(owner.window);self.window.title('Flight gates - '+self.mid)
        self.window.geometry('800x600');self.window.transient(owner.window)
        old=copy.deepcopy(self.mission.get('flight_gates',{}));self.gates=old.get('gates',[])
        records=[r['id'] for r in self.mission['records'] if len(r['source'])==6 and r['source'][:2].lower()=='12']
        self.programs={p['id']:p for p in owner.draft.encounters if p['mission']==self.mid}
        self.mode=self.tk.StringVar(value='Encounter wait' if 'origin_program' in old or not records else 'Imported wait')
        self.record=self.tk.StringVar(value=old.get('origin_record',next(iter(records),'')))
        self.program=self.tk.StringVar(value=old.get('origin_program',next(iter(self.programs),'')))
        self.command=self.tk.StringVar(value=old.get('origin_command',''))
        self.completion_exit=self.tk.StringVar(value=old.get('completion_exit','(Native route)'))
        self.maximum_step=self.tk.StringVar(value=str(old.get('maximum_step',512)))
        form=ttk.Frame(self.window,padding=10);form.pack(fill='x')
        self.choices={}
        for row,(label,var,values) in enumerate([
            ('Origin type',self.mode,['Imported wait','Encounter wait']),
            ('Imported record',self.record,records),('Encounter',self.program,list(self.programs)),
            ('Wait command',self.command,[]) ]):
            ttk.Label(form,text=label).grid(row=row,column=0,sticky='w')
            combo=ttk.Combobox(form,textvariable=var,values=values,state='readonly',width=50)
            combo.grid(row=row,column=1,sticky='ew');self.choices[label]=combo
        self.choices['Origin type'].bind('<<ComboboxSelected>>',lambda e:self.origins())
        self.choices['Encounter'].bind('<<ComboboxSelected>>',lambda e:self.origins(True))
        ttk.Label(form,text='Maximum source step').grid(row=4,column=0,sticky='w')
        ttk.Entry(form,textvariable=self.maximum_step,width=12).grid(row=4,column=1,sticky='w')
        ttk.Label(form,text='When all gates clear').grid(row=5,column=0,sticky='w')
        ttk.Combobox(form,textvariable=self.completion_exit,values=['(Native route)']+[e for e in self.mission['exits'] if e!='clear'],state='readonly',width=50).grid(row=5,column=1,sticky='ew')
        ttk.Label(self.window,text='Distance and X/Y use native world units. Width/height are half apertures.\n'
            'Store this draft, then Validate and apply in Routes. Compiling verifies the native origin.',padding=10).pack(fill='x')
        table_frame=ttk.Frame(self.window);table_frame.pack(fill='both',expand=True,padx=10)
        self.table=ttk.Treeview(table_frame,columns=FIELDS,show='headings',selectmode='browse',height=10)
        for field in FIELDS:self.table.heading(field,text=field.replace('_',' ').title());self.table.column(field,width=125)
        scroll=ttk.Scrollbar(table_frame,orient='vertical',command=self.table.yview)
        self.table.configure(yscrollcommand=scroll.set);scroll.pack(side='right',fill='y')
        self.table.pack(fill='both',expand=True)
        self.values={field:self.tk.StringVar(value=str(value)) for field,value in zip(FIELDS,[500,0,0,128,128])}
        cells=ttk.Frame(self.window,padding=10);cells.pack(fill='x')
        for col,field in enumerate(FIELDS):
            ttk.Label(cells,text=field.replace('_',' ').title()).grid(row=0,column=col)
            ttk.Entry(cells,textvariable=self.values[field],width=13).grid(row=1,column=col,padx=3)
        self.loaded=None;self.snapshot=self.row_state();self.refreshing=False
        self.table.bind('<<TreeviewSelect>>',lambda e:owner.editor.safe(self.select))
        buttons=ttk.Frame(self.window,padding=10);buttons.pack(fill='x')
        for label,fn in [('Add gate',self.add),('Update selected',self.update),('Delete selected',self.delete),
                         ('Store gates',self.store),('Remove all gates',self.remove_all),('Cancel',self.close)]:
            ttk.Button(buttons,text=label,command=lambda action=fn:owner.editor.safe(action)).pack(side='left',padx=2)
        self.window.protocol('WM_DELETE_WINDOW',self.close)
        self.origins();self.refresh();self.window.grab_set()

    def origins(self, changed=False):
        imported=self.mode.get()=='Imported wait'
        self.choices['Imported record'].configure(state='readonly' if imported else 'disabled')
        self.choices['Encounter'].configure(state='disabled' if imported else 'readonly')
        self.choices['Wait command'].configure(state='disabled' if imported else 'readonly')
        commands=[c['id'] for c in self.programs.get(self.program.get(),{}).get('commands',[]) if c['op']=='wait-distance']
        self.choices['Wait command'].configure(values=commands)
        if changed or not self.command.get():self.command.set(next(iter(commands),''))

    def row_state(self):return tuple(v.get() for v in self.values.values())
    def pending(self):return self.row_state()!=self.snapshot
    def plan(self, gates=None):
        try:step=int(self.maximum_step.get())
        except ValueError:raise ProjectError('Maximum source step must be an integer.')
        origin={'origin_record':self.record.get()} if self.mode.get()=='Imported wait' else {
            'origin_program':self.program.get(),'origin_command':self.command.get()}
        if self.completion_exit.get()!='(Native route)':origin['completion_exit']=self.completion_exit.get()
        return dict(format_version=1,maximum_step=step,gates=copy.deepcopy(self.gates if gates is None else gates),**origin)

    def refresh(self):
        self.refreshing=True
        self.table.delete(*self.table.get_children())
        for i,gate in enumerate(self.gates):self.table.insert('','end',iid=str(i),values=[gate[k] for k in FIELDS])
        self.loaded=None;self.snapshot=self.row_state();self.refreshing=False

    def select(self):
        selected=self.table.selection()
        if self.refreshing or not selected:return
        index=int(selected[0])
        if index==self.loaded:return
        if self.pending():
            self.table.selection_remove(*selected)
            if self.loaded is not None:self.table.selection_set(str(self.loaded))
            raise ProjectError('Add or update the edited gate before selecting another row.')
        self.loaded=index
        for key,value in self.gates[index].items():self.values[key].set(str(value))
        self.snapshot=self.row_state()

    def upsert(self, update):
        if update and self.loaded is None:raise ProjectError('Select a gate to update.')
        try:gate={key:int(value.get()) for key,value in self.values.items()}
        except ValueError:raise ProjectError('Gate fields must be integers.')
        candidate=copy.deepcopy(self.gates)
        if update:candidate[self.loaded]=gate
        else:candidate.append(gate)
        candidate.sort(key=lambda g:g['distance'])
        validate(self.plan(candidate));self.gates=candidate
        self.values['distance'].set(str(gate['distance']+500));self.refresh()
    def add(self):self.upsert(False)
    def update(self):self.upsert(True)
    def delete(self):
        if self.pending():raise ProjectError('Add or update the edited gate before deleting a row.')
        if self.loaded is not None:self.gates.pop(self.loaded);self.refresh()
    def store(self):
        if self.pending():raise ProjectError('Add or update the edited gate before storing the plan.')
        self.owner.draft.set_flight_gates(self.mid,self.plan())
        self.owner.message.set('Flight gates stored in draft. Validate and apply to update the project.');self.close()
    def remove_all(self):
        self.owner.draft.set_flight_gates(self.mid,None)
        self.owner.message.set('Flight gates removed from draft. Validate and apply to update the project.');self.close()
    def close(self):self.window.destroy();self.owner.restore_grab()
