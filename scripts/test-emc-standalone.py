"""Regression for starting the real EMC player without its file browser."""
import ast,os,tempfile
from pathlib import Path
from types import SimpleNamespace
root=Path(__file__).resolve().parents[1]
source=root/'EnhancedMovieCenter/src/MovieCenter.py'
tree=ast.parse(source.read_text(encoding='utf-8-sig'))
function=next(n for n in tree.body if isinstance(n,ast.FunctionDef) and n.name=='getPosterPath')
config=SimpleNamespace(EMC=SimpleNamespace())
namespace=dict(os=os,config=config)
exec(compile(ast.Module(body=[function],type_ignores=[]),str(source),'exec'),namespace)
with tempfile.TemporaryDirectory() as temporary:
 folder=Path(temporary)/'film';folder.mkdir();movie=folder/'sample.ts';movie.write_bytes(b'fixture')
 assert namespace['getPosterPath'](str(movie))==''
 cover=folder/'folder.jpg';cover.write_bytes(b'fixture')
 assert namespace['getPosterPath'](str(movie))==str(cover)
 parentcover=Path(str(folder)+'.jpg');parentcover.write_bytes(b'fixture')
 config.EMC.imdb=SimpleNamespace(singlesearch_foldercoverpath=SimpleNamespace(value='1'))
 assert namespace['getPosterPath'](str(movie))==str(parentcover)
print('PASS EMC standalone cover handling: missing browser config and saved cover preference')
