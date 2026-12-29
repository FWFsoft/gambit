#!/usr/bin/env python3
"""Bake Wade's punch sounds from the sound lab, exactly as tuned there.

The lab (tools/sfx/wade_sound_lab/index.html, the "Wade punch sound lab"
artifact) builds each punch from layers in Web Audio: whoosh, snap, body,
weight, tail, suck-in, Noah's voice, through a bus compressor. This script
runs that same page in headless Chromium with an OfflineAudioContext and
writes the result to assets/sfx/wade/<punch>_<n>.ogg, one file per variant.
Each file starts at the key press; the hit sits at the punch's contact time.

The mix settings Noah dialled in live in wade_punch_mix.json next to this
file. The lab's hit times must equal the game's (WadeConfig.h *_TAKE contact
frames at 12 fps); the script stops if they differ.

    python3 tools/sfx/bake_wade_punches.py
"""
import base64, json, os, re, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LAB = os.path.join(ROOT, "tools/sfx/wade_sound_lab")
MIX = os.path.join(ROOT, "tools/sfx/wade_punch_mix.json")
OUT = os.path.join(ROOT, "assets/sfx/wade")
CONFIG = os.path.join(ROOT, "include/config/WadeConfig.h")

TAKES = {"jab": "JAB_TAKE", "cross": "CROSS_TAKE", "hook": "HOOK_TAKE",
         "bodyJab": "BODY_JAB_TAKE", "bodyCross": "BODY_CROSS_TAKE",
         "liver": "LIVER_TAKE", "power": "POWER_TAKE"}
FILE = {"jab": "jab", "cross": "cross", "hook": "hook", "bodyJab": "body_jab",
        "bodyCross": "body_cross", "liver": "liver", "power": "power"}


def game_contact_ms():
    src = open(CONFIG).read()
    takes = {}
    for m in re.finditer(r"constexpr Take (\w+)\{(\d+),\s*(\d+)(?:,\s*([^}]+))?\}", src):
        name, frames, contact, wind = m.groups()
        ms = int(contact) * 1000.0 / 12.0
        if wind:  # e.g. 2.0f * JAB_TAKE.contactMs()
            k = re.match(r"([\d.]+)f?\s*\*\s*(\w+)\.contactMs\(\)", wind.strip())
            assert k, "unknown wind-up form: " + wind
            ms = float(k.group(1)) * takes[k.group(2)]
        takes[name] = ms
    return {p: takes[t] for p, t in TAKES.items()}


def main():
    mix = json.load(open(MIX))
    html = open(os.path.join(LAB, "index.html")).read()
    lab_hits = {k: int(v) for k, v in re.findall(r"(\w+):\{n:'[^']*',k:'[^']*',hit:(\d+)", html)}
    game = game_contact_ms()
    for p, ms in game.items():
        if abs(lab_hits[p] - ms) > 1.0:
            sys.exit(f"lab hit for {p} is {lab_hits[p]} ms, the game's is {ms:.0f} ms")

    files = {}
    for f in sorted(os.listdir(LAB)):
        if f.endswith((".mp3", ".wav")):
            mime = "audio/mpeg" if f.endswith(".mp3") else "audio/wav"
            files[f] = f"data:{mime};base64," + base64.b64encode(open(os.path.join(LAB, f), "rb").read()).decode()

    bake = """
<script>
const FILES=%s, MIX=%s, OUTDIR=null;
// Let the lab load its sounds from the embedded copies.
const realFetch=window.fetch; window.fetch=(u,...a)=>realFetch(FILES[u]||u,...a);
function wav(buf){ const ch=buf.numberOfChannels, n=buf.length, sr=buf.sampleRate, b=new DataView(new ArrayBuffer(44+n*ch*2));
 const s=(o,t)=>{for(let i=0;i<t.length;i++) b.setUint8(o+i,t.charCodeAt(i));};
 s(0,'RIFF'); b.setUint32(4,36+n*ch*2,true); s(8,'WAVE'); s(12,'fmt '); b.setUint32(16,16,true); b.setUint16(20,1,true);
 b.setUint16(22,ch,true); b.setUint32(24,sr,true); b.setUint32(28,sr*ch*2,true); b.setUint16(32,ch*2,true); b.setUint16(34,16,true);
 s(36,'data'); b.setUint32(40,n*ch*2,true); const d=[]; for(let c=0;c<ch;c++) d.push(buf.getChannelData(c));
 let o=44; for(let i=0;i<n;i++) for(let c=0;c<ch;c++){ const v=Math.max(-1,Math.min(1,d[c][i])); b.setInt16(o,v<0?v*32768:v*32767,true); o+=2; }
 let str=''; const u=new Uint8Array(b.buffer); for(let i=0;i<u.length;i+=8192) str+=String.fromCharCode.apply(null,u.subarray(i,i+8192)); return btoa(str); }
async function bakeAll(){
 // The mix as tuned in the lab.
 $('voxVol').value=MIX.voiceLevel; $('voxAt').value=MIX.voiceStartMs; $('vol').value=MIX.master;
 $('comp').checked=MIX.busCompressor; $('vary').checked=MIX.variation;
 for(const [id,v] of Object.entries(MIX.layers)) on[id]=v;
 // Decode the shared recordings once (buffers work in any context).
 const dec=new OfflineAudioContext(2,1,48000);
 const load=async u=>dec.decodeAudioData(await (await fetch(u)).arrayBuffer());
 takes.length=0; for(let i=1;i<=5;i++) takes.push(await load(`punch${i}.mp3`));
 for(const [k,n] of Object.entries(VOX)){ vox[k]=[]; for(let i=1;i<=n;i++) vox[k][i-1]=await load(`wade_${k}_${i}.wav`); }
 const out=[];
 for(const [id,count] of Object.entries(MIX.variants)){
  const kind=VOX_OF[id], len=P[id].hit/1000+1.4;
  for(let i=0;i<count;i++){
   AC=new OfflineAudioContext(2,Math.ceil(48000*len),48000); master=AC.createGain(); comp=AC.createDynamicsCompressor();
   comp.threshold.value=-18; comp.ratio.value=4; comp.attack.value=0.003; comp.release.value=0.15; comp.knee.value=6;
   bus=AC.createGain(); bus.connect(comp).connect(master).connect(AC.destination); route();
   // Each variant gets the next take of this punch's sound, so all of them are heard.
   const take=i%%vox[kind].length; voxTake=()=>vox[kind][take];
   play(id);
   const buf=await AC.startRendering();
   out.push({id,i:i+1,wav:wav(buf)});
  }
 }
 const pre=document.createElement('pre'); pre.id='baked'; pre.textContent=JSON.stringify(out); document.body.appendChild(pre);
}
window.addEventListener('load',()=>setTimeout(()=>bakeAll().catch(e=>{const p=document.createElement('pre');p.id='baked';p.textContent='ERROR '+e+' '+e.stack;document.body.appendChild(p);}),50));
</script>
""" % (json.dumps(files), json.dumps(mix))
    # The page posts its result back to a local server; Chromium runs headless
    # until it arrives.
    import http.server, threading
    result = {}

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            body = page.encode()
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.end_headers()
            self.wfile.write(body)

        def do_POST(self):
            result["text"] = self.rfile.read(int(self.headers["Content-Length"])).decode()
            self.send_response(200)
            self.end_headers()

        def log_message(self, *a):
            pass

    page = html.replace("</body>", bake + "</body>") if "</body>" in html else html + bake
    page = page.replace("const pre=document.createElement('pre'); pre.id='baked'; pre.textContent=JSON.stringify(out); document.body.appendChild(pre);",
                        "await realFetch('/done',{method:'POST',body:JSON.stringify(out)});")
    page = page.replace("const p=document.createElement('pre');p.id='baked';p.textContent='ERROR '+e+' '+e.stack;document.body.appendChild(p);",
                        "realFetch('/done',{method:'POST',body:'ERROR '+e+' '+e.stack});")
    server = http.server.HTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    with tempfile.TemporaryDirectory() as tmp:
        chrome = subprocess.Popen(
            ["chromium", "--headless", "--no-sandbox", "--disable-gpu",
             "--user-data-dir=" + os.path.join(tmp, "profile"),
             "--autoplay-policy=no-user-gesture-required",
             f"http://127.0.0.1:{server.server_port}/"],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        import time
        deadline = time.time() + 600
        while "text" not in result and time.time() < deadline:
            time.sleep(0.5)
        chrome.kill()
    server.shutdown()
    text = result.get("text")
    if not text:
        sys.exit("the bake page produced nothing")
    if text.startswith("ERROR"):
        sys.exit(text)
    os.makedirs(OUT, exist_ok=True)
    for old in os.listdir(OUT):
        if old.endswith(".ogg"):
            os.remove(os.path.join(OUT, old))
    for r in json.loads(text):
        wavpath = os.path.join(OUT, f"{FILE[r['id']]}_{r['i']}.wav")
        open(wavpath, "wb").write(base64.b64decode(r["wav"]))
        ogg = wavpath[:-4] + ".ogg"
        # Trim the lab's 20 ms start offset, so the file starts at the press.
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-ss", "0.02", "-i", wavpath,
                        "-c:a", "libvorbis", "-q:a", "6", ogg], check=True)
        os.remove(wavpath)
    print(f"baked {len(json.loads(text))} punch sounds into {os.path.relpath(OUT, ROOT)}")


if __name__ == "__main__":
    main()
