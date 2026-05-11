#ifndef HTML_H
#define HTML_H

const char MAIN_page[] PROGMEM = R"=====(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<title>SD File Sender</title>
<style>
    body {
        font-family: Arial, sans-serif;
        margin: 20px;
        background: #f5f5f5;
        color: #333;
    }
    h2, h3 { margin-bottom: 10px; }
    .fileEntry {
        background: #fafafa;
        border: 1px solid #ddd;
        padding: 10px;
        margin-bottom: 10px;   
        border-radius: 4px;
    }
    .card {
        background: #fff;
        padding: 20px;
        border-radius: 8px;
        max-width: 650px;
        box-shadow: 0 2px 8px rgba(0,0,0,0.1);
        margin-bottom: 25px;
    }
    .row {
        display: flex;
        align-items: center;
        gap: 12px;
        flex-wrap: wrap;
    }
    input[type=text], input[type=datetime-local] {
        padding: 8px;
        font-size: 15px;
        border: 1px solid #bbb;
        border-radius: 4px;
    }
    button {
        padding: 10px 16px;
        background: #2979ff;
        border: none;
        color: white;
        border-radius: 4px;
        cursor: pointer;
    }
    button:hover {
        background: #155bcc;
    }
    .fileEntry {
        background: #fafafa;
        border: 1px solid #ddd;
        padding: 10px;
        margin-bottom: 8px;
        border-radius: 4px;
    }
</style>
</head>
<body>

<h2>SD-Dateien per UDP senden</h2>

<div class="card">
    <h3>Ziel-IP und Zeit setzen</h3>

    <div class="row">
        <input id="ipField" type="text" placeholder="192.168.x.x">
        <button onclick="setIP()">IP speichern</button>
    </div>

    <div class="row" style="margin-top:12px;">
        <input id="timeField" type="datetime-local">
        <button onclick="setTimeValue()">Zeit speichern</button>
    </div>
</div>

<div class="card">
    <h3>Dateien</h3>
    <div id="fileList">__FILES__</div>
</div>

<script>
function setIP(){
    const ip = document.getElementById("ipField").value.trim();
    fetch("/setip", {
        method: "POST",
        headers: { "Content-Type": "application/x-www-form-urlencoded" },
        body: "ip=" + encodeURIComponent(ip)
    }).then(()=>{
        alert("IP gespeichert: " + ip);
    });
}

function setTimeValue(){
    const t = document.getElementById("timeField").value;
    if(t === ""){
        alert("Bitte gültiges Datum und Uhrzeit wählen.");
        return;
    }

    const iso = t + ":00";

    fetch("/setTime", {
        method: "POST",
        headers: { "Content-Type": "application/x-www-form-urlencoded" },
        body: "time=" + encodeURIComponent(iso)
    })
    .then(r => r.text())
    .then(txt => {
        alert("Serverantwort: " + txt);
    });
}

function sendFile(name){
    const ip = document.getElementById("ipField").value.trim();

    if(ip === "") {
        window.location = "/download?file=" + encodeURIComponent(name);
        return;
    }

    fetch("/sendfile", {
        method: "POST",
        headers: { "Content-Type": "application/x-www-form-urlencoded" },
        body: "file=" + encodeURIComponent(name)
    }).then(resp => resp.text())
      .then(txt => { alert("Response: " + txt); });
}

function loadFiles(){
    fetch("/files")
      .then(r => r.text())
      .then(html => {
         document.getElementById("fileList").innerHTML = html;
      });
}

loadFiles();
</script>

</body>
</html>
)=====";

#endif
