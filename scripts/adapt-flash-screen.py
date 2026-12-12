"""Keep the existing flash workflow, using only an asynchronous own catalog."""
import pathlib
source = pathlib.Path(__file__).resolve().parents[1]/'enigma2/lib/python/Screens/FlashImage.py'
text = source.read_text()
if 'self._magicboxCatalog = imageCatalog()' in text:
    raise SystemExit('Native own-server flash screen already integrated')
if '_magicboxImageCatalog' not in text:
    at = text.index('class SelectImage(Screen):')
    text = text[:at]+'from enigma import eMagicBoxImages\n_magicboxImageCatalog = None\n\n\n'+text[at:]
    text = text.replace('self.selectedImage = ["OpenPLi", {"url": "https://downloads.openpli.org/json/%s" % self.model, "model": self.model}]', 'self.selectedImage = ["Magic Box", {"url": "https://45.87.174.241:8448/images/vuduo.json", "model": self.model}]\n\t\tself.imageBrandList = {"Magic Box": self.selectedImage[1]}')
    start = text.index('\t\tif not self.imageBrandList:', text.index('\tdef getImagesList(self):'))
    end = text.index('\t\t\tself.imagesList = dict(self.jsonlist)', start)
    text = text[:start]+'\t\tif not self.imagesList:\n'+text[end:]
    text = text.replace('\t\tself.callLater(self.getImagesList)', '''		global _magicboxImageCatalog
		if _magicboxImageCatalog is None:
			_magicboxImageCatalog = eMagicBoxImages()
		self._magicboxCatalog = _magicboxImageCatalog
		self._magicboxCatalog.completed.get().append(self.magicboxImagesReady)
		self.onClose.append(self.magicboxDisconnect)
		self._magicboxCatalog.load()
		self.callLater(self.getImagesList)''',1)
    at = text.index('\tdef getImagesList(self):')
    text = text[:at]+'''	def magicboxDisconnect(self):
		self._magicboxCatalog.completed.get().remove(self.magicboxImagesReady)

	def magicboxImagesReady(self, event):
		try:
			self.jsonlist = json.loads(self._magicboxCatalog.getData()) if event == 0 else {}
		except ValueError:
			self.jsonlist = {}
		self.imagesList = {}
		self.getImagesList()
		if event:
			self['description'].setText(self._magicboxCatalog.getError())

'''+text[at:]
    source.write_text(text, encoding='utf-8', newline='\n')
