#!/usr/bin/env python3
"""USB installer. No SSH, no pedalboard manipulation, no replacement of existing URIs."""
import argparse, base64, hashlib, http.client, io, json, subprocess, sys, tarfile, time, zipfile
from pathlib import Path
from urllib.parse import quote

IP='192.168.51.1'
def read_file(filename):
    if zipfile.is_zipfile(sys.argv[0]):
        with zipfile.ZipFile(sys.argv[0]) as z:
            return z.read(filename)
    return (Path(__file__).parent/'dist'/filename).read_bytes()

def request(path,data=None):
    route=json.loads(subprocess.check_output(['ip','-j','-4','route','get',IP]))[0]
    dev=Path('/sys/class/net')/route['dev']
    product=dev/'device/../product'
    if route.get('gateway') or not product.is_file() or product.read_text().strip()!='Dwarf Ethernet':
        raise RuntimeError('Dwarfin suora USB-verkkoyhteys puuttuu.')
    con=http.client.HTTPConnection(IP,timeout=90 if data else 15,source_address=(route['prefsrc'],0))
    try:
        if data is None:
            con.request('GET',path)
        else:
            boundary='----DeusvaSDK'
            header=(f'--{boundary}\r\nContent-Disposition: form-data; name="package"; filename="Deusva.tar.gz"\r\n'
                    'Content-Type: application/octet-stream\r\n\r\n')
            body=header.encode()+base64.b64encode(data)+f'\r\n--{boundary}--\r\n'.encode()
            con.request('POST',path,body,{'Content-Type':'multipart/form-data; boundary='+boundary})
        response=con.getresponse()
        raw=response.read()
        if response.status!=200:raise RuntimeError(f'{path} HTTP {response.status} {raw[:160]!r}')
        return json.loads(raw)
    finally:
        con.close()

def inventory():
    return {entry['uri']:entry['name'] for entry in request('/effect/list')}

def package():
    uri='urn:plugarikehitys:usva'
    data=read_file('Deusva-dwarf.tar.gz')
    root='Usva.lv2/'
    with tarfile.open(fileobj=io.BytesIO(data),mode='r:gz') as tar:
        for member in tar:
            path=Path(member.name)
            if path.parts[0]!=root[:-1] or '..' in path.parts or not (member.isfile() or member.isdir()):
                raise RuntimeError('Virheellinen pakettirakenne.')
        binary=tar.extractfile(root+'usva.so').read()
        if binary[:6]!=b'\x7fELF\x02\x01' or binary[18:20]!=b'\xb7\x00' or uri.encode() not in binary:
            raise RuntimeError('Väärä binääri.')
        for file in ('manifest.ttl','usva.ttl','modgui.ttl'):
            if uri.encode() not in tar.extractfile(root+file).read():raise RuntimeError(file)
        for file in ('icon.html','style.css','editor.js','screenshot.png','thumbnail.png'):
            if not tar.getmember(root+'modgui/'+file).size:raise RuntimeError(file)
    print("Deusva",hashlib.sha256(binary).hexdigest(),flush=True)
    return uri,data

def main():
    parser=argparse.ArgumentParser(description='Deusva Dwarf. Ilman valintaa tarkistaa tiedostot paikallisesti.')
    group=parser.add_mutually_exclusive_group()
    group.add_argument('--install',action='store_true',help='Asenna valittu uusi versio USB:n kautta.')
    group.add_argument('--status',action='store_true',help='Lue asennustilanne Dwarfilta.')
    group.add_argument('--check',action='store_true',help='Tarkista tiedostot paikallisesti.')
    args=parser.parse_args()
    uri,data=package()
    if not (args.status or args.install):return
    unit=request('/system/info')
    if unit.get('platform')!='dwarf' or unit.get('bin_compat')!='aarch64-a35':
        raise RuntimeError('Laite ei ole tuettu MOD Dwarf.')
    before=inventory()
    name='Deusva'
    print(name,'asennettu' if uri in before else 'ei asennettu')
    if not args.install:return
    if uri in before or name.casefold() in {s.casefold() for s in before.values()}:
        raise RuntimeError('Nimi tai tunniste on jo käytössä. Asennusta ei muutettu.')
    result=request('/sdk/install',data)
    if not result.get('ok'):raise RuntimeError(str(result)[:300])
    for _ in range(5):
        time.sleep(1)
        after=inventory()
        if uri not in after:continue
        if before.keys()-after.keys():raise RuntimeError('Aiempi plugari puuttuu luettelosta.')
        meta=request('/effect/get?uri='+quote(uri,safe=''))
        ports=meta['ports']
        if (meta['name']==name and len(ports['audio']['input'])==len(ports['audio']['output'])==1 and
            {p['symbol'] for p in ports['control']['input']}==
            {'learn','reduction','sensitivity','release','hum','listen','lv2_enabled'} and (meta.get('gui') or {}).get('iconTemplate')):
            print('Asennettu',name)
            return
    raise RuntimeError('Asennusta ei voitu vahvistaa. Tarkista --status ennen uutta yritystä.')

if __name__=='__main__':
    try:main()
    except (OSError,ValueError,RuntimeError,KeyError,subprocess.CalledProcessError) as e:
        sys.exit(str(e))
