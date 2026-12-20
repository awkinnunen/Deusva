"""Exercise the USB installer against a local stub, without a network connection."""
from importlib.util import module_from_spec,spec_from_file_location
from pathlib import Path
from unittest.mock import patch
spec=spec_from_file_location("installer",Path(__file__).resolve().parents[1]/"install.py")
app=module_from_spec(spec)
spec.loader.exec_module(app)
uri,package=app.package()
with app.tarfile.open(fileobj=app.io.BytesIO(package)) as archive:
    assert archive.extractfile('Usva.lv2/DISCLAIMER.txt').read()==(Path(app.__file__).parent/'DISCLAIMER.txt').read_bytes()
installed=[{"uri":"urn:keep","name":"Other"}]
sent=[]
def stub(path,data=None):
    if path=='/system/info':return dict(platform='dwarf',bin_compat='aarch64-a35')
    if path=='/effect/list':return installed
    if path=='/sdk/install':
        assert data==package
        installed.append(dict(uri=uri,name='Deusva'))
        sent.append(data)
        return dict(ok=True)
    if path.startswith('/effect/get?uri='):
        names='learn reduction sensitivity release hum listen lv2_enabled'.split()
        ports=dict(audio=dict(input=[1],output=[2]),control=dict(input=[dict(symbol=s) for s in names]))
        return dict(name='Deusva',ports=ports,gui=dict(iconTemplate='icon.html'))
    raise AssertionError(path)
with patch.object(app,'request',stub),patch.object(app.time,'sleep'),patch('sys.argv',['installer','--install']):
    app.main()
    try:
        app.main()
    except RuntimeError as err:
        assert 'jo käytössä' in str(err)
    else:
        raise AssertionError('duplicate installation')
    assert len(sent)==1
print('Offline mock installation and duplicate rejection OK')
