function (event, funcs) {
    var state=event.data;
    if (event.type==="change") {
        if (state.update && Number.isFinite(event.value)) state.update(event.symbol,event.value);
        return;
    }
    if (event.type!=="start") return;
    var display=event.icon.find(".uv-display")[0];
    var learn=event.icon.find(".uv-learn")[0], listen=event.icon.find(".uv-listen")[0];
    var ranges={reduction:[0,36,18],sensitivity:[-6,12,0],release:[40,500,120],hum:[0,18,0]};
    var value={status:0,progress:0,floor_db:-140,mains:0,listen:0};
    var nodes={};
    function draw() {
        var mode=Math.round(value.status), pct=Math.min(100,Math.max(0,value.progress));
        var title=["Mute strings","Learning","Profile ready","No signal","Unstable level","Too loud"][mode];
        var info="Press Learn · 2 seconds";
        if (mode===1) info="Keep quiet · "+Math.floor(pct)+"%";
        if (mode===2) {
            var freq=value.mains>0?" · "+Math.round(value.mains)+" Hz":"";
            info="Floor "+value.floor_db.toFixed(1)+" dBFS"+freq;
        }
        if (mode>2) info=value.floor_db> -139?"Profile kept · Try again":"Check input · Try again";
        if (value.listen>=.5 && mode!==1) {
            title="Listening to removal";
            info="Press Listen to return";
        }
        learn.disabled=mode===1;
        display.setAttribute("data-error",mode>2?"1":"0");
        display.querySelector("strong").textContent=title;
        display.querySelector("span").textContent=info;
        display.querySelector("i").style.width=(mode===1?pct:0)+"%";
        listen.setAttribute("aria-pressed",value.listen>=.5?"true":"false");
    }
    state.update=function (key,v) {
        value[key]=v;
        var r=ranges[key],node=nodes[key];
        if (!r || !node) { draw();return; }
        var a=270*(v-r[0])/(r[1]-r[0]);
        node.style.setProperty("--uv-a",a+"deg");
        var text=key==="release"?Math.round(v)+" ms":parseFloat(v.toFixed(1))+" dB";
        if (key==="hum" && v===0) text="Off";
        if (key==="sensitivity" && v>0) text="+"+text;
        node.querySelector("b").textContent=text;
        node.setAttribute("aria-valuenow",v);
        node.setAttribute("aria-valuetext",text);
    };
    function stop(e){e.stopPropagation();}
    event.icon.find(".uv-case button, [data-uv]").each(function () {
        this.addEventListener("mousedown",stop);
        this.addEventListener("touchstart",stop,{passive:true});
        this.addEventListener("pointerdown",stop);
    });
    learn.onclick=function (e) {
        stop(e);
        // MOD resets a pprops:trigger port. Do not send a second edge.
        if (!learn.disabled) funcs.set_port_value("learn",1);
    };
    listen.onclick=function (e) {
        stop(e);
        var v=value.listen>=.5?0:1;
        state.update("listen",v);
        funcs.set_port_value("listen",v);
    };
    event.icon.find("[data-uv]").each(function () {
        var node=this,key=node.dataset.uv,r=ranges[key];
        nodes[key]=node;
        node.setAttribute("aria-valuemin",r[0]);
        node.setAttribute("aria-valuemax",r[1]);
        state.update(key,r[2]);
        function limit(v){return Math.max(r[0],Math.min(r[1],v));}
        function send(v){
            v=limit(key==="release"?Math.round(v):Math.round(v*10)/10);
            if (!Number.isFinite(v) || value[key]===v) return;
            state.update(key,v);
            funcs.set_port_value(key,v);
        }
        function step(fine){return key==="release"?(fine?1:10):(fine ? 0.1 : 1);}
        var prior,y,scale;
        node.onpointerdown=function(e){
            if (e.button!==0) return;
            node.setPointerCapture(e.pointerId);
            prior=value[key]; y=e.clientY;
            scale=node.offsetHeight/node.getBoundingClientRect().height;
        };
        node.onpointermove=function(e){
            if (!node.hasPointerCapture(e.pointerId)) return;
            prior=limit(prior+(y-e.clientY)*scale*(r[1]-r[0])/(e.shiftKey?1500:150));
            y=e.clientY; send(prior);
        };
        node.ondblclick=function(e){stop(e);send(r[2]);};
        node.addEventListener("wheel",function(e){
            stop(e); e.preventDefault();
            send(value[key]-Math.sign(e.deltaY)*step(e.shiftKey));
        },{passive:false});
        node.onkeydown=function(e){
            var n={ArrowUp:1,ArrowRight:1,ArrowDown:-1,ArrowLeft:-1}[e.key];
            if (n || e.key==="Home"){
                e.preventDefault();stop(e);send(n?value[key]+n*step(e.shiftKey):r[2]);
            }
        };
    });
    event.ports.forEach(function (p) { state.update(p.symbol,p.value); });
    draw();
}
