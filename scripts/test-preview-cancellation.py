"""Exercise the real preview bridge's stale requests and timeshift ownership."""
import ast
from functools import partial
from pathlib import Path
from types import SimpleNamespace

source=Path(__file__).resolve().parents[1]/'enigma2/lib/python/Screens/MagicBoxHome.py'
tree=ast.parse(source.read_text())
node=next(n for n in tree.body if isinstance(n,ast.ClassDef) and n.name=='MagicBoxHome')
methods={'requested','cancelPreview','startPreview','playReference','playCheckedReference','refreshVideoVisibility'}
node.bases=[ast.Name(id='dict',ctx=ast.Load())]
node.body=[n for n in node.body if isinstance(n,ast.FunctionDef) and n.name in methods]
namespace=dict(partial=partial)
exec(compile(ast.fix_missing_locations(ast.Module(body=[node],type_ignores=[])),str(source),'exec'),namespace)

class Ref:
    def __init__(self,value):self.value=value
    def toString(self):return self.value
    def toCompareString(self):return self.value
class Timer:
    def start(self,*args):self.armed=True
    def stop(self):self.armed=False
class Nav:
    def __init__(self):self.current=None;self.played=[];self.stopped=[]
    def getCurrentlyPlayingServiceReference(self):return self.current
    def playService(self,reference):self.played.append(reference.value);self.current=reference
    def stopService(self):self.stopped.append(self.current.value);self.current=None
class Pane:
    def getService(self):return self.reference
    def getTab(self):return 1
    def setPlaybackState(self,*args):self.state=args

namespace['eServiceReference']=Ref
home=namespace['MagicBoxHome']()
pane=Pane();pane.reference='one';nav=Nav()
home.session=SimpleNamespace(nav=nav,current_dialog=home)
home['home']=SimpleNamespace(instance=pane)
home['magicbox_video']=SimpleNamespace(hide=lambda:None,show=lambda:None)
home._preview_generation=0;home._preview_pending=None;home._preview_owned=None
home._tab_generation=0
home._connecting_reference=None;home._playing=None;home._video_ready=False;home._fullscreen=False
home._preview_start=Timer();home.timeshiftEnabled=lambda:False
home.fullscreen=lambda value:setattr(home,'_fullscreen',value)
confirm=[];home.checkTimeshiftRunning=confirm.append

home.playReference(Ref('one'),preview=True,generation=0)
home.cancelPreview();home.startPreview()
assert not nav.played,'Cancelled queued preview must never start'
home.playReference(Ref('one'),preview=True,generation=home._preview_generation)
pane.reference='two';home.startPreview()
assert not nav.played,'A stale selection must never tune'
pane.reference='one'
home.playReference(Ref('one'),preview=True,generation=home._preview_generation)
home.startPreview()
assert nav.played==['one'] and home._preview_owned=='one'
home.cancelPreview()
assert nav.stopped==['one'] and nav.current is None,'A connecting preview must stop on navigation'

nav.current=Ref('one');home._playing='one';home._video_ready=True
home.cancelPreview()
assert nav.current.value=='one','Browsing must preserve a confirmed live service'
home._connecting_reference='one';home._video_ready=False
home.cancelPreview()
assert nav.current is None,'An explicitly opened but still connecting service must be cancellable'

nav.current=Ref('one');home._playing='one';home._preview_owned='one'
home.timeshiftEnabled=lambda:True
home.cancelPreview()
assert nav.current.value=='one','Navigation must not stop active timeshift'
pane.reference='two'
home.playReference(Ref('two'),preview=True,generation=home._preview_generation)
home.startPreview()
assert nav.played==['one'],'Automatic preview must not replace active timeshift'

home.playReference(Ref('two'),fullscreen=True)
assert len(confirm)==1
home.cancelPreview() # A confirmation dialog temporarily deactivates Home.
confirm.pop()(True)
assert nav.played==['one','two'] and home._fullscreen,'Confirmed explicit playback must survive dialog focus changes'
old_generation=home._preview_generation-1
home.playReference(Ref('stale'),preview=True,generation=old_generation)
home.startPreview()
assert nav.played==['one','two'],'Late asynchronous callbacks must not reopen a stale preview'
home.playReference(Ref('nostalji'),fullscreen=True,expected_tab=1)
assert len(confirm)==1
pane.getTab=lambda:0
confirm.pop()(True)
assert nav.played==['one','two'],'Leaving a direct-play tab must cancel its pending confirmation'
home.playReference(Ref('nostalji'),fullscreen=True,expected_tab=1)
assert not confirm,'A late PIN callback from a different tab must not start playback'
pane.getTab=lambda:1
home.playReference(Ref('nostalji'),fullscreen=True,expected_tab=1,tab_generation=home._tab_generation)
assert len(confirm)==1
old_tab_generation=home._tab_generation
pane.getTab=lambda:0;home.requested(14)
pane.getTab=lambda:1;home.requested(14)
confirm.pop()(True)
assert nav.played==['one','two'],'Returning to the same tab must not revive an earlier timeshift approval'
home.playReference(Ref('nostalji'),fullscreen=True,expected_tab=1,tab_generation=old_tab_generation)
assert not confirm,'Returning to the same tab must not revive an earlier PIN approval'
home.playReference(Ref('nostalji'),fullscreen=True,expected_tab=1,tab_generation=home._tab_generation)
home.cancelPreview() # Opening the confirmation dialog is not a tab change.
confirm.pop()(True)
assert nav.played==['one','two','nostalji'],'Current explicit approval must survive dialog focus changes'
print('PASS preview cancellation: stale previews, explicit dialog focus, tab round trips, PIN/timeshift approvals and active timeshift')
