"""Typed weak-point form; changes stay local until the enclosing boss draft stores."""
import copy
from project import ProjectError
from arena_boss import validate_program


def edit_weak_points(owner,parent,initial,phases,on_store):
    from tkinter import ttk
    tk=owner.tk;points=copy.deepcopy(initial)
    dialog=tk.Toplevel(parent);dialog.title('Boss weak points');dialog.geometry('760x440');dialog.transient(parent)
    ttk.Label(dialog,text='Up to four non-overlapping shield parts. All must be destroyed to expose the core. '
        'IDs 1-65535; health 1-1024; radius 16-96; XYZ offsets -512 to 512 world units. '
        'Terrain and interior clearance are checked when storing the boss.',wraplength=720,padding=10).pack(fill='x')
    columns=('id','health','radius','x','y','z')
    table=ttk.Treeview(dialog,columns=columns,show='headings',height=6,selectmode='browse')
    for key in columns:table.heading(key,text=key);table.column(key,width=110)
    table.pack(fill='both',expand=True,padx=10)
    fields=ttk.Frame(dialog,padding=10);fields.pack(fill='x')
    values=[tk.StringVar(value=str(v)) for v in (11,40,40,-56,-16,-240)]
    for i,(key,value) in enumerate(zip(columns,values)):
        ttk.Label(fields,text=key).grid(row=0,column=i)
        ttk.Entry(fields,textvariable=value,width=12).grid(row=1,column=i,padx=3)
    def refresh(selected=None):
        table.delete(*table.get_children())
        for part in points:table.insert('','end',iid=str(part['id']),values=[part['id'],part['health'],part['radius'],*part['offset']])
        if selected is not None:table.selection_set(str(selected))
    def select(event=None):
        selected=table.selection()
        if selected:
            part=next(p for p in points if p['id']==int(selected[0]))
            for value,v in zip(values,[part['id'],part['health'],part['radius'],*part['offset']]):value.set(str(v))
    table.bind('<<TreeviewSelect>>',select)
    def upsert(update=False):
        try:pid,health,radius,x,y,z=(int(v.get()) for v in values)
        except ValueError:raise ProjectError('Weak point fields must be whole numbers.')
        selected=table.selection()
        if update and not selected:raise ProjectError('Select a weak point to update.')
        old=int(selected[0]) if update else None
        candidate=[p for p in points if p['id']!=old]+[dict(id=pid,health=health,radius=radius,offset=[x,y,z])]
        validate_program(dict(phases=phases,weak_points=candidate))
        points[:]=candidate;refresh(pid)
    def remove():
        selected=table.selection()
        if selected:points[:]=[p for p in points if p['id']!=int(selected[0])];refresh()
    def close():dialog.destroy();parent.grab_set()
    def store():on_store(copy.deepcopy(points));close()
    bar=ttk.Frame(dialog,padding=10);bar.pack(fill='x')
    for label,action in [('Add',upsert),('Update selected',lambda:upsert(True)),('Delete selected',remove),('Store parts',store),('Cancel',close)]:
        ttk.Button(bar,text=label,command=lambda fn=action:owner.editor.safe(fn)).pack(side='left',padx=3)
    dialog.protocol('WM_DELETE_WINDOW',close);refresh();dialog.grab_set()
    return dialog,values,table,upsert,remove,store
