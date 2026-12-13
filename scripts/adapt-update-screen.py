"""Replace only upstream status/metadata checks; keep Enigma2's native opkg UI."""
import pathlib

source = pathlib.Path(__file__).resolve().parents[1]/'enigma2/lib/python/Screens/SoftwareUpdate.py'
text = source.read_text()
start = text.index('\tdef checkTraficLight(self):')
end = text.index('\tdef startActualUpdate(self, answer):', start)
text = text[:start]+'''	def checkTraficLight(self):
		from enigma import eMagicBoxUpdates
		self.activityTimer.callback.remove(self.checkTraficLight)
		self.activityTimer.start(100, False)
		error = eMagicBoxUpdates.validateSources()
		if error:
			self.activityTimer.stop()
			self.session.openWithCallback(self.close, MessageBox, error, type=MessageBox.TYPE_ERROR)
		else:
			self.startActualUpdate(True)

	def getLatestImageTimestamp(self):
		# opkg owns network access, asynchronously, against the exclusive own feed.
		return ""

'''+text[end:]
source.write_text(text, encoding='utf-8', newline='\n')
