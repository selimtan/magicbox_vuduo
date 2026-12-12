"""Keep the existing changelog screen API, backed only by native own-server IO."""
from pathlib import Path

source = Path(__file__).resolve().parents[1]/'enigma2/lib/python/Screens/About.py'
text = source.read_text(encoding='utf-8')
start = text.index('class CommitInfo(Screen):')
end = text.index('class MemoryInfo(Screen):', start)
replacement = '''class CommitInfo(Screen):
	def __init__(self, session):
		Screen.__init__(self, session)
		self.setTitle('Magic Box sürüm notları')
		self.skinName = ['CommitInfo', 'About']
		self['AboutScrollLabel'] = ScrollLabel(_('Please wait'))
		self['key_red'] = Button(_('Cancel'))
		self['actions'] = ActionMap(['SetupActions', 'DirectionActions'], {
			'cancel': self.close, 'ok': self.close,
			'up': self['AboutScrollLabel'].pageUp, 'down': self['AboutScrollLabel'].pageDown,
			'left': self['AboutScrollLabel'].pageUp, 'right': self['AboutScrollLabel'].pageDown})
		from Components.MagicBoxHome import imageCatalog
		self._catalog = imageCatalog()
		self._catalog.completed.get().append(self.received)
		self.onClose.append(self.disconnect)
		self._catalog.load()

	def received(self, event):
		self['AboutScrollLabel'].setText(self._catalog.getError() if event else self._catalog.getNotes())

	def disconnect(self):
		self._catalog.completed.get().remove(self.received)


'''
source.write_text(text[:start]+replacement+text[end:], encoding='utf-8', newline='\n')
