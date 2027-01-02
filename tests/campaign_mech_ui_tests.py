"""Exercise real ground editor widgets while all Tk windows remain withdrawn."""
import copy,sys
from pathlib import Path
from types import SimpleNamespace
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools/campaign'))
from campaign_project_tests import fixture
from editor import Document
from route_editor import RouteDraft
from mech_editor import MechEditor
from mechs import training_pair,ground_pair
def main():
    import tkinter as tk
    class HiddenTop(tk.Toplevel):
        def __init__(self,*args,**kwargs):
            super().__init__(*args,**kwargs);self.withdraw();self.geometry('+32000+32000')
    root=tk.Tk();root.withdraw()
    try:
        for mixed in (False,True):
            doc=Document(fixture());draft=RouteDraft(doc);mid=draft.add('arena-sentry')
            draft.update('stage','stage','LEVEL1_1',{'clear':mid});draft.set_mechs(mid,training_pair())
            owner=SimpleNamespace(tk=SimpleNamespace(Toplevel=HiddenTop,StringVar=tk.StringVar),window=root,loaded=mid,draft=draft,
                editor=SimpleNamespace(safe=lambda fn:fn()),message=tk.StringVar(),restore_grab=lambda:None)
            view=MechEditor(owner)
            if mixed:
                view.ground_preset();view.loaded=1;view.fill(view.sites[1]);view.kind.set('mech');view.update()
                view.loaded=1;view.fill(view.sites[1]);view.kind.set('tank');view.values[('health',0)].set('90');view.update()
            else:
                view.loaded=0;view.fill(view.sites[0]);view.update()
            view.store();draft.apply()
            mission=doc.project['missions'][1]
            if mixed:
                sites,entry=ground_pair();sites[1]['health']=90
                assert mission['mechs']==sites and mission['ground_entry']==entry
            else:assert mission['mechs']==training_pair() and 'ground_entry' not in mission
        print('Hidden ground editor widgets: legacy preservation and mixed preset/edit/store passed')
    finally:root.destroy()

if __name__=="__main__":main()
