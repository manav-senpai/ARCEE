#include <WiFi.h>
#include <WebServer.h>
#include <ESP32Servo.h>

const char* ssid = "ARCEE";
const char* password = "transform";

WebServer server(80);

#define L_FWD 32
#define L_REV 33
#define R_FWD 27
#define R_REV 14
#define HEADLIGHTS 18
#define TAILLIGHTS 19
#define SERVO_PIN 23
Servo payloadServo;

bool headState = false;
bool tailState = false;
bool sirenMode = false;
unsigned long lastSirenTime = 0;
int sirenStep = 0;

const char* htmlPage = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta name="viewport" content="width=device-width, initial-scale=1, maximum-scale=1, user-scalable=no">
  <title>Arcee CMD</title>
  <style>
    *{box-sizing:border-box;margin:0;padding:0;-webkit-tap-highlight-color:transparent;}
    body{background:#0a0a0f;color:#c8c8d8;font-family:'Courier New',monospace;overflow:hidden;height:100vh;
      -webkit-user-select:none;user-select:none;touch-action:none;}

    /* TOP HUD BAR */
    #hud{position:fixed;top:0;left:0;right:0;height:52px;background:#0d0d14;border-bottom:1px solid #1e1e2e;
      display:flex;align-items:center;padding:0 12px;gap:8px;z-index:20;}
    #hud-title{font-size:11px;letter-spacing:3px;color:#4a9eff;flex:1;}
    #hud-status{font-size:9px;letter-spacing:1px;color:#3ddc84;display:flex;align-items:center;gap:4px;}
    .hud-dot{width:5px;height:5px;border-radius:50%;background:#3ddc84;animation:blink 1.5s infinite;}
    @keyframes blink{0%,100%{opacity:1}50%{opacity:0.2}}

    /* SYS BUTTONS ROW */
    #sys-row{position:fixed;top:52px;left:0;right:0;height:46px;background:#0d0d14;
      border-bottom:1px solid #1e1e2e;display:flex;align-items:center;padding:0 8px;gap:6px;z-index:20;}
    .sys-btn{flex:1;height:32px;border-radius:5px;border:1px solid #2a2a3a;background:#131320;
      color:#666;font-size:10px;font-family:'Courier New',monospace;letter-spacing:1px;cursor:pointer;
      transition:all 0.15s;display:flex;align-items:center;justify-content:center;gap:4px;}
    .sys-btn .ico{font-size:12px;}
    .sys-btn.h-on{border-color:#ffcc00;color:#ffcc00;background:#1a1800;box-shadow:0 0 8px #ffcc0033;}
    .sys-btn.t-on{border-color:#ff8800;color:#ff8800;background:#1a0e00;box-shadow:0 0 8px #ff880033;}
    .sys-btn.s-on{border-color:#ff3366;color:#ff3366;background:#1a0012;animation:spulse 0.4s infinite;}
    .sys-btn.p-on{border-color:#cc44ff;color:#cc44ff;background:#180022;box-shadow:0 0 8px #cc44ff33;}
    @keyframes spulse{0%,100%{box-shadow:0 0 8px #ff336644}50%{box-shadow:0 0 20px #ff3366cc}}

    /* MAIN LAYOUT */
    #main{position:fixed;top:98px;bottom:0;left:0;right:0;display:flex;}

    /* LEFT: DPAD + SPEED */
    #left{width:50%;display:flex;flex-direction:column;align-items:center;justify-content:center;
      gap:12px;border-right:1px solid #1a1a2a;padding:12px;}

    .dpad{display:grid;grid-template-columns:56px 56px 56px;grid-template-rows:56px 56px 56px;gap:5px;}
    .d-btn{background:#131320;border:1px solid #2a2a3a;border-radius:8px;display:flex;align-items:center;
      justify-content:center;font-size:18px;color:#3a3a5a;cursor:pointer;transition:all 0.1s;}
    .d-btn:active,.d-btn.pressed{background:#0a1a2a;border-color:#4a9eff;color:#4a9eff;
      box-shadow:0 0 10px #4a9eff44;}
    .d-empty{background:transparent;border:none;pointer-events:none;}

    /* Speed slider */
    #spd-wrap{width:100%;display:flex;flex-direction:column;align-items:center;gap:6px;}
    #spd-num{font-size:28px;font-weight:bold;color:#4a9eff;line-height:1;}
    #spd-unit{font-size:9px;letter-spacing:2px;color:#444;}
    input[type=range]#spd-slider{width:85%;accent-color:#4a9eff;}

    /* Motor bars */
    #motor-bars{display:flex;gap:8px;width:80%;}
    .m-bar-wrap{flex:1;display:flex;flex-direction:column;align-items:center;gap:3px;}
    .m-label{font-size:8px;letter-spacing:1px;color:#444;}
    .m-track{width:100%;height:36px;background:#0a0a12;border:1px solid #1e1e2e;border-radius:4px;
      overflow:hidden;display:flex;align-items:flex-end;}
    .m-fill{width:100%;background:#4a9eff;border-radius:3px;transition:height 0.1s;}
    .m-fill.right{background:#3ddc84;}

    /* RIGHT: JOYSTICK */
    #right{width:50%;position:relative;background:#080810;}
    #joy-area{position:absolute;inset:0;display:flex;align-items:center;justify-content:center;}
    #joy-ring{width:160px;height:160px;border-radius:50%;border:1px solid #1e1e2e;
      position:relative;display:flex;align-items:center;justify-content:center;}
    #joy-cross-h{position:absolute;top:50%;left:10%;right:10%;height:1px;background:#1e1e2e;}
    #joy-cross-v{position:absolute;left:50%;top:10%;bottom:10%;width:1px;background:#1e1e2e;}
    #joy-label{position:absolute;font-size:8px;letter-spacing:2px;color:#222;text-align:center;line-height:1.6;}
    #joy-thumb{width:44px;height:44px;border-radius:50%;background:#0a1a2a;border:2px solid #4a9eff;
      position:absolute;pointer-events:none;display:none;transform:translate(-50%,-50%);
      box-shadow:0 0 12px #4a9eff55;}
    #joy-center-dot{width:8px;height:8px;border-radius:50%;background:#1e1e2e;}

    /* Payload bar */
    #pay-bar-wrap{position:absolute;bottom:12px;left:12px;right:12px;}
    #pay-bar-label{font-size:8px;letter-spacing:2px;color:#444;margin-bottom:4px;display:flex;justify-content:space-between;}
    #pay-track{height:5px;background:#0d0d14;border-radius:3px;border:1px solid #1e1e2e;overflow:hidden;}
    #pay-fill{height:100%;width:5%;background:#cc44ff;border-radius:3px;transition:width 0.4s;}

    /* Siren flash overlay */
    #siren-overlay{position:fixed;inset:0;pointer-events:none;z-index:5;opacity:0;}
  </style>
</head>
<body>

<div id="siren-overlay"></div>

<div id="hud">
  <div id="hud-title">ARCEE // COMMAND</div>
  <div id="hud-status"><div class="hud-dot"></div><span>CONNECTED</span></div>
</div>

<div id="sys-row">
  <div class="sys-btn" id="btnHead" onclick="toggleLight('head')"><span class="ico">&#9788;</span>HEAD</div>
  <div class="sys-btn" id="btnTail" onclick="toggleLight('tail')"><span class="ico">&#9684;</span>TAIL</div>
  <div class="sys-btn" id="btnSiren" onclick="toggleSiren()"><span class="ico">&#9888;</span>SIREN</div>
  <div class="sys-btn" id="btnPayload" onclick="togglePayload()"><span class="ico">&#9671;</span>LOAD</div>
</div>

<div id="main">

  <div id="left">
    <div class="dpad">
      <div class="d-empty"></div>
      <div class="d-btn" id="dF">&#9650;</div>
      <div class="d-empty"></div>
      <div class="d-btn" id="dL">&#9664;</div>
      <div class="d-btn d-empty" style="border:1px solid #1a1a2a;border-radius:8px;"></div>
      <div class="d-btn" id="dR">&#9654;</div>
      <div class="d-empty"></div>
      <div class="d-btn" id="dB">&#9660;</div>
      <div class="d-empty"></div>
    </div>

    <div id="spd-wrap">
      <div id="spd-num">60</div>
      <div id="spd-unit">% SPEED</div>
      <input type="range" id="spd-slider" min="20" max="100" value="60" step="5"
        oninput="document.getElementById('spd-num').innerText=this.value">
    </div>

    <div id="motor-bars">
      <div class="m-bar-wrap">
        <div class="m-label">LEFT</div>
        <div class="m-track"><div class="m-fill" id="mL" style="height:0%"></div></div>
      </div>
      <div class="m-bar-wrap">
        <div class="m-label">RIGHT</div>
        <div class="m-track"><div class="m-fill right" id="mR" style="height:0%"></div></div>
      </div>
    </div>
  </div>

  <div id="right">
    <div id="joy-area">
      <div id="joy-ring">
        <div id="joy-cross-h"></div>
        <div id="joy-cross-v"></div>
        <div id="joy-label">TOUCH<br>TO DRIVE</div>
        <div id="joy-center-dot"></div>
      </div>
    </div>
    <div id="joy-thumb"></div>
    <div id="pay-bar-wrap">
      <div id="pay-bar-label"><span>PAYLOAD</span><span id="pay-status">CLOSED</span></div>
      <div id="pay-track"><div id="pay-fill"></div></div>
    </div>
  </div>

</div>

<script>
  var lastSend=0;
  function sendReq(url){var n=Date.now();if(n-lastSend>40){fetch(url).catch(()=>{});lastSend=n;}}
  function sendF(url){fetch(url).catch(()=>{});}

  var hOn=false,tOn=false,sOn=false,pOn=false;
  var sirenFlash=null;

  function toggleLight(t){
    if(t==='head'){hOn=!hOn;document.getElementById('btnHead').className='sys-btn'+(hOn?' h-on':'');sendF('/light?t=head&s='+(hOn?1:0));}
    if(t==='tail'){tOn=!tOn;document.getElementById('btnTail').className='sys-btn'+(tOn?' t-on':'');sendF('/light?t=tail&s='+(tOn?1:0));}
  }

  function toggleSiren(){
    sOn=!sOn;
    document.getElementById('btnSiren').className='sys-btn'+(sOn?' s-on':'');
    sendF('/siren?s='+(sOn?1:0));
    if(sOn){
      var colors=['#ff003322','#0033ff22'];var ci=0;
      sirenFlash=setInterval(function(){
        var o=document.getElementById('siren-overlay');
        o.style.background=colors[ci%2];o.style.opacity='1';
        setTimeout(function(){o.style.opacity='0';},80);ci++;
      },160);
    } else {
      clearInterval(sirenFlash);
      document.getElementById('siren-overlay').style.opacity='0';
    }
  }

  function togglePayload(){
    pOn=!pOn;
    document.getElementById('btnPayload').className='sys-btn'+(pOn?' p-on':'');
    sendF('/payload?s='+(pOn?1:0));
    document.getElementById('pay-fill').style.width=pOn?'95%':'5%';
    document.getElementById('pay-status').innerText=pOn?'OPEN':'CLOSED';
    document.getElementById('pay-status').style.color=pOn?'#cc44ff':'#444';
  }

  function getSpd(){return Math.floor((parseInt(document.getElementById('spd-slider').value)/100)*255);}

  function setMotorViz(l,r){
    document.getElementById('mL').style.height=Math.abs(l)/255*100+'%';
    document.getElementById('mR').style.height=Math.abs(r)/255*100+'%';
  }

  var dpadMap={dF:['fwd'],dB:['rev'],dL:['left'],dR:['right']};
  Object.keys(dpadMap).forEach(function(id){
    var el=document.getElementById(id);
    var cmd=dpadMap[id][0];
    el.addEventListener('touchstart',function(e){
      e.preventDefault();var s=getSpd();
      sendF('/dpad?cmd='+cmd+'&spd='+s);
      var lv=s,rv=s;
      if(cmd==='left'){lv=s;rv=-s;}else if(cmd==='right'){lv=-s;rv=s;}
      else if(cmd==='rev'){lv=-s;rv=-s;}
      setMotorViz(lv,rv);
    });
    el.addEventListener('touchend',function(e){e.preventDefault();sendF('/stop');setMotorViz(0,0);});
    el.addEventListener('touchcancel',function(e){e.preventDefault();sendF('/stop');setMotorViz(0,0);});
  });

  var jArea=document.getElementById('right');
  var thumb=document.getElementById('joy-thumb');
  var jLabel=document.getElementById('joy-label');
  var jAct=false,sX=0,sY=0;
  var maxR=70;

  jArea.addEventListener('touchstart',function(e){
    e.preventDefault();jAct=true;
    var r=jArea.getBoundingClientRect();
    sX=e.touches[0].clientX;sY=e.touches[0].clientY;
    thumb.style.left=(sX-r.left)+'px';
    thumb.style.top=(sY-r.top)+'px';
    thumb.style.display='block';
    jLabel.style.display='none';
  });

  jArea.addEventListener('touchmove',function(e){
    if(!jAct)return;e.preventDefault();
    var r=jArea.getBoundingClientRect();
    var cx=e.touches[0].clientX,cy=e.touches[0].clientY;
    var dx=cx-sX,dy=cy-sY;
    var dist=Math.sqrt(dx*dx+dy*dy);
    if(dist>maxR){dx=dx/dist*maxR;dy=dy/dist*maxR;}
    thumb.style.left=(sX+dx-r.left)+'px';
    thumb.style.top=(sY+dy-r.top)+'px';

    var jx=dx/maxR,jy=-dy/maxR;
    var l=Math.max(-255,Math.min(255,Math.round((jy-jx)*255)));
    var rv=Math.max(-255,Math.min(255,Math.round((jy+jx)*255)));
    sendReq('/joy?l='+l+'&r='+rv);
    setMotorViz(l,rv);
  });

  function jStop(e){
    if(!jAct)return;e.preventDefault();jAct=false;
    thumb.style.display='none';
    jLabel.style.display='block';
    sendF('/stop');setMotorViz(0,0);
  }
  jArea.addEventListener('touchend',jStop);
  jArea.addEventListener('touchcancel',jStop);
</script>
</body>
</html>
)rawliteral";

void setMotors(int leftPWM, int rightPWM) {
  if (leftPWM > 0) { ledcWrite(L_FWD, leftPWM); ledcWrite(L_REV, 0); }
  else { ledcWrite(L_FWD, 0); ledcWrite(L_REV, -leftPWM); }
  if (rightPWM > 0) { ledcWrite(R_FWD, rightPWM); ledcWrite(R_REV, 0); }
  else { ledcWrite(R_FWD, 0); ledcWrite(R_REV, -rightPWM); }
}

void handleRoot() { server.send(200, "text/html", htmlPage); }
void handleStop() { setMotors(0, 0); server.send(200, "text/plain", "STOP"); }

void handleDPad() {
  String cmd = server.arg("cmd");
  int spd = server.arg("spd").toInt();
  if (cmd == "fwd") setMotors(spd, spd);
  else if (cmd == "rev") setMotors(-spd, -spd);
  else if (cmd == "left") setMotors(spd, -spd);
  else if (cmd == "right") setMotors(-spd, spd);
  server.send(200, "text/plain", "OK");
}

void handleJoy() {
  int l = server.arg("l").toInt();
  int r = server.arg("r").toInt();
  setMotors(l, r);
  server.send(200, "text/plain", "OK");
}

void handleLight() {
  String t = server.arg("t");
  int s = server.arg("s").toInt();
  if (t == "head") headState = (s == 1);
  if (t == "tail") tailState = (s == 1);
  if (!sirenMode) {
    digitalWrite(HEADLIGHTS, headState);
    digitalWrite(TAILLIGHTS, tailState);
  }
  server.send(200, "text/plain", "OK");
}

void handleSiren() {
  sirenMode = (server.arg("s") == "1");
  sirenStep = 0;
  if (!sirenMode) {
    digitalWrite(HEADLIGHTS, headState);
    digitalWrite(TAILLIGHTS, tailState);
  }
  server.send(200, "text/plain", "OK");
}

void handlePayload() {
  bool openBox = (server.arg("s") == "1");
  payloadServo.write(openBox ? 170 : 10);
  server.send(200, "text/plain", "OK");
}

void setup() {
  Serial.begin(115200);
  pinMode(HEADLIGHTS, OUTPUT);
  pinMode(TAILLIGHTS, OUTPUT);
  digitalWrite(HEADLIGHTS, LOW);
  digitalWrite(TAILLIGHTS, LOW);

  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  payloadServo.setPeriodHertz(50);
  payloadServo.attach(SERVO_PIN, 500, 2400);
  payloadServo.write(10);

  ledcAttach(L_FWD, 2000, 8);
  ledcAttach(L_REV, 2000, 8);
  ledcAttach(R_FWD, 2000, 8);
  ledcAttach(R_REV, 2000, 8);
  setMotors(0, 0);

  WiFi.softAP(ssid, password);
  IPAddress IP = WiFi.softAPIP();
  Serial.print("Arcee Command Center at: ");
  Serial.println(IP);

  server.on("/", handleRoot);
  server.on("/dpad", handleDPad);
  server.on("/joy", handleJoy);
  server.on("/stop", handleStop);
  server.on("/light", handleLight);
  server.on("/siren", handleSiren);
  server.on("/payload", handlePayload);
  server.begin();
}

void loop() {
  server.handleClient();
  if (sirenMode) {
    unsigned long now = millis();
    if (now - lastSirenTime >= 120) {
      lastSirenTime = now;
      if (sirenStep < 6) {
        digitalWrite(HEADLIGHTS, (sirenStep % 2 == 0) ? HIGH : LOW);
        digitalWrite(TAILLIGHTS, LOW);
      } else {
        digitalWrite(HEADLIGHTS, LOW);
        digitalWrite(TAILLIGHTS, (sirenStep % 2 == 0) ? HIGH : LOW);
      }
      sirenStep++;
      if (sirenStep >= 12) sirenStep = 0;
    }
  }
}