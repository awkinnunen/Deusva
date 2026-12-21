"""Use MOD's actual HTML renderer and widget CSS in an isolated offline CLI preview."""
import os,subprocess,tempfile
from pathlib import Path
src=Path(__file__).resolve().parents[1]
gui=src/'lv2/modgui'
ui=Path(os.environ.get("MOD_UI_HTML",Path("mod-ui/html"))).resolve()
assets=['lib/jquery-1.9.1.min.js','lib/jquery.mousewheel.min.js','lib/mustache.js','modgui.js']
js=''.join('<script>'+(ui/'js'/file).read_text()+'</script>' for file in assets)
html=(gui/'icon.html').read_text()
css=(gui/'style.css').read_text().replace('{{{cns}}}','_preview')
editor=(gui/'editor.js').read_text()
body=("""
<!doctype html><meta charset=utf-8><title>starting</title>
<style>%s</style>
<style>body{margin:0;background:transparent}#pedal{width:448px;height:350px;transform-origin:0 0;}%s</style>
<div id="pedal"></div><script type="text/template" id="template">%s</script>%s
<script>var start=%s;
var effect={ports:{audio:{input:[{symbol:'in'}], output:[{symbol:'out'}]}}};
var el=$('#pedal');
el.html(Mustache.render($('#template').html(),{effect:effect,cns:'_preview'}));
var state={}, changes=[];
var controls={learn:0,reduction:18,sensitivity:0,release:120,hum:0,listen:0,status:0,progress:0,floor_db:-140,mains:0};
var ports=Object.keys(controls).map(function(k){return {symbol:k,value:controls[k]};});
start({type:'start',icon:el,ports:ports,data:state},{set_port_value:(k,v)=>changes.push([k,v])});
function change(k,v){start({type:'change',symbol:k,value:v,data:state});}
if(location.hash==='#small'){el.css('transform','scale(.5)');}
if(location.hash==='#test'){
  let q=s=>document.querySelector(s), dial=q('[data-uv=hum]');
  q('.uv-learn').click();
  change('status',1); change('progress',52);
  let progress=q('.uv-learn').disabled && q('.uv-bar i').style.width==='52%%';
  q('.uv-learn').click();
  change('status',2); change('floor_db',-58.3); change('mains',50);
  q('.uv-listen').click();
  let active=q('.uv-listen').getAttribute('aria-pressed')==='true';
  q('.uv-listen').click();
  dial.dispatchEvent(new WheelEvent('wheel',{deltaY:-1,bubbles:true}));
  change('sensitivity',4.5);
  let b=q('[mod-role=bypass]'), bb=b.getBoundingClientRect();
  let passed=progress && active && JSON.stringify(changes)===JSON.stringify([['learn',1],['listen',1],['listen',0],['hum',1]]) &&
        q('[data-uv=sensitivity] b').textContent==='+4.5 dB' && document.elementFromPoint(bb.x+bb.width/2,bb.y+bb.height/2)===b &&
        q('.uv-case').scrollHeight<=q('.uv-case').clientHeight && q('.uv-display span').textContent.includes('-58.3 dBFS · 50 Hz') &&
        el.find('[mod-role=input-audio-port]').length===1 && el.find('[mod-role=output-audio-port]').length===1;
  let release=q('[data-uv=release]');
  change('release',15);
  release.dispatchEvent(new WheelEvent('wheel',{deltaY:1,bubbles:true}));
  passed=passed && release.querySelector('b').textContent==='10 ms' && changes.at(-1)[1]===10;
  release.dispatchEvent(new KeyboardEvent('keydown',{key:'Home'}));
  passed=passed && release.querySelector('b').textContent==='120 ms' && changes.at(-1)[1]===120;
  if(passed) document.body.insertAdjacentHTML('beforeend','<i style="position:fixed;inset:0 auto auto 0;width:4px;height:4px;background:#1dea78;z-index:9999"></i>');
}
</script>
"""%((ui/'css/pedals.css').read_text(),css,html,js,editor))
(src/'build').mkdir(exist_ok=True)
page=src/'build/mod-preview.html'
page.write_text(body)
from PIL import Image
with tempfile.TemporaryDirectory() as profile:
    def shot(dest,w,h,mode):
        subprocess.run(["firefox","--headless","--no-remote","--profile",profile,
                        "--screenshot",str(dest),"--window-size",f"{w},{h}",page.as_uri()+mode],
                       check=True,capture_output=True,timeout=18)
    shot(src/'build/mod-test.png',448,350,"#test")
    assert Image.open(src/'build/mod-test.png').getpixel((1,1))[:3]==(29,234,120)
    shot(gui/'screenshot.png',448,350,"")
    shot(gui/'thumbnail.png',224,175,"#small")
print('MOD GUI binding, bypass, ports, control changes and preview OK')
