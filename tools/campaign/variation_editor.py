"""Review and save a seeded variation without replacing the open document."""
import copy
from pathlib import Path
from project import require
from variation import generate,write_output

class VariationDraft:
    def __init__(self, document):
        self.document=document
        self.source=copy.deepcopy(document.project)
        require('generation' not in self.source,'variation','open the original authoring project to create another seed')
        self.result=None;self.report=None;self.settings=None

    def review(self, campaign_id, seed, options):
        require(self.document.project==self.source,'variation','source changed; reopen the variation controls')
        result,report=generate(self.source,campaign_id,seed,options)
        self.result=result;self.report=report
        self.settings=copy.deepcopy((campaign_id,seed,options))
        return report

    def save(self, output, campaign_id, seed, options):
        require(self.document.project==self.source,'variation','source changed; reopen the variation controls')
        require(self.result is not None and self.settings==(campaign_id,seed,options),
                'variation','review the current settings before saving')
        write_output(output,self.result,self.report)

class VariationEditor:
    def __init__(self, editor):
        import tkinter as tk
        from tkinter import ttk
        self.editor=editor;self.draft=VariationDraft(editor.doc)
        self.window=tk.Toplevel(editor.window);self.window.title('Seeded campaign variation')
        self.window.geometry('850x620');self.window.transient(editor.window)
        if editor.window.state()=='withdrawn':self.window.withdraw()
        form=ttk.Frame(self.window,padding=12);form.pack(fill='x')
        self.campaign_id=tk.StringVar(value=editor.doc.project['id'][:54]+'-seed-42')
        self.seed=tk.StringVar(value='42');self.radius=tk.StringVar(value='64')
        self.wait=tk.StringVar(value='25');self.routes=tk.BooleanVar(value=False)
        self.enemies=tk.BooleanVar(value=False)
        self.supplies=tk.BooleanVar(value=False)
        self.bosses=tk.BooleanVar(value=False)
        self.route_budget=tk.StringVar(value='')
        self.layers=tk.StringVar(value='')
        for row,(label,variable) in enumerate([('New campaign ID',self.campaign_id),('Seed (0–4294967295)',self.seed),
                ('Placement radius (0–512; 0 disables)',self.radius),('Path wait variation % (0–50; 0 disables)',self.wait)]):
            ttk.Label(form,text=label).grid(row=row,column=0,sticky='w',pady=3)
            ttk.Entry(form,textvariable=variable,width=40).grid(row=row,column=1,sticky='ew',padx=12)
        ttk.Checkbutton(form,text='Shuffle existing route outcomes (keep clear fallback)',variable=self.routes).grid(row=4,columnspan=2,sticky='w',pady=5)
        ttk.Checkbutton(form,text='Choose enemies from authored pools',variable=self.enemies,
                        state='normal' if editor.doc.project.get('enemy_pools') else 'disabled').grid(row=5,columnspan=2,sticky='w',pady=5)
        ttk.Checkbutton(form,text='Choose supplies within authored count limits',variable=self.supplies,
                        state='normal' if editor.doc.project.get('supply_pools') else 'disabled').grid(row=6,columnspan=2,sticky='w',pady=5)
        ttk.Label(form,text='Construct route layers (blank disables)').grid(row=7,column=0,sticky='w',pady=3)
        ttk.Entry(form,textvariable=self.layers,width=40).grid(row=7,column=1,sticky='ew',padx=12)
        ttk.Label(form,text='Example: opening / left,right / finale. Use every mission ID once.').grid(row=8,columnspan=2,sticky='w')
        ttk.Checkbutton(form,text='Choose bosses within authored cost limits',variable=self.bosses,
                        state='normal' if editor.doc.project.get('boss_pools') else 'disabled').grid(row=9,columnspan=2,sticky='w',pady=5)
        ttk.Label(form,text='Boss cost per route (blank disables cap)').grid(row=10,column=0,sticky='w',pady=3)
        ttk.Entry(form,textvariable=self.route_budget,width=40).grid(row=10,column=1,sticky='ew',padx=12)
        self.message=tk.StringVar(value='Review the changes, then save a separate copy. The open project remains unchanged.')
        ttk.Label(self.window,textvariable=self.message,wraplength=810,padding=12).pack(fill='x')
        area=ttk.Frame(self.window,padding=(12,0));area.pack(fill='both',expand=True)
        self.changes=ttk.Treeview(area,columns=('field','before','after'),show='tree headings')
        for name,label,width in [('#0','Target',390),('field','Field',85),('before','Before',100),('after','After',100)]:
            self.changes.heading(name,text=label);self.changes.column(name,width=width)
        scroll=ttk.Scrollbar(area,orient='vertical',command=self.changes.yview)
        self.changes.configure(yscrollcommand=scroll.set);scroll.pack(side='right',fill='y')
        self.changes.pack(fill='both',expand=True)
        bottom=ttk.Frame(self.window,padding=12);bottom.pack(fill='x')
        ttk.Button(bottom,text='Review changes',command=lambda:editor.safe(self.review)).pack(side='left')
        self.save_button=ttk.Button(bottom,text='Save variation copy',state='disabled',command=lambda:editor.safe(self.save))
        self.save_button.pack(side='right')
        ttk.Button(bottom,text='Close',command=self.window.destroy).pack(side='right',padx=10)
        for variable in (self.campaign_id,self.seed,self.radius,self.wait,self.routes,self.enemies,self.supplies,self.layers,self.bosses,self.route_budget):
            variable.trace_add('write',self.changed)

    def settings(self):
        try:seed,radius,wait=(int(v.get()) for v in (self.seed,self.radius,self.wait))
        except ValueError:raise ValueError('Seed, placement radius and wait percentage must be whole numbers')
        options=dict(placement_radius=radius,wait_percent=wait,route_exits=self.routes.get())
        if self.enemies.get():options['enemy_choices']=True
        if self.supplies.get():options['supply_choices']=True
        if self.bosses.get():options['boss_choices']=True
        if self.route_budget.get().strip():
            try:options['boss_route_budget']=int(self.route_budget.get())
            except ValueError:raise ValueError('Boss route budget must be a whole number')
        if self.layers.get().strip():
            options['campaign_layers']=[[mid.strip() for mid in layer.split(',')] for layer in self.layers.get().split('/')]
        return self.campaign_id.get(),seed,options

    def changed(self,*args):
        self.save_button.configure(state='disabled')
        self.changes.delete(*self.changes.get_children())
        self.message.set('Settings changed. Review again before saving this variation.')

    def review(self):
        report=self.draft.review(*self.settings())
        self.changes.delete(*self.changes.get_children())
        for edit in report['changes']:
            if edit['field']=='boss_program':continue  # Display the named variant and budget below.
            self.changes.insert('','end',text=' / '.join(edit['target'][1:]),
                                values=(edit['field'],str(edit['before']),str(edit['after'])))
        if 'campaign_route' in report:
            route=report['campaign_route']
            self.changes.insert('','end',text='Constructed campaign',values=('route',route['opening'],route['finale']))
            for index,layer in enumerate(route['layers']):
                self.changes.insert('','end',text='Layer '+str(index+1),values=('missions','',', '.join(layer)))
        for choice in report.get('enemy_selections',[]):
            self.changes.insert('','end',text=choice['pool']+' / '+choice['actor'],
                                values=('variant','',choice['variant']))
        for budget in report.get('enemy_budgets',[]):
            self.changes.insert('','end',text=budget['pool'],
                                values=('cost used','',f"{budget['used']} / {budget['maximum']}"))
        for choice in report.get('supply_selections',[]):
            self.changes.insert('','end',text=choice['pool']+' / '+choice['actor'],values=('supply','',choice['kind']))
        for budget in report.get('supply_budgets',[]):
            self.changes.insert('','end',text=budget['pool'],
                                values=('supplies',f"{budget['minimum']}–{budget['maximum']}",f"{budget['placed']} of {budget['slots']}"))
        for choice in report.get('boss_selections',[]):
            self.changes.insert('','end',text=choice['pool']+' / '+choice['mission'],values=('boss','',choice['variant']))
        for budget in report.get('boss_budgets',[]):
            self.changes.insert('','end',text=budget['pool'],values=('boss cost','',f"{budget['used']} / {budget['maximum']}"))
        if 'boss_route_costs' in report:
            route=report['boss_route_costs']
            upper='unbounded (repeatable boss)' if route['unbounded'] else str(route['maximum'])
            if 'budget' in route:upper+=' / '+str(route['budget'])+' cap'
            self.changes.insert('','end',text='Selected bosses per declared route',
                                values=('route cost',str(route['minimum']),upper))
            self.changes.insert('','end',text='Route cost scope',values=('estimate','','Other combat unpriced; includes fallback exits'))
            if route['unpriced_arena_missions']:
                self.changes.insert('','end',text='Unpriced arena missions',
                                    values=('unpriced','',', '.join(route['unpriced_arena_missions'])))
        self.save_button.configure(state='normal')
        self.message.set(f"{len(report['changes'])} edits for seed {report['generation']['seed']}. "
                         'Structure validated; compile and playtest the saved copy before distribution.')

    def save(self, output=None):
        settings=self.settings()
        if output is None:
            from tkinter import filedialog
            parent=filedialog.askdirectory(title='Choose parent folder for the new variation',parent=self.window)
            if not parent:return
            output=Path(parent)/settings[0]
        self.draft.save(output,*settings)
        self.message.set(f'Saved {Path(output)/"project.json"}. Open that project to edit, compile or preview it.')
        return Path(output)/'project.json'
