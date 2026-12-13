"""Test real page-adapter scope and Screen callback ABI without receiver APIs."""
import ast
from pathlib import Path
from types import CodeType,MethodType,SimpleNamespace
from xml.etree.ElementTree import parse

source=Path(__file__).resolve().parents[1]/'enigma2/lib/python/Tools/MagicBoxPages.py'
class Size:
    # Distinct SWIG wrappers need numeric comparison, not object equality.
    def __init__(self,w,h):self.w,self.h=w,h
    def width(self):return self.w
    def height(self):return self.h
class Desktop:
    def __init__(self,w=1280,h=720):self.w,self.h=w,h
    def size(self):return Size(self.w,self.h)
class GUIComponent:pass
class Frame(GUIComponent):
    instance=None
    skinAttributes=[]
class Screen(dict):
    def __init__(self,stack,current=None,desktop=None):
        self.skinAttributes=[('size','1100,570')]
        self.stand_alone=False
        self.desktop=desktop or Desktop()
        self.session=SimpleNamespace(dialog_stack=stack,current_dialog=current)
        self.renderer=[]
        self.additionalWidgets=[]
        self.onLayoutFinish=[]
        self.onShown=[]
        self.onContentChanged=[]
    def close(self):pass
    def getTitle(self):return 'Test'

ns=dict(GUIComponent=GUIComponent,Frame=Frame,getDesktop=lambda _:Desktop(),MethodType=MethodType,CodeType=CodeType)
tree=ast.parse(source.read_text())
nodes=[n for n in tree.body if isinstance(n,ast.FunctionDef)]
exec(compile(ast.Module(body=nodes,type_ignores=[]),str(source),'exec'),ns)
home=type('MagicBoxHome',(),{})()
overlay=Screen([],home)
assert not ns['in_scope'](overlay),'A global overlay must not become a full Settings page'
child=Screen([(home,True)],home)
assert ns['in_scope'](child),'Equal numeric desktop sizes in distinct wrappers must match'
assert not ns['in_scope'](Screen([(home,True)],home,Desktop(132,64))),'LCD summary must stay separate'
for name in ('MoviePlayer','EMCMediaCenter','DVDPlayer','DVDOverlay','PVRState'):
    player=type(name,(Screen,),{})([(home,True)],home)
    assert not ns['in_scope'](player),'Playback OSD must not become an opaque Settings page'
for name in ('EMCSelection','EnhancedMovieCenterMenu'):
    page=type(name,(Screen,),{})([(home,True)],home)
    assert ns['in_scope'](page),'EMC browser/settings must retain the native page frame'
message=type('MessageBox',(Screen,),{})([(home,True)],home)
message['text']=GUIComponent();message['text'].skinAttributes=[('size','520,0')]
message['list']=GUIComponent();message['list'].skinAttributes=[('size','480,375')]
message.onLayoutFinish=['textsize=self["text"].getSize(); self.instance.resize(eSize(280,75))','self.keepOtherLogic()']
applet=parse(source.parents[3]/'data/skin_default/skin.xml').find("screen[@name='MessageBoxTemplate']/applet").text.strip()
compiled=compile(applet,'skin applet','exec')
message.onLayoutFinish.append(compiled)
ns['prepare'](message)
assert compiled not in message.onLayoutFinish,'Real compiled stock sizing applet must be removed'
assert 'self.keepOtherLogic()' in message.onLayoutFinish
assert not any(isinstance(f,str) and 'self.instance.resize' in f for f in message.onLayoutFinish),'A stock skin applet must not crop the native background'
assert ns['pair'](dict(message['text'].skinAttributes)['size'])[1]>=200,'Message text must not retain its old zero-height placeholder'
player=type('EMCMediaCenter',(),{})()
popup=type('MessageBox',(Screen,),{})([(home,True),(player,True)],player)
assert not ns['in_scope'](popup),'Playback notifications must remain readable overlays'
ns['prepare'](child)
assert child._magicbox_adapted and '_magicbox_frame' in child
assert not ns['in_scope'](child),'Do not adapt an existing page twice'
for callback in child.onLayoutFinish:
    assert type(callback)==type(child.close),'Screen would exec a non-method callback as Python source'
    callback()
print('PASS page scope: numeric desktop sizes, global overlays, LCD separation and bound layout callbacks')
