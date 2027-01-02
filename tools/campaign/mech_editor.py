"""Typed persistent-chassis editor; commits into the enclosing route draft."""
import copy
from project import ProjectError
from mechs import FIELDS,validate,cradle_pair,ground_pair

class MechEditor:
    def __init__(self,owner):
        from tkinter import ttk
        self.owner=owner;self.tk=owner.tk;self.mid=owner.loaded;self.mission=owner.draft.mission(self.mid)
        self.sites=copy.deepcopy(self.mission.get('mechs',[]));self.loaded=None;self.snapshot=None;self.entry=copy.deepcopy(self.mission.get('ground_entry'))
        self.window=self.tk.Toplevel(owner.window);self.window.title('Dockable ground bodies - '+self.mid);self.window.geometry('850x680');self.window.transient(owner.window)
        ttk.Label(self.window,text='Persistent mech/tank bodies. XYZ values are world units; negative Y points up. Bodies must rest on terrain. Socket and egress are offsets from the body center. Changes stay in the Routes draft until applied.',wraplength=720,padding=10).pack(fill='x')
        self.rows=ttk.Treeview(self.window,columns=('position','health'),show='tree headings',height=7,selectmode='browse')
        self.rows.heading('#0',text='Body ID');self.rows.heading('position',text='Position XYZ');self.rows.heading('health',text='Hull health');self.rows.pack(fill='x',padx=10)
        self.rows.bind('<<TreeviewSelect>>',lambda event:owner.editor.safe(self.select))
        form=ttk.Frame(self.window,padding=10);form.pack(fill='x');self.values={}
        for row,key in enumerate(('id','health',*FIELDS,'capture_half_extent')):
            ttk.Label(form,text=key.replace('_',' ').title()).grid(row=row,column=0,sticky='w')
            for axis in range(3 if key in FIELDS else 1):
                name=(key,axis);var=self.tk.StringVar();self.values[name]=var
                ttk.Entry(form,textvariable=var,width=14).grid(row=row,column=axis+1,padx=5,pady=2)
        row=8
        self.kind=self.tk.StringVar(value='mech')
        ttk.Label(form,text='Body kind').grid(row=row,column=0,sticky='w')
        ttk.Combobox(form,textvariable=self.kind,values=('mech','tank'),state='readonly',width=14).grid(row=row,column=1)
        self.entry_values=[]
        for p in range(2):
            ttk.Label(form,text=f'P{p+1} entry XYZ (blank = legacy)').grid(row=9+p,column=0,sticky='w')
            self.entry_values.append([])
            for axis in range(3):
                var=self.tk.StringVar(value=str(self.entry[p][axis]) if self.entry else '')
                self.entry_values[p].append(var);ttk.Entry(form,textvariable=var,width=14).grid(row=9+p,column=axis+1)
        actions=ttk.Frame(self.window,padding=10);actions.pack(fill='x')
        for label,method in (('Add body',self.add),('Update body',self.update),('Delete body',self.delete),('Mech pair',self.preset),('Mixed pair',self.ground_preset),('Store layout',self.store),('Remove layout',self.remove_all),('Cancel',self.close)):
            ttk.Button(actions,text=label,command=lambda fn=method:owner.editor.safe(fn)).pack(side='left',padx=2)
        self.fill(cradle_pair()[0]);self.refresh();self.window.protocol('WM_DELETE_WINDOW',self.close);self.window.grab_set()
    def state(self):return tuple(v.get() for v in self.values.values())+(self.kind.get(),)
    def pending(self):return self.snapshot is not None and self.state()!=self.snapshot
    def fill(self,site):
        self.kind.set(site.get('kind','mech'))
        for (key,axis),var in self.values.items():var.set(str(site[key][axis] if key in FIELDS else site[key]))
        self.snapshot=self.state()
    def refresh(self):
        self.rows.delete(*self.rows.get_children());self.loaded=None
        for i,s in enumerate(self.sites):self.rows.insert('','end',iid=str(i),text=str(s['id']),values=(', '.join(map(str,s['position'])),s['health']))
    def select(self):
        selected=self.rows.selection()
        if not selected:return
        index=int(selected[0])
        if index==self.loaded:return
        if self.pending():
            if self.loaded is not None:self.rows.selection_set(str(self.loaded))
            else:self.rows.selection_remove(*selected)
            raise ProjectError('Add or update the edited body before changing selection.')
        self.loaded=index;self.fill(self.sites[index])
    def upsert(self,update):
        if update and self.loaded is None:raise ProjectError('Select a body to update.')
        try:
            site={key:[int(self.values[(key,i)].get()) for i in range(3)] if key in FIELDS else int(self.values[(key,0)].get()) for key in ('id','health',*FIELDS,'capture_half_extent')}
        except ValueError:raise ProjectError('Mech fields must be integers.')
        candidate=copy.deepcopy(self.sites)
        if update:candidate[self.loaded]=site
        else:candidate.append(site)
        if self.kind.get()=='tank' or (update and 'kind' in self.sites[self.loaded]):site['kind']=self.kind.get()
        candidate[self.loaded if update else -1]=site
        mission=copy.deepcopy(self.mission);entry=self.read_entry()
        if entry is None:mission.pop('ground_entry',None)
        else:mission['ground_entry']=entry
        validate(candidate,mission);self.sites=sorted(candidate,key=lambda s:s['id']);self.snapshot=self.state();self.refresh()
    def add(self):self.upsert(False)
    def update(self):self.upsert(True)
    def delete(self):
        if self.pending():raise ProjectError('Store the edited body before deleting a row.')
        if self.loaded is not None:self.sites.pop(self.loaded);self.refresh()
    def preset(self):
        if self.pending():raise ProjectError('Store the edited body before replacing the layout.')
        sites=cradle_pair();mission=copy.deepcopy(self.mission);mission.pop('ground_entry',None);validate(sites,mission);self.sites=sites
        for row in self.entry_values:
            for var in row:var.set('')
        self.refresh()
    def read_entry(self):
        values=[v.get().strip() for row in self.entry_values for v in row]
        if not any(values):return None
        try:return [[int(v.get()) for v in row] for row in self.entry_values]
        except ValueError:raise ProjectError('Provide all six integer entry coordinates, or leave all blank.')
    def ground_preset(self):
        if self.pending():raise ProjectError('Store the edited body before replacing the layout.')
        sites,entry=ground_pair();mission=copy.deepcopy(self.mission);mission['ground_entry']=entry;validate(sites,mission)
        self.sites=sites
        for p in range(2):
            for axis in range(3):self.entry_values[p][axis].set(str(entry[p][axis]))
        self.refresh()
    def store(self):
        if self.pending():raise ProjectError('Add or update the edited body before storing the layout.')
        entry=self.read_entry()
        if self.sites and entry is not None:self.owner.draft.set_ground(self.mid,self.sites,entry)
        else:
            previous=copy.deepcopy(self.owner.draft.mission(self.mid))
            self.owner.draft.mission(self.mid).pop('ground_entry',None)
            try:self.owner.draft.set_mechs(self.mid,self.sites or None)
            except Exception:
                self.owner.draft.mission(self.mid).clear();self.owner.draft.mission(self.mid).update(previous);raise
        self.owner.message.set('Mech layout stored in draft. Validate and apply to update the project.');self.close()
    def remove_all(self):
        self.owner.draft.set_mechs(self.mid,None);self.owner.message.set('Mech layout removed from draft.');self.close()
    def close(self):self.window.destroy();self.owner.restore_grab()
