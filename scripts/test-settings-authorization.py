"""Exercise cached-root actions with the real ProtectedScreen PIN lifecycle.

This is a host behavior test with a fake session, not receiver UI verification.
"""
import ast
from functools import partial
from pathlib import Path
import sys
from types import ModuleType, SimpleNamespace

ROOT=Path(__file__).resolve().parents[1]/'enigma2/lib/python/Screens'
def one_class(path,name,namespace):
    tree=ast.parse(path.read_text())
    node=next(n for n in tree.body if isinstance(n,ast.ClassDef) and n.name==name)
    exec(compile(ast.Module(body=[node],type_ignores=[]),str(path),'exec'),namespace)
    return namespace[name]

pin=SimpleNamespace(value=0)
config=SimpleNamespace(ParentalControl=SimpleNamespace(servicepin=[pin],retries=SimpleNamespace(servicepin=object())))
PinInput=object()
MessageBox=SimpleNamespace(TYPE_ERROR=1)
ns=dict(config=config,PinInput=PinInput,MessageBox=MessageBox,boundFunction=partial,_=lambda s:s)
ProtectedScreen=one_class(ROOT/'ParentalControlSetup.py','ProtectedScreen',ns)
protected=ModuleType('Screens.ParentalControlSetup')
protected.ProtectedScreen=ProtectedScreen
components=ModuleType('Components.config')
components.config=config
sys.modules['Screens.ParentalControlSetup']=protected
sys.modules['Components.config']=components

class Session:
    def __init__(self):self.prompts=[]
    def openWithCallback(self,*args,**kwargs):self.prompts.append(args[1])

class Menu(ProtectedScreen,dict):
    protected=True
    def __init__(self,session,parent):
        self.session=session
        self.onFirstExecBegin=[]
        self.onShown=[]
        self.selected=0
        self.closed=0
        self['menu']=SimpleNamespace(setIndex=lambda value:None)
        ProtectedScreen.__init__(self)
    def isProtected(self):return self.protected
    def okbuttonClick(self):self.selected+=1
    def close(self,*args):self.closed+=1
    def callLater(self,callback):callback()

Action=one_class(ROOT/'MagicBoxHome.py','MagicBoxRootAction',dict(Menu=Menu))
session=Session()
action=Action(session,None)
action.choose(0)
action.openSelected()
action.openSelected()
assert action.selected==1, 'An unprotected selection must execute once'

pin.value=1234
for _ in range(2):
    action.choose(0)
    assert len(action.onFirstExecBegin)==1, 'Each cached activation must check the PIN exactly once'
    callbacks=action.onFirstExecBegin
    action.onFirstExecBegin=[]
    for callback in callbacks:callback()
    action.openSelected()
    assert action.selected==1, 'Protected action ran before successful PIN'
    action.pinEntered(None)
assert session.prompts==[PinInput,PinInput], 'PIN cancellation must not authorize the next activation'
action.choose(0)
action.pinEntered(True)
assert action.selected==2
action.openSelected()
assert action.selected==2, 'Returning from a child must not reopen it'

action.choose(0)
action.pinEntered(False)
assert action.selected==2 and session.prompts[-1] is MessageBox, 'Wrong PIN must not run an action'
action.protected=False
action.choose(0)
assert not action.onFirstExecBegin, 'A stale PIN callback survived changed protection settings'
action.openSelected()
assert action.selected==3
print('PASS cached Settings root: repeated PIN checks, cancellation, rejection, single execution and changed protection')
